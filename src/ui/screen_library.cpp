#include "ui/screen_library.hpp"
#include "audio/audio_manager.hpp"
#include "imagens/image_cache.hpp"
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

std::vector<const GameEntry*> buildFilteredList(const AppContext& ctx) {
    std::vector<const GameEntry*> out;
    auto matches = [&](const GameEntry& e) {
        if (g_query.empty()) return true;
        if (containsCaseInsensitive(e.name, g_query)) return true;
        if (containsCaseInsensitive(e.author, g_query)) return true;
        if (e.titleId != 0) {
            char hex[24]{};
            std::snprintf(hex, sizeof(hex), "%016lX", static_cast<unsigned long>(e.titleId));
            if (containsCaseInsensitive(hex, g_query)) return true;
        }
        return false;
    };

    for (const auto& t : ctx.titles) {
        if (matches(t)) out.push_back(&t);
    }
    for (const auto& h : ctx.homebrews) {
        if (matches(h)) out.push_back(&h);
    }
    return out;
}

} // namespace

void resetLibraryState() {
    g_query.clear();
    g_selectedIdx = 0;
    g_scrollRow = 0;
}

void updateAndRenderLibrary(AppContext& ctx, u64 kDown) {
    const ThemePalette& theme = getTheme(ctx.config.themeIndex);

    if (kDown & HidNpadButton_B) {
        if (ctx.audio) ctx.audio->playSfx(SfxId::Back);
        // Libera texturas excedentes ao fechar a grade
        if (ctx.imageCache) {
            ctx.imageCache->clear();
        }
        ctx.currentScreen = ScreenId::Home;
        return;
    }

    if (kDown & HidNpadButton_Y) {
        if (ctx.audio) ctx.audio->playSfx(SfxId::OpenMenu);
        std::string result;
        if (promptNativeKeyboard("Buscar na biblioteca", "Digite nome, autor ou Title ID", g_query, 48, result)) {
            g_query = result;
            g_selectedIdx = 0;
            g_scrollRow = 0;
        }
    } else if (kDown & HidNpadButton_X) {
        if (!g_query.empty()) {
            g_query.clear();
            g_selectedIdx = 0;
            g_scrollRow = 0;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Back);
        }
    }

    const std::vector<const GameEntry*> filtered = buildFilteredList(ctx);
    const int total = static_cast<int>(filtered.size());
    const int cols = ctx.docked ? 7 : 5;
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
            // Abre gerenciamento de arte / opções para o item selecionado
            ctx.artworkTarget = *filtered[g_selectedIdx];
            ctx.returnScreen = ScreenId::Library;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
            ctx.currentScreen = ScreenId::Artwork;
            return;
        }
    }

    // Pré-carrega somente a janela visível na grade
    if (ctx.imageCache && total > 0) {
        std::vector<GameEntry> window;
        const int startIdx = g_scrollRow * cols;
        const int endIdx = std::min(total, startIdx + visibleRows * cols);
        window.reserve(static_cast<size_t>(std::max(0, endIdx - startIdx)));
        for (int i = startIdx; i < endIdx; ++i) {
            window.push_back(*filtered[i]);
        }
        ctx.imageCache->prefetchWindow(window, std::clamp(g_selectedIdx - startIdx, 0, static_cast<int>(window.size()) - 1), 0, static_cast<int>(window.size()));
        ctx.imageCache->pumpUploads(ctx.renderer, 2);
    }

    drawVerticalGradient(ctx.renderer, 0, 0, ctx.logicalW, ctx.logicalH, theme.bgTop, theme.bgBottom);

    const int marginX = ctx.docked ? 84 : 54;
    const int contentW = ctx.logicalW - marginX * 2;

    drawUiIcon(ctx.renderer, UiIcon::Library, marginX + 16, ctx.docked ? 64 : 50, 26, theme.accent);
    char headerTitle[96]{};
    std::snprintf(headerTitle, sizeof(headerTitle), "Biblioteca Completa (%d)", total);
    drawText(ctx.renderer, ctx.fontLarge, headerTitle, marginX + 46, ctx.docked ? 38 : 26, theme.textPrimary);

    // Barra de busca instantânea
    const int searchY = ctx.docked ? 112 : 88;
    SDL_Rect searchBar{marginX, searchY, contentW, ctx.docked ? 56 : 48};
    drawRoundedRectFilled(ctx.renderer, searchBar, 14, theme.surface);
    drawRoundedRectOutline(ctx.renderer, searchBar, 14, 1, g_query.empty() ? theme.border : theme.accent);
    drawUiIcon(ctx.renderer, UiIcon::Search, searchBar.x + 28, searchBar.y + searchBar.h / 2, 22, theme.textMuted);

    const std::string searchText = g_query.empty()
        ? "Pressione (Y) para buscar por nome, autor ou Title ID..."
        : ("Filtro: " + g_query);
    drawText(
        ctx.renderer,
        ctx.fontSmall,
        searchText,
        searchBar.x + 56,
        searchBar.y + (searchBar.h - 22) / 2,
        g_query.empty() ? theme.textMuted : theme.textPrimary,
        false,
        searchBar.w - 80
    );

    const int gridTop = searchY + (ctx.docked ? 84 : 72);
    const int gap = ctx.docked ? 24 : 20;
    const int cardW = (contentW - (cols - 1) * gap) / cols;
    const int cardH = cardW + 36;

    if (total == 0) {
        drawText(
            ctx.renderer,
            ctx.fontMedium,
            "Nenhum item corresponde a busca atual.",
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
            const int x = marginX + c * (cardW + gap);
            const int y = gridTop + r * (cardH + gap);
            const bool sel = (i == g_selectedIdx);

            SDL_Rect iconBox{x, y, cardW, cardW};
            if (sel) {
                drawAmbientGlowRect(ctx.renderer, iconBox, 18, theme.accentGlow);
            }
            drawRoundedRectFilled(ctx.renderer, iconBox, 16, theme.surface);

            SDL_Texture* tex = ctx.imageCache
                ? ctx.imageCache->getOrRequest(ImageKind::Icon, *filtered[i])
                : nullptr;
            if (tex) {
                SDL_Rect inner{iconBox.x + 4, iconBox.y + 4, iconBox.w - 8, iconBox.h - 8};
                SDL_RenderCopy(ctx.renderer, tex, nullptr, &inner);
            } else {
                drawUiIcon(ctx.renderer, UiIcon::Artwork, iconBox.x + iconBox.w / 2, iconBox.y + iconBox.h / 2, 34, theme.textMuted);
            }

            if (sel) {
                drawRoundedRectOutline(ctx.renderer, iconBox, 16, 3, theme.accent);
            } else {
                drawRoundedRectOutline(ctx.renderer, iconBox, 16, 1, SDL_Color{255, 255, 255, 36});
            }

            drawText(
                ctx.renderer,
                ctx.fontSmall,
                filtered[i]->name,
                x + cardW / 2,
                y + cardW + 8,
                sel ? theme.textPrimary : theme.textMuted,
                true,
                cardW
            );
        }
    }

    int nextX = marginX;
    const int hy = ctx.logicalH - 52;
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "A", "Trocar artes", nextX, hy, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "Y", "Buscar", nextX, hy, theme.textMuted, &nextX);
    if (!g_query.empty()) {
        drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "X", "Limpar busca", nextX, hy, theme.textMuted, &nextX);
    }
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "B", "Voltar", nextX, hy, theme.textMuted, &nextX);
}

} // namespace sl
