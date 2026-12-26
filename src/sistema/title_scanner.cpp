#include "sistema/title_scanner.hpp"
#include "sistema/logger.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <memory>
#include <sys/stat.h>

namespace sl {

namespace {

constexpr u32 kNroMagic = 0x304F524E;   // "NRO0"
constexpr u32 kAssetMagic = 0x54455341; // "ASET"

bool endsWithNro(const std::string& name) {
    if (name.size() < 4) return false;
    const size_t n = name.size();
    return name[n - 4] == '.' &&
           std::tolower(static_cast<unsigned char>(name[n - 3])) == 'n' &&
           std::tolower(static_cast<unsigned char>(name[n - 2])) == 'r' &&
           std::tolower(static_cast<unsigned char>(name[n - 1])) == 'o';
}

std::string stripExtension(const std::string& filename) {
    const size_t dot = filename.find_last_of('.');
    if (dot == std::string::npos || dot == 0) return filename;
    return filename.substr(0, dot);
}

bool compareByNameAsc(const GameEntry& a, const GameEntry& b) {
    const size_t len = std::min(a.name.size(), b.name.size());
    for (size_t i = 0; i < len; ++i) {
        const unsigned char ca = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(a.name[i])));
        const unsigned char cb = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(b.name[i])));
        if (ca != cb) return ca < cb;
    }
    return a.name.size() < b.name.size();
}

void scanInstalledTitles(AppContext& ctx) {
    ctx.titles.clear();
    if (!ctx.nsReady) {
        logWarn("scanner", "Servico ns indisponivel; lista de jogos instalados ignorada");
        return;
    }

    // Reutiliza um único buffer no heap (~144 KiB) e libera ao sair desta função
    auto ctrlData = std::make_unique<NsApplicationControlData>();
    if (!ctrlData) {
        logError("scanner", "Falha ao alocar NsApplicationControlData");
        return;
    }

    constexpr s32 kBatchSize = 32;
    NsApplicationRecord records[kBatchSize]{};
    s32 offset = 0;

    while (ctx.titles.size() < kMaxTitleEntries) {
        s32 entryCount = 0;
        Result rc = nsListApplicationRecord(records, kBatchSize, offset, &entryCount);
        if (R_FAILED(rc)) {
            logResult("scanner", "nsListApplicationRecord", rc);
            break;
        }
        if (entryCount <= 0) {
            break;
        }

        for (s32 i = 0; i < entryCount && ctx.titles.size() < kMaxTitleEntries; ++i) {
            const u64 appId = records[i].application_id;
            if (appId == 0) continue;

            GameEntry entry{};
            entry.kind = EntryKind::Title;
            entry.titleId = appId;

            std::memset(ctrlData.get(), 0, sizeof(NsApplicationControlData));
            u64 actualSize = 0;
            Result ctrlRc = nsGetApplicationControlData(
                NsApplicationControlSource_Storage,
                appId,
                ctrlData.get(),
                sizeof(NsApplicationControlData),
                &actualSize
            );

            if (R_SUCCEEDED(ctrlRc) && actualSize >= sizeof(NacpStruct)) {
                NacpLanguageEntry* lang = nullptr;
                Result langRc = nacpGetLanguageEntry(&ctrlData->nacp, &lang);
                if (R_SUCCEEDED(langRc) && lang != nullptr) {
                    entry.name = std::string(lang->name, strnlen(lang->name, sizeof(lang->name)));
                    entry.author = std::string(lang->author, strnlen(lang->author, sizeof(lang->author)));
                } else {
                    logResult("scanner", "nacpGetLanguageEntry", langRc);
                }
            } else if (R_FAILED(ctrlRc)) {
                logResult("scanner", "nsGetApplicationControlData", ctrlRc);
            }

            if (entry.name.empty()) {
                char idBuf[24]{};
                std::snprintf(idBuf, sizeof(idBuf), "%016lX", static_cast<unsigned long>(appId));
                entry.name = idBuf;
            }
            if (entry.author.empty()) {
                entry.author = "Nintendo Switch";
            }

            ctx.titles.push_back(std::move(entry));
        }

        offset += entryCount;
        if (entryCount < kBatchSize) {
            break;
        }
    }

    std::sort(ctx.titles.begin(), ctx.titles.end(), compareByNameAsc);

    char msg[96]{};
    std::snprintf(msg, sizeof(msg), "Jogos instalados encontrados: %zu", ctx.titles.size());
    logInfo("scanner", msg);
}

