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
#include "ui/theme.hpp"

#include <algorithm>
#include <atomic>
#include <string>

namespace {

std::atomic<bool> g_resumeHookTriggered{false};

void onAppletHook(AppletHookType hook, void* param) {
    (void)param;
    if (hook == AppletHookType_OnResume) {
        g_resumeHookTriggered.store(true, std::memory_order_relaxed);
    }
}

bool isRecoveryComboHeld(u64 kHeld) {
    constexpr u64 kCombo =
        HidNpadButton_L | HidNpadButton_R | HidNpadButton_ZL | HidNpadButton_ZR;
    return (kHeld & kCombo) == kCombo;
}

void drawToastOverlay(sl::AppContext& ctx) {
    if (ctx.toastMessage.empty() || !ctx.fontSmall) {
        return;
    }
    if (SDL_GetTicks() >= ctx.toastExpireTicks) {
        ctx.toastMessage.clear();
        return;
    }

    const sl::ThemePalette& theme = sl::getTheme(ctx.config.themeIndex);
    int tw = 0;
    int th = 0;
    TTF_SizeUTF8(ctx.fontSmall, ctx.toastMessage.c_str(), &tw, &th);
    int boxW = std::min(ctx.logicalW - 96, std::max(260, tw + 44));
    int boxH = 44;
    SDL_Rect box{(ctx.logicalW - boxW) / 2, ctx.logicalH - 76, boxW, boxH};

    sl::drawRoundedRectFilled(ctx.renderer, box, 12, SDL_Color{12, 18, 30, 232});
    sl::drawRoundedRectOutline(ctx.renderer, box, 12, 1, SDL_Color{255, 255, 255, 110});
    sl::drawText(
        ctx.renderer,
        ctx.fontSmall,
        ctx.toastMessage,
        box.x + box.w / 2,
        box.y + (box.h - th) / 2,
        theme.textPrimary,
        true,
        box.w - 24
    );
}

void enterLockScreenIfEnabled(sl::AppContext& ctx) {
    if (!ctx.config.lockScreenEnabled || ctx.recoveryMode) {
        return;
    }
    if (ctx.currentScreen == sl::ScreenId::LockScreen ||
        ctx.currentScreen == sl::ScreenId::Intro ||
        ctx.currentScreen == sl::ScreenId::Recovery) {
        return;
    }
    ctx.wokeFromSleep = true;
    ctx.returnScreen = ctx.currentScreen;
    sl::resetLockScreenState(ctx);
    ctx.currentScreen = sl::ScreenId::LockScreen;
}

} // namespace

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    sl::AppContext ctx{};
    sl::initSwitchServices(ctx);
    ctx.isQlaunchMode = envIsNso();
    sl::initExtraSystemServices(ctx);

    ctx.config = sl::loadConfig(ctx.baseDir);

    // Configura leitura inicial de controles (usada também para detectar combo de recuperação)
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad{};
    padInitializeDefault(&pad);
    padUpdate(&pad);
    const u64 initialHeld = padGetButtons(&pad);

    // Sentinela de boot seguro (Etapa 6)
    const std::string sentinelPath = sl::getBootSentinelPath(ctx.baseDir);
    const int bootAttempts = ctx.sdmcMounted ? sl::incrementBootAttemptsFile(sentinelPath) : 0;
    const bool comboHeld = isRecoveryComboHeld(initialHeld);
    if (sl::shouldEnterRecovery(bootAttempts, comboHeld)) {
        ctx.recoveryMode = true;
        ctx.recoveryReason = comboHeld
            ? "Combo de seguranca L+R+ZL+ZR mantido durante a inicializacao."
            : "Foram detectadas falhas consecutivas de inicializacao.";
        sl::resetRecoveryState();
        ctx.currentScreen = sl::ScreenId::Recovery;
        sl::logWarn("recovery", ctx.recoveryReason);
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        sl::logError("sdl", std::string("SDL_Init falhou: ") + SDL_GetError());
        sl::shutdownExtraSystemServices(ctx);
        sl::shutdownSwitchServices(ctx);
        return 1;
    }

    const int imgFlags = IMG_INIT_PNG | IMG_INIT_JPG | IMG_INIT_WEBP;
    if ((IMG_Init(imgFlags) & (IMG_INIT_PNG | IMG_INIT_JPG)) != (IMG_INIT_PNG | IMG_INIT_JPG)) {
        sl::logWarn("sdl", std::string("IMG_Init parcial: ") + IMG_GetError());
    }

    if (TTF_Init() != 0) {
        sl::logError("sdl", std::string("TTF_Init falhou: ") + TTF_GetError());
        IMG_Quit();
        SDL_Quit();
        sl::shutdownExtraSystemServices(ctx);
        sl::shutdownSwitchServices(ctx);
        return 1;
    }

    sl::httpInit();

    ctx.window = SDL_CreateWindow(
        "SwitchLauncher",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        ctx.logicalW,
        ctx.logicalH,
        SDL_WINDOW_FULLSCREEN
    );
    if (!ctx.window) {
        sl::logError("sdl", std::string("SDL_CreateWindow falhou: ") + SDL_GetError());
        sl::httpShutdown();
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
        ctx.renderer = SDL_CreateRenderer(ctx.window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!ctx.renderer) {
        sl::logError("sdl", std::string("SDL_CreateRenderer falhou: ") + SDL_GetError());
        SDL_DestroyWindow(ctx.window);
        ctx.window = nullptr;
        sl::httpShutdown();
        TTF_Quit();
        IMG_Quit();
        SDL_Quit();
        sl::shutdownExtraSystemServices(ctx);
        sl::shutdownSwitchServices(ctx);
        return 1;
    }

    SDL_RenderSetLogicalSize(ctx.renderer, ctx.logicalW, ctx.logicalH);
    SDL_SetRenderDrawBlendMode(ctx.renderer, SDL_BLENDMODE_BLEND);

    sl::initSharedFonts(ctx);
    sl::loadUserProfiles(ctx);
    sl::scanAllEntries(ctx);

    sl::AudioManager audioManager;
    audioManager.init(ctx.baseDir, ctx.sdmcMounted, ctx.config.sfxVolume, ctx.config.bgmVolume);
    ctx.audio = &audioManager;

    sl::ImageCache imageCache(ctx.sdmcMounted, ctx.nsReady);
    imageCache.start();
    ctx.imageCache = &imageCache;

    AppletHookCookie hookCookie{};
    appletHook(&hookCookie, onAppletHook, &ctx);

    ctx.introStartTicks = SDL_GetTicks();
    ctx.lastClockEpoch = sl::readCurrentClockEpoch(ctx);
    Uint32 lastFrameTicks = ctx.introStartTicks;
    Uint32 lastClockPollTicks = ctx.introStartTicks;

    while (appletMainLoop() && ctx.running) {
        SDL_Event ev{};
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                ctx.running = false;
            }
        }
        if (!ctx.running) {
            break;
        }

        const Uint32 nowTicks = SDL_GetTicks();
        float dt = static_cast<float>(nowTicks - lastFrameTicks) / 1000.0f;
        lastFrameTicks = nowTicks;
        ctx.frameDt = std::clamp(dt, 0.001f, 0.05f);

        sl::refreshOperationMode(ctx);

        // Retorno do repouso via evento do sistema ou salto do relógio
        if (g_resumeHookTriggered.exchange(false, std::memory_order_relaxed)) {
            enterLockScreenIfEnabled(ctx);
            ctx.lastClockEpoch = sl::readCurrentClockEpoch(ctx);
        } else if (nowTicks - lastClockPollTicks >= 1000U) {
            lastClockPollTicks = nowTicks;
            const uint64_t nowEpoch = sl::readCurrentClockEpoch(ctx);
            if (sl::isSleepClockJump(ctx.lastClockEpoch, nowEpoch)) {
                enterLockScreenIfEnabled(ctx);
            }
            if (nowEpoch > 0) {
                ctx.lastClockEpoch = nowEpoch;
            }
        }

        // Limpa sentinela quando a sessão permanece estável em Home/Perfil
        if (!ctx.bootSentinelCleared &&
            ctx.sdmcMounted &&
            !ctx.recoveryMode &&
            (ctx.currentScreen == sl::ScreenId::Home || ctx.currentScreen == sl::ScreenId::ProfileSelect) &&
            (nowTicks - ctx.introStartTicks >= 3000U)) {
            sl::resetBootAttemptsFile(sentinelPath);
            ctx.bootSentinelCleared = true;
        }

        padUpdate(&pad);
        const u64 kDown = padGetButtonsDown(&pad);

        if (ctx.imageCache) {
            ctx.imageCache->pumpUploads(ctx.renderer, 2);
        }

        SDL_SetRenderDrawColor(ctx.renderer, 4, 10, 22, 255);
        SDL_RenderClear(ctx.renderer);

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

        drawToastOverlay(ctx);
        SDL_RenderPresent(ctx.renderer);
    }

    if (!ctx.bootSentinelCleared && ctx.sdmcMounted && !ctx.recoveryMode) {
        sl::resetBootAttemptsFile(sentinelPath);
        ctx.bootSentinelCleared = true;
    }

    appletUnhook(&hookCookie);
    sl::releaseArtworkResources();

    ctx.imageCache = nullptr;
    imageCache.shutdown();

    ctx.audio = nullptr;
    audioManager.shutdown();

    sl::destroyUserProfiles(ctx);
    sl::clearTextCache();
    sl::destroySharedFonts(ctx);

    SDL_DestroyRenderer(ctx.renderer);
    ctx.renderer = nullptr;
    SDL_DestroyWindow(ctx.window);
    ctx.window = nullptr;

    sl::httpShutdown();
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();

    sl::shutdownExtraSystemServices(ctx);
    sl::shutdownSwitchServices(ctx);
    return 0;
}
