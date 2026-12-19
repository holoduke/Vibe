#pragma once

#include "engine/veg_lod.h"
#include "../../shaders/grass_lod.glsl"

namespace vibe::grass_lod {

// Each dispatch row is a whole world cell. The GPU still places all five
// children of every point in that cell and tests their individual bounds.
constexpr unsigned kCells = 16;
inline unsigned visible_cells(vec4* rows, glm::vec3 eye, vec4 left, vec4 right,
                              float cs, float range, float radius, bool ground, unsigned seed) {
    const vec2 camera(eye.x, eye.z);
    const vec2 block = glm::floor(camera / (2.f * cs) + 0.5f) * 2.f;
    unsigned count = 0;
    for (unsigned i = 0; i < kCells; ++i) {
        const vec2 cell = block + vec2(i & 3u, i >> 2u) * 2.f - 3.f;
        const vec2 mid = cell * cs;
        const float pad = grass_child_pad(mid);
        if (grass_cell_beyond_range(mid - camera, cs, pad, range)) continue;
        if (ground && (grass_column_outside(left, mid, eye.y, radius + pad, cs) ||
                       grass_column_outside(right, mid, eye.y, radius + pad, cs))) continue;
        const int x = int(cell.x), z = int(cell.y);
        rows[count++] = vec4(mid, veglod::cl_hash01(x, z, 0x7F4A7C15u, seed),
                                  veglod::cl_hash01(x, z, 0x9E3779B9u, seed));
    }
    return count;
}

} // namespace vibe::grass_lod
