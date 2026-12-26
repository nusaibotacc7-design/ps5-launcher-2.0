#include "ui/screen_library.hpp"
#include "audio/audio_manager.hpp"
#include "core/config.hpp"
#include "imagens/image_cache.hpp"
#include "imagens/sd_storage.hpp"
#include "sistema/launcher_exec.hpp"
#include "ui/icons.hpp"
#include "ui/keyboard.hpp"
#include "ui/text_renderer.hpp"
#include "ui/theme.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace sl {

namespace {

std::string g_query;
int g_tab = 0; // 0 = Sua Coleção, 1 = Recentes, 2 = Homebrews
int g_selectedIdx = 0;
int g_scrollRow = 0;

bool containsCaseInsensitive(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    auto it = std::search(
        hay.begin(), hay.end(),
        needle.begin(), needle.end(),
        [](unsigned char a, unsigned char b) {
            return std::tolower(a) == std::tolower(b);
        }
    );
    return it != hay.end();
}

bool matchesQuery(const GameEntry& e) {
    if (g_query.empty()) return true;
    if (containsCaseInsensitive(e.name, g_query)) return true;
    if (containsCaseInsensitive(e.author, g_query)) return true;
    if (e.titleId != 0) {
        char hex[24]{};
        std::snprintf(hex, sizeof(hex), "%016lX", static_cast<unsigned long>(e.titleId));
        if (containsCaseInsensitive(hex, g_query)) return true;
    }
    return false;
}

std::vector<const GameEntry*> buildFilteredList(const AppContext& ctx) {
    std::vector<const GameEntry*> out;

    if (g_tab == 1) {
        for (const auto& recKey : ctx.config.recents) {
            for (const auto& t : ctx.titles) {
                if (makeEntryKey(t.titleId, t.path) == recKey && matchesQuery(t)) {
                    out.push_back(&t);
                    break;
                }
            }
            for (const auto& h : ctx.homebrews) {
                if (makeEntryKey(h.titleId, h.path) == recKey && matchesQuery(h)) {
                    out.push_back(&h);
                    break;
                }
            }
        }
        return out;
    }

    if (g_tab == 0) {
        for (const auto& t : ctx.titles) {
            if (matchesQuery(t)) out.push_back(&t);
        }
    }
    for (const auto& h : ctx.homebrews) {
        if (matchesQuery(h)) out.push_back(&h);
    }
    return out;
}

} // namespace

void resetLibraryState() {
    g_query.clear();
    g_tab = 0;
    g_selectedIdx = 0;
    g_scrollRow = 0;
}

