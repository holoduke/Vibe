#pragma once

#include "engine/physics_types.h"
#include <glm/gtc/quaternion.hpp>

namespace vibe::vehicle_pose {

// A place between two places (rigid: turned the short way, moved in a straight line).
inline glm::mat4 mix_pose(const glm::mat4& a, const glm::mat4& b, float t) {
    const glm::mat3 ra(a), rb(b);
    if (glm::determinant(ra) <= 0.0f || glm::determinant(rb) <= 0.0f) return t < 0.5f ? a : b;
    glm::mat4 m = glm::mat4_cast(glm::slerp(glm::quat_cast(ra), glm::quat_cast(rb), t));
    m[3] = glm::vec4(glm::mix(glm::vec3(a[3]), glm::vec3(b[3]), t), 1.0f);
    return m;
}

// The same rendering delay for the camera car and the rest of the field.
// Keep contacts, powertrain data and velocities at the last simulated tick.
inline void interpolate(PhysVehicleState& current, const PhysVehicleState& old, float fraction) {
    const float a = glm::clamp(fraction, 0.f, 1.f);
    current.body = mix_pose(old.body, current.body, a);
    for (int w = 0; w < 4; ++w) {
        current.wheel[w] = mix_pose(old.wheel[w], current.wheel[w], a);
        if (old.rolling_scale[w] > 0 && current.rolling_scale[w] > 0)
            current.rolling_scale[w] = glm::mix(old.rolling_scale[w], current.rolling_scale[w], a);
    }
}

}  // namespace vibe::vehicle_pose
