#include "imagens/image_processor.hpp"

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sl {

namespace {

constexpr int kMaxSourceDimension = 4096;

void writeLe32(uint8_t* dst, uint32_t v) {
    dst[0] = static_cast<uint8_t>(v & 0xFF);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    dst[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
    dst[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
}

// Reamostragem bilinear direta para buffer RGBA32 sem depender da GPU (seguro em worker thread)
void resizeRgbaBilinear(
    const uint8_t* src,
    int srcW,
    int srcH,
    int srcPitch,
    uint8_t* dst,
    int dstW,
    int dstH,
    bool cover
) {
    std::memset(dst, 0, static_cast<size_t>(dstW) * static_cast<size_t>(dstH) * 4U);
    if (srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) return;

    const float srcAspect = static_cast<float>(srcW) / static_cast<float>(srcH);
    const float dstAspect = static_cast<float>(dstW) / static_cast<float>(dstH);

    float cropX = 0.0f;
    float cropY = 0.0f;
    float cropW = static_cast<float>(srcW);
    float cropH = static_cast<float>(srcH);

    int outX0 = 0;
    int outY0 = 0;
    int outW = dstW;
    int outH = dstH;

    if (cover) {
        if (srcAspect > dstAspect) {
            cropW = static_cast<float>(srcH) * dstAspect;
            cropX = (static_cast<float>(srcW) - cropW) * 0.5f;
        } else {
            cropH = static_cast<float>(srcW) / dstAspect;
            cropY = (static_cast<float>(srcH) - cropH) * 0.5f;
        }
    } else {
        if (srcAspect > dstAspect) {
            outW = dstW;
            outH = std::max(1, static_cast<int>(std::round(static_cast<float>(dstW) / srcAspect)));
            outY0 = (dstH - outH) / 2;
        } else {
            outH = dstH;
            outW = std::max(1, static_cast<int>(std::round(static_cast<float>(dstH) * srcAspect)));
            outX0 = (dstW - outW) / 2;
        }
    }

    for (int y = 0; y < outH; ++y) {
        const float fy = cropY + (static_cast<float>(y) + 0.5f) * (cropH / static_cast<float>(outH)) - 0.5f;
        const int y0 = std::clamp(static_cast<int>(std::floor(fy)), 0, srcH - 1);
        const int y1 = std::min(y0 + 1, srcH - 1);
        const float wy = std::clamp(fy - static_cast<float>(y0), 0.0f, 1.0f);

        uint8_t* dstRow = dst + (static_cast<size_t>(outY0 + y) * static_cast<size_t>(dstW) + static_cast<size_t>(outX0)) * 4U;

        for (int x = 0; x < outW; ++x) {
            const float fx = cropX + (static_cast<float>(x) + 0.5f) * (cropW / static_cast<float>(outW)) - 0.5f;
            const int x0 = std::clamp(static_cast<int>(std::floor(fx)), 0, srcW - 1);
            const int x1 = std::min(x0 + 1, srcW - 1);
            const float wx = std::clamp(fx - static_cast<float>(x0), 0.0f, 1.0f);

            const uint8_t* p00 = src + y0 * srcPitch + x0 * 4;
            const uint8_t* p10 = src + y0 * srcPitch + x1 * 4;
            const uint8_t* p01 = src + y1 * srcPitch + x0 * 4;
            const uint8_t* p11 = src + y1 * srcPitch + x1 * 4;

            for (int c = 0; c < 4; ++c) {
                const float top = static_cast<float>(p00[c]) + (static_cast<float>(p10[c]) - static_cast<float>(p00[c])) * wx;
                const float bot = static_cast<float>(p01[c]) + (static_cast<float>(p11[c]) - static_cast<float>(p01[c])) * wx;
                const float val = top + (bot - top) * wy;
                dstRow[x * 4 + c] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::round(val)), 0, 255));
            }
        }
    }
}

} // namespace

