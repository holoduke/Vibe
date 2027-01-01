#pragma once

// AAA-terrain Phase 3: ground clutter scatter. Procedurally-generated
// rock meshes instanced over the heightmap by splat-style rules
// (boulders favour steep/rocky ground, pebbles favour dirt/sand/grass).
// AAA terrain reads "AAA" largely because the near field is covered in
// small meshes that break the bare-heightfield look — this is that
// layer, built on the same instancing pattern as the grass field.

#include "engine/mesh.h"
#include "engine/water_course.h"
#include "engine/airfield.h"
#include "engine/ground_cover.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstdint>
#include <cmath>
#include <functional>
#include <vector>

namespace vibe {

namespace rockf { float sand_ground(float x, float z); }     // (vk_engine/rock_sandstone.h: the white sandstone's sand - nothing grows on it)

struct Heightmap;
struct HeightmapParams;

// Per-instance data — layout consumed by scatter.vert at binding 1.
struct ScatterInstance {
    glm::vec4 pos_scale;   // .xyz = base world pos, .w = uniform scale (m)
    glm::vec4 rot_tint;    // .x = Y rotation (rad), .yzw = albedo tint
};
static_assert(sizeof(ScatterInstance) == 32, "instance layout is GPU ABI");

// Contiguous instance range of one 32 m ground cell (instances are sorted
// by cell at build time) - lets the colour and shadow passes cull per cell
// instead of drawing every instance in the world twice per frame.
struct ScatterCell {
    glm::vec3 mn, mx;      // world AABB of the cell's instances (+ margin)
    uint32_t  first = 0;   // first instance (absolute index in its buffer)
    uint32_t  count = 0;
};

struct ScatterSet {
    // THE BOULDERS IN THE WATER (the stream's steps and runs, the river's shallows; every other loose stone is placed on the GPU:
    // engine/stone_carpet.h): records of the stone carpet laid here once, drawn with its meshes and shaders, by which stone and cell.
    static constexpr int kBoulderKinds = 3, kBoulderShape[kBoulderKinds] = { 3, 4, 1 };
    static constexpr float kBoulderFar = 250.0f;                    // (= strand_place.glsl kLaidRange)
    VkBuffer      instance_buffer = VK_NULL_HANDLE;
    VmaAllocation instance_alloc  = nullptr;
    uint32_t      instance_count  = 0;
    // Small plants (flowers / ferns): one mesh per species, instances in
    // one buffer sorted by species. Vertex uv.x = part (0 leaf / stem,
    // 1 petal, 2 flower centre), uv.y = wind sway weight.
    // fern, daisy, poppy, bluebell, cornflower, buttercup, lupin, reed,
    // clover, plantain, dandelion, nettle, foxglove, thistle, mushrooms,
    // grass tuft (a clump of long blades; uv.x = 8 +- 0.4 across the blade)
    static constexpr int kForestFloor = 49, kFloorKinds = 7;  // log, stump, bough, leaf drift, fungi, sorrel, wintergreen
    static constexpr int kRoadScraps = kForestFloor + kFloorKinds, kScrapKinds = 2;  // folded paper, shed tyre tread
    static constexpr int kReef = kRoadScraps + kScrapKinds, kReefKinds = 14;  // THE REEF (scatter_reef_meshes.inl): giant kelp, sea fan, soft coral, anemone, sponge, coral head, starfish, urchin, school, reef fish, large fish, jellyfish, ray, bubbles
    static constexpr int kRockPlants = kReef + kReefKinds, kRockKinds = 3;      // WHAT HANGS OVER THE ROCK (engine/rock_plants.h): grass, creeper, fern - streamed (rock_plants.cpp), culled with the hand-placed plants
    static constexpr uint32_t kRockPlantRoom = 30000u;
    static constexpr int kPlantSpecies = kRockPlants + kRockKinds;   // (45..48: THE WILD FLORA's own - sea thrift, alpine rose, cushion, bramble: scatter_flora_meshes.inl, GPU-placed with species 0..14 by engine/flora_community.h) 16 = water lilies, 17 = turf (short grass, placed on the GPU only) 18 = flowering meadow (in fields, placed on the GPU only), 19..26 = small debris (placed on the GPU only: scatter_debris_meshes.inl),
                                               // 27..29 = the sea's strand line (wrack, shells, driftwood: debris kinds 8..10), 30..34 = sea life (sea grass, kelp, a fish shoal, a gull, a floating kelp raft: scatter_sea_meshes.inl) - all GPU-placed (tuft_place.comp);
                                               // 35 = plume grass, 36 = heather (the heath by the dirt tracks: shaders/heath_region.glsl, engine/heath.h; GPU-placed)
                                               // 37..44 = THE STONE CARPET's eight stones (engine/stone_carpet.h; GPU-placed: tuft_place.comp carpet_place)
    Mesh          plant_mesh[kPlantSpecies]{};
    // Levels of detail for distant cells, made automatically (meshoptimizer
    // simplification; the water lily's first one is hand-built): about a
    // third of the triangles beyond kPlantFarLod, about a tenth beyond kPlantFarLod2.
    Mesh          plant_mesh_far[kPlantSpecies]{};
    Mesh          plant_mesh_far2[kPlantSpecies]{};
    float         plant_diag[kPlantSpecies]{};  // the mesh's box diagonal at scale 1 (m): the clutter maps' caster cut
    static constexpr float kPlantFarLod  = 22.0f;
    static constexpr float kPlantFarLod2 = 48.0f;
    uint32_t      plant_first[kPlantSpecies]{};
    uint32_t      plant_count[kPlantSpecies]{};
    VkBuffer      plant_buffer = VK_NULL_HANDLE;
    VmaAllocation plant_alloc  = nullptr;
    // Persistently-mapped instance data + per-instance height offset to
    // the raymarched surface (finer FBM than the CPU heightmap). Applied
    // / removed in place by scatter_set_raymarch_surface().
    void*              inst_mapped  = nullptr;
    void*              plant_mapped = nullptr;
    uint32_t           plant_gen = 1;          // bumped whenever plant_mapped is rewritten (the GPU culling keeps a copy)
    std::vector<float> inst_dy, plant_dy;
    // CPU copies of the instances (the mapped buffers are write-combined):
    // craters edit these and write the changed ones through.
    std::vector<ScatterInstance> inst_cpu, plant_cpu;
    bool               rm_surface = false;
    std::vector<ScatterCell> boulder_cells[kBoulderKinds];
    std::vector<ScatterCell> plant_cells[kPlantSpecies];
    // The automatic grass - long tufts (species 15) and turf (17) - is placed on the GPU every
    // frame (shaders/tuft_place.comp, vk_engine/plant_gpu.cpp). The ground's height comes from
    // the terrain's own height map there. This is the rest of what that pass has to know about
    // the ground: a top-down picture of kTuftCapN x kTuftCapN texels over
    // [-tuft_cap_ext, +tuft_cap_ext] in x and z, 4 bytes a texel:
    //   0  how much long grass may grow (0 = none: painted grass, buildings, the road, water,
    //      bare rock; less under the trees)
    //   1  how dry it is there
    // Empty = no automatic grass (or it was placed on the CPU: ScatterParams::tufts_cpu).
    static constexpr int kTuftCapN = 1024;
    float                tuft_cap_ext = 0.0f;
    std::vector<uint8_t> tuft_rules;
    uint32_t             tuft_cap_gen = 0;       // bumped when the picture changes (a crater)
    // The two grass meshes as the shaders need them: height at size 1, blades, the radius the
    // blades' roots lie within, how deep they are (scatter_plant_meshes.inl tuft_root).
    static constexpr float kTuftShape[4] = { 0.90f, 32.0f, 0.14f, 0.12f };
    static constexpr float kTurfShape[4] = { 0.36f, 32.0f, 0.22f, 0.06f };
    static constexpr float kMeadowShape[4] = { 0.66f, 16.0f, 0.20f, 0.05f };
    // (the heath's two: scatter_plant_meshes.inl build_plume_grass / build_heather)
    static constexpr float kPlumeShape[4]   = { 1.15f, 26.0f, 0.15f, 0.06f };
    static constexpr float kHeatherShape[4] = { 0.40f, 16.0f, 0.22f, 0.04f };
    static constexpr int   kPlumeSpecies = 35, kHeatherSpecies = 36;
    static constexpr int   kStoneSpecies0 = 37, kStoneSpecies1 = 44;      // THE STONE CARPET (= scarpet::kSpecies0 .. + kShapes - 1)
    static constexpr float kPlumeHead = 0.58f;      // a plume grass's stalk carries its seed head from this share of its length on (scatter.frag part 11: KEEP IN STEP)
    static constexpr float kMeadowHead = 0.70f;     // a meadow stalk its spike of yellow flowers (part 14: KEEP IN STEP)
};

struct ScatterParams {
    float half_extent   = 220.0f;   // placement square around origin (m)
    int   seed          = 0xB0BA;
    // Rules (heights in world Y, matching the splat bands).
    float water_level   = 20.9f;    // reject below water + margin
    float flower_density = 1.0f;    // ferns + flowers multiplier (0..2)
    float ground_density = 1.0f;    // ground cover (clover, weeds, nettles, fungi) multiplier (0..3)
    // Tree crowns (x, z, crown radius) - forest-floor vs meadow placement.
    const std::vector<glm::vec3>* trees = nullptr;
    float rock_band_h   = 60.0f;    // boulders favoured above this
    float snow_band_h   = 110.0f;   // density tapers off into snow
    // Castle keep-out (same as grass).
    glm::vec2 keep_out_xz = glm::vec2(14.0f, 14.0f);
    // More places nothing grows (buildings): x0, z0, x1, z1 in world metres.
    std::vector<glm::vec4> keep_rects;
    // The home tile's rocks (x, z, footprint radius): no fern, flower or tuft stands inside one. They are taken
    // out AFTER the placement (scatter.cpp), so that leaving them out moves no other plant.
    std::vector<glm::vec3> rocks;
    bool blocked(float x, float z) const {
        if (std::abs(x) < keep_out_xz.x && std::abs(z) < keep_out_xz.y) return true;
        for (const auto& r : keep_rects) if (x > r.x && x < r.z && z > r.y && z < r.w) return true;
        if (wc::stream_distance(glm::vec2(x, z), water_level) < 0.8f) return true;      // (the stream's water: engine/water_course.h)
        if (airfield::grass_free(x, z)) return true;                                       // (the airfield's paving and floors: engine/airfield.h)
        if (vibe::cover::home().covered(x, z)) return true;                                // (a boardwalk, a deck, timber stairs: the footprints the places declared - engine/ground_cover.h)
        if (rockf::sand_ground(x, z) > 0.0f) return true;                                  // (the white sandstone's sand, its soft edge too: no flowers, ferns, tufts)
        return false;
    }
    // Optional extra keep-out (the castle road). Null = none.
    const struct Road* road = nullptr;
    // Painted vegetation (veg_paint.h): its grass layer overrides the grass
    // tufts where painted. Null = automatic everywhere.
    const struct PaintMap* paint = nullptr;
    // When set, per-instance offsets to the raymarched surface are
    // precomputed (`rm_octaves` FBM octaves, the near-camera detail).
    const HeightmapParams* rm_params = nullptr;
    int   rm_octaves = 14;
    // true: the automatic grass tufts are placed here, as instances (the path without the
    // plants' GPU pass). false: only the ground picture for the GPU placement is made.
    bool  tufts_cpu = false;
};

// The plants' and stones' meshes, the hand-scattered plants round the castle, the boulders in the water.
ScatterSet build_scatter(VkDevice device, VmaAllocator alloc, VkQueue queue,
                         uint32_t queue_family, const Heightmap& hm,
                         const ScatterParams& params);

void destroy_scatter(VmaAllocator alloc, ScatterSet& s);

// Move all instances onto the raymarched surface (on) or back onto the
// CPU heightmap surface (off). Cheap: rewrites the mapped buffers.
void scatter_set_raymarch_surface(ScatterSet& s, bool on);

// Draw the visible cells of one mesh: consecutive visible ranges are merged
// into one instanced draw (cells are contiguous in the instance buffer).
template <class Visible>
inline uint32_t scatter_draw_cells(VkCommandBuffer cmd, uint32_t index_count,
                                   const std::vector<ScatterCell>& cells, Visible visible) {
    uint32_t run_first = 0, run_count = 0, drawn = 0;
    for (const ScatterCell& c : cells) {
        if (!visible(c)) continue;
        drawn += c.count;
        if (run_count && run_first + run_count == c.first) { run_count += c.count; continue; }
        if (run_count) vkCmdDrawIndexed(cmd, index_count, run_count, 0, 0, run_first);
        run_first = c.first;
        run_count = c.count;
    }
    if (run_count) vkCmdDrawIndexed(cmd, index_count, run_count, 0, 0, run_first);
    return drawn;
}

// The boulders in the water, with the stone carpet's pipeline bound (its colour pass or its shadow pass): each cell with the mesh for
// its distance from the eye.
template <class Visible>
inline void scatter_draw_boulders(VkCommandBuffer cmd, const ScatterSet& s, glm::vec3 eye, Visible visible) {
    if (!s.instance_count) return;
    const VkDeviceSize off[2] = { 0, 0 };
    const auto level_of = [&](const ScatterCell& c) { const float d = glm::distance(glm::clamp(eye, c.mn, c.mx), eye); return d < 14.0f ? 0 : d < 60.0f ? 1 : d < ScatterSet::kBoulderFar ? 2 : 3; };
    for (int k = 0; k < ScatterSet::kBoulderKinds; ++k) {
        const int sp = ScatterSet::kStoneSpecies0 + ScatterSet::kBoulderShape[k];
        const Mesh* mesh[3] = { &s.plant_mesh[sp], &s.plant_mesh_far[sp], &s.plant_mesh_far2[sp] };
        for (int l = 0; l < 3; ++l) {
            if (!mesh[l]->vertex_buffer) continue;
            const VkBuffer b[2] = { mesh[l]->vertex_buffer, s.instance_buffer };
            vkCmdBindVertexBuffers(cmd, 0, 2, b, off);
            vkCmdBindIndexBuffer(cmd, mesh[l]->index_buffer, 0, VK_INDEX_TYPE_UINT32);
            scatter_draw_cells(cmd, mesh[l]->index_count, s.boulder_cells[k], [&](const ScatterCell& c) { return level_of(c) == l && visible(c); });
        }
    }
}

} // namespace vibe
