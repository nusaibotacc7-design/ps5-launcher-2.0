#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>
#include <switch.h>

#include "audio/audio_manager.hpp"
#include "core/app_state.hpp"
#include "core/config.hpp"
#include "imagens/image_cache.hpp"
#include "rede/http_client.hpp"
#include "sistema/logger.hpp"
#include "sistema/recovery_logic.hpp"
#include "sistema/switch_services.hpp"
#include "sistema/system_actions.hpp"
#include "sistema/title_scanner.hpp"
#include "ui/animations.hpp"
#include "ui/screen_artwork.hpp"
#include "ui/screen_audio_theme.hpp"
#include "ui/screen_control.hpp"
#include "ui/screen_diag.hpp"
#include "ui/screen_home.hpp"
#include "ui/screen_intro.hpp"
#include "ui/screen_library.hpp"
#include "ui/screen_lock.hpp"
#include "ui/screen_profile.hpp"
#include "ui/screen_recovery.hpp"
#include "ui/screen_settings.hpp"
#include "ui/text_renderer.hpp"

namespace {

volatile bool g_resumedFromFocusLoss = false;
AppletFocusState g_lastFocusState = AppletFocusState_InFocus;

void onAppletHook(AppletHookType hook, void* param) {
    (void)param;
    if (hook == AppletHookType_OnFocusState) {
        const AppletFocusState cur = appletGetFocusState();
        if (g_lastFocusState != AppletFocusState_InFocus && cur == AppletFocusState_InFocus) {
            g_resumedFromFocusLoss = true;
        }
        g_lastFocusState = cur;
    }
}

} // namespace

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    sl::AppContext ctx{};
    sl::initSwitchServices(ctx);
    sl::initExtraSystemServices(ctx);
    ctx.config = sl::loadConfig(ctx.baseDir);

    // Lê combinação segura de recuperação no boot (L + R + ZL + ZR) e sentinela de falhas
    padUpdate(&pad);
    const u64 bootHeld = padGetButtons(&pad);
    constexpr u64 kRecoveryCombo = HidNpadButton_L | HidNpadButton_R | HidNpadButton_ZL | HidNpadButton_ZR;
    const bool comboHeld = ((bootHeld & kRecoveryCombo) == kRecoveryCombo);
    const int bootAttempts = ctx.sdmcMounted
        ? sl::incrementBootAttemptsFile(sl::getBootSentinelPath(ctx.baseDir))
        : 0;
    if (sl::shouldEnterRecovery(bootAttempts, comboHeld, sl::kRecoveryBootThreshold)) {
        ctx.recoveryMode = true;
        ctx.recoveryReason = comboHeld
            ? "Combinacao L+R+ZL+ZR detectada na inicializacao."
            : "Falhas consecutivas de boot detectadas (" + std::to_string(bootAttempts) + " tentativas).";
        sl::logWarn("recovery", ctx.recoveryReason);
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0) {
        sl::logError("sdl", std::string("SDL_Init falhou: ") + SDL_GetError());
        sl::shutdownExtraSystemServices(ctx);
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
        sl::shutdownExtraSystemServices(ctx);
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
        sl::shutdownExtraSystemServices(ctx);
        sl::shutdownSwitchServices(ctx);
        return 1;
    }

    SDL_RenderSetLogicalSize(ctx.renderer, ctx.logicalW, ctx.logicalH);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");

    sl::initSharedFonts(ctx);
    sl::loadUserProfiles(ctx);
    sl::scanAllEntries(ctx);

    sl::AudioManager audio;
    audio.init(ctx.baseDir, ctx.sdmcMounted, ctx.config.sfxVolume, ctx.config.bgmVolume);
    ctx.audio = &audio;

    sl::ImageCache imageCache(ctx.sdmcMounted, ctx.nsReady);
    ctx.imageCache = &imageCache;
    imageCache.start();

    sl::httpInit();

    AppletHookCookie hookCookie{};
    g_lastFocusState = appletGetFocusState();
    appletHook(&hookCookie, onAppletHook, nullptr);
    ctx.lastClockEpoch = sl::readCurrentClockEpoch(ctx);

    sl::FrameClock clock;
    if (ctx.recoveryMode) {
        sl::resetRecoveryState();
        ctx.currentScreen = sl::ScreenId::Recovery;
    } else {
        ctx.currentScreen = sl::ScreenId::Intro;
    }
    ctx.running = true;

    while (appletMainLoop() && ctx.running) {
        ctx.frameDt = clock.tick();
        padUpdate(&pad);
        const u64 kDown = padGetButtonsDown(&pad);

        // Detecta retorno do modo de repouso via salto do relógio ou hook de foco
        const uint64_t nowEpoch = sl::readCurrentClockEpoch(ctx);
        const bool clockJumped = sl::isSleepClockJump(ctx.lastClockEpoch, nowEpoch, sl::kDefaultSleepClockJumpSec);
        ctx.lastClockEpoch = nowEpoch;
        if (g_resumedFromFocusLoss || clockJumped) {
            g_resumedFromFocusLoss = false;
            if (ctx.config.lockScreenEnabled &&
                !ctx.recoveryMode &&
                ctx.currentScreen != sl::ScreenId::Intro &&
                ctx.currentScreen != sl::ScreenId::LockScreen) {
                sl::resetLockScreenState(ctx);
                ctx.currentScreen = sl::ScreenId::LockScreen;
                sl::logInfo("sleep", clockJumped ? "Tela de bloqueio acionada por salto de relogio" : "Tela de bloqueio acionada ao retomar foco");
            }
        }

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
            case sl::ScreenId::Library:
                sl::updateAndRenderLibrary(ctx, kDown);
                break;
            case sl::ScreenId::Artwork:
                sl::updateAndRenderArtwork(ctx, kDown);
                break;
            case sl::ScreenId::AudioTheme:
                sl::updateAndRenderAudioTheme(ctx, kDown);
                break;
            case sl::ScreenId::Diagnostics:
                sl::updateAndRenderDiag(ctx, kDown);
                break;
            case sl::ScreenId::ControlCenter:
                sl::updateAndRenderControlCenter(ctx, kDown);
                break;
            case sl::ScreenId::LockScreen:
                sl::updateAndRenderLockScreen(ctx, kDown);
                break;
            case sl::ScreenId::Settings:
                sl::updateAndRenderSettings(ctx, kDown);
                break;
            case sl::ScreenId::Recovery:
                sl::updateAndRenderRecovery(ctx, kDown);
                break;
            case sl::ScreenId::Exit:
                ctx.running = false;
                break;
        }

        SDL_RenderPresent(ctx.renderer);

        // Zera o sentinela de tentativas após o primeiro frame renderizado com sucesso (fora de recuperação)
        if (!ctx.bootSentinelCleared && !ctx.recoveryMode && ctx.sdmcMounted) {
            sl::resetBootAttemptsFile(sl::getBootSentinelPath(ctx.baseDir));
            ctx.bootSentinelCleared = true;
        }
    }

    appletUnhook(&hookCookie);

    // Encerra todas as worker threads ANTES de destruir renderer/áudio/rede/libnx
    sl::releaseArtworkResources();
    imageCache.shutdown();
    ctx.imageCache = nullptr;

    audio.shutdown();
    ctx.audio = nullptr;

    sl::httpShutdown();

    sl::destroyUserProfiles(ctx);
    sl::destroySharedFonts(ctx);

    SDL_DestroyRenderer(ctx.renderer);
    ctx.renderer = nullptr;
    SDL_DestroyWindow(ctx.window);
    ctx.window = nullptr;

    TTF_Quit();
    IMG_Quit();
    SDL_Quit();

    sl::shutdownExtraSystemServices(ctx);
    sl::shutdownSwitchServices(ctx);
    return 0;
}
