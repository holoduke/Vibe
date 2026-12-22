#pragma once
#include "engine/impact_sparks.h"
#include <glm/vec3.hpp>
#include <cmath>

namespace vibe::gallery_targets {
struct Lane { int x, card, steel; };
inline constexpr Lane lanes[] = {
#include "engine/gallery_lanes.inc"
};

// The fixed furniture still uses normal world decals. Match the collider
// dimensions from make_gallery.py, keeping the open space between posts clear.
inline impact_sparks::Mat material(glm::vec3 p, impact_sparks::Mat fallback) {
    using M = impact_sparks::Mat;
    if (p.y < -.6f || p.y > 2.55f || p.z < -3.86f || p.z > 105.91f ||
        p.x < -26.f || p.x > 2.f) return fallback;
    if (p.z>=105.49f && p.y<=.31f) return M::Wood;  // retaining timbers
    if (std::abs(p.x+2.f)<=1.13f && p.z<=-3.1f && p.y>=0.f && p.y<=1.43f)
        return p.y>=.94f && p.y<=1.05f ? M::Wood : M::Metal;
    for (const auto& lane : lanes) {
        const float dx = p.x - float(lane.x);
        if (std::abs(dx)>2.f) continue;
        if (std::abs(dx)<1.8f && p.z>=1.97f && p.z<=2.79f) {
            if (p.y>=.92f && p.y<=1.04f) return M::Wood;
            if (p.z>=2.53f && p.z<=2.76f && p.y>=.07f && p.y<=.94f) return M::Metal;
        }
        if (p.y<-.15f || p.y>2.17f) continue;
        const float cardZ=p.z-float(lane.card);
        const float plateZ=p.z-float(lane.steel);
        if (std::abs(std::abs(dx)-.35f)<.052f && cardZ>=1.08f && cardZ<=1.19f) return M::Wood;
        if (std::abs(std::abs(dx-1.18f)-.58f)<.052f && plateZ>=1.08f && plateZ<=1.19f) return M::Metal;
        if (std::abs(dx-1.18f)<.7f && p.y>=2.025f && plateZ>=1.025f && plateZ<=1.21f) return M::Metal;
    }
    return fallback;
}
} // namespace vibe::gallery_targets
