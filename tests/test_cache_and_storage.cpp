// Testes unitários de host (compiláveis com g++ sem devkitPro):
//   g++ -std=gnu++17 -O2 -Isrc tests/test_cache_and_storage.cpp src/core/config.cpp src/core/memory_budget.cpp src/imagens/sd_storage.cpp src/sistema/recovery_logic.cpp -o /tmp/test_sl && /tmp/test_sl

#include "core/config.hpp"
#include "core/lru_cache.hpp"
#include "core/memory_budget.hpp"
#include "imagens/sd_storage.hpp"
#include "sistema/recovery_logic.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

static std::vector<uint8_t> makeValidSlpx(uint32_t w, uint32_t h, uint8_t fill) {
    const size_t payload = static_cast<size_t>(w) * static_cast<size_t>(h) * 4U;
    std::vector<uint8_t> out(sl::kSlpxHeaderSize + payload, fill);
    const uint32_t magic = sl::kSlpxMagic;
    const uint32_t flags = 1U;
    std::memcpy(out.data(), &magic, 4);
    std::memcpy(out.data() + 4, &w, 4);
    std::memcpy(out.data() + 8, &h, 4);
    std::memcpy(out.data() + 12, &flags, 4);
    return out;
}

static void testLruItemCapAndPromotion() {
    int evicted = 0;
    std::string lastEvictedKey;
    sl::LruCache<std::string, int> cache(3, 1024, [&](const std::string& k, int&, size_t) {
        ++evicted;
        lastEvictedKey = k;
    });

    assert(cache.put("a", 1, 100));
    assert(cache.put("b", 2, 100));
    assert(cache.put("c", 3, 100));
    assert(cache.stats().items == 3);
    assert(cache.stats().bytes == 300);

    // Promove "a" para MRU; logo "b" deve ser despejado ao inserir "d"
    assert(cache.get("a") != nullptr);
    assert(cache.put("d", 4, 100));
    assert(cache.stats().items == 3);
    assert(cache.stats().evictions == 1);
    assert(evicted == 1);
    assert(lastEvictedKey == "b");
    assert(!cache.contains("b"));
    assert(cache.contains("a"));
    assert(cache.contains("c"));
    assert(cache.contains("d"));
    std::puts("[PASS] testLruItemCapAndPromotion");
}

static void testLruByteCapAndOversizeRejection() {
    sl::LruCache<std::string, int> cache(10, 500);
    assert(cache.put("x", 10, 200));
    assert(cache.put("y", 20, 200));
    assert(cache.stats().bytes == 400);

    // Item de 250 bytes força despejo de "x" (LRU) para ficar em 450 <= 500
    assert(cache.put("z", 30, 250));
    assert(cache.stats().bytes == 450);
    assert(!cache.contains("x"));
    assert(cache.contains("y"));
    assert(cache.contains("z"));

    // Item maior que o teto total (600 > 500) deve ser recusado sem apagar existentes
    assert(!cache.put("huge", 99, 600));
    assert(cache.stats().bytes == 450);
    assert(cache.contains("y"));
    assert(cache.contains("z"));

    assert(cache.trimToBytes(260) == 1);
    assert(cache.stats().bytes == 250);
    std::puts("[PASS] testLruByteCapAndOversizeRejection");
}

static void testMemoryBudgetTracking() {
    auto& mb = sl::MemoryBudget::instance();
    mb.updateBucket(sl::CacheBucket::Icons, 4, 1024U * 1024U, 12, 4, 1);
    mb.updateBucket(sl::CacheBucket::TextAtlas, 10, 64U * 1024U, 30, 10, 2);

    const sl::MemorySnapshot snap = mb.snapshot();
    assert(snap.buckets[static_cast<size_t>(sl::CacheBucket::Icons)].items == 4);
    assert(snap.buckets[static_cast<size_t>(sl::CacheBucket::Icons)].maxBytes == sl::kBudgetIconsMaxBytes);
    assert(snap.buckets[static_cast<size_t>(sl::CacheBucket::TextAtlas)].hits == 30);
    assert(snap.totalTrackedCacheBytes >= (1024U * 1024U + 64U * 1024U));
    std::puts("[PASS] testMemoryBudgetTracking");
}

