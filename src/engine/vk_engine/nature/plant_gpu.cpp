// Small plants on the GPU path (see shaders/plant_cull.comp).
//
// scatter.cpp places ~260 000 flowers, ferns, reeds, tufts and lilies. They
// used to be drawn in 32 m cells chosen on the CPU: every plant of a visible
// cell went through the vertex shader, also the thinned-out, the off-screen
// and the hidden ones. Now a compute pass looks at every plant each frame
// and packs the ones that can be seen into one list per (species, level of
// detail); each list is one instanced indirect draw. scatter.vert is
// unchanged - the packed list is bound as its per-instance vertex buffer.
//
// The plants' shadow map (clutter_shadow.cpp) still uses the CPU cells: it
// is drawn from the light, which this camera-side selection knows nothing of.
#include "engine/land_lie.h"
#include "engine/stream_director.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/systems/rocks.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/veg_lod.h"
#include "engine/world_places.h"
#include "engine/grass_dispatch.h"
#include "engine/ground_cover.h"
#include "../../../../shaders/shoreside_meadow.glsl"
#include "../../../../shaders/plant_lists.glsl"
#include "engine/plant_lists.h"
#include "engine/vk_engine/state/plant_gpu.h"
#include "engine/vk_engine/state/terrain_patches.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/regions.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_pipelines.h"
#include "engine/vk_initializers.h"
#include "engine/log.h"
#include "engine/cpu_prof.h"
#include "engine/frame_jobs.h"
#include "engine/terrain.h"
#include "engine/bruna_trees.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "engine/heath.h"
#include "engine/stone_carpet.h"
#include "engine/river_bank.h"
#include "engine/water_course.h"
#include "engine/flora_community.h"
#include "engine/highway.h"
#include "engine/road_surface.h"

namespace vibe {

namespace {
constexpr int kLevels = 3;
constexpr int kStoneDrawBase = ScatterSet::kPlantSpecies * kLevels;
constexpr int kDrawCount = kStoneDrawBase + scarpet::kShapes;
constexpr int kFarTurf = 9;
constexpr int kStoneKind = 13;
static_assert(ScatterSet::kStoneSpecies0 == scarpet::kSpecies0 &&
              ScatterSet::kStoneSpecies1 + 1 == scarpet::kSpecies0 + scarpet::kShapes);
// The kinds of grass tuft_place.comp places (the game: the objects of a placement group), and
// how many vec4 each has after the species table in the buffer at binding 3.
constexpr int kGrassKinds = 19;          // 0 = long tufts (species 15), 1 = turf (species 17), 2 = flowering meadow (species 18, in fields only), 3 = small debris (species 19..29 by rule),
                                         // 4..8 = the sea's life (species 30..34: sea grass, kelp, fish shoals, gulls, kelp rafts - tuft_place.comp "THE SEA"), 9 = the far turf (species 17 again: THE FAR TURF),
                                         // 10..12 = THE HEATH (engine/heath.h): plume grass (species 35), heather (36), rusty tussocks (the long tuft's mesh, 15)
                                         // 13 = THE STONE CARPET (engine/stone_carpet.h): stones on rocky ground (species 37..44, one per shape)
                                         // 14 = THE WILD FLORA (engine/flora_community.h): the plant communities - species 0..14, 45..48 (+ 15, 36), one per slot
                                         // 15..17 = THE REEF (2026-12-25): what grows on the sea's bed (species 59..65), what swims (66..70), giant kelp (58)
                                         // 18 = THE LITTER CLOSE BY (2026-12-30): the debris' own rule under trees only, four times as thick, to 17 m
constexpr uint32_t kReefRoom[ScatterSet::kReefKinds] = { 14000u, 5000u, 7000u, 6000u, 4000u, 4000u, 3000u, 3000u, 200u, 600u, 200u, 200u, 100u, 16u };
const float kReefShape[3][4] = { { 0.8f, 0.0f, 0.8f, 0.0f }, { 1.0f, 0.0f, 7.0f, 0.0f }, { 6.0f, 0.0f, 1.6f, 0.0f } };      // (height and reach at size 1; reef_place culls by its own spheres)
constexpr int kGrassParams = 17 + grass_lod::kCells; // P_* rows through P_FAR, then the visible cell centres and rotations
constexpr uint32_t kTuftRoom = 60000u, kTurfRoom = 150000u, kMeadowRoom = 120000u, kDebrisRoom = 16000u, kPlumeRoom = 30000u, kHeatherRoom = 90000u;      // room in each list of the species
constexpr uint32_t kSeaRoom[5] = { 40000u, 12000u, 2000u, 256u, 512u };      // sea grass, kelp, fish shoals, gulls, kelp rafts
// (the debris' "mesh": 5 cm high at size 1, 0.5 m across - the culling sphere; tuft_place.comp P_SHAPE)
const float kDebrisShape[4] = { 0.05f, 0.0f, 0.25f, 0.0f };
// (the stone carpet's: 0.2 m high at size 1 - unused, it culls by its own sphere - tuft_place.comp carpet_place)
const float kStoneShape[4] = { 0.2f, 0.0f, 0.5f, 0.0f };
// (the wild flora's: unused but the culling column - each plant's own height comes from its slot, flora_community.glsl)
const float kFloraShape[4] = { 0.6f, 0.0f, 0.5f, 0.0f };
// (the sea's: the height at size 1 and the reach the motion takes it to - the culling sphere: the
//  sway of the weed, the shoal's wander, the gull's circle)
const float kSeaShape[5][4] = { { 0.9f, 0.0f, 0.5f, 0.0f }, { 1.6f, 0.0f, 0.8f, 0.0f }, { 1.0f, 0.0f, 4.2f, 0.0f },
                                { 4.0f, 0.0f, 28.0f, 0.0f }, { 0.3f, 0.0f, 1.0f, 0.0f } };
// THE SEA GRID: the sea's weight and the water's level round the camera, from the CPU's twins
// (water_fx.cpp water_sea_weight, water_level_off) - kSeaN x kSeaN nodes kSeaStep apart, two a
// vec4 after the kinds' numbers (tuft_place.comp sea_at). Nodes are worked out once and kept.
// A BOMB'S CRATERS near the eye, after the sea's rows (tuft_place.comp P_PIX.zw: nothing grows or lies in one or on
// the earth thrown round it): xy its middle, z its bowl radius.
constexpr int kCraterRows = 16;
// THE CARS near the eye, after the craters (tuft_place.comp car_cut; 2026-12-08, the owner: "grass should never be inside
// cars"): no clump grows within a car's footprint. Two rows a car, the 8 nearest within 300 m: [0] xy its middle (world
// x, z), zw the way it faces (unit x, z); [1] x half its width, y half its length (the union of its collision boxes, 15 cm
// more), z its underside, w its top (world y). x = 0: no more cars.
constexpr int kCarRows = 16;
// HARD GROUND near the eye, after the cars (2026-12-13, the stone carpet's round 3 - the owner: "stones and pebbles are also
// in carparks ... they come through the terrain"): no stone of the carpet and no pebble, grit or stone of the debris on a
// paved or built surface. From the same data that paves them, so a new place is covered without a word here: every place's
// grass cuts (home_grass_cuts_: the packages' `nograss` lines and the code-made places'), its drive pads (`pad`: the car
// parks' and forecourts' slabs that stand over the terrain - 30 cm more, so no stone's edge comes up through a slab's) and its
// roofs (`shelter`: what is built), and every road's and track's centre line out to its verge's edge (highway.h lines,
// road_surface.h verge_edge x the line's width class). Row 0: (rects, capsules, low stone count, first capsule row); then kHardRects rects (x0, z0, x1,
// z1), then kHardCaps capsules in two rows ((ax, az, bx, bz), (half width, distance, signed road width class, road height)) - nearest first, out to the stone range.
// tuft_place.comp on_hard. The near-field bake's cut-outs (veg_stream.cpp) say the same beyond the home tile; this list is
// what holds where that bake is not made (the home tile's middle: the castle's car park lay in no mask at all).
constexpr int kHardRects = 72, kHardCaps = 96;
constexpr int kHardRows = 1 + kHardRects + 2 * kHardCaps;
constexpr int kSeaN = 20;
constexpr float kSeaStep = 24.0f;
constexpr int kSeaRows = 1 + kSeaN * kSeaN / 2;
// THE BANK ROWS (2026-12-14, engine/river_bank.h; tuft_place.comp via river_bank.glsl rb_at): the stream segments near the eye, after
// the flora grid - row 0 (n, -, -, -), then 3 rows a segment. Their start in the species table's row 3 (.w).
constexpr int kBankRows = 1 + 3 * rbank::kSegs;
// THE GREEN VALLEY (scene_ubo.glsl green_valley, for the placement, which has no scene block): its box, then the pools' points two a row.
constexpr int kGreenPts = 32, kGreenRows = 1 + kGreenPts / 2;
using PlantTable = glm::vec4[ScatterSet::kPlantSpecies + kGrassKinds * kGrassParams + kSeaRows + kCraterRows + kCarRows + kHardRows + flora::kGridRows + kBankRows + kGreenRows + heath::kPlaceRows];      // (.. and the heath of the place near by: engine/heath.h, its start in the species table's row 6 .w)
static_assert(sizeof(PlantTable) <= 65536, "vkCmdUpdateBuffer size limit");
static_assert(sizeof(VkDrawIndexedIndirectCommand) == 5 * sizeof(uint32_t));
VkBuffer pg_buffer(VmaAllocator a, VkDeviceSize size, VkBufferUsageFlags usage, bool host, VmaAllocation& alloc, void** mapped) {
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = std::max<VkDeviceSize>(size, 64);
    bci.usage = usage;
    VmaAllocationCreateInfo aci{};
    aci.usage = host ? VMA_MEMORY_USAGE_AUTO_PREFER_HOST : VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (host) aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VkBuffer b = VK_NULL_HANDLE;
    VmaAllocationInfo ai{};
    vk_check(vmaCreateBuffer(a, &bci, &aci, &b, &alloc, &ai), "plant gpu buffer");
    if (mapped) *mapped = ai.pMappedData;
    return b;
}
static_assert(ScatterSet::kForestFloor == PL_FLOOR_FIRST && ScatterSet::kFloorKinds == PL_FLOOR_COUNT);
static_assert(ScatterSet::kRoadScraps == PL_SCRAP_FIRST && ScatterSet::kScrapKinds == PL_SCRAP_COUNT);
static_assert(ScatterSet::kRockPlants == PL_ROCK_FIRST && ScatterSet::kRockKinds == PL_ROCK_COUNT);
static_assert(kDrawCount == PL_DRAWS, "shaders/plant_lists.glsl PL_DRAWS");
static_assert(sizeof(VkDrawIndexedIndirectCommand) * PL_DRAWS == PL_CAP0 * sizeof(uint32_t));

// The packed list for the lists' rooms now (pg.list_room): a new buffer and a new template - each command's firstInstance
// where its range starts, the rooms after the commands, the miss counts zero. The caller writes binding 1 and frees the
// old two when no frame in flight reads them.
template <class PG>
void plant_lists_make(VmaAllocator al, PG& pg) {
    pg.tmpl_buf = pg_buffer(al, VkDeviceSize(PL_WORDS) * sizeof(uint32_t), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true, pg.tmpl_alloc, &pg.tmpl_map);
    uint32_t base = 0;
    for (int d = 0; d < kDrawCount; ++d) {
        pg.cmds[size_t(d)].firstInstance = base;
        base += pg.list_room[size_t(d)];
    }
    pg.packed_cap = std::max(base, 1u);
    pg.packed_buf = pg_buffer(al, VkDeviceSize(pg.packed_cap) * sizeof(ScatterInstance),
                              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, false, pg.packed_alloc, nullptr);
    vmaSetAllocationName(al, pg.packed_alloc, "plants' packed lists");
    if (auto* w = static_cast<uint32_t*>(pg.tmpl_map)) {
        std::memcpy(w, pg.cmds.data(), sizeof(VkDrawIndexedIndirectCommand) * kDrawCount);
        for (int d = 0; d < kDrawCount; ++d) { w[PL_CAP0 + d] = pg.list_room[size_t(d)]; w[PL_MISS0 + d] = 0u; }
        std::fill(w + PL_TILE0, w + PL_WORDS, 0u);
    }
    vmaFlushAllocation(al, pg.tmpl_alloc, 0, VK_WHOLE_SIZE);
}
}  // namespace

// After build_scatter (also after a re-plant in the editor).
void PlantsSys::init_plant_gpu() {
    destroy_plant_gpu();
    if (std::getenv("VIBE_NO_PLANT_GPU") || !eng.scatter_.plant_buffer) return;
    uint32_t total = 0;
    for (int sp = 0; sp < ScatterSet::kPlantSpecies; ++sp) total += eng.scatter_.plant_count[sp];
    // The automatic grass - long tufts and turf - is in no list: tuft_place.comp makes it every
    // frame, into the lists of species 15 and 17, which get room for it.
    const bool tufts_gpu = !eng.scatter_.tuft_rules.empty() && !std::getenv("VIBE_NO_TUFTS_GPU");
    eng.pg_->tuft_room = tufts_gpu ? kTuftRoom : 0u;
    eng.pg_->turf_room = tufts_gpu && !std::getenv("VIBE_LAWN_RM") ? kTurfRoom : 0u;
    eng.pg_->meadow_room = tufts_gpu && !std::getenv("VIBE_NO_MEADOW") ? kMeadowRoom : 0u;
    eng.pg_->plume_room = tufts_gpu && !heath::hook_off() ? kPlumeRoom : 0u;         // (the heath: engine/heath.h)
    eng.pg_->heather_room = tufts_gpu && !heath::hook_off() ? kHeatherRoom : 0u;
    eng.pg_->debris_room = tufts_gpu ? kDebrisRoom : 0u;
    eng.pg_->carpet_room = tufts_gpu && !scarpet::hook_off() ? scarpet::kRoom : 0u;      // (THE STONE CARPET, species 37..44; dispatched while rt_.ground_debris)        // (the small debris, species 19..29: ground_fx; dispatched while rt_.ground_debris)
    eng.pg_->flora_room = tufts_gpu && !flora::hook_off() ? flora::kRoom : 0u;         // (THE WILD FLORA: room in the lists of species 0..14 and 45..48 - VIBE_NO_FLORA)
    {   // (the sea's life: VIBE_NO_SEAWEED - sea grass, kelp, kelp rafts; VIBE_NO_SEA_LIFE - fish, gulls)
        const bool no_weed = std::getenv("VIBE_NO_SEAWEED") != nullptr, no_life = std::getenv("VIBE_NO_SEA_LIFE") != nullptr;
        for (int k = 0; k < 5; ++k)
            eng.pg_->sea_room[k] = tufts_gpu && !((k == 0 || k == 1 || k == 4) ? no_weed : no_life) ? kSeaRoom[k] : 0u;
        for (int k = 0; k < ScatterSet::kReefKinds; ++k)      // (THE REEF: the plants and corals by the first, the animals that swim by the second)
            eng.pg_->reef_room[k] = tufts_gpu && !(k < 8 ? no_weed : no_life) ? kReefRoom[k] : 0u;
    }
    if (total == 0 && !tufts_gpu) return;
    eng.pg_->total = total;
    log::infof("[plants] GPU culling: %u plants", total);

    // Lists: (species, level) -> a range of the packed list. Its worst case is every plant of the species plus the
    // GPU-placed room; it starts with a share of that and grows when the cull shaders count misses (plant_lists.h).
    std::vector<VkDrawIndexedIndirectCommand>& tmpl = eng.pg_->cmds;
    tmpl.assign(kDrawCount, VkDrawIndexedIndirectCommand{});
    eng.pg_->list_worst.assign(kDrawCount, 0u);
    for (int sp = 0; sp < ScatterSet::kPlantSpecies; ++sp) {
        const Mesh* lods[kLevels] = { &eng.scatter_.plant_mesh[sp], &eng.scatter_.plant_mesh_far[sp], &eng.scatter_.plant_mesh_far2[sp] };
        if (!lods[1]->vertex_buffer) lods[1] = lods[0];
        if (!lods[2]->vertex_buffer) lods[2] = lods[1];
        for (int l = 0; l < kLevels; ++l) {
            VkDrawIndexedIndirectCommand& c = tmpl[size_t(sp) * kLevels + size_t(l)];
            c.indexCount = lods[l]->index_count;
            eng.pg_->list_worst[size_t(sp) * kLevels + size_t(l)] =
                eng.scatter_.plant_count[sp] + (sp == 15 ? eng.pg_->tuft_room : sp == 17 ? eng.pg_->turf_room : sp == 18 ? eng.pg_->meadow_room :
                                            sp == ScatterSet::kPlumeSpecies ? eng.pg_->plume_room : sp == ScatterSet::kHeatherSpecies ? eng.pg_->heather_room :
                                            sp >= ScatterSet::kRockPlants ? (sp == ScatterSet::kRockPlants ? 22000u : 4000u) :      // (rock_plants.cpp)
                                            sp >= ScatterSet::kReef ? eng.pg_->reef_room[sp - ScatterSet::kReef] :
                                            sp >= ScatterSet::kForestFloor ? eng.pg_->debris_room :
                                            (sp >= 45 || sp < 15) ? eng.pg_->flora_room : sp >= scarpet::kSpecies0 ? eng.pg_->carpet_room : sp >= 30 ? eng.pg_->sea_room[sp - 30] : sp >= 19 ? eng.pg_->debris_room : 0u);
        }
    }
    // Each distant mesh shares its species' level-2 vertex and index buffers.
    // Extra commands and instance ranges follow the regular three-level lists.
    if (eng.pg_->carpet_room) {
        for (int shape = 0; shape < scarpet::kShapes; ++shape) {
            const Mesh& mesh = eng.scatter_.plant_mesh_far2[scarpet::kSpecies0 + shape];
            if (mesh.vertex_buffer)
                tmpl[kStoneDrawBase + shape] = {3u * scarpet::kDistantTriangles, 0, mesh.index_count, 0, 0};
            eng.pg_->list_worst[kStoneDrawBase + shape] = scarpet::kDistantRoom;
        }
    }
    // VIBE_PLANT_LISTS_FULL=1: every list its worst case, as before 2026-12-20 (to compare).
    static const bool full_lists = std::getenv("VIBE_PLANT_LISTS_FULL") != nullptr;
    eng.pg_->list_room.assign(kDrawCount, 0u);
    eng.pg_->list_peak.assign(kDrawCount, 0u);
    for (int d = 0; d < kDrawCount; ++d) {
        const int level = d >= kStoneDrawBase ? 2 : d % kLevels;
        eng.pg_->list_room[size_t(d)] = full_lists ? eng.pg_->list_worst[size_t(d)] : plant_lists::start_room(eng.pg_->list_worst[size_t(d)], plant_lists::kStartShare[level]);
    }
    eng.pg_->grows = 0;

    const VkBufferUsageFlags ssbo = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    const VkDeviceSize cmd_bytes = VkDeviceSize(PL_WORDS) * sizeof(uint32_t);
    eng.pg_->cmd_buf = pg_buffer(eng.allocator_, cmd_bytes, ssbo | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                            false, eng.pg_->cmd_alloc, nullptr);
    plant_lists_make(eng.allocator_, *eng.pg_);
    // (in GPU memory, refreshed each frame with vkCmdUpdateBuffer: the shader reads it per plant)
    eng.pg_->spec_buf = pg_buffer(eng.allocator_, sizeof(PlantTable), ssbo | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, eng.pg_->spec_alloc, nullptr);
    eng.pg_->inst_buf = pg_buffer(eng.allocator_, VkDeviceSize(total + ScatterSet::kRockPlantRoom) * sizeof(ScatterInstance), ssbo | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, eng.pg_->inst_alloc, nullptr);
    eng.pg_->inst_gen = 0;

    VkDescriptorSetLayoutBinding b[17]{};       // (10: the rock formations' tops from above - rock_formations_gpu.cpp)
    for (uint32_t i = 0; i < 11; ++i) {          // (9: how much vegetation stands over the ground - the debris under trees, tuft_place.comp)
        b[i].binding = i;
        b[i].descriptorType = i >= 4 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        b[i].descriptorCount = 1;
        b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    // Mount Bruna's survey and crust keep the numbers they have in the scene set, so both read them through the same includes.
    for (uint32_t i = 11; i < 13; ++i) { b[i] = b[10]; b[i].binding = 81 + i - 11; }
    b[13] = b[0]; b[13].binding = 84;            // (the walking trails: shaders/trails.glsl)
    b[14] = b[0]; b[14].binding = 85;            // (the ground's fine heights round the eye: terrain/fine_ground.cpp)
    for (uint32_t i = 15; i < 17; ++i) { b[i] = b[10]; b[i].binding = 86 + i - 15; }      // (the baked ground round the eye - its height, where it is whole: terrain_bake.cpp)
    VkDescriptorSetLayoutCreateInfo lci{};
    lci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    lci.bindingCount = 17; lci.pBindings = b;
    // (6, the full height map, is exchanged while frames run: terrain/height_maps.cpp)
    VkDescriptorBindingFlags live[17]{};
    live[6] = VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT;
    const VkDescriptorSetLayoutBindingFlagsCreateInfo lfi{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO, nullptr, 17, live };
    lci.pNext = &lfi; lci.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    vk_check(vkCreateDescriptorSetLayout(eng.device_, &lci, nullptr, &eng.pg_->set_layout), "plant gpu set layout");
    VkDescriptorPoolSize ps[2] = { { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 * 6 }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * 11 } };
    VkDescriptorPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pci.maxSets = 2; pci.poolSizeCount = 2; pci.pPoolSizes = ps; pci.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    vk_check(vkCreateDescriptorPool(eng.device_, &pci, nullptr, &eng.pg_->pool), "plant gpu pool");
    VkDescriptorSetAllocateInfo dai{};
    dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dai.descriptorPool = eng.pg_->pool; dai.descriptorSetCount = 1; dai.pSetLayouts = &eng.pg_->set_layout;
    vk_check(vkAllocateDescriptorSets(eng.device_, &dai, &eng.pg_->set), "plant gpu set");
    vk_check(vkAllocateDescriptorSets(eng.device_, &dai, &eng.pg_->spare), "plant gpu spare set");
    VkDescriptorBufferInfo bi[4] = {
        { eng.pg_->inst_buf, 0, VK_WHOLE_SIZE }, { eng.pg_->packed_buf, 0, VK_WHOLE_SIZE },
        { eng.pg_->cmd_buf, 0, VK_WHOLE_SIZE }, { eng.pg_->spec_buf, 0, VK_WHOLE_SIZE } };
    VkWriteDescriptorSet w[4]{};
    for (uint32_t i = 0; i < 4; ++i) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = eng.pg_->set; w[i].dstBinding = i; w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w[i].pBufferInfo = &bi[i];
    }
    vkUpdateDescriptorSets(eng.device_, 4, w, 0, nullptr);
    eng.pg_->hiz_bound = false;
    write_plant_hiz_binding();

