#include "ui/icons.hpp"
#include "ui/text_renderer.hpp"
#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sl {

namespace {

void drawCircleOutline(SDL_Renderer* renderer, int cx, int cy, int radius, SDL_Color color) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    constexpr int kSteps = 28;
    for (int i = 0; i < kSteps; ++i) {
        const double a0 = (6.2831853 * i) / kSteps;
        const double a1 = (6.2831853 * (i + 1)) / kSteps;
        SDL_RenderDrawLine(
            renderer,
            cx + static_cast<int>(std::round(std::cos(a0) * radius)),
            cy + static_cast<int>(std::round(std::sin(a0) * radius)),
            cx + static_cast<int>(std::round(std::cos(a1) * radius)),
            cy + static_cast<int>(std::round(std::sin(a1) * radius))
        );
    }
}

} // namespace

void drawUiIcon(SDL_Renderer* renderer, UiIcon icon, int cx, int cy, int size, SDL_Color color) {
    if (!renderer || size <= 4) return;
    const int half = size / 2;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);

    switch (icon) {
        case UiIcon::Search: {
            const int r = std::max(4, size / 3);
            drawCircleOutline(renderer, cx - 2, cy - 2, r, color);
            SDL_RenderDrawLine(renderer, cx + r - 3, cy + r - 3, cx + half - 1, cy + half - 1);
            SDL_RenderDrawLine(renderer, cx + r - 2, cy + r - 3, cx + half, cy + half - 1);
            break;
        }
        case UiIcon::Library: {
            const int cell = std::max(4, (size - 6) / 3);
            const int gap = 3;
            const int startX = cx - (cell * 3 + gap * 2) / 2;
            const int startY = cy - (cell * 3 + gap * 2) / 2;
            for (int ry = 0; ry < 3; ++ry) {
                for (int rx = 0; rx < 3; ++rx) {
                    SDL_Rect c{startX + rx * (cell + gap), startY + ry * (cell + gap), cell, cell};
                    SDL_RenderFillRect(renderer, &c);
                }
            }
            break;
        }
        case UiIcon::Settings: {
            const int outer = std::max(5, half - 2);
            const int inner = std::max(2, outer / 2);
            drawCircleOutline(renderer, cx, cy, outer - 2, color);
            drawCircleOutline(renderer, cx, cy, inner, color);
            for (int i = 0; i < 8; ++i) {
                const double a = 6.2831853 * i / 8.0;
                const int x0 = cx + static_cast<int>(std::round(std::cos(a) * (outer - 3)));
                const int y0 = cy + static_cast<int>(std::round(std::sin(a) * (outer - 3)));
                const int x1 = cx + static_cast<int>(std::round(std::cos(a) * (outer + 1)));
                const int y1 = cy + static_cast<int>(std::round(std::sin(a) * (outer + 1)));
                SDL_RenderDrawLine(renderer, x0, y0, x1, y1);
            }
            break;
        }
        case UiIcon::Memory: {
            SDL_Rect box{cx - half + 2, cy - half + 2, size - 4, size - 4};
            SDL_RenderDrawRect(renderer, &box);
            for (int i = 0; i < 3; ++i) {
                const int bh = (i + 1) * (size / 5);
                SDL_Rect bar{cx - half + 5 + i * ((size - 10) / 3), cy + half - 4 - bh, std::max(3, (size - 16) / 3), bh};
                SDL_RenderFillRect(renderer, &bar);
            }
            break;
        }
        case UiIcon::Artwork: {
            SDL_Rect frame{cx - half + 2, cy - half + 3, size - 4, size - 6};
            SDL_RenderDrawRect(renderer, &frame);
            SDL_RenderDrawLine(renderer, frame.x + 2, frame.y + frame.h - 3, cx - 2, cy + 1);
            SDL_RenderDrawLine(renderer, cx - 2, cy + 1, cx + 3, cy + 5);
            SDL_RenderDrawLine(renderer, cx + 3, cy + 5, frame.x + frame.w - 3, frame.y + frame.h - 3);
            drawCircleOutline(renderer, frame.x + frame.w - 7, frame.y + 6, 2, color);
            break;
        }
        case UiIcon::Audio: {
            SDL_Rect cone{cx - half + 3, cy - 4, 5, 8};
            SDL_RenderFillRect(renderer, &cone);
            SDL_RenderDrawLine(renderer, cx - half + 8, cy - 4, cx - 1, cy - half + 4);
            SDL_RenderDrawLine(renderer, cx - half + 8, cy + 4, cx - 1, cy + half - 4);
            SDL_RenderDrawLine(renderer, cx - 1, cy - half + 4, cx - 1, cy + half - 4);
            SDL_RenderDrawLine(renderer, cx + 4, cy - 4, cx + 4, cy + 4);
            SDL_RenderDrawLine(renderer, cx + 8, cy - 7, cx + 8, cy + 7);
            break;
        }
        case UiIcon::Controllers: {
            SDL_Rect l{cx - half + 2, cy - half + 3, half - 4, size - 6};
            SDL_Rect r{cx + 2, cy - half + 3, half - 4, size - 6};
            drawRoundedRectOutline(renderer, l, 4, 2, color);
            drawRoundedRectOutline(renderer, r, 4, 2, color);
            break;
        }
        case UiIcon::Power: {
            drawCircleOutline(renderer, cx, cy + 1, half - 3, color);
            SDL_RenderDrawLine(renderer, cx, cy - half + 2, cx, cy + 1);
            break;
        }
        case UiIcon::Album: {
            SDL_Rect sq{cx - half + 2, cy - half + 2, size - 4, size - 4};
            drawRoundedRectOutline(renderer, sq, 3, 2, color);
            drawCircleOutline(renderer, cx, cy, std::max(3, size / 4), color);
            break;
        }
        case UiIcon::Home: {
            const int roofY = cy - half + 3;
            const int wallY = cy - 1;
            const int wallW = std::max(8, size - 10);
            SDL_RenderDrawLine(renderer, cx, roofY, cx - half + 2, wallY);
            SDL_RenderDrawLine(renderer, cx, roofY, cx + half - 2, wallY);
            SDL_RenderDrawLine(renderer, cx, roofY + 1, cx - half + 2, wallY + 1);
            SDL_RenderDrawLine(renderer, cx, roofY + 1, cx + half - 2, wallY + 1);
            SDL_Rect body{cx - wallW / 2, wallY, wallW, half - 1};
            SDL_RenderDrawRect(renderer, &body);
            SDL_Rect door{cx - 3, cy + 2, 6, half - 3};
            SDL_RenderFillRect(renderer, &door);
            break;
        }
        case UiIcon::Profile: {
            const int headR = std::max(3, size / 5);
            drawCircleOutline(renderer, cx, cy - half / 3, headR, color);
            const int shW = std::max(8, size - 6);
            SDL_Rect shoulders{cx - shW / 2, cy + 2, shW, std::max(5, half - 2)};
            drawRoundedRectOutline(renderer, shoulders, shoulders.h / 2, 2, color);
            break;
        }
        case UiIcon::Music: {
            SDL_RenderDrawLine(renderer, cx - 3, cy - half + 4, cx + half - 4, cy - half + 2);
            SDL_RenderDrawLine(renderer, cx - 3, cy - half + 5, cx + half - 4, cy - half + 3);
            SDL_RenderDrawLine(renderer, cx - 3, cy - half + 4, cx - 3, cy + half - 5);
            SDL_RenderDrawLine(renderer, cx + half - 4, cy - half + 2, cx + half - 4, cy + half - 7);
            drawCircleOutline(renderer, cx - 6, cy + half - 5, 3, color);
            drawCircleOutline(renderer, cx + half - 7, cy + half - 7, 3, color);
            break;
        }
    }
}

void drawSwitchButtonHint(
    SDL_Renderer* renderer,
    TTF_Font* font,
    const char* buttonLabel,
    const char* actionLabel,
    int x,
    int y,
    SDL_Color textColor,
    int* outNextX
) {
    if (!renderer || !font || !buttonLabel) return;
    const size_t len = std::strlen(buttonLabel);
    const int badgeH = 26;
    const int badgeW = (len <= 1) ? 26 : (len == 2 ? 36 : 58);

    SDL_Rect badge{x, y, badgeW, badgeH};
    drawRoundedRectFilled(renderer, badge, len <= 1 ? 13 : 7, SDL_Color{232, 238, 248, 230});
    drawText(renderer, font, buttonLabel, x + badgeW / 2, y + 2, SDL_Color{12, 16, 26, 255}, true);

    int nextX = x + badgeW + 8;
    if (actionLabel && actionLabel[0] != '\0') {
        drawText(renderer, font, actionLabel, nextX, y + 2, textColor, false);
        int tw = 0;
        TTF_SizeUTF8(font, actionLabel, &tw, nullptr);
        nextX += tw + 24;
    }
    if (outNextX) *outNextX = nextX;
}

} // namespace sl
