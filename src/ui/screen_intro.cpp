#include "ui/screen_intro.hpp"
#include "ui/text_renderer.hpp"

namespace sl {

void updateAndRenderIntro(AppContext& ctx, u64 kDown) {
    if (ctx.introStartTicks == 0) {
        ctx.introStartTicks = SDL_GetTicks();
    }

    const Uint32 elapsed = SDL_GetTicks() - ctx.introStartTicks;
    if (elapsed >= 1200 || (kDown & HidNpadButton_A)) {
        ctx.currentScreen = ctx.profiles.empty() ? ScreenId::Home : ScreenId::ProfileSelect;
        return;
    }

    SDL_SetRenderDrawColor(ctx.renderer, 12, 16, 24, 255);
    SDL_RenderClear(ctx.renderer);

    const int cx = ctx.logicalW / 2;
    const int cy = ctx.logicalH / 2;

    drawText(
        ctx.renderer,
        ctx.fontLarge,
        "Nintendo Switch",
        cx,
        cy - 54,
        SDL_Color{238, 242, 248, 255},
        true
    );

    SDL_Rect accent{cx - 90, cy + 8, 180, 4};
    SDL_SetRenderDrawColor(ctx.renderer, 230, 57, 70, 255);
    SDL_RenderFillRect(ctx.renderer, &accent);

    drawText(
        ctx.renderer,
        ctx.fontSmall,
        "SwitchLauncher  |  Etapa 1",
        cx,
        cy + 26,
        SDL_Color{150, 162, 182, 255},
        true
    );

    drawText(
        ctx.renderer,
        ctx.fontSmall,
        "(A) Continuar    (+) Sair",
        cx,
        ctx.logicalH - 56,
        SDL_Color{126, 138, 158, 255},
        true
    );
}

} // namespace sl
