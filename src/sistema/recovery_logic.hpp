#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace sl {

constexpr int kRecoveryBootThreshold = 2;
constexpr uint64_t kDefaultSleepClockJumpSec = 15ULL;

// Valida cabeçalho PFS0 (exefs.nsp) antes de instalar no Atmosphere
bool isValidPfs0Header(const uint8_t* data, size_t size);

// Decide se deve abrir a tela mínima de recuperação segura no boot
bool shouldEnterRecovery(int bootAttempts, bool comboHeld, int threshold = kRecoveryBootThreshold);

// Detecta retorno do modo de repouso por salto positivo do relógio do sistema
bool isSleepClockJump(uint64_t prevEpoch, uint64_t nowEpoch, uint64_t thresholdSec = kDefaultSleepClockJumpSec);

// Parsers puros do arquivo sentinela boot_attempts.bin
int parseBootAttemptsText(const std::string& content);
std::string formatBootAttemptsText(int attempts);

// Operações no arquivo sentinela no cartão SD (ou caminho temporário em testes de host)
int readBootAttemptsFile(const std::string& path);
int incrementBootAttemptsFile(const std::string& path);
bool resetBootAttemptsFile(const std::string& path);

inline std::string getBootSentinelPath(const std::string& baseDir) {
    return baseDir + "/boot_attempts.bin";
}

} // namespace sl
