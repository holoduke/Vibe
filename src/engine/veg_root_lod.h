#pragma once
#include "engine/tree_roots.h"
#include "engine/veg_lod.h"
#include <meshoptimizer.h>
#include <cmath>
#include <span>

namespace vibe::veglod {

// Raster bucket 1 for trees. The two meshes are contiguous in the vertex buffer.
// Reuse their already cache-optimised triangles, retaining the full crown and
// the 16-sided trunk. Both collars fit it. BLAS use only the original even buckets.
struct RootLod {
    std::vector<uint32_t> indices;
    uint32_t card_start = ~0u;
    uint32_t rt_start = 0;
};

template<class Material>
RootLod medium_roots(std::span<const uint32_t> full, std::span<const uint32_t> medium,
                     uint32_t vertex_offset, uint32_t untraced, Material material) {
    RootLod out;
    auto append = [&](std::span<const uint32_t> mesh, uint32_t offset, bool want_root) {
        for (size_t t = 0; t + 2 < mesh.size(); t += 3) {
            const float v = material(offset + mesh[t]);
            if (roots::is_root(v) != want_root) continue;
            const int mat = int(v + 0.5f);
            if ((mat == 7 || mat >= 9) && out.card_start == ~0u)
                out.card_start = uint32_t(out.indices.size());
            for (int j = 0; j < 3; ++j) out.indices.push_back(offset + mesh[t+j]);
        }
    };
    append(medium, vertex_offset, true);
    out.rt_start = std::min(untraced, uint32_t(out.indices.size()));
    append(full, 0, false);
    return out;
}

// THE FOOT OF A FAR TREE (2027-01-02). The roots were drawn whole to the last distance a tree has a mesh at: at 400 - 500 m, where the
// foot is a few pixels high, 240 - 600 triangles of a tree's 850 - 1050 (a third of a wood's edge, twice a frame). The index lists that
// are only drawn (not ray traced: the odd buckets and the last) now hold a foot simplified to what their NEAREST distance can show.
//
// The most pixels (radius, as veg_cull.comp counts them) a tree of `full_tris` triangles has in draw bucket `b`.
inline float bucket_px(int b, float full_tris, float tri_px) {
    const float d = kDrawDetail[b], curve = 55.0f * std::pow(d, 1.0f / 1.4f);
    return tri_px > 0.0f ? std::max(curve, std::sqrt(d * std::max(full_tris, 1.0f) / (tri_px * 3.14159f))) : curve;
}
constexpr float kFootPx = 0.27f;      // how far the foot may move, in those pixels (a tree deep in a wood counts 0.6 of its size: under half a pixel of the picture)
inline float foot_error(int b, float radius, float full_tris, float tri_px) { return kFootPx * radius / bucket_px(b, full_tris, tri_px); }

// Replaces the root triangles of one list by a simplified set over the same vertices (`none`: by nothing, the trunk stands on the ground by itself);
// the rest keeps its order. Returns how many triangles went.
template<class Vertex, class Range, class Draw>
uint32_t far_foot(std::span<const Vertex> vertices, std::vector<uint32_t>& indices, Range& r, Draw& draw, float error, bool none = false) {
    const uint32_t end = std::min(r.card_start, r.index_count);
    if (!(error > 0.0f) || end % 3 || size_t(r.first_index) + r.index_count > indices.size()) return 0;
    uint32_t* list = indices.data() + r.first_index;
    const Vertex* v = vertices.data() + r.first_vertex;
    std::vector<uint32_t> foot, rest;
    for (uint32_t t = 0; t < end; t += 3) {
        auto& to = roots::is_root(v[list[t]].uv.y) && roots::is_root(v[list[t + 1]].uv.y) && roots::is_root(v[list[t + 2]].uv.y) ? foot : rest;
        to.insert(to.end(), list + t, list + t + 3);
    }
    if (foot.size() < 36) return 0;
    std::vector<uint32_t> less(foot.size());
    less.resize(none ? 0 : meshopt_simplify(less.data(), foot.data(), foot.size(), &v[0].position.x, r.vertex_count, sizeof(Vertex),
                                 0, error, meshopt_SimplifyErrorAbsolute | meshopt_SimplifyPrune));
    if (less.size() >= foot.size()) return 0;
    const uint32_t saved = uint32_t(foot.size() - less.size());
    if (!less.empty()) meshopt_optimizeVertexCache(less.data(), less.data(), less.size(), r.vertex_count);
    std::copy(less.begin(), less.end(), list);
    std::copy(rest.begin(), rest.end(), list + less.size());
    if (r.card_start < r.index_count) {
        std::move(list + end, list + r.index_count, list + end - saved);
        r.card_start -= saved;
    }
    r.index_count -= saved;
    r.rt_start = std::min(r.rt_start, uint32_t(less.size()));
    draw.indexCount = r.index_count;
    return saved / 3;
}

} // namespace vibe::veglod
