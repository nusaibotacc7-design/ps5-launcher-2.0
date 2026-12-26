#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace sl {

struct LauncherConfig {
    int themeIndex = 0; // 0..3
    int sfxVolume = 75; // 0..100
    int bgmVolume = 35; // 0..100
    bool vibrationEnabled = true;
    bool lockScreenEnabled = true;
    std::string steamGridDbApiKey; // Opcional, lido apenas de steamgriddb.ini local
    std::vector<std::string> recents; // Chaves de até 16 itens recentes (t_... / h_...)
};

LauncherConfig loadConfig(const std::string& baseDir);
bool saveConfig(const std::string& baseDir, const LauncherConfig& cfg, std::string& outError);
void pushRecentKey(LauncherConfig& cfg, const std::string& entryKey, size_t maxItems = 16);

// Parser puro C++17 (testável no host)
LauncherConfig parseConfigIni(const std::string& content);
std::string serializeConfigIni(const LauncherConfig& cfg);
std::string parseSteamGridDbKeyIni(const std::string& content);

} // namespace sl
