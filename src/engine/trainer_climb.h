#pragma once
#include "engine/flight_model.h"
#include <algorithm>
#include <cmath>

namespace vibe::flight {
// Hands-off demonstration flight. Accelerate before asking for a climb.
// Leave the wing at the trimmed angle even when the runway drops away.
inline void trainer_climb(const State& s, Controls& c, float agl) {
    const auto a = for_stand(aircraft::kJets);
    const float speed = glm::length(s.vel);
    const float weight = 9.81f * a.mass;
    const float qS = 0.5f * air_density(s.pos.y) * speed * speed * a.wing_area;
    const float trim = std::clamp((weight / std::max(qS, 1.0f) - a.cl0) / a.cl_alpha, -.05f, .20f);
    const float climb = glm::smoothstep(22.0f, 33.0f, speed) * std::clamp(.004f * (150.0f - agl), -.08f, .11f);
    const float pitch = std::asin(std::clamp(s.fwd.y, -1.0f, 1.0f));
    c.pitch = std::clamp(1.7f * (trim + climb - pitch) - .22f * s.rate.y, -.40f, .40f);
    c.roll = std::clamp(.006f - 1.45f * bank_angle(s), -.4f, .4f);
    c.yaw = .035f * angle_of_attack(s) / .278f;
    c.gear_down = true;
    c.afterburner = false;
}
} // namespace vibe::flight