static void testAtomicWriteAndRestore() {
    const std::string dir = "/tmp/switchlauncher_unit_test";
    mkdir(dir.c_str(), 0777);
    const std::string target = dir + "/icon.slpx";
    std::remove(target.c_str());
    std::remove((target + ".tmp").c_str());
    std::remove((target + ".orig").c_str());

    const auto imgA = makeValidSlpx(8, 8, 0x11);
    const auto imgB = makeValidSlpx(8, 8, 0xAA);
    const std::vector<uint8_t> garbage = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13};

    std::string err;
    assert(sl::writeFileAtomic(target, imgA.data(), imgA.size(), true, true, err));
    assert(sl::fileExists(target));
    assert(!sl::fileExists(target + ".tmp"));
    assert(!sl::hasOriginalBackup(target));

    // Dados inválidos NÃO devem apagar nem sobrescrever o arquivo válido existente
    assert(!sl::writeFileAtomic(target, garbage.data(), garbage.size(), true, true, err));
    assert(!err.empty());
    assert(!sl::fileExists(target + ".tmp"));

    std::vector<uint8_t> check;
    assert(sl::readFileBounded(target, 4096, check, err));
    assert(check == imgA);

    // Substituição válida cria backup .orig da imagem A
    assert(sl::writeFileAtomic(target, imgB.data(), imgB.size(), true, true, err));
    assert(sl::hasOriginalBackup(target));
    assert(sl::readFileBounded(target, 4096, check, err));
    assert(check == imgB);

    // Restauração devolve exatamente a imagem A
    assert(sl::restoreOriginalFile(target, err));
    assert(!sl::hasOriginalBackup(target));
    assert(sl::readFileBounded(target, 4096, check, err));
    assert(check == imgA);

    // Chaves determinísticas e seguras para FAT32
    assert(sl::makeEntryKey(0x01007EF00011E000ULL, "") == "t_01007ef00011e000");
    assert(sl::makeEntryKey(0, "sdmc:/switch/app/test.nro") == sl::makeEntryKey(0, "sdmc:/switch/app/test.nro"));
    assert(sl::makeEntryKey(0, "sdmc:/switch/app/a.nro") != sl::makeEntryKey(0, "sdmc:/switch/app/b.nro"));

    std::remove(target.c_str());
    rmdir(dir.c_str());
    std::puts("[PASS] testAtomicWriteAndRestore");
}

static void testSlpxCorruptionRejected() {
    auto valid = makeValidSlpx(4, 4, 0x77);
    assert(sl::isValidSlpxBytes(valid.data(), valid.size()));
    assert(sl::isValidImageBytes(valid.data(), valid.size()));

    // Truncar 1 byte deve invalidar imediatamente
    assert(!sl::isValidSlpxBytes(valid.data(), valid.size() - 1));
    assert(!sl::isValidImageBytes(valid.data(), valid.size() - 1));
    std::puts("[PASS] testSlpxCorruptionRejected");
}

static void testConfigSerializationAndRecents() {
    sl::LauncherConfig cfg{};
    cfg.themeIndex = 2;
    cfg.sfxVolume = 85;
    cfg.bgmVolume = 20;
    cfg.vibrationEnabled = false;
    cfg.lockScreenEnabled = true;
    sl::pushRecentKey(cfg, "t_0001", 3);
    sl::pushRecentKey(cfg, "t_0002", 3);
    sl::pushRecentKey(cfg, "t_0003", 3);
    sl::pushRecentKey(cfg, "t_0004", 3);
    assert(cfg.recents.size() == 3);
    assert(cfg.recents[0] == "t_0004");
    // Re-inserir item existente move para o topo sem duplicar
    sl::pushRecentKey(cfg, "t_0002", 3);
    assert(cfg.recents.size() == 3);
    assert(cfg.recents[0] == "t_0002");

    const std::string serialized = sl::serializeConfigIni(cfg);
    const sl::LauncherConfig parsed = sl::parseConfigIni(serialized);
    assert(parsed.themeIndex == 2);
    assert(parsed.sfxVolume == 85);
    assert(parsed.bgmVolume == 20);
    assert(parsed.vibrationEnabled == false);
    assert(parsed.lockScreenEnabled == true);
    assert(parsed.recents.size() == 3);
    assert(parsed.recents[0] == "t_0002");

    // Retrocompatibilidade: INI antigo sem vibration_enabled/lock_screen_enabled usa defaults true
    const sl::LauncherConfig legacy = sl::parseConfigIni("theme_index=1\nsfx_volume=50\nbgm_volume=10\n");
    assert(legacy.themeIndex == 1);
    assert(legacy.vibrationEnabled == true);
    assert(legacy.lockScreenEnabled == true);

    // Chave SteamGridDB em INI ou linha única
    assert(sl::parseSteamGridDbKeyIni("# comentario\napi_key=abc123\n") == "abc123");
    assert(sl::parseSteamGridDbKeyIni("xyz987\n") == "xyz987");
    assert(sl::parseSteamGridDbKeyIni("").empty());
    std::puts("[PASS] testConfigSerializationAndRecents");
}

