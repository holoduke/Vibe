#pragma once
#include "engine/world_props.h"
#include <cstdint>
#include <span>

namespace vibe::veglod {

// Call after mesh upload and the impostor worker's join. Streaming and
// replants use plant metadata. Rock footprints still read mesh data.
inline uint64_t release_plant_meshes(std::span<VegArchetype> models) {
    uint64_t bytes=0;
    for (auto& model : models) {
        if (model.species>2) continue;
        for (auto& mesh : model.lods) {
            bytes+=mesh.verts.capacity()*sizeof(game::LevelVertex)+mesh.idx.capacity()*sizeof(uint32_t);
            decltype(mesh.verts){}.swap(mesh.verts);
            decltype(mesh.idx){}.swap(mesh.idx);
        }
    }
    return bytes;
}
} // namespace vibe::veglod
