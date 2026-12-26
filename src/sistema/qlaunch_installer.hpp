#pragma once

#include <string>

namespace sl {

// Caminhos oficiais de instalação/desinstalação do modo Menu HOME (qlaunch)
constexpr const char* kQlaunchTitleDir = "sdmc:/atmosphere/contents/0100000000001000";
constexpr const char* kQlaunchInstalledNsp = "sdmc:/atmosphere/contents/0100000000001000/exefs.nsp";
constexpr const char* kQlaunchStagingDir = "sdmc:/switch/SwitchLauncher/qlaunch";
constexpr const char* kQlaunchStagingNsp = "sdmc:/switch/SwitchLauncher/qlaunch/exefs.nsp";
constexpr const char* kQlaunchBackupNsp = "sdmc:/switch/SwitchLauncher/qlaunch/exefs.nsp.bak";

bool isQlaunchInstalled();
bool hasQlaunchStagingPackage();

// Instala exefs.nsp validado (cabeçalho PFS0) de forma atômica em atmosphere/contents/0100000000001000/
bool installQlaunchFromSd(std::string& outMessage);

// Remove apenas o exefs.nsp do SwitchLauncher e a pasta 0100000000001000 se ficar vazia
bool uninstallQlaunch(std::string& outMessage);

// Localiza payload do Hekate ou reboot_payload.bin do Atmosphère
std::string findHekatePayloadPath();

// Reinicia diretamente para payload/Hekate (via Exosphere/Atmosphère) com fallback explícito
bool rebootToHekate(std::string& outError);

} // namespace sl