static void testPfs0Validation() {
    // PFS0 mínimo válido: 1 arquivo + string table de 8 bytes
    std::vector<uint8_t> valid(16 + 24 + 8, 0);
    valid[0] = 'P'; valid[1] = 'F'; valid[2] = 'S'; valid[3] = '0';
    valid[4] = 1; // fileCount = 1
    valid[8] = 8; // stringTableSize = 8
    assert(sl::isValidPfs0Header(valid.data(), valid.size()));

    // Truncado deve ser rejeitado
    assert(!sl::isValidPfs0Header(valid.data(), valid.size() - 1));
    // Magic errado deve ser rejeitado
    valid[0] = 'X';
    assert(!sl::isValidPfs0Header(valid.data(), valid.size()));
    // fileCount = 0 deve ser rejeitado
    valid[0] = 'P';
    valid[4] = 0;
    assert(!sl::isValidPfs0Header(valid.data(), valid.size()));
    std::puts("[PASS] testPfs0Validation");
}

static void testRecoveryAndSleepClockJump() {
    // Regras de entrada em recuperação
    assert(!sl::shouldEnterRecovery(0, false, 2));
    assert(!sl::shouldEnterRecovery(1, false, 2));
    assert(sl::shouldEnterRecovery(2, false, 2));
    assert(sl::shouldEnterRecovery(0, true, 2));

    // Regras de detecção de retorno do repouso por salto de relógio
    assert(!sl::isSleepClockJump(0, 5000, 15));
    assert(!sl::isSleepClockJump(1000, 1005, 15));
    assert(!sl::isSleepClockJump(1000, 900, 15)); // relógio voltou
    assert(sl::isSleepClockJump(1000, 1015, 15));
    assert(sl::isSleepClockJump(1000, 1300, 15));

    // Sentinela em arquivo temporário
    const std::string sentinel = "/tmp/switchlauncher_boot_attempts.bin";
    std::remove(sentinel.c_str());
    assert(sl::readBootAttemptsFile(sentinel) == 0);
    assert(sl::incrementBootAttemptsFile(sentinel) == 1);
    assert(sl::incrementBootAttemptsFile(sentinel) == 2);
    assert(sl::readBootAttemptsFile(sentinel) == 2);
    assert(sl::resetBootAttemptsFile(sentinel));
    assert(sl::readBootAttemptsFile(sentinel) == 0);
    std::remove(sentinel.c_str());

    // Parsers defensivos
    assert(sl::parseBootAttemptsText("corrompido") == 0);
    assert(sl::parseBootAttemptsText("-5") == 0);
    assert(sl::parseBootAttemptsText("3\n") == 3);
    std::puts("[PASS] testRecoveryAndSleepClockJump");
}

int main() {
    testLruItemCapAndPromotion();
    testLruByteCapAndOversizeRejection();
    testMemoryBudgetTracking();
    testAtomicWriteAndRestore();
    testSlpxCorruptionRejected();
    testConfigSerializationAndRecents();
    testPfs0Validation();
    testRecoveryAndSleepClockJump();
    std::puts("Todos os testes unitarios passaram.");
    return 0;
}
