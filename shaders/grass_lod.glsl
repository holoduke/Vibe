// One mesh per clump. Its world-space pick stays fixed while the camera
// moves, spreading the two detail changes across overlapping populations.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::grass_lod {
using glm::smoothstep;
using glm::max;
#define GRASS_FN inline
#else
#define GRASS_FN
#endif

GRASS_FN int grass_mesh_level(float distance_m, float pick) {
    if (distance_m < 29.0f)
        return pick < smoothstep(15.0f, 29.0f, distance_m) ? 1 : 0;
    return pick < smoothstep(36.0f, 60.0f, distance_m) ? 2 : 1;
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
