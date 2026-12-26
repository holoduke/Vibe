#pragma once

#include "engine/render_graph.h"
#include <algorithm>
#include <cstdint>

namespace vibe::render {
// Independent of Vulkan handles so the same policy can be tested for every backend.
struct LightingPlan {
    bool deferred;
    bool reservoirs;
    bool shadow_lr;
};
constexpr LightingPlan lighting(bool deferred_ready, bool reuse, bool gi, bool half_shadows,
                                bool can_trace_shadow) {
    return {deferred_ready, !deferred_ready && reuse && gi,
            !deferred_ready && half_shadows && can_trace_shadow};
}

// The two scene bindings alias one ring. Even the disabled path needs a valid descriptor.
constexpr uint64_t reservoir_bytes(uint32_t w, uint32_t h, bool enabled) {
    return enabled ? uint64_t(w) * h * 48u * 3u : 48u;
}

enum class TerrainPath { Full, Low, Patch, PatchGrid };

// Lighting is a launch option. Mesh, character and vegetation draws use
// exactly one colour pipeline family for the lifetime of this renderer.
struct StartupShaders {
    bool forward, gbuffer, eager;
    constexpr bool low_lite(TerrainPath path) const { return eager || path == TerrainPath::Low; }
    constexpr bool wire(bool procedural, bool wireframe) const {
        return eager || (!procedural && wireframe);
    }
};
constexpr StartupShaders startup_shaders(bool deferred, bool eager) {
    return {!deferred || eager, deferred || eager, eager};
}

constexpr bool needs_march(bool procedural, bool prepass, bool patches, bool shade_lo, bool grass_march) {
    return procedural && prepass && (!patches || shade_lo || grass_march);
}

constexpr TerrainPath terrain_path(bool terrain, bool patches, float scale) {
    if (!terrain) return TerrainPath::Full;
    if (patches) return scale < 0.999f ? TerrainPath::PatchGrid : TerrainPath::Patch;
    return scale < 0.999f ? TerrainPath::Low : TerrainPath::Full;
}
constexpr uint32_t scaled_extent(uint32_t n, float scale) {
    return std::max(1u, uint32_t(float(n) * std::clamp(scale, .25f, 1.f) + .5f));
}
// Vulkan bounds a mip chain by its longest side, even in a tiny window.
constexpr uint32_t mip_levels(uint32_t w, uint32_t h, uint32_t limit) {
    uint32_t count = 1;
    for (uint32_t edge = std::max(w, h); count < limit && edge > 1; edge >>= 1) ++count;
    return count;
}

constexpr uint32_t tiles(uint32_t n, uint32_t tile) { return (n + tile - 1) / tile; }
// A dispatch per filter. X indexes occupied tiles and Z the 8x8 groups in
// one tile. Even at 8K neither dimension exceeds the Vulkan minimum 65535.
struct FilterGrid {
    uint32_t side, columns, count, mask_words;
    constexpr uint32_t groups() const { return (side / 8) * (side / 8); }
    constexpr uint32_t words() const { return 12 + count * 3 + mask_words * 4; }
};
constexpr FilterGrid filter_grid(uint32_t w, uint32_t h) {
    uint32_t side = 8;
    while (uint64_t(tiles(w, side)) * tiles(h, side) > 65535) side *= 2;
    return {side, tiles(w, side), tiles(w, side) * tiles(h, side), tiles(w, 8) * tiles(h, 4)};
}
// All versions share the same HDR target. Only filters needed to
// produce the final version participate, and the second sees the first's writes.
namespace filters {
// The reflections (render/refl_trace.cpp): the list of the pixels with one, then the rays and their light into HDR;
// their filter (glossy) only runs on what they left.
enum : Mask { Hdr = 1, Jobs = 2, Lamp = 4, Gloss = 8, RayList = 16, Mirrored = 32 };
enum Step { kLight, kLampFilter, kReflList, kReflTrace, kReflFilter };
template<class Publish, class Emit>
void record(bool lamps, bool mirrors, bool glossy, Publish publish, Emit emit) {
    const Mask lit = lamps ? Lamp : Hdr;
    Graph<5> graph;
    graph.add({"deferred_lighting_main", 0, Hdr | Jobs, kLight});
    graph.add({"lamp_dn", Hdr | Jobs, Lamp, kLampFilter});
    graph.add({"refl_list", Jobs, RayList, kReflList});
    graph.add({"refl_trace", lit | Jobs | RayList, Mirrored, kReflTrace});
    graph.add({"refl_dn", Mirrored | Jobs, Gloss, kReflFilter});
    graph.record_for(0, mirrors ? glossy ? Gloss : Mirrored : lit, publish, emit);
}
} // namespace filters

enum class Snapshot { Skip, Initialize, Copy };
constexpr Snapshot snapshot(bool needed, bool readable) {
    return needed ? Snapshot::Copy : readable ? Snapshot::Skip : Snapshot::Initialize;
}
constexpr uint64_t timestamp_delta(uint64_t a, uint64_t b, uint32_t bits) {
    return bits >= 64 ? b - a : (b - a) & ((uint64_t(1) << bits) - 1);
}
} // namespace vibe::render
