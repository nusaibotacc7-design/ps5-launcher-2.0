#pragma once

#include <SDL2/SDL.h>

namespace sl {

struct ThemePalette {
    const char* name;
    SDL_Color bgTop;
    SDL_Color bgBottom;
    SDL_Color surface;
    SDL_Color surfaceActive;
    SDL_Color border;
    SDL_Color accent;
    SDL_Color accentGlow;
    SDL_Color textPrimary;
    SDL_Color textMuted;
};

int themeCount();
const ThemePalette& getTheme(int index);

// Renderiza fundo com degradê escuro suave para legibilidade perfeita
void drawVerticalGradient(
    SDL_Renderer* renderer,
    int x,
    int y,
    int w,
    int h,
    SDL_Color top,
    SDL_Color bottom
);

// Sobreposição escura sobre o Hero dinâmico (base e lateral esquerda)
void drawHeroScrim(SDL_Renderer* renderer, int w, int h, const ThemePalette& theme);

// Retângulos arredondados minimalistas (desenhados por código, zero bitmaps externos)
void drawRoundedRectFilled(SDL_Renderer* renderer, SDL_Rect rect, int radius, SDL_Color color);
void drawRoundedRectOutline(SDL_Renderer* renderer, SDL_Rect rect, int radius, int thickness, SDL_Color color);
void drawAmbientGlowRect(SDL_Renderer* renderer, SDL_Rect rect, int radius, SDL_Color glowColor);

} // namespace sl
