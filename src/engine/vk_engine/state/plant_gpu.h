#pragma once
// Small plants on the GPU path (plant_gpu.cpp, plant_cull.comp): its state.
//
// Private to the few files that implement it - vk_engine.h only knows the name of this
// struct and holds a pointer to it (pg_), so a change here rebuilds those files and not
// the whole engine. Created and freed in vk_engine/private_state.cpp.

#include "engine/vk_engine.h"

namespace vibe {

struct VulkanEngine::PlantGpuState {
    uint32_t      total = 0, packed_cap = 0;
    uint32_t      rock_count[3] = {};                 // what hangs over the rock, by kind, behind the `total` hand-placed ones in inst_buf (rock_plants.cpp)
    // THE PACKED LISTS' ROOM (2026-12-20, engine/plant_lists.h, shaders/plant_lists.glsl): per (species, level) list its
    // worst case (every plant of the species + the GPU-placed room) and the room it has now - sized from what the
    // lists hold, grown when the cull shaders count records that did not fit. `cmds`: the template's commands
    // (index counts; firstInstance follows the rooms). The miss counts come back with the command buffer every 30
    // frames (grass_rb); `rb_frame` when each was copied, `grown_frame` when the lists were last made anew (an older
    // read-back is not acted on). `peak`: the most each list held (+ missed) - VIBE_LOG_PLANT_LISTS.
    std::vector<uint32_t> list_worst, list_room, list_peak;
    std::vector<VkDrawIndexedIndirectCommand> cmds;
    uint64_t      rb_frame[kFrameOverlap] = {};
    uint64_t      grown_frame = 0;
    uint32_t      grows = 0;
    void*         tmpl_map = nullptr;                 // the template, host-visible (commands, rooms, zeroed miss counts)
    bool          hiz_bound = false, drawn = false;
    VkBuffer      packed_buf = VK_NULL_HANDLE, cmd_buf = VK_NULL_HANDLE, tmpl_buf = VK_NULL_HANDLE, spec_buf = VK_NULL_HANDLE;
    VmaAllocation packed_alloc = nullptr, cmd_alloc = nullptr, tmpl_alloc = nullptr, spec_alloc = nullptr;
    // The culling shader's own copy of the plants, in GPU memory (the engine's instance buffer is
    // in host memory, for the CPU to rewrite: read from a shader it costs a trip per plant).
    VkBuffer      inst_buf = VK_NULL_HANDLE;
    VmaAllocation inst_alloc = nullptr;
    uint32_t      inst_gen = 0;
    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkDescriptorPool      pool = VK_NULL_HANDLE;
    VkDescriptorSet       set = VK_NULL_HANDLE, spare = VK_NULL_HANDLE;      // (they change places when the lists grow: the frames in flight keep theirs)
    VkPipelineLayout      layout = VK_NULL_HANDLE;
    VkPipeline            pipeline = VK_NULL_HANDLE;
    VkShaderModule        module = VK_NULL_HANDLE;
    // The automatic grass - long tufts and turf - placed on the GPU every frame (tuft_place.comp):
    // the rules picture it reads (ScatterSet::tuft_rules, binding 5), the height map and lawn
    // mask last bound at 6 and 7, its pipeline, and how many each list of species 15 (tufts)
    // and 17 (turf) has room for.
    VkImage        tuft_img = VK_NULL_HANDLE;
    VmaAllocation  tuft_img_alloc = nullptr;
    VkImageView    tuft_view = VK_NULL_HANDLE;
    uint32_t       ground_gen = 0;           // (which exchange of the full height map it has: height_full_gen_)
    VkImageView    lawn_view = VK_NULL_HANDLE;
    VkSampler      tuft_sampler = VK_NULL_HANDLE;
    VkPipeline     tuft_pipeline = VK_NULL_HANDLE;
    VkShaderModule tuft_module = VK_NULL_HANDLE;
    VkPipeline     tuft_only[3] = {};       // the same program with one kind's way through left in: the short grass, the stone carpet; and the land's tiles (tuft_place.comp VIBE_PLACE_ONLY, VIBE_PLACE_TILES)
    VkShaderModule tuft_only_module[3] = {};
    uint32_t       tuft_room = 0, turf_room = 0, meadow_room = 0;
    uint32_t       plume_room = 0, heather_room = 0;      // the heath's two species (35 plume grass, 36 heather: engine/heath.h; 0 with VIBE_NO_HEATH)
    VkImageView    near_view = VK_NULL_HANDLE;      // the ground beyond the home tile, last bound at 8
    VkImageView    shade_view = VK_NULL_HANDLE;     // how much vegetation stands over the ground (albedo slot 22), last bound at 9 (the debris)
    VkImageView    tops_view = VK_NULL_HANDLE;      // the rock formations' tops from above, last bound at 10 (rock_formations_gpu.cpp)
    bool           bruna_bound = false;             // Mount Bruna's survey is bound at 81 and 82
    uint32_t       debris_room = 0;                 // room in each list of the debris species 19..29 (ground_fx: VIBE_NO_GROUND_DEBRIS; 27..29 the sea's strand line)
    uint32_t       tuft_gen = 0;
    // THE SEA'S LIFE (2026-12-01; tuft_place.comp "THE SEA", sea_life.glsl): room in the lists of
    // species 30..34 (sea grass, kelp, fish shoals, gulls, kelp rafts); the sea grid the placement reads
    // (the CPU's sea weight and water level round the camera - water_fx.cpp - kept per node as the
    // camera moves: x, z of the node, sea weight, the level under the datum without the tide); the
    // depth pre-pass pipeline that puts what lives under water into the pre-pass depth, so the water's
    // cut-out over objects in it shows them (terrain_rm_main_water.glsl wt_ob_t).
    uint32_t       sea_room[5] = {};
    uint32_t       reef_room[14] = {};      // (THE REEF: room in the lists of species 58..71, scatter.h kReef)
    glm::vec4      puffs[6] = { {0,0,0,-1}, {0,0,0,-1}, {0,0,0,-1}, {0,0,0,-1}, {0,0,0,-1}, {0,0,0,-1} };      // a diver's breath: where, the clock then (-1 none; water_fx.cpp tick_under_water)
    uint32_t       carpet_room = 0;                 // THE STONE CARPET (2026-12-13): room in each list of its species 37..44 (engine/stone_carpet.h; 0 with VIBE_NO_STONE_CARPET)
    uint32_t       flora_room = 0;                  // THE WILD FLORA (2026-12-13): room in each list of species 0..14, 45..48 (engine/flora_community.h; 0 with VIBE_NO_FLORA)
    std::vector<glm::vec4> flora_cache;             // the flora grid's nodes (x, z, forest + 2 x the lie of the land in 0 .. 255 + 512 x loose rock in 0 .. 31, river distance), 64 x 64 toroidal; x = 1e9: not worked out yet
    std::vector<glm::vec4> sea_cache;               // 32 x 32 nodes, toroidal
    bool           sea_near = false;                // some sea within the grid this frame
    glm::vec2      near_middle{0.0f};               // the middle of the near ground's gliding window (veg_stream.cpp wv_nf_poll)
    const void*    near_chart = nullptr;            // ... and the chart it is in
    VkPipeline     sea_depth_pipeline = VK_NULL_HANDLE;
    VkShaderModule sea_depth_frag = VK_NULL_HANDLE;
    bool           sea_depth_failed = false;
    // The command buffer read back every 30 frames, one buffer a frame in flight: the lists' miss counts (always), and
    // with VIBE_LOG_GRASS=1 (2026-12-05) the GPU grass's instances and triangles per kind and level every 60 frames.
    VkBuffer       grass_rb[kFrameOverlap] = {};
    VmaAllocation  grass_rb_alloc[kFrameOverlap] = {};
    void*          grass_rb_map[kFrameOverlap] = {};
};

} // namespace vibe
