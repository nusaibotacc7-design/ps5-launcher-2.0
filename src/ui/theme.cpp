#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>

namespace sl {

namespace {

const ThemePalette kThemes[4] = {
    {
        "Safira Glass",
        SDL_Color{10, 14, 30, 255},
        SDL_Color{5, 7, 15, 255},
        SDL_Color{22, 27, 42, 200},
        SDL_Color{38, 48, 76, 224},
        SDL_Color{255, 255, 255, 48},
        SDL_Color{92, 138, 255, 255},
        SDL_Color{110, 150, 255, 96},
        SDL_Color{246, 248, 252, 255},
        SDL_Color{164, 174, 196, 255},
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

    // Vinheta superior sutil para manter abas, ícones e relógio sempre nítidos
    drawVerticalGradient(
        renderer,
        0,
        0,
        w,
        (h * 26) / 100,
        SDL_Color{theme.bgBottom.r, theme.bgBottom.g, theme.bgBottom.b, 175},
        SDL_Color{theme.bgBottom.r, theme.bgBottom.g, theme.bgBottom.b, 0}
    );

    // Degradê inferior profundo para destacar logo, título e botão "Jogar"
    const int botStart = (h * 34) / 100;
    drawVerticalGradient(
        renderer,
        0,
        botStart,
        w,
        h - botStart,
        SDL_Color{theme.bgBottom.r, theme.bgBottom.g, theme.bgBottom.b, 18},
        SDL_Color{theme.bgBottom.r, theme.bgBottom.g, theme.bgBottom.b, 245}
    );

    // Sombra lateral esquerda suave para contraste da tipografia principal
    constexpr int kCols = 24;
    const int fadeW = (w * 56) / 100;
    for (int i = 0; i < kCols; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kCols - 1);
        const Uint8 alpha = static_cast<Uint8>(178.0f * (1.0f - t) * (1.0f - t));
        const int x0 = (i * fadeW) / kCols;
        const int x1 = ((i + 1) * fadeW) / kCols;
        SDL_Rect col{x0, 0, std::max(1, x1 - x0), h};
        SDL_SetRenderDrawColor(renderer, theme.bgBottom.r, theme.bgBottom.g, theme.bgBottom.b, alpha);
        SDL_RenderFillRect(renderer, &col);
    }
}

void drawAmbientWaveRibbon(SDL_Renderer* renderer, int w, int h, float phaseSec, SDL_Color waveColor) {
    if (!renderer || w <= 0 || h <= 0) return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    // Halo difuso azul/safira no quadrante superior central
    const int glowBandH = h / 2;
    drawVerticalGradient(
        renderer,
        0,
        0,
        w,
        glowBandH,
        SDL_Color{waveColor.r, waveColor.g, waveColor.b, 38},
        SDL_Color{waveColor.r, waveColor.g, waveColor.b, 0}
    );

    // Duas faixas onduladas sutis desenhadas por colunas leves (60 FPS no Switch)
    constexpr int kSteps = 44;
    const int stepW = std::max(1, (w + kSteps - 1) / kSteps);
    for (int i = 0; i < kSteps; ++i) {
        const float nx = static_cast<float>(i) / static_cast<float>(kSteps - 1);
        const float env = std::sin(nx * 3.1415926f);

        const float y1 = h * 0.56f + std::sin(nx * 4.4f + phaseSec * 0.55f) * (h * 0.085f);
        const float thick1 = (h * 0.14f) * (0.45f + 0.55f * env);
        const Uint8 a1 = static_cast<Uint8>(std::clamp(22.0f + 36.0f * env, 0.0f, 80.0f));
        SDL_SetRenderDrawColor(renderer, waveColor.r, waveColor.g, waveColor.b, a1);
        SDL_Rect r1{i * stepW, static_cast<int>(y1 - thick1 * 0.5f), stepW + 1, static_cast<int>(thick1)};
        SDL_RenderFillRect(renderer, &r1);

        // Crista luminosa fina e elegante
        const float y2 = h * 0.62f + std::sin(nx * 5.2f - phaseSec * 0.42f + 1.4f) * (h * 0.065f);
        const Uint8 a2 = static_cast<Uint8>(std::clamp(16.0f + 44.0f * env, 0.0f, 95.0f));
        SDL_SetRenderDrawColor(renderer, 212, 224, 255, a2);
        SDL_Rect r2{i * stepW, static_cast<int>(y2), stepW + 1, 3};
        SDL_RenderFillRect(renderer, &r2);

        const Uint8 a3 = static_cast<Uint8>(std::clamp(8.0f + 22.0f * env, 0.0f, 60.0f));
        SDL_SetRenderDrawColor(renderer, waveColor.r, waveColor.g, waveColor.b, a3);
        SDL_Rect r3{i * stepW, static_cast<int>(y2 - 14), stepW + 1, 30};
        SDL_RenderFillRect(renderer, &r3);
    }
}

void drawCircleFilled(SDL_Renderer* renderer, int cx, int cy, int radius, SDL_Color color) {
    if (!renderer || radius <= 0) return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    for (int dy = -radius; dy <= radius; ++dy) {
        const int dx = static_cast<int>(std::floor(std::sqrt(std::max(0.0f, static_cast<float>(radius * radius - dy * dy)))));
        SDL_Rect row{cx - dx, cy + dy, dx * 2 + 1, 1};
        SDL_RenderFillRect(renderer, &row);
    }
}

void drawCircleOutline(SDL_Renderer* renderer, int cx, int cy, int radius, int thickness, SDL_Color color) {
    if (!renderer || radius <= 0 || thickness <= 0) return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    constexpr int kSteps = 44;
    for (int t = 0; t < thickness; ++t) {
        const int r = radius - t;
        if (r <= 0) break;
        for (int i = 0; i < kSteps; ++i) {
            const double a0 = (6.2831853 * i) / kSteps;
            const double a1 = (6.2831853 * (i + 1)) / kSteps;
            SDL_RenderDrawLine(
                renderer,
                cx + static_cast<int>(std::round(std::cos(a0) * r)),
                cy + static_cast<int>(std::round(std::sin(a0) * r)),
                cx + static_cast<int>(std::round(std::cos(a1) * r)),
                cy + static_cast<int>(std::round(std::sin(a1) * r))
            );
        }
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

void drawWhiteFocusRing(SDL_Renderer* renderer, SDL_Rect rect, int radius, SDL_Color haloColor) {
    if (!renderer) return;
    // Halo difuso azul/branco sutil + borda externa branca nítida (foco elegante e imediato)
    drawAmbientGlowRect(renderer, rect, radius, haloColor);
    SDL_Rect outer{rect.x - 3, rect.y - 3, rect.w + 6, rect.h + 6};
    drawRoundedRectOutline(renderer, outer, radius + 3, 2, SDL_Color{255, 255, 255, 242});
    SDL_Rect inner{rect.x - 1, rect.y - 1, rect.w + 2, rect.h + 2};
    drawRoundedRectOutline(renderer, inner, radius + 1, 1, SDL_Color{225, 236, 255, 160});
}

void drawGlassCard(SDL_Renderer* renderer, SDL_Rect rect, int radius, bool focused, const ThemePalette& theme) {
    if (!renderer) return;
    if (focused) {
        drawWhiteFocusRing(renderer, rect, radius, theme.accentGlow);
    }
    const SDL_Color fill = focused
        ? SDL_Color{theme.surfaceActive.r, theme.surfaceActive.g, theme.surfaceActive.b, 224}
        : SDL_Color{theme.surface.r, theme.surface.g, theme.surface.b, 192};
    drawRoundedRectFilled(renderer, rect, radius, fill);
    if (!focused) {
        drawRoundedRectOutline(renderer, rect, radius, 1, SDL_Color{255, 255, 255, 42});
    }
}

} // namespace sl
