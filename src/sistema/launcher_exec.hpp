#pragma once

#include "core/app_state.hpp"

#include <string>

namespace sl {

// Desenha transição limpa para tela preta antes de transferir controle ao jogo/homebrew
void renderBlackTransition(AppContext& ctx);

// Lança um jogo instalado (titleId) ou homebrew (.nro) com limpeza de recursos e log de Result
bool launchEntry(AppContext& ctx, const GameEntry& entry, std::string& outError);

} // namespace sl