void updateAndRenderLibrary(AppContext& ctx, u64 kDown) {
    const ThemePalette& theme = getTheme(ctx.config.themeIndex);
    const float phaseSec = static_cast<float>(SDL_GetTicks()) * 0.001f;

    if (kDown & HidNpadButton_B) {
        if (ctx.audio) ctx.audio->playSfx(SfxId::Back);
        if (ctx.imageCache) {
            ctx.imageCache->clear();
        }
        ctx.currentScreen = ScreenId::Home;
        return;
    }

    if (kDown & HidNpadButton_L) {
        g_tab = (g_tab + 2) % 3;
        g_selectedIdx = 0;
        g_scrollRow = 0;
        if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
    } else if (kDown & HidNpadButton_R) {
        g_tab = (g_tab + 1) % 3;
        g_selectedIdx = 0;
        g_scrollRow = 0;
        if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
    } else if (kDown & HidNpadButton_Y) {
        if (ctx.audio) ctx.audio->playSfx(SfxId::OpenMenu);
        std::string result;
        if (promptNativeKeyboard("Buscar na biblioteca", "Digite nome, autor ou Title ID", g_query, 48, result)) {
            g_query = result;
            g_selectedIdx = 0;
            g_scrollRow = 0;
        }
    } else if (kDown & HidNpadButton_Minus) {
        if (!g_query.empty()) {
            g_query.clear();
            g_selectedIdx = 0;
            g_scrollRow = 0;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Back);
        }
    }

    const std::vector<const GameEntry*> filtered = buildFilteredList(ctx);
    const int total = static_cast<int>(filtered.size());
    const int cols = ctx.docked ? 6 : 5;
    const int visibleRows = ctx.docked ? 3 : 2;

    if (total > 0) {
        g_selectedIdx = std::clamp(g_selectedIdx, 0, total - 1);
        const int prev = g_selectedIdx;
        if (kDown & HidNpadButton_AnyRight) g_selectedIdx = std::min(total - 1, g_selectedIdx + 1);
        if (kDown & HidNpadButton_AnyLeft) g_selectedIdx = std::max(0, g_selectedIdx - 1);
        if (kDown & HidNpadButton_AnyDown) g_selectedIdx = std::min(total - 1, g_selectedIdx + cols);
        if (kDown & HidNpadButton_AnyUp) g_selectedIdx = std::max(0, g_selectedIdx - cols);
        if (g_selectedIdx != prev && ctx.audio) {
            ctx.audio->playSfx(SfxId::Navigate);
        }

        const int selRow = g_selectedIdx / cols;
        if (selRow < g_scrollRow) g_scrollRow = selRow;
        if (selRow >= g_scrollRow + visibleRows) g_scrollRow = selRow - visibleRows + 1;
        g_scrollRow = std::max(0, g_scrollRow);

        if (kDown & HidNpadButton_A) {
            const GameEntry chosen = *filtered[g_selectedIdx];
            pushRecentKey(ctx.config, makeEntryKey(chosen.titleId, chosen.path));
            std::string cfgErr;
            if (ctx.sdmcMounted) saveConfig(ctx.baseDir, ctx.config, cfgErr);
            if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
            std::string launchErr;
            if (!launchEntry(ctx, chosen, launchErr)) {
                showToast(ctx, launchErr, 3600);
            } else if (!ctx.running) {
                return;
            }
        } else if (kDown & HidNpadButton_X) {
            ctx.artworkTarget = *filtered[g_selectedIdx];
            ctx.returnScreen = ScreenId::Library;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
            ctx.currentScreen = ScreenId::Artwork;
            return;
        }
    }

    // Pré-carrega apenas a janela visível na grade
    if (ctx.imageCache && total > 0) {
        std::vector<GameEntry> window;
        const int startIdx = g_scrollRow * cols;
        const int endIdx = std::min(total, startIdx + visibleRows * cols);
        window.reserve(static_cast<size_t>(std::max(0, endIdx - startIdx)));
        for (int i = startIdx; i < endIdx; ++i) {
            window.push_back(*filtered[i]);
        }
        ctx.imageCache->prefetchWindow(
            window,
            std::clamp(g_selectedIdx - startIdx, 0, static_cast<int>(window.size()) - 1),
            0,
            static_cast<int>(window.size())
        );
        ctx.imageCache->pumpUploads(ctx.renderer, 2);
    }

    // Fundo escuro safira com ondas fluidas
    drawVerticalGradient(ctx.renderer, 0, 0, ctx.logicalW, ctx.logicalH, theme.bgTop, theme.bgBottom);
    drawAmbientWaveRibbon(ctx.renderer, ctx.logicalW, ctx.logicalH, phaseSec, theme.accent);

    const int marginX = ctx.docked ? 84 : 52;
    const int contentW = ctx.logicalW - marginX * 2;
    const int headerY = ctx.docked ? 36 : 26;

    drawText(ctx.renderer, ctx.fontLarge, "Biblioteca de Jogos", marginX, headerY, SDL_Color{255, 255, 255, 255});

    // Abas limpas com sublinhado sutil (Sua Coleção | Recentes | Homebrews)
    const int tabY = headerY + (ctx.docked ? 62 : 48);
    static const char* kTabNames[3] = {"Sua Colecao", "Recentes", "Homebrews"};
    int tx = marginX;
    for (int i = 0; i < 3; ++i) {
        const bool active = (g_tab == i);
        drawText(ctx.renderer, ctx.fontSmall, kTabNames[i], tx, tabY, active ? SDL_Color{255, 255, 255, 255} : theme.textMuted);
        int tw = 0;
        TTF_SizeUTF8(ctx.fontSmall, kTabNames[i], &tw, nullptr);
        if (active) {
            SDL_Rect ul{tx, tabY + 28, tw, 3};
            drawRoundedRectFilled(ctx.renderer, ul, 2, SDL_Color{255, 255, 255, 240});
        }
        tx += tw + (ctx.docked ? 42 : 30);
    }

    // Resumo compacto / filtro ativo alinhado à direita das abas
    char countBuf[96]{};
    if (g_query.empty()) {
        std::snprintf(countBuf, sizeof(countBuf), "Todos: %d", total);
    } else {
        std::snprintf(countBuf, sizeof(countBuf), "Filtro: %s (%d)", g_query.c_str(), total);
    }
    int cw = 0;
    TTF_SizeUTF8(ctx.fontSmall, countBuf, &cw, nullptr);
    drawText(ctx.renderer, ctx.fontSmall, countBuf, ctx.logicalW - marginX - cw, tabY, g_query.empty() ? theme.textMuted : SDL_Color{255, 255, 255, 255});

    const int gridTop = tabY + (ctx.docked ? 56 : 44);
    const int gap = ctx.docked ? 24 : 20;
    const int widthCardW = (contentW - (cols - 1) * gap) / cols;
    const int bottomReserve = ctx.docked ? 124 : 96;
    const int maxCardH = (ctx.logicalH - gridTop - bottomReserve) / visibleRows;
    const int heightCardW = maxCardH - 34 - gap;
    const int cardW = std::max(84, std::min(widthCardW, heightCardW));
    const int cardH = cardW + 34;
    const int gridTotalW = cols * cardW + (cols - 1) * gap;
    const int gridStartX = marginX + (contentW - gridTotalW) / 2;

    if (total == 0) {
        drawText(
            ctx.renderer,
            ctx.fontMedium,
            g_query.empty() ? "Nenhum item encontrado nesta aba." : "Nenhum item corresponde a busca atual.",
            ctx.logicalW / 2,
            ctx.logicalH / 2,
            theme.textMuted,
            true
        );
    } else {
        const int startIdx = g_scrollRow * cols;
        const int endIdx = std::min(total, startIdx + visibleRows * cols);
        for (int i = startIdx; i < endIdx; ++i) {
            const int local = i - startIdx;
            const int r = local / cols;
            const int c = local % cols;
            const int x = gridStartX + c * (cardW + gap);
            const int y = gridTop + r * (cardH + gap);
            const bool sel = (i == g_selectedIdx);

            SDL_Rect iconBox{x, y, cardW, cardW};
            drawGlassCard(ctx.renderer, iconBox, 16, sel, theme);

            SDL_Texture* tex = ctx.imageCache
                ? ctx.imageCache->getOrRequest(ImageKind::Icon, *filtered[i])
                : nullptr;
            if (tex) {
                SDL_Rect inner{iconBox.x + 2, iconBox.y + 2, iconBox.w - 4, iconBox.h - 4};
                SDL_RenderCopy(ctx.renderer, tex, nullptr, &inner);
            } else {
                drawUiIcon(ctx.renderer, UiIcon::Artwork, iconBox.x + iconBox.w / 2, iconBox.y + iconBox.h / 2, 34, theme.textMuted);
            }

            drawText(
                ctx.renderer,
                ctx.fontSmall,
                filtered[i]->name,
                x + cardW / 2,
                y + cardW + 8,
                sel ? SDL_Color{255, 255, 255, 255} : theme.textMuted,
                true,
                cardW
            );
        }
    }

    if (!ctx.toastMessage.empty() && SDL_GetTicks() < ctx.toastExpireTicks) {
        SDL_Rect toast{marginX, ctx.logicalH - 108, contentW, 40};
        drawRoundedRectFilled(ctx.renderer, toast, 10, SDL_Color{18, 22, 34, 232});
        drawRoundedRectOutline(ctx.renderer, toast, 10, 1, SDL_Color{255, 255, 255, 130});
        drawText(ctx.renderer, ctx.fontSmall, ctx.toastMessage, toast.x + 18, toast.y + 9, theme.textPrimary, false, toast.w - 36);
    }

    int nextX = marginX;
    const int hy = ctx.logicalH - 48;
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "A", "Jogar", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "X", "Trocar artes", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "L/R", "Abas", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "Y", "Buscar", nextX, hy, theme.textMuted, &nextX);
    if (!g_query.empty()) {
        drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "-", "Limpar", nextX, hy, theme.textMuted, &nextX);
    }
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "B", "Voltar", nextX, hy, theme.textMuted, &nextX);
}

} // namespace sl
