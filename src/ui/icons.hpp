#pragma once

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>

namespace sl {

enum class UiIcon {
    Settings,
    Search,
    Library,
    Controllers,
    Power,
    Album,
    Memory,
    Artwork,
    Audio,
    Home,
    Profile,
    Music
};

// Ícones minimalistas desenhados por código (zero dependência de arquivos externos)
void drawUiIcon(SDL_Renderer* renderer, UiIcon icon, int cx, int cy, int size, SDL_Color color);

// Glifos oficiais de botões do Nintendo Switch (A, B, X, Y, L, R, ZL, ZR, +, -, Home, Captura)
void drawSwitchButtonHint(
    SDL_Renderer* renderer,
    TTF_Font* font,
    const char* buttonLabel,
    const char* actionLabel,
    int x,
    int y,
    SDL_Color textColor,
    int* outNextX = nullptr
);

} // namespace sl
