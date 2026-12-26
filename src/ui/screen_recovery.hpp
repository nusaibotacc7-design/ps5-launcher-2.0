#pragma once

#include "core/app_state.hpp"

namespace sl {

void resetRecoveryState();
void updateAndRenderRecovery(AppContext& ctx, u64 kDown);

} // namespace sl
