#pragma once
// The baked ground texture (vk_engine/terrain_bake.cpp; shaders/terrain_rm_bake.glsl): its state.
//
// Private to the files that implement it - vk_engine.h only knows the name of this struct
// and holds a pointer to it (tb_). Created and freed in vk_engine/private_state.cpp.

#include "engine/bake_levels.h"
#include "engine/bake_tiles.h"
#include "engine/foot_ground.h"
#include "engine/vk_engine.h"

#include <array>
#include <cstdint>
#include <future>
#include <vector>

namespace vibe {

struct VulkanEngine::TerrainBakeState {
    // (shaders/terrain_rm_bake.glsl kBakeLevels / kBakeSize / kBakeTexel0 - keep them the same)
    // Levels 0..6 are the near ground (7.5 mm .. 48 cm a texel); 7..9 the far ground (0.96 .. 3.84 m,
    // read out to 512 x t0 = 1.6 km). VIBE_NO_GROUND_VT=1 leaves the far three out (`levels` = 7: the
    // terrain pass then works the material out per pixel beyond 64 x t0, as before).
    // 10 and 11 (2026-12-25): 7.68 and 15.36 m a texel, windows of 16 and 31 km: the ground beyond 3.5 km, which was worked
    // out per pixel with the whole material - a third of the picture from the air -, from the cache too (12 MB a level).
    static constexpr int   kLevels = 12;
    static constexpr int   kNearLevels = 7;
#ifdef __APPLE__      // (a laptop's picture is small: a level is read to twice t0 = 3.2 m, and half of 1024 texels is 3.8 m; a quarter to draw)
    static constexpr int   kSize   = 1024;
#else
    static constexpr int   kSize   = 2048;
#endif
    static constexpr float kTexel0 = 0.0075f;
    // ... and two finer than level 0 (3.75 and 1.9 mm) for the ground before the feet: engine/foot_ground.h. Their layers come after
    // the others' (`levels`, `levels` + 1), so level l stays layer l for everybody who reads the pictures.
    static constexpr int   kFine   = foot_ground::kLevels;
    static constexpr int   kAll    = kLevels + kFine;
    static constexpr int   kSnap   = 16;        // a level's window moves in steps of this many texels

    // Three pictures (terrain_rm_bake.glsl), each an array of kLevels layers.
    VkImage        image[3]{};
    VmaAllocation  alloc[3]{};
    VkImageView    array_view[3]{};
    VkImageView    layer_view[3][kAll]{};
    VkFormat       format[3]{};
    VkSampler      sampler = VK_NULL_HANDLE;    // linear, repeating: a texel's place is its world index modulo kSize
    // Block compression (terrain_bake_bc.comp; VIBE_GROUND_VT_RAW=1 keeps the pictures uncompressed,
    // drawn straight into the levels): the bake draws into three uncompressed staging pictures of
    // one level's size, and a compute pass encodes the same rectangles into the level's layer of the
    // BC7 / BC5 / BC3 arrays above (12 bytes a texel -> 3).
    bool           bc = true;
    VkFormat       stage_format[3]{};
    VkImage        stage[3]{};
    VmaAllocation  stage_alloc[3]{};
    VkImageView    stage_view[3]{};
    VkImageView    block_view[3][kAll]{};    // a level's layer as 128-bit blocks (R32G32B32A32_UINT)
    VkShaderModule bc_module = VK_NULL_HANDLE;
    VkDescriptorSetLayout bc_set_layout = VK_NULL_HANDLE;
    VkDescriptorPool bc_pool = VK_NULL_HANDLE;
    VkDescriptorSet  bc_set[kAll]{};
    VkPipelineLayout bc_layout = VK_NULL_HANDLE;
    VkPipeline       bc_pipeline = VK_NULL_HANDLE;
    VkPipeline     pipeline = VK_NULL_HANDLE;
    std::future<VkPipeline> build;              // the bake shader is as large as the terrain's: built on a thread

