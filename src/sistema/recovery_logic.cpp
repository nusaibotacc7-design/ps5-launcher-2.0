#include "sistema/recovery_logic.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sl {

namespace {

uint32_t readLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0])
         | (static_cast<uint32_t>(p[1]) << 8)
         | (static_cast<uint32_t>(p[2]) << 16)
         | (static_cast<uint32_t>(p[3]) << 24);
}

bool writeSmallFileAtomic(const std::string& path, const std::string& text) {
    const std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    const size_t n = std::fwrite(text.data(), 1, text.size(), f);
    std::fflush(f);
    std::fclose(f);
    if (n != text.size()) {
        std::remove(tmp.c_str());
        return false;
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        std::remove(path.c_str());
        if (std::rename(tmp.c_str(), path.c_str()) != 0) {
            std::remove(tmp.c_str());
            return false;
        }
    }
    return true;
}

} // namespace

bool isValidPfs0Header(const uint8_t* data, size_t size) {
    // Cabeçalho PFS0 mínimo: 16 bytes ("PFS0", numFiles, stringTableSize, reserved)
    if (!data || size < 16U) return false;
    if (std::memcmp(data, "PFS0", 4) != 0) return false;

    const uint32_t fileCount = readLe32(data + 4);
    const uint32_t stringTableSize = readLe32(data + 8);
    if (fileCount == 0 || fileCount > 4096U) return false;

    // Cada entrada de arquivo tem 24 bytes (offset, size, nameOffset, reserved)
    const uint64_t headerBytes = 16ULL + static_cast<uint64_t>(fileCount) * 24ULL + static_cast<uint64_t>(stringTableSize);
    if (headerBytes > size) return false;

    return true;
}

bool shouldEnterRecovery(int bootAttempts, bool comboHeld, int threshold) {
    if (comboHeld) return true;
    const int safeThreshold = std::max(1, threshold);
    return bootAttempts >= safeThreshold;
}

bool isSleepClockJump(uint64_t prevEpoch, uint64_t nowEpoch, uint64_t thresholdSec) {
    if (prevEpoch == 0 || nowEpoch <= prevEpoch) return false;
    return (nowEpoch - prevEpoch) >= thresholdSec;
}

int parseBootAttemptsText(const std::string& content) {
    size_t i = 0;
    while (i < content.size() && std::isspace(static_cast<unsigned char>(content[i]))) ++i;
    if (i >= content.size()) return 0;
    char* endPtr = nullptr;
    const long v = std::strtol(content.c_str() + i, &endPtr, 10);
    if (endPtr == content.c_str() + i || v < 0) return 0;
    return static_cast<int>(std::min<long>(v, 999));
}

std::string formatBootAttemptsText(int attempts) {
    const int clamped = std::clamp(attempts, 0, 999);
    return std::to_string(clamped) + "\n";
}

int readBootAttemptsFile(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return 0;
    char buf[64]{};
    const size_t n = std::fread(buf, 1, sizeof(buf) - 1, f);
    std::fclose(f);
    buf[n] = '\0';
    return parseBootAttemptsText(buf);
}

int incrementBootAttemptsFile(const std::string& path) {
    const int next = readBootAttemptsFile(path) + 1;
    writeSmallFileAtomic(path, formatBootAttemptsText(next));
    return next;
}

bool resetBootAttemptsFile(const std::string& path) {
    return writeSmallFileAtomic(path, formatBootAttemptsText(0));
}

} // namespace sl
