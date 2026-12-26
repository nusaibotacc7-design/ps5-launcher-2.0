#pragma once

#include "core/app_state.hpp"
#include <string>

namespace sl {

// Carrega a fonte compartilhada nativa do Switch (plGetSharedFontByType) sem arquivos .ttf externos
bool initSharedFonts(AppContext& ctx);
void destroySharedFonts(AppContext& ctx);

// Libera ou reduz o cache LRU de texturas de texto (chamado ao fechar telas ou em falta de RAM)
void clearTextCache();
void trimTextCache(size_t targetBytes);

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
