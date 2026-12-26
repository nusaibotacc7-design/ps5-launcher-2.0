#pragma once

#include "core/app_state.hpp"

namespace sl {

void resetSettingsState(AppContext& ctx);
void updateAndRenderSettings(AppContext& ctx, u64 kDown);

} // namespace sl
