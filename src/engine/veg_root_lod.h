#pragma once
#include "engine/tree_roots.h"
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

} // namespace vibe::veglod