    using Level = bake_tiles::Level;
    int      speed_min = 0, fly_min = 0;    // want_min's two parts: the ground speed's rule, and the flying rule (engine/bake_levels.h)
    Level    level[kAll];
    int      levels = kLevels;  // in use (allocated): kLevels, or kNearLevels with VIBE_NO_GROUND_VT=1
    int      layers() const { return levels + kFine; }
    double   scale(int layer) const { return layer < levels ? double(1 << layer) : 0.5 / double(1 << (layer - levels)); }       // a layer's texel and distance over level 0's
    // The ground before the feet: how much of the picture shows it, how many of its levels the speed allows and how long nobody
    // looked there; and what the terrain pass is told: the levels it may read, the share of the pixels that do (it fades in).
    float    near_way[foot_ground::kWays]{};      // (by direction; near_share: the largest)
    float    near_share = 0.0f, near_idle = 0.0f, near_levels = 0.0f, near_on = 0.0f;
    bool     near_worth = false;
    int      near_allowed = 0;
    // What the material depends on, hashed (terrain_bake_signature): the pictures are made
    // again when it has changed and then stood still for a moment.
    uint64_t sig = 0, sig_baked = ~0ull, sig_seen = 0;
    int      sig_still = 0;
    int      land_wait = 0;          // frames the pictures have waited for the land map (terrain/land_map.cpp)
    bool     ready = false;     // every level is whole: the terrain pass may read them
    bool     filling = false;   // not `ready`, but the far levels are whole: read from `lmin` on, nearer ground per pixel (2026-12-24)
    bool     air   = false;     // this frame from the air (no patch terrain there): made and read all the same - terrain_bake.cpp
    // Craters: the list as last seen, the ones that last changed (drawn again when the height
    // texture follows a frame or two later), and the ground having been changed at all.
    std::vector<glm::vec4> craters_seen, crater_last;
    int      crater_cool = 0;
    bool     height_dirty = false;
    // Boxes of ground (chart x0, z0, x1, z1) whose height changed - a region's height tile
    // came, went or was edited (terrain_bake_redraw): drawn again in every level, like a crater.
    std::vector<glm::vec4> redo_boxes;
    // ... far off (terrain_bake_redraw `later`): the levels (bits) whose picture is still the old ground's. Those are READ as they
    // are and drawn again out of what a frame has to spare, coarsest first. (A village's hill 2 km away had whole far levels
    // unread until it was drawn, so all the ground out there was worked out per pixel: 0.3 ms a frame in a fast flight.)
    struct Later { glm::vec4 box; uint32_t levels; };
    std::vector<Later> later;
    uint32_t unread[kLevels]{}, unread_frames = 0;      // frames each wanted level could not be read (VIBE_LOG_TERRAIN_BAKE)
    float    t0 = 0.0f;         // the distance level 0 is made for
    int      lmin = 0, want_min = 0;    // the first level read this frame / wanted at this speed
    glm::vec3 prev_eye{0.0f};
    float    speed = 0.0f;      // the camera's, smoothed (m/s)
    clipmap::Updates updates;
    uint32_t texels_frame = 0;  // drawn this frame (for the log)
    bake_tiles::Pace pace;      // what a tile costs here, by the card's clock (prof_read_slot)
    uint32_t slot_texels[2]{};  // drawn in the frame whose times are in each of the two query slots
    // THE HEIGHT'S OCTAVES (2026-12-07, engine/bake_octaves.h): each level's octave counts as the camera's height sets them
    // now, and as its pictures were made. A level whose count changed is drawn again IN PLACE, a sixteenth a frame, and
    // stays in use meanwhile (it was: every level thrown away - the ground worked out per pixel - and all ten made again).
    std::array<int16_t, 3> okey_now[kAll]{}, okey_baked[kAll]{};
    std::array<int, kAll> okey_redo = [] { std::array<int, kAll> a{}; a.fill(-1); return a; }();      // tiles redrawn, of 64 (-1: none under way)
    uint32_t okey_redraws = 0;  // levels redrawn so (for the log)
    // ... and the resolution each level was made for (engine/bake_levels.h `outgrown`): drawn again the same way.
    float    t0_made[kAll]{}, bias_now = 0.0f, bias_made[kAll]{};
    void     made(int l) { okey_baked[l] = okey_now[l]; okey_redo[l] = -1; t0_made[l] = t0; bias_made[l] = bias_now; }
    bool     stale(int l) const {
        return okey_baked[l] != okey_now[l] || bake_levels::outgrown(t0, t0_made[l], bias_now, bias_made[l]);
    }
};

} // namespace vibe
