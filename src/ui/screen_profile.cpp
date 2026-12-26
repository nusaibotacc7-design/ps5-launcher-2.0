#include "ui/screen_profile.hpp"
#include "ui/text_renderer.hpp"

#include <algorithm>

namespace sl {

void updateAndRenderProfileSelect(AppContext& ctx, u64 kDown) {
    const int count = static_cast<int>(ctx.profiles.size());
    if (count == 0) {
        ctx.currentScreen = ScreenId::Home;
        return;
    }

    if (kDown & (HidNpadButton_AnyRight | HidNpadButton_R)) {
        ctx.selectedProfileIndex = (ctx.selectedProfileIndex + 1) % count;
    } else if (kDown & (HidNpadButton_AnyLeft | HidNpadButton_L)) {
        ctx.selectedProfileIndex = (ctx.selectedProfileIndex - 1 + count) % count;
    } else if (kDown & HidNpadButton_A) {
        ctx.currentScreen = ScreenId::Home;
        return;
    }

    SDL_SetRenderDrawColor(ctx.renderer, 12, 16, 24, 255);
    SDL_RenderClear(ctx.renderer);

    const int cx = ctx.logicalW / 2;
    drawText(
        ctx.renderer,
        ctx.fontLarge,
        "Selecione um perfil",
        cx,
        ctx.docked ? 150 : 100,
        SDL_Color{238, 242, 248, 255},
        true
    );

    const int maxPerRow = std::min(count, 4);
    const int cardSize = ctx.docked ? 196 : 148;
    const int gap = ctx.docked ? 48 : 34;
    const int rowWidth = maxPerRow * cardSize + (maxPerRow - 1) * gap;
    const int startX = (ctx.logicalW - rowWidth) / 2;
    const int startY = ctx.docked ? 330 : 230;

    for (int i = 0; i < count; ++i) {
        const int col = i % maxPerRow;
        const int row = i / maxPerRow;
        const int x = startX + col * (cardSize + gap);
        const int y = startY + row * (cardSize + 86);
        const bool selected = (i == ctx.selectedProfileIndex);

        if (selected) {
            SDL_Rect highlight{x - 6, y - 6, cardSize + 12, cardSize + 12};
            SDL_SetRenderDrawColor(ctx.renderer, 230, 57, 70, 255);
            SDL_RenderFillRect(ctx.renderer, &highlight);
        }

        SDL_Rect avatarRect{x, y, cardSize, cardSize};
        if (ctx.profiles[i].avatar) {
            SDL_RenderCopy(ctx.renderer, ctx.profiles[i].avatar, nullptr, &avatarRect);
        } else {
            SDL_SetRenderDrawColor(ctx.renderer, 34, 44, 62, 255);
            SDL_RenderFillRect(ctx.renderer, &avatarRect);
            const std::string& nick = ctx.profiles[i].nickname;
            size_t firstCharLen = 1;
            if (!nick.empty()) {
                const unsigned char lead = static_cast<unsigned char>(nick[0]);
                if ((lead & 0xE0) == 0xC0) firstCharLen = 2;
                else if ((lead & 0xF0) == 0xE0) firstCharLen = 3;
                else if ((lead & 0xF8) == 0xF0) firstCharLen = 4;
                firstCharLen = std::min(firstCharLen, nick.size());
            }
            drawText(
                ctx.renderer,
                ctx.fontLarge,
                nick.empty() ? "?" : nick.substr(0, firstCharLen),
                x + cardSize / 2,
                y + cardSize / 2 - 22,
                SDL_Color{220, 228, 240, 255},
                true
            );
        }

        drawText(
            ctx.renderer,
            ctx.fontSmall,
            ctx.profiles[i].nickname,
            x + cardSize / 2,
            y + cardSize + 16,
            selected ? SDL_Color{255, 255, 255, 255} : SDL_Color{156, 168, 188, 255},
            true,
            cardSize + 24
        );
    }

    drawText(
        ctx.renderer,
        ctx.fontSmall,
        "(L / R) Escolher perfil    (A) Confirmar    (+) Sair",
        cx,
        ctx.logicalH - 56,
        SDL_Color{136, 148, 168, 255},
        true
    );
}

} // namespace sl
