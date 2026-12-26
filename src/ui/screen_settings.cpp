#include "ui/screen_settings.hpp"
#include "audio/audio_manager.hpp"
#include "core/config.hpp"
#include "imagens/image_cache.hpp"
#include "sistema/qlaunch_installer.hpp"
#include "sistema/system_actions.hpp"
#include "ui/icons.hpp"
#include "ui/text_renderer.hpp"
#include "ui/theme.hpp"

#include <cstdio>
#include <string>

namespace sl {

namespace {

int g_selIndex = 0;
bool g_confirmUninstall = false;
std::string g_fwVersion = "...";
std::string g_hekatePath;
bool g_qlaunchInstalled = false;
bool g_stagingAvailable = false;
std::string g_statusMsg;

void refreshStatus(AppContext& ctx) {
    g_fwVersion = getFirmwareVersionString();
    g_hekatePath = ctx.sdmcMounted ? findHekatePayloadPath() : "";
    g_qlaunchInstalled = ctx.sdmcMounted && isQlaunchInstalled();
    g_stagingAvailable = ctx.sdmcMounted && hasQlaunchStagingPackage();
}

void savePrefs(AppContext& ctx) {
    if (!ctx.sdmcMounted) return;
    std::string err;
    if (!saveConfig(ctx.baseDir, ctx.config, err)) {
        g_statusMsg = err;
    }
}

} // namespace

void resetSettingsState(AppContext& ctx) {
    g_selIndex = 0;
    g_confirmUninstall = false;
    g_statusMsg.clear();
    refreshStatus(ctx);
}

void updateAndRenderSettings(AppContext& ctx, u64 kDown) {
    const ThemePalette& theme = getTheme(ctx.config.themeIndex);
    constexpr int kCount = 7;

    if (kDown & HidNpadButton_B) {
        if (g_confirmUninstall) {
            g_confirmUninstall = false;
            g_statusMsg = "Desinstalacao cancelada.";
            if (ctx.audio) ctx.audio->playSfx(SfxId::Back);
        } else {
            if (ctx.audio) ctx.audio->playSfx(SfxId::Back);
            ctx.currentScreen = ctx.returnScreen;
            return;
        }
    } else if (kDown & HidNpadButton_AnyDown) {
        g_selIndex = (g_selIndex + 1) % kCount;
        g_confirmUninstall = false;
        if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
    } else if (kDown & HidNpadButton_AnyUp) {
        g_selIndex = (g_selIndex - 1 + kCount) % kCount;
        g_confirmUninstall = false;
        if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
    } else if (kDown & HidNpadButton_A) {
        if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
        std::string msg;
        switch (g_selIndex) {
            case 0:
                ctx.returnScreen = ScreenId::Settings;
                ctx.currentScreen = ScreenId::AudioTheme;
                return;
            case 1:
                ctx.config.lockScreenEnabled = !ctx.config.lockScreenEnabled;
                savePrefs(ctx);
                g_statusMsg = ctx.config.lockScreenEnabled
                    ? "Tela de bloqueio ao acordar ativada."
                    : "Tela de bloqueio ao acordar desativada.";
                break;
            case 2:
                ctx.config.vibrationEnabled = !ctx.config.vibrationEnabled;
                savePrefs(ctx);
                if (ctx.config.vibrationEnabled) {
                    triggerVibrationPulse(true, 0.35f, 110);
                    g_statusMsg = "Vibracao HD ativada.";
                } else {
                    g_statusMsg = "Vibracao HD desativada.";
                }
                break;
            case 3:
                installQlaunchFromSd(msg);
                g_statusMsg = msg;
                refreshStatus(ctx);
                break;
            case 4:
                if (!g_confirmUninstall) {
                    g_confirmUninstall = true;
                    g_statusMsg = "Pressione A novamente para confirmar desinstalacao do modo HOME.";
                } else {
                    g_confirmUninstall = false;
                    uninstallQlaunch(msg);
                    g_statusMsg = msg;
                    refreshStatus(ctx);
                }
                break;
            case 5:
                if (!rebootToHekate(msg)) {
                    g_statusMsg = msg;
                }
                break;
            case 6:
                if (ctx.imageCache) ctx.imageCache->clear();
                clearTextCache();
                g_statusMsg = "Caches de imagens e texto liberados.";
                break;
        }
    }

    drawVerticalGradient(ctx.renderer, 0, 0, ctx.logicalW, ctx.logicalH, theme.bgTop, theme.bgBottom);

    const int marginX = ctx.docked ? 84 : 56;
    const int topY = ctx.docked ? 44 : 30;
    const int cardW = ctx.logicalW - marginX * 2;
    drawText(ctx.renderer, ctx.fontLarge, "Ajustes e Modo HOME", marginX, topY, theme.textPrimary);

    // Painel de diagnóstico resumido do sistema
    SDL_Rect infoBox{marginX, topY + (ctx.docked ? 68 : 54), cardW, ctx.docked ? 104 : 88};
    drawRoundedRectFilled(ctx.renderer, infoBox, 14, theme.surface);
    drawRoundedRectOutline(ctx.renderer, infoBox, 14, 1, theme.border);

    int batPct = -1;
    std::string batStr = getBatteryPercent(ctx, batPct) ? (std::to_string(batPct) + "%") : "N/D";
    const std::string line1 = "Firmware: " + g_fwVersion
        + "   ·   Bateria: " + batStr
        + "   ·   Execucao: " + (ctx.isQlaunchMode ? "HOME (qlaunch)" : "Homebrew (.nro)");
    const std::string line2 = std::string("Modo HOME (0100000000001000): ")
        + (g_qlaunchInstalled ? "Instalado" : "Nao instalado")
        + "   ·   Pacote SD: " + (g_stagingAvailable ? "Encontrado" : "Ausente")
        + "   ·   Hekate: " + (g_hekatePath.empty() ? "Nao encontrado" : "OK");

    drawText(ctx.renderer, ctx.fontSmall, line1, infoBox.x + 20, infoBox.y + 18, theme.textPrimary, false, infoBox.w - 40);
    drawText(ctx.renderer, ctx.fontSmall, line2, infoBox.x + 20, infoBox.y + (ctx.docked ? 56 : 48), theme.textMuted, false, infoBox.w - 40);

    const std::string items[kCount] = {
        "Temas e audio",
        ctx.config.lockScreenEnabled ? "Tela de bloqueio ao acordar: Ligada" : "Tela de bloqueio ao acordar: Desligada",
        ctx.config.vibrationEnabled ? "Vibracao HD: Ligada" : "Vibracao HD: Desligada",
        "Instalar modo HOME (qlaunch/exefs.nsp)",
        g_confirmUninstall ? "Confirmar: desinstalar modo HOME agora" : "Desinstalar modo HOME (0100000000001000)",
        "Reiniciar no Hekate",
        "Limpar caches de memoria"
    };

    const int listY = infoBox.y + infoBox.h + 22;
    const int rowH = ctx.docked ? 56 : 46;
    const int gap = 8;

    for (int i = 0; i < kCount; ++i) {
        const bool sel = (i == g_selIndex);
        SDL_Rect row{marginX, listY + i * (rowH + gap), cardW, rowH};
        if (sel) drawAmbientGlowRect(ctx.renderer, row, 12, theme.accentGlow);
        drawRoundedRectFilled(ctx.renderer, row, 12, sel ? theme.surfaceActive : theme.surface);
        const SDL_Color outline = (i == 4 && g_confirmUninstall)
            ? SDL_Color{255, 110, 110, 255}
            : (sel ? theme.accent : theme.border);
        drawRoundedRectOutline(ctx.renderer, row, 12, sel ? 2 : 1, outline);
        drawText(ctx.renderer, ctx.fontSmall, items[i], row.x + 22, row.y + (rowH - 22) / 2, sel ? theme.textPrimary : theme.textMuted);
    }

    if (!g_statusMsg.empty()) {
        SDL_Rect toast{marginX, ctx.logicalH - 110, cardW, 42};
        drawRoundedRectFilled(ctx.renderer, toast, 10, SDL_Color{18, 26, 40, 235});
        drawRoundedRectOutline(ctx.renderer, toast, 10, 1, theme.accent);
        drawText(ctx.renderer, ctx.fontSmall, g_statusMsg, toast.x + 18, toast.y + 10, theme.textPrimary, false, toast.w - 36);
    }

    int nextX = marginX;
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "A", "Selecionar", nextX, ctx.logicalH - 50, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "B", "Voltar", nextX, ctx.logicalH - 50, theme.textMuted, &nextX);
}

} // namespace sl
