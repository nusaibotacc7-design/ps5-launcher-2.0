#include "sistema/logger.hpp"

#include <cstdio>
#include <ctime>
#include <mutex>
#include <sys/stat.h>

namespace sl {

namespace {

constexpr const char* kBaseDir = "sdmc:/switch/SwitchLauncher";
constexpr const char* kLogDir = "sdmc:/switch/SwitchLauncher/logs";
constexpr const char* kLogPath = "sdmc:/switch/SwitchLauncher/logs/launcher.log";
constexpr const char* kLogOldPath = "sdmc:/switch/SwitchLauncher/logs/launcher.log.old";
constexpr long kMaxLogBytes = 256L * 1024L;

std::mutex g_logMutex;
bool g_enabled = false;

const char* levelToString(LogLevel level) {
    switch (level) {
        case LogLevel::Info: return "INFO";
        case LogLevel::Warn: return "WARN";
        case LogLevel::Error: return "ERROR";
    }
    return "INFO";
}

void rotateIfNeededLocked() {
    struct stat st{};
    if (stat(kLogPath, &st) == 0 && st.st_size >= kMaxLogBytes) {
        std::remove(kLogOldPath);
        std::rename(kLogPath, kLogOldPath);
    }
}

void formatTimestamp(char* buf, size_t bufSize) {
    std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
    if (localtime_r(&now, &tmBuf) != nullptr) {
        std::snprintf(
            buf,
            bufSize,
            "%04d-%02d-%02d %02d:%02d:%02d",
            tmBuf.tm_year + 1900,
            tmBuf.tm_mon + 1,
            tmBuf.tm_mday,
            tmBuf.tm_hour,
            tmBuf.tm_min,
            tmBuf.tm_sec
        );
    } else {
        std::snprintf(buf, bufSize, "0000-00-00 00:00:00");
    }
}

} // namespace

void loggerInit(bool sdmcAvailable) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    g_enabled = false;
    if (!sdmcAvailable) {
        return;
    }

    mkdir("sdmc:/switch", 0777);
    mkdir(kBaseDir, 0777);
    mkdir(kLogDir, 0777);
    rotateIfNeededLocked();
    g_enabled = true;

    char ts[80]{};
    formatTimestamp(ts, sizeof(ts));
    if (FILE* f = std::fopen(kLogPath, "a")) {
        std::fprintf(f, "\n[%s] [INFO] [logger] Sessao SwitchLauncher iniciada\n", ts);
        std::fclose(f);
    }
}

void loggerShutdown() {
    std::lock_guard<std::mutex> lock(g_logMutex);
    if (g_enabled) {
        char ts[80]{};
        formatTimestamp(ts, sizeof(ts));
        if (FILE* f = std::fopen(kLogPath, "a")) {
            std::fprintf(f, "[%s] [INFO] [logger] Sessao encerrada\n", ts);
            std::fclose(f);
        }
    }
    g_enabled = false;
}

void logMessage(LogLevel level, const char* tag, const std::string& message) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    if (!g_enabled) {
        return;
    }

    rotateIfNeededLocked();

    char ts[80]{};
    formatTimestamp(ts, sizeof(ts));

    if (FILE* f = std::fopen(kLogPath, "a")) {
        std::fprintf(
            f,
            "[%s] [%s] [%s] %s\n",
            ts,
            levelToString(level),
            tag ? tag : "app",
            message.c_str()
        );
        std::fclose(f);
    }
}

void logResult(const char* tag, const char* action, Result rc) {
    if (R_SUCCEEDED(rc)) {
        return;
    }
    char buf[160]{};
    std::snprintf(
        buf,
        sizeof(buf),
        "%s falhou: Result=0x%X (modulo=%u desc=%u)",
        action ? action : "chamada libnx",
        rc,
        R_MODULE(rc),
        R_DESCRIPTION(rc)
    );
    logMessage(LogLevel::Error, tag, buf);
}

} // namespace sl
