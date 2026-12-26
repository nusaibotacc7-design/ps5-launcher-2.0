#include "ui/text_renderer.hpp"
#include "sistema/logger.hpp"

namespace sl {

namespace {

TTF_Font* openSharedFontAtSize(int ptSize) {
    PlFontData fontData{};
    Result rc = plGetSharedFontByType(&fontData, PlSharedFontType_Standard);
    if (R_FAILED(rc)) {
        logResult("font", "plGetSharedFontByType(Standard)", rc);
        return nullptr;
    }
    if (!fontData.address || fontData.size == 0) {
        logError("font", "Dados da fonte compartilhada estao vazios");
        return nullptr;
    }

    SDL_RWops* rw = SDL_RWFromConstMem(fontData.address, static_cast<int>(fontData.size));
    if (!rw) {
        logError("font", std::string("SDL_RWFromConstMem falhou: ") + SDL_GetError());
        return nullptr;
    }

    TTF_Font* font = TTF_OpenFontRW(rw, 1, ptSize);
    if (!font) {
        logError("font", std::string("TTF_OpenFontRW falhou: ") + TTF_GetError());
    }
    return font;
}

} // namespace

bool initSharedFonts(AppContext& ctx) {
    destroySharedFonts(ctx);
    if (!ctx.plReady) {
        logWarn("font", "Servico pl indisponivel; texto desativado");
        return false;
    }

    ctx.fontSmall = openSharedFontAtSize(20);
    ctx.fontMedium = openSharedFontAtSize(28);
    ctx.fontLarge = openSharedFontAtSize(40);

    const bool ok = (ctx.fontSmall != nullptr && ctx.fontMedium != nullptr && ctx.fontLarge != nullptr);
    if (ok) {
        logInfo("font", "Fontes compartilhadas nativas carregadas (20/28/40 pt)");
    }
    return ok;
}

void destroySharedFonts(AppContext& ctx) {
    if (ctx.fontSmall) {
        TTF_CloseFont(ctx.fontSmall);
        ctx.fontSmall = nullptr;
    }
    if (ctx.fontMedium) {
        TTF_CloseFont(ctx.fontMedium);
        ctx.fontMedium = nullptr;
    }
    if (ctx.fontLarge) {
        TTF_CloseFont(ctx.fontLarge);
        ctx.fontLarge = nullptr;
    }
}

void drawText(
    SDL_Renderer* renderer,
    TTF_Font* font,
    const std::string& text,
    int x,
    int y,
    SDL_Color color,
    bool centered,
    int maxWidth
) {
    if (!renderer || !font || text.empty()) {
        return;
    }

    SDL_Surface* surface = TTF_RenderUTF8_Blended(font, text.c_str(), color);
    if (!surface) {
        return;
    }

    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surface);
    if (tex) {
        int drawW = surface->w;
        int drawH = surface->h;
        SDL_Rect src{0, 0, drawW, drawH};
        if (maxWidth > 0 && drawW > maxWidth) {
            src.w = maxWidth;
            drawW = maxWidth;
        }
        SDL_Rect dst{centered ? x - drawW / 2 : x, y, drawW, drawH};
        SDL_RenderCopy(renderer, tex, &src, &dst);
        SDL_DestroyTexture(tex);
    }

    SDL_FreeSurface(surface);
}

} // namespace sl