TargetDimensions targetDimensionsForKind(ImageKind kind) {
    switch (kind) {
        case ImageKind::Icon: return TargetDimensions{256, 256, true};
        case ImageKind::Logo: return TargetDimensions{640, 240, false};
        case ImageKind::Hero: return TargetDimensions{1280, 720, true};
    }
    return TargetDimensions{256, 256, true};
}

bool decodeAndResizeImage(
    const uint8_t* encodedBytes,
    size_t encodedSize,
    ImageKind kind,
    DecodedImage& outImage,
    std::string& outError
) {
    outError.clear();
    outImage.rgba.clear();
    outImage.width = 0;
    outImage.height = 0;

    if (!encodedBytes || encodedSize == 0) {
        outError = "Imagem vazia";
        return false;
    }

    // Se já estiver em SLPX pronto, apenas desserializa
    if (isValidSlpxBytes(encodedBytes, encodedSize)) {
        return decodeSlpx(encodedBytes, encodedSize, outImage, outError);
    }

    if (!isValidImageBytes(encodedBytes, encodedSize)) {
        outError = "Formato de imagem nao suportado ou corrompido";
        return false;
    }

    SDL_RWops* rw = SDL_RWFromConstMem(encodedBytes, static_cast<int>(encodedSize));
    if (!rw) {
        outError = std::string("SDL_RWFromConstMem falhou: ") + SDL_GetError();
        return false;
    }

    SDL_Surface* raw = IMG_Load_RW(rw, 1);
    if (!raw) {
        outError = std::string("Falha ao decodificar imagem: ") + IMG_GetError();
        return false;
    }

    if (raw->w <= 0 || raw->h <= 0 || raw->w > kMaxSourceDimension || raw->h > kMaxSourceDimension) {
        SDL_FreeSurface(raw);
        outError = "Resolucao da imagem excede o limite seguro (4096x4096)";
        return false;
    }

    SDL_Surface* rgbaSurf = SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_RGBA32, 0);
    SDL_FreeSurface(raw);
    if (!rgbaSurf) {
        outError = std::string("Falha ao converter para RGBA32: ") + SDL_GetError();
        return false;
    }

    const TargetDimensions target = targetDimensionsForKind(kind);
    outImage.width = target.width;
    outImage.height = target.height;
    outImage.rgba.resize(static_cast<size_t>(target.width) * static_cast<size_t>(target.height) * 4U);

    resizeRgbaBilinear(
        static_cast<const uint8_t*>(rgbaSurf->pixels),
        rgbaSurf->w,
        rgbaSurf->h,
        rgbaSurf->pitch,
        outImage.rgba.data(),
        static_cast<int>(target.width),
        static_cast<int>(target.height),
        target.cover
    );

    SDL_FreeSurface(rgbaSurf);
    return true;
}

std::vector<uint8_t> encodeSlpx(const DecodedImage& image) {
    if (image.width == 0 || image.height == 0 || image.rgba.empty()) {
        return {};
    }
    const size_t expected = static_cast<size_t>(image.width) * static_cast<size_t>(image.height) * 4U;
    if (image.rgba.size() != expected) {
        return {};
    }

    std::vector<uint8_t> out(kSlpxHeaderSize + expected);
    writeLe32(out.data(), kSlpxMagic);
    writeLe32(out.data() + 4, image.width);
    writeLe32(out.data() + 8, image.height);
    writeLe32(out.data() + 12, 1U); // RGBA8
    std::memcpy(out.data() + kSlpxHeaderSize, image.rgba.data(), expected);
    return out;
}

bool decodeSlpx(const uint8_t* data, size_t size, DecodedImage& outImage, std::string& outError) {
    outError.clear();
    uint32_t w = 0;
    uint32_t h = 0;
    if (!isValidSlpxBytes(data, size, &w, &h)) {
        outError = "Cache SLPX invalido ou corrompido";
        return false;
    }
    outImage.width = w;
    outImage.height = h;
    const size_t payload = size - kSlpxHeaderSize;
    outImage.rgba.resize(payload);
    std::memcpy(outImage.rgba.data(), data + kSlpxHeaderSize, payload);
    return true;
}

} // namespace sl
