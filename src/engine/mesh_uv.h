#pragma once
// HOW DENSELY A MESH'S TEXTURE LIES ON IT: repeats a metre by its own uvs, the 90th percentile over a sample of its triangles (0: no
// uvs). Texture streaming asks a texture's levels by it (vk_engine/core/tex_stream_gpu.cpp).
#include "game/level.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace vibe {

inline float mesh_uv_per_m(const game::LevelMesh& m) {
    std::vector<float> dens;
    const size_t tris = m.idx.size() / 3, step = std::max<size_t>(1, tris / 512);
    for (size_t t = 0; t < tris; t += step) {
        const game::LevelVertex& a = m.verts[m.idx[t * 3]]; const game::LevelVertex& b = m.verts[m.idx[t * 3 + 1]]; const game::LevelVertex& c = m.verts[m.idx[t * 3 + 2]];
        const float wa = glm::length(glm::cross(b.p - a.p, c.p - a.p));
        const float ua = std::abs((b.u - a.u) * (c.v - a.v) - (b.v - a.v) * (c.u - a.u));
        if (wa > 1e-8f && ua > 1e-12f) dens.push_back(std::sqrt(ua / wa));
    }
    if (dens.empty()) return 0.0f;
    const size_t k = std::min(dens.size() - 1, dens.size() * 9 / 10);
    std::nth_element(dens.begin(), dens.begin() + std::ptrdiff_t(k), dens.end());
    return std::clamp(dens[k], 0.01f, 64.0f);
}

} // namespace vibe
