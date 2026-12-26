#include "core/config.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>

namespace sl {

namespace {

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

int parseClampedInt(const std::string& value, int fallback, int minV, int maxV) {
    if (value.empty()) return fallback;
    char* endPtr = nullptr;
    const long v = std::strtol(value.c_str(), &endPtr, 10);
    if (endPtr == value.c_str()) return fallback;
    return std::clamp(static_cast<int>(v), minV, maxV);
}

bool readSmallTextFile(const std::string& path, std::string& out) {
    out.clear();
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[512]{};
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        if (out.size() + n > 64U * 1024U) {
            std::fclose(f);
            return false;
        }
        out.append(buf, n);
    }
    std::fclose(f);
    return true;
}

} // namespace

LauncherConfig parseConfigIni(const std::string& content) {
    LauncherConfig cfg{};
    std::istringstream iss(content);
    std::string line;
    while (std::getline(iss, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;

        const std::string key = trim(line.substr(0, eq));
        const std::string val = trim(line.substr(eq + 1));

        if (key == "theme_index") {
            cfg.themeIndex = parseClampedInt(val, cfg.themeIndex, 0, 3);
        } else if (key == "sfx_volume") {
            cfg.sfxVolume = parseClampedInt(val, cfg.sfxVolume, 0, 100);
        } else if (key == "bgm_volume") {
            cfg.bgmVolume = parseClampedInt(val, cfg.bgmVolume, 0, 100);
        } else if (key == "vibration_enabled") {
            cfg.vibrationEnabled = (parseClampedInt(val, cfg.vibrationEnabled ? 1 : 0, 0, 1) != 0);
        } else if (key == "lock_screen_enabled") {
            cfg.lockScreenEnabled = (parseClampedInt(val, cfg.lockScreenEnabled ? 1 : 0, 0, 1) != 0);
        } else if (key == "recents" && !val.empty()) {
            cfg.recents.clear();
            std::istringstream rs(val);
            std::string item;
            while (std::getline(rs, item, ',')) {
                item = trim(item);
                if (!item.empty() && cfg.recents.size() < 16) {
                    cfg.recents.push_back(item);
                }
            }
        }
    }
    return cfg;
}

std::string serializeConfigIni(const LauncherConfig& cfg) {
    std::ostringstream oss;
    oss << "# Configuracao SwitchLauncher\n";
    oss << "theme_index=" << std::clamp(cfg.themeIndex, 0, 3) << "\n";
    oss << "sfx_volume=" << std::clamp(cfg.sfxVolume, 0, 100) << "\n";
    oss << "bgm_volume=" << std::clamp(cfg.bgmVolume, 0, 100) << "\n";
    oss << "vibration_enabled=" << (cfg.vibrationEnabled ? 1 : 0) << "\n";
    oss << "lock_screen_enabled=" << (cfg.lockScreenEnabled ? 1 : 0) << "\n";
    oss << "recents=";
    for (size_t i = 0; i < cfg.recents.size(); ++i) {
        if (i > 0) oss << ",";
        oss << cfg.recents[i];
    }
    oss << "\n";
    return oss.str();
}

std::string parseSteamGridDbKeyIni(const std::string& content) {
    std::istringstream iss(content);
    std::string line;
    while (std::getline(iss, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq));
        const std::string val = trim(line.substr(eq + 1));
        if (key == "api_key" || key == "key") {
            return val;
        }
    }
    // Permite também um arquivo contendo apenas a chave em uma linha
    const std::string single = trim(content);
    if (!single.empty() && single.find('\n') == std::string::npos && single.find('=') == std::string::npos && single[0] != '#') {
        return single;
    }
    return "";
}

LauncherConfig loadConfig(const std::string& baseDir) {
    LauncherConfig cfg{};
    std::string raw;
    if (readSmallTextFile(baseDir + "/config.ini", raw)) {
        cfg = parseConfigIni(raw);
    }
    std::string keyRaw;
    if (readSmallTextFile(baseDir + "/steamgriddb.ini", keyRaw)) {
        cfg.steamGridDbApiKey = parseSteamGridDbKeyIni(keyRaw);
    }
    return cfg;
}

bool saveConfig(const std::string& baseDir, const LauncherConfig& cfg, std::string& outError) {
    outError.clear();
    const std::string path = baseDir + "/config.ini";
    const std::string tmpPath = path + ".tmp";
    const std::string data = serializeConfigIni(cfg);

    FILE* f = std::fopen(tmpPath.c_str(), "wb");
    if (!f) {
        outError = "Nao foi possivel criar config.ini.tmp";
        return false;
    }
    const size_t n = std::fwrite(data.data(), 1, data.size(), f);
    std::fflush(f);
    std::fclose(f);
    if (n != data.size()) {
        std::remove(tmpPath.c_str());
        outError = "Falha ao gravar config.ini.tmp";
        return false;
    }
    if (std::rename(tmpPath.c_str(), path.c_str()) != 0) {
        std::remove(path.c_str());
        if (std::rename(tmpPath.c_str(), path.c_str()) != 0) {
            std::remove(tmpPath.c_str());
            outError = "Falha ao substituir config.ini";
            return false;
        }
    }
    return true;
}

void pushRecentKey(LauncherConfig& cfg, const std::string& entryKey, size_t maxItems) {
    if (entryKey.empty()) return;
    cfg.recents.erase(
        std::remove(cfg.recents.begin(), cfg.recents.end(), entryKey),
        cfg.recents.end()
    );
    cfg.recents.insert(cfg.recents.begin(), entryKey);
    if (cfg.recents.size() > maxItems) {
        cfg.recents.resize(maxItems);
    }
}

} // namespace sl
