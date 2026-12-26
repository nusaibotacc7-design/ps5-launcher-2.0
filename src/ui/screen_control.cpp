#include "ui/screen_control.hpp"
#include "audio/audio_manager.hpp"
#include "core/config.hpp"
#include "imagens/image_cache.hpp"
#include "imagens/sd_storage.hpp"
#include "sistema/launcher_exec.hpp"
#include "sistema/qlaunch_installer.hpp"
#include "sistema/system_actions.hpp"
#include "ui/animations.hpp"
#include "ui/icons.hpp"
#include "ui/screen_library.hpp"
#include "ui/screen_settings.hpp"
#include "ui/text_renderer.hpp"
#include "ui/theme.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

namespace sl {

namespace {

// 0 = fileira de cartões superiores, 1 = dock horizontal de ícones inferior
int g_focusZone = 1;
int g_cardIndex = 0;
int g_dockIndex = 0;
float g_dockAnimX = 0.0f;

bool g_powerMenuOpen = false;
int g_powerSelIndex = 0;
std::string g_statusMsg;
std::string g_cachedFw = "...";
bool g_fwLoaded = false;

const char* kPowerLabels[4] = {
    "Entrar em repouso",
    "Reiniciar console",
    "Desligar console",
    "Reiniciar no Hekate"
};

void savePrefs(AppContext& ctx) {
    if (!ctx.sdmcMounted) return;
    std::string err;
    if (!saveConfig(ctx.baseDir, ctx.config, err)) {
        g_statusMsg = err;
    }
}

const GameEntry* findMostRecentEntry(const AppContext& ctx) {
    for (const auto& recKey : ctx.config.recents) {
        for (const auto& t : ctx.titles) {
            if (makeEntryKey(t.titleId, t.path) == recKey) return &t;
        }
        for (const auto& h : ctx.homebrews) {
            if (makeEntryKey(h.titleId, h.path) == recKey) return &h;
        }
    }
    if (!ctx.titles.empty()) return &ctx.titles[0];
    if (!ctx.homebrews.empty()) return &ctx.homebrews[0];
    return nullptr;
}

} // namespace

void resetControlCenterState() {
    g_focusZone = 1;
    g_cardIndex = 0;
    g_dockIndex = 0;
    g_dockAnimX = 0.0f;
    g_powerMenuOpen = false;
    g_powerSelIndex = 0;
    g_statusMsg.clear();
    g_fwLoaded = false;
}

void updateAndRenderControlCenter(AppContext& ctx, u64 kDown) {
    const ThemePalette& theme = getTheme(ctx.config.themeIndex);
    const float phaseSec = static_cast<float>(SDL_GetTicks()) * 0.001f;
    if (!g_fwLoaded) {
        g_cachedFw = getFirmwareVersionString();
        g_fwLoaded = true;
    }

    const bool canExitToHbmenu = !envIsNso();
    const int dockCount = canExitToHbmenu ? 11 : 10;
    constexpr int kCardCount = 4;

    if (g_powerMenuOpen) {
        constexpr int kPowerCount = 4;
        if (kDown & HidNpadButton_B) {
            g_powerMenuOpen = false;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Back);
        } else if (kDown & HidNpadButton_AnyDown) {
            g_powerSelIndex = (g_powerSelIndex + 1) % kPowerCount;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
        } else if (kDown & HidNpadButton_AnyUp) {
            g_powerSelIndex = (g_powerSelIndex - 1 + kPowerCount) % kPowerCount;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
        } else if (kDown & HidNpadButton_A) {
            if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
            std::string err;
            switch (g_powerSelIndex) {
                case 0:
                    if (!requestSystemSleep(err)) g_statusMsg = err;
                    g_powerMenuOpen = false;
                    break;
                case 1:
                    if (!requestSystemReboot(ctx, err)) g_statusMsg = err;
                    break;
                case 2:
                    if (!requestSystemShutdown(ctx, err)) g_statusMsg = err;
                    break;
                case 3:
                    if (!rebootToHekate(err)) g_statusMsg = err;
                    break;
            }
        }
    } else {
        if ((kDown & HidNpadButton_B) || (kDown & HidNpadButton_Plus)) {
            if (ctx.audio) ctx.audio->playSfx(SfxId::Back);
            ctx.currentScreen = ScreenId::Home;
            return;
        } else if (kDown & HidNpadButton_AnyUp) {
            if (g_focusZone == 1) {
                g_focusZone = 0;
                g_cardIndex = std::clamp((g_dockIndex * kCardCount) / dockCount, 0, kCardCount - 1);
                if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
            }
        } else if (kDown & HidNpadButton_AnyDown) {
            if (g_focusZone == 0) {
                g_focusZone = 1;
                if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
            }
        } else if (kDown & HidNpadButton_AnyLeft) {
            if (g_focusZone == 0) {
                g_cardIndex = (g_cardIndex - 1 + kCardCount) % kCardCount;
            } else {
                g_dockIndex = (g_dockIndex - 1 + dockCount) % dockCount;
            }
            if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
        } else if (kDown & HidNpadButton_AnyRight) {
            if (g_focusZone == 0) {
                g_cardIndex = (g_cardIndex + 1) % kCardCount;
            } else {
                g_dockIndex = (g_dockIndex + 1) % dockCount;
            }
            if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
        } else if (kDown & HidNpadButton_A) {
            if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
            std::string err;

            if (g_focusZone == 0) {
                switch (g_cardIndex) {
                    case 0:
                        ctx.returnScreen = ScreenId::ControlCenter;
                        ctx.currentScreen = ScreenId::AudioTheme;
                        return;
                    case 1: {
                        const GameEntry* recent = findMostRecentEntry(ctx);
                        if (recent) {
                            const GameEntry chosen = *recent;
                            if (!launchEntry(ctx, chosen, err)) {
                                g_statusMsg = err;
                            } else if (!ctx.running) {
                                return;
                            }
                        }
                        break;
                    }
                    case 2:
                        resetLibraryState();
                        ctx.currentScreen = ScreenId::Library;
                        return;
                    case 3:
                        resetSettingsState(ctx);
                        ctx.returnScreen = ScreenId::ControlCenter;
                        ctx.currentScreen = ScreenId::Settings;
                        return;
                }
            } else {
                switch (g_dockIndex) {
                    case 0:
                        ctx.currentScreen = ScreenId::Home;
                        return;
                    case 1:
                        resetLibraryState();
                        ctx.currentScreen = ScreenId::Library;
                        return;
                    case 2:
                        ctx.currentScreen = ScreenId::ProfileSelect;
                        return;
                    case 3:
                        ctx.returnScreen = ScreenId::ControlCenter;
                        ctx.currentScreen = ScreenId::AudioTheme;
                        return;
                    case 4:
                        if (!openSystemAlbum(err)) g_statusMsg = err;
                        break;
                    case 5:
                        if (!openSystemControllers(err)) g_statusMsg = err;
                        break;
                    case 6:
                        ctx.config.vibrationEnabled = !ctx.config.vibrationEnabled;
                        savePrefs(ctx);
                        if (ctx.config.vibrationEnabled) {
                            triggerVibrationPulse(true, 0.35f, 110);
                            g_statusMsg = "Vibracao HD ligada.";
                        } else {
                            g_statusMsg = "Vibracao HD desligada.";
                        }
                        break;
                    case 7:
                        ctx.returnScreen = ScreenId::ControlCenter;
                        ctx.currentScreen = ScreenId::Diagnostics;
                        return;
                    case 8:
                        resetSettingsState(ctx);
                        ctx.returnScreen = ScreenId::ControlCenter;
                        ctx.currentScreen = ScreenId::Settings;
                        return;
                    case 9:
                        g_powerMenuOpen = true;
                        g_powerSelIndex = 0;
                        break;
                    case 10:
                        ctx.running = false;
                        return;
                }
            }
        }
    }

