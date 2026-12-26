#include "sistema/switch_services.hpp"
#include "core/memory_budget.hpp"
#include "sistema/logger.hpp"

#include <SDL2/SDL_image.h>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

namespace sl {

namespace {

SDL_Texture* loadAvatarTexture(
    SDL_Renderer* renderer,
    AccountUid uid,
    int* outW,
    int* outH
) {
    if (outW) *outW = 0;
    if (outH) *outH = 0;
    if (!renderer) return nullptr;

    AccountProfile profile{};
    Result rc = accountGetProfile(&profile, uid);
    if (R_FAILED(rc)) {
        logResult("account", "accountGetProfile", rc);
        return nullptr;
    }

    u32 imageSize = 0;
    rc = accountProfileGetImageSize(&profile, &imageSize);
    if (R_FAILED(rc) || imageSize == 0) {
        logResult("account", "accountProfileGetImageSize", rc);
        accountProfileClose(&profile);
        return nullptr;
    }

    // Limite defensivo para evitar alocações anômalas em caso de metadado inválido
    if (imageSize > 1024U * 1024U) {
        logWarn("account", "Avatar acima de 1 MiB ignorado por seguranca");
        accountProfileClose(&profile);
        return nullptr;
    }

    std::vector<u8> jpegBuf(imageSize);
    u32 loadedSize = 0;
    rc = accountProfileLoadImage(&profile, jpegBuf.data(), imageSize, &loadedSize);
    accountProfileClose(&profile);

    if (R_FAILED(rc) || loadedSize == 0) {
        logResult("account", "accountProfileLoadImage", rc);
        return nullptr;
    }

    SDL_RWops* rw = SDL_RWFromConstMem(jpegBuf.data(), static_cast<int>(loadedSize));
    if (!rw) {
        logError("account", std::string("SDL_RWFromConstMem falhou: ") + SDL_GetError());
        return nullptr;
    }

    SDL_Surface* surface = IMG_Load_RW(rw, 1);
    if (!surface) {
        logError("account", std::string("IMG_Load_RW falhou ao decodificar avatar: ") + IMG_GetError());
        return nullptr;
    }

    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surface);
    if (!tex) {
        logError("account", std::string("SDL_CreateTextureFromSurface falhou: ") + SDL_GetError());
    } else {
        if (outW) *outW = surface->w;
        if (outH) *outH = surface->h;
    }
    SDL_FreeSurface(surface);
    return tex;
}

} // namespace

bool ensureLauncherDirectories(bool sdmcAvailable) {
    if (!sdmcAvailable) return false;
    mkdir("sdmc:/switch", 0777);
    mkdir("sdmc:/switch/SwitchLauncher", 0777);
    mkdir("sdmc:/switch/SwitchLauncher/logs", 0777);
    mkdir("sdmc:/switch/SwitchLauncher/cache", 0777);
    mkdir("sdmc:/switch/SwitchLauncher/cache/icons", 0777);
    mkdir("sdmc:/switch/SwitchLauncher/cache/logos", 0777);
    mkdir("sdmc:/switch/SwitchLauncher/cache/hero", 0777);
    mkdir("sdmc:/switch/SwitchLauncher/custom", 0777);
    mkdir("sdmc:/switch/SwitchLauncher/custom/icons", 0777);
    mkdir("sdmc:/switch/SwitchLauncher/custom/logos", 0777);
    mkdir("sdmc:/switch/SwitchLauncher/custom/hero", 0777);
    mkdir("sdmc:/switch/SwitchLauncher/audio", 0777);
    return true;
}

void initSwitchServices(AppContext& ctx) {
    // Em modo homebrew (.nro) o libnx já monta sdmc:; em qlaunch é necessário montar explicitamente
    if (envIsHomebrew()) {
        ctx.sdmcMounted = true;
    } else {
        int res = fsdevMountSdmc();
        ctx.sdmcMounted = (res == 0);
    }

    ensureLauncherDirectories(ctx.sdmcMounted);
    loggerInit(ctx.sdmcMounted);
    logInfo("sistema", envIsHomebrew() ? "Executando em modo Homebrew (.nro)" : "Executando em modo Menu HOME (qlaunch)");

    Result rc = plInitialize(PlServiceType_User);
    if (R_SUCCEEDED(rc)) {
        ctx.plReady = true;
    } else {
        logResult("sistema", "plInitialize(User)", rc);
    }

    rc = setInitialize();
    if (R_SUCCEEDED(rc)) {
        ctx.setReady = true;
    } else {
        logResult("sistema", "setInitialize", rc);
    }

    rc = timeInitialize();
    if (R_SUCCEEDED(rc)) {
        ctx.timeReady = true;
    } else {
        logResult("sistema", "timeInitialize", rc);
    }

    rc = nsInitialize();
    if (R_SUCCEEDED(rc)) {
        ctx.nsReady = true;
    } else {
        logResult("sistema", "nsInitialize", rc);
    }

    // Tenta modo System (qlaunch) e faz fallback para Application (hbmenu .nro)
    rc = accountInitialize(AccountServiceType_System);
    if (R_FAILED(rc)) {
        logResult("sistema", "accountInitialize(System)", rc);
        rc = accountInitialize(AccountServiceType_Application);
        if (R_FAILED(rc)) {
            logResult("sistema", "accountInitialize(Application)", rc);
        } else {
            ctx.accountReady = true;
        }
    } else {
        ctx.accountReady = true;
    }

    refreshOperationMode(ctx);
}

