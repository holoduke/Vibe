// One mesh per clump. Its world-space pick stays fixed while the camera
// moves, spreading the two detail changes across overlapping populations.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::grass_lod {
using glm::smoothstep;
using glm::max;
using glm::clamp;
using glm::abs;
using glm::dot;
using glm::vec2;
using glm::vec4;
using uint = unsigned;
#define GRASS_FN inline
#else
#define GRASS_FN
#endif

// tuft_place.comp scatters each child at most sqrt(0.5) m of jitter
// plus a 1 m disc away from its parent. Allow for world-space rounding.
GRASS_FN float grass_child_pad(vec2 mid) {
    return 2.0f + 1e-6f * max(abs(mid.x), abs(mid.y));
}

GRASS_FN bool grass_cell_beyond_range(vec2 delta, float half_side, float pad, float range) {
    vec2 gap = max(abs(delta) - (half_side + pad), vec2(0.0f));
    return dot(gap, gap) >= range * range;
}

// Expand the existing 60 m vertical allowance and clump radius by the
// support of the square in the plane's direction. half_side = 0 for a point.
GRASS_FN bool grass_column_outside(vec4 pl, vec2 xz, float eye_y, float radius, float half_side) {
    float reach = (abs(pl.x) + abs(pl.z)) * half_side;
    return abs(pl.y) < 0.2f && dot(vec2(pl.x, pl.z), xz) + pl.y * eye_y + pl.w
        < -radius - abs(pl.y) * 60.0f - reach;
}

// Consecutive R2 points are deliberately far apart. These strides move
// both coordinates almost a whole number of turns, so nearby lanes now
// tend to hit the same terrain and take the same early exits. Transpose
// only a complete rectangle, leaving the tail in its original order.
GRASS_FN uint grass_parent(uint point, uint count) {
    uint stride = count >= 32u * 1897u ? 1897u :
                  count >= 32u * 1432u ? 1432u :
                  count >= 32u * 616u ? 616u :
                  count >= 32u * 465u ? 465u :
                  count >= 32u * 200u ? 200u : 0u;
    return point < 32u * stride ? (point & 31u) * stride + (point >> 5u) : point;
}

GRASS_FN int grass_mesh_level(float distance_m, float pick) {
    if (distance_m < 29.0f)
        return pick < smoothstep(15.0f, 29.0f, distance_m) ? 1 : 0;
    return pick < smoothstep(36.0f, 60.0f, distance_m) ? 2 : 1;
}

// The short grass changes to its flat blades by what a blade measures on the screen: its fold is a third of a centimetre
// deep, and at 1440 lines it is under a pixel from 7.5 m on. `px_per_m`: pixels a metre covers at 1 m, of the output - a
// finer screen or a sight keeps the folded blades further out, up to the distance the other kinds have.
GRASS_FN int turf_mesh_level(float distance_m, float pick, float px_per_m) {
    float k = clamp(px_per_m / 2560.0f, 0.5f, 1.0f);
    if (distance_m < 29.0f * k)
        return pick < smoothstep(15.0f * k, 29.0f * k, distance_m) ? 1 : 0;
    return grass_mesh_level(max(distance_m, 29.0f), pick);
}

GRASS_FN float grass_handoff(float start_m, float end_m, float distance_m) {
    return smoothstep(start_m, end_m, distance_m);
}

// Thinning grows clumps to maintain area. Let the footprint grow fully,
// but keep just a third of the excess height once the turf is distant.
GRASS_FN float turf_height_factor(float height_m, float distance_m) {
    float excess = max(height_m - 0.40f, 0.0f);
    return 1.0f - (2.0f / 3.0f) * smoothstep(10.0f, 44.0f, distance_m) * excess / max(height_m, 0.40f);
}

#undef GRASS_FN
#ifdef __cplusplus
} // namespace vibe::grass_lod
#endif
