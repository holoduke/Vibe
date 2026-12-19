// Indexed depth patches have 66 quads including the skirt, 67 vertices
// per row. The three tiles along each axis share the exact same edges.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::patch_tiles {
using glm::vec3;
using glm::vec4;
using uint = unsigned int;
#define PATCH_FN inline
#else
#define PATCH_FN
#endif

const uint kTileCount = 9u;
PATCH_FN uint patch_tile_base(uint tile) {
    return 22u * (tile % 3u + 67u * (tile / 3u));
}

// For one inward plane, keep tiles with at least one corner inside.
// Enclose the clamped skirt by extending the two outer cells one grid
// step. Reuse the extreme corner of tile 0 for all nine plane tests.
PATCH_FN uint patch_tile_plane(vec4 plane, vec3 lo, float hi_y, float spacing) {
    float stride = 22.f * spacing;
    vec3 v = vec3(lo.x - spacing, plane.y < 0.f ? lo.y : hi_y, lo.z - spacing);
    if (plane.x > 0.f) v.x += stride;
    if (plane.z > 0.f) v.z += stride;
    float d = dot(vec3(plane), v) + plane.w + 0.02f;
    float dx = stride * plane.x, dz = stride * plane.z;
    uint mask = 0u;
    for (uint j = 0u; j < 3u; ++j) {
        uint row = (d >= 0.f ? 1u : 0u) | (d + dx >= 0.f ? 2u : 0u) | (d + 2.f * dx >= 0.f ? 4u : 0u);
        mask |= row << (3u * j);
        d += dz;
    }
    return mask;
}

#undef PATCH_FN
#ifdef __cplusplus
} // namespace vibe::patch_tiles
#endif
