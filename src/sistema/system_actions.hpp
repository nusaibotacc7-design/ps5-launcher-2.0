#pragma once

#include "core/app_state.hpp"

#include <cstdint>
#include <string>

namespace sl {

// Inicializa/encerra serviços opcionais de energia (psm, spsm) sem abortar boot em caso de restrição
void initExtraSystemServices(AppContext& ctx);
void shutdownExtraSystemServices(AppContext& ctx);

// Consultas reais do sistema
std::string getFirmwareVersionString();
bool getBatteryPercent(const AppContext& ctx, int& outPercent);
uint64_t readCurrentClockEpoch(const AppContext& ctx);
void formatClockDateTime(const AppContext& ctx, std::string& outTime, std::string& outDate);

// Applets nativos reais do Nintendo Switch
bool openSystemAlbum(std::string& outError);
bool openSystemControllers(std::string& outError);

// Feedback tátil HD Rumble (quando habilitado pelo usuário)
void triggerVibrationPulse(bool enabled, float strength = 0.35f, uint32_t durationMs = 110);

// Ações reais de energia
bool requestSystemSleep(std::string& outError);
bool requestSystemReboot(const AppContext& ctx, std::string& outError);
bool requestSystemShutdown(const AppContext& ctx, std::string& outError);

} // namespace sl