    // 1) Fundo atmosférico escuro em safira + onda luminosa suave
    drawVerticalGradient(ctx.renderer, 0, 0, ctx.logicalW, ctx.logicalH, theme.bgTop, theme.bgBottom);
    drawAmbientWaveRibbon(ctx.renderer, ctx.logicalW, ctx.logicalH, phaseSec, theme.accent);

    SDL_SetRenderDrawBlendMode(ctx.renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ctx.renderer, 4, 6, 12, 120);
    SDL_Rect shade{0, 0, ctx.logicalW, ctx.logicalH};
    SDL_RenderFillRect(ctx.renderer, &shade);

    const int marginX = ctx.docked ? 84 : 52;
    const int topY = ctx.docked ? 40 : 28;

    // Relógio ao vivo + bateria no topo direito
    std::string timeStr;
    std::string dateStr;
    formatClockDateTime(ctx, timeStr, dateStr);
    int batPct = -1;
    std::string statusTop = timeStr;
    if (getBatteryPercent(ctx, batPct)) {
        char buf[32]{};
        std::snprintf(buf, sizeof(buf), "  ·  %d%%", batPct);
        statusTop += buf;
    }
    int statusW = 0;
    TTF_SizeUTF8(ctx.fontMedium, statusTop.c_str(), &statusW, nullptr);
    drawText(ctx.renderer, ctx.fontMedium, statusTop, ctx.logicalW - marginX - statusW, topY, theme.textPrimary);

