#pragma once

#include "core/app_state.hpp"

namespace sl {

// Limite rígido de segurança para metadados em RAM (orçamento Etapa 1 <= 1 MiB)
constexpr size_t kMaxTitleEntries = 512;
constexpr size_t kMaxHomebrewEntries = 256;

// Escaneia jogos instalados (via ns:am / ns:vm) e homebrews (.nro em sdmc:/switch/)
void scanAllEntries(AppContext& ctx);

// Utilitário de leitura do nome/autor embutidos em um arquivo .nro (se possuir NACP)
bool readNroMetadata(const std::string& path, std::string& outName, std::string& outAuthor);

} // namespace sl
