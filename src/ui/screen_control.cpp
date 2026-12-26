#include "ui/screen_control.hpp"
#include "audio/audio_manager.hpp"
#include "core/config.hpp"
#include "sistema/qlaunch_installer.hpp"
#include "sistema/system_actions.hpp"
#include "ui/icons.hpp"
#include "ui/screen_settings.hpp"
#include "ui/text_renderer.hpp"
#include "ui/theme.hpp"

#include <cstdio>
#include <string>

namespace sl {

namespace {

int g_selIndex = 0;
bool g_powerMenuOpen = false;
int g_powerSelIndex = 0;
std::string g_statusMsg;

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

} // namespace

void resetControlCenterState() {
    g_selIndex = 0;
    g_powerMenuOpen = false;
    g_powerSelIndex = 0;
    g_statusMsg.clear();
}

void updateAndRenderControlCenter(AppContext& ctx, u64 kDown) {
    const ThemePalette& theme = getTheme(ctx.config.themeIndex);
    constexpr int kItemCount = 9;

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
        } else if (kDown & HidNpadButton_AnyDown) {
            g_selIndex = (g_selIndex + 1) % kItemCount;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
        } else if (kDown & HidNpadButton_AnyUp) {
            g_selIndex = (g_selIndex - 1 + kItemCount) % kItemCount;
            if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
        } else if (kDown & HidNpadButton_A) {
            if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
            std::string err;
            switch (g_selIndex) {
                case 0:
                    ctx.currentScreen = ScreenId::ProfileSelect;
                    return;
                case 1:
                    if (!openSystemAlbum(err)) g_statusMsg = err;
                    break;
                case 2:
                    if (!openSystemControllers(err)) g_statusMsg = err;
                    break;
                case 3:
                    ctx.config.vibrationEnabled = !ctx.config.vibrationEnabled;
                    savePrefs(ctx);
                    if (ctx.config.vibrationEnabled) {
                        triggerVibrationPulse(true, 0.35f, 110);
                        g_statusMsg = "Vibracao HD ativada.";
                    } else {
                        g_statusMsg = "Vibracao HD desativada.";
                    }
                    break;
                case 4:
                    g_powerMenuOpen = true;
                    g_powerSelIndex = 0;
                    break;
                case 5:
                    ctx.returnScreen = ScreenId::ControlCenter;
                    ctx.currentScreen = ScreenId::AudioTheme;
                    return;
                case 6:
                    ctx.returnScreen = ScreenId::ControlCenter;
                    ctx.currentScreen = ScreenId::Diagnostics;
                    return;
                case 7:
                    resetSettingsState(ctx);
                    ctx.returnScreen = ScreenId::ControlCenter;
                    ctx.currentScreen = ScreenId::Settings;
                    return;
                case 8:
                    ctx.running = false;
                    return;
            }
        }
    }

    drawVerticalGradient(ctx.renderer, 0, 0, ctx.logicalW, ctx.logicalH, theme.bgTop, theme.bgBottom);

    const int marginX = ctx.docked ? 84 : 56;
    const int topY = ctx.docked ? 44 : 30;
    drawText(ctx.renderer, ctx.fontLarge, "Central de Controle", marginX, topY, theme.textPrimary);

    // Relógio e bateria no topo direito
    std::string timeStr;
    std::string dateStr;
    formatClockDateTime(ctx, timeStr, dateStr);
    int batPct = -1;
    std::string info = timeStr;
    if (getBatteryPercent(ctx, batPct)) {
        char buf[32]{};
        std::snprintf(buf, sizeof(buf), "  ·  %d%%", batPct);
        info += buf;
    }
    drawText(ctx.renderer, ctx.fontMedium, info, ctx.logicalW - marginX - 180, topY + 6, theme.textMuted);

    const std::string labels[kItemCount] = {
        "Perfis de usuario",
        "Album de capturas",
        "Controles (parear e ordem)",
        ctx.config.vibrationEnabled ? "Vibracao HD: Ligada" : "Vibracao HD: Desligada",
        "Energia (Repouso / Reiniciar / Desligar / Hekate)",
        "Temas e audio",
        "Diagnostico de memoria",
        "Ajustes e modo HOME",
        envIsHomebrew() ? "Sair para hbmenu" : "Encerrar launcher"
    };

    const UiIcon icons[kItemCount] = {
        UiIcon::Controllers,
        UiIcon::Album,
        UiIcon::Controllers,
        UiIcon::Settings,
        UiIcon::Power,
        UiIcon::Audio,
        UiIcon::Memory,
        UiIcon::Settings,
        UiIcon::Power
    };

    const int listY = topY + (ctx.docked ? 86 : 64);
    const int rowH = ctx.docked ? 60 : 46;
    const int gap = 7;
    const int cardW = ctx.logicalW - marginX * 2;

    for (int i = 0; i < kItemCount; ++i) {
        const bool sel = (i == g_selIndex);
        SDL_Rect row{marginX, listY + i * (rowH + gap), cardW, rowH};
        if (sel) drawAmbientGlowRect(ctx.renderer, row, 14, theme.accentGlow);
        drawRoundedRectFilled(ctx.renderer, row, 14, sel ? theme.surfaceActive : theme.surface);
        drawRoundedRectOutline(ctx.renderer, row, 14, sel ? 2 : 1, sel ? theme.accent : theme.border);
        drawUiIcon(ctx.renderer, icons[i], row.x + 30, row.y + rowH / 2, 24, sel ? theme.accent : theme.textMuted);
        drawText(ctx.renderer, ctx.fontSmall, labels[i], row.x + 62, row.y + (rowH - 22) / 2, sel ? theme.textPrimary : theme.textMuted);
    }

    if (!g_statusMsg.empty()) {
        SDL_Rect toast{marginX, ctx.logicalH - 110, cardW, 42};
        drawRoundedRectFilled(ctx.renderer, toast, 10, SDL_Color{18, 26, 40, 235});
        drawRoundedRectOutline(ctx.renderer, toast, 10, 1, theme.accent);
        drawText(ctx.renderer, ctx.fontSmall, g_statusMsg, toast.x + 18, toast.y + 10, theme.textPrimary, false, toast.w - 36);
    }

    int nextX = marginX;
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "A", "Selecionar", nextX, ctx.logicalH - 50, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "B/+", "Voltar", nextX, ctx.logicalH - 50, theme.textMuted, &nextX);

    if (g_powerMenuOpen) {
        SDL_SetRenderDrawBlendMode(ctx.renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ctx.renderer, 0, 0, 0, 155);
        SDL_Rect dim{0, 0, ctx.logicalW, ctx.logicalH};
        SDL_RenderFillRect(ctx.renderer, &dim);

        const int mw = ctx.docked ? 520 : 440;
        const int mh = 310;
        const int mx = (ctx.logicalW - mw) / 2;
        const int my = (ctx.logicalH - mh) / 2;
        SDL_Rect modal{mx, my, mw, mh};
        drawRoundedRectFilled(ctx.renderer, modal, 20, theme.surface);
        drawRoundedRectOutline(ctx.renderer, modal, 20, 2, theme.border);
        drawText(ctx.renderer, ctx.fontMedium, "Energia", mx + 28, my + 20, theme.textPrimary);

        for (int i = 0; i < 4; ++i) {
            const bool sel = (i == g_powerSelIndex);
            SDL_Rect item{mx + 20, my + 68 + i * 54, mw - 40, 46};
            drawRoundedRectFilled(ctx.renderer, item, 12, sel ? theme.surfaceActive : SDL_Color{12, 16, 26, 130});
            if (sel) drawRoundedRectOutline(ctx.renderer, item, 12, 2, theme.accent);
            drawText(ctx.renderer, ctx.fontSmall, kPowerLabels[i], item.x + 18, item.y + 12, sel ? theme.textPrimary : theme.textMuted);
        }
    }
}

} // namespace sl