    VkPushConstantRange pcr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(glm::vec4) * 16 };
    VkPipelineLayoutCreateInfo pli{};
    pli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pli.setLayoutCount = 1; pli.pSetLayouts = &eng.pg_->set_layout;
    pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pcr;
    vk_check(vkCreatePipelineLayout(eng.device_, &pli, nullptr, &eng.pg_->layout), "plant gpu layout");
    const std::string sd = VIBE_SHADER_DIR;
    eng.pg_->module = vkpipe::load_shader_module(eng.device_, sd + "/plant_cull.comp.spv");
    VkComputePipelineCreateInfo cci{};
    cci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cci.stage.module = eng.pg_->module;
    cci.stage.pName = "main";
    cci.layout = eng.pg_->layout;
    vk_check(vkCreateComputePipelines(eng.device_, vkpipe::pipeline_cache(), 1, &cci, nullptr, &eng.pg_->pipeline), "plant cull pipeline");
    {
        uint64_t worst = 0;
        for (uint32_t w : eng.pg_->list_worst) worst += w;
        log::infof("[plants] GPU path: %u plants, %zu lists, packed list %.1f MB (every list at its worst case: %.1f MB)", eng.pg_->total, tmpl.size(),
                   double(eng.pg_->packed_cap) * sizeof(ScatterInstance) / 1048576.0, double(worst) * sizeof(ScatterInstance) / 1048576.0);
    }

    // ---- The automatic grass: the rules picture, the ground it stands on, the placement pipeline ----
    if (tufts_gpu) {
        const uint32_t N = uint32_t(ScatterSet::kTuftCapN);
        VkSamplerCreateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        si.magFilter = VK_FILTER_NEAREST; si.minFilter = VK_FILTER_NEAREST;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        vk_check(vkCreateSampler(eng.device_, &si, nullptr, &eng.pg_->tuft_sampler), "tuft rules sampler");
        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = VK_FORMAT_R8G8B8A8_UNORM;
        ici.extent = { N, N, 1 };
        ici.mipLevels = 1; ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateImage(eng.allocator_, &ici, &aci, &eng.pg_->tuft_img, &eng.pg_->tuft_img_alloc, nullptr), "tuft rules image");
        VkImageViewCreateInfo vci{};
        vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vci.image = eng.pg_->tuft_img;
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vci.format = VK_FORMAT_R8G8B8A8_UNORM;
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &eng.pg_->tuft_view), "tuft rules view");
        eng.pg_->ground_gen = 0; eng.pg_->lawn_view = VK_NULL_HANDLE; eng.pg_->near_view = VK_NULL_HANDLE;
        write_tuft_ground_bindings();
        eng.pg_->tuft_gen = 0;
        upload_tuft_ground(true);
        // (the small ones beside the large one: a first start waits no longer for all than it did for one. Without them the large one does their kinds)
        jobs::Group beside;
        static const char* const kOnly[3] = { "/tuft_place_turf.comp.spv", "/tuft_place_stones.comp.spv", "/tuft_place_tiles.comp.spv" };
        for (int i = 0; i < 3; ++i) {
            eng.pg_->tuft_only_module[i] = vkpipe::load_shader_module(eng.device_, sd + kOnly[i]);
            if (!eng.pg_->tuft_only_module[i]) continue;
            jobs::run_long(beside, [&, i] {
                VkComputePipelineCreateInfo tci = cci;
                tci.stage.module = eng.pg_->tuft_only_module[i];
                if (vkCreateComputePipelines(eng.device_, vkpipe::pipeline_cache(), 1, &tci, nullptr, &eng.pg_->tuft_only[i]) != VK_SUCCESS) eng.pg_->tuft_only[i] = VK_NULL_HANDLE;
            });
        }
        eng.pg_->tuft_module = vkpipe::load_shader_module(eng.device_, sd + "/tuft_place.comp.spv");
        if (eng.pg_->tuft_module) {
            VkComputePipelineCreateInfo tci = cci;
            tci.stage.module = eng.pg_->tuft_module;
            vk_check(vkCreateComputePipelines(eng.device_, vkpipe::pipeline_cache(), 1, &tci, nullptr, &eng.pg_->tuft_pipeline), "tuft place pipeline");
        }
        jobs::wait(beside);
        if (!eng.pg_->tuft_pipeline) log::warnf("[plants] tuft_place shader missing - no automatic grass");
        else log::infof("[plants] grass placed on the GPU: room for %u long tufts and %u turf clumps a list%s",
                        eng.pg_->tuft_room, eng.pg_->turf_room, eng.pg_->turf_room ? " (the turf replaces the raymarched lawn)" : "");
    }
}

