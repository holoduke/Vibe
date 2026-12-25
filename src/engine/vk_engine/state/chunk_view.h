#pragma once
// THE TIER A BLOCK SHOULD HAVE from where the eye is: engine/chunk_store.h `wanted`, asked with part_lod.h's one rule for
// the level that is drawn. Shared by everything that holds its geometry in tiers: the packages (places/package_stream.cpp)
// and the roadside (places/highway_furniture.cpp).
#include "engine/chunk_store.h"
#include "engine/mesh.h"
#include "engine/vk_engine/part_lod.h"

#include <algorithm>
#include <array>
#include <iterator>

namespace vibe {

// The camera's part of it: `px_m` pixels a metre at one metre, `half_h` half the picture's height.
struct PView { glm::vec3 eye{0.0f}; float px_m = 1000.0f, half_h = 500.0f;
               std::array<float, 32> kind_d = [] { std::array<float, 32> a; a.fill(1e9f); return a; }(); };      // (kind_d: the nearest parked car of each kind)

struct ChainView {
    Mesh mesh; uint32_t lod_first[kMeshLods] = {}, lod_count[kMeshLods] = {}; float lod_error[kMeshLods] = {}; int lod_levels = 0;
    float ssdm = 0.0f; glm::vec3 bmin{0.0f}, bmax{0.0f};
};
// The level a block would be drawn at from `d` metres (asked of its whole chain).
inline int p_level_at(const chunks::Chunk& c, float ssdm, glm::vec3 lo, glm::vec3 hi, float d, const PView& v) {
    ChainView g;
    g.mesh.index_count = c.whole; g.mesh.index_capacity = ~0u;
    g.lod_levels = c.levels; g.ssdm = ssdm; g.bmin = lo; g.bmax = hi;
    std::copy(c.count, c.count + kMeshLods, g.lod_count); std::copy(c.error, c.error + kMeshLods, g.lod_error);
    return part_lod_pick(g, glm::vec3(hi.x, hi.y + d, hi.z), v.px_m, v.half_h);
}
inline int p_tier_at(const chunks::Chunk& c, int have, float ssdm, glm::vec3 lo, glm::vec3 hi, float d, const PView& v) {
    return chunks::wanted(c, have, p_level_at(c, ssdm, lo, hi, d * chunks::kFetchAt, v), p_level_at(c, ssdm, lo, hi, d * chunks::kDropAt, v));
}

// A tier's arrays as a mesh of their own, with the looks and place of `like`; `make(verts, n, indices, n)` puts them on the card.
template <class Part, class Make>
Part tier_mesh(const Part& like, chunks::Arrays& a, Make&& make) {
    Part g = like;
    g.blas = {}; g.blas_buf = {}; g.blas_alloc = {}; g.blas_addr = 0; g.blas_id = 0; g.blas_live = 0; g.blas_live_gen = 0;
    const uint32_t base = uint32_t(a.idx.size());
    a.idx.insert(a.idx.end(), a.lods.indices.begin(), a.lods.indices.end());
    g.mesh = make(a.verts.data(), uint32_t(a.verts.size()), a.idx.data(), uint32_t(a.idx.size()));
    g.mesh.index_count = base;
    g.lod_levels = a.lods.levels;
    for (int k = 0; k < kMeshLods; ++k) { g.lod_first[k] = base + a.lods.first[k]; g.lod_count[k] = a.lods.count[k]; g.lod_error[k] = a.lods.error[k]; }
    return g;
}
// The part takes another tier's geometry (`g`) and stays what and where it is; the level on the screen keeps its place in
// the chain: no fade from another.
template <class Part>
void take_tier(Part& p, const Part& g, const chunks::Chunk& c, int was, int now) {
    p.mesh = g.mesh; p.blas = g.blas; p.blas_buf = g.blas_buf; p.blas_alloc = g.blas_alloc; p.blas_addr = g.blas_addr; p.blas_id = g.blas_id;
    p.blas_live = 0; p.blas_live_gen = 0;
    std::copy(std::begin(g.lod_first), std::end(g.lod_first), p.lod_first); std::copy(std::begin(g.lod_count), std::end(g.lod_count), p.lod_count);
    std::copy(std::begin(g.lod_error), std::end(g.lod_error), p.lod_error);
    p.lod_levels = g.lod_levels; p.lod_whole = now > 0 ? c.whole : 0u;
    if (p.lod_shown >= -1) p.lod_shown = p.lod_from = std::clamp(p.lod_shown + c.tier[was].first + 1 - (c.tier[now].first + 1), -1, p.lod_levels - 1);
}

}  // namespace vibe
