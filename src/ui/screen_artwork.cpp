#include "ui/screen_artwork.hpp"
#include "audio/audio_manager.hpp"
#include "imagens/image_cache.hpp"
#include "imagens/image_processor.hpp"
#include "imagens/sd_storage.hpp"
#include "rede/http_client.hpp"
#include "rede/steamgriddb.hpp"
#include "sistema/logger.hpp"
#include "ui/icons.hpp"
#include "ui/keyboard.hpp"
#include "ui/text_renderer.hpp"
#include "ui/theme.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <dirent.h>
#include <mutex>
#include <sys/stat.h>
#include <thread>
#include <vector>

namespace sl {

namespace {

enum class ArtworkSourceMode {
    SteamGridDb,
    LocalSd
};

struct LocalFileItem {
    std::string name;
    std::string path;
};

constexpr size_t kMaxArtworkDownloadBytes = 4U * 1024U * 1024U;

ImageKind g_kind = ImageKind::Icon;
ArtworkSourceMode g_source = ArtworkSourceMode::SteamGridDb;
std::string g_searchQuery;
int g_page = 0;
bool g_hasMore = false;
int g_selectedIdx = 0;
std::string g_statusText;
std::string g_errorText;
std::string g_boundKey;

std::vector<SgdbGame> g_sgdbGames;
int64_t g_activeGameId = 0;
std::string g_activeGameName;
std::vector<SgdbAsset> g_sgdbAssets;
std::vector<LocalFileItem> g_localFiles;

std::atomic<bool> g_busy{false};
std::atomic<bool> g_cancel{false};
std::thread g_worker;
std::mutex g_stateMutex;

// Resultado de download pendente para aplicar na thread principal
struct PendingRefresh {
    bool active = false;
    bool ok = false;
    ImageKind kind = ImageKind::Icon;
    std::string entryKey;
    std::string message;
};
PendingRefresh g_pendingRefresh{};

bool isImageExtension(const std::string& name) {
    const size_t dot = name.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string ext = name.substr(dot);
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".webp" || ext == ".bmp";
}

void joinWorker() {
    if (g_worker.joinable()) {
        g_cancel.store(true);
        g_worker.join();
    }
    g_busy.store(false);
    g_cancel.store(false);
}

void scanLocalDir(const std::string& dirPath, std::vector<LocalFileItem>& out) {
    DIR* dir = opendir(dirPath.c_str());
    if (!dir) return;
    while (out.size() < 48) {
        struct dirent* ent = readdir(dir);
        if (!ent) break;
        if (!ent->d_name || ent->d_name[0] == '.') continue;
        const std::string name(ent->d_name);
        if (!isImageExtension(name)) continue;
        const std::string full = dirPath + "/" + name;
        struct stat st{};
        if (stat(full.c_str(), &st) == 0 && S_ISREG(st.st_mode)) {
            out.push_back(LocalFileItem{name, full});
        }
    }
    closedir(dir);
}

void refreshLocalFiles(const AppContext& ctx) {
    g_localFiles.clear();
    if (!ctx.sdmcMounted) {
        g_errorText = "Cartao SD indisponivel.";
        return;
    }
    scanLocalDir(ctx.baseDir + "/custom/" + imageKindFolder(g_kind), g_localFiles);
    scanLocalDir(ctx.baseDir + "/imports", g_localFiles);
    if (g_localFiles.empty()) {
        g_errorText = "Coloque PNG/JPG/WebP em sdmc:/switch/SwitchLauncher/custom/" + std::string(imageKindFolder(g_kind)) + "/";
    } else {
        g_errorText.clear();
        g_statusText = std::to_string(g_localFiles.size()) + " imagem(ns) encontrada(s) no SD.";
    }
    g_selectedIdx = 0;
}

void startSgdbSearch(const AppContext& ctx, int64_t gameIdOverride, int page) {
    joinWorker();
    const std::string apiKey = ctx.config.steamGridDbApiKey;
    const std::string query = g_searchQuery;
    const ImageKind kind = g_kind;
    g_busy.store(true);
    g_cancel.store(false);
    g_errorText.clear();
    g_statusText = (gameIdOverride > 0) ? "Buscando artes no SteamGridDB..." : "Pesquisando jogo no SteamGridDB...";
    g_page = page;

    g_worker = std::thread([apiKey, query, kind, gameIdOverride, page]() {
        std::vector<SgdbGame> games;
        int64_t chosenId = gameIdOverride;
        std::string chosenName;
        SgdbPageResult pageRes{};
        std::string err;

        if (chosenId <= 0) {
            if (!sgdbSearchGames(apiKey, query, games, err, &g_cancel)) {
                std::lock_guard<std::mutex> lock(g_stateMutex);
                g_errorText = err;
                g_statusText.clear();
                g_sgdbAssets.clear();
                g_hasMore = false;
                g_busy.store(false);
                return;
            }
            chosenId = games[0].id;
            chosenName = games[0].name;
        }

        const bool ok = sgdbFetchAssets(apiKey, chosenId, kind, page, pageRes, err, &g_cancel);
        std::lock_guard<std::mutex> lock(g_stateMutex);
        if (!games.empty()) g_sgdbGames = std::move(games);
        g_activeGameId = chosenId;
        if (!chosenName.empty()) g_activeGameName = chosenName;
        if (ok) {
            g_sgdbAssets = std::move(pageRes.items);
            g_hasMore = pageRes.hasMore;
            g_selectedIdx = 0;
            g_errorText.clear();
            g_statusText = "Pagina " + std::to_string(page + 1) + " carregada (" + std::to_string(g_sgdbAssets.size()) + " itens).";
        } else {
            g_sgdbAssets.clear();
            g_hasMore = false;
            g_errorText = err;
            g_statusText.clear();
        }
        g_busy.store(false);
    });
}

void startApplyRemoteAsset(const AppContext& ctx, const SgdbAsset& asset) {
    joinWorker();
    const std::string baseDir = ctx.baseDir;
    const ImageKind kind = g_kind;
    const std::string entryKey = makeEntryKey(ctx.artworkTarget.titleId, ctx.artworkTarget.path);
    const std::string url = asset.url;

    g_busy.store(true);
    g_cancel.store(false);
    g_errorText.clear();
    g_statusText = "Baixando e validando arte em arquivo temporario...";

    g_worker = std::thread([baseDir, kind, entryKey, url]() {
        const HttpResponse resp = httpGet(url, "", kMaxArtworkDownloadBytes, &g_cancel);
        std::string err;
        bool ok = false;

        if (!resp.ok()) {
            err = resp.error;
        } else {
            DecodedImage decoded{};
            if (!decodeAndResizeImage(resp.body.data(), resp.body.size(), kind, decoded, err)) {
                err = "Decodificacao falhou: " + err;
            } else {
                const std::vector<uint8_t> slpx = encodeSlpx(decoded);
                if (slpx.empty()) {
                    err = "Falha ao converter arte para cache SLPX";
                } else {
                    const std::string cachePath = buildCachePath(baseDir, kind, entryKey);
                    ok = writeFileAtomic(cachePath, slpx.data(), slpx.size(), true, true, err);
                }
            }
        }

        std::lock_guard<std::mutex> lock(g_stateMutex);
        g_pendingRefresh.active = true;
        g_pendingRefresh.ok = ok;
        g_pendingRefresh.kind = kind;
        g_pendingRefresh.entryKey = entryKey;
        g_pendingRefresh.message = ok ? "Arte aplicada e salva no cache do SD!" : err;
        g_busy.store(false);
    });
}

void startApplyLocalFile(const AppContext& ctx, const LocalFileItem& file) {
    joinWorker();
    const std::string baseDir = ctx.baseDir;
    const ImageKind kind = g_kind;
    const std::string entryKey = makeEntryKey(ctx.artworkTarget.titleId, ctx.artworkTarget.path);
    const std::string srcPath = file.path;

    g_busy.store(true);
    g_cancel.store(false);
    g_errorText.clear();
    g_statusText = "Convertendo imagem do SD e salvando em cache...";

    g_worker = std::thread([baseDir, kind, entryKey, srcPath]() {
        std::vector<uint8_t> raw;
        std::string err;
        bool ok = false;

        if (!readFileBounded(srcPath, kMaxArtworkDownloadBytes, raw, err)) {
            err = "Falha ao ler arquivo do SD: " + err;
        } else {
            DecodedImage decoded{};
            if (!decodeAndResizeImage(raw.data(), raw.size(), kind, decoded, err)) {
                err = "Falha ao decodificar/redimensionar: " + err;
            } else {
                const std::vector<uint8_t> slpx = encodeSlpx(decoded);
                if (slpx.empty()) {
                    err = "Falha ao serializar cache SLPX";
                } else {
                    const std::string cachePath = buildCachePath(baseDir, kind, entryKey);
                    ok = writeFileAtomic(cachePath, slpx.data(), slpx.size(), true, true, err);
                }
            }
        }

        std::lock_guard<std::mutex> lock(g_stateMutex);
        g_pendingRefresh.active = true;
        g_pendingRefresh.ok = ok;
        g_pendingRefresh.kind = kind;
        g_pendingRefresh.entryKey = entryKey;
        g_pendingRefresh.message = ok ? "Imagem do SD aplicada com sucesso!" : err;
        g_busy.store(false);
    });
}

const char* kindDisplayName(ImageKind kind) {
    switch (kind) {
        case ImageKind::Icon: return "Capa / Icone";
        case ImageKind::Logo: return "Logo";
        case ImageKind::Hero: return "Fundo (Hero)";
    }
    return "Capa / Icone";
}

} // namespace

void releaseArtworkResources() {
    joinWorker();
    std::lock_guard<std::mutex> lock(g_stateMutex);
    g_sgdbGames.clear();
    g_sgdbAssets.clear();
    g_localFiles.clear();
    g_activeGameId = 0;
    g_activeGameName.clear();
    g_errorText.clear();
    g_statusText.clear();
    g_boundKey.clear();
    g_pendingRefresh = PendingRefresh{};
}

void updateAndRenderArtwork(AppContext& ctx, u64 kDown) {
    const ThemePalette& theme = getTheme(ctx.config.themeIndex);
    const std::string entryKey = makeEntryKey(ctx.artworkTarget.titleId, ctx.artworkTarget.path);

    if (g_boundKey != entryKey) {
        releaseArtworkResources();
        g_boundKey = entryKey;
        g_searchQuery = ctx.artworkTarget.name;
        g_kind = ImageKind::Icon;
        g_source = ctx.config.steamGridDbApiKey.empty()
            ? ArtworkSourceMode::LocalSd
            : ArtworkSourceMode::SteamGridDb;
        if (g_source == ArtworkSourceMode::LocalSd) {
            refreshLocalFiles(ctx);
        } else {
            startSgdbSearch(ctx, 0, 0);
        }
    }

    // Consome conclusão do worker na thread principal
    {
        PendingRefresh pr{};
        {
            std::lock_guard<std::mutex> lock(g_stateMutex);
            if (g_pendingRefresh.active) {
                pr = g_pendingRefresh;
                g_pendingRefresh.active = false;
            }
        }
        if (pr.active) {
            if (pr.ok) {
                if (ctx.imageCache) {
                    ctx.imageCache->invalidate(pr.kind, pr.entryKey);
                }
                g_errorText.clear();
                g_statusText = pr.message;
                showToast(ctx, pr.message);
                if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
            } else {
                g_errorText = pr.message;
                g_statusText.clear();
                if (ctx.audio) ctx.audio->playSfx(SfxId::Error);
            }
        }
    }

    // Voltar libera imediatamente recursos e resultados da rede
    if (kDown & HidNpadButton_B) {
        releaseArtworkResources();
        if (ctx.audio) ctx.audio->playSfx(SfxId::Back);
        ctx.currentScreen = ctx.returnScreen;
        return;
    }

    const bool busy = g_busy.load();

    // Trocar tipo de arte: Capa / Logo / Fundo (L/R)
    if (!busy && (kDown & (HidNpadButton_L | HidNpadButton_R))) {
        const int dir = (kDown & HidNpadButton_R) ? 1 : -1;
        g_kind = static_cast<ImageKind>((static_cast<int>(g_kind) + dir + 3) % 3);
        g_selectedIdx = 0;
        if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
        if (g_source == ArtworkSourceMode::LocalSd) {
            refreshLocalFiles(ctx);
        } else {
            startSgdbSearch(ctx, g_activeGameId, 0);
        }
    }

    // Alternar origem SteamGridDB / Cartão SD (Minus)
    if (!busy && (kDown & HidNpadButton_Minus)) {
        g_source = (g_source == ArtworkSourceMode::SteamGridDb)
            ? ArtworkSourceMode::LocalSd
            : ArtworkSourceMode::SteamGridDb;
        g_selectedIdx = 0;
        if (ctx.audio) ctx.audio->playSfx(SfxId::OpenMenu);
        if (g_source == ArtworkSourceMode::LocalSd) {
            refreshLocalFiles(ctx);
        } else {
            startSgdbSearch(ctx, g_activeGameId, 0);
        }
    }

    // Nova busca / Tentar novamente (Y)
    if (!busy && (kDown & HidNpadButton_Y)) {
        if (g_source == ArtworkSourceMode::SteamGridDb) {
            std::string newQuery;
            if (promptNativeKeyboard("Buscar no SteamGridDB", "Digite o nome do jogo", g_searchQuery, 48, newQuery) && !newQuery.empty()) {
                g_searchQuery = newQuery;
                startSgdbSearch(ctx, 0, 0);
            } else if (!g_errorText.empty()) {
                startSgdbSearch(ctx, g_activeGameId, g_page);
            }
        } else {
            refreshLocalFiles(ctx);
        }
    }

    // Paginação SteamGridDB (ZL / ZR)
    if (!busy && g_source == ArtworkSourceMode::SteamGridDb) {
        if ((kDown & HidNpadButton_ZR) && g_hasMore) {
            startSgdbSearch(ctx, g_activeGameId, g_page + 1);
        } else if ((kDown & HidNpadButton_ZL) && g_page > 0) {
            startSgdbSearch(ctx, g_activeGameId, g_page - 1);
        }
    }

    // Restaurar imagem original (X)
    if (!busy && (kDown & HidNpadButton_X)) {
        const std::string cachePath = buildCachePath(ctx.baseDir, g_kind, entryKey);
        std::string err;
        if (hasOriginalBackup(cachePath)) {
            if (restoreOriginalFile(cachePath, err)) {
                if (ctx.imageCache) ctx.imageCache->invalidate(g_kind, entryKey);
                showToast(ctx, "Imagem original restaurada!");
                g_statusText = "Imagem original restaurada!";
                g_errorText.clear();
                if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
            } else {
                g_errorText = err;
                if (ctx.audio) ctx.audio->playSfx(SfxId::Error);
            }
        } else {
            // Remove apenas o cache derivado para permitir regenerar ícone nativo
            std::remove(cachePath.c_str());
            if (ctx.imageCache) ctx.imageCache->invalidate(g_kind, entryKey);
            showToast(ctx, "Cache limpo; icone nativo sera recarregado.");
            g_statusText = "Cache limpo para regeneracao do icone nativo.";
            if (ctx.audio) ctx.audio->playSfx(SfxId::Back);
        }
    }

    // Navegação e aplicação (A) — copia dados sob lock e inicia worker fora do lock para evitar deadlock
    {
        bool triggerRemote = false;
        bool triggerLocal = false;
        SgdbAsset selectedRemote{};
        LocalFileItem selectedLocal{};

        {
            std::lock_guard<std::mutex> lock(g_stateMutex);
            const int total = (g_source == ArtworkSourceMode::SteamGridDb)
                ? static_cast<int>(g_sgdbAssets.size())
                : static_cast<int>(g_localFiles.size());

            if (!busy && total > 0) {
                g_selectedIdx = std::clamp(g_selectedIdx, 0, total - 1);
                if (kDown & HidNpadButton_AnyDown) {
                    g_selectedIdx = (g_selectedIdx + 1) % total;
                    if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
                } else if (kDown & HidNpadButton_AnyUp) {
                    g_selectedIdx = (g_selectedIdx - 1 + total) % total;
                    if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
                } else if (kDown & HidNpadButton_A) {
                    if (g_source == ArtworkSourceMode::SteamGridDb) {
                        selectedRemote = g_sgdbAssets[g_selectedIdx];
                        triggerRemote = true;
                    } else {
                        selectedLocal = g_localFiles[g_selectedIdx];
                        triggerLocal = true;
                    }
                }
            }
        }

        if (triggerRemote) {
            startApplyRemoteAsset(ctx, selectedRemote);
        } else if (triggerLocal) {
            startApplyLocalFile(ctx, selectedLocal);
        }
    }

    if (ctx.imageCache) {
        ctx.imageCache->pumpUploads(ctx.renderer, 1);
    }

    // Renderização
    drawVerticalGradient(ctx.renderer, 0, 0, ctx.logicalW, ctx.logicalH, theme.bgTop, theme.bgBottom);

    const int marginX = ctx.docked ? 84 : 54;
    const int contentW = ctx.logicalW - marginX * 2;

    drawUiIcon(ctx.renderer, UiIcon::Artwork, marginX + 16, ctx.docked ? 56 : 44, 26, theme.accent);
    drawText(ctx.renderer, ctx.fontLarge, "Artes: " + ctx.artworkTarget.name, marginX + 46, ctx.docked ? 30 : 20, theme.textPrimary, false, contentW - 320);

    // Abas Capa / Logo / Fundo
    int tabX = marginX;
    const int tabY = ctx.docked ? 98 : 78;
    const ImageKind kinds[3] = {ImageKind::Icon, ImageKind::Logo, ImageKind::Hero};
    for (int i = 0; i < 3; ++i) {
        const bool active = (g_kind == kinds[i]);
        SDL_Rect tRect{tabX, tabY, ctx.docked ? 210 : 178, 42};
        drawRoundedRectFilled(ctx.renderer, tRect, 12, active ? theme.surfaceActive : theme.surface);
        if (active) drawRoundedRectOutline(ctx.renderer, tRect, 12, 2, theme.accent);
        drawText(ctx.renderer, ctx.fontSmall, kindDisplayName(kinds[i]), tRect.x + tRect.w / 2, tRect.y + 9, active ? theme.textPrimary : theme.textMuted, true);
        tabX += tRect.w + 14;
    }

    const char* sourceLabel = (g_source == ArtworkSourceMode::SteamGridDb)
        ? "Origem: SteamGridDB"
        : "Origem: Cartao SD";
    drawText(ctx.renderer, ctx.fontSmall, sourceLabel, ctx.logicalW - marginX - 210, tabY + 10, theme.accent);

    // Status / erro exato
    const int infoY = tabY + 56;
    std::string statusCopy;
    std::string errorCopy;
    {
        std::lock_guard<std::mutex> lock(g_stateMutex);
        statusCopy = g_statusText;
        errorCopy = g_errorText;
    }

    if (!errorCopy.empty()) {
        SDL_Rect errBox{marginX, infoY, contentW, 48};
        drawRoundedRectFilled(ctx.renderer, errBox, 10, SDL_Color{76, 20, 28, 220});
        drawRoundedRectOutline(ctx.renderer, errBox, 10, 1, SDL_Color{230, 57, 70, 255});
        drawText(ctx.renderer, ctx.fontSmall, errorCopy, marginX + 18, infoY + 13, SDL_Color{255, 220, 224, 255}, false, contentW - 36);
    } else if (!statusCopy.empty()) {
        drawText(ctx.renderer, ctx.fontSmall, statusCopy, marginX, infoY + 12, theme.textMuted, false, contentW);
    }

    // Lista de artes disponíveis
    const int listTop = infoY + 64;
    const int rowH = 54;
    const int visible = ctx.docked ? 9 : 6;

    std::lock_guard<std::mutex> lock(g_stateMutex);
    const int total = (g_source == ArtworkSourceMode::SteamGridDb)
        ? static_cast<int>(g_sgdbAssets.size())
        : static_cast<int>(g_localFiles.size());

    if (total > 0) {
        const int scroll = std::max(0, std::min(g_selectedIdx - visible / 2, total - visible));
        const int endIdx = std::min(total, scroll + visible);
        for (int i = scroll; i < endIdx; ++i) {
            const int y = listTop + (i - scroll) * (rowH + 8);
            const bool sel = (i == g_selectedIdx);
            SDL_Rect row{marginX, y, contentW, rowH};
            drawRoundedRectFilled(ctx.renderer, row, 12, sel ? theme.surfaceActive : theme.surface);
            if (sel) drawRoundedRectOutline(ctx.renderer, row, 12, 2, theme.accent);

            if (g_source == ArtworkSourceMode::SteamGridDb) {
                const auto& a = g_sgdbAssets[i];
                char line[160]{};
                std::snprintf(
                    line,
                    sizeof(line),
                    "#%lld   %dx%d   %s",
                    static_cast<long long>(a.id),
                    a.width,
                    a.height,
                    a.mime.empty() ? "imagem" : a.mime.c_str()
                );
                drawText(ctx.renderer, ctx.fontSmall, line, marginX + 20, y + 16, sel ? theme.textPrimary : theme.textMuted, false, contentW - 40);
            } else {
                drawText(ctx.renderer, ctx.fontSmall, g_localFiles[i].name, marginX + 20, y + 16, sel ? theme.textPrimary : theme.textMuted, false, contentW - 40);
            }
        }
    }

    int nextX = marginX;
    const int hy = ctx.logicalH - 50;
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "A", "Aplicar", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "L/R", "Tipo", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "-", "Origem", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "Y", "Buscar/Tentar", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "X", "Restaurar", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "B", "Voltar", nextX, hy, theme.textMuted, &nextX);
}

} // namespace sl
