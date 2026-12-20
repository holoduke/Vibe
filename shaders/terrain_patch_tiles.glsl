// Indexed depth patches have 66 quads including the skirt, 67 vertices
// per row. The three tiles along each axis share the exact same edges.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::patch_tiles {
using glm::vec3;
using glm::vec4;
using glm::max;
using uint = unsigned int;
#define PATCH_FN inline
#else
#define PATCH_FN
#endif

const uint kTileCount = 9u;

// An 11 by 11 grid of six-quad meshlets overlaps a 3 by 3 visibility
// grid of 22-quad tiles. Keep both sides of each straddled boundary.
PATCH_FN uint patch_meshlet_mask(uint group) {
    uint x = (group % 11u) * 6u, z = (group / 11u) * 6u;
    uint row = (1u << (x / 22u)) | (1u << ((x + 5u) / 22u));
    return (row << (3u * (z / 22u))) | (row << (3u * ((z + 5u) / 22u)));
}
PATCH_FN uint patch_tile_base(uint tile) {
    return 22u * (tile % 3u + 67u * (tile / 3u));
}

// The farthest patches span 2048 m. A single corner in range used to
// keep the entire square. Test the closest point of each tile in xz,
// which also bounds every possible height, including the skirt. The
// skirt duplicates the patch edge, so tile edges are 0, 21, 43 and 64.
PATCH_FN vec3 patch_tile_distances(float lo, float spacing) {
    vec3 e = lo + vec3(21.f, 43.f, 64.f) * spacing;
    return max(vec3(0.f), max(vec3(lo, e.x, e.y), -e));
}

PATCH_FN uint patch_tile_range(vec3 relative, float spacing, float reach) {
    float r = reach + 1.f; // leave a metre at the depth-to-march handover
    vec3 dx = patch_tile_distances(relative.x, spacing);
    vec3 dz = patch_tile_distances(relative.z, spacing);
    vec3 x2 = dx * dx;
    uint mask = 0u;
    for (uint j = 0u; j < 3u; ++j) {
        float lim = r * r - dz[j] * dz[j];
        uint row = (x2.x <= lim ? 1u : 0u) | (x2.y <= lim ? 2u : 0u) | (x2.z <= lim ? 4u : 0u);
        mask |= row << (3u * j);
    }
    return mask;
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
