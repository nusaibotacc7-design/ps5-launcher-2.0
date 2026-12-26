#include "sistema/launcher_exec.hpp"
#include "audio/audio_manager.hpp"
#include "imagens/image_cache.hpp"
#include "sistema/logger.hpp"

#include <cstdio>
#include <string>

namespace sl {

namespace {

std::string buildArgv(const std::string& nroPath) {
    if (nroPath.find(' ') != std::string::npos) {
        return "\"" + nroPath + "\"";
    }
    return nroPath;
}

std::string formatRcHex(Result rc) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "0x%X", rc);
    return buf;
}

void restoreLauncherStateAfterFailedLaunch(AppContext& ctx) {
    if (ctx.audio) {
        ctx.audio->setBgmVolume(ctx.config.bgmVolume);
    }
}

bool launchHomebrewNro(AppContext& ctx, const GameEntry& entry, std::string& outError) {
    if (entry.path.empty()) {
        outError = "Caminho do arquivo .nro vazio.";
        return false;
    }

    if (envIsNso()) {
        logWarn("launch", "Tentativa de executar .nro direto em modo qlaunch: " + entry.path);
        outError = "Em modo HOME (qlaunch), abra homebrews pelo hbmenu ou forwarder.";
        return false;
    }

    if (!envHasNextLoad()) {
        logWarn("launch", "Ambiente sem suporte a envSetNextLoad para: " + entry.path);
        outError = "Este ambiente homebrew nao suporta abrir outro .nro diretamente.";
        return false;
    }

    const std::string argv = buildArgv(entry.path);
    const Result rc = envSetNextLoad(entry.path.c_str(), argv.c_str());
    if (R_FAILED(rc)) {
        logResult("launch", "envSetNextLoad", rc);
        outError = "Falha ao preparar homebrew (" + formatRcHex(rc) + ").";
        return false;
    }

    logInfo("launch", "Transicao para homebrew: " + entry.path);
    ctx.running = false;
    return true;
}

bool launchInstalledTitle(AppContext& ctx, const GameEntry& entry, std::string& outError) {
    if (entry.titleId == 0) {
        outError = "Title ID invalido para este jogo.";
        return false;
    }

    const AppletType appletType = appletGetAppletType();
    if (appletType == AppletType_SystemApplet || ctx.isQlaunchMode) {
        AppletApplication app{};
        Result rc = appletCreateApplication(&app, entry.titleId);
        if (R_FAILED(rc)) {
            logResult("launch", "appletCreateApplication", rc);
            outError = "Falha ao criar aplicativo (" + formatRcHex(rc) + ").";
            return false;
        }

        // Envia perfil selecionado como usuário pré-selecionado quando disponível
        if (!ctx.profiles.empty() && ctx.selectedProfileIndex >= 0 &&
            ctx.selectedProfileIndex < static_cast<int>(ctx.profiles.size())) {
            const AccountUid uid = ctx.profiles[ctx.selectedProfileIndex].uid;
            AppletStorage userStorage{};
            const Result sRc = appletCreateStorage(&userStorage, sizeof(AccountUid));
            if (R_SUCCEEDED(sRc)) {
                const Result wRc = appletStorageWrite(&userStorage, 0, &uid, sizeof(AccountUid));
                if (R_SUCCEEDED(wRc)) {
                    const Result pRc = appletApplicationPushLaunchParameter(
                        &app,
                        AppletLaunchParameterKind_PreselectedUser,
                        &userStorage
                    );
                    if (R_FAILED(pRc)) {
                        logResult("launch", "appletApplicationPushLaunchParameter", pRc);
                    }
                } else {
                    logResult("launch", "appletStorageWrite(uid)", wRc);
                    appletStorageClose(&userStorage);
                }
            } else {
                logResult("launch", "appletCreateStorage(uid)", sRc);
            }
        }

        rc = appletApplicationStart(&app);
        if (R_FAILED(rc)) {
            logResult("launch", "appletApplicationStart", rc);
            appletApplicationClose(&app);
            outError = "Falha ao iniciar jogo (" + formatRcHex(rc) + ").";
            return false;
        }

        const Result fgRc = appletApplicationRequestForApplicationToGetForeground(&app);
        if (R_FAILED(fgRc)) {
            logResult("launch", "appletApplicationRequestForApplicationToGetForeground", fgRc);
        }

        appletApplicationClose(&app);
        char msg[96]{};
        std::snprintf(msg, sizeof(msg), "Jogo iniciado via qlaunch: %016lX", static_cast<unsigned long>(entry.titleId));
        logInfo("launch", msg);
        return true;
    }

    // Em modo homebrew (.nro), tenta appletRequestLaunchApplication; registra erro claro se restrito
    const Result rc = appletRequestLaunchApplication(entry.titleId, nullptr);
    if (R_FAILED(rc)) {
        logResult("launch", "appletRequestLaunchApplication", rc);
        outError = "Falha ao abrir jogo (" + formatRcHex(rc) + "). No modo .nro, use o modo HOME.";
        return false;
    }

    char msg[96]{};
    std::snprintf(msg, sizeof(msg), "Solicitado lancamento do titulo: %016lX", static_cast<unsigned long>(entry.titleId));
    logInfo("launch", msg);
    return true;
}

} // namespace

void renderBlackTransition(AppContext& ctx) {
    if (!ctx.renderer) return;
    // Apresenta dois frames pretos para limpar buffer duplo/triplo antes do handoff ao jogo
    SDL_SetRenderDrawBlendMode(ctx.renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(ctx.renderer, 0, 0, 0, 255);
    for (int i = 0; i < 2; ++i) {
        SDL_RenderClear(ctx.renderer);
        SDL_RenderPresent(ctx.renderer);
    }
}

bool launchEntry(AppContext& ctx, const GameEntry& entry, std::string& outError) {
    outError.clear();

    // Silencia áudio transitório e renderiza transição preta limpa
    if (ctx.audio) {
        ctx.audio->setBgmVolume(0);
    }
    renderBlackTransition(ctx);

    // Libera texturas em memória para entregar o máximo de RAM ao jogo
    if (ctx.imageCache) {
        ctx.imageCache->clear();
    }

    bool ok = false;
    if (entry.kind == EntryKind::Homebrew) {
        ok = launchHomebrewNro(ctx, entry, outError);
    } else {
        ok = launchInstalledTitle(ctx, entry, outError);
    }

    if (!ok) {
        restoreLauncherStateAfterFailedLaunch(ctx);
    }
    return ok;
}

} // namespace sl
