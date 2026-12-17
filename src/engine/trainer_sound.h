#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace vibe {

// Continuous crank phase. Seven cylinders firing once in two revolutions,
// a two-bladed propeller, uneven exhaust pulses and filtered intake noise.
// The audio callback is the sole writer of the oscillator state.
struct TrainerSound {
    float rpm = 0, cycle = 0, hiss = 0;
    uint32_t noise = 71;
    void render(float* out, size_t frames, float throttle, float sample_rate) {
        const float target = throttle < 0 ? 0 : 610 + 1580 * throttle;
        const float smooth = 1.0f - std::exp(-(target > rpm ? 3.5f : 1.8f) / sample_rate);
        for (size_t i = 0; i < frames; ++i) {
            rpm += (target - rpm) * smooth;
            cycle += rpm / (120.0f * sample_rate);
            if (cycle >= 1.0f) cycle -= 1.0f;
            noise = noise * 1664525u + 1013904223u;
            hiss += 0.16f * ((float(noise >> 8) / 8388608.0f - 1.0f) - hiss);
            const float p = 6.2831853f * cycle;
            const float fire = 7 * p + 0.092f * std::sin(3 * p);
            const float bark = std::sin(fire) + 0.49f * std::sin(2 * fire) + 0.27f * std::sin(3 * fire);
            const float prop = std::sin(4 * p);
            out[i] = std::min(rpm / 520, 1.0f) * (0.036f * bark + 0.021f * prop +
                     0.012f * std::sin(2 * p) + 0.022f * hiss * (1.0f + 0.8f * prop));
        }
    }
};
} // namespace vibe
