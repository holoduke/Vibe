// Each .xyz stores local xz radius, bottom and top. The fourth components
// store the cut height (wood), longest blade (leaves) and lower draw index
// (roots, zero for whole meshes only).
// Both the reference checks and veg_cull.comp test the same moving mesh.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::veglod {
using glm::vec2;
using glm::vec3;
using glm::vec4;
using glm::abs;
using glm::inversesqrt;
using glm::max;
using glm::min;
#define VEG_BOUND_FN inline

struct PlantBounds {
    vec4 wood{0.f}, leaves{0.f}, roots{0.f};

    // Keep roots, triangles across the cut and anything that could move
    // through it as a tube contracts. Leaf motion is bounded from its pivot.
    static bool below(float cut, vec3 p, vec3 n, float u, float v) {
        const int material = int(v + .5f);
        if (material == 7 || material >= 9) return p.y-n.y <= cut;
        if (material == 8 && (v > 8.004f || p.y-n.y*glm::fract(u) <= cut)) return true;
        return p.y <= cut;
    }

    void add(vec3 p, vec3 n, float u, float v) {
        const int material = int(v + .5f);
        auto include = [](vec4& b, vec3 q) {
            b.x = max(b.x, length(vec2(q.x,q.z)));
            b.y = min(b.y, q.y);
            b.z = max(b.z, q.y);
        };
        if (material == 7 || material >= 9) {
            include(leaves, p-n);
            leaves.w = max(leaves.w, length(n));
        } else {
            auto& shape = material == 8 && v > 8.004f ? roots : wood;
            include(shape, p);
            // veg.vert contracts tubes onto their axes as they thin.
            if (material == 8) include(shape, p-n*glm::fract(u));
        }
    }
};
#else
#define VEG_BOUND_FN
#endif

// vw_bend translates by at most 6.1% of height plus 3 cm. Allow
// rounding near the viewport. Leaf rotation preserves pivot distance.
VEG_BOUND_FN float plant_wind(float h) {
    return .062f*h + .06f;
}
VEG_BOUND_FN float plant_blade(float radius, float scale, float heightScale, float detail) {
    return radius*scale*max(heightScale,1.f)*inversesqrt(max(.03f,detail));
}

// Horizontal rotation leaves this support unchanged. The plane normal
// is unit length. A positive margin keeps blades grazing the viewport.
VEG_BOUND_FN float plant_support(vec4 b, float horizontal, float vertical) {
    return horizontal*b.x + max(vertical*b.y,vertical*b.z);
}

VEG_BOUND_FN float plant_plane_reach(vec4 wood, vec4 leaves, vec4 roots,
                                    vec3 normal, float scale, float heightScale,
                                    float wind, float blade) {
    float xz = length(vec2(normal.x,normal.z))*scale;
    float y = normal.y*scale*heightScale;
    float top = max(plant_support(wood,xz,y), plant_support(leaves,xz,y)+blade);
    // vr_follow_ground can move a root by 8 m, plus 40 cm of lift and burial.
    float foot = plant_support(roots,xz,y);
    if (roots.x > 0.f) foot += abs(normal.y)*(8.4f+.04f*scale);
    return max(foot,top) + wind;
}

// Every omitted triangle is above the cut (wood.w) before blade
// expansion and wind. Only a downward-facing plane can reject it.
VEG_BOUND_FN float plant_upper_reach(vec4 wood, vec4 leaves, vec3 normal,
                                    float scale, float heightScale, float wind, float blade) {
    float xz = length(vec2(normal.x,normal.z))*scale;
    return normal.y*wood.w*scale*heightScale + max(wood.x*xz,leaves.x*xz+blade) + wind;
}
#undef VEG_BOUND_FN
#ifdef __cplusplus
} // namespace vibe::veglod
#endif
