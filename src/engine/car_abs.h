#pragma once
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>

namespace vibe::car_response {

// Reserve some grip for the steering input. Return it to braking as
// the rack centres. The rear needs lateral grip until the tail follows,
// even if the driver has already straightened the front wheels.
inline float braking_slip(float straight, bool front, float steer, float tan_angle) {
    const float lateral = std::abs(tan_angle);
    const float reserve = front ?
        .32f * glm::smoothstep(.018f, .10f, lateral) * glm::smoothstep(.005f, .05f, std::abs(steer)) :
        .60f * glm::smoothstep(.012f, .060f, lateral);
    return std::max(.02f, straight * (1.f - reserve));
}

// One physics substep. Keep the same contact speed for both ends of
// the measurement, including on the inside wheel and in reverse.
struct BrakeSample {
    float initial_spin;  // rad/s before drive, brakes, road and differential
    float spin_to_roll;  // radius / signed road speed along the wheel
    float full_step;     // rad/s the service brake could remove at full pressure

    float pressure(float previous, float spin, float target, float h, float strength, bool damp) const {
        const float error = target - (1.f - spin * spin_to_roll);
        float delta = h * strength * 30.f * error / target * (error < 0.f ? 1.f : .25f);
        if (damp) {
            // Ease pressure as a wheel slows rapidly, then restore it
            // as it spins up. Bound the feedback on light wheels and
            // near a stop by the slip change one brake step could cause.
            const float slowing = (initial_spin - spin) * spin_to_roll;
            const float authority = full_step * std::abs(spin_to_roll);
            delta -= std::min(3.f * strength, .45f / std::max(authority, .001f)) * slowing;
        }
        return std::clamp(previous + delta, .05f, 1.f);
    }
};

}  // namespace vibe::car_response
