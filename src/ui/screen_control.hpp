#pragma once

#include "core/app_state.hpp"

namespace sl {

void resetControlCenterState();
void updateAndRenderControlCenter(AppContext& ctx, u64 kDown);

} // namespace sl
