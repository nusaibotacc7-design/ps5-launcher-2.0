#include "ui/screen_recovery.hpp"
#include "audio/audio_manager.hpp"
#include "sistema/logger.hpp"
#include "sistema/qlaunch_installer.hpp"
#include "sistema/recovery_logic.hpp"
#include "sistema/system_actions.hpp"
#include "ui/icons.hpp"
#include "ui/text_renderer.hpp"
#include "ui/theme.hpp"

#include <string>

namespace sl {

namespace {

int g_selIndex = 0;
std::string g_statusMsg;

const char* kRecoveryItems[6] = {
    "Tentar iniciar normalmente",
    "Desinstalar modo HOME (0100000000001000)",
    "Reiniciar no Hekate",
    "Reiniciar console",
    "Desligar console",
    "Sair para hbmenu"
};

} // namespace

void resetRecoveryState() {
    g_selIndex = 0;
    g_statusMsg.clear();
}

void updateAndRenderRecovery(AppContext& ctx, u64 kDown) {
    const ThemePalette& theme = getTheme(ctx.config.themeIndex);
    constexpr int kCount = 6;

    if (kDown & HidNpadButton_AnyDown) {
        g_selIndex = (g_selIndex + 1) % kCount;
        if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
    } else if (kDown & HidNpadButton_AnyUp) {
        g_selIndex = (g_selIndex - 1 + kCount) % kCount;
        if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
    } else if (kDown & HidNpadButton_A) {
        if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
        std::string err;
        switch (g_selIndex) {
            case 0:
                if (ctx.sdmcMounted) {
                    resetBootAttemptsFile(getBootSentinelPath(ctx.baseDir));
                    ctx.bootSentinelCleared = true;
                }
                ctx.recoveryMode = false;
                ctx.currentScreen = ScreenId::Intro;
                ctx.introStartTicks = SDL_GetTicks();
                return;
            case 1:
                if (uninstallQlaunch(err)) {
                    g_statusMsg = err;
                } else {
                    g_statusMsg = err;
                }
                break;
            case 2:
                if (!rebootToHekate(err)) g_statusMsg = err;
                break;
            case 3:
                if (!requestSystemReboot(ctx, err)) g_statusMsg = err;
                break;
            case 4:
                if (!requestSystemShutdown(ctx, err)) g_statusMsg = err;
                break;
            case 5:
                ctx.running = false;
                return;
        }
    }

    // Fundo escuro de alto contraste para modo de segurança
    drawVerticalGradient(
        ctx.renderer,
        0,
        0,
        ctx.logicalW,
        ctx.logicalH,
        SDL_Color{12, 16, 24, 255},
        SDL_Color{6, 8, 14, 255}
    );

    const int mx = ctx.docked ? 180 : 96;
    const int my = ctx.docked ? 110 : 62;
    const int cardW = ctx.logicalW - mx * 2;

    drawText(ctx.renderer, ctx.fontLarge, "Modo de Recuperacao", mx, my, SDL_Color{255, 198, 92, 255});
    drawText(
        ctx.renderer,
        ctx.fontSmall,
        ctx.recoveryReason.empty()
            ? "Recuperacao acionada. Escolha uma acao segura abaixo."
            : ctx.recoveryReason,
        mx,
        my + 52,
        theme.textMuted,
        false,
        cardW
    );

    const bool installed = ctx.sdmcMounted && isQlaunchInstalled();
    drawText(
        ctx.renderer,
        ctx.fontSmall,
        installed
            ? "Status modo HOME (0100000000001000): Instalado"
            : "Status modo HOME (0100000000001000): Nao instalado",
        mx,
        my + 84,
        installed ? SDL_Color{120, 224, 150, 255} : theme.textMuted
    );

    const int listY = my + 132;
    for (int i = 0; i < kCount; ++i) {
        const bool sel = (i == g_selIndex);
        SDL_Rect row{mx, listY + i * 58, cardW, 48};
        drawRoundedRectFilled(
            ctx.renderer,
            row,
            12,
            sel ? SDL_Color{34, 48, 72, 255} : SDL_Color{18, 24, 36, 220}
        );
        if (sel) {
            drawRoundedRectOutline(ctx.renderer, row, 12, 2, SDL_Color{255, 198, 92, 255});
        }
        drawText(
            ctx.renderer,
            ctx.fontSmall,
            kRecoveryItems[i],
            row.x + 22,
            row.y + 13,
            sel ? theme.textPrimary : theme.textMuted
        );
    }

    if (!g_statusMsg.empty()) {
        SDL_Rect box{mx, listY + kCount * 58 + 18, cardW, 46};
        drawRoundedRectFilled(ctx.renderer, box, 10, SDL_Color{26, 32, 46, 240});
        drawRoundedRectOutline(ctx.renderer, box, 10, 1, SDL_Color{255, 198, 92, 200});
        drawText(ctx.renderer, ctx.fontSmall, g_statusMsg, box.x + 18, box.y + 12, theme.textPrimary, false, box.w - 36);
    }

    int nextX = mx;
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "A", "Executar", nextX, ctx.logicalH - 52, theme.textMuted, &nextX);
    drawSwitchButtonHint(ctx.renderer, ctx.fontSmall, "D-Pad", "Selecionar", nextX, ctx.logicalH - 52, theme.textMuted, &nextX);
}

} // namespace sl