    // 2) Fileira horizontal de 4 cartões translúcidos (inspirada na Central dos vídeos)
    const int cardsY = ctx.docked ? 410 : 268;
    const int cardH = ctx.docked ? 330 : 228;
    const int cardGap = ctx.docked ? 24 : 18;
    const int totalW = ctx.logicalW - marginX * 2;
    const int cardW = (totalW - cardGap * 3) / 4;

    const GameEntry* recent = findMostRecentEntry(ctx);
    if (recent && ctx.imageCache) {
        ctx.imageCache->pumpUploads(ctx.renderer, 1);
    }

    for (int i = 0; i < kCardCount; ++i) {
        SDL_Rect cr{marginX + i * (cardW + cardGap), cardsY, cardW, cardH};
        const bool sel = (g_focusZone == 0 && g_cardIndex == i);
        drawGlassCard(ctx.renderer, cr, 18, sel, theme);

        if (i == 0) {
            // Cartão 1: Música / Tema do launcher
            drawCircleFilled(ctx.renderer, cr.x + cr.w / 2, cr.y + cr.h / 2 - 22, ctx.docked ? 40 : 30, SDL_Color{255, 255, 255, 22});
            drawUiIcon(ctx.renderer, UiIcon::Music, cr.x + cr.w / 2, cr.y + cr.h / 2 - 22, ctx.docked ? 40 : 30, theme.textPrimary);
            drawText(ctx.renderer, ctx.fontSmall, "Audio e Tema", cr.x + 18, cr.y + cr.h - 58, theme.textMuted, false, cr.w - 36);
            char volBuf[48]{};
            std::snprintf(volBuf, sizeof(volBuf), "BGM %d%% · %s", ctx.config.bgmVolume, getTheme(ctx.config.themeIndex).name);
            drawText(ctx.renderer, ctx.fontSmall, volBuf, cr.x + 18, cr.y + cr.h - 34, theme.textPrimary, false, cr.w - 36);
        } else if (i == 1) {
            // Cartão 2: Visto recentemente (com capa real se estiver em cache)
            if (recent && ctx.imageCache) {
                SDL_Texture* tex = ctx.imageCache->getOrRequest(ImageKind::Icon, *recent);
                if (tex) {
                    SDL_Rect art{cr.x + 8, cr.y + 8, cr.w - 16, cr.h - 72};
                    SDL_RenderCopy(ctx.renderer, tex, nullptr, &art);
                } else {
                    drawUiIcon(ctx.renderer, UiIcon::Artwork, cr.x + cr.w / 2, cr.y + cr.h / 2 - 24, 38, theme.textMuted);
                }
            } else {
                drawUiIcon(ctx.renderer, UiIcon::Artwork, cr.x + cr.w / 2, cr.y + cr.h / 2 - 24, 38, theme.textMuted);
            }
            drawText(ctx.renderer, ctx.fontSmall, "Visto recentemente", cr.x + 18, cr.y + cr.h - 58, theme.textMuted, false, cr.w - 36);
            drawText(ctx.renderer, ctx.fontSmall, recent ? recent->name : "Nenhum jogo ainda", cr.x + 18, cr.y + cr.h - 34, theme.textPrimary, false, cr.w - 36);
        } else if (i == 2) {
            // Cartão 3: Biblioteca & Coleção
            drawCircleFilled(ctx.renderer, cr.x + cr.w / 2, cr.y + cr.h / 2 - 22, ctx.docked ? 40 : 30, SDL_Color{theme.accent.r, theme.accent.g, theme.accent.b, 58});
            drawUiIcon(ctx.renderer, UiIcon::Library, cr.x + cr.w / 2, cr.y + cr.h / 2 - 22, ctx.docked ? 36 : 28, SDL_Color{255, 255, 255, 255});
            drawText(ctx.renderer, ctx.fontSmall, "Biblioteca", cr.x + 18, cr.y + cr.h - 58, theme.textMuted, false, cr.w - 36);
            char colBuf[48]{};
            std::snprintf(colBuf, sizeof(colBuf), "%zu jogos · %zu NRO", ctx.titles.size(), ctx.homebrews.size());
            drawText(ctx.renderer, ctx.fontSmall, colBuf, cr.x + 18, cr.y + cr.h - 34, theme.textPrimary, false, cr.w - 36);
        } else {
            // Cartão 4: Status do console & modo HOME
            drawCircleFilled(ctx.renderer, cr.x + cr.w / 2, cr.y + cr.h / 2 - 22, ctx.docked ? 40 : 30, SDL_Color{255, 255, 255, 22});
            drawUiIcon(ctx.renderer, UiIcon::Settings, cr.x + cr.w / 2, cr.y + cr.h / 2 - 22, ctx.docked ? 36 : 28, theme.textPrimary);
            drawText(ctx.renderer, ctx.fontSmall, ctx.isQlaunchMode ? "Modo HOME ativo" : "Modo Homebrew", cr.x + 18, cr.y + cr.h - 58, theme.textMuted, false, cr.w - 36);
            const std::string fwLine = "FW " + g_cachedFw + (ctx.docked ? " · Dock" : " · Portatil");
            drawText(ctx.renderer, ctx.fontSmall, fwLine, cr.x + 18, cr.y + cr.h - 34, theme.textPrimary, false, cr.w - 36);
        }
    }

