#include "ui/screen_audio_theme.hpp"
#include "audio/audio_manager.hpp"
#include "core/config.hpp"
#include "sistema/logger.hpp"
#include "ui/icons.hpp"
#include "ui/text_renderer.hpp"
#include "ui/theme.hpp"

#include <algorithm>
#include <cstdio>

namespace sl {

namespace {
int g_selectedRow = 0; // 0 = Tema, 1 = Volume BGM, 2 = Volume SFX
} // namespace

void updateAndRenderAudioTheme(AppContext& ctx, u64 kDown) {
    const int kRows = 3;

    if (kDown & HidNpadButton_B) {
        if (ctx.sdmcMounted) {
            std::string err;
            if (!saveConfig(ctx.baseDir, ctx.config, err)) {
                logWarn("config", "Falha ao salvar config.ini: " + err);
            }
        }
        if (ctx.audio) ctx.audio->playSfx(SfxId::Back);
        ctx.currentScreen = ctx.returnScreen;
        return;
    }

    if (kDown & HidNpadButton_AnyDown) {
        g_selectedRow = (g_selectedRow + 1) % kRows;
        if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
    } else if (kDown & HidNpadButton_AnyUp) {
        g_selectedRow = (g_selectedRow - 1 + kRows) % kRows;
        if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
    }

    const int dir = (kDown & HidNpadButton_AnyRight) ? 1 : ((kDown & HidNpadButton_AnyLeft) ? -1 : 0);
    if (dir != 0) {
        if (g_selectedRow == 0) {
            ctx.config.themeIndex = (ctx.config.themeIndex + dir + themeCount()) % themeCount();
            if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
        } else if (g_selectedRow == 1) {
            ctx.config.bgmVolume = std::clamp(ctx.config.bgmVolume + dir * 5, 0, 100);
            if (ctx.audio) ctx.audio->setBgmVolume(ctx.config.bgmVolume);
        } else if (g_selectedRow == 2) {
            ctx.config.sfxVolume = std::clamp(ctx.config.sfxVolume + dir * 5, 0, 100);
            if (ctx.audio) {
                ctx.audio->setSfxVolume(ctx.config.sfxVolume);
                ctx.audio->playSfx(SfxId::Navigate);
            }
        }
    }

    if ((kDown & HidNpadButton_X) && ctx.audio) {
        ctx.audio->playSfx(SfxId::Confirm);
    }

    const ThemePalette& theme = getTheme(ctx.config.themeIndex);
    drawVerticalGradient(ctx.renderer, 0, 0, ctx.logicalW, ctx.logicalH, theme.bgTop, theme.bgBottom);

    const int panelW = ctx.docked ? 860 : 720;
    const int panelH = ctx.docked ? 500 : 420;
    const int px = (ctx.logicalW - panelW) / 2;
    const int py = (ctx.logicalH - panelH) / 2;

    SDL_Rect panel{px, py, panelW, panelH};
    drawRoundedRectFilled(ctx.renderer, panel, 20, theme.surface);
    drawRoundedRectOutline(ctx.renderer, panel, 20, 2, theme.border);

    drawUiIcon(ctx.renderer, UiIcon::Audio, px + 44, py + 48, 28, theme.accent);
    drawText(ctx.renderer, ctx.fontLarge, "Temas e Audio", px + 74, py + 26, theme.textPrimary);

    const int rowX = px + 42;
    const int rowW = panelW - 84;
    const int rowH = ctx.docked ? 98 : 84;
    const int rowGap = 18;
    int curY = py + 110;

    // Linha 0: Tema
    {
        const bool sel = (g_selectedRow == 0);
        SDL_Rect r{rowX, curY, rowW, rowH};
        drawRoundedRectFilled(ctx.renderer, r, 14, sel ? theme.surfaceActive : SDL_Color{12, 18, 28, 170});
        if (sel) drawRoundedRectOutline(ctx.renderer, r, 14, 2, theme.accent);

        drawText(ctx.renderer, ctx.fontMedium, "Tema da interface", rowX + 24, curY + 14, theme.textPrimary);
        char val[96]{};
        std::snprintf(val, sizeof(val), "<  %s (%d/%d)  >", theme.name, ctx.config.themeIndex + 1, themeCount());
        drawText(ctx.renderer, ctx.fontSmall, val, rowX + 24, curY + 52, sel ? theme.accent : theme.textMuted);

        // Amostra de cores dos 4 temas
        for (int t = 0; t < themeCount(); ++t) {
            const ThemePalette& sw = getTheme(t);
            SDL_Rect chip{rowX + rowW - 180 + t * 38, curY + (rowH - 26) / 2, 26, 26};
            drawRoundedRectFilled(ctx.renderer, chip, 13, sw.accent);
            if (t == ctx.config.themeIndex) {
                drawRoundedRectOutline(ctx.renderer, chip, 13, 2, SDL_Color{255, 255, 255, 255});
            }
        }
        curY += rowH + rowGap;
    }

    // Linha 1: BGM / Linha 2: SFX
    const char* labels[2] = {"Musica de fundo (BGM)", "Efeitos sonoros (SFX)"};
    const int vals[2] = {ctx.config.bgmVolume, ctx.config.sfxVolume};

    for (int i = 0; i < 2; ++i) {
        const bool sel = (g_selectedRow == i + 1);
        SDL_Rect r{rowX, curY, rowW, rowH};
        drawRoundedRectFilled(ctx.renderer, r, 14, sel ? theme.surfaceActive : SDL_Color{12, 18, 28, 170});
        if (sel) drawRoundedRectOutline(ctx.renderer, r, 14, 2, theme.accent);

        drawText(ctx.renderer, ctx.fontMedium, labels[i], rowX + 24, curY + 14, theme.textPrimary);
        char pct[16]{};
        std::snprintf(pct, sizeof(pct), "%d%%", vals[i]);
        drawText(ctx.renderer, ctx.fontMedium, pct, rowX + rowW - 96, curY + 14, sel ? theme.accent : theme.textPrimary);

        const int barX = rowX + 24;
        const int barY = curY + rowH - 24;
        const int barW = rowW - 48;
        drawRoundedRectFilled(ctx.renderer, SDL_Rect{barX, barY, barW, 8}, 4, SDL_Color{255, 255, 255, 40});
        const int fillW = (barW * vals[i]) / 100;
        if (fillW > 0) {
            drawRoundedRectFilled(ctx.renderer, SDL_Rect{barX, barY, fillW, 8}, 4, theme.accent);
        }
        curY += rowH + rowGap;
    }

    int nextX = px + 42;
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "<- / ->", "Ajustar", nextX, py + panelH - 46, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "X", "Testar som", nextX, py + panelH - 46, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "B", "Salvar e voltar", nextX, py + panelH - 46, theme.textMuted, &nextX);
}

} // namespace sl
