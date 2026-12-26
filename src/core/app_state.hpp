#pragma once

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <switch.h>

#include "core/config.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace sl {

class AudioManager;
class ImageCache;

enum class ScreenId {
    Intro,
    ProfileSelect,
    Home,
    Library,
    Artwork,
    AudioTheme,
    Diagnostics,
    ControlCenter,
    LockScreen,
    Settings,
    Recovery,
    Exit
};

enum class EntryKind {
    Title,
    Homebrew
};

enum class HomeTab {
    Jogos,
    Midia
};

enum class HomeFilter {
    Todos,
    Recentes,
    Homebrews
};

// Estrutura compacta (~220 bytes por entrada) para manter baixo consumo de RAM
struct GameEntry {
    EntryKind kind = EntryKind::Title;
    u64 titleId = 0;
    std::string name;
    std::string author;
    std::string path; // Preenchido apenas para homebrews (.nro)
};

struct UserProfile {
    AccountUid uid{};
    std::string nickname;
    SDL_Texture* avatar = nullptr;
    int avatarW = 0;
    int avatarH = 0;
};

struct AppContext {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;

    int logicalW = 1280;
    int logicalH = 720;
    bool docked = false;

    ScreenId currentScreen = ScreenId::Intro;
    ScreenId returnScreen = ScreenId::Home;
    bool running = true;

    // Diretório base no cartão SD
    std::string baseDir = "sdmc:/switch/SwitchLauncher";

    // Configurações persistidas (tema, volumes, recentes, chave opcional SteamGridDB)
    LauncherConfig config{};

    // Estado dos serviços nativos
    bool sdmcMounted = false;
    bool plReady = false;
    bool nsReady = false;
    bool accountReady = false;
    bool setReady = false;
    bool timeReady = false;
    bool psmReady = false;
    bool spsmReady = false;
    bool isQlaunchMode = false;

    // Fontes nativas carregadas via plGetSharedFontByType (sem arquivos .ttf externos)
    TTF_Font* fontSmall = nullptr;
    TTF_Font* fontMedium = nullptr;
    TTF_Font* fontLarge = nullptr;

    // Perfis reais via account.h
    std::vector<UserProfile> profiles;
    int selectedProfileIndex = 0;

    // Catálogo de jogos instalados e homebrews
    std::vector<GameEntry> titles;
    std::vector<GameEntry> homebrews;
    std::string scanStatusMessage;

    HomeTab activeTab = HomeTab::Jogos;
    HomeFilter activeFilter = HomeFilter::Todos;
    int selectedItemIndex = 0;
    int scrollOffset = 0;

    // Menu de opções ("...") do item selecionado na Home
    bool optionsMenuOpen = false;
    int optionsMenuIndex = 0;

    // Aviso temporário na tela (toast)
    std::string toastMessage;
    Uint32 toastExpireTicks = 0;

    // Alvo selecionado para troca de Capa/Logo/Fundo
    GameEntry artworkTarget{};

    // Gerenciadores compartilhados
    ImageCache* imageCache = nullptr;
    AudioManager* audio = nullptr;

    // Animações suaves (150–300 ms)
    float frameDt = 0.016f;
    float carouselFocusX = 0.0f;
    float heroFadeAlpha = 1.0f;
    std::string lastHeroKey;
    Uint32 introStartTicks = 0;

    // Estado de recuperação segura e detecção de retorno do repouso (Etapas 6 e 7)
    bool recoveryMode = false;
    std::string recoveryReason;
    bool bootSentinelCleared = false;
    bool wokeFromSleep = false;
    uint64_t lastClockEpoch = 0;
    int lockUnlockTaps = 0;
    Uint32 lockLastTapTicks = 0;
};

inline void showToast(AppContext& ctx, const std::string& msg, Uint32 durationMs = 2400) {
    ctx.toastMessage = msg;
    ctx.toastExpireTicks = SDL_GetTicks() + durationMs;
}

} // namespace sl
