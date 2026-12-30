#pragma once
// The patch terrain (vk_engine/terrain_patches.cpp; docs/ARCHITECTURE.md "Patch terrain"): its state.
//
// Private to the files that implement it - vk_engine.h only knows the name of this struct
// and holds a pointer to it (tp_). Created and freed in vk_engine/private_state.cpp.

#include "engine/vk_engine.h"
#include "engine/jobs.h"
#include "engine/terrain_acceleration.h"
#include "engine/terrain_patch_nodes.h"

#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vibe {

struct VulkanEngine::TerrainPatchState {
    // One patch: kN x kN quads (shaders/terrain_patch.vert kPatchN - keep the two the same).
    static constexpr int      kN          = 64;
    // Each level doubles the spacing. Patches span 16 to 2048 metres.
    static constexpr float    kSpacing0   = 0.25f;
    static constexpr int      kLevels     = 8;
    // IN SNOW THE MESH IS FINER ROUND THE EYE (2026-12-30): 12.5 and 6.25 cm, levels -1 and -2, so that a trench somebody trod has real
    // walls and hides his legs. Only while snow lies; their boxes are their parent's.
    static constexpr int      kSnowLevels = 2;
    static constexpr float    kSnowReach[kSnowLevels] = { 18.0f, 9.0f };      // (a patch of level 0 / -1 nearer than this is split)
    static float side(int level) { return level >= 0 ? float(kN) * kSpacing0 * float(1 << level) : float(kN) * kSpacing0 / float(1 << -level); }
    static constexpr uint32_t kMaxPatches = 1024;
    static constexpr uint32_t kTileAxis = 3;   // terrain_patch_tiles.glsl
    static constexpr uint32_t kTiles = kTileAxis * kTileAxis;
    // The patches' own projection: reversed depth from this near plane, no far plane
    // (terrain_rm_heightfield.glsl kPatchNear - keep the two the same).
    static constexpr float    kNear       = 0.05f;
    // How far the patches reach: what the ray march reaches (its t_limit). Beyond it the far
    // march draws the land, as before.
    static constexpr float    kRange      = 1500.0f;

    terrain_accel::Heights heights;
    glm::vec2 height_origin{};
    float range = kRange;

    struct Instance {
        glm::vec4 patch;        // corner x, corner z, vertex spacing, depth range (metres)
        glm::vec4 view;         // camera height, low (including skirt), high, tile base vertex (mesh patches: place of the kept heights x 4096 + tile mask)
    };

    // The grid's index buffer (the vertices are made from gl_VertexIndex: no vertex buffer).
    VkBuffer       index_buf   = VK_NULL_HANDLE;
    VmaAllocation  index_alloc = nullptr;
    uint32_t       index_count = 0;
    // This frame's instances: a ring of kFrameOverlap lists, written every frame.
    VkBuffer       inst_buf    = VK_NULL_HANDLE;
    VmaAllocation  inst_alloc  = nullptr;
    void*          inst_map    = nullptr;
    VkDeviceSize   inst_offset = 0;
    uint32_t       count       = 0;

    // The mesh patches' heights, kept from frame to frame (terrain_patch_heights.comp; tpnodes::HeightCache says what is
    // due). This frame's due patches stand behind the instances in inst_buf.
    tpnodes::HeightCache height_cache;
    uint32_t       height_serial = ~0u;            // the chart they are of
    VkBuffer       height_buf   = VK_NULL_HANDLE;
    VmaAllocation  height_alloc = nullptr;
    VkPipeline     height_pipeline = VK_NULL_HANDLE;
    VkPipelineLayout height_layout = VK_NULL_HANDLE;

    VkPipeline mesh_pipeline = VK_NULL_HANDLE;
    VkPipelineLayout mesh_layout = VK_NULL_HANDLE;
    VkShaderModule vert     = VK_NULL_HANDLE;
    VkPipeline     pipeline = VK_NULL_HANDLE;      // depth only

    // This frame: the patches are drawn and the terrain pass reads their depth picture.
    bool           active   = false;
    float          cam_h    = 0.0f;                // the camera's height above the ground under it
    glm::mat4      rel_proj{1.0f};                 // the patches' projection x the view's rotation

    // Lowest and highest ground of a quadtree node, from the CPU's ground function, kept:
    // key = level and cell, made again when the chart changes (bounds_serial).
    struct Bounds { float lo, hi, residual = -1.f; bool split = false; };
    std::unordered_map<uint64_t, Bounds> bounds;
    uint32_t       bounds_serial = ~0u;
    int            bounds_made   = 0;              // (this frame: for the log line)
    // SAMPLED ON A WORKER (2026-12-05, engine/terrain_patch_nodes.h): a node not in `bounds` is drawn with
    // its parent's box this frame and asked for; a long job samples what was asked; the frame takes it.
    struct Ask { uint64_t key; int level, ix, iz; };
    std::vector<Ask> want;                         // asked, not yet handed to a job
    std::unordered_set<uint64_t> asked;            // in `want` or in the running job
    std::vector<Ask> job_in;                       // the running job's nodes
    std::vector<Bounds> job_out;                   // ... and their boxes (written by the job)
    jobs::Group    job;
    uint32_t       job_serial = ~0u;               // the chart the job samples
    bool           job_home   = true;
    int            bounds_borrowed = 0;            // (this frame: nodes drawn with their parent's box)
    glm::vec3      last_eye{0.0f};                 // (the camera's speed, for the walk ahead)
    bool           last_eye_ok = false;

    // Occlusion (2026-11-30; terrain_patch_cull.comp, docs/ARCHITECTURE.md "Occlusion test"):
    // the patches are tested against last frame's depth pyramid on the GPU and drawn with one
    // indirect draw from the list it writes (per frame slot, kMaxPatches each). The command
    // buffer is host-visible only for the VIBE_LOG_TERRAIN_PATCHES line.
    VkBuffer       vis_buf     = VK_NULL_HANDLE;   // the patches that may be seen (vertex buffer)
    VmaAllocation  vis_alloc   = nullptr;
    VkBuffer       cmd_buf     = VK_NULL_HANDLE;   // one VkDrawIndexedIndirectCommand a frame slot
    VmaAllocation  cmd_alloc   = nullptr;
    void*          cmd_map     = nullptr;
    VkShaderModule cull_module = VK_NULL_HANDLE;
    VkDescriptorSetLayout cull_set_layout = VK_NULL_HANDLE;
    VkDescriptorPool cull_pool = VK_NULL_HANDLE;
    VkDescriptorSet  cull_set  = VK_NULL_HANDLE;
    VkPipelineLayout cull_layout = VK_NULL_HANDLE;
    VkPipeline     cull_pipeline = VK_NULL_HANDLE;
    bool           hiz_bound   = false;            // the pyramid is in cull_set
    bool           culled      = false;            // this frame: drawn from cmd_buf
    bool           drawn_early = false;            // this frame: drawn before the object culls (this frame's terrain pyramid)
    bool           drawn       = false;            // this frame's depth picture is made (render_terrain_patch_depth)
    uint32_t       count_slot[kFrameOverlap] = {}; // patches handed to the cull, per frame slot (for the log)

    int            per_level[kLevels] = {};
    struct Node { uint64_t key; int level; };
    std::vector<Instance> list;
    std::vector<Node>     list_n;                  // each one's node
    std::vector<float>    list_d;                  // each one's distance, for the order
    std::vector<uint32_t> order;
};

} // namespace vibe
