#include "ui/text_renderer.hpp"
#include "core/lru_cache.hpp"
#include "core/memory_budget.hpp"
#include "sistema/logger.hpp"

#include <cstdint>
#include <cstdio>

namespace sl {

namespace {

struct CachedText {
    SDL_Texture* texture = nullptr;
    int width = 0;
    int height = 0;
};

using TextLruMap = LruCache<std::string, CachedText>;

// Usa chave string compacta ("ptr:rgba:texto") para reutilizar LruCache genérico
std::string makeKey(TTF_Font* font, SDL_Color color, const std::string& text) {
    char prefix[40]{};
    const uint32_t rgba =
        (static_cast<uint32_t>(color.r) << 24) |
        (static_cast<uint32_t>(color.g) << 16) |
        (static_cast<uint32_t>(color.b) << 8) |
        static_cast<uint32_t>(color.a);
    std::snprintf(prefix, sizeof(prefix), "%p:%08X:", static_cast<const void*>(font), rgba);
    std::string key;
    key.reserve(64 + text.size());
    key.append(prefix);
    key.append(text);
    return key;
}

TextLruMap& textCache() {
    static TextLruMap cache(
        kBudgetTextMaxItems,
        kBudgetTextMaxBytes,
        [](const std::string&, CachedText& entry, size_t) {
            if (entry.texture) {
                SDL_DestroyTexture(entry.texture);
                entry.texture = nullptr;
            }
        }
    );
    return cache;
}

void syncTextBudget() {
    const CacheStats s = textCache().stats();
    MemoryBudget::instance().updateBucket(
        CacheBucket::TextAtlas,
        s.items,
        s.bytes,
        s.hits,
        s.misses,
        s.evictions
    );
}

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
        logInfo("font", "Fontes compartilhadas nativas carregadas (20/28/40 pt) com cache LRU");
    }
    syncTextBudget();
    return ok;
}

void destroySharedFonts(AppContext& ctx) {
    clearTextCache();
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

void clearTextCache() {
    textCache().clear();
    syncTextBudget();
}

void trimTextCache(size_t targetBytes) {
    textCache().trimToBytes(targetBytes);
    syncTextBudget();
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

    const std::string key = makeKey(font, color, text);
    CachedText* cached = textCache().get(key);
    if (cached && cached->texture) {
        int drawW = cached->width;
        int drawH = cached->height;
        SDL_Rect src{0, 0, drawW, drawH};
        if (maxWidth > 0 && drawW > maxWidth) {
            src.w = maxWidth;
            drawW = maxWidth;
        }
        SDL_Rect dst{centered ? x - drawW / 2 : x, y, drawW, drawH};
        SDL_RenderCopy(renderer, cached->texture, &src, &dst);
        syncTextBudget();
        return;
    }

    SDL_Surface* surface = TTF_RenderUTF8_Blended(font, text.c_str(), color);
    if (!surface) {
        syncTextBudget();
        return;
    }

    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surface);
    const int w = surface->w;
    const int h = surface->h;
    SDL_FreeSurface(surface);

    if (!tex) {
        logError("font", std::string("SDL_CreateTextureFromSurface falhou no texto: ") + SDL_GetError());
        syncTextBudget();
        return;
    }

    const size_t approxBytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 4U;

    int drawW = w;
    int drawH = h;
    SDL_Rect src{0, 0, drawW, drawH};
    if (maxWidth > 0 && drawW > maxWidth) {
        src.w = maxWidth;
        drawW = maxWidth;
    }
    SDL_Rect dst{centered ? x - drawW / 2 : x, y, drawW, drawH};
    SDL_RenderCopy(renderer, tex, &src, &dst);

    // Armazena no cache LRU; se exceder o teto isoladamente, callback já destrói a textura
    textCache().put(key, CachedText{tex, w, h}, approxBytes);
    syncTextBudget();
}

} // namespace sl