    // 3) Dock horizontal flutuante de ícones na base (com rótulo acima do ícone focado)
    static const char* kDockLabels[11] = {
        "Inicio", "Biblioteca", "Perfis", "Musica", "Album",
        "Controles", "Vibracao", "RAM", "Ajustes", "Energia", "Sair"
    };
    static const UiIcon kDockIcons[11] = {
        UiIcon::Home, UiIcon::Library, UiIcon::Profile, UiIcon::Music, UiIcon::Album,
        UiIcon::Controllers, UiIcon::Settings, UiIcon::Memory, UiIcon::Settings, UiIcon::Power, UiIcon::Power
    };

    const int slotStep = ctx.docked ? 82 : 66;
    const int dockW = dockCount * slotStep + 36;
    const int dockH = ctx.docked ? 78 : 62;
    const int dockX = (ctx.logicalW - dockW) / 2;
    const int dockY = ctx.logicalH - dockH - (ctx.docked ? 48 : 34);

    SDL_Rect dockBg{dockX, dockY, dockW, dockH};
    drawRoundedRectFilled(ctx.renderer, dockBg, dockH / 2, SDL_Color{16, 20, 32, 215});
    drawRoundedRectOutline(ctx.renderer, dockBg, dockH / 2, 1, SDL_Color{255, 255, 255, 48});