void shutdownSwitchServices(AppContext& ctx) {
    destroyUserProfiles(ctx);

    if (ctx.accountReady) {
        accountExit();
        ctx.accountReady = false;
    }
    if (ctx.nsReady) {
        nsExit();
        ctx.nsReady = false;
    }
    if (ctx.timeReady) {
        timeExit();
        ctx.timeReady = false;
    }
    if (ctx.setReady) {
        setExit();
        ctx.setReady = false;
    }
    if (ctx.plReady) {
        plExit();
        ctx.plReady = false;
    }

    loggerShutdown();

    if (!envIsHomebrew() && ctx.sdmcMounted) {
        fsdevUnmountDevice("sdmc");
        ctx.sdmcMounted = false;
    }
}

void loadUserProfiles(AppContext& ctx) {
    destroyUserProfiles(ctx);
    if (!ctx.accountReady) {
        logWarn("account", "Servico account indisponivel; seguindo sem lista de perfis");
        return;
    }

    AccountUid uids[ACC_USER_LIST_SIZE]{};
    s32 count = 0;
    Result rc = accountListAllUsers(uids, ACC_USER_LIST_SIZE, &count);
    if (R_FAILED(rc)) {
        logResult("account", "accountListAllUsers", rc);
        return;
    }

    for (s32 i = 0; i < count; ++i) {
        AccountProfile profile{};
        rc = accountGetProfile(&profile, uids[i]);
        if (R_FAILED(rc)) {
            logResult("account", "accountGetProfile(list)", rc);
            continue;
        }

        AccountProfileBase base{};
        AccountUserData userData{};
        rc = accountProfileGet(&profile, &userData, &base);
        accountProfileClose(&profile);
        if (R_FAILED(rc)) {
            logResult("account", "accountProfileGet", rc);
            continue;
        }

        UserProfile entry{};
        entry.uid = uids[i];
        entry.nickname = std::string(base.nickname, strnlen(base.nickname, sizeof(base.nickname)));
        if (entry.nickname.empty()) {
            entry.nickname = "Usuario";
        }
        entry.avatar = loadAvatarTexture(ctx.renderer, uids[i], &entry.avatarW, &entry.avatarH);
        ctx.profiles.push_back(std::move(entry));
    }

    size_t avatarCount = 0;
    size_t avatarBytes = 0;
    for (const auto& p : ctx.profiles) {
        if (p.avatar && p.avatarW > 0 && p.avatarH > 0) {
            ++avatarCount;
            avatarBytes += static_cast<size_t>(p.avatarW) * static_cast<size_t>(p.avatarH) * 4U;
        }
    }
    MemoryBudget::instance().setSimpleUsage(CacheBucket::Avatars, avatarCount, avatarBytes);

    char msg[96]{};
    std::snprintf(msg, sizeof(msg), "Perfis carregados: %zu (%zu avatares)", ctx.profiles.size(), avatarCount);
    logInfo("account", msg);
}

void destroyUserProfiles(AppContext& ctx) {
    for (auto& p : ctx.profiles) {
        if (p.avatar) {
            SDL_DestroyTexture(p.avatar);
            p.avatar = nullptr;
        }
    }
    ctx.profiles.clear();
    ctx.selectedProfileIndex = 0;
    MemoryBudget::instance().setSimpleUsage(CacheBucket::Avatars, 0, 0);
}

void refreshOperationMode(AppContext& ctx) {
    const AppletOperationMode mode = appletGetOperationMode();
    const bool newDocked = (mode == AppletOperationMode_Console);
    if (newDocked != ctx.docked) {
        ctx.docked = newDocked;
        ctx.logicalW = newDocked ? 1920 : 1280;
        ctx.logicalH = newDocked ? 1080 : 720;
        if (ctx.renderer) {
            SDL_RenderSetLogicalSize(ctx.renderer, ctx.logicalW, ctx.logicalH);
        }
        logInfo("sistema", newDocked ? "Modo TV/Dock detectado (1080p logico)" : "Modo Portatil detectado (720p logico)");
    }
}

} // namespace sl
