#pragma once
// KEPT GROUND (2026-12-27): the ground beside roads and between buildings, where people mow, walk and tidy up. The open
// ground's wild features - dried mud with its cracks, broken sward, mole hills, hummocks, rock breaking the surface, loose
// pebbles - do not lie there; a short turf with clover, daisies and dandelions grows on it, docks and nettles along the
// walls and kerbs the mower does not reach. One rule, a share 0..1, from what the engine knows already: the footprints
// grass is cut out of (home_grass_cuts_: buildings, paving, forecourts) and the roads' distance - so a new place is
// kept ground without a word about it. The larger the footprint, the wider the ground kept round it: a sign or a bench
// next to nothing, a house its garden, never more than 22 m.
// The near ground's bake carries it (veg_stream.cpp: the lowest three bits of the packed height, near_ground.h - 2 mm);
// shaders/near_ground.glsl near_kept reads it: the terrain (ground_relief_cells.glsl g_grc_kept), the plants
// (tuft_place.comp), the rocks' foot (ground_paste.glsl). The outcrops' meshes ask here (places/objects.cpp).
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>
#include <glm/vec4.hpp>
#include "engine/ground_cells.h"

namespace vibe::kept {

inline bool hook_off() { static const bool off = std::getenv("VIBE_NO_KEPT_GROUND") != nullptr; return off; }      // VIBE_NO_KEPT_GROUND=1: the ground beside roads and between buildings is open country's (a before / after picture)
constexpr float kFar = 4.0f;           // a `q` with no footprint near
constexpr float kFull = 0.37f;         // kept all over to this share of the reach
constexpr float kRoadReach = 6.5f;     // m past the edge of a road's verge

// How far round a footprint (min x, min z, max x, max z) the ground is kept at all.
inline float reach(const glm::vec4& b) { return std::clamp(1.35f * std::sqrt(std::max((b.z - b.x) * (b.w - b.y), 0.0f)), 1.5f, 22.0f); }
// The distance to a footprint as a share of its reach (0 on it, 1 where it ends).
inline float box_q(const glm::vec4& b, float x, float z) {
    const float dx = std::max(std::max(b.x - x, x - b.z), 0.0f), dz = std::max(std::max(b.y - z, z - b.w), 0.0f);
    return std::sqrt(dx * dx + dz * dz) / reach(b);
}
// ... to a road: `past` = metres beyond the edge of its verge (road_surface.h verge_edge).
inline float road_q(float past) { return std::max(past + 1.0f, 0.0f) / kRoadReach; }

// The share kept, 0..1, its edge wandering.
inline float share(float q, float x, float z) {
    if (q >= 1.45f || hook_off()) return 0.0f;
    const float n = 0.7f * gcell::noise(x, z, 0.11f, 47.0f, 47.0f) + 0.3f * gcell::noise(x, z, 0.47f, 53.0f, 53.0f);
    return 1.0f - gcell::smooth(kFull, 1.0f, q * (0.70f + 0.60f * n));
}

// The footprint's q into a window of N x N texels of 1 m from (ox, oz).
inline void stamp(std::vector<float>& q, int N, float ox, float oz, const glm::vec4& b) {
    const float r = 1.45f * reach(b);
    const int i0 = std::max(0, int(std::floor(b.x - r - ox))), i1 = std::min(N - 1, int(std::ceil(b.z + r - ox)));
    const int j0 = std::max(0, int(std::floor(b.y - r - oz))), j1 = std::min(N - 1, int(std::ceil(b.w + r - oz)));
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            float& v = q[size_t(j) * N + size_t(i)];
            if (v > 0.0f) v = std::min(v, box_q(b, ox + float(i), oz + float(j)));
        }
}

}  // namespace vibe::kept
