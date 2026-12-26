#pragma once

#include "imagens/sd_storage.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace sl {

struct DecodedImage {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> rgba; // width * height * 4 bytes (RGBA8888)
};

struct TargetDimensions {
    uint32_t width = 0;
    uint32_t height = 0;
    bool cover = true; // true = preenche recortando bordas (Icon/Hero), false = cabe inteiro (Logo)
};

TargetDimensions targetDimensionsForKind(ImageKind kind);

// Decodifica PNG/JPEG/WebP/BMP em memória (com teto rígido de dimensões) e redimensiona uma única vez
bool decodeAndResizeImage(
    const uint8_t* encodedBytes,
    size_t encodedSize,
    ImageKind kind,
    DecodedImage& outImage,
    std::string& outError
);

// Serializa / desserializa imagem já pronta no formato binário compacto "SLPX"
std::vector<uint8_t> encodeSlpx(const DecodedImage& image);
bool decodeSlpx(const uint8_t* data, size_t size, DecodedImage& outImage, std::string& outError);

} // namespace sl
