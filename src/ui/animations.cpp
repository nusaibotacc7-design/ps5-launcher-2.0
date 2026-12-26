#include "ui/animations.hpp"

#include <algorithm>
#include <cmath>

namespace sl {

float FrameClock::tick() {
    const Uint32 now = SDL_GetTicks();
    if (lastTicks_ == 0) {
        lastTicks_ = now;
        dt_ = 0.016f;
        return dt_;
    }
    const float raw = static_cast<float>(now - lastTicks_) / 1000.0f;
    lastTicks_ = now;
    dt_ = std::clamp(raw, 0.001f, 0.050f);
    return dt_;
}

float smoothApproach(float current, float target, float durationSec, float dt) {
    if (durationSec <= 0.001f) return target;
    // Constante de decaimento calibrada para atingir ~96% do alvo no tempo informado
    const float k = 3.2f / durationSec;
    const float factor = 1.0f - std::exp(-k * dt);
    const float next = current + (target - current) * factor;
    if (std::fabs(target - next) < 0.002f) {
        return target;
    }
    return next;
}

} // namespace sl
