#pragma once
#include "game/level.h"
#include <array>
#include <cassert>

namespace vibe::game {
template<size_t N, class Classify>
std::array<std::vector<MeshGroup>,N> partition_mesh_groups(std::vector<MeshGroup> source, Classify classify) {
    std::array<std::vector<MeshGroup>,N> pieces;
    for (auto& group : source) {
        auto& m = group.mesh;
        std::array<std::vector<uint32_t>,N> indices;
        for (size_t t = 0; t+2 < m.idx.size(); t += 3) {
            const auto* i = m.idx.data()+t;
            const auto center = (m.verts[i[0]].p + m.verts[i[1]].p + m.verts[i[2]].p)/3.f;
            const auto part = size_t(classify(center));
            assert(part < N);
            if (part < N) indices[part].insert(indices[part].end(),i,i+3);
        }
        auto vertices = std::move(m.verts);
        m.verts.clear();
        m.idx.clear();
        std::vector<uint32_t> remap(vertices.size(),UINT32_MAX);
        for (size_t part=0; part<N; ++part) {
            if (indices[part].empty()) continue;
            auto& out = pieces[part].emplace_back(group).mesh;
            for (auto i : indices[part]) {
                if (remap[i]==UINT32_MAX) {
                    remap[i] = uint32_t(out.verts.size());
                    out.verts.push_back(vertices[i]);
                }
                out.idx.push_back(remap[i]);
            }
            for (auto i : indices[part]) remap[i]=UINT32_MAX;
        }
    }
    return pieces;
}
} // namespace vibe::game
