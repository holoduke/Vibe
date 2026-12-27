#pragma once
// Regions: the stored ground (height tiles) streamed round the camera (vk_engine/regions.cpp;
// engine/region_tile.h; docs/ARCHITECTURE.md "Regions"): its state.
//
// Private to the files that implement it - vk_engine.h only knows the name of this struct
// and holds a pointer to it (rg_). Created and freed in vk_engine/private_state.cpp.

#include "engine/vk_engine.h"
#include "engine/region_tile.h"
#include "engine/sector.h"
#include "engine/texture.h"
#include "engine/vehicle_ground_patch.h"

#include <array>
#include <chrono>
#include <future>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vibe {

struct VulkanEngine::RegionState {
    vehicle_ground::CachedSource<DrivePad> vehicle, prefetch; // ground sampled for the active car and the next one
    // (how near a tile is loaded and how far it is freed: per level of detail - region::kLoadM, kFreeM)

    Texture2D volcano_field{}, volcano_crust{}, range_field{};
    VkSampler volcano_sampler = VK_NULL_HANDLE, range_sampler = VK_NULL_HANDLE;
    region::Store store;
    bool off = false, log = false, started = false;

    // The tiles on the GPU: an array texture, a layer a slot (scene binding 50), and the
    // table that says which lies where (binding 49).
    VkImage        image = VK_NULL_HANDLE;
    VmaAllocation  alloc = nullptr;
    VkImageView    view = VK_NULL_HANDLE;
    VkSampler      sampler = VK_NULL_HANDLE;
    VkBuffer       ubo = VK_NULL_HANDLE;
    VmaAllocation  ubo_alloc = nullptr;
    void*          ubo_map = nullptr;
    // The table as the CPU last made it. regions_update() runs before the frame's upload ring is open, and the
    // frame still on the GPU reads the buffer: it is staged with the frame's other uploads (regions_stage_table).
    region::GpuTable table;
    bool           table_dirty = false;
    // One tile is copied to its layer per frame, through a staging buffer per frame in flight.
    VkBuffer       stage[kFrameOverlap]{};
    VmaAllocation  stage_alloc[kFrameOverlap]{};
    void*          stage_map[kFrameOverlap]{};

    // What the index files say exists, per index sector (level region::kIndexLevel).
    struct Known { sector::Id id; glm::dvec3 c{0.0}; double r = 0.0; };
    struct Index {
        std::vector<Known> tiles;
        bool   have = false, asked = false;
        double next_look = 0.0;         // the file is read again from then (every 3 s)
    };
    std::unordered_map<uint64_t, Index> index;

    enum { kEmpty, kLoaded, kUploaded, kActive };
    struct Slot {
        std::shared_ptr<region::Tile> tile;
        int      state = kEmpty;
        uint64_t ready_frame = 0;       // kUploaded: part of the loaded set from this frame on
        bool     dirty = false;         // edited: the layer is copied again
        bool     unsaved = false;
        std::vector<float> edit;        // while it is being sculpted: its heights in metres, unrounded
        glm::dvec3 c{0.0};              // its middle on the planet, and its bounding circle (m)
        double   r = 0.0;
    };
    Slot slot[region::kSlots];
    // The loaded set as last published (region::set_active), and what it held: to tell which
    // tiles' ground changed when it is made again.
    region::ActiveSet cur;
    uint64_t prev_id[region::kSlots] = {};
    uint32_t prev_fade[region::kSlots] = {};
    std::vector<sector::Id> changed;    // tiles whose ground changed: told to what stands on it
    std::unordered_map<uint64_t, std::vector<std::array<int, 4>>> diff;      // ... and of one that changed in part only, the pieces that did (region::Tile::pieces)
    bool     rebuild = false;

    // One file is read at a time, on a worker.
    // (old: the loaded tile it is to take the place of - a place's own ground came or went there; diff: the pieces that differ)
    struct Read { std::shared_ptr<region::Tile> tile; std::shared_ptr<const region::Tile> old; std::vector<std::array<int, 4>> diff; double ms = 0.0; };
    std::future<Read> job;
    sector::Id job_id;
    bool       job_active = false;
    std::unordered_map<uint64_t, double> missing;       // a listed tile whose file is not there: looked for again from then
    std::unordered_set<uint64_t> asked;                 // ... and asked for (Store::request), once
    std::unordered_set<uint64_t> reread;                // a place's own ground came or went there (ground_guest): what is loaded of it is read again
    double     next_scan = 0.0;
    bool       budget_logged = false;

    // Editing (the terrain brush on region tiles).
    bool      edit = false, stroke = false;
    float     stamp_radius = 120.0f, stamp_height = 18.0f;
    // Home's fixed trees under a tile: what each was lifted by, and the height written then
    // (a tree that was planted again since has another height: its lift starts at nothing).
    std::vector<std::pair<float, float>> veg_lift;
    bool      home_dirty = false;
    // ... and where (chart x0, z0, x1, z1: the boxes of the changes over home, together) - a crater by home's
    // edge is made again there only, not over the whole grid (regions_refresh_home, 2026-12-05).
    glm::vec4 home_box{ 1e30f, 1e30f, -1e30f, -1e30f };

    // Frame times round the last tile that joined the set (VIBE_LOG_REGIONS).
    float     dt_ring[16] = {};
    std::chrono::steady_clock::time_point last_call{};
    uint64_t  ev_upload = ~0ull, ev_active = ~0ull;
    double    update_ms = 0.0;
};

// A CRATER ANYWHERE (vk_engine/regions.cpp). Home's own grid takes a bomb's hole itself
// (craters.cpp); everywhere else the hole goes into the stored ground: asked for here (the game
// thread; a planet point, the bowl's radius and depth in metres), written on a long-job thread,
// and part of the ground a moment later. It is saved with the region's tiles: the world keeps it.
void region_crater_request(const glm::dvec3& G, double bowl_radius, double depth);
// Counts every change of the stored ground that is in use (a crater written, a tile joining or leaving the set):
// For local vehicle patches the bounds in regions_box_changed are more selective.
uint32_t region_ground_rev();

} // namespace vibe
