#include "sistema/qlaunch_installer.hpp"
#include "imagens/sd_storage.hpp"
#include "sistema/logger.hpp"
#include "sistema/recovery_logic.hpp"

#include <switch.h>

#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace sl {

namespace {

constexpr size_t kMaxQlaunchNspBytes = 16U * 1024U * 1024U; // Limite defensivo de 16 MiB
constexpr size_t kMaxPayloadBytes = 0x20000U;               // 128 KiB (limite IRAM Atmosphère)

long fileSizeBytes(const std::string& path) {
    struct stat st{};
    if (stat(path.c_str(), &st) != 0) return -1;
    return static_cast<long>(st.st_size);
}

void ensureAtmosphereContentDirs() {
    mkdir("sdmc:/atmosphere", 0777);
    mkdir("sdmc:/atmosphere/contents", 0777);
    mkdir(kQlaunchTitleDir, 0777);
    mkdir(kQlaunchStagingDir, 0777);
}

} // namespace

bool isQlaunchInstalled() {
    return fileExists(kQlaunchInstalledNsp);
}

bool hasQlaunchStagingPackage() {
    return fileExists(kQlaunchStagingNsp);
}

bool installQlaunchFromSd(std::string& outMessage) {
    outMessage.clear();

    if (!hasQlaunchStagingPackage()) {
        outMessage = "Pacote nao encontrado em sdmc:/switch/SwitchLauncher/qlaunch/exefs.nsp";
        logWarn("installer", outMessage);
        return false;
    }

    std::vector<uint8_t> data;
    std::string ioErr;
    if (!readFileBounded(kQlaunchStagingNsp, kMaxQlaunchNspBytes, data, ioErr)) {
        outMessage = "Falha ao ler exefs.nsp: " + ioErr;
        logError("installer", outMessage);
        return false;
    }

    if (!isValidPfs0Header(data.data(), data.size())) {
        outMessage = "Arquivo exefs.nsp invalido ou corrompido (cabecalho PFS0).";
        logError("installer", outMessage);
        return false;
    }

    ensureAtmosphereContentDirs();

    // Guarda cópia de segurança se já existir um exefs.nsp anterior
    if (fileExists(kQlaunchInstalledNsp)) {
        std::vector<uint8_t> oldData;
        std::string bakErr;
        if (readFileBounded(kQlaunchInstalledNsp, kMaxQlaunchNspBytes, oldData, bakErr)) {
            writeFileAtomic(kQlaunchBackupNsp, oldData.data(), oldData.size(), false, false, bakErr);
        }
    }

    // Escrita atômica sem sobrescrever em caso de falha de I/O
    if (!writeFileAtomic(kQlaunchInstalledNsp, data.data(), data.size(), false, false, ioErr)) {
        outMessage = "Falha ao gravar modo HOME: " + ioErr;
        logError("installer", outMessage);
        return false;
    }

    const long installedSize = fileSizeBytes(kQlaunchInstalledNsp);
    if (installedSize <= 0 || static_cast<size_t>(installedSize) != data.size()) {
        outMessage = "Verificacao pos-instalacao falhou (tamanho divergente).";
        logError("installer", outMessage);
        return false;
    }

    outMessage = "Modo HOME instalado! Reinicie o console para ativar.";
    logInfo("installer", "exefs.nsp instalado e verificado em 0100000000001000");
    return true;
}

bool uninstallQlaunch(std::string& outMessage) {
    outMessage.clear();

    if (!isQlaunchInstalled()) {
        outMessage = "Modo HOME nao esta instalado no cartao SD.";
        return false;
    }

    if (std::remove(kQlaunchInstalledNsp) != 0) {
        outMessage = "Nao foi possivel remover atmosphere/contents/0100000000001000/exefs.nsp";
        logError("installer", outMessage);
        return false;
    }

    // Remove o diretório apenas se estiver completamente vazio (segurança para outros arquivos)
    rmdir(kQlaunchTitleDir);

    outMessage = "Modo HOME desinstalado. Reinicie para voltar ao menu original.";
    logInfo("installer", "exefs.nsp removido de 0100000000001000");
    return true;
}

std::string findHekatePayloadPath() {
    static const char* kCandidates[] = {
        "sdmc:/bootloader/payloads/hekate.bin",
        "sdmc:/bootloader/payloads/hekate_ctcaer.bin",
        "sdmc:/bootloader/update.bin",
        "sdmc:/atmosphere/reboot_payload.bin"
    };
    for (const char* p : kCandidates) {
        const long sz = fileSizeBytes(p);
        if (sz > 0 && static_cast<size_t>(sz) <= kMaxPayloadBytes) {
            return p;
        }
    }
    return "";
}

bool rebootToHekate(std::string& outError) {
    outError.clear();

    const std::string payloadPath = findHekatePayloadPath();
    if (payloadPath.empty()) {
        outError = "Payload Hekate/reboot_payload.bin nao encontrado no SD.";
        logWarn("power", outError);
        return false;
    }

    logInfo("power", "Payload detectado para reinicializacao: " + payloadPath);

    // Tenta sinalizar reboot para payload via Exosphere (Atmosphère ConfigItem 65001 = 2)
    Result rc = splInitialize();
    if (R_SUCCEEDED(rc)) {
        const Result cfgRc = splSetConfig(static_cast<SplConfigItem>(65001), 2ULL);
        splExit();
        if (R_SUCCEEDED(cfgRc)) {
            logInfo("power", "splSetConfig(65001, 2) acionado para reboot-to-payload");
            return true;
        }
        logResult("power", "splSetConfig(65001, 2)", cfgRc);
    } else {
        logResult("power", "splInitialize", rc);
    }

    // Fallback seguro: reinicialização limpa via spsm (Atmosphère redireciona conforme system_settings.ini)
    const Result spsmRc = spsmInitialize();
    if (R_SUCCEEDED(spsmRc)) {
        const Result rbRc = spsmShutdown(true);
        spsmExit();
        if (R_SUCCEEDED(rbRc)) {
            logInfo("power", "Reinicializacao solicitada via spsmShutdown(true)");
            return true;
        }
        logResult("power", "spsmShutdown(true)", rbRc);
        char buf[96]{};
        std::snprintf(buf, sizeof(buf), "Falha ao reiniciar no Hekate (0x%X).", rbRc);
        outError = buf;
        return false;
    }

    logResult("power", "spsmInitialize", spsmRc);
    char buf[96]{};
    std::snprintf(buf, sizeof(buf), "Servico de energia indisponivel (0x%X).", spsmRc);
    outError = buf;
    return false;
}

} // namespace sl