    g_dockAnimX = smoothApproach(g_dockAnimX, static_cast<float>(g_dockIndex), 0.14f, ctx.frameDt);
    const int firstCx = dockX + 18 + slotStep / 2;
    const int iconCy = dockY + dockH / 2;

    if (g_focusZone == 1) {
        const int hlCx = firstCx + static_cast<int>(g_dockAnimX * slotStep);
        const int hlR = ctx.docked ? 30 : 24;
        drawCircleFilled(ctx.renderer, hlCx, iconCy, hlR, SDL_Color{255, 255, 255, 46});
        drawCircleOutline(ctx.renderer, hlCx, iconCy, hlR, 2, SDL_Color{255, 255, 255, 240});

        // Rótulo flutuante branco logo acima do ícone focado
        const char* activeLabel = (g_dockIndex == 6)
            ? (ctx.config.vibrationEnabled ? "Vibracao: Ligada" : "Vibracao: Desligada")
            : kDockLabels[g_dockIndex];
        drawText(ctx.renderer, ctx.fontSmall, activeLabel, hlCx, dockY - 34, SDL_Color{255, 255, 255, 255}, true);
    }

    for (int i = 0; i < dockCount; ++i) {
        const int icx = firstCx + i * slotStep;
        const bool isSel = (g_focusZone == 1 && i == g_dockIndex);
        drawUiIcon(
            ctx.renderer,
            kDockIcons[i],
            icx,
            iconCy,
            ctx.docked ? 26 : 22,
            isSel ? SDL_Color{255, 255, 255, 255} : SDL_Color{185, 194, 212, 220}
        );
    }

    if (!g_statusMsg.empty()) {
        SDL_Rect toast{marginX, cardsY - 64, totalW, 40};
        drawRoundedRectFilled(ctx.renderer, toast, 10, SDL_Color{18, 22, 34, 232});
        drawRoundedRectOutline(ctx.renderer, toast, 10, 1, SDL_Color{255, 255, 255, 120});
        drawText(ctx.renderer, ctx.fontSmall, g_statusMsg, toast.x + 18, toast.y + 9, theme.textPrimary, false, toast.w - 36);
    }

    // 4) Sub-menu Energia em vidro fosco
    if (g_powerMenuOpen) {
        SDL_SetRenderDrawBlendMode(ctx.renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ctx.renderer, 4, 6, 12, 165);
        SDL_Rect dim{0, 0, ctx.logicalW, ctx.logicalH};
        SDL_RenderFillRect(ctx.renderer, &dim);

        const int mw = ctx.docked ? 520 : 440;
        const int mh = 310;
        const int mx = (ctx.logicalW - mw) / 2;
        const int my = (ctx.logicalH - mh) / 2;
        SDL_Rect modal{mx, my, mw, mh};
        drawRoundedRectFilled(ctx.renderer, modal, 22, SDL_Color{18, 23, 36, 240});
        drawRoundedRectOutline(ctx.renderer, modal, 22, 1, SDL_Color{255, 255, 255, 72});
        drawText(ctx.renderer, ctx.fontMedium, "Energia", mx + 28, my + 20, theme.textPrimary);

        for (int i = 0; i < 4; ++i) {
            const bool sel = (i == g_powerSelIndex);
            SDL_Rect item{mx + 20, my + 68 + i * 54, mw - 40, 46};
            drawGlassCard(ctx.renderer, item, 12, sel, theme);
            drawText(ctx.renderer, ctx.fontSmall, kPowerLabels[i], item.x + 18, item.y + 12, sel ? SDL_Color{255, 255, 255, 255} : theme.textMuted);
        }
    }
}

} // namespace sl
