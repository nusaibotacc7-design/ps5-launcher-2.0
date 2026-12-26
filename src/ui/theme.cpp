#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>

namespace sl {

namespace {

const ThemePalette kThemes[4] = {
    {
        "Meia-noite Cristal",
        SDL_Color{10, 18, 34, 255},
        SDL_Color{5, 8, 16, 255},
        SDL_Color{18, 28, 46, 210},
        SDL_Color{34, 52, 82, 235},
        SDL_Color{96, 130, 184, 150},
        SDL_Color{82, 168, 255, 255},
        SDL_Color{64, 148, 255, 90},
        SDL_Color{242, 246, 252, 255},
        SDL_Color{154, 170, 196, 255},
    },
    {
        "Grafite Minimal",
        SDL_Color{22, 25, 32, 255},
        SDL_Color{10, 12, 16, 255},
        SDL_Color{30, 34, 44, 215},
        SDL_Color{48, 55, 70, 235},
        SDL_Color{140, 152, 174, 140},
        SDL_Color{216, 224, 238, 255},
        SDL_Color{200, 214, 236, 75},
        SDL_Color{245, 247, 250, 255},
        SDL_Color{156, 164, 178, 255},
    },
    {
        "Carmim Switch",
        SDL_Color{28, 12, 18, 255},
        SDL_Color{10, 8, 12, 255},
        SDL_Color{36, 20, 26, 215},
        SDL_Color{58, 28, 38, 235},
        SDL_Color{230, 80, 96, 160},
        SDL_Color{230, 57, 70, 255},
        SDL_Color{230, 57, 70, 95},
        SDL_Color{248, 244, 245, 255},
        SDL_Color{190, 160, 168, 255},
    },
    {
        "OLED Profundo",
        SDL_Color{4, 6, 10, 255},
        SDL_Color{0, 0, 0, 255},
        SDL_Color{14, 18, 26, 225},
        SDL_Color{26, 36, 52, 240},
        SDL_Color{100, 148, 210, 150},
        SDL_Color{56, 189, 248, 255},
        SDL_Color{56, 189, 248, 80},
        SDL_Color{240, 246, 252, 255},
        SDL_Color{136, 152, 174, 255},
    },
};

} // namespace

int themeCount() {
    return 4;
}

const ThemePalette& getTheme(int index) {
    const int safe = ((index % 4) + 4) % 4;
    return kThemes[safe];
}

void drawVerticalGradient(
    SDL_Renderer* renderer,
    int x,
    int y,
    int w,
    int h,
    SDL_Color top,
    SDL_Color bottom
) {
    if (!renderer || w <= 0 || h <= 0) return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    constexpr int kBands = 48;
    const int bands = std::min(kBands, h);
    for (int i = 0; i < bands; ++i) {
        const float t = (bands > 1) ? static_cast<float>(i) / static_cast<float>(bands - 1) : 0.0f;
        const Uint8 r = static_cast<Uint8>(top.r + (bottom.r - top.r) * t);
        const Uint8 g = static_cast<Uint8>(top.g + (bottom.g - top.g) * t);
        const Uint8 b = static_cast<Uint8>(top.b + (bottom.b - top.b) * t);
        const Uint8 a = static_cast<Uint8>(top.a + (bottom.a - top.a) * t);

        const int y0 = y + (i * h) / bands;
        const int y1 = y + ((i + 1) * h) / bands;
        SDL_Rect strip{x, y0, w, std::max(1, y1 - y0)};
        SDL_SetRenderDrawColor(renderer, r, g, b, a);
        SDL_RenderFillRect(renderer, &strip);
    }
}

void drawHeroScrim(SDL_Renderer* renderer, int w, int h, const ThemePalette& theme) {
    if (!renderer) return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    // Degradê vertical para destacar logo, título e botões na metade inferior
    drawVerticalGradient(
        renderer,
        0,
        0,
        w,
        h,
        SDL_Color{theme.bgTop.r, theme.bgTop.g, theme.bgTop.b, 130},
        SDL_Color{theme.bgBottom.r, theme.bgBottom.g, theme.bgBottom.b, 242}
    );

    // Brilho lateral esquerdo escuro para leitura nítida da logo e ação "Jogar"
    constexpr int kCols = 24;
    const int fadeW = (w * 58) / 100;
    for (int i = 0; i < kCols; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kCols - 1);
        const Uint8 alpha = static_cast<Uint8>(165.0f * (1.0f - t) * (1.0f - t));
        const int x0 = (i * fadeW) / kCols;
        const int x1 = ((i + 1) * fadeW) / kCols;
        SDL_Rect col{x0, 0, std::max(1, x1 - x0), h};
        SDL_SetRenderDrawColor(renderer, theme.bgBottom.r, theme.bgBottom.g, theme.bgBottom.b, alpha);
        SDL_RenderFillRect(renderer, &col);
    }
}

