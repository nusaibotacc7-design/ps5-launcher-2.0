#include "ui/screen_lock.hpp"
#include "audio/audio_manager.hpp"
#include "sistema/system_actions.hpp"
#include "ui/icons.hpp"
#include "ui/text_renderer.hpp"
#include "ui/theme.hpp"

#include <cstdio>
#include <string>

namespace sl {

namespace {

constexpr Uint32 kTapResetMs = 2200;

} // namespace

void resetLockScreenState(AppContext& ctx) {
    ctx.lockUnlockTaps = 0;
    ctx.lockLastTapTicks = SDL_GetTicks();
}

void updateAndRenderLockScreen(AppContext& ctx, u64 kDown) {
    const ThemePalette& theme = getTheme(ctx.config.themeIndex);
    const Uint32 nowTicks = SDL_GetTicks();

    if (ctx.lockUnlockTaps > 0 && (nowTicks - ctx.lockLastTapTicks) > kTapResetMs) {
        ctx.lockUnlockTaps = 0;
    }

    if (kDown & HidNpadButton_A) {
        ++ctx.lockUnlockTaps;
        ctx.lockLastTapTicks = nowTicks;
        if (ctx.audio) ctx.audio->playSfx(SfxId::Navigate);
        triggerVibrationPulse(ctx.config.vibrationEnabled, 0.18f, 45);
        if (ctx.lockUnlockTaps >= 3) {
            if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
            ctx.lockUnlockTaps = 0;
            ctx.currentScreen = ScreenId::Home;
            return;
        }
    } else if (kDown & HidNpadButton_Plus) {
        if (ctx.audio) ctx.audio->playSfx(SfxId::Confirm);
        ctx.lockUnlockTaps = 0;
        ctx.currentScreen = ScreenId::Home;
        return;
    }

    drawVerticalGradient(ctx.renderer, 0, 0, ctx.logicalW, ctx.logicalH, theme.bgTop, theme.bgBottom);
    drawAmbientWaveRibbon(ctx.renderer, ctx.logicalW, ctx.logicalH, static_cast<float>(nowTicks) * 0.001f, theme.accent);

    // Painel central limpo estilo Switch
    const int cw = ctx.docked ? 620 : 500;
    const int ch = ctx.docked ? 430 : 350;
    const int cx = (ctx.logicalW - cw) / 2;
    const int cy = (ctx.logicalH - ch) / 2;

    SDL_Rect panel{cx, cy, cw, ch};
    drawAmbientGlowRect(ctx.renderer, panel, 28, theme.accentGlow);
    drawRoundedRectFilled(ctx.renderer, panel, 28, theme.surface);
    drawRoundedRectOutline(ctx.renderer, panel, 28, 2, theme.border);

    std::string timeStr;
    std::string dateStr;
    formatClockDateTime(ctx, timeStr, dateStr);

    drawText(ctx.renderer, ctx.fontLarge, timeStr, ctx.logicalW / 2, cy + 44, theme.textPrimary, true);
    drawText(ctx.renderer, ctx.fontMedium, dateStr, ctx.logicalW / 2, cy + 102, theme.textMuted, true);

    // Status de bateria e modo
    int batPct = -1;
    std::string statusLine = ctx.docked ? "Modo TV (Dock)" : "Modo Portatil";
    if (getBatteryPercent(ctx, batPct)) {
        char buf[32]{};
        std::snprintf(buf, sizeof(buf), "  ·  Bateria %d%%", batPct);
        statusLine += buf;
    }
    drawText(ctx.renderer, ctx.fontSmall, statusLine, ctx.logicalW / 2, cy + 148, theme.textMuted, true);

    // Avatar do perfil ativo
    if (!ctx.profiles.empty()) {
        const auto& user = ctx.profiles[ctx.selectedProfileIndex];
        const int avSize = ctx.docked ? 76 : 64;
        SDL_Rect av{ctx.logicalW / 2 - avSize / 2, cy + 190, avSize, avSize};
        if (user.avatar) {
            SDL_RenderCopy(ctx.renderer, user.avatar, nullptr, &av);
        } else {
            drawRoundedRectFilled(ctx.renderer, av, avSize / 2, theme.surfaceActive);
        }
        drawRoundedRectOutline(ctx.renderer, av, avSize / 2, 2, theme.accent);
        drawText(ctx.renderer, ctx.fontSmall, user.nickname, ctx.logicalW / 2, av.y + avSize + 10, theme.textPrimary, true);
    }

    // Indicador de desbloqueio (3 toques em A)
    const int dotY = cy + ch - 82;
    const int dotGap = 32;
    for (int i = 0; i < 3; ++i) {
        const bool filled = (i < ctx.lockUnlockTaps);
        SDL_Rect dot{ctx.logicalW / 2 - dotGap + i * dotGap - 8, dotY, 16, 16};
        drawRoundedRectFilled(ctx.renderer, dot, 8, filled ? theme.accent : SDL_Color{255, 255, 255, 55});
    }

    drawText(
        ctx.renderer,
        ctx.fontSmall,
        "Pressione A tres vezes para desbloquear (ou +)",
        ctx.logicalW / 2,
        cy + ch - 46,
        theme.textMuted,
        true
    );
}

} // namespace sl