void scanHomebrewDir(const std::string& dirPath, int depth, std::vector<GameEntry>& out) {
    if (depth > 2 || out.size() >= kMaxHomebrewEntries) {
        return;
    }

    DIR* dir = opendir(dirPath.c_str());
    if (!dir) {
        return;
    }

    while (out.size() < kMaxHomebrewEntries) {
        struct dirent* ent = readdir(dir);
        if (!ent) break;

        const char* dname = ent->d_name;
        if (!dname || dname[0] == '.') {
            continue;
        }

        const std::string nameStr(dname);
        const std::string fullPath = (dirPath.back() == '/') ? (dirPath + nameStr) : (dirPath + "/" + nameStr);

        struct stat st{};
        if (stat(fullPath.c_str(), &st) != 0) {
            continue;
        }

        if (S_ISDIR(st.st_mode)) {
            scanHomebrewDir(fullPath, depth + 1, out);
        } else if (S_ISREG(st.st_mode) && endsWithNro(nameStr)) {
            GameEntry entry{};
            entry.kind = EntryKind::Homebrew;
            entry.path = fullPath;

            if (!readNroMetadata(fullPath, entry.name, entry.author)) {
                entry.name = stripExtension(nameStr);
                entry.author = "Homebrew";
            }
            if (entry.name.empty()) {
                entry.name = stripExtension(nameStr);
            }
            if (entry.author.empty()) {
                entry.author = "Homebrew";
            }

            out.push_back(std::move(entry));
        }
    }

    closedir(dir);
}

} // namespace

bool readNroMetadata(const std::string& path, std::string& outName, std::string& outAuthor) {
    outName.clear();
    outAuthor.clear();

    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        return false;
    }

    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        return false;
    }
    const long fileSize = std::ftell(f);
    if (fileSize < 0x80) {
        std::fclose(f);
        return false;
    }

    u32 nroMagic = 0;
    u32 nroSize = 0;
    if (std::fseek(f, 0x10, SEEK_SET) != 0 ||
        std::fread(&nroMagic, sizeof(nroMagic), 1, f) != 1 ||
        std::fseek(f, 0x18, SEEK_SET) != 0 ||
        std::fread(&nroSize, sizeof(nroSize), 1, f) != 1) {
        std::fclose(f);
        return false;
    }

    if (nroMagic != kNroMagic || static_cast<long>(nroSize) + 0x38 > fileSize) {
        std::fclose(f);
        return false;
    }

    u32 assetMagic = 0;
    u64 nacpOffset = 0;
    u64 nacpSize = 0;
    if (std::fseek(f, static_cast<long>(nroSize), SEEK_SET) != 0 ||
        std::fread(&assetMagic, sizeof(assetMagic), 1, f) != 1 ||
        std::fseek(f, static_cast<long>(nroSize) + 0x18, SEEK_SET) != 0 ||
        std::fread(&nacpOffset, sizeof(nacpOffset), 1, f) != 1 ||
        std::fread(&nacpSize, sizeof(nacpSize), 1, f) != 1) {
        std::fclose(f);
        return false;
    }

    if (assetMagic != kAssetMagic || nacpSize != sizeof(NacpStruct)) {
        std::fclose(f);
        return false;
    }

    const long absNacp = static_cast<long>(nroSize) + static_cast<long>(nacpOffset);
    if (absNacp < 0 || absNacp + static_cast<long>(sizeof(NacpStruct)) > fileSize) {
        std::fclose(f);
        return false;
    }

    auto nacp = std::make_unique<NacpStruct>();
    if (!nacp) {
        std::fclose(f);
        return false;
    }

    const bool readOk =
        std::fseek(f, absNacp, SEEK_SET) == 0 &&
        std::fread(nacp.get(), sizeof(NacpStruct), 1, f) == 1;
    std::fclose(f);

    if (!readOk) {
        return false;
    }

    NacpLanguageEntry* lang = nullptr;
    Result rc = nacpGetLanguageEntry(nacp.get(), &lang);
    if (R_FAILED(rc) || lang == nullptr) {
        return false;
    }

    outName = std::string(lang->name, strnlen(lang->name, sizeof(lang->name)));
    outAuthor = std::string(lang->author, strnlen(lang->author, sizeof(lang->author)));
    return !outName.empty();
}

void scanAllEntries(AppContext& ctx) {
    scanInstalledTitles(ctx);

    ctx.homebrews.clear();
    if (ctx.sdmcMounted) {
        scanHomebrewDir("sdmc:/switch", 0, ctx.homebrews);
        std::sort(ctx.homebrews.begin(), ctx.homebrews.end(), compareByNameAsc);
    } else {
        logWarn("scanner", "Cartao SD nao montado; lista de homebrews ignorada");
    }

    char status[160]{};
    std::snprintf(
        status,
        sizeof(status),
        "%zu jogos instalados  |  %zu homebrews",
        ctx.titles.size(),
        ctx.homebrews.size()
    );
    ctx.scanStatusMessage = status;
    logInfo("scanner", status);

    ctx.selectedItemIndex = 0;
    ctx.scrollOffset = 0;
}

} // namespace sl
