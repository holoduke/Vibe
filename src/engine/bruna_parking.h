#pragma once
#include <array>
#include <cmath>
#include <glm/vec3.hpp>

namespace vibe::volcano::parking {

// g_spot_cars stores x, z, car yaw. Both visitors face the centre aisle.
// The lookout sidecar also supplies these bays to the scenery car pool.
inline constexpr glm::vec3 saloon{-6.21f, -14.7f, -1.5707963f};
inline constexpr glm::vec3 muscle{ 6.21f,  -9.1f,  1.5707963f};

inline bool reserved(glm::vec3 local) {
    for (const auto& bay : {saloon, muscle})
        if (std::abs(local.x - bay.x) < .1f && std::abs(local.z - bay.y) < .1f) return true;
    return false;
}

// Follow the final approach when the survey changes. Back into the outer
// arc of the 14.65 m turnaround, leaving the middle and the descent clear.
inline std::array<glm::vec3, 3> summit(glm::vec3 approach, glm::vec3 end) {
    const float yaw = std::atan2(end.x - approach.x, end.z - approach.z);
    auto place = [&](float angle) {
        return glm::vec3{end.x + 10.25f * std::sin(angle), end.z + 10.25f * std::cos(angle), angle};
    };
    return {place(yaw + .42f), place(yaw + .88f), place(yaw + 1.34f)};
}

} // namespace vibe::volcano::parking
