#pragma once
#include <cmath>
#include <glm/vec3.hpp>

namespace vibe::russet_point {

// The two cars of the cliff viewpoint's car park that anybody can drive: x and z from the place's `at`, then the car's yaw.
// Bays of tools/clifftop/make_viewpoint.py, kept free of the scenery's cars. The off-roader is backed in.
inline constexpr glm::vec3 offroader{-42.55f, -5.8f, 3.14159265f};
inline constexpr glm::vec3 open_car{-53.35f, 5.8f, 3.14159265f};

inline bool reserved(glm::vec3 local) {
    for (const auto& bay : {offroader, open_car})
        if (std::abs(local.x - bay.x) < .3f && std::abs(local.z - bay.y) < .3f) return true;
    return false;
}

} // namespace vibe::russet_point
