#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sl {

enum class ImageKind {
    Icon,
    Logo,
    Hero
};

// Formato binário pré-redimensionado "SLPX" para carregamento instantâneo sem pico de decodificação
// Layout (16 bytes little-endian): magic[4]="SLPX", width(u32), height(u32), flags(u32=1 RGBA8)
constexpr uint32_t kSlpxMagic = 0x58504C53U; // "SLPX"
constexpr size_t kSlpxHeaderSize = 16;

// Gera chave hexadecimal segura (FAT32) a partir do Title ID ou caminho do homebrew
std::string makeEntryKey(uint64_t titleId, const std::string& path);

const char* imageKindFolder(ImageKind kind);

// Valida assinatura de PNG, JPEG, WebP, BMP ou SLPX pré-redimensionado
bool isValidImageBytes(const uint8_t* data, size_t size);
bool isValidSlpxBytes(const uint8_t* data, size_t size, uint32_t* outW = nullptr, uint32_t* outH = nullptr);
bool isValidImageFile(const std::string& path);

// Escrita atômica em arquivo temporário (.tmp) -> validação -> substituição segura.
// Em caso de falha, remove apenas o .tmp e preserva o arquivo final existente intacto.
bool writeFileAtomic(
    const std::string& finalPath,
    const uint8_t* data,
    size_t size,
    bool requireImageValidation,
    bool preserveOriginalBackup,
    std::string& outError
);

// Leitura segura com limite máximo de bytes para evitar alocações gigantes
bool readFileBounded(
    const std::string& path,
    size_t maxBytes,
    std::vector<uint8_t>& outData,
    std::string& outError
);

bool fileExists(const std::string& path);
bool hasOriginalBackup(const std::string& finalPath);
bool restoreOriginalFile(const std::string& finalPath, std::string& outError);

std::string buildCachePath(const std::string& baseDir, ImageKind kind, const std::string& key);
std::string findCustomImagePath(const std::string& baseDir, ImageKind kind, const std::string& key);

} // namespace sl