// The pictures tuft_place.comp reads the ground from: 5 = the rules (ours), 6 = the terrain's
// height map, 7 = the grass mask of the lawn, 8 = the ground round the camera beyond the home tile
// (veg_stream.cpp: until its first bake a placeholder - the shader looks for the mark of the bake). Written again when the engine has made one of them anew.
void PlantsSys::write_tuft_ground_bindings() {
    if (!eng.pg_->set || !eng.pg_->tuft_view || !eng.terrain_height_full_view_ || !eng.grass_mask_.view) return;
    const VkImageView near_v = eng.normal_textures_[kTexVegShade].view ? eng.normal_textures_[kTexVegShade].view : eng.grass_mask_.view;
    // (9: how much vegetation stands over the ground, the home tile - the debris under trees; ground_fx)
    const VkImageView shade_v = eng.albedo_textures_[kTexVegShade].view ? eng.albedo_textures_[kTexVegShade].view : eng.grass_mask_.view;
    // (81, 82: Mount Bruna's survey and crust. init_regions makes them after init_plant_gpu, so they are bound here, before the first placement.)
    if (!eng.pg_->bruna_bound && eng.rg_ && eng.rg_->volcano_sampler) {
        VkDescriptorImageInfo land[2] = {
            { eng.rg_->volcano_sampler, eng.rg_->volcano_field.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { eng.rg_->volcano_sampler, eng.rg_->volcano_crust.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
        VkWriteDescriptorSet lw{};
        lw.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        lw.dstSet = eng.pg_->set; lw.dstBinding = 81; lw.descriptorCount = 1;
        lw.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        lw.pImageInfo = &land[0];
        vkUpdateDescriptorSets(eng.device_, 1, &lw, 0, nullptr);
        lw.dstBinding = 82; lw.pImageInfo = &land[1];
        vkUpdateDescriptorSets(eng.device_, 1, &lw, 0, nullptr);
        VkDescriptorBufferInfo tb{ eng.sys<GroundSys>().trails_buffer(), 0, VK_WHOLE_SIZE };
        lw.dstBinding = 84; lw.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; lw.pImageInfo = nullptr; lw.pBufferInfo = &tb;
        vkUpdateDescriptorSets(eng.device_, 1, &lw, 0, nullptr);
        tb.buffer = eng.sys<GroundSys>().fine_ground_buffer(); lw.dstBinding = 85;
        vkUpdateDescriptorSets(eng.device_, 1, &lw, 0, nullptr);
        lw.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; lw.pBufferInfo = nullptr;
        for (int i = 0; i < 2; ++i) {      // (the height is the colour picture's alpha; the third picture's says where all are drawn)
            const VkDescriptorImageInfo bk = eng.sys<TerrainDataSys>().terrain_bake_picture(i == 0 ? 0 : 2);
            lw.dstBinding = 86 + uint32_t(i); lw.pImageInfo = &bk;
            vkUpdateDescriptorSets(eng.device_, 1, &lw, 0, nullptr);
        }
        eng.pg_->bruna_bound = true;
    }
    // (10: the rock formations' tops from above - rock_formations_gpu.cpp rockf_tops_poll; until it exists the lawn's mask stands in: its texel 1 does not carry the mark)
    {
        const VkImageView tops_v = eng.sys<RocksSys>().rock_tops_view() ? eng.sys<RocksSys>().rock_tops_view() : eng.grass_mask_.view;
        if (eng.pg_->tops_view != tops_v) {
            VkDescriptorImageInfo ti{ eng.sys<RocksSys>().rock_tops_view() ? eng.sys<RocksSys>().rock_tops_sampler() : eng.terrain_height_full_sampler_, tops_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            VkWriteDescriptorSet tw{};
            tw.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            tw.dstSet = eng.pg_->set; tw.dstBinding = 10; tw.descriptorCount = 1;
            tw.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            tw.pImageInfo = &ti;
            vkUpdateDescriptorSets(eng.device_, 1, &tw, 0, nullptr);
            eng.pg_->tops_view = tops_v;
        }
    }
    const bool others = eng.pg_->lawn_view != eng.grass_mask_.view || eng.pg_->near_view != near_v || eng.pg_->shade_view != shade_v;
    if (eng.pg_->ground_gen == eng.height_full_gen_ && !others) return;
    VkDescriptorImageInfo ii[5] = {
        { eng.pg_->tuft_sampler, eng.pg_->tuft_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { eng.terrain_height_full_sampler_, eng.terrain_height_full_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { eng.terrain_height_full_sampler_, eng.grass_mask_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { eng.texture_sampler_, near_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { eng.texture_sampler_, shade_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
    VkWriteDescriptorSet w[5]{};
    for (uint32_t i = 0; i < 5; ++i) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = eng.pg_->set; w[i].dstBinding = 5 + i; w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[i].pImageInfo = &ii[i];
    }
    if (others) vkUpdateDescriptorSets(eng.device_, 5, w, 0, nullptr);
    else        vkUpdateDescriptorSets(eng.device_, 1, &w[1], 0, nullptr);      // (the height map alone: the frame before may still be reading the others)
    eng.pg_->ground_gen = eng.height_full_gen_; eng.pg_->lawn_view = eng.grass_mask_.view; eng.pg_->near_view = near_v; eng.pg_->shade_view = shade_v;
}

// Do the grass, the plants and the loose stones stand here? At home always; anywhere else on the planet where the ground round the
// camera is baked (a near chart, veg_stream.cpp wv_nf_poll). (2026-12-30: at home only, till then: from 16 km out the
// ground had the old raymarched blades, no flower and no stone on it.)
static bool grows_here(const VulkanEngine& eng) {
    static const bool home_only = std::getenv("VIBE_NO_FAR_TURF") != nullptr;      // VIBE_NO_FAR_TURF=1: grass clumps, plants and loose stones within home's 16 km only, as before 2026-12-30 (to compare)
    return globe::current().home || (!home_only && eng.sys<PlantsSys>().wv_nf_ok());
}

// Is the ground's short grass drawn as turf clumps this frame (and the raymarched lawn left out)?
bool PlantsSys::turf_on() const {
    static const bool off = std::getenv("VIBE_NO_TUFTS") != nullptr;
    return eng.pg_->tuft_pipeline && eng.pg_->ground_gen && eng.pg_->turf_room > 0 && eng.pg_->drawn && !off && grows_here(eng);
}

// The rules picture the placement reads, sent to the GPU: when it is made and when a crater
// has changed it. (A blocking upload of 4 MB: neither happens in passing.)
void PlantsSys::upload_tuft_ground(bool first) {
    if (!eng.pg_->tuft_img || eng.scatter_.tuft_rules.empty() || eng.pg_->tuft_gen == eng.scatter_.tuft_cap_gen) return;
    const uint32_t N = uint32_t(ScatterSet::kTuftCapN);
    const VkDeviceSize bytes = VkDeviceSize(eng.scatter_.tuft_rules.size());
    VmaAllocation sa = nullptr;
    void* mp = nullptr;
    VkBuffer stage = pg_buffer(eng.allocator_, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true, sa, &mp);
    if (!mp) { vmaDestroyBuffer(eng.allocator_, stage, sa); return; }
    std::memcpy(mp, eng.scatter_.tuft_rules.data(), size_t(bytes));
    vmaFlushAllocation(eng.allocator_, sa, 0, VK_WHOLE_SIZE);
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
        vkinit::transition_image(cb, eng.pg_->tuft_img, first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy r{};
        r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        r.imageExtent = { N, N, 1 };
        vkCmdCopyBufferToImage(cb, stage, eng.pg_->tuft_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
        vkinit::transition_image(cb, eng.pg_->tuft_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    vmaDestroyBuffer(eng.allocator_, stage, sa);
    eng.pg_->tuft_gen = eng.scatter_.tuft_cap_gen;
}

void PlantsSys::write_plant_hiz_binding() {
    if (!eng.pg_->set || !eng.veg_hiz_arr_view_ || !eng.veg_hiz_sampler_) return;
    VkDescriptorImageInfo ii{ eng.veg_hiz_sampler_, eng.veg_hiz_arr_view_, VK_IMAGE_LAYOUT_GENERAL };      // (both layers: hiz_test.glsl)
    VkWriteDescriptorSet w{};
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = eng.pg_->set; w.dstBinding = 4; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &ii;
    vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
    eng.pg_->hiz_bound = true;
}

void PlantsSys::destroy_plant_gpu() {
    eng.pg_->drawn = false;
    rock_plants_stop();
    if (eng.pg_->pipeline) vkDestroyPipeline(eng.device_, eng.pg_->pipeline, nullptr);
    if (eng.pg_->layout) vkDestroyPipelineLayout(eng.device_, eng.pg_->layout, nullptr);
    if (eng.pg_->module) vkDestroyShaderModule(eng.device_, eng.pg_->module, nullptr);
    if (eng.pg_->pool) vkDestroyDescriptorPool(eng.device_, eng.pg_->pool, nullptr);
    if (eng.pg_->set_layout) vkDestroyDescriptorSetLayout(eng.device_, eng.pg_->set_layout, nullptr);
    if (eng.pg_->packed_buf) vmaDestroyBuffer(eng.allocator_, eng.pg_->packed_buf, eng.pg_->packed_alloc);
    if (eng.pg_->cmd_buf) vmaDestroyBuffer(eng.allocator_, eng.pg_->cmd_buf, eng.pg_->cmd_alloc);
    if (eng.pg_->tmpl_buf) vmaDestroyBuffer(eng.allocator_, eng.pg_->tmpl_buf, eng.pg_->tmpl_alloc);
    if (eng.pg_->spec_buf) vmaDestroyBuffer(eng.allocator_, eng.pg_->spec_buf, eng.pg_->spec_alloc);
    if (eng.pg_->inst_buf) vmaDestroyBuffer(eng.allocator_, eng.pg_->inst_buf, eng.pg_->inst_alloc);
    for (uint32_t i = 0; i < kFrameOverlap; ++i) {      // (VIBE_LOG_GRASS's readback)
        if (eng.pg_->grass_rb[i]) vmaDestroyBuffer(eng.allocator_, eng.pg_->grass_rb[i], eng.pg_->grass_rb_alloc[i]);
    }
    if (eng.pg_->sea_depth_pipeline) vkDestroyPipeline(eng.device_, eng.pg_->sea_depth_pipeline, nullptr);
    if (eng.pg_->sea_depth_frag) vkDestroyShaderModule(eng.device_, eng.pg_->sea_depth_frag, nullptr);
    if (eng.pg_->tuft_pipeline) vkDestroyPipeline(eng.device_, eng.pg_->tuft_pipeline, nullptr);
    if (eng.pg_->tuft_module) vkDestroyShaderModule(eng.device_, eng.pg_->tuft_module, nullptr);
    for (VkPipeline p : eng.pg_->tuft_only) if (p) vkDestroyPipeline(eng.device_, p, nullptr);
    for (VkShaderModule m : eng.pg_->tuft_only_module) if (m) vkDestroyShaderModule(eng.device_, m, nullptr);
    if (eng.pg_->tuft_sampler) vkDestroySampler(eng.device_, eng.pg_->tuft_sampler, nullptr);
    if (eng.pg_->tuft_view) vkDestroyImageView(eng.device_, eng.pg_->tuft_view, nullptr);
    if (eng.pg_->tuft_img) vmaDestroyImage(eng.allocator_, eng.pg_->tuft_img, eng.pg_->tuft_img_alloc);
    // A replacement descriptor set needs all bindings written, even if the
    // terrain and rock-top images survived a scatter rebuild.
    *eng.pg_ = PlantGpuState{};
}

// Each frame, after cull_vegetation (it decides whether the depth pyramid may be used).
void PlantsSys::cull_plants(VkCommandBuffer cmd) {
    eng.pg_->drawn = false;
    if (eng.sys<PartySys>().party_sealed()) return;      // (no plant to be seen from a cellar)
    if (!eng.pg_->pipeline || !eng.pg_->hiz_bound || (eng.pg_->total == 0 && !eng.pg_->tuft_pipeline) || !eng.pg_->spec_buf) return;
    static const bool log_lists = std::getenv("VIBE_LOG_PLANT_LISTS") != nullptr;
    // ---- THE LISTS' ROOM (plant_lists_check): the command buffer of an earlier frame, read back (its slot's fence
    // has passed). Records that did not fit a list were counted there (plant_lists.glsl pl_full): the lists grow, once,
    // before anything of this frame uses them - into new buffers and the spare descriptor set (2026-12-29: it waited for
    // the frames in flight, 13 ms, one to three times a drive), logged.
    if (eng.frame_number_ % 30 == 0) {
        const int slot = int(eng.frame_number_ % kFrameOverlap);
        if (eng.pg_->grass_rb_map[slot] && eng.pg_->rb_frame[slot] >= eng.pg_->grown_frame && eng.pg_->rb_frame[slot] < eng.frame_number_) {
            vmaInvalidateAllocation(eng.allocator_, eng.pg_->grass_rb_alloc[slot], 0, VK_WHOLE_SIZE);
            const auto* words = static_cast<const uint32_t*>(eng.pg_->grass_rb_map[slot]);
            const auto* c = static_cast<const VkDrawIndexedIndirectCommand*>(eng.pg_->grass_rb_map[slot]);
            uint32_t lists_missed = 0, missed = 0, lists_grown = 0;
            std::vector<uint32_t> room = eng.pg_->list_room;
            for (int d = 0; d < kDrawCount; ++d) {
                const uint32_t miss = words[PL_MISS0 + d];
                eng.pg_->list_peak[size_t(d)] = std::max(eng.pg_->list_peak[size_t(d)], c[d].instanceCount + miss);
                lists_missed += miss ? 1u : 0u; missed += miss;
                const uint32_t now = plant_lists::next_room(room[size_t(d)], c[d].instanceCount, miss, eng.pg_->list_worst[size_t(d)]);
                lists_grown += now != room[size_t(d)] ? 1u : 0u;
                room[size_t(d)] = now;
            }
            if (lists_grown) {
                const uint32_t before = eng.pg_->packed_cap;
                eng.pg_->list_room = room;
                eng.retire_buffer(eng.pg_->packed_buf, eng.pg_->packed_alloc);
                eng.retire_buffer(eng.pg_->tmpl_buf, eng.pg_->tmpl_alloc);
                plant_lists_make(eng.allocator_, *eng.pg_);
                // (the spare set was last used at least 30 frames ago)
                static constexpr uint32_t kBindings[17] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 81, 82, 84, 85, 86, 87 };
                VkCopyDescriptorSet cp[17]{};
                for (uint32_t i = 0; i < 17; ++i) {
                    cp[i].sType = VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET;
                    cp[i].srcSet = eng.pg_->set; cp[i].dstSet = eng.pg_->spare;
                    cp[i].srcBinding = cp[i].dstBinding = kBindings[i]; cp[i].descriptorCount = 1;
                }
                vkUpdateDescriptorSets(eng.device_, 0, nullptr, 17, cp);
                std::swap(eng.pg_->set, eng.pg_->spare);
                VkDescriptorBufferInfo bi{ eng.pg_->packed_buf, 0, VK_WHOLE_SIZE };
                VkWriteDescriptorSet w{};
                w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                w.dstSet = eng.pg_->set; w.dstBinding = 1; w.descriptorCount = 1;
                w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                w.pBufferInfo = &bi;
                vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
                eng.pg_->grown_frame = eng.frame_number_;
                ++eng.pg_->grows;
                log::infof("[plants] packed lists: %u records missed in %u lists, %u lists grown (frame %llu) - %.1f -> %.1f MB",
                           missed, lists_missed, lists_grown, (unsigned long long)eng.pg_->rb_frame[slot], double(before) * sizeof(ScatterInstance) / 1048576.0,
                           double(eng.pg_->packed_cap) * sizeof(ScatterInstance) / 1048576.0);
            }
            // VIBE_LOG_GRASS=1: the GPU grass's lists (every 60 frames)
            static const bool log_grass_rb = std::getenv("VIBE_LOG_GRASS") != nullptr;
            if (log_grass_rb && eng.frame_number_ % 60 == 0) {
                constexpr int species[] = {15, 16, 17, 18, ScatterSet::kPlumeSpecies, ScatterSet::kHeatherSpecies, 49, 50, 51, 52, 53, 54, 55};
                constexpr int kNsp = int(std::size(species));
                static const char* kName[kNsp] = { "tufts", "lily", "turf", "meadow", "plume", "heather", "logs", "stumps", "boughs", "leafdrifts", "fungi", "sorrel", "wintergreen" };
                std::string s = "[grass]";
                for (int k = 0; k < kNsp; ++k) {
                    if (k == 1) continue;
                    double tris = 0.0; uint32_t n[kLevels] = {};
                    for (int l = 0; l < kLevels; ++l) {
                        const auto& draw = c[species[k] * kLevels + l];
                        n[l] = draw.instanceCount;
                        tris += double(n[l]) * double(draw.indexCount / 3u);
                    }
                    char b[160];
                    std::snprintf(b, sizeof(b), " %s %u/%u/%u = %u inst %.2f M tris;", kName[k], n[0], n[1], n[2], n[0] + n[1] + n[2], tris * 1e-6);
                    s += b;
                }
                uint32_t counts[4] = {}, full = 0;
                for (int shape = 0; shape < scarpet::kShapes; ++shape) {
                    for (int level = 0; level < 4; ++level) {
                        const auto& draw = c[level == 3 ? kStoneDrawBase + shape : (scarpet::kSpecies0 + shape) * kLevels + level];
                        counts[level] += draw.instanceCount;
                        if (draw.instanceCount >= (level == 3 ? scarpet::kDistantRoom : scarpet::kRoom)) ++full;
                    }
                }
                log::infof("%s stones %u/%u/%u/%u (%u full lists)", s.c_str(), counts[0], counts[1], counts[2], counts[3], full);
            }
        }
    }
    // VIBE_LOG_PLANT_LISTS=1 (every 600 frames) and with the video memory report: by level, the most the lists held
    // against their room and their worst case.
    {
        static const long long vr_at = [] { const char* e = std::getenv("VIBE_LOG_VRAM"); return e ? std::atoll(e) : -1LL; }();
        if ((log_lists && eng.frame_number_ % 600 == 0) || (vr_at >= 0 && eng.frame_number_ == uint64_t(vr_at))) {
            uint64_t peak[3] = {}, room[3] = {}, worst[3] = {};
            for (int d = 0; d < kDrawCount; ++d) {
                const int level = d >= kStoneDrawBase ? 2 : d % kLevels;
                peak[level] += eng.pg_->list_peak[size_t(d)]; room[level] += eng.pg_->list_room[size_t(d)]; worst[level] += eng.pg_->list_worst[size_t(d)];
            }
            log::infof("[plants] packed lists (records, by level 0/1/2): peak %llu/%llu/%llu, room %llu/%llu/%llu, worst case %llu/%llu/%llu; %.1f MB, %u grows",
                       (unsigned long long)peak[0], (unsigned long long)peak[1], (unsigned long long)peak[2],
                       (unsigned long long)room[0], (unsigned long long)room[1], (unsigned long long)room[2],
                       (unsigned long long)worst[0], (unsigned long long)worst[1], (unsigned long long)worst[2],
                       double(eng.pg_->packed_cap) * sizeof(ScatterInstance) / 1048576.0, eng.pg_->grows);
            if (log_lists) {      // (the ten fullest lists against their worst case)
                std::vector<int> order(static_cast<size_t>(kDrawCount));
                for (int d = 0; d < kDrawCount; ++d) order[size_t(d)] = d;
                std::sort(order.begin(), order.end(), [&](int a, int b) { return eng.pg_->list_peak[size_t(a)] > eng.pg_->list_peak[size_t(b)]; });
                std::string s;
                for (int k = 0; k < 12; ++k) {
                    const int d = order[size_t(k)];
                    char b[96];
                    std::snprintf(b, sizeof(b), " %d/%d %u of %u (worst %u);", d < kStoneDrawBase ? d / kLevels : 100 + d - kStoneDrawBase,
                                  d < kStoneDrawBase ? d % kLevels : 3, eng.pg_->list_peak[size_t(d)], eng.pg_->list_room[size_t(d)], eng.pg_->list_worst[size_t(d)]);
                    s += b;
                }
                log::infof("[plants] fullest lists (species/level):%s", s.c_str());
            }
        }
    }
    { CPU_SCOPE("+pl-upload");
    // A crater has changed where long grass may grow: the rules picture again, copied in this frame's command buffer
    // (2026-12-05: upload_tuft_ground's blocking one-time submit of 4 MB was a 10 - 13 ms frame each time a bomb fell -
    // a low flight past the airfield). The staging buffer is freed when the frame slot has cycled (retire_buffer).
    // VIBE_TUFT_SYNC_UPLOAD=1: the blocking upload, as before (to compare).
    static const bool sync_upload = std::getenv("VIBE_TUFT_SYNC_UPLOAD") != nullptr;
    if (sync_upload || eng.pg_->tuft_gen == 0) upload_tuft_ground(false);      // (gen 0: never uploaded yet - the old path, as before)
    else if (eng.pg_->tuft_img && !eng.scatter_.tuft_rules.empty() && eng.pg_->tuft_gen != eng.scatter_.tuft_cap_gen) {
        const uint32_t N = uint32_t(ScatterSet::kTuftCapN);
        const VkDeviceSize bytes = VkDeviceSize(eng.scatter_.tuft_rules.size());
        VmaAllocation sa = nullptr;
        void* mp = nullptr;
        VkBuffer stage = pg_buffer(eng.allocator_, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true, sa, &mp);
        if (mp) {
            std::memcpy(mp, eng.scatter_.tuft_rules.data(), size_t(bytes));
            vmaFlushAllocation(eng.allocator_, sa, 0, VK_WHOLE_SIZE);
            vkinit::transition_image(cmd, eng.pg_->tuft_img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkBufferImageCopy r{};
            r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            r.imageExtent = { N, N, 1 };
            vkCmdCopyBufferToImage(cmd, stage, eng.pg_->tuft_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
            vkinit::transition_image(cmd, eng.pg_->tuft_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            eng.pg_->tuft_gen = eng.scatter_.tuft_cap_gen;
        }
        eng.retire_buffer(stage, sa);
    }
    write_tuft_ground_bindings();    // (the height map or the lawn's mask has been made anew)
    }
    const FrameView& fv = eng.current_frame_view_;
    static const bool tufts_off = std::getenv("VIBE_NO_TUFTS") != nullptr;
    const bool place = eng.pg_->tuft_pipeline && eng.pg_->ground_gen && !tufts_off && eng.pg_->bruna_bound && grows_here(eng);      // (bound: the height map and the lawn mask exist)
    if (place) { CPU_SCOPE("+pl-fine"); eng.sys<GroundSys>().fine_ground_frame(cmd, fv.eye_pos); }
    // VIBE_FIND_STONY=<x>,<z>,<radius>: once, the stoniest ground round (x, z) by THE STONE CARPET's rule on the CPU's heights - the
    // best spots of scree, of rock and of stony level ground, with their slope and which way they face (test pictures)
    if (static const char* fs = std::getenv("VIBE_FIND_STONY"); fs && place) {      // VIBE_FIND_STONY=<x>,<z>,<radius>: log the stoniest scree / rock / level spots round (x, z) by the stone carpet's rule (test pictures)
        static bool done = false;
        float cx = 0.0f, cz = 0.0f, R = 300.0f;
        if (!done && std::sscanf(fs, "%f,%f,%f", &cx, &cz, &R) >= 2) {
            done = true;
            struct Spot { float s, x, z, h, deg, face; };
            std::vector<Spot> best[3];
            for (float z = cz - R; z <= cz + R; z += 3.0f)
                for (float x = cx - R; x <= cx + R; x += 3.0f) {
                    const float h = eng.sample_terrain_height(x, z);
                    const glm::vec3 n = glm::normalize(glm::vec3(eng.sample_terrain_height(x - 0.75f, z) - eng.sample_terrain_height(x + 0.75f, z), 1.5f,
                                                                 eng.sample_terrain_height(x, z - 0.75f) - eng.sample_terrain_height(x, z + 0.75f)));
                    if (h < eng.rt_.water_level + 1.0f) continue;
                    const float rockw = 1.0f - scarpet::sstep(0.5f, 0.8f, n.y);
                    const float scr = scarpet::sstep(0.06f, 0.32f, rockw) * (1.0f - scarpet::sstep(0.62f, 0.95f, rockw)) *
                                      scarpet::sstep(0.34f, 0.60f, scarpet::noise(x, z, 0.19f, 57.0f, 57.0f) * 0.7f + scarpet::noise(x, z, 0.71f, 11.0f, 11.0f) * 0.3f);
                    const float w = scarpet::weight(x, z, h, n.y, eng.rt_.water_level, 0.0f);
                    const int c = scr > 0.8f ? 0 : (n.y < 0.75f ? 1 : 2);
                    best[c].push_back({ w * (c == 0 ? scr : 1.0f), x, z, h, std::acos(std::min(n.y, 1.0f)) * 57.2958f, std::atan2(n.x, -n.z) });
                }
            static const char* kName[3] = { "scree", "rock", "level" };
            for (int c = 0; c < 3; ++c) {
                std::sort(best[c].begin(), best[c].end(), [](const Spot& a, const Spot& b) { return a.s > b.s; });
                std::vector<Spot> picked;
                for (const Spot& s : best[c]) {
                    bool close_by = false;
                    for (const Spot& p : picked) close_by |= std::hypot(p.x - s.x, p.z - s.z) < 40.0f;
                    if (close_by) continue;
                    picked.push_back(s);
                    log::infof("[stones] stony %s: weight %.2f at (%.0f, %.1f, %.0f), %.0f degrees, the slope faces yaw %.2f", kName[c], double(s.s), double(s.x), double(s.h), double(s.z), double(s.deg), double(s.face));
                    if (picked.size() >= 8) break;
                }
            }
            // (stoneblend round 3: the stony spots with the LEAST open sky - a gully, the foot of a bank - by the horizon in 8
            //  directions to 80 m on the CPU's heights; "sky" = the share of the sky dome seen, 1 on open level ground)
            std::vector<Spot> gully;
            for (int c = 0; c < 3; ++c)
                for (const Spot& s : best[c]) {
                    if (s.s < 0.5f) continue;
                    float sky = 0.0f;
                    for (int d = 0; d < 8; ++d) {
                        const float a = float(d) * 0.785398f, dx = std::sin(a), dz = -std::cos(a);
                        float mx = 0.0f;
                        for (float r = 4.0f; r <= 80.0f; r *= 1.25f)
                            mx = std::max(mx, (eng.sample_terrain_height(s.x + dx * r, s.z + dz * r) - s.h - 1.0f) / r);
                        const float c2 = 1.0f / (1.0f + mx * mx);      // (cos^2 of the horizon's angle: the dome's share over it)
                        sky += c2 / 8.0f;
                    }
                    gully.push_back({ s.s * (1.0f - sky), s.x, s.z, s.h, sky, s.face });
                }
            std::sort(gully.begin(), gully.end(), [](const Spot& a, const Spot& b) { return a.s > b.s; });
            std::vector<Spot> gp;
            for (const Spot& s : gully) {
                bool close_by = false;
                for (const Spot& p : gp) close_by |= std::hypot(p.x - s.x, p.z - s.z) < 40.0f;
                if (close_by) continue;
                gp.push_back(s);
                log::infof("[stones] stony gully: score %.2f at (%.0f, %.1f, %.0f), sky %.2f, the slope faces yaw %.2f", double(s.s), double(s.x), double(s.h), double(s.z), double(s.deg), double(s.face));
                if (gp.size() >= 8) break;
            }
        }
    }
    // VIBE_FIND_FLORA=<x>,<z>,<radius>: once, the purest spot of each of THE WILD FLORA's communities round (x, z) by its rule
    // (engine/flora_community.h) on the CPU's ground - test pictures
    if (static const char* ff = std::getenv("VIBE_FIND_FLORA"); ff && place) {      // VIBE_FIND_FLORA=<x>,<z>,<radius>: log the purest spot of each wild-flora community round (x, z) (coast, meadow, wet, wood, hill, alpine, rare)
        static bool done = false;
        float cx = 0.0f, cz = 0.0f, R = 1500.0f;
        if (!done && std::sscanf(ff, "%f,%f,%f", &cx, &cz, &R) >= 2) {
            done = true;
            struct Spot { float s, x, z, h; };
            std::vector<Spot> best[flora::kComm];
            const float wl = eng.rt_.water_level;
            for (float z = cz - R; z <= cz + R; z += 16.0f)
                for (float x = cx - R; x <= cx + R; x += 16.0f) {
                    if (std::max(std::abs(x), std::abs(z)) < flora::kCastleSquare1) continue;
                    if (world_highway_distance(x, z) < 25.0f) continue;
                    const float h = eng.sample_terrain_height(x, z);
                    const float hx = eng.sample_terrain_height(x + 2.0f, z), hz = eng.sample_terrain_height(x, z + 2.0f);
                    const glm::vec3 n = glm::normalize(glm::vec3(h - hx, 2.0f, h - hz));
                    flora::Ground g;
                    g.x = x; g.z = z; g.h = h;
                    g.sea = water_sea_weight(x, z);
                    g.hw = h - (wl + water_level_off(x, z));
                    if (g.hw < 0.3f) continue;
                    g.slope = std::acos(std::min(n.y, 1.0f)) * 57.2958f;
                    g.sunny = n.z;
                    g.forest = std::clamp(world_forest(x, z, h, n.y, wl), 0.0f, 1.0f);
                    g.river = world_river_distance(x, z);
                    float w[flora::kComm];
                    flora::weights(g, w);
                    for (int c = 0; c < flora::kComm; ++c) if (w[c] > 0.5f && (c == flora::kWood || g.forest < 0.05f)) best[c].push_back({ w[c] - 0.0001f * std::hypot(x - cx, z - cz), x, z, h });
                }
            static const char* kName[flora::kComm] = { "coast", "meadow", "wet", "wood", "hill", "alpine", "rare" };
            for (int c = 0; c < flora::kComm; ++c) {
                std::sort(best[c].begin(), best[c].end(), [](const Spot& a, const Spot& b) { return a.s > b.s; });
                std::vector<Spot> picked;
                for (const Spot& s : best[c]) {
                    bool close_by = false;
                    for (const Spot& p : picked) close_by |= std::hypot(p.x - s.x, p.z - s.z) < 150.0f;
                    if (close_by) continue;
                    picked.push_back(s);
                    log::infof("[flora] %s: weight %.2f at (%.0f, %.1f, %.0f)", kName[c], double(s.s), double(s.x), double(s.h), double(s.z));
                    if (picked.size() >= 4) break;
                }
            }
        }
    }
    // Per species: where its plants lie and how far it is drawn (a setting). After them: the
    // numbers of each kind of grass tuft_place.comp places.
    uint32_t placement_threads[kGrassKinds] = {};
    uint32_t placement_rows[kGrassKinds] = {};
    bool high = false;      // (the eye further over the land than any plant is drawn: FROM HIGH UP below)
    static const scarpet::Schedule stone_schedule;
    {
        PlantTable spec{};
        for (int sp = 0; sp < ScatterSet::kPlantSpecies; ++sp)
            spec[sp] = glm::vec4(float(eng.scatter_.plant_first[sp]), float(eng.scatter_.plant_count[sp]), eng.plant_max_d(sp), 0.0f);
        for (int q = 0, at = int(eng.pg_->total); q < ScatterSet::kRockKinds; at += int(eng.pg_->rock_count[q]), ++q)      // (they follow the others in the buffer)
            spec[ScatterSet::kRockPlants + q] = glm::vec4(float(at), float(eng.pg_->rock_count[q]), eng.plant_max_d(ScatterSet::kRockPlants + q), 0.0f);
        // The numbers the game keeps per kind of plant and per quality setting (they are not in
        // its shaders): chosen here.
        struct Kind {
            int species; float room, range, candidates;      // candidates a square metre, before any rejection
            float density, noise, cluster, slope;            // keeps 1 - 1/(10 d + 1); clustering noise (1/m), cluster size; steepest (deg)
            float size0, size1, grow, share, band, fade0, fade1;           // sizes; growth with distance; share that keeps its size to the end, and its dissolve band (the game: neither for placed grass - all of it shrinks away)
            const float* shape; int lawn; glm::vec3 c0, c1, c2;     // lawn: 0 = by the rules picture, 1 = where the lawn grows, 2 = ... and only in a field (flower_fields_)
            int heath = 0;                                          // THE HEATH's kinds: 1 plume grass, 2 heather, 3 rusty tussocks (grown where heath_region.glsl has heath)
        };
        const float gdens = std::clamp(eng.rt_.grass_density, 0.4f, 1.6f);       // (the grass quality's density: the heath's kinds follow it as the turf does)
        const glm::vec3 top = eng.rt_.grass_color_top, bot = eng.rt_.grass_color_bottom, straw(0.34f, 0.31f, 0.13f);
        const Kind kinds[kGrassKinds] = {
            // long tufts: patches some 15 m across with bare ground between, a third of the candidates
            { 15, float(eng.pg_->tuft_room), std::min(eng.plant_max_d(15), 300.0f), 3.2f, 0.05f, 0.12f, 0.15f, 19.8f,
              0.45f, 1.5f, 0.12f, 0.0f, 0.0f, 0.5f, 1.0f, ScatterSet::kTuftShape, 0,
              glm::vec3(0.085f, 0.20f, 0.045f), glm::vec3(0.20f, 0.30f, 0.07f), straw },
            // turf: everywhere the lawn's mask has grass. Thinned with distance as the meadow is (2026-12-05,
            // veg_lod.h GrassThin: the same branch of tuft_place.comp, its own growth only up to where the
            // thinning starts); VIBE_GRASS_OLD_TURF=1 every clump to the range, growing with distance
            { 17, float(eng.pg_->turf_room), veglod::near_turf_range(eng.rt_.grass_raymarch_distance), 9.0f * std::clamp(eng.rt_.grass_density, 0.4f, 1.6f),
              12.0f, 0.0f, 0.0f, 38.0f,
              0.65f, 1.05f, veglod::kTurfThin.grow,
              veglod::hook_old_turf() ? 0.0f : veglod::kTurfThin.share, veglod::hook_old_turf() ? 0.0f : veglod::kTurfThin.band,
              veglod::hook_old_turf() ? 0.5f : veglod::kTurfThin.fade0, veglod::hook_old_turf() ? 1.0f : veglod::kTurfThin.fade1, ScatterSet::kTurfShape, 1,
              glm::mix(bot, top, 0.8f), top * 1.15f, glm::mix(top, straw, 0.6f) },
            // flowering meadow: only in the fields (flower_fields_), dense, seen from far - close by
            // every clump, from an eighth of the range on a growing share shrinks away and the rest
            // (a fifth) grows to keep the field closed, dissolving at the very end (veg_lod.h kMeadowThin)
            { 18, float(eng.pg_->meadow_room), veglod::kMeadowThin.range, 7.0f * std::clamp(eng.rt_.grass_density, 0.4f, 1.6f),
              12.0f, 0.0f, 0.0f, 30.0f,
              0.75f, 1.25f, veglod::kMeadowThin.grow, veglod::kMeadowThin.share, veglod::kMeadowThin.band, veglod::kMeadowThin.fade0, veglod::kMeadowThin.fade1, ScatterSet::kMeadowShape, 2,
              glm::vec3(0.16f, 0.27f, 0.05f), glm::vec3(0.26f, 0.34f, 0.07f), straw },
            // small debris (species 19..26, one per kind - tuft_place.comp "debris" picks the kind
            // by rule): to 55 m, every candidate (the rules thin it), no clustering noise, flat
            // pieces of 5 cm (so full snow covers them); the last 40 % of the range shrinks away
            { 19, float(eng.pg_->debris_room), 55.0f, 1.1f,
              12.0f, 0.0f, 0.0f, 42.0f,
              0.75f, 1.30f, 0.0f, 0.0f, 0.0f, 0.6f, 1.0f, kDebrisShape, 3,
              glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) },
            // THE SEA (tuft_place.comp "THE SEA"; for these `density` is the share of candidates kept,
            // `noise` the size of the patches (1/m)). Sea grass: meadows on sand 0.5 - 6 m down.
            { 30, float(eng.pg_->sea_room[0]), 55.0f, 1.6f,
              1.0f, 0.045f, 0.0f, 17.0f,
              0.6f, 1.15f, 0.0f, 0.0f, 0.0f, 0.6f, 1.0f, kSeaShape[0], 4,
              glm::vec3(0.045f, 0.12f, 0.035f), glm::vec3(0.10f, 0.17f, 0.05f), glm::vec3(0.22f, 0.18f, 0.08f) },
            // kelp: on rock (the rock formations' tops, steep bed, stony patches) 1.5 - 16 m down
            { 31, float(eng.pg_->sea_room[1]), 85.0f, 0.2f,
              1.0f, 0.03f, 0.0f, 60.0f,
              0.8f, 1.2f, 0.0f, 0.0f, 0.0f, 0.6f, 1.0f, kSeaShape[1], 5,
              glm::vec3(0.055f, 0.045f, 0.018f), glm::vec3(0.085f, 0.068f, 0.026f), glm::vec3(0.11f, 0.09f, 0.035f) },
            // fish shoals: in water over 1.4 m deep (the sea, the river, the lakes)
            { 32, float(eng.pg_->sea_room[2]), 60.0f, 0.02f,
              0.008f, 0.0f, 0.0f, 90.0f,
              0.8f, 1.2f, 0.0f, 0.0f, 0.0f, 0.75f, 1.0f, kSeaShape[2], 6,
              glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) },
            // gulls: circling over the beach and the shallows
            { 33, float(eng.pg_->sea_room[3]), 240.0f, 0.0005f,
              0.06f, 0.0f, 0.0f, 90.0f,
              0.9f, 1.1f, 0.0f, 0.0f, 0.0f, 0.9f, 1.0f, kSeaShape[3], 7,
              glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) },
            // kelp rafts: torn-off weed afloat beyond the surf
            { 34, float(eng.pg_->sea_room[4]), 120.0f, 0.01f,
              0.012f, 0.0f, 0.0f, 90.0f,
              0.8f, 1.4f, 0.0f, 0.0f, 0.0f, 0.75f, 1.0f, kSeaShape[4], 8,
              glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) },
            // THE FAR TURF shares the near turf's mesh lists. P_OBJ.z carries its density
            // multiplier for the combined footprint correction after the pixel cut.
            { 17, float(eng.pg_->turf_room), veglod::far_turf_range(eng.rt_.grass_raymarch_distance, veglod::hook_far_turf()),
              9.0f * std::clamp(eng.rt_.grass_density, 0.4f, 1.6f) * veglod::far_turf_candidates(),
              12.0f, 0.0f, veglod::kFarTurfDensity, 38.0f,
              0.65f, 1.05f, 0.0f, 1.0f, veglod::kFarTurfBand, 1.0f, 1.0f, ScatterSet::kTurfShape, 1,
              glm::mix(bot, top, 0.8f), top * 1.15f, glm::mix(top, straw, 0.6f) },
            // THE HEATH (2026-12-06; shaders/heath_region.glsl, engine/heath.h): three kinds that grow only in its drifts,
            // thinned with distance as the meadow is (close by every clump, from an eighth of the range a growing share
            // shrinks away and the fifth that stays grows; the ground under them has their colour by 75 m). Colours: each
            // clump's own, tuft_place.comp.
            //   plume grass: GROUPS some 8 m across over a third of the heath (the clustering noise; second pass: they were
            //   sweeps of 20 m, thinly set), 0.8 - 1.5 m high - clearly over the cushions -, out into the fringe of a drift
            { ScatterSet::kPlumeSpecies, float(eng.pg_->plume_room), heath::kPlumeRange, 2.2f * gdens,
              12.0f, 0.24f, -0.03f, 36.0f,      // (-0.16 until 2026-12-24, a third of the heath; the owner: "i want to see more of it" - near a half)
              0.72f, 1.25f, 0.0f, 0.20f, 0.10f, 0.12f, 0.50f, ScatterSet::kPlumeShape, 2,
              glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f), 1 },
            //   heather: cushions that close up into the drift's body
            //   (second pass: a cushion is 16 sprays cut out of cards, 0.35 - 0.6 m high and up to 0.9 m across - fewer of them close the ground)
            { ScatterSet::kHeatherSpecies, float(eng.pg_->heather_room), heath::kHeatherRange, 2.6f * gdens,
              12.0f, 0.0f, 0.0f, 36.0f,
              0.90f, 1.50f, 0.0f, 0.20f, 0.10f, 0.12f, 0.50f, ScatterSet::kHeatherShape, 2,
              glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f), 2 },
            //   rusty tussocks: the long tuft's mesh in rust and straw, sparse, at the drifts' edges
            { 15, eng.pg_->plume_room ? float(eng.pg_->tuft_room) : 0.0f, heath::kTussockRange, 0.50f * gdens,
              12.0f, 0.0f, 0.0f, 36.0f,
              0.60f, 1.05f, 0.0f, 0.20f, 0.10f, 0.12f, 0.50f, ScatterSet::kTuftShape, 2,
              glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f), 3 },
            // Stone placement uses ranked candidates in six size bands (scarpet::Schedule).
            { scarpet::kSpecies0, float(eng.pg_->carpet_room), scarpet::kRange, scarpet::kCandidates,
              1.0f, 0.0f, 0.0f, 62.0f,
              scarpet::kSizeMin, scarpet::kSizeMax, scarpet::kLod0Px, 1.0f, 0.0f, 1.0f, 1.0f, kStoneShape, 9,
              glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) },
            // THE WILD FLORA (2026-12-13; tuft_place.comp flora_place, shaders/flora_community.glsl): the plant communities
            // over the procedural world - every candidate picks its community, whether it grows and its species by rule;
            // thinned with distance as the meadow is (close by every plant, from a fifth of the range a growing share
            // shrinks away and the quarter that stays grows). Species, colours and sizes: the rule's slots.
            // (in a film scene twice as far: its lenses are longer than the player's eye, and plants came up as a drone neared them)
            { 0, float(eng.pg_->flora_room), flora::kRange * (director::the().room.most > 1.0f ? 2.0f : 1.0f), flora::kCandidates * gdens,
              1.0f, 0.0f, 0.0f, 42.0f,
              1.0f, 1.0f, 0.0f, 0.25f, 0.10f, 0.20f, 0.85f, kFloraShape, 10,
              glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) },
            // THE REEF (2026-12-25; tuft_place.comp reef_place - every candidate picks its species there). What grows on the
            // bed; what swims (`density`: the share of candidates kept, 12 animals or groups on 1000 m2 before the rules);
            // giant kelp in forests.
            { ScatterSet::kReef + 1, float(eng.pg_->reef_room[1]), 46.0f, 2.6f,
              1.0f, 0.0f, 0.0f, 60.0f,
              1.0f, 1.0f, 0.0f, 0.15f, 0.0f, 0.6f, 1.0f, kReefShape[0], 11,
              glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) },
            { ScatterSet::kReef + 8, float(eng.pg_->reef_room[8]), 60.0f, 0.20f,
              0.06f, 0.0f, 0.0f, 90.0f,
              1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.8f, 1.0f, kReefShape[1], 12,
              glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) },
            { ScatterSet::kReef, float(eng.pg_->reef_room[0]), 80.0f, 0.26f,
              1.0f, 0.0f, 0.0f, 60.0f,
              1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.8f, 1.0f, kReefShape[2], 13,
              glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) },
            // THE LITTER CLOSE BY (2026-12-30; the small debris' own rule and lists, `cluster` 1 = under trees only): leaves, twigs
            // and cones where they can be seen for what they are, the last half of the range shrinking away.
            { 19, float(eng.pg_->debris_room), 17.0f, 4.6f,
              12.0f, 0.0f, 1.0f, 42.0f,
              0.60f, 1.20f, 0.0f, 0.0f, 0.0f, 0.5f, 1.0f, kDebrisShape, 3,
              glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) },
        };
        const int kFlora = 14;
        const bool heath_on = eng.pg_->heather_room > 0;
        // The sea grid round the camera (tuft_place.comp sea_at): nodes kept in a toroidal cache, a
        // node worked out only when it first comes into the window (each costs the CPU's continent
        // field: a frame's whole grid at once would be ~a millisecond).
        const int SB = ScatterSet::kPlantSpecies + kGrassKinds * kGrassParams;
        // Only this job owns the hard-ground rows. The frame thread fills
        // sea, crater, flora and vehicle rows until the buffer upload.
        jobs::FrameJobs hard;
        const bool at_home = globe::current().home;
        jobs::run(hard.group, [&, at_home] {
            CPU_SCOPE("+pl-hard");
            const glm::vec2 e2(fv.eye_pos.x, fv.eye_pos.z);
            constexpr float kReach = scarpet::kBlockRange + 2.0f;
            std::vector<std::pair<float, glm::vec4>> rects;
            auto rect = [&](float x0, float z0, float x1, float z1, float m) {
                const glm::vec2 q = glm::clamp(e2, glm::vec2(x0, z0), glm::vec2(x1, z1));
                const float d = glm::distance(q, e2);
                if (d < kReach) rects.push_back({ d, glm::vec4(x0 - m, z0 - m, x1 + m, z1 + m) });
            };
            // (in any chart: away from home these lists hold the places round the eye, in the chart's coordinates - pkg_lists_sync)
            {
                for (const glm::vec4& c : eng.home_grass_cuts_) rect(c.x, c.y, c.z, c.w, 0.0f);
                for (const DrivePad& p : eng.drive_pads_) rect(std::min(p.x0, p.x1), std::min(p.z0, p.z1), std::max(p.x0, p.x1), std::max(p.z0, p.z1), 0.3f);
                for (const Shelter& r : eng.shelters_) rect(std::min(r.lo.x, r.hi.x), std::min(r.lo.y, r.hi.y), std::max(r.lo.x, r.hi.x), std::max(r.lo.y, r.hi.y), 0.1f);
            }
            std::sort(rects.begin(), rects.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            const int nr = std::min(int(rects.size()), kHardRects);
            const int H0 = SB + kSeaRows + kCraterRows + kCarRows;
            for (int i = 0; i < nr; ++i) spec[H0 + 1 + i] = rects[size_t(i)].second;
            struct GroundStrip { float distance; glm::vec4 ends; float half, road, height; };
            std::vector<GroundStrip> caps;
            const globe::Ring& rg = globe::ring_now();
            if ((at_home || rg.on) && highway::ready()) {
                // (the lines are kept in home's coordinates: from another chart the eye goes there, and what lies near comes back)
                const glm::vec2 eh = at_home ? e2 : glm::vec2(rg.to_home(glm::dvec2(e2)));
                const glm::dmat2 back = at_home ? glm::dmat2(1.0) : glm::inverse(rg.J);
                const auto here = [&](const glm::vec2& p) { return at_home ? p : glm::vec2(rg.wp0 + back * (glm::dvec2(p) - rg.h0)); };
                std::vector<int> lines;
                for (int li = 0; li < highway::line_count(); ++li) lines.push_back(li);
                { int loop = -1, access = -1; highway::track_lines(loop, access); for (int li : { loop, access, highway::track_pit_line() }) if (li >= 0) lines.push_back(li); }
                for (int li : lines) {
                    const std::vector<glm::vec3>& P = highway::line_points(li);
                    const float k = highway::line_width(li);
                    for (size_t i = 0; i + 1 < P.size(); ++i) {
                        glm::vec2 a(P[i].x, P[i].z), b(P[i + 1].x, P[i + 1].z);
                        const glm::vec2 ab = b - a;
                        const float t = glm::clamp(glm::dot(eh - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
                        const float dc = glm::distance(a + ab * t, eh);
                        if (dc > kReach + 10.0f * k) continue;      // (the verge's edge is under 9.5 x the width class: the noise only for the near ones)
                        a = here(a); b = here(b);
                        const glm::vec2 m = 0.5f * (a + b);
                        const float half = (road_surface::verge_edge(m.x, m.y) + 0.3f) * k;
                        const float d = dc - half;
                        if (d >= kReach) continue;
                        // Zero marks a deck or racetrack. Negative widths are unpaved.
                        const bool dirt = k == highway::kDirtK || k == highway::kCutK;
                        const float road = li < highway::line_count() ? (dirt ? -k : k) : 0.f;
                        caps.push_back({d, glm::vec4(a,b), half, road, (P[i].y + P[i+1].y)*0.5f});
                    }
                }
            }
            // The grass bake already clears deck footprints, but loose rocks
            // use their own list. Include wide ground strips such as the
            // circuit's gravel beds without clearing a rectangle across a bend.
            {
                std::vector<cover::Strip> decks;
                (at_home ? cover::home() : cover::carried()).gather(e2-kReach,e2+kReach,decks);
                for (const auto& deck:decks) {
                    if (deck.half<3.f) continue;
                    // The shader rounds the ends of the deck to a capsule.
                    const glm::vec2 ab = deck.b - deck.a;
                    const float t = std::clamp(glm::dot(e2-deck.a, ab) / std::max(glm::dot(ab,ab), 1e-6f), 0.0f, 1.0f);
                    const float d = glm::distance(e2, deck.a + ab*t) - deck.half;
                    if (d<kReach) caps.push_back({d,glm::vec4(deck.a,deck.b),deck.half,0.f,0.f});
                }
            }
            const int nc = std::min(int(caps.size()), kHardCaps);
            std::partial_sort(caps.begin(),caps.begin()+nc,caps.end(),[](const auto& a,const auto& b){return a.distance<b.distance;});
            for (int i = 0; i < nc; ++i) {
                const auto& strip = caps[size_t(i)];
                spec[H0 + 1 + kHardRects + 2 * i]     = strip.ends;
                spec[H0 + 1 + kHardRects + 2 * i + 1] = glm::vec4(strip.half, strip.distance, strip.road, strip.height);
            }
            // Use spare rectangle slots for low stone. No road-verge padding on a slab.
            // Streaming order is unrelated to distance. Reuse the rectangle scratch space.
            rects.clear();
            if (at_home && nr<kHardRects) for (const auto& b : eng.obj_cols_) {
                if (b.max.y-b.min.y>.70f || b.min.x>e2.x+55 || b.max.x<e2.x-55 ||
                    b.min.z>e2.y+55 || b.max.z<e2.y-55) continue;
                rect(b.min.x,b.min.z,b.max.x,b.max.z,.045f);
            }
            const int stones=std::min({int(rects.size()),kHardRects-nr,12});
            std::partial_sort(rects.begin(),rects.begin()+stones,rects.end(),
                [](const auto& a,const auto& b){return a.first<b.first;});
            for (int j=0;j<stones;++j) spec[H0+1+nr+j]=rects[j].second;
            spec[H0] = glm::vec4(float(nr), float(nc), float(stones), float(1+kHardRects));
        });
        const float tide = water_tide();
        // The two grids below keep what they worked out by its coordinates: those are another place in another chart.
        if (static uint32_t in = 0; in != globe::chart_serial()) { in = globe::chart_serial(); eng.pg_->sea_cache.clear(); eng.pg_->flora_cache.clear(); }
        const glm::vec2 sea_org = glm::vec2(std::floor(fv.eye_pos.x / kSeaStep) - float(kSeaN / 2 - 1), std::floor(fv.eye_pos.z / kSeaStep) - float(kSeaN / 2 - 1)) * kSeaStep;
        eng.pg_->sea_near = false;
        if (place) {
            CPU_SCOPE("+pl-sea");
            if (eng.pg_->sea_cache.size() != 32u * 32u) eng.pg_->sea_cache.assign(32u * 32u, glm::vec4(1e9f, 1e9f, 0.0f, 0.0f));
            int fresh = 0;
            for (int j = 0; j < kSeaN; ++j)
                for (int i = 0; i < kSeaN; ++i) {
                    const float x = sea_org.x + float(i) * kSeaStep, z = sea_org.y + float(j) * kSeaStep;
                    const int ix = int(std::floor(x / kSeaStep + 0.5f)), iz = int(std::floor(z / kSeaStep + 0.5f));
                    glm::vec4& C = eng.pg_->sea_cache[size_t(((iz % 32) + 32) % 32) * 32u + size_t(((ix % 32) + 32) % 32)];
                    if (C.x != x || C.y != z) {
                        const float sk = water_sea_weight(x, z);
                        C = glm::vec4(x, z, sk, water_level_off(x, z) - sk * tide);      // (the tide added back each frame)
                        ++fresh;
                    }
                    const int n = j * kSeaN + i;
                    spec[SB + 1 + n / 2][(n & 1) * 2 + 0] = C.z;
                    spec[SB + 1 + n / 2][(n & 1) * 2 + 1] = C.w + C.z * tide;
                    eng.pg_->sea_near |= C.z > 0.3f;
                }
            spec[SB] = glm::vec4(sea_org, kSeaStep, float(kSeaN));
            static const bool log_sea = std::getenv("VIBE_LOG_SEA_LIFE") != nullptr;
            if (log_sea && (eng.frame_number_ % 120) == 0)
                log::infof("[sea] grid at (%.0f, %.0f): sea near %d, %d new nodes, tide %.2f m", sea_org.x, sea_org.y, eng.pg_->sea_near ? 1 : 0, fresh, tide);
        }
        // (the craters near the eye - the scene's list, security_world.cpp craters_frame: the 16 nearest within 330 m)
        int n_craters = 0;
        {
            std::vector<std::pair<float, glm::vec4>> near_c;
            for (const glm::vec4& c : eng.craters_) {
                const float d = glm::distance(glm::vec2(c.x, c.z), glm::vec2(fv.eye_pos.x, fv.eye_pos.z));
                if (d < 330.0f + 2.0f * c.w) near_c.push_back({ d, c });
            }
            std::sort(near_c.begin(), near_c.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (const auto& c : near_c) { if (n_craters >= kCraterRows) break; spec[SB + kSeaRows + n_craters++] = glm::vec4(c.second.x, c.second.z, c.second.w, 0.0f); }
        }
        // THE FLORA GRID (2026-12-13; flora_community.glsl fl_grid): the forest's density and the distance to a river round
        // the camera - the same world_forest the streamed trees stand by, so the woodland floor's plants are under the trees -
        // kGridN x kGridN nodes kGridStep apart after the hard ground's rows, two a vec4. A node is worked out once, when it
        // first comes into the window (at most kGridFreshMax a frame; one not yet worked out reads as open, far from a river).
        // Its start in `par` goes in the species table's first row (.w - plant_cull.comp reads only .xyz).
        const int FG = SB + kSeaRows + kCraterRows + kCarRows + kHardRows;
        if (place && eng.pg_->flora_room > 0) {
            CPU_SCOPE("+pl-flora");
            constexpr int N = flora::kGridN;
            constexpr float st = flora::kGridStep;
            if (eng.pg_->flora_cache.size() != 64u * 64u) eng.pg_->flora_cache.assign(64u * 64u, glm::vec4(1e9f, 1e9f, 0.0f, 1e4f));
            const glm::vec2 org = glm::vec2(std::floor(fv.eye_pos.x / st) - float(N / 2 - 1), std::floor(fv.eye_pos.z / st) - float(N / 2 - 1)) * st;
            const float wl = eng.rt_.water_level;
            int fresh = 0;
            const bool land_known = eng.sys<TerrainDataSys>().land_map_here();      // (a node is worked out once: with the lie of the land - terrain/land_map.cpp)
            for (int j = 0; j < N; ++j)
                for (int i = 0; i < N; ++i) {
                    const float x = org.x + float(i) * st, z = org.y + float(j) * st;
                    const int ix = int(std::floor(x / st + 0.5f)), iz = int(std::floor(z / st + 0.5f));
                    glm::vec4& C = eng.pg_->flora_cache[size_t(((iz % 64) + 64) % 64) * 64u + size_t(((ix % 64) + 64) % 64)];
                    if ((C.x != x || C.y != z) && fresh < flora::kGridFreshMax && land_known) {
                        const float h = world_ground_height(x, z, wl, 8);
                        const float hx = world_ground_height(x + 4.0f, z, wl, 8), hz = world_ground_height(x, z + 4.0f, wl, 8);
                        const float ny = 1.0f / std::sqrt(1.0f + ((hx - h) * (hx - h) + (hz - h) * (hz - h)) / 16.0f);
                        const float lie = h < wl + volcano::snags::top_altitude && volcano::sample(x, z).weight > 0.02f ? 0.0f : eng.sys<TerrainDataSys>().land_lie(x, z);
                        float shelter=h>wl+1.f ? world_forest(x,z,h-land_lie::lift(h-wl,lie),ny,wl)*land_lie::woods(lie) : 0.f;
                        if (h>wl+64.f && h<wl+volcano::woodland::treeline && shelter<.43f) {
                            // Herbs and grass also grow under low scrub. The
                            // metre grid cuts out the road and bare lava.
                            const float scrub=volcano::woodland::scrub(x,z,h-wl,ny,volcano::sample(x,z));
                            shelter=std::max(shelter,1.35f*scrub);
                        }
                        C = glm::vec4(x, z, std::clamp(shelter,0.f,1.f) + 2.0f * std::round(127.5f * (lie + 1.0f)) + 512.0f * std::round(31.0f * eng.sys<TerrainDataSys>().land_loose(x, z)), std::min(world_river_distance(x, z), 1e4f));
                        ++fresh;
                    }
                    const bool ok = C.x == x && C.y == z;
                    const int n = j * N + i;
                    spec[FG + 1 + n / 2][(n & 1) * 2 + 0] = ok ? C.z : 254.0f;      // (2 x 127: open ground, neither hollow nor crest)
                    spec[FG + 1 + n / 2][(n & 1) * 2 + 1] = ok ? C.w : 1e4f;
                }
            spec[FG] = glm::vec4(org, st, float(N));
            spec[0].w = float(FG);
            // (and the season for the far turf's flower colours, tuft_place.comp THE WILD FLORA FROM AFAR: .w of rows 1, 2 - autumn, winter)
            const float ssum = std::max(eng.season_w_[0] + eng.season_w_[1] + eng.season_w_[2] + eng.season_w_[3], 1e-3f);
            spec[1].w = eng.season_w_[2] / ssum;
            spec[2].w = eng.season_w_[3] / ssum;
        }
        // VIBE_NO_BRUNA_LITTER=1: Mount Bruna without its loose stones and high plants, to compare
        static const bool no_litter = std::getenv("VIBE_NO_BRUNA_LITTER") != nullptr;
        spec[4].w = eng.pg_->bruna_bound && !no_litter && at_home ? 1.0f : 0.0f;
        static_assert(ScatterSet::kPlantSpecies > 6);
        spec[6].w = float(sizeof(PlantTable) / sizeof(glm::vec4) - size_t(heath::kPlaceRows));
        std::copy(heath::place_rows().begin(), heath::place_rows().end(), &spec[sizeof(PlantTable) / sizeof(glm::vec4) - size_t(heath::kPlaceRows)]);
        spec[5].w = at_home ? 1.0f : 0.0f;      // (tuft_place.comp: the walking trails are home's)
        // THE BANK ROWS (2026-12-14; engine/river_bank.h, river_bank.glsl rb_at): the stream's segments within rbank::kReach of
        // the eye, nearest first - the grass gives way and the stone carpet lays river stones along their banks.
        {
            const int BR = FG + flora::kGridRows;
            int nb = 0;
            static const bool bank_off = std::getenv("VIBE_NO_STONY_BANKS") != nullptr;      // VIBE_NO_STONY_BANKS=1: no stony band along the streams (grass to the water, as before 2026-12-14)
            const wc::Course& st = wc::stream(eng.rt_.water_level);
            if (place && !bank_off && st.ok && globe::current().home && st.pts.size() >= 2) {
                const glm::vec2 eye(fv.eye_pos.x, fv.eye_pos.z);
                std::vector<std::pair<float, int>> near_s;
                for (int k = 0; k + 1 < int(st.pts.size()); ++k) {
                    if (!wc::joined(st, k)) continue;
                    const glm::vec2 a(st.pts[size_t(k)]), b(st.pts[size_t(k + 1)]);
                    const glm::vec2 ab = b - a;
                    const float t = std::clamp(glm::dot(eye - a, ab) / std::max(glm::dot(ab, ab), 1e-4f), 0.0f, 1.0f);
                    const float d = glm::distance(eye, a + t * ab);
                    if (d < rbank::kReach + std::abs(st.pts[size_t(k)].w)) near_s.push_back({ d, k });
                }
                std::sort(near_s.begin(), near_s.end());
                for (const auto& ns : near_s) {
                    if (nb >= rbank::kSegs) break;
                    const int k = ns.second;
                    const glm::vec4 A = st.pts[size_t(k)], Bp = st.pts[size_t(k + 1)];
                    const wc::Run R = wc::run_of(st, k);
                    // the turn at this segment: the change of direction from the one before to the one after, a metre
                    auto dir = [&](int j) { return glm::normalize(glm::vec2(st.pts[size_t(j + 1)]) - glm::vec2(st.pts[size_t(j)]) + glm::vec2(1e-6f)); };
                    const int k0 = std::max(k - 1, R.first), k1 = std::min(k + 1, R.last - 1);
                    const glm::vec2 d0 = dir(k0), d1 = dir(k1);
                    const float span = std::max(0.5f * glm::distance(glm::vec2(st.pts[size_t(k0)]), glm::vec2(st.pts[size_t(k1 + 1)])), 2.0f);
                    const float turn = std::atan2(d0.x * d1.y - d0.y * d1.x, glm::dot(d0, d1)) / span;
                    const float L = std::max(glm::distance(glm::vec2(A), glm::vec2(Bp)), 0.1f);
                    const float f = R.last > R.first ? (float(k) + 0.5f - float(R.first)) / float(R.last - R.first) : 0.5f;
                    const float depth = R.depth0 + (R.depth1 - R.depth0) * f;
                    const float speed = rbank::speed_of(std::max(A.z - Bp.z, 0.0f) / L);
                    spec[BR + 1 + 3 * nb]     = glm::vec4(A.x, A.y, Bp.x, Bp.y);
                    spec[BR + 2 + 3 * nb]     = glm::vec4(A.z, Bp.z, 0.5f * (std::abs(A.w) + std::abs(Bp.w)), depth);
                    spec[BR + 3 + 3 * nb]     = glm::vec4(turn, speed, (R.big() ? 1.0f : 0.0f) + (R.pools.y > 0.0f && float(k - R.first) >= R.pools.x && float(k - R.first) < R.pools.y ? 2.0f : 0.0f) + 0.5f * wc::shape_of(R, float(k), std::abs(A.w), A.z - st.pts[size_t(R.last)].z).y,
                                                              wc::shape_of(R, float(k + 1), std::abs(Bp.w), Bp.z - st.pts[size_t(R.last)].z).y);      // (z: 1 a river, + half of how much of a gravel flat it is at a; w: that at b; 2 more: pools and ledges, no gravel)
                    ++nb;
                }
            }
            const int GV = BR + kBankRows;      // (the heath's rows are the table's last)
            int ng = 0;
            glm::vec4 box(1e9f, 1e9f, -1e9f, -1e9f);
            for (const wc::Run& R : st.runs)      // (one line of points: one river's pools)
                for (int k = R.first + int(R.pools.x), from = ng; from == 0 && place && st.ok && globe::current().home && R.pools.y > R.pools.x && k <= (std::min)(R.first + int(R.pools.y), R.last) && ng < kGreenPts; ++k, ++ng) {
                    const glm::vec2 p(st.pts[size_t(k)]);
                    glm::vec4& row = spec[GV + 1 + ng / 2];
                    if (ng & 1) { row.z = p.x; row.w = p.y; } else row = glm::vec4(p, p);
                    box = glm::vec4((glm::min)(glm::vec2(box), p - 95.0f), (glm::max)(glm::vec2(box.z, box.w), p + 95.0f));      // (descriptors.cpp stream_green, the same)
                }
            spec[GV] = box;
            spec[BR] = glm::vec4(float(nb), ng > 1 ? float(GV) : 0.0f, float(ng), 0.0f);
            spec[3].w = nb > 0 || ng > 1 ? float(BR) : 0.0f;
        }
        // (the cars near the eye: kCarRows above - the players' and parked cars, and the traffic's that have a model)
        {
            std::vector<std::pair<float, const JeepState*>> near_cars;
            auto consider = [&](const JeepState* c) {
                if (!c || !c->posed || c->boxes.empty()) return;
                const glm::mat4& B = c->st.body;
                if (B[1].y < 0.5f) return;                     // (on its side or its roof: its boxes do not stand on the ground)
                const float d = glm::distance(glm::vec2(B[3].x, B[3].z), glm::vec2(fv.eye_pos.x, fv.eye_pos.z));
                if (d < 300.0f) near_cars.push_back({ d, c });
            };
            for (const JeepState* c : eng.jeep_all_) consider(c);
            for (const NpcCar& nc : eng.npc_cars_) if (nc.agent >= 0 && std::find(eng.jeep_all_.begin(), eng.jeep_all_.end(), nc.car) == eng.jeep_all_.end()) consider(nc.car);
            std::sort(near_cars.begin(), near_cars.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            int n_cars = 0;
            for (const auto& nc : near_cars) {
                if (n_cars >= kCarRows / 2) break;
                const JeepState& c = *nc.second;
                glm::vec3 lo(1e9f), hi(-1e9f);
                for (const auto& b : c.boxes) { lo = glm::min(lo, b.center - b.half_extents); hi = glm::max(hi, b.center + b.half_extents); }
                const glm::mat4& B = c.st.body;
                const glm::vec3 mid = glm::vec3(B * glm::vec4(0.5f * (lo + hi), 1.0f));
                glm::vec2 fw(-B[2].x, -B[2].z);
                const float fl = glm::length(fw);
                if (fl < 1e-3f) continue;
                fw /= fl;
                const float half_h = 0.5f * (hi.y - lo.y) * B[1].y;
                spec[SB + kSeaRows + kCraterRows + 2 * n_cars]     = glm::vec4(mid.x, mid.z, fw.x, fw.y);
                spec[SB + kSeaRows + kCraterRows + 2 * n_cars + 1] = glm::vec4(0.5f * (hi.x - lo.x) + 0.15f, 0.5f * (hi.z - lo.z) + 0.15f, mid.y - half_h - 0.6f, mid.y + half_h);
                ++n_cars;
            }
        }
        const float heath_distance = place && heath_on && at_home ? heath::dispatch_distance(fv.eye_pos.x, fv.eye_pos.z) : 1e9f;
        // FROM HIGH UP (2026-12-30): a kind is not placed at all when the eye is further over the highest land near it than that kind's range (the
        // shader drops every clump past it, by the distance in space) - 0.5 ms of each frame of a flight, all of it thrown away.
        // 30 m for what stands on a slab over the land. VIBE_NO_HIGH_SKIP=1: placed as before
        static const bool no_high_skip = std::getenv("VIBE_NO_HIGH_SKIP") != nullptr;
        const bool heights_known = !no_high_skip && fv.eye_pos.y > 260.0f && eng.tp_ && eng.rt_.terrain_height_cache && eng.rt_.terrain_extended && eng.sys<GroundSys>().terrain_patches_active();
        const auto out_of_sight = [&](float range) {
            return heights_known && fv.eye_pos.y > range + 30.0f + std::max(eng.tp_->heights.top(eng.tp_->height_origin, { fv.eye_pos.x, fv.eye_pos.z }, range), eng.rt_.water_level);
        };
        {   // (and the plants set by hand)
            float most = 0.0f;
            for (int sp = 0; sp < ScatterSet::kPlantSpecies; ++sp) if (eng.scatter_.plant_count[sp] > 0) most = std::max(most, eng.plant_max_d(sp));
            if (eng.pg_->rock_count[0] + eng.pg_->rock_count[1] + eng.pg_->rock_count[2] > 0) most = std::max(most, eng.plant_max_d(ScatterSet::kRockPlants));
            high = out_of_sight(most);
        }
        for (int k = 0; k < kGrassKinds; ++k) {
            const Kind& K = kinds[k];
            if (!place || K.room <= 0.0f) continue;
            if (out_of_sight(k == kStoneKind ? std::max(scarpet::kBlockRange, K.range) : K.range)) continue;
            if (k == kFarTurf && (K.range <= 0.0f || veglod::hook_old_turf())) continue;      // (the far turf: not at a low grass distance, nor with the old turf)
            if (K.lawn == 3 && !eng.rt_.ground_debris) continue;        // (the debris: ground_fx's switch)
            if (K.lawn == 9 && !eng.rt_.ground_debris) continue;        // (the stone carpet: the ground detail's switch too)
            if (K.lawn >= 4 && K.lawn != 6 && K.lawn != 9 && K.lawn != 10 && !eng.pg_->sea_near) continue;      // (the sea's: none away from the sea - the fish swim in any deep water)
            if (K.heath) {
                if (heath_distance > K.range) continue;
            } else
            if (K.lawn == 2) {          // (a kind of the fields: not dispatched at all away from them)
                if (!at_home) continue;
                bool near_field = !eng.flower_fields_.empty() && shoreside_meadow::coast_near(
                    shoreside_meadow::coast_local({fv.eye_pos.x, fv.eye_pos.z}), K.range);
                for (const glm::vec4& F : eng.flower_fields_) near_field |= glm::distance(glm::vec2(fv.eye_pos.x, fv.eye_pos.z), glm::vec2(F.x, F.y)) < F.z + K.range;
                if (!near_field) continue;
            }
            glm::vec4* P = &spec[ScatterSet::kPlantSpecies + k * kGrassParams];
            if (k == kStoneKind) {
                placement_threads[k] = stone_schedule.threads;
                placement_rows[k] = 1;
                P[0] = glm::vec4(scarpet::kCell, std::floor(fv.eye_pos.x / scarpet::kCell),
                                 std::floor(fv.eye_pos.z / scarpet::kCell), float(stone_schedule.threads));
            } else {
                const float cs = std::max(K.range / 3.0f, 4.0f);
                const auto points = uint32_t(std::clamp(K.candidates * 4.0f * cs * cs / 5.0f, 64.0f, k == kFarTurf ? 80000.0f : 40000.0f));
                const float range = std::min(K.range, k == kFarTurf ? 3.f * cs : std::min(600.f, 3.f * cs));
                placement_rows[k] = grass_lod::visible_cells(P + 17, fv.eye_pos, fv.frustum.planes[0],
                    fv.frustum.planes[1], cs, range, 2.5f * std::max(K.size1, 1.f), K.lawn < 4, k * 977u);
                placement_threads[k] = points * 5u;
                P[0] = glm::vec4(cs, eng.pg_->near_middle.x, eng.pg_->near_middle.y, float(points));      // (.yz: where the near ground's gliding window has its middle)
            }
            P[1] = glm::vec4(K.fade0 * K.range, K.fade1 * K.range, K.share, float(k) * 977.0f);
            P[2] = glm::vec4(K.density, K.noise, K.cluster, K.slope);
            // VIBE_TEST_FISH=<share>: keep that share of the fish shoals' candidates (default 0.008) - shoals
            // all round a test camera in the water
            if (K.lawn == 6) { static const char* tf = std::getenv("VIBE_TEST_FISH"); if (tf) P[2].x = std::clamp(float(std::atof(tf)), 0.0f, 1.0f); }
            // VIBE_TEST_KELP=1: kelp on any bed of its depth (not only rock) - a kelp forest to look at
            if (K.lawn == 5 || K.lawn == 13) { static const bool tk = std::getenv("VIBE_TEST_KELP") != nullptr; if (tk) P[2].z = 1.0f; }
            if (K.lawn == 9) { static const bool ts = std::getenv("VIBE_TEST_STONE_CARPET") && std::atoi(std::getenv("VIBE_TEST_STONE_CARPET")) != 3; if (ts) P[2].z = 1.0f; }
            if (K.lawn == 9) { static const bool r1 = std::getenv("VIBE_STONE_CARPET_R1") != nullptr; if (r1) P[2].y = 1.0f; }      // VIBE_STONE_CARPET_R1=1: the stones' height as round 1 laid them (the 1 m samples' line, the whole close relief, the hummocks) and without round 3's hard ground - the floating pebbles, to compare      // VIBE_TEST_STONE_CARPET=1: the stone carpet on any ground (not roads, water) - its placement without the ground's material rule
            P[3] = glm::vec4(K.size0, K.size1, K.grow, 1.0f);
            if (K.lawn == 9) P[3] = glm::vec4(K.size0, K.size1, scarpet::kLod0Px, scarpet::kLod1Px);      // (the stone carpet: the levels' pixel limits)
            P[4] = glm::vec4(eng.scatter_.tuft_cap_ext, float(K.species), K.room, float(K.lawn));
            P[5] = glm::vec4(K.shape[0], 2.0f * K.shape[2] + 0.5f * K.shape[0], K.range, K.band);
            P[6] = glm::vec4(K.c0, 0.0f); P[7] = glm::vec4(K.c1, 0.0f); P[8] = glm::vec4(K.c2, 0.0f);
            // The same switch controls the openings in the grass below the canopy.
            if (K.lawn<=1 && !K.heath && eng.rt_.ground_debris) P[6].w = 1.f;
            // (the turf gets the fields too - it is left out under the meadow, tuft_place.comp "THE TURF UNDER A FLOWER
            //  FIELD" - while the meadow is drawn; not with VIBE_GRASS_OLD_TURF)
            const bool fields = at_home && ((K.lawn == 2 && !K.heath) || (K.lawn == 1 && eng.pg_->meadow_room > 0 && !veglod::hook_old_turf()));
            for (size_t i = 0; i < 4; ++i) P[9 + i] = fields && i < eng.flower_fields_.size() ? eng.flower_fields_[i] : glm::vec4(0.0f);
            if (K.lawn == 12) for (int i = 0; i < 3; ++i) { P[6 + i] = eng.pg_->puffs[i]; P[9 + i] = eng.pg_->puffs[3 + i]; }      // (a diver's bubbles)
            if (K.lawn == 3) {
                // (the debris: where litter lies - the service station and the castle car park, terrain.h)
                // As rectangles (x0, z0, x1, z1) on the paving itself - the forecourt stops short
                // of the highway's verge - and P[11] the surface each lies on (0 = the ground's
                // own height; the car park: its slab's top, which stands over the terrain).
                P[9]  = glm::vec4(kStationRect[0] + 2.0f, kStationRect[1] + 2.0f, kStationRect[2] - 4.0f, kStationRect[3] - 2.0f);
                P[10] = glm::vec4(kCastlePark[0] + 0.6f, kCastlePark[1] + 0.6f, kCastlePark[2] - 0.6f, kCastlePark[3] - 0.6f);
                float park_top = 0.0f;
                for (const DrivePad& d : eng.drive_pads_) if (std::abs(d.x0 - kCastlePark[0]) < 0.01f && std::abs(d.z0 - kCastlePark[1]) < 0.01f) park_top = d.h0;
                P[11] = glm::vec4(0.0f, park_top, 0.0f, 0.0f);
                P[12] = glm::vec4(0.0f);
                // The service station's paving (2026-11-27, "outside the fuel station much debris is
                // floating a bit in the air"): the forecourt and the walk along the shops are mesh
                // slabs (gasstation.col pad lines -> drive_pads_) at their own heights, and the
                // ground's height under them (what the debris stood on) is now over, now under
                // them by centimetres - floating grit, or litter hidden under the asphalt. On them
                // now: litter only, on the slab's top. (P_COL1 / P_COL2: the debris' colours are
                // its own - tuft_place.comp - so these carry this instead.) P[7] = (x where the
                // eastern slab begins, its top, the western slab's top, 1), P[8] = both together.
                {
                    const DrivePad* east = nullptr; const DrivePad* west = nullptr;
                    for (const DrivePad& d : eng.drive_pads_) {
                        if (std::abs(d.h0 - d.h1) > 1e-3f) continue;                    // (a ramp)
                        if (d.x0 < kStationRect[0] - 4.0f || d.x1 > kStationRect[2] + 4.0f || d.z0 < kStationRect[1] - 4.0f || d.z1 > kStationRect[3] + 4.0f) continue;
                        if (!east || d.x0 > east->x0) east = &d;
                        if (!west || d.x0 < west->x0) west = &d;
                    }
                    static const bool old_debris = std::getenv("VIBE_DEBRIS_OLD") != nullptr;
                    if (east && !old_debris) {
                        const DrivePad& w = west ? *west : *east;
                        P[7] = glm::vec4(east->x0, east->h0, w.h0, 1.0f);
                        P[8] = glm::vec4(std::min(w.x0, east->x0), std::min(w.z0, east->z0), std::max(w.x1, east->x1), std::max(w.z1, east->z1));
                    } else {
                        P[7] = glm::vec4(0.0f); P[8] = glm::vec4(0.0f);
                    }
                }
            }
            // (the sea's kinds and the debris' strand line: where the sea grid starts in `par`, the tide)
            if (K.lawn >= 3) P[12] = glm::vec4(float(SB), tide, eng.pg_->sea_near ? 1.0f : 0.0f, std::getenv("VIBE_NO_SHORE_DETAIL") ? 0.0f : 1.0f);
            // (.z: winter's snow cover - short grass is under it; .w: autumn, how much of the leaves are down - the debris)
            P[13] = glm::vec4(K.fade0, K.fade1, glm::clamp(eng.env_->snow, 0.0f, 1.0f), eng.season_w_[2]);
            // PROJECTED-SIZE CUT (2026-12-01, tuft_place.comp P_PIX): pixels a metre covers at 1 m (of the output), and
            // the height (px) under which clumps thin out (the ones left grown to keep the cover). VIBE_GRASS_MIN_PX=<px> (0: none).
            // (third round: the meadow takes its own, larger limit - veg_lod.h hook_meadow_min_px; the ground under a field makes up for it)
            // (2026-12-05: the turf keeps 9 px - at the meadow's 12 px its kept clumps, grown by the thinning and then
            //  by the cut, stood out of the flower field as a band of green tops 30 - 60 m out: veg_lod.h GrassThin)
            const float min_px = K.lawn == 2 ? veglod::hook_meadow_min_px() : veglod::hook_grass_min_px();      // (the heath's kinds: the meadow's - the ground under them has their colour)
            P[14] = glm::vec4(0.5f * float(std::max(eng.swapchain_extent_.height, 1u)) * std::abs(fv.proj[1][1]), K.lawn == 9 ? scarpet::kMinPx : min_px, float(SB + kSeaRows), float(n_craters));
            // (tuft_place.comp P_PICK.x: 1 = the old placement and kept-share pick, in rows - veg_lod.h hook_old_pick)
            // (.w: FADE, NOT POP - clumps dissolve at the size cut and the thinning's end; VIBE_GRASS_POP=1: as before)
            // (.y THE HEATH: which of its kinds this is; .z: it is drawn and the camera is within reach of it - the turf
            //  and the long tufts then give way to it and turn russet in it, tuft_place.comp)
            const bool heath_near = heath_distance < heath::kHeathTurfRange;
            P[15] = glm::vec4(veglod::hook_old_pick() ? 1.0f : 0.0f, float(K.heath), heath_near && !K.heath && K.lawn <= 2 ? 1.0f : 0.0f, veglod::hook_grass_pop() ? 0.0f : 1.0f);
            // (tuft_place.comp P_FAR: the far turf's growth and where it dissolves in - the near turf's own dissolve band)
            P[16] = k == kFarTurf ? glm::vec4(veglod::far_turf_growth(), veglod::far_turf_fade_in0(eng.rt_.grass_raymarch_distance), veglod::far_turf_fade_in1(eng.rt_.grass_raymarch_distance), veglod::kFarTurfLimit)
                                  : glm::vec4(0.0f);
            // Only the near lawn needs the raised pitches. Its far-ring row
            // is unused. A negative z marks a pitch origin in x,y,w.
            if (k==1 && globe::current().home) {
                const auto at=places::home().origin("sports",glm::vec3(1e6f));
                if (glm::distance(at,fv.eye_pos)<145.f)
                    P[16]=glm::vec4(at.x,at.y+.016f,-1.f,at.z);
            }
            if (k == kStoneKind) {
                // Use unused colour and field rows for the six bands. Leave row 12 for sea levels.
                for (size_t j = 0; j < stone_schedule.bands.size(); ++j) {
                    const auto& b = stone_schedule.bands[j];
                    P[6+j] = glm::vec4(b.start, b.first, b.count, b.side);
                }
                P[16] = glm::vec4(kStoneDrawBase, scarpet::kDistantRoom, scarpet::kLod2Px, scarpet::kPerCell);
                // (the baked ground as ground_fx.cpp hands it to the meshes: the distance its first level is made for, the first level in use;
                //  .z the ground is displaced on the screen by the height in it)
                const float bt = eng.sys<TerrainDataSys>().terrain_bake_ready() ? eng.sys<TerrainDataSys>().terrain_bake_t0() : 0.0f, bl = std::floor(bt / 8.0f);
                P[15] = glm::vec4(bt - 8.0f * bl, bl, eng.ground_ssdm_active() ? 1.0f : 0.0f, 0.0f);      // (the grass's own row: row 12 is the sea's, sea_at)
            }
            if (k == kFlora) {
                // (THE WILD FLORA, tuft_place.comp flora_place: P_FIELD(0) the season's weights - spring, summer, autumn, winter;
                //  P_FIELD(1) .x a community forced everywhere (VIBE_TEST_FLORA=<0..6>: coast, meadow, wet, wood, hill, alpine, rare;
                //  -1 = by the rule), .y 1 = the home chart (the castle's hand-scattered square is left to scatter.cpp),
                //  .zw shared instance limits for heather and grass tufts)
                static const char* tfl = std::getenv("VIBE_TEST_FLORA");      // VIBE_TEST_FLORA=<0..6>: the wild flora's community forced everywhere (0 coast, 1 meadow, 2 wet, 3 wood, 4 hill heath, 5 alpine, 6 rare patch) - to look at one
                P[9]  = glm::vec4(eng.season_w_[0], eng.season_w_[1], eng.season_w_[2], eng.season_w_[3]);
                P[10] = glm::vec4(tfl ? float(std::clamp(std::atoi(tfl), 0, flora::kComm - 1)) : -1.0f, globe::current().home ? 1.0f : 0.0f, float(eng.pg_->heather_room), float(eng.pg_->tuft_room));
                P[11] = glm::vec4(0.0f);
                P[15].z = heath_near ? 1.0f : 0.0f;
            }
        }
        { CPU_SCOPE("+pl-hard-wait"); jobs::wait(hard.group); }
        // The uploads and reset reuse buffers from the previous frame. Order them
        // before overwriting even when the separate tree cull did not run.
        VkMemoryBarrier2 reuse{};
        reuse.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        reuse.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        reuse.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT;
        reuse.dstStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        reuse.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        VkDependencyInfo before{};
        before.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        before.memoryBarrierCount = 1;
        before.pMemoryBarriers = &reuse;
        vkCmdPipelineBarrier2(cmd, &before);
        vkCmdUpdateBuffer(cmd, eng.pg_->spec_buf, 0, sizeof(spec), spec);
    }
    rock_plants_record(cmd);      // (rock_plants.cpp: a new list of what hangs over the rock, behind them)
    // The plants themselves, when the CPU has rewritten them (a crater, the surface they stand on).
    if (eng.pg_->total > 0 && eng.pg_->inst_gen != eng.scatter_.plant_gen) {
        VkBufferCopy ic{ 0, 0, VkDeviceSize(eng.pg_->total) * sizeof(ScatterInstance) };
        vkCmdCopyBuffer(cmd, eng.scatter_.plant_buffer, eng.pg_->inst_buf, 1, &ic);
        eng.pg_->inst_gen = eng.scatter_.plant_gen;
    }
    // Counts back to zero: the command template over the command buffer (with the lists' rooms, the miss counts zero).
    VkBufferCopy cp{ 0, 0, VkDeviceSize(PL_WORDS) * sizeof(uint32_t) };
    vkCmdCopyBuffer(cmd, eng.pg_->tmpl_buf, eng.pg_->cmd_buf, 1, &cp);
    VkMemoryBarrier2 mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask  = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT | VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
    mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT;
    mb.dstStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1; dep.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &dep);

    struct { glm::vec4 planes[6]; glm::vec4 cam; glm::vec4 params; glm::mat4 prev_vp; glm::vec4 hiz; } pc{};
    for (int i = 0; i < 6; ++i) pc.planes[i] = fv.frustum.planes[i];
    const float ppr = float(eng.swapchain_extent_.height) / (2.0f * std::tan(glm::radians(80.0f) * 0.5f));
    pc.cam = glm::vec4(fv.eye_pos, ppr);
    const bool occl = !std::getenv("VIBE_NO_PLANT_OCCL");
    const uint32_t plants = eng.pg_->total + eng.pg_->rock_count[0] + eng.pg_->rock_count[1] + eng.pg_->rock_count[2];
    pc.params = glm::vec4(float(plants), float(ScatterSet::kPlantSpecies), occl ? eng.occl_mode_ : 0.0f, ScatterSet::kPlantFarLod);      // (.z the occlusion mode: occlusion_begin)
    pc.prev_vp = eng.veg_cull_prev_vp_;
    pc.hiz = glm::vec4(float(eng.veg_hiz_w_), float(eng.veg_hiz_h_), float(eng.veg_hiz_mips_), ScatterSet::kPlantFarLod2);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, eng.pg_->pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, eng.pg_->layout, 0, 1, &eng.pg_->set, 0, nullptr);
    vkCmdPushConstants(cmd, eng.pg_->layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    if (plants > 0 && !high) vkCmdDispatch(cmd, (plants + 127) / 128, 1, 1);

    static const bool log_grass = std::getenv("VIBE_LOG_GRASS") != nullptr;
    // ---- The automatic grass: placed now, into the same lists (tuft_place.comp) ----
    if (place) {
        struct { glm::vec4 planes[6]; glm::vec4 cam; glm::mat4 prev_vp; glm::vec4 misc; } tp{};
        for (int i = 0; i < 6; ++i) tp.planes[i] = fv.frustum.planes[i];
        tp.cam = glm::vec4(fv.eye_pos, occl ? eng.occl_mode_ : 0.0f);
        tp.prev_vp = eng.veg_cull_prev_vp_;
        // (first which tiles of the land can be seen at all: beside the plants' cull, done by the barrier below)
        static const bool no_tiles = std::getenv("VIBE_NO_PLANT_TILES") != nullptr;      // VIBE_NO_PLANT_TILES=1: grass and stones asked one by one whether a hill hides them, as before 2027-01-02 (to compare)
        if (eng.pg_->tuft_only[2] && !no_tiles) {
            tp.misc = glm::vec4(float(ScatterSet::kPlantSpecies), 0.0f, eng.rt_.water_level, 1.0f);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, eng.pg_->tuft_only[2]);
            vkCmdPushConstants(cmd, eng.pg_->layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(tp), &tp);
            vkCmdDispatch(cmd, (PL_TILES * PL_TILES + 127) / 128, 1, 1);
        }
        VkMemoryBarrier2 cb{};
        cb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        cb.srcStageMask = cb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        cb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        cb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        VkDependencyInfo cdep{};
        cdep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        cdep.memoryBarrierCount = 1; cdep.pMemoryBarriers = &cb;
        vkCmdPipelineBarrier2(cmd, &cdep);
        VkPipeline bound = VK_NULL_HANDLE;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, eng.pg_->layout, 0, 1, &eng.pg_->set, 0, nullptr);
        if (log_grass) eng.prof_mark(cmd, "c_plants_cull");
        for (int k = 0; k < kGrassKinds; ++k) {
            if (placement_threads[k] == 0 || placement_rows[k] == 0) continue;
            // (.y: 1 = the raymarched ground, + 2 = with the open ground's relief - its bare features, where the grass gives
            //  way: tuft_place.comp, terrain_rm_ground_relief.glsl; the same switch as descriptors.cpp's rm_perf bit 4096)
            static const bool relief_off = std::getenv("VIBE_NO_GROUND_RELIEF") != nullptr;
            const bool relief = eng.rt_.terrain_raymarch_enabled && eng.rt_.textures_enabled && !relief_off;
            // (.w: 1 = the near ground's bake may be read; 3 = and the stone carpet is drawn - the grass gives way to it)
            const bool carpet = placement_threads[kStoneKind] > 0;
            tp.misc = glm::vec4(float(ScatterSet::kPlantSpecies + k * kGrassParams), (eng.rt_.terrain_raymarch_enabled ? 1.0f : 0.0f) + (relief ? 2.0f : 0.0f), eng.rt_.water_level, carpet ? 3.0f : 1.0f);
            const VkPipeline only = k == 1 || k == kFarTurf ? eng.pg_->tuft_only[0] : k == kStoneKind ? eng.pg_->tuft_only[1] : VK_NULL_HANDLE;
            static const bool one = std::getenv("VIBE_PLACE_ONE") != nullptr;      // VIBE_PLACE_ONE=1: every kind of grass, debris and stone placed by the one large program, as before 2027-01-01 (to compare)
            const VkPipeline pipe = only && !one ? only : eng.pg_->tuft_pipeline;
            if (pipe != bound) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, bound = pipe);
            vkCmdPushConstants(cmd, eng.pg_->layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(tp), &tp);
            vkCmdDispatch(cmd, (placement_threads[k] + 127u) / 128u, placement_rows[k], 1);
            if (log_grass) eng.prof_mark(cmd, k == 0 ? "c_place_tufts" : k == 1 ? "c_place_turf" : k == 2 ? "c_place_meadow" : k == 9 ? "c_place_turf_far" : k == kStoneKind ? "c_place_stones" : k == 14 ? "c_place_flora" : k >= 10 ? "c_place_heath" : "c_place_other");
        }
    }

    // The command template provides index counts and offsets even for empty draws.
    mb.srcStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT;
    mb.dstStageMask  = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;
    mb.dstAccessMask = VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT;
    const bool sample = eng.frame_number_ % 30 == 0;      // (the command buffer read back: the lists' misses - plant_lists_check)
    if (sample) {
        mb.dstStageMask |= VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        mb.dstAccessMask |= VK_ACCESS_2_TRANSFER_READ_BIT;
    }
    vkCmdPipelineBarrier2(cmd, &dep);
    // The frame fence protects the matching host slot until its next use, including after a rebuild; it is read
    // at the top of a later cull_plants (plant_lists_check).
    if (sample) {
        constexpr VkDeviceSize kBytes = VkDeviceSize(PL_WORDS) * sizeof(uint32_t);
        const int slot = int(eng.frame_number_ % kFrameOverlap);
        if (!eng.pg_->grass_rb[slot]) {
            VkBufferCreateInfo bci{};
            bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
            bci.size = kBytes;
            bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            VmaAllocationCreateInfo aci{};
            aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
            aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
            VmaAllocationInfo ai{};
            if (vmaCreateBuffer(eng.allocator_, &bci, &aci, &eng.pg_->grass_rb[slot], &eng.pg_->grass_rb_alloc[slot], &ai) == VK_SUCCESS)
                eng.pg_->grass_rb_map[slot] = ai.pMappedData;
        }
        if (eng.pg_->grass_rb[slot]) {
            const VkBufferCopy rc{0, 0, kBytes};
            vkCmdCopyBuffer(cmd, eng.pg_->cmd_buf, eng.pg_->grass_rb[slot], 1, &rc);
            eng.pg_->rb_frame[slot] = eng.frame_number_;
            mb.srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
            mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            mb.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
            mb.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
            vkCmdPipelineBarrier2(cmd, &dep);
        }
    }
    eng.pg_->drawn = true;
}

// One species, with the plant pipeline and its push constants already set.
// Returns false when the GPU list is not available this frame (CPU cells then).
bool PlantsSys::draw_plants_gpu(VkCommandBuffer cmd, int sp, int levels) {
    if (!eng.pg_->drawn) return false;
    // VIBE_SKIP_SP=<bit mask>: leave species out (to see which plant is which).
    { static const char* sk = std::getenv("VIBE_SKIP_SP"); 
    if (sk && sp < 64 && ((std::atoll(sk) >> sp) & 1)) return true; }
    const Mesh* lods[kLevels] = { &eng.scatter_.plant_mesh[sp], &eng.scatter_.plant_mesh_far[sp], &eng.scatter_.plant_mesh_far2[sp] };
    if (!lods[1]->vertex_buffer) lods[1] = lods[0];
    if (!lods[2]->vertex_buffer) lods[2] = lods[1];
    for (int l = 0; l < std::clamp(levels, 1, kLevels); ++l) {
        VkBuffer vb[2] = { lods[l]->vertex_buffer, eng.pg_->packed_buf };
        VkDeviceSize off[2] = { 0, 0 };
        vkCmdBindVertexBuffers(cmd, 0, 2, vb, off);
        vkCmdBindIndexBuffer(cmd, lods[l]->index_buffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexedIndirect(cmd, eng.pg_->cmd_buf, VkDeviceSize(sp * kLevels + l) * sizeof(VkDrawIndexedIndirectCommand), 1,
                                 sizeof(VkDrawIndexedIndirectCommand));
    }
    // The last binding is still level 2. Skip the extra draw when the mesh is absent.
    if (levels >= kLevels && eng.pg_->carpet_room && sp >= scarpet::kSpecies0 &&
        sp < scarpet::kSpecies0 + scarpet::kShapes && eng.scatter_.plant_mesh_far2[sp].vertex_buffer) {
        const VkDeviceSize offset = VkDeviceSize(kStoneDrawBase + sp - scarpet::kSpecies0) * sizeof(VkDrawIndexedIndirectCommand);
        vkCmdDrawIndexedIndirect(cmd, eng.pg_->cmd_buf, offset, 1, sizeof(VkDrawIndexedIndirectCommand));
    }
    return true;
}

// THE SEA'S LIFE IN THE DEPTH PRE-PASS (render_world_depth_pass, after the vegetation). What lives under
// the water - sea grass, kelp, fish, the rafts' sunk part - is drawn in the world pass AFTER the water,
// as the rocks are; the water shows an object in it by a stochastic cut-out, and it finds the object
// in the pre-pass depth (terrain_rm_main_water.glsl wt_ob_t). So these species go into the pre-pass
// too: the same vertex shader (scatter.vert, the same push constants as the colour pass - the colour
// pass's LESS_OR_EQUAL then meets the same depth), a fragment shader that only drops what scatter.vert
// culled (sea_life_depth.frag), no colour attachments.
void PlantsSys::draw_sea_life_depth(VkCommandBuffer cmd) {
    if (!eng.pg_->drawn || !eng.scatter_.plant_buffer || !eng.scatter_vert_module_) return;
    const bool any = eng.pg_->sea_room[2] > 0 || (eng.pg_->sea_near && (eng.pg_->sea_room[0] + eng.pg_->sea_room[1] + eng.pg_->sea_room[4]) > 0);
    if (!any) return;
    if (!eng.pg_->sea_depth_pipeline) {
        if (eng.pg_->sea_depth_failed) return;
        eng.pg_->sea_depth_failed = true;        // (until it is built: not tried again every frame)
        eng.pg_->sea_depth_frag = vkpipe::load_shader_module(eng.device_, std::string(VIBE_SHADER_DIR) + "/sea_life_depth.frag.spv");
        if (!eng.pg_->sea_depth_frag) { log::warnf("[sea] sea_life_depth.frag missing - the sea's life is not in the depth pre-pass"); return; }
        vkpipe::GraphicsPipelineConfig cfg{};
        cfg.vert = eng.scatter_vert_module_;
        cfg.frag = eng.pg_->sea_depth_frag;
        cfg.layout = eng.pipeline_layout_;
        cfg.color_formats.clear();
        cfg.color_attachment_count = 0;
        cfg.depth_format = eng.depth_format_;
        cfg.cull = VK_CULL_MODE_NONE;
        cfg.depth_test = true; cfg.depth_write = true;
        cfg.depth_compare = VK_COMPARE_OP_LESS;
        VkVertexInputBindingDescription b0{ 0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX };
        VkVertexInputBindingDescription b1{ 1, sizeof(ScatterInstance), VK_VERTEX_INPUT_RATE_INSTANCE };
        cfg.vbindings = { b0, b1 };
        cfg.vattrs = {
            { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, uint32_t(offsetof(Vertex, position)) },
            { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, uint32_t(offsetof(Vertex, normal)) },
            { 2, 0, VK_FORMAT_R32G32_SFLOAT,    uint32_t(offsetof(Vertex, uv)) },
            { 3, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0 },
            { 4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 16 },
        };
        eng.pg_->sea_depth_pipeline = vkpipe::build_graphics_pipeline(eng.device_, cfg);
        if (!eng.pg_->sea_depth_pipeline) return;
        eng.pg_->sea_depth_failed = false;
    }
    const FrameView& fv = eng.current_frame_view_;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.pg_->sea_depth_pipeline);
    PushConstants ppc{};
    ppc.mvp = fv.vp;
    ppc.model = glm::mat4(1.0f);
    ppc.prev_mvp = eng.prev_view_proj_;
    ppc.grass_params = glm::vec4(0.0f, 1.0f, eng.anim_time_, eng.rt_.terrain_raymarch_enabled ? 1.0f : 0.0f);      // (as world_render.cpp's plant loop)
    ppc.emissive = eng.sys<GroundSys>().grass_trail_window();
    ppc.color = glm::vec4(0.871f, 0.490f, glm::clamp(eng.rt_.grass_wind * 12.5f, 0.0f, 1.0f), 0.0f);
    for (int sp : { 30, 31, 32, 34 }) {
        if (eng.pg_->sea_room[sp - 30] == 0) continue;
        ppc.grass_params.x = eng.plant_max_d(sp);
        vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &ppc);
        draw_plants_gpu(cmd, sp);
    }
    // (THE REEF too, but the jellyfish and the bubbles: glass, drawn through a screen of pixels - its gaps would be holes in the water)
    if (eng.pg_->sea_near)
        for (int k = 0; k < ScatterSet::kReefKinds; ++k) {
            if (k == 11 || k == 13 || eng.pg_->reef_room[k] == 0) continue;
            ppc.grass_params.x = eng.plant_max_d(ScatterSet::kReef + k);
            vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &ppc);
            draw_plants_gpu(cmd, ScatterSet::kReef + k);
        }
}

}  // namespace vibe
