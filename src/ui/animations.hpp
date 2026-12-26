#pragma once

#include <SDL2/SDL.h>

namespace sl {

// Tempo delta limitado a 50ms para manter animações estáveis entre 150–300 ms
class FrameClock {
public:
    float tick();
    float dt() const { return dt_; }

private:
    Uint32 lastTicks_ = 0;
    float dt_ = 0.016f;
};

// Aproximação exponencial suave (desacoplada da taxa de quadros e sem atrasar inputs)
float smoothApproach(float current, float target, float durationSec, float dt);

} // namespace sl
