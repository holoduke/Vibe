#pragma once
#include "engine/impact_sparks.h"
#include <glm/vec3.hpp>
#include <cmath>

namespace vibe::gallery_targets {
struct Lane { int x, card, steel; };
inline constexpr Lane lanes[] = {
#include "engine/gallery_lanes.inc"
};

// A contact from the normal world physics pass, relative to the package origin.
// The boards and plates have their own thin box colliders. Don't turn misses,
// support posts or the earth bank into steel impacts.
inline impact_sparks::Mat material(glm::vec3 p, impact_sparks::Mat fallback) {
    using M = impact_sparks::Mat;
    if (p.y < .8f || p.y > 2.1f || p.z < 10.f || p.z > 102.f) return fallback;
    for (const auto& lane : lanes) {
        const float dx = p.x - float(lane.x);
        if (std::abs(dx) <= .43f && std::abs(p.y - 1.45f) <= .62f &&
            std::abs(p.z - (1.04f + lane.card)) <= .07f) return M::Wood;
        if (std::abs(dx - 1.18f) <= .30f && std::abs(p.y - 1.33f) <= .37f &&
            std::abs(p.z - (1.03f + lane.steel)) <= .06f) return M::Metal;
    }
    return fallback;
}
} // namespace vibe::gallery_targets
