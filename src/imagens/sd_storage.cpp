#include "imagens/sd_storage.hpp"

#include <cstdio>
#include <cstring>
#include <sys/stat.h>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace sl {

namespace {

uint64_t fnv1a64(const std::string& input) {
    uint64_t hash = 14695981039346656037ULL;
    for (unsigned char c : input) {
        hash ^= static_cast<uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}

uint32_t readLe32(const uint8_t* ptr) {
    return static_cast<uint32_t>(ptr[0]) |
           (static_cast<uint32_t>(ptr[1]) << 8) |
           (static_cast<uint32_t>(ptr[2]) << 16) |
           (static_cast<uint32_t>(ptr[3]) << 24);
}

bool removeAndRename(const std::string& src, const std::string& dst) {
    if (std::rename(src.c_str(), dst.c_str()) == 0) {
        return true;
    }
    // Em FAT32 (sdmc:/ do Switch), rename pode falhar se o destino já existir
    std::remove(dst.c_str());
    return std::rename(src.c_str(), dst.c_str()) == 0;
}

} // namespace

std::string makeEntryKey(uint64_t titleId, const std::string& path) {
    char buf[32]{};
    if (titleId != 0) {
        std::snprintf(buf, sizeof(buf), "t_%016llx", static_cast<unsigned long long>(titleId));
        return buf;
    }
    std::snprintf(buf, sizeof(buf), "h_%016llx", static_cast<unsigned long long>(fnv1a64(path)));
    return buf;
}

const char* imageKindFolder(ImageKind kind) {
    switch (kind) {
        case ImageKind::Icon: return "icons";
        case ImageKind::Logo: return "logos";
        case ImageKind::Hero: return "hero";
    }
    return "icons";
}

bool isValidSlpxBytes(const uint8_t* data, size_t size, uint32_t* outW, uint32_t* outH) {
    if (!data || size < kSlpxHeaderSize) {
        return false;
    }
    if (readLe32(data) != kSlpxMagic) {
        return false;
    }
    const uint32_t w = readLe32(data + 4);
    const uint32_t h = readLe32(data + 8);
    const uint32_t flags = readLe32(data + 12);
    if (flags != 1 || w == 0 || h == 0 || w > 4096 || h > 4096) {
        return false;
    }
    const size_t expectedPayload = static_cast<size_t>(w) * static_cast<size_t>(h) * 4U;
    if (size != kSlpxHeaderSize + expectedPayload) {
        return false;
    }
    if (outW) *outW = w;
    if (outH) *outH = h;
    return true;
}

bool isValidImageBytes(const uint8_t* data, size_t size) {
    if (!data || size < 12) {
        return false;
    }
    // SLPX pré-redimensionado
    if (isValidSlpxBytes(data, size)) {
        return true;
    }
    // PNG
    static const uint8_t kPngSig[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    if (size >= 8 && std::memcmp(data, kPngSig, 8) == 0) {
        return true;
    }
    // JPEG
    if (data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF) {
        return true;
    }
    // WebP ("RIFF....WEBP")
    if (size >= 12 &&
        std::memcmp(data, "RIFF", 4) == 0 &&
        std::memcmp(data + 8, "WEBP", 4) == 0) {
        return true;
    }
    // BMP
    if (data[0] == 'B' && data[1] == 'M') {
        return true;
    }
    return false;
}

bool isValidImageFile(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;

    struct stat st{};
    if (stat(path.c_str(), &st) != 0 || st.st_size < 12) {
        std::fclose(f);
        return false;
    }

    uint8_t header[16]{};
    const size_t n = std::fread(header, 1, sizeof(header), f);
    std::fclose(f);

    if (n >= kSlpxHeaderSize && readLe32(header) == kSlpxMagic) {
        const uint32_t w = readLe32(header + 4);
        const uint32_t h = readLe32(header + 8);
        const uint32_t flags = readLe32(header + 12);
        if (flags != 1 || w == 0 || h == 0 || w > 4096 || h > 4096) return false;
        const size_t expected = kSlpxHeaderSize + static_cast<size_t>(w) * static_cast<size_t>(h) * 4U;
        return static_cast<size_t>(st.st_size) == expected;
    }

    return isValidImageBytes(header, n);
}

bool fileExists(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool hasOriginalBackup(const std::string& finalPath) {
    return fileExists(finalPath + ".orig");
}

bool writeFileAtomic(
    const std::string& finalPath,
    const uint8_t* data,
    size_t size,
    bool requireImageValidation,
    bool preserveOriginalBackup,
    std::string& outError
) {
    outError.clear();

    if (!data || size == 0) {
        outError = "Buffer de imagem vazio";
        return false;
    }

    if (requireImageValidation && !isValidImageBytes(data, size)) {
        outError = "Assinatura ou integridade de imagem invalida";
        return false;
    }

    const std::string tmpPath = finalPath + ".tmp";
    std::remove(tmpPath.c_str());

    FILE* f = std::fopen(tmpPath.c_str(), "wb");
    if (!f) {
        outError = "Nao foi possivel criar arquivo temporario (.tmp)";
        return false;
    }

    size_t written = 0;
    constexpr size_t kChunk = 64U * 1024U;
    while (written < size) {
        const size_t toWrite = (size - written > kChunk) ? kChunk : (size - written);
        const size_t n = std::fwrite(data + written, 1, toWrite, f);
        if (n != toWrite) {
            std::fclose(f);
            std::remove(tmpPath.c_str());
            outError = "Falha ao gravar arquivo temporario (espaco insuficiente ou erro no SD)";
            return false;
        }
        written += n;
    }

    if (std::fflush(f) != 0) {
        std::fclose(f);
        std::remove(tmpPath.c_str());
        outError = "Falha ao sincronizar buffer do arquivo temporario";
        return false;
    }

#ifndef _WIN32
    fsync(fileno(f));
#endif
    std::fclose(f);

    if (requireImageValidation && !isValidImageFile(tmpPath)) {
        std::remove(tmpPath.c_str());
        outError = "Validacao pos-gravacao falhou; arquivo original preservado";
        return false;
    }

    // Guarda backup único da imagem original antes da primeira substituição
    if (preserveOriginalBackup && fileExists(finalPath) && !hasOriginalBackup(finalPath)) {
        const std::string origPath = finalPath + ".orig";
        if (std::rename(finalPath.c_str(), origPath.c_str()) != 0) {
            std::remove(tmpPath.c_str());
            outError = "Falha ao criar backup (.orig) da imagem existente";
            return false;
        }
    }

    if (!removeAndRename(tmpPath, finalPath)) {
        std::remove(tmpPath.c_str());
        outError = "Falha ao substituir arquivo final atomicamente";
        return false;
    }

    return true;
}

bool readFileBounded(
    const std::string& path,
    size_t maxBytes,
    std::vector<uint8_t>& outData,
    std::string& outError
) {
    outData.clear();
    outError.clear();

    struct stat st{};
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
        outError = "Arquivo nao encontrado";
        return false;
    }
    if (st.st_size <= 0) {
        outError = "Arquivo vazio";
        return false;
    }
    if (static_cast<size_t>(st.st_size) > maxBytes) {
        outError = "Arquivo excede o limite de memoria permitido";
        return false;
    }

    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        outError = "Nao foi possivel abrir o arquivo";
        return false;
    }

    outData.resize(static_cast<size_t>(st.st_size));
    const size_t read = std::fread(outData.data(), 1, outData.size(), f);
    std::fclose(f);

    if (read != outData.size()) {
        outData.clear();
        outError = "Leitura incompleta do arquivo";
        return false;
    }
    return true;
}

bool restoreOriginalFile(const std::string& finalPath, std::string& outError) {
    outError.clear();
    const std::string origPath = finalPath + ".orig";
    if (!fileExists(origPath)) {
        outError = "Nenhum backup original encontrado";
        return false;
    }
    if (!isValidImageFile(origPath)) {
        outError = "Backup original esta corrompido";
        return false;
    }
    if (!removeAndRename(origPath, finalPath)) {
        outError = "Falha ao restaurar imagem original";
        return false;
    }
    return true;
}

std::string buildCachePath(const std::string& baseDir, ImageKind kind, const std::string& key) {
    return baseDir + "/cache/" + imageKindFolder(kind) + "/" + key + ".slpx";
}

std::string findCustomImagePath(const std::string& baseDir, ImageKind kind, const std::string& key) {
    static const char* kExts[] = {".png", ".jpg", ".jpeg", ".webp"};
    const std::string prefix = baseDir + "/custom/" + imageKindFolder(kind) + "/" + key;
    for (const char* ext : kExts) {
        const std::string candidate = prefix + ext;
        if (fileExists(candidate)) {
            return candidate;
        }
    }
    return "";
}

} // namespace sl
