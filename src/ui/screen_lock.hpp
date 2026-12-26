#pragma once

#include "core/app_state.hpp"

namespace sl {

void resetLockScreenState(AppContext& ctx);
void updateAndRenderLockScreen(AppContext& ctx, u64 kDown);

} // namespace sl
