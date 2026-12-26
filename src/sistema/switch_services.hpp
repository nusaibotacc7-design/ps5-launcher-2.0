#pragma once

#include "core/app_state.hpp"

namespace sl {

// Inicializa serviços nativos do Switch com checagem explícita de Result
void initSwitchServices(AppContext& ctx);
void shutdownSwitchServices(AppContext& ctx);

// Carrega perfis reais do sistema via account.h (com avatares JPEG em memória)
void loadUserProfiles(AppContext& ctx);
void destroyUserProfiles(AppContext& ctx);

// Atualiza flag de modo portátil (720p) vs TV/Dock (1080p)
void refreshOperationMode(AppContext& ctx);

// Garante existência da árvore de pastas de dados no cartão SD
bool ensureLauncherDirectories(bool sdmcAvailable);

} // namespace sl
