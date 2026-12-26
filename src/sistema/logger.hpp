#pragma once

#include <switch.h>
#include <string>

namespace sl {

enum class LogLevel {
    Info,
    Warn,
    Error
};

// Inicializa o logger rotativo em sdmc:/switch/SwitchLauncher/logs/launcher.log
void loggerInit(bool sdmcAvailable);
void loggerShutdown();

void logMessage(LogLevel level, const char* tag, const std::string& message);
void logResult(const char* tag, const char* action, Result rc);

inline void logInfo(const char* tag, const std::string& message) {
    logMessage(LogLevel::Info, tag, message);
}

inline void logWarn(const char* tag, const std::string& message) {
    logMessage(LogLevel::Warn, tag, message);
}

inline void logError(const char* tag, const std::string& message) {
    logMessage(LogLevel::Error, tag, message);
}

} // namespace sl
