#pragma once
#include "engine/police_station.h"

namespace vibe::gallery_weapons {
// The issue counter behind lane 01, in gallery package coordinates. Its
// sloping pads face the arrivals aisle. See tools/gallery/make_gallery.py.
inline constexpr glm::vec3 centre{-2.f, 1.228f, -3.48f};
inline constexpr glm::vec3 pad(int slot) {
    return centre + glm::vec3(slot == 2 ? .42f : -.62f, 0.f, 0.f);
}
inline int aimed_weapon(glm::vec3 eye, glm::vec3 look) {
    const glm::vec3 p = eye - centre;
    if (p.z > -.32f || p.z < -2.1f || std::abs(p.x) > 1.65f ||
        eye.y < .8f || eye.y > 2.25f || look.z < .25f) return 0;
    // Intersect the actual sloping rack, including the top when looking down
    // from close to the worktop. Bound reach along the ray.
    constexpr glm::vec3 normal{0.f, .6051864f, -.7960838f};
    const float facing = glm::dot(look,normal);
    if (facing >= -.1f) return 0;
    const float t = -glm::dot(p,normal) / facing;
    if (t <= 0.f || t > 2.2f) return 0;
    const auto hit = eye + look*t;
    if (std::abs(hit.y-centre.y) > .244f) return 0;
    for (const auto& stand : police_station::stands)
        if (stand.slot <= 3 && std::abs(hit.x-pad(stand.slot).x) <= stand.width*.5f+.04f)
            return stand.slot;
    return 0;
}
} // namespace vibe::gallery_weapons
