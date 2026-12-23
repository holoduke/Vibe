#pragma once
#include "engine/bullet_mark.h"

namespace vibe {
// = gpu_decal.glsl GpuDecal (80 bytes)
struct GpuDecalRec {
    glm::vec4  c;      // centre, w birth (s)
    glm::vec4  ax;     // half axis in the surface, w life (s; 0 = for ever)
    glm::vec4  ay;     // projection half axis, w fade-in (s)
    glm::vec4  az;     // half axis in the surface, w fade-out (s)
    glm::uvec4 p;      // look | flags << 8, seed bits, tint RGBA8, half(strength) | half(ratio) << 16
    bool impact() const { return (p.x & 255u) >= bullet_mark::kLook; }
    bool expired(float now) const { return ax.w > 0.f && now > c.w + ax.w; }

    // Same four-pixel cutoff as bullet_surface. Include the whole projection
    // box so a mark straddling a frustum plane or distance limit keeps depth.
    bool needs_depth(glm::vec3 eye, float pixels_per_metre, const glm::vec4 (&planes)[4]) const {
        if (!impact()) return false;
        const float radius = glm::length(glm::vec3(az));
        const float bound = radius + glm::length(glm::vec3(ax)) + glm::length(glm::vec3(ay));
        const float reach = bound + radius * pixels_per_metre * .25f;
        const glm::vec3 v = glm::vec3(c) - eye;
        if (glm::dot(v,v) > reach*reach) return false;
        for (auto plane : planes)
            if (glm::dot(plane,glm::vec4(glm::vec3(c),1.f)) < -bound) return false;
        return true;
    }
};
static_assert(sizeof(GpuDecalRec) == 80, "gpu_decal.glsl GpuDecal");

} // namespace vibe
