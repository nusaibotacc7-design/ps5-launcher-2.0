#pragma once

#include "core/app_state.hpp"
#include <string>

namespace sl {

// Carrega a fonte compartilhada nativa do Switch (plGetSharedFontByType) sem arquivos .ttf externos
bool initSharedFonts(AppContext& ctx);
void destroySharedFonts(AppContext& ctx);

void drawText(
    SDL_Renderer* renderer,
    TTF_Font* font,
    const std::string& text,
    int x,
    int y,
    SDL_Color color,
    bool centered = false,
    int maxWidth = 0
);

} // namespace sl
