#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>
#include <switch.h>

#include "core/app_state.hpp"
#include "sistema/logger.hpp"
#include "sistema/switch_services.hpp"
#include "sistema/title_scanner.hpp"
#include "ui/screen_home.hpp"
#include "ui/screen_intro.hpp"
#include "ui/screen_profile.hpp"
#include "ui/text_renderer.hpp"

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    sl::AppContext ctx{};
    sl::initSwitchServices(ctx);

    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        sl::logError("sdl", std::string("SDL_Init falhou: ") + SDL_GetError());
        sl::shutdownSwitchServices(ctx);
        return 1;
    }

    const int imgFlags = IMG_INIT_JPG | IMG_INIT_PNG;
    if ((IMG_Init(imgFlags) & imgFlags) != imgFlags) {
        sl::logWarn("sdl", std::string("IMG_Init parcial: ") + IMG_GetError());
    }

    if (TTF_Init() < 0) {
        sl::logError("sdl", std::string("TTF_Init falhou: ") + TTF_GetError());
    }

    const int initW = ctx.docked ? 1920 : 1280;
    const int initH = ctx.docked ? 1080 : 720;

    ctx.window = SDL_CreateWindow(
        "SwitchLauncher",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        initW,
        initH,
        SDL_WINDOW_SHOWN
    );
    if (!ctx.window) {
        sl::logError("sdl", std::string("SDL_CreateWindow falhou: ") + SDL_GetError());
        TTF_Quit();
        IMG_Quit();
        SDL_Quit();
        sl::shutdownSwitchServices(ctx);
        return 1;
    }

    ctx.renderer = SDL_CreateRenderer(
        ctx.window,
        -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (!ctx.renderer) {
        sl::logError("sdl", std::string("SDL_CreateRenderer falhou: ") + SDL_GetError());
        SDL_DestroyWindow(ctx.window);
        TTF_Quit();
        IMG_Quit();
        SDL_Quit();
        sl::shutdownSwitchServices(ctx);
        return 1;
    }

    SDL_RenderSetLogicalSize(ctx.renderer, ctx.logicalW, ctx.logicalH);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");

    sl::initSharedFonts(ctx);
    sl::loadUserProfiles(ctx);
    sl::scanAllEntries(ctx);

    ctx.currentScreen = sl::ScreenId::Intro;
    ctx.running = true;

    while (appletMainLoop() && ctx.running) {
        padUpdate(&pad);
        const u64 kDown = padGetButtonsDown(&pad);

        // Permite encerrar com (+) em qualquer tela durante a etapa de validação
        if (kDown & HidNpadButton_Plus) {
            sl::logInfo("app", "Botao (+) pressionado; encerrando");
            ctx.running = false;
            break;
        }

        // Atualiza escala automaticamente se o console entrar ou sair do dock
        sl::refreshOperationMode(ctx);

        switch (ctx.currentScreen) {
            case sl::ScreenId::Intro:
                sl::updateAndRenderIntro(ctx, kDown);
                break;
            case sl::ScreenId::ProfileSelect:
                sl::updateAndRenderProfileSelect(ctx, kDown);
                break;
            case sl::ScreenId::Home:
                sl::updateAndRenderHome(ctx, kDown);
                break;
            case sl::ScreenId::Exit:
                ctx.running = false;
                break;
        }

        SDL_RenderPresent(ctx.renderer);
    }

    // Encerramento em ordem inversa para evitar vazamentos de memória
    sl::destroyUserProfiles(ctx);
    sl::destroySharedFonts(ctx);

    SDL_DestroyRenderer(ctx.renderer);
    ctx.renderer = nullptr;
    SDL_DestroyWindow(ctx.window);
    ctx.window = nullptr;

    TTF_Quit();
    IMG_Quit();
    SDL_Quit();

    sl::shutdownSwitchServices(ctx);
    return 0;
}
