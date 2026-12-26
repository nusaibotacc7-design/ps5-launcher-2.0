#pragma once

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <switch.h>

#include <cstdint>
#include <string>
#include <vector>

namespace sl {

enum class ScreenId {
    Intro,
    ProfileSelect,
    Home,
    Exit
};

enum class EntryKind {
    Title,
    Homebrew
};

enum class HomeTab {
    Jogos,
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
    bool running = true;

    // Estado dos serviços nativos
    bool sdmcMounted = false;
    bool plReady = false;
    bool nsReady = false;
    bool accountReady = false;
    bool setReady = false;
    bool timeReady = false;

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
    int selectedItemIndex = 0;
    int scrollOffset = 0;

    Uint32 introStartTicks = 0;
};

} // namespace sl