void drawRoundedRectFilled(SDL_Renderer* renderer, SDL_Rect rect, int radius, SDL_Color color) {
    if (!renderer || rect.w <= 0 || rect.h <= 0) return;
    const int r = std::clamp(radius, 0, std::min(rect.w, rect.h) / 2);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);

    if (r <= 1) {
        SDL_RenderFillRect(renderer, &rect);
        return;
    }

    // Corpo central + bordas horizontais sem cantos
    SDL_Rect center{rect.x, rect.y + r, rect.w, rect.h - r * 2};
    SDL_RenderFillRect(renderer, &center);

    for (int dy = 0; dy < r; ++dy) {
        const float fy = static_cast<float>(r - dy) - 0.5f;
        const int dx = static_cast<int>(std::floor(std::sqrt(std::max(0.0f, static_cast<float>(r * r) - fy * fy))));
        const int spanX = rect.x + r - dx;
        const int spanW = rect.w - (r - dx) * 2;
        SDL_Rect topRow{spanX, rect.y + dy, spanW, 1};
        SDL_Rect botRow{spanX, rect.y + rect.h - 1 - dy, spanW, 1};
        SDL_RenderFillRect(renderer, &topRow);
        SDL_RenderFillRect(renderer, &botRow);
    }
}

void drawRoundedRectOutline(SDL_Renderer* renderer, SDL_Rect rect, int radius, int thickness, SDL_Color color) {
    if (!renderer || rect.w <= 0 || rect.h <= 0 || thickness <= 0) return;
    const int r = std::clamp(radius, 0, std::min(rect.w, rect.h) / 2);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);

    for (int t = 0; t < thickness; ++t) {
        const int x0 = rect.x + t;
        const int y0 = rect.y + t;
        const int w0 = rect.w - t * 2;
        const int h0 = rect.h - t * 2;
        const int rt = std::max(0, r - t);
        if (w0 <= 2 || h0 <= 2) break;

        SDL_Rect top{x0 + rt, y0, w0 - rt * 2, 1};
        SDL_Rect bot{x0 + rt, y0 + h0 - 1, w0 - rt * 2, 1};
        SDL_Rect left{x0, y0 + rt, 1, h0 - rt * 2};
        SDL_Rect right{x0 + w0 - 1, y0 + rt, 1, h0 - rt * 2};
        SDL_RenderFillRect(renderer, &top);
        SDL_RenderFillRect(renderer, &bot);
        SDL_RenderFillRect(renderer, &left);
        SDL_RenderFillRect(renderer, &right);

        for (int dy = 0; dy < rt; ++dy) {
            const float fy = static_cast<float>(rt - dy) - 0.5f;
            const int dx = static_cast<int>(std::round(std::sqrt(std::max(0.0f, static_cast<float>(rt * rt) - fy * fy))));
            SDL_RenderDrawPoint(renderer, x0 + rt - dx, y0 + dy);
            SDL_RenderDrawPoint(renderer, x0 + w0 - 1 - rt + dx, y0 + dy);
            SDL_RenderDrawPoint(renderer, x0 + rt - dx, y0 + h0 - 1 - dy);
            SDL_RenderDrawPoint(renderer, x0 + w0 - 1 - rt + dx, y0 + h0 - 1 - dy);
        }
    }
}

void drawAmbientGlowRect(SDL_Renderer* renderer, SDL_Rect rect, int radius, SDL_Color glowColor) {
    if (!renderer) return;
    for (int layer = 3; layer >= 1; --layer) {
        const int expand = layer * 4;
        SDL_Rect g{rect.x - expand, rect.y - expand, rect.w + expand * 2, rect.h + expand * 2};
        const Uint8 a = static_cast<Uint8>(glowColor.a / (layer + 1));
        drawRoundedRectOutline(
            renderer,
            g,
            radius + expand,
            2,
            SDL_Color{glowColor.r, glowColor.g, glowColor.b, a}
        );
    }
}

} // namespace sl
