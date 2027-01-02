// World vegetation: trees and bushes everywhere beyond the home tile.
//
// The home tile (2048 m) keeps its own, hand-tuned planting (world_props.cpp
// place_vegetation, the paint map). Everything beyond it is planted by rule:
//
//   * The world is cut into 128 m cells - in HOME coordinates (the planet unrolled round
//     home: globe::home_az), whichever chart the engine is in, so that a cell is a piece of
//     the planet and its trees stand where they stand from every chart (key_to_chart below).
//     A cell's plants are a pure function of its coordinates: a jittered grid of candidate spots, each with a random
//     stream of its own, kept where the world's forest rule (world_forest: the
//     same function the far landscape is coloured by) says woods grow. Coming
//     back to a place finds the same trees.
//   * Cells are generated on background threads, nearest first, and live while
//     the camera is in range. Their instances go into a fixed pool of slots
//     inside the vegetation instance buffer, so the existing GPU path draws them:
//     culling, levels of detail, impostors, shadows, ray tracing.
//   * A cell's trees are ordered by a rank. With distance only a leading part of
//     the list is live (all, half, a quarter, then only the trees under a rank limit; bushes only close by),
//     so the far woods are thinner, not different: every tree that stands far
//     away still stands when you get there.
//   * Trunk colliders exist for the cells around the player.
//
// Budget: kWvPool instances at 32 bytes, plus the visible lists. One compute
// thread per slot per frame in veg_cull.comp (an empty slot returns at once).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "engine/land_lie.h"
#include "engine/climate.h"
#include "engine/bruna_vent.h"
#include "engine/bruna_giants.h"
#include "engine/range.h"
#include "engine/green_land.h"
#include "engine/veg_lod.h"
#include "engine/forest_stand.h"
#include "engine/wild_trees.h"
#include "engine/rain_runoff.h"
#include "engine/near_ground.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/trails.h"
#include "engine/camps.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/film.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/systems/sites.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/state/plant_gpu.h"
#include "engine/jobs.h"
#include "engine/world_places.h"
#include "engine/vk_initializers.h"
#include "engine/highway.h"
#include "engine/bruna_trees.h"
#include "engine/northbank_surface.h"
#include "engine/road_surface.h"
#include "engine/airfield.h"
#include "engine/ground_cover.h"
#include "engine/kept_ground.h"
#include "engine/road_walk.h"      // (ramp_gore_at)
#include "engine/garden.h"
#include "engine/vk_engine/state/garden.h"
#include "engine/tree_roots.h"
#include <cstring>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <future>
#include <iterator>
#include <memory>
#include <optional>
#include <tuple>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace vibe {

namespace {

constexpr float kCell      = 128.0f;
// THE NEAR GROUND's window (wv_nf_poll): kNfSide x kNfSide m at 1 m round the camera beyond the home tile. 1024 since
// 2026-12-11 (512 before: the grass out there ended 200 - 245 m from the window's middle - the owner, "grass must be
// rendered further away"). Every reader has the same number: tuft_place.comp, grass_raymarch.frag,
// terrain_rm_heightfield.glsl, water_solver.comp (kNfSide there), ground_paste.glsl (kGpNfSide) - KEEP IN STEP.
constexpr int   kNfSide    = 1024;
constexpr float kNfHalf    = 0.5f * float(kNfSide);
constexpr float kHomeHalf  = 1000.0f;    // the home tile's own planting reaches this far
constexpr int   kTreeGrid  = 19;          // candidates per cell side: one per 6.7 m (~45 m2 a tree in closed forest)
constexpr int   kBushGrid  = 30;          // one per 4.3 m
constexpr int   kLevels    = 7;
constexpr int   kNearLevels = 4;         // levels 0 .. 3 need the cell's whole list; the far ones (4 ..) only its leading trees
// Live share of a cell's trees by level, and the distance (to the cell's centre) each level reaches.
// The near levels are a share of the cell's rank-ordered list. The far levels are the trees whose
// rank lies under a limit (kFarRank) - also a leading part of that list, but one that can be
// found without making the rest of the cell: a far cell is generated "lite" (those trees only,
// no bushes, no colliders) and costs a few hundred bytes. Far cards are drawn larger with
// distance (veg.vert veg_far_grow), so the thinned wood keeps its cover.
// (2026-12-03: these borders only decide what is LIVE. What is seen is each tree's own reach, which
//  ends before its cell's border - engine/veg_lod.h tree_reach: the wood thins tree by tree, with a
//  fade, and no cell's share of trees comes or goes at once. Was 260 / 650 / 1100 / 1600 / 2400 / 3200.)
static_assert(veglod::kCellLevels == kLevels, "veg_lod.h and veg_stream.cpp count the same levels");
using veglod::kFarRank;
static_assert(std::size(kFarRank) == kLevels - kNearLevels);
constexpr float kLiteBack  = 2700.0f;     // a whole cell further off than this is cut back to its lite part

struct CellKey {
    int x, z;
    bool operator==(const CellKey& o) const { return x == o.x && z == o.z; }
};
struct CellHash {
    size_t operator()(const CellKey& k) const { return size_t(uint32_t(k.x) * 73856093u) ^ size_t(uint32_t(k.z) * 19349663u); }
};

// THE NEAR GROUND'S BAKE (wv_nf_poll) in its two forms, and what it was made from: the next bake takes the metres it shares with it.
struct NearRaw { std::vector<unsigned char> px; bool any_dry = false; };      // (before the trees' feet and the decks are cut in)
struct NearBake {
    std::vector<unsigned char> px;
    std::shared_ptr<const NearRaw> raw;
    size_t made = 0, wrong = 0;      // (metres worked out anew; VIBE_TEST_NF_CHECK: of the taken ones, how many a whole bake has otherwise)
    float  ms = 0.0f;
};
bool near_less(const glm::vec4& a, const glm::vec4& b) { return std::tie(a.x, a.y, a.z, a.w) < std::tie(b.x, b.y, b.z, b.w); }
bool near_less(const near_ground::Lawn& a, const near_ground::Lawn& b) { return a.planted != b.planted ? a.planted < b.planted : near_less(a.bounds, b.bounds); }
const glm::vec4& near_box(const glm::vec4& b) { return b; }
const glm::vec4& near_box(const near_ground::Lawn& l) { return l.bounds; }
template <class T> std::vector<T> near_sorted(std::vector<T> v) { std::sort(v.begin(), v.end(), [](const T& a, const T& b) { return near_less(a, b); }); return v; }
// The boxes in one list and not in the other, widened by `m`.
template <class T> void near_changes(const std::vector<T>& a, const std::vector<T>& b, float m, std::vector<glm::vec4>& out) {
    std::vector<T> d;
    std::set_symmetric_difference(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(d), [](const T& p, const T& q) { return near_less(p, q); });
    for (const T& t : d) { const glm::vec4& q = near_box(t); out.push_back(glm::vec4(q.x - m, q.y - m, q.z + m, q.w + m)); }
}
struct NearInputs {
    glm::vec2 c{ 0.0f };
    const globe::Chart* chart = nullptr;
    float wl = 0.0f;
    int   roads = -1;                // the road lines, -1: none here
    bool  on_cone = false, on_range = false, site = false;
    std::vector<glm::vec4> cuts;              // (sorted, both)
    std::vector<near_ground::Lawn> lawns;
    bool alike(const NearInputs& o) const { return chart == o.chart && wl == o.wl && roads == o.roads && on_cone == o.on_cone && on_range == o.on_range && !site && !o.site; }
};
struct CellData {
    std::vector<VegInstance>     items;     // trees by rank (lowest first), then those a place planted by hand (`hand`), then the bushes
    std::vector<collision::AABB> cols;      // one per tree, same order
    uint32_t                     trees = 0, hand = 0;
    uint32_t                     n_far[kLevels - kNearLevels] = {};   // how many of the leading trees each far level shows
    bool                         lite = false;                        // only the trees of the far levels were made
    uint32_t                     ground_serial = 0;                   // WvState::ground_serial when it was made
};

inline uint32_t hash3(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x165667B1u) * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h | 1u;
}

}  // namespace

struct VulkanEngine::WvState {
    struct Cell {
        std::shared_ptr<CellData> data;       // null: not generated yet
        std::vector<uint32_t>     slots;      // pool slot of each live item (UINT32_MAX: none was free)
        size_t first_missing = 0;
        int  level = kLevels;                 // kLevels: nothing live
        bool requested = false;
        bool cols_live = false;
        // The ground under it has changed (wv_ground_changed): it is made again; what stands
        // there stays until the new cell (`fresh`) is in.
        bool stale = false;
        std::shared_ptr<CellData> fresh;
    };
    std::atomic<uint32_t>  ground_serial{0};  // counts changes of the ground: a cell made across one is not used
    std::vector<glm::vec3> ground_changed;    // (chart x, z, radius) of each, until the next scan
    struct Job { CellKey k; bool lite; };
    std::unordered_map<CellKey, Cell, CellHash> cells;
    std::vector<uint32_t> free_slots;
    std::vector<uint32_t> arch_used, arch_quota;
    glm::vec3 scan_eye{1e9f};
    float     scan_far = 0.0f;
    bool      dirty = true;                   // something is still to be applied: scan again next frame
    glm::vec3 last_eye{1e9f};                 // (camera speed)
    std::chrono::steady_clock::time_point last_t{}, scan_t{};
    bool      parked = false;                 // nothing live, nothing queued (too high / too fast to see trees)

    // Background generation.
    std::vector<std::thread> workers;
    std::mutex mu;
    std::condition_variable cv;
    std::vector<Job> jobs;                    // nearest LAST (workers pop the back)
    std::vector<std::pair<CellKey, std::shared_ptr<CellData>>> done;
    bool quit = false;
    // The near field for the grass (wv_nf_poll).
    std::future<NearBake> nf_job;
    NearInputs nf_in, nf_job_in;              // what the last bake was made from, and the one under way
    std::shared_ptr<const NearRaw> nf_raw;    // the last bake before the trees' feet and the decks are cut into it: the next one takes from it
    std::vector<glm::vec3> nf_dug;            // x, z, radius: ground changed since the last bake was asked for
    bool      nf_active = false, nf_valid = false;
    glm::vec2 nf_job_center{0.0f}, nf_center{0.0f};
    glm::vec2 eye_v{0.0f};                    // the eye's way over the ground, m/s, eased (wv_update)
    std::chrono::steady_clock::time_point nf_t0{};
    float     nf_took = 1.0f;                 // s a bake takes, from its asking to its landing (eased)
    // Trees near the eye came in after the last bake was asked for (after a jump, at the start of a game): it has no bare ring round
    // their feet, and they stood in the grass until the window moved, 64 m on. Baked once more when no more of them are coming.
    bool      nf_feet_late = false, nf_job_feet = false;
    std::chrono::steady_clock::time_point nf_feet_t{};
    void feet_came(const CellData* was, const CellData& D, glm::vec2 e) {
        if (!D.trees || glm::distance(glm::vec2(D.items[0].pos_scale.x, D.items[0].pos_scale.z), e) > 300.0f) return;
        // (a cell made again on ground that was refined has the same trees)
        const auto same = [](const VegInstance& a, const VegInstance& b) { return a.pos_scale.x == b.pos_scale.x && a.pos_scale.z == b.pos_scale.z; };
        if (was && was->trees == D.trees && std::equal(D.items.begin(), D.items.begin() + D.trees, was->items.begin(), same)) return;
        nf_feet_late = true; nf_feet_t = std::chrono::steady_clock::now();
    }
    uint32_t  nf_cover_serial = 0;            // the footprint registries (engine/ground_cover.h) as the last bake was asked for
    const globe::Chart* nf_chart = nullptr;     // the chart the bake (or the job) was made in
    const globe::Chart* nf_job_chart = nullptr;
    // The bake's texture is made once; later bakes are copied into it at the start of a frame
    // (record_nf_upload), through one staging buffer per frame in flight - no waiting for the GPU.
    VkImage        nf_image = VK_NULL_HANDLE;
    VkBuffer       nf_stage[kFrameOverlap]{};
    VmaAllocation  nf_stage_alloc[kFrameOverlap]{};
    void*          nf_stage_map[kFrameOverlap]{};
    std::vector<unsigned char> nf_pending;
    bool           nf_upload_pending = false;
    // Read-only for the workers.
    std::vector<int> pines, broads, old_pines, old_broads, bushes;
    stand::Snags snags[2];
    stand::Palette palette;
    wild::Models newer;                            // (the northern trees and bushes of wild_trees.h)
    std::vector<int> river_shrubs;                 // river-bank scrub (world_props.h river_shrub_density)
    std::vector<float> arch_h, arch_trunk;      // (VegArchetype::height, trunk_r)
    std::vector<float> arch_foot;             // (VegArchetype::foot: a tree's bare ring - the drawn ground's rise is measured over it)
    float water_level = 20.9f;
    int   octaves = 10;
    float tree_density = 1.0f, bush_density = 1.0f;
};

uint32_t PlantsSys::wv_quota(size_t a) const {
    if (a >= eng.veg_arch_.size() || eng.veg_arch_[a].species > 2) return 0;
    if (eng.veg_arch_[a].garden >= 0) return garden::LateSlots::capacity + garden::LateSlots::cell_quota;
    size_t n = 0;
    for (const auto& A : eng.veg_arch_) if (A.species <= 2 && A.garden < 0) ++n;
    // Four times an even share: species are not used evenly (pines up high, broadleaf low).
    return uint32_t(std::max<size_t>(4 * size_t(kWvPool) / std::max<size_t>(n, 1), 3000));
}

// The pool's slots sit between the home tile's ordinary instances and the clustered rocks.
void PlantsSys::wv_insert_pool() {
    const uint32_t at = eng.veg_cluster_count_ ? eng.veg_cluster_first_ : uint32_t(eng.veg_inst_cpu_.size());
    // Reserve late home plants before the world slots so a change of chart or
    // a woods reset cannot return their indices to the free list.
    if (!eng.garden_) eng.garden_ = new GardenState();
    eng.garden_->late.reset(at);
    constexpr uint32_t slots = garden::LateSlots::capacity + kWvPool;
    eng.veg_inst_cpu_.insert(eng.veg_inst_cpu_.begin() + at, size_t(slots), VegInstance{});
    eng.veg_world_first_ = at + garden::LateSlots::capacity;
    if (eng.veg_cluster_count_) eng.veg_cluster_first_ += slots;
    else eng.veg_cluster_first_ = uint32_t(eng.veg_inst_cpu_.size());
}

// The near-field ground bake is there and belongs to the chart the engine is in (the shaders'
// nf_setup checks it: scene.globe_info.z).
RainBake PlantsSys::wv_rain_bake() const {
    if (!wv_nf_ok() || eng.wv_->nf_pending.size()!=kNfSide*kNfSide*4) return {};
    return {eng.wv_->nf_pending.data(),kNfSide,eng.wv_->nf_center.x-kNfHalf,eng.wv_->nf_center.y-kNfHalf};
}

bool PlantsSys::wv_nf_ok() const { return eng.wv_ && eng.wv_->nf_valid && eng.wv_->nf_chart == &globe::current(); }

// The engine has changed chart (globe_enter): the same trees stand in the same places of the
// planet, at other coordinates. The cells that are loaded are carried over - each as a
// parallelogram, like generate_cell lays it out - and every live tree's slot on the GPU is
// rewritten where it is, in the same frame: nothing disappears and comes back. What the
// generators had under way is dropped (it was made half in each chart).
void PlantsSys::wv_rechart(const globe::Chart& from, const globe::Chart& to, const globe::Chart* from_ptr) {
    if (!eng.wv_) return;
    WvState& S = *eng.wv_;
    // (the camera's coordinates jump with the chart: not a speed - or the woods would be given up as outrun)
    S.last_eye = glm::vec3(1e9f);
    // The near-field ground bake: after a shift by whole tiles it is the same ground at shifted
    // coordinates - its origin (kept in its first texels) is moved and it stays in use, instead
    // of the grass standing on nothing until a new bake is done.
    {
        auto tiled = [](const globe::Chart& c) { return c.home || (!c.high && c.site <= 0); };
        constexpr size_t N = size_t(kNfSide);
        if (tiled(from) && tiled(to) && S.nf_valid && S.nf_image && S.nf_chart == from_ptr && S.nf_pending.size() == N * N * 4) {
            const glm::dvec2 sh = glm::dvec2(to.tile - from.tile) * globe::kTile;        // old = new + sh
            S.nf_center -= glm::vec2(sh);
            S.nf_raw = nullptr;
            const float ox = S.nf_center.x - kNfHalf, oz = S.nf_center.y - kNfHalf;
            const uint32_t ix = uint32_t(int(std::lround(ox / 64.0f)) + 8388608), iz = uint32_t(int(std::lround(oz / 64.0f)) + 8388608);
            std::vector<unsigned char>& px = S.nf_pending;
            px[0] = (unsigned char)(ix >> 16); px[1] = (unsigned char)(ix >> 8); px[2] = (unsigned char)ix;
            px[4] = (unsigned char)(iz >> 16); px[5] = (unsigned char)(iz >> 8); px[6] = (unsigned char)iz;
            S.nf_upload_pending = true;
            S.nf_chart = &globe::current();
        }
    }
    {
        std::lock_guard<std::mutex> lk(S.mu);
        S.jobs.clear();
        S.done.clear();
    }
    auto conv = [&](const glm::dvec2& p) { return globe::to_chart(to, globe::to_planet(from, p.x, p.y)); };
    for (auto& kv : S.cells) {
        WvState::Cell& c = kv.second;
        c.requested = false;
        if (!c.data || c.data->items.empty()) continue;
        CellData& D = *c.data;
        const glm::dvec2 o(double(D.items[0].pos_scale.x), double(D.items[0].pos_scale.z));
        const glm::dvec2 P0 = conv(o), ax = (conv(o + glm::dvec2(64.0, 0.0)) - P0) / 64.0, az = (conv(o + glm::dvec2(0.0, 64.0)) - P0) / 64.0;
        for (size_t i = 0; i < D.items.size(); ++i) {
            VegInstance& vi = D.items[i];
            const glm::dvec2 dl(double(vi.pos_scale.x) - o.x, double(vi.pos_scale.z) - o.y);
            const glm::dvec2 q = P0 + ax * dl.x + az * dl.y;
            const glm::vec3 shift(float(q.x) - vi.pos_scale.x, 0.0f, float(q.y) - vi.pos_scale.z);
            vi.pos_scale.x = float(q.x); vi.pos_scale.z = float(q.y);
            if (i < D.cols.size()) { D.cols[i].min += shift; D.cols[i].max += shift; }
        }
    }
    // The live ones: the same slots, the new places.
    if (eng.veg_world_first_ == UINT32_MAX || !eng.veg_inst_buf_) { wv_reset(); return; }
    eng.wv_cols_.clear();
    for (auto& kv : S.cells) {
        const WvState::Cell& c = kv.second;
        if (!c.data) continue;
        const CellData& D = *c.data;
        for (size_t i = 0; i < c.slots.size() && i < D.items.size(); ++i) {
            const uint32_t s = c.slots[i];
            if (s == UINT32_MAX) continue;
            eng.touch_veg_instance(eng.veg_world_first_ + s);
            eng.veg_inst_cpu_[eng.veg_world_first_ + s] = D.items[i];
            if (c.cols_live && i < D.trees && i < D.cols.size()) eng.wv_cols_.push_back(D.cols[i]);
        }
    }

    eng.veg_boxes_.reset();
    eng.veg_rt_valid_ = false;                  // the ray-traced tree set is re-picked
    S.scan_eye = glm::vec3(1e9f);           // (the next scan looks at everything from the new place)
    S.dirty = true;
}

void PlantsSys::wv_reset() {

    if (!eng.wv_) return;
    WvState& S = *eng.wv_;
    for (auto& kv : S.cells) { kv.second.slots.clear(); kv.second.first_missing = 0; kv.second.level = kLevels; kv.second.cols_live = false; }
    S.free_slots.resize(kWvPool);
    for (uint32_t i = 0; i < kWvPool; ++i) S.free_slots[i] = kWvPool - 1 - i;
    S.arch_used.assign(eng.veg_arch_.size(), 0);
    S.arch_quota.resize(eng.veg_arch_.size());
    for (size_t a = 0; a < S.arch_quota.size(); ++a)
        S.arch_quota[a] = eng.veg_arch_[a].garden >= 0 ? garden::LateSlots::cell_quota : wv_quota(a);
    eng.wv_cols_.clear();
    S.scan_eye = glm::vec3(1e9f);
    S.dirty = true;
}

void PlantsSys::wv_shutdown() {
    eng.sys<RoadFurnitureSys>().hw_shutdown();
    if (!eng.wv_) return;
    {
        std::lock_guard<std::mutex> lk(eng.wv_->mu);
        eng.wv_->quit = true;
    }
    eng.wv_->cv.notify_all();
    for (auto& t : eng.wv_->workers) if (t.joinable()) t.join();
    if (eng.wv_->nf_active && eng.wv_->nf_job.valid()) eng.wv_->nf_job.wait();
    for (uint32_t i = 0; i < kFrameOverlap; ++i)
        if (eng.wv_->nf_stage[i]) vmaDestroyBuffer(eng.allocator_, eng.wv_->nf_stage[i], eng.wv_->nf_stage_alloc[i]);
    delete eng.wv_;
    eng.wv_ = nullptr;
}

namespace {

// One cell's plants. Pure: depends on the cell and the world formula only.
// A point given in home coordinates, in chart C's.
glm::dvec2 key_to_chart(const globe::Chart& C, const glm::dvec2& k) {
    if (C.home) return k;
    static const globe::Chart home;
    return globe::to_chart(C, globe::to_planet(home, k.x, k.y));
}
glm::dvec2 chart_to_key(const globe::Chart& C, const glm::dvec2& p) {
    return C.home ? p : globe::home_az(globe::to_planet(C, p.x, p.y));
}

// `lite`: only the trees the far levels show (rank under kFarRank[0]) - the same trees, in the
// same order, as the head of the whole cell's list (every decision below is made the same way;
// the others are only skipped sooner).
// (VIBE_LOG_WVEG: cells the generators made since the last line, the time they took, how many were made across a change of chart and not used)
std::atomic<uint64_t> g_gen_us{0};
std::atomic<uint32_t> g_gen_n{0}, g_gen_dropped{0};

// A FAR PLACE PACKAGE'S PLANTING (2026-12-10; wv_plants_set below): the plants of its sidecar's planter / pot / plant
// lines, filed by cell in home coordinates as the woods are - so they stand in every chart, as the trees do. A whole
// cell gets them behind its bushes (live with them: within the nearest level's reach).
// Its TREES stand before the bushes and live one level longer: an avenue or a violet copse is seen from the air and from the road.
struct ExtraPlant { std::string owner; float lx, lz; VegInstance vi; bool land = false, tree = false; };      // (land: its height is over the ground)
std::mutex g_extra_mu;
std::unordered_map<CellKey, std::vector<ExtraPlant>, CellHash> g_extra;

std::shared_ptr<CellData> generate_cell_woods(CellKey key, const VulkanEngine::WvState& S, bool lite);
std::shared_ptr<CellData> generate_cell(CellKey key, const VulkanEngine::WvState& S, bool lite) {
    auto out = generate_cell_woods(key, S, lite);
    if (lite) return out;
    std::vector<ExtraPlant> extra;
    {
        std::lock_guard<std::mutex> lk(g_extra_mu);
        const auto it = g_extra.find(key);
        if (it == g_extra.end()) return out;
        extra = it->second;
    }
    const globe::Chart C = globe::current();
    const glm::dvec2 k0(double(key.x) * double(kCell), double(key.z) * double(kCell));
    std::vector<VegInstance> trees;
    for (const ExtraPlant& e : extra) {
        const glm::dvec2 c = key_to_chart(C, k0 + glm::dvec2(double(e.lx), double(e.lz)));
        VegInstance vi = e.vi;
        vi.pos_scale.x = float(c.x); vi.pos_scale.z = float(c.y);
        if (e.land) vi.pos_scale.y += world_drawn_ground_height(vi.pos_scale.x, vi.pos_scale.z, S.water_level, S.octaves);
        (e.tree ? trees : out->items).push_back(vi);
    }
    out->hand = uint32_t(trees.size());
    out->items.insert(out->items.begin() + out->trees, trees.begin(), trees.end());
    return out;
}
std::shared_ptr<CellData> generate_cell_woods(CellKey key, const VulkanEngine::WvState& S, bool lite) {
    auto out = std::make_shared<CellData>();
    out->lite = lite;
    // (x0, z0, and lx / lz below: home coordinates - what the cell is cut out of)
    const float x0 = float(key.x) * kCell, z0 = float(key.z) * kCell;
    // Where the cell lies in the chart the engine is in: its corner and its two edges (the cell
    // is 128 m: taking it as a parallelogram is exact to a millimetre). At home: itself.
    const uint32_t serial = globe::chart_serial();
    const globe::Chart C = globe::current();
    const glm::dvec2 k0(double(key.x) * double(kCell), double(key.z) * double(kCell));
    const glm::dvec2 c0d = key_to_chart(C, k0);
    const glm::dvec2 exd = C.home ? glm::dvec2(1.0, 0.0) : (key_to_chart(C, k0 + glm::dvec2(double(kCell), 0.0)) - c0d) / double(kCell);
    const glm::dvec2 ezd = C.home ? glm::dvec2(0.0, 1.0) : (key_to_chart(C, k0 + glm::dvec2(0.0, double(kCell))) - c0d) / double(kCell);
    const glm::vec2 c0(c0d), ex(exd), ez(ezd);
    auto cx_of = [&](float lx, float lz) { return c0.x + ex.x * lx + ez.x * lz; };
    auto cz_of = [&](float lx, float lz) { return c0.y + ex.y * lx + ez.y * lz; };
    // Far round the planet the home coordinates stretch (a cell covers less ground than
    // 128 x 128 m): fewer of its candidates are kept, by the same measure.
    const float area = std::clamp(std::abs(ex.x * ez.y - ex.y * ez.x), 0.05f, 1.0f);
    // Wholly inside the home tile's own planting: nothing.
    if (x0 >= -kHomeHalf && x0 + kCell <= kHomeHalf && z0 >= -kHomeHalf && z0 + kCell <= kHomeHalf) return out;
    const float wl = S.water_level;
    // The ground on a 4 m grid (the landscape formula is the cost of a cell): candidates read
    // height and slope from it; a plant that is kept gets its exact height.
    constexpr int G = 33;
    constexpr float gs = kCell / float(G - 1);
    float hg[G * G];
    float hmin = 1e9f, hmax = -1e9f;
    for (int j = 0; j < G; ++j)
        for (int i = 0; i < G; ++i) {
            const float h = world_drawn_ground_height(cx_of(float(i) * gs, float(j) * gs), cz_of(float(i) * gs, float(j) * gs), wl, S.octaves);
            hg[j * G + i] = h;
            hmin = std::min(hmin, h); hmax = std::max(hmax, h);
        }
    // (the long range: its woods climb higher - engine/range.h climate)
    const bool on_range = (C.home || globe::ring_now().on) && range::height(double(x0) + 64.0, double(z0) + 64.0) > 1.f;
    const bool of_home = C.home || globe::ring_now().on;      // (x0, z0: home coordinates; a place's own hill stays green up to its top - engine/green_land.h)
    const auto climate = [&](float h, float lx, float lz) {
        if (of_home) h = green_land::height(h, double(x0 + lx), double(z0 + lz));
        return on_range ? range::climate(h, double(x0 + lx), double(z0 + lz)) : h;
    };
    const float foot = of_home ? green_land::height(hmin, double(x0) + 64.0, double(z0) + 64.0) : hmin;
    const bool above_woods = foot > wl+(on_range ? 900.f : 82.f);      // (64, and the 18 a sheltered hollow is worth: land_lie.h lift)
    const bool on_bruna = hmin < wl+volcano::snags::top_altitude &&
        (C.home || globe::ring_now().on) && volcano::snags::intersects(x0,z0,kCell);
    if (hmax < wl+1.f || (above_woods && !on_bruna && foot > wl+(on_range ? 900.f : 140.f))) return out;      // (140: the last bushes of wild_trees.h)
    auto h_at = [&](float lx, float lz) {
        const float fx = std::clamp(lx / gs, 0.0f, float(G - 1) - 0.001f), fz = std::clamp(lz / gs, 0.0f, float(G - 1) - 0.001f);
        const int ix = int(fx), iz = int(fz);
        const float tx = fx - float(ix), tz = fz - float(iz);
        const float* r0 = &hg[iz * G + ix];
        const float* r1 = r0 + G;
        return (r0[0] * (1.0f - tx) + r0[1] * tx) * (1.0f - tz) + (r1[0] * (1.0f - tx) + r1[1] * tx) * tz;
    };
    auto ny_at = [&](float lx, float lz) {
        const float e = 3.0f;
        const float dx = h_at(lx + e, lz) - h_at(lx - e, lz), dz = h_at(lx, lz + e) - h_at(lx, lz - e);
        return 2.0f * e / std::sqrt(dx * dx + dz * dz + 4.0f * e * e);
    };
    // THE LIE OF THE LAND (engine/land_lie.h): a hollow's wood climbs higher, has alders and birches and stands close; a crest is open. Out of the
    // map round the eye where it lies over the cell (home's chart: the same lattice), else from heights of the cell's own.
    float lie_c[9 * 9] = {};
    static const bool no_lie = std::getenv("VIBE_NO_LAND_LIE") != nullptr;
    if (!no_lie && !on_bruna) {
        constexpr int L = 9, E = L + 2 * land_lie::kReach;
        const auto map = C.home ? land_lie::round_eye() : nullptr;
        if (map && map->serial == serial && map->covers(x0, z0, x0 + kCell, z0 + kCell)) {
            for (int j = 0; j < L; ++j)
                for (int i = 0; i < L; ++i) lie_c[j * L + i] = map->at(x0 + land_lie::kStep * float(i), z0 + land_lie::kStep * float(j));
        } else {
            std::vector<float> hh(size_t(E) * E), ll;
            for (int j = 0; j < E; ++j)
                for (int i = 0; i < E; ++i) {
                    const float lx = land_lie::kStep * float(i - land_lie::kReach), lz = land_lie::kStep * float(j - land_lie::kReach);
                    hh[size_t(j) * E + size_t(i)] = world_drawn_ground_height(cx_of(lx, lz), cz_of(lx, lz), wl, 6);
                }
            land_lie::make(hh.data(), E, E, wl, ll);
            for (int j = 0; j < L; ++j)
                for (int i = 0; i < L; ++i) lie_c[j * L + i] = ll[size_t(j + land_lie::kReach) * E + size_t(i + land_lie::kReach)];
        }
    }
    const auto lie_at = [&](float lx, float lz) { return land_lie::between(lie_c, 9, 9, lx / land_lie::kStep, lz / land_lie::kStep); };
    // (nothing is planted at home - it has its own vegetation - nor on the launch site)
    // (levels/city/world/home.places, layer "trees": the home tile, the launch site, the airfield -
    //  they were named here; engine/world_places.h)
    const places::Registry& PL = places::home();      // (asked each time: the registry is swapped when a package arrives - world_places.h home_add)
    static const int trees_layer = PL.layer("trees");
    auto in_home = [&PL](float x, float z) { return PL.blocked(trees_layer, x, z, 0.0f); };

    // Dry country (engine/climate.h): asked at the cell's corners - it changes over hundreds of metres - and read between.
    climate::Here dry_c[4];
    float dry_max = 0.0f;
    if (!C.home && !globe::ring_now().on)
        for (int k = 0; k < 4; ++k) {
            const float a = (k & 1) ? kCell : 0.0f, b = (k & 2) ? kCell : 0.0f;
            dry_c[k] = climate::here(cx_of(a, b), cz_of(a, b));
            dry_max = std::max(dry_max, dry_c[k].dry);
        }
    auto dry_at = [&](float lx, float lz) {
        climate::Here c;
        if (dry_max < 0.24f) return c;
        const float fx = lx / kCell, fz = lz / kCell;
        c.dry = glm::mix(glm::mix(dry_c[0].dry, dry_c[1].dry, fx), glm::mix(dry_c[2].dry, dry_c[3].dry, fx), fz);
        c.kinds = glm::mix(glm::mix(dry_c[0].kinds, dry_c[1].kinds, fx), glm::mix(dry_c[2].kinds, dry_c[3].kinds, fx), fz);
        return c;
    };

    struct Ranked { float rank; VegInstance vi; collision::AABB col; float reach = 0.0f; };      // (reach: its own, m; 0: by its place in the order)
    std::vector<Ranked> trees;
    // (the drawn ground's rise round a tree's foot: tree_roots.h encode_lift)
    auto lift_foot = [&](Ranked& r, int ai, float h, float scale) {
        if (size_t(ai) >= S.arch_foot.size() || S.arch_foot[size_t(ai)] <= 0.0f) return;
        const float x = r.vi.pos_scale.x, z = r.vi.pos_scale.z, rr = 0.7f * S.arch_foot[size_t(ai)] * scale;
        float sum = 0.0f;
        for (int k = 0; k < 4; ++k)
            sum += std::max(0.0f, raymarch_ground_relief(x + rr * std::cos(1.5708f * float(k)), z + rr * std::sin(1.5708f * float(k)), h, wl));
        r.vi.rot_arch_phase.w = roots::encode_lift(sum / 4.0f);
    };
    const float ts = kCell / float(kTreeGrid);
    const float density=S.tree_density*area;
    constexpr float max_slope_density=std::max(volcano::woodland::max_density,volcano::snags::max_density);
    for (int j = 0; j < kTreeGrid; ++j)
        for (int i = 0; i < kTreeGrid; ++i) {
            uint32_t rs = hash3(uint32_t(key.x), uint32_t(key.z), uint32_t(j * kTreeGrid + i));
            auto u = [&rs]() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return float(rs >> 8) / 16777216.0f; };
            // (jitter kept off the cell's edges: neighbours never stand in each other's trunk)
            const float lx = (float(i) + 0.14f + 0.72f * u()) * ts, lz = (float(j) + 0.14f + 0.72f * u()) * ts;
            const float x = cx_of(lx, lz), z = cz_of(lx, lz);          // (in the chart)
            const float pick = u(), kind = u(), size = u(), oldp = u(), rot = u(), phase = u(), which = u(), rank = u();
            if (in_home(x0 + lx, z0 + lz)) continue;
            // (lite: its rank is at least rank / (1.3 * 1.8), whatever tree it turns out to be)
            if (lite && rank >= kFarRank[0] * 2.34f) continue;
            const float hc = h_at(lx, lz);
            if (hc < wl + 2.0f) continue;
            // A cell can straddle the lowland limit. Use each tree's height
            // so that no square of lowland species shows up along the edge.
            const float lie=lie_at(lx,lz), up=land_lie::lift(climate(hc,lx,lz)-wl,lie);
            const bool high=climate(hc,lx,lz)-up>wl+64.f;
            if (high && (!on_bruna || pick>=max_slope_density*density)) continue;
            const float ny=ny_at(lx,lz);
            float f=high ? 0.f : world_forest(x,z,hc-up,ny,wl)*land_lie::woods(lie);
            volcano::snags::Stand grove;
            if (on_bruna && pick<max_slope_density*density) {
                const float hx=x0+lx, hz=z0+lz;
                const auto ground=volcano::sample(hx,hz);
                if (ground.weight>.02f) {
                    const float allowed=PL.woods(hx,hz);
                    const float live=volcano::woodland::cover(hx,hz,hc-wl,ny,ground)*allowed;
                    if (high) f=live;
                    if (pick<volcano::snags::max_density*density) {
                        grove=volcano::snags::at(hx,hz,hc-wl,ny,ground);
                        grove.density*=allowed*volcano::woodland::dead_share(live)*
                            (1.f-stand::smoothstep(.01f,.35f,volcano::cold::cover(hx,hz)));
                    }
                }
            }
            // (the lone trees of the open land ask the places too - 2026-12-30: a pine stood in the hospital's paving; the woods' `f` always did)
            const float dens = f * f * 0.96f + ((hc - up < wl + 46.0f && ny > 0.8f) ? 0.004f * PL.woods(x0 + lx, z0 + lz) : 0.0f) * (dry_max < 0.24f ? 1.0f : 1.0f - stand::smoothstep(0.26f, 0.46f, dry_at(lx, lz).dry));
            const bool snag=pick<grove.density*density;
            if (!snag && pick>=dens*density) continue;
            if (on_bruna && (volcano::touches_lava(x0+lx,z0+lz,6.f) || volcano::in_giant(x0+lx,z0+lz,.6f))) continue;      // (the streams on the flanks)
            if (world_highway_distance(x, z) < 12.0f || world_site_clearing(x, z) || world_track_works(x, z, 2.0f) || (globe::current().home && trails::home().within(x0+lx, z0+lz, trails::kTree))) continue;
            const float h = world_drawn_ground_height(x, z, wl, S.octaves);
            if (h < wl + 2.0f) continue;
            if (globe::current().home && wc::stream_room(glm::vec2(x, z), wl) < 1.5f) continue;      // (none stands in a stream or a river: engine/water_course.h)
            // (stands, not an even mix: forest_stand.h - in home coordinates, so the same wood from every chart;
            //  the aspect from the cell's own height grid, whose axes are the home axes)
            const float st_dx = h_at(lx + 3.0f, lz) - h_at(lx - 3.0f, lz), st_dz = h_at(lx, lz + 3.0f) - h_at(lx, lz - 3.0f);
            // Use the entire slope for succession from mixed trees to pine.
            const float upland = stand::smoothstep(65.f,.8f*volcano::woodland::treeline,h-wl);
            const float forest_h = high ? 32.f+23.f*upland : h-up;
            const float sunny = -st_dz / std::sqrt(st_dx * st_dx + st_dz * st_dz + 36.0f);
            const bool pine = snag ? kind < grove.pine : kind < stand::pine_share(x0 + lx, z0 + lz, forest_h, wl, sunny);
            // Old-growth stands: patches a few hundred metres across where the veterans stand.
            const float og = (snag || high) ? 0.f : world_forest_flat((x0 + lx) * 0.37f + 5100.0f, (z0 + lz) * 0.37f - 3300.0f, wl + 20.0f, 1.0f, wl);
            const auto& oldp_pool = pine ? S.old_pines : S.old_broads;
            const bool old_tree = og > 0.75f && f > 0.6f && !oldp_pool.empty() && oldp < 0.55f;
            const auto& pool = old_tree ? oldp_pool : (pine ? S.pines : S.broads);
            if (pool.empty()) continue;
            float scale = snag ? (.58f+.72f*size)*grove.size :
                                old_tree ? 0.95f + 0.35f * size : (0.75f + 0.55f * size)*(1.f-.32f*upland)*(1.f+.13f*lie);
            int ai = pool[size_t(which * float(pool.size())) % pool.size()];
            const auto& dead = S.snags[pine ? 0 : 1];
            if (snag) {
                // Bruna's fire-killed trees have their own density and silhouette.
                if (dead.bare < 0) continue;
                ai = dead.bare;
            } else if (!old_tree) {
                const auto tree = stand::grow(S.palette, dead, ai, pine, x0 + lx, z0 + lz,
                    f, h - up - wl, sunny, which, size, scale);
                ai = tree.model;
                scale = tree.scale;
                const int newer = (high || ai == dead.bare || ai == dead.broken) ? -1 : wild::in_wood(x0 + lx, z0 + lz, pine, h - up - wl, f);
                if (newer >= 0 && S.newer.model[newer] >= 0) ai = S.newer.model[newer];
            }
            Ranked r;
            // Big trees outlast small ones as the wood thins with distance.
            r.rank = rank / (scale * (old_tree ? 1.8f : 1.0f));
            if (lite && r.rank >= kFarRank[0]) continue;
            const float bury=(snag || high) ? .05f+.32f*(1.f-ny)*scale : .05f;
            r.vi.pos_scale = glm::vec4(x, h - bury, z, scale);
            r.vi.rot_arch_phase = glm::vec4(rot * 6.2831853f, float(ai), phase * 6.2831853f, 0.0f);
            const float tr = trunk_half(S.arch_trunk[size_t(ai)], scale);
            r.col = { glm::vec3(x - tr, h - 0.5f, z - tr), glm::vec3(x + tr, h + S.arch_h[size_t(ai)] * scale * 0.6f, z + tr), 1 };      // (round: a trunk)
            lift_foot(r, ai, h, scale);
            trees.push_back(r);
        }
    // THE NEWER TREES ON THEIR OWN GRID (2026-12-24: wild_trees.h): copses and lone trees in the open, young ones under
    // the woods, dwarf ones up the hills. The same rule and dice as the home tile's. Not on Bruna: it has its own succession.
    static const bool kNoWild = std::getenv("VIBE_NO_WILD_TREES") != nullptr;
    auto wild_site = [&](const wild::Try& t, float margin, wild::Site& s) {
        const float hx = x0 + t.lx, hz = z0 + t.lz;
        const float hc = h_at(t.lx, t.lz);
        if (hc < wl + 1.8f || in_home(hx, hz)) return false;
        const float dx = h_at(t.lx + 3.0f, t.lz) - h_at(t.lx - 3.0f, t.lz), dz = h_at(t.lx, t.lz + 3.0f) - h_at(t.lx, t.lz - 3.0f);
        const float inv = 1.0f / std::sqrt(dx * dx + dz * dz + 36.0f);
        s = wild::Site{ hx, hz, climate(hc, t.lx, t.lz) - wl, 6.0f * inv, 0.0f, -dz * inv };
        s.lie = lie_at(t.lx, t.lz);
        const float up = land_lie::lift(s.alt, s.lie);
        if (s.ny < 0.62f || s.alt > 140.0f) return false;
        s.alt -= up;
        if (on_bruna && volcano::sample(hx, hz).weight > 0.02f) return false;
        s.allowed = PL.woods(hx, hz);
        if (s.allowed <= 0.0f) return false;
        const float x = cx_of(t.lx, t.lz), z = cz_of(t.lx, t.lz);
        if (globe::current().home && wc::stream_room(glm::vec2(x, z), wl) < 1.5f) return false;      // (none in a stream or a river)
        s.cover = world_forest(x, z, hc - up, s.ny, wl) * land_lie::woods(s.lie);
        if (dry_max >= 0.24f) {
            const climate::Here c = dry_at(t.lx, t.lz);
            const climate::Cover cv = climate::cover(c, globe::to_planet(C, double(x), double(z)), x, z);
            s.dry = c.dry; s.wadi = cv.wadi; s.sand = cv.sand;
        }
        // (beside a river high in the land the ground is as wet as by the sea's level: alders and aspens, wild_trees.h `wet`)
        if (globe::current().home && s.alt > 6.5f && wc::stream_distance(glm::vec2(x, z), wl) < 14.0f) { s.alt = 6.5f; s.cover *= 0.4f; }
        return !(world_highway_distance(x, z) < margin || world_site_clearing(x, z) || world_track_works(x, z, margin - 9.0f) ||
                 (globe::current().home && camps::within(camps::home(), hx, hz, camps::kClear)) ||
                 (globe::current().home && trails::home().within(hx, hz, margin > 11.5f ? trails::kTree : trails::kHalf + 0.5f)));
    };
    const float wild_td = S.tree_density / 1.8f * area, wild_bd = S.bush_density / 1.8f * area;
    if (!kNoWild)
        for (int j = 0; j < wild::kTreeGrid; ++j)
            for (int i = 0; i < wild::kTreeGrid; ++i) {
                const wild::Try t = wild::try_at(key.x, key.z, i, j, false);
                if (t.pick >= wild::kMaxTree * wild_td || (lite && t.rank >= kFarRank[0] * 2.34f)) continue;
                wild::Site s;
                if (!wild_site(t, 12.0f, s)) continue;
                const wild::Plant p = wild::tree_at(s, t, wild_td);
                if (p.kind < 0 || S.newer.model[p.kind] < 0) continue;
                const int ai = S.newer.model[p.kind];
                const float tall = S.arch_h[size_t(ai)] * p.scale;
                Ranked r;
                // (as the woods' trees: the tall ones last longest - a sapling is no more than a speck where they are let go)
                r.rank = t.rank / std::clamp(tall / 11.0f, 0.25f, 1.8f);
                if (lite && r.rank >= kFarRank[0]) continue;
                const float x = cx_of(t.lx, t.lz), z = cz_of(t.lx, t.lz);
                const float h = world_drawn_ground_height(x, z, wl, S.octaves);
                if (h < wl + 2.0f) continue;
                r.vi.pos_scale = glm::vec4(x, h - 0.05f - 0.25f * (1.0f - s.ny) * p.scale, z, p.scale);
                r.vi.rot_arch_phase = glm::vec4(t.rot * 6.2831853f, float(ai), t.phase * 6.2831853f, 0.0f);
                const float tr = trunk_half(S.arch_trunk[size_t(ai)], p.scale);
                r.col = { glm::vec3(x - tr, h - 0.5f, z - tr), glm::vec3(x + tr, h + tall * 0.6f, z + tr), 1 };
                lift_foot(r, ai, h, p.scale);
                trees.push_back(r);
            }
    // (2026-12-25, the owner: "far away we miss something": every bush ended at 260 m, so from there on a river's edge was
    //  a bare line between turf and water. kRiverFarShare of its scrub, the larger ones, now stand in the trees' ranked list:
    //  they thin out with the wood, one by one, over kilometres - each with its own reach, as every tree.)
    constexpr float kRiverFarShare = 0.75f;
    auto river_scrub = [&](bool far_part, auto&& emit) {
        // THE LEVEL FILE'S RIVERS (home.streams `river`, 2026-12-24): willow scrub in thickets along the water's edge, leaning over it,
        // with open bank between them, and on the backs of the gravel islands. Not in the gorge's rock.
        if (S.river_shrubs.empty() || !globe::current().home) return;
        static const bool no_far = std::getenv("VIBE_NO_RIVER_FAR_SCRUB") != nullptr;      // (VIBE_NO_RIVER_FAR_SCRUB=1: all of a river's scrub ends at 260 m, as before 2026-12-25)
        {
            const wc::Course& C = wc::stream(wl);
            const glm::vec2 mid(cx_of(0.5f * kCell, 0.5f * kCell), cz_of(0.5f * kCell, 0.5f * kCell));
            bool near_river = false;
            for (const wc::Run& R : C.runs) {
                if (!R.big() || mid.x < R.bb.x - kCell || mid.y < R.bb.y - kCell || mid.x > R.bb.z + kCell || mid.y > R.bb.w + kCell) continue;
                for (int k = R.first; k <= R.last && !near_river; ++k) near_river = glm::distance(glm::vec2(C.pts[size_t(k)]), mid) < 0.72f * kCell + 55.0f;
            }
            constexpr int kGrid = 48;                                   // 2.7 m cells: one try each
            const float cell = kCell / float(kGrid);
            for (int j = 0; near_river && j < kGrid; ++j)
                for (int i = 0; i < kGrid; ++i) {
                    uint32_t rs = hash3(uint32_t(key.x) + 0xA1DEu, uint32_t(key.z), uint32_t(j * kGrid + i));
                    auto u = [&rs]() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return float(rs >> 8) / 16777216.0f; };
                    const float lx = (float(i) + u()) * cell, lz = (float(j) + u()) * cell;
                    const float x = cx_of(lx, lz), z = cz_of(lx, lz);
                    const float pick = u(), size = u(), rot = u(), phase = u(), which = u();
                    const float far_u = u();
                    const bool  far_one = size > 0.18f && far_u < kRiverFarShare && !no_far;
                    if (far_one != far_part) continue;
                    if (in_home(x0 + lx, z0 + lz)) continue;
                    const wc::At A = wc::at(C, glm::vec2(x, z));
                    if (!A.on || !A.big || A.broad > 0.4f || A.tight > 0.4f || A.rocky > 0.5f) continue;      // (a gravel flat is washed bare by every flood; no foothold under a wall or among the blocks)
                    const float e = A.dist - wc::wet_reach(A);
                    const bool island = e < -4.0f;
                    if (e > 9.0f || (island && !wc::river_island(C, glm::vec2(x, z), 0.28f)) || (!island && e < -0.3f)) continue;
                    const float thicket = 0.6f * stand::vnoise(x / 31.0f + 17.0f, z / 31.0f - 5.0f) + 0.4f * stand::vnoise(x / 9.0f - 3.0f, z / 9.0f + 44.0f);
                    const float d = island ? 0.30f : 0.62f * stand::smoothstep(0.44f, 0.66f, thicket) * (1.0f - stand::smoothstep(3.0f, 9.0f, e));
                    if (pick > d * std::min(S.bush_density, 1.5f)) continue;
                    if (world_highway_distance(x, z) < 11.0f || world_site_clearing(x, z) || world_track_works(x, z, 1.0f)) continue;
                    const float h = world_drawn_ground_height(x, z, wl, S.octaves);
                    if (h < A.surf + 0.12f || h > A.surf + 3.5f || ny_at(lx, lz) < 0.62f) continue;
                    const int ai = S.river_shrubs[size_t(which * float(S.river_shrubs.size())) % S.river_shrubs.size()];
                    VegInstance vi{};
                    vi.pos_scale = glm::vec4(x, h - 0.08f, z, (island ? 0.45f : 0.70f) + 0.65f * size);
                    vi.rot_arch_phase = glm::vec4(rot * 6.2831853f, float(ai), phase * 6.2831853f, 0.0f);
                    emit(vi, glm::fract(phase * 5.37f + which), far_u / kRiverFarShare);
                }
        }
    };
    river_scrub(true, [&](const VegInstance& vi, float, float order) {
        Ranked r;
        r.rank = kFarRank[0] * (0.02f + 0.97f * order);
        r.vi = vi;
        r.reach = veglod::lerp(2300.0f, 700.0f, std::sqrt(order));
        const glm::vec3 p(vi.pos_scale);
        r.col = { p - glm::vec3(0.01f, 3.02f, 0.01f), p - glm::vec3(-0.01f, 3.0f, -0.01f), 1 };      // (a bush is walked through: a speck under the ground)
        trees.push_back(r);
    });
    std::sort(trees.begin(), trees.end(), [](const Ranked& a, const Ranked& b) { return a.rank < b.rank; });
    out->trees = uint32_t(trees.size());
    out->items.reserve(trees.size() + 64);
    out->cols.reserve(trees.size());
    for (const auto& t : trees) {
        out->items.push_back(t.vi);
        if (!lite) out->cols.push_back(t.col);
        for (int l = 0; l < kLevels - kNearLevels; ++l) if (t.rank < kFarRank[l]) ++out->n_far[l];
    }
    // Every tree its own reach, by its place in the rank order (veg_lod.h; it travels in the
    // fraction of the archetype's number - veg_cull.comp fades the tree out toward it).
    for (uint32_t i = 0; i < out->trees; ++i) {
        glm::vec4& r = out->items[i].rot_arch_phase;
        const float whole = veglod::tree_reach(i, out->trees, out->n_far), own = trees[i].reach;
        r.y = veglod::encode_reach(veglod::decode_arch(r.y), own <= 0.0f ? whole : (whole > 0.0f ? std::min(whole, own) : own));
    }
    if (lite) return out;
    if (!kNoWild)
        for (int j = 0; j < wild::kBushGrid; ++j)
            for (int i = 0; i < wild::kBushGrid; ++i) {
                const wild::Try t = wild::try_at(key.x, key.z, i, j, true);
                if (t.pick >= wild::kMaxBush * wild_bd) continue;
                wild::Site s;
                if (!wild_site(t, 11.0f, s)) continue;
                const wild::Plant p = wild::bush_at(s, t, wild_bd);
                if (p.kind < 0 || S.newer.model[p.kind] < 0) continue;
                const float x = cx_of(t.lx, t.lz), z = cz_of(t.lx, t.lz);
                const float h = world_drawn_ground_height(x, z, wl, S.octaves);
                if (h < wl + 1.0f) continue;
                VegInstance vi{};
                vi.pos_scale = glm::vec4(x, h - 0.04f - 0.25f * (1.0f - s.ny) * p.scale, z, p.scale);
                vi.rot_arch_phase = glm::vec4(t.rot * 6.2831853f, veglod::encode_reach(S.newer.model[p.kind], veglod::bush_reach(t.rank)), t.phase * 6.2831853f, 0.0f);
                out->items.push_back(vi);
            }
    if (above_woods && (!on_bruna || hmin>=wl+volcano::woodland::treeline)) return out;

    // Bushes: undergrowth inside the woods and thickets along their edges.
    if (!S.bushes.empty()) {
        const float bs = kCell / float(kBushGrid);
        for (int j = 0; j < kBushGrid; ++j)
            for (int i = 0; i < kBushGrid; ++i) {
                uint32_t rs = hash3(uint32_t(key.x) + 0x51EDu, uint32_t(key.z), uint32_t(j * kBushGrid + i));
                auto u = [&rs]() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return float(rs >> 8) / 16777216.0f; };
                const float lx = (float(i) + u()) * bs, lz = (float(j) + u()) * bs;
                const float pick = u(), size = u(), rot = u(), phase = u(), which = u();
                const float hc=h_at(lx,lz);
                const float lie=lie_at(lx,lz), up_by=land_lie::lift(climate(hc,lx,lz)-wl,lie);
                const bool high=climate(hc,lx,lz)-up_by>wl+64.f;
                const float density_scale=S.bush_density*area;
                if (hc<wl+1.2f || (high && (!on_bruna || pick>=volcano::woodland::scrub_limit*density_scale))) continue;
                const float ny=ny_at(lx,lz);
                if (ny<(high ? .64f : .75f)) continue;
                const float x=cx_of(lx,lz), z=cz_of(lx,lz);
                const float f=ny>=.75f ? world_forest(x,z,hc-up_by,ny,wl)*land_lie::woods(lie) : 0.f;
                const float dens=high ? .18f*stand::smoothstep(.025f,.43f,f) :
                    std::clamp(f * 0.45f + (1.0f - std::abs(f - 0.4f) * 3.0f) * 0.5f, 0.0f, 1.0f) * 0.42f * (f > 0.02f ? 1.0f : 0.0f);
                auto scrub_at=[&](float a,float b,float h,float up) {
                    const float hx=x0+a, hz=z0+b;
                    return volcano::woodland::scrub(hx,hz,h-wl,up,volcano::sample(hx,hz))*PL.woods(hx,hz);
                };
                const float scrub=high ? scrub_at(lx,lz,hc,ny) : 0.f;
                if (pick>=std::max(dens,scrub)*density_scale) continue;
                const bool clump=pick<scrub*density_scale;
                const auto patch = stand::patch(x0+lx, z0+lz, high ? 0.f : f);
                const int ai = S.bushes[stand::shrub_index(patch, x0+lx, z0+lz, hc-up_by-wl, which, int(S.bushes.size()))];
                const float reach=veglod::encode_reach(ai,veglod::bush_reach(glm::fract(phase*5.37f+which)));
                auto plant=[&](float a,float b,float scale,float angle,float wind,float up) {
                    if (in_home(x0+a,z0+b)) return false;
                    if (on_bruna && (volcano::touches_lava(x0+a,z0+b,4.f) || volcano::in_giant(x0+a,z0+b,.8f))) return false;
                    const float px=cx_of(a,b), pz=cz_of(a,b);
                    if (world_highway_distance(px,pz)<11.f || world_site_clearing(px,pz) || world_track_works(px,pz,1.f)) return false;
                    if (globe::current().home && wc::stream_distance(glm::vec2(px, pz), wl) < 0.6f) return false;      // (nor in a stream or a river)
                    const float h=world_drawn_ground_height(px,pz,wl,S.octaves);
                    if (h<wl+1.f) return false;
                    if (on_bruna && volcano::lake::brunaLakeZone({x0+a,z0+b}) &&
                        h<wl+volcano::lake::brunaLakeRise+.4f) return false;
                    const float sink=clump ? scale*(.04f+.28f*(1.f-up)) : 0.f;
                    VegInstance vi{};
                    vi.pos_scale=glm::vec4(px,h-sink,pz,scale);
                    vi.rot_arch_phase=glm::vec4(angle*6.2831853f,reach,wind*6.2831853f,0.f);
                    out->items.push_back(vi);
                    return true;
                };
                const float scale=clump ? (.48f+.47f*size)*(1.f-.29f*(hc-wl)/volcano::woodland::treeline) :
                                  high ? .47f+.58f*size : (.6f+.9f*size)*patch.bush_scale();
                if (!plant(lx,lz,scale,rot,phase,ny) || !clump) continue;
                // One species and fade distance per colony. Each smaller
                // shoot still needs its own ground, clearance and slope.
                const int shoots=u()<.56f ? 2 : 1;
                for (int k=0;k<shoots;++k) {
                    const float angle=rot*6.2831853f+k*(2.2f+1.8f*u());
                    const float r=.57f+1.13f*u();
                    const float a=lx+r*std::cos(angle), b=lz+r*std::sin(angle);
                    if (a<0 || b<0 || a>=kCell || b>=kCell) continue;
                    const float up=ny_at(a,b);
                    if (scrub_at(a,b,h_at(a,b),up)<.32f*scrub) continue;
                    const float shoot_scale=scale*(.48f+.37f*u()), turn=u(), wind=u();
                    plant(a,b,shoot_scale,turn,wind,up);
                }
            }
    }
    if (above_woods) return out;
    // River-bank scrub, where the river crosses this cell (the same rule as on the home tile).
    if (!S.river_shrubs.empty() && x0 + kCell > -85.0f && x0 < 2095.0f && z0 + kCell > -110.0f && z0 < 780.0f) {
        constexpr int kRiverGrid = 40;                              // 3.2 m cells: one try each
        const float rs_cell = kCell / float(kRiverGrid);
        for (int j = 0; j < kRiverGrid; ++j)
            for (int i = 0; i < kRiverGrid; ++i) {
                uint32_t rs = hash3(uint32_t(key.x) + 0xB1FEu, uint32_t(key.z), uint32_t(j * kRiverGrid + i));
                auto u = [&rs]() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return float(rs >> 8) / 16777216.0f; };
                const float lx = (float(i) + u()) * rs_cell, lz = (float(j) + u()) * rs_cell;
                const float x = cx_of(lx, lz), z = cz_of(lx, lz);
                const float pick = u(), size = u(), rot = u(), phase = u(), which = u();
                if (in_home(x0 + lx, z0 + lz)) continue;
                if (world_highway_distance(x, z) < 11.0f || world_site_clearing(x, z) || world_track_works(x, z, 1.0f)) continue;          // (nothing grows on a highway or its verge, nor on a cut track's banks)
                if (world_river_distance(x, z) > 40.0f) continue;
                const float h = world_drawn_ground_height(x, z, wl, S.octaves);
                if (pick > river_shrub_density(x, z, h, ny_at(lx, lz), wl) * S.bush_density * 0.55f) continue;
                const int ai = S.river_shrubs[size_t(which * float(S.river_shrubs.size())) % S.river_shrubs.size()];
                VegInstance vi{};
                vi.pos_scale = glm::vec4(x, h - 0.06f, z, 0.75f + 0.55f * size);
                vi.rot_arch_phase = glm::vec4(rot * 6.2831853f, veglod::encode_reach(ai, veglod::bush_reach(glm::fract(phase * 5.37f + which))), phase * 6.2831853f, 0.0f);
                out->items.push_back(vi);
            }
    }
    // (the level file's rivers: the scrub that is seen from close by only; the rest of it is among the trees above)
    river_scrub(false, [&](const VegInstance& vi, float reach_u, float) {
        out->items.push_back(vi);
        glm::vec4& r = out->items.back().rot_arch_phase;
        r.y = veglod::encode_reach(veglod::decode_arch(r.y), veglod::bush_reach(reach_u));
    });
    return out;
}

}  // namespace

// The ground around the camera for the world's grass (grass_raymarch.frag nf_*): kNfSide x kNfSide m at
// 1 m, re-baked on background threads when the camera has moved 72 m from the last centre, and
// swapped into normal-texture slot kTexVegShade (unused otherwise). Only near the ground and
// outside (or near the edge of) the home tile, where the grass shader has its own baked heights.
// A finished near-field bake goes into its texture here, with the frame's other uploads.
void PlantsSys::record_nf_upload(VkCommandBuffer cmd, uint32_t slot) {
    if (!eng.wv_ || !eng.wv_->nf_upload_pending || !eng.wv_->nf_image) return;
    WvState& S = *eng.wv_;
    S.nf_upload_pending = false;
    constexpr uint32_t N = uint32_t(kNfSide);
    if (S.nf_pending.size() != size_t(N) * N * 4) return;
    slot %= kFrameOverlap;
    if (!S.nf_stage[slot]) {
        VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bci.size = VkDeviceSize(N) * N * 4;
        bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo ai{};
        if (vmaCreateBuffer(eng.allocator_, &bci, &aci, &S.nf_stage[slot], &S.nf_stage_alloc[slot], &ai) != VK_SUCCESS) return;
        S.nf_stage_map[slot] = ai.pMappedData;
    }
    std::memcpy(S.nf_stage_map[slot], S.nf_pending.data(), S.nf_pending.size());
    vmaFlushAllocation(eng.allocator_, S.nf_stage_alloc[slot], 0, VK_WHOLE_SIZE);
    vkinit::transition_image(cmd, S.nf_image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy reg{};
    reg.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    reg.imageExtent = { N, N, 1 };
    vkCmdCopyBufferToImage(cmd, S.nf_stage[slot], S.nf_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
    vkinit::transition_image(cmd, S.nf_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void PlantsSys::wv_nf_invalidate() { if (eng.wv_) eng.wv_->nf_valid = false; }
void PlantsSys::wv_nf_refresh() { if (eng.wv_) eng.wv_->nf_cover_serial = ~decltype(eng.wv_->nf_cover_serial)(0); }

// A far place package's planting (package_stream.cpp pkg_side_apply; `spots`: home coordinates): filed by cell, and the
// cells it touches are made again. Again for the same owner = replaced; an empty list takes it away.
void PlantsSys::wv_plants_set(const std::string& owner, const std::vector<garden::Spot>& spots) {
    glm::dvec2 lo(1e30), hi(-1e30);
    {
        std::lock_guard<std::mutex> lk(g_extra_mu);
        for (auto it = g_extra.begin(); it != g_extra.end();) {
            auto& v = it->second;
            v.erase(std::remove_if(v.begin(), v.end(), [&](const ExtraPlant& e) { return e.owner == owner; }), v.end());
            it = v.empty() ? g_extra.erase(it) : std::next(it);
        }
        for (const garden::Spot& s : spots) {
            ExtraPlant e;
            if (!eng.sys<TownLifeSys>().garden_instance(s, e.vi)) continue;
            // (its reach: a garden plant is seen as far as the bushes of its cell are live, a tree as far as the cell's whole wood)
            const int arch = veglod::decode_arch(e.vi.rot_arch_phase.y);
            e.tree = s.kind >= garden::kWild && eng.veg_arch_[size_t(arch)].species <= 2 && eng.veg_arch_[size_t(arch)].garden < 0;
            e.vi.rot_arch_phase.y = veglod::encode_reach(arch, veglod::kCellReach[e.tree ? 1 : 0] - veglod::kCellMargin);
            const glm::dvec2 p(double(s.pos.x), double(s.pos.z));
            const CellKey k{ int(std::floor(p.x / double(kCell))), int(std::floor(p.y / double(kCell))) };
            e.land = s.land; e.owner = owner; e.lx = float(p.x - double(k.x) * double(kCell)); e.lz = float(p.y - double(k.z) * double(kCell));
            g_extra[k].push_back(e);
            lo = glm::min(lo, p); hi = glm::max(hi, p);
        }
    }
    if (lo.x > hi.x) return;
    const glm::dvec2 c = key_to_chart(globe::current(), 0.5 * (lo + hi));
    wv_ground_changed(glm::vec2(c), float(0.5 * glm::length(hi - lo)) + 2.0f);
}

// The ground within `radius` of a chart position has changed (a region's height tile came,
// went or was edited): the woods' cells there are made again, and whatever a generator has
// under way is not used.
void PlantsSys::wv_ground_changed(glm::vec2 c, float radius) {
    eng.sys<GroundSys>().fine_ground_changed(c, radius);
    if (!eng.wv_) return;
    eng.wv_->ground_serial.fetch_add(1);
    eng.wv_->ground_changed.push_back(glm::vec3(c.x, c.y, radius));
    if (eng.wv_->nf_raw || eng.wv_->nf_active) eng.wv_->nf_dug.push_back(glm::vec3(c.x, c.y, radius));
    eng.wv_->dirty = true;
}

void PlantsSys::wv_nf_poll() {
    if (!eng.wv_ || !eng.scene_desc_set_) return;
    WvState& S = *eng.wv_;
    glm::vec3 eye = S.scan_eye;
    if (eye.x > 1e8f) return;
    // (2026-12-23) A FILM'S CUT TO A PLACE FAR OFF: the bake is waited for, in the frame of the cut. It came three frames late, and the
    // new shot opened on bare ground with the grass jumping up. (story.cpp: story_cut_now - a cut hides one long frame)
    const bool cut = eng.sys<StorySys>().story_cut_now() && glm::distance(glm::vec2(eng.sys<StorySys>().story_eye().x, eng.sys<StorySys>().story_eye().z), S.nf_center) > 72.0f;
    if (cut) { eye = eng.sys<StorySys>().story_eye(); if (S.nf_active && S.nf_job.valid()) S.nf_job.wait(); }
#ifdef __APPLE__
    static      // (clang: std::min takes it by reference inside the job below)
#endif
    constexpr int N = kNfSide;
    // (2026-12-05 "forest": the texture is made at the first call - during loading - and every bake is copied into it with
    //  the frame's uploads, record_nf_upload. It used to be made when the first bake landed, with a wait for the
    //  whole GPU, the first time the camera came within 260 m of the home tile's edge: a 22 ms frame in fast flight.
    //  Until a bake lands nf_valid stays false and nothing reads it.)
    if (!S.nf_image) {
        const std::vector<unsigned char> blank(size_t(N) * N * 4, 255);
        Texture2D t = upload_texture_from_pixels(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_,
                                                 blank.data(), N, N, VK_FORMAT_R8G8B8A8_UNORM, "near_ground", /*compress=*/false);
        if (!t.ok) return;
        texture_upload_batch_sync(eng.device_, eng.allocator_, eng.graphics_queue_);
        vkDeviceWaitIdle(eng.device_);
        TextureSlot old = eng.normal_textures_[kTexVegShade];
        eng.normal_textures_[kTexVegShade] = { t.image, t.alloc, t.view };
        S.nf_image = t.image;
        VkDescriptorImageInfo ii{ eng.material_sampler(), t.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = eng.scene_desc_set_; w.dstBinding = 4; w.dstArrayElement = uint32_t(kTexVegShade); w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &ii;
        vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
        if (old.view) vkDestroyImageView(eng.device_, old.view, nullptr);
        if (old.image) vmaDestroyImage(eng.allocator_, old.image, old.alloc);
    }
    if (S.nf_active && S.nf_job.valid() && S.nf_job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        NearBake bake = S.nf_job.get();
        const std::vector<unsigned char>& px = bake.px;
        S.nf_raw = S.nf_job_chart == &globe::current() ? std::move(bake.raw) : nullptr;
        S.nf_in = std::move(S.nf_job_in);
        S.nf_active = false;
        S.nf_took += 0.4f * (std::min(std::chrono::duration<float>(std::chrono::steady_clock::now() - S.nf_t0).count(), 6.0f) - S.nf_took);
        if (static const bool lg = std::getenv("VIBE_LOG_NF") != nullptr; lg) {
            size_t cut = 0;
            for (size_t k = size_t(N) * 4; k + 3 < px.size(); k += 4) cut += px[k + 3] < 128 ? 1 : 0;
            log::infof("[near-field] bake round (%.0f, %.0f) landed: %zu of %d texels without grass, %zu worked out anew in %.0f ms%s; %zu cut boxes known at home; %.2f s a bake, its middle %.0f m from the eye at %.0f m/s",
                       S.nf_job_center.x, S.nf_job_center.y, cut, N * N, bake.made, double(bake.ms), !bake.wrong ? "" : S.nf_dug.empty() ? " - AND SOME WRONG" : " (the ground changed meanwhile: made anew next)", eng.home_grass_cuts_.size(), double(S.nf_took),
                       double(glm::distance(S.nf_job_center, glm::vec2(eye.x, eye.z))), double(glm::length(S.eye_v)));
        }
        if (S.nf_job_chart != &globe::current()) return;      // (baked for another part of the planet: re-anchored meanwhile)
        if (!S.nf_image) return;
        // The ground texture can already contain bare soil when the lawn mask first
        // arrives. Refresh just the newly covered plots, not the entire ground cache.
        if (px[11]) {
            const glm::vec2 lo = S.nf_job_center - (kNfHalf - 4.f), hi = S.nf_job_center + (kNfHalf - 4.f);
            const glm::vec2 oldLo = S.nf_center - (kNfHalf - 4.f), oldHi = S.nf_center + (kNfHalf - 4.f);
            for (const auto& lawn : eng.home_grass_mown_) {
                const auto& b = lawn.bounds;
                if (!lawn.planted || b.z < lo.x || b.w < lo.y || b.x > hi.x || b.y > hi.y) continue;
                if (S.nf_valid && S.nf_chart == S.nf_job_chart && S.nf_pending[11] &&
                    b.x >= oldLo.x && b.y >= oldLo.y && b.z <= oldHi.x && b.w <= oldHi.y) continue;
                eng.sys<TerrainDataSys>().terrain_bake_redraw(b.x - 1.f, b.y - 1.f, b.z + 1.f, b.w + 1.f);
            }
        }
        // KEPT GROUND (engine/kept_ground.h): the pictures round the eye were drawn as open country's while no bake covered it -
        // at the start of a game, after a jump.
        if (!S.nf_valid || S.nf_job_feet || S.nf_chart != S.nf_job_chart || glm::distance(S.nf_center, S.nf_job_center) > 300.0f) {
            const glm::vec2 lo = glm::max(S.nf_job_center - (kNfHalf - 4.f), glm::vec2(eye.x, eye.z) - 230.f), hi = glm::min(S.nf_job_center + (kNfHalf - 4.f), glm::vec2(eye.x, eye.z) + 230.f);
            if (lo.x < hi.x && lo.y < hi.y) eng.sys<TerrainDataSys>().terrain_bake_redraw(lo.x, lo.y, hi.x, hi.y);
        }
        // (into the texture made at the first call; S.nf_pending is kept: a shift by whole tiles uploads it again with a new origin)
        S.nf_pending = std::move(bake.px);
        S.nf_upload_pending = true;
        S.nf_center = S.nf_job_center;
        S.nf_chart = S.nf_job_chart;
        S.nf_valid = true;
    }
    // THE EDGE GLIDES (2026-12-25): the window moves by 64 m and more at once, and a strip of grass that wide stood up in
    // one frame. What ends the grass is a second window of the same size whose middle follows at a pace (tuft_place.comp nf_rim).
    if (eng.pg_ && S.nf_valid) {
        glm::vec2& m = eng.pg_->near_middle;
        const glm::vec2 to = S.nf_center - m;
        const float d = glm::length(to), go = std::max(25.0f, 1.4f * glm::length(S.eye_v)) * std::max(eng.last_frame_dt_, 0.0f);
        m = cut || d > 400.0f || d <= go || eng.pg_->near_chart != S.nf_chart ? S.nf_center : m + to * (go / d);
        eng.pg_->near_chart = S.nf_chart;
    }
    // eye_height uses water + 60 m off the cone, retaining the 450 m
    // lowland cutoff. A high switchback can still be just under our feet.
    const bool want = std::max(std::abs(eye.x), std::abs(eye.z)) > 1024.0f - (kNfHalf + 4.0f) &&
        volcano::snags::eye_height(eye,eng.rt_.water_level) < 700.f;      // (was 390: coming down, the grass was asked for when it could be seen already)
    if (S.nf_active || !want) return;
    // AHEAD OF WHO FLIES (2026-12-25, the owner: "popping in of grass is also noticeable when flying over terrain"). The window was made
    // round where the eye stood when its bake was asked for: at 120 m/s its front edge lay a hundred metres and more
    // nearer than on foot by the time it landed, and the grass came in blocks in full view. Its middle goes where the eye will be
    // half way through the bake's use; never so far that the ground under the eye leaves it.
    glm::vec2 e2(eye.x, eye.z);
    if (!cut) {
        glm::vec2 lead = S.eye_v * (1.5f * S.nf_took + 0.3f);
        if (const float l = glm::length(lead); l > 260.0f) lead *= 260.0f / l;
        if (glm::length(S.eye_v) > 12.0f) e2 += lead;
    }
    if (S.nf_chart != &globe::current()) S.nf_valid = false;
    // VIBE_TEST_NF_REBAKE=1: bake again every few seconds (the in-frame upload path, without having to move).
    { static const bool rb = std::getenv("VIBE_TEST_NF_REBAKE") != nullptr; if (rb && eng.frame_number_ % 200 == 0) S.nf_valid = false; }
    // (a place's footprints came or went - engine/ground_cover.h: baked again; the old bake stays in use until the new one lands)
    const bool cover_changed = S.nf_valid && S.nf_cover_serial != cover::home().serial() + cover::site().serial() + cover::carried().serial();
    const bool feet_late = S.nf_valid && S.nf_feet_late && std::chrono::steady_clock::now() - S.nf_feet_t > std::chrono::milliseconds(400);
    if (S.nf_valid && !cover_changed && !feet_late && glm::distance(e2, S.nf_center) < 72.0f) return;
    S.nf_job_feet = S.nf_feet_late; S.nf_feet_late = false;
    const glm::vec2 c = glm::round(e2 / 64.0f) * 64.0f;
    S.nf_job_center = c;
    S.nf_job_chart = &globe::current();
    S.nf_active = true;
    S.nf_t0 = std::chrono::steady_clock::now();
    const float wl = S.water_level;
    // At a site (sites.cpp): no grass on its street nor inside what stands there - the bake's
    // alpha carries that (grass_raymarch.frag nf_grass; 255 = grass may grow).
    std::vector<glm::vec4> cut_boxes;          // min x, min z, max x, max z
    Road cut_road;
    if (eng.sys<SitesSys>().site_here() && glm::distance(c, glm::vec2(eng.site_center_.x, eng.site_center_.z)) < 900.0f) {
        cut_road = eng.site_road_;
        for (const auto& a : eng.site_cols_) {
            if (a.max.x - a.min.x < 0.9f && a.max.z - a.min.z < 0.9f) continue;       // (posts, gravestones: grass stands round them)
            cut_boxes.push_back(glm::vec4(a.min.x - 0.35f, a.min.z - 0.35f, a.max.x + 0.35f, a.max.z + 0.35f));
        }
    }
    // What was built beyond the home tile (the pavilion by the launch pad), and every place package's cuts: the
    // CHART's list (package_stream.cpp pkg_lists_sync - home's own at home, the packages' carried into any chart).
        for (const glm::vec4& b : eng.home_grass_cuts_)
            if (b.z > c.x - (kNfHalf + 44.0f) && b.x < c.x + (kNfHalf + 44.0f) && b.w > c.y - (kNfHalf + 44.0f) && b.y < c.y + (kNfHalf + 44.0f)) cut_boxes.push_back(b);
    // Both clipped grass and planted lawns are above the growth threshold (191).
    std::vector<near_ground::Lawn> mown_boxes;
    for (const auto& lawn : eng.home_grass_mown_) {
        const auto& b = lawn.bounds;
        if (b.z > c.x - (kNfHalf + 44.0f) && b.x < c.x + (kNfHalf + 44.0f) && b.w > c.y - (kNfHalf + 44.0f) && b.y < c.y + (kNfHalf + 44.0f)) mown_boxes.push_back(lawn);
    }
    // ... and what is built on the ground to be walked on - a boardwalk, timber stairs, a deck: the footprints the
    // places near this window declared (engine/ground_cover.h: the rule, and why it costs the same with a thousand places).
    std::vector<cover::Strip> decks;
    {
        static const bool off = std::getenv("VIBE_NO_DECK_CUT") != nullptr;      // VIBE_NO_DECK_CUT=1: grass grows through boardwalks and decks again (the footprints are not cut out of the near ground's bake: a before / after picture)
        const glm::vec2 lo = c - (kNfHalf + 2.0f), hi = c + (kNfHalf + 2.0f);
        if (globe::current().home && !off) cover::home().gather(lo, hi, decks);
        if (!globe::current().home && !off) cover::carried().gather(lo, hi, decks);      // (the place packages' walks, carried into this chart)
        if (eng.sys<SitesSys>().site_here() && !off) cover::site().gather(lo, hi, decks);
        S.nf_cover_serial = cover::home().serial() + cover::site().serial() + cover::carried().serial();
    }
    const globe::Ring hw_rg = globe::ring_now();
    const bool hw_cut = (globe::current().home || hw_rg.on) && highway::ready();
    const bool on_cone = hw_rg.on || (globe::current().home &&
        volcano::snags::intersects(c.x-kNfHalf,c.y-kNfHalf,float(kNfSide)));
    // The long range has a climate of its own (engine/range.h): where grass ends is written here, and the header's
    // texel 3 tells the placement not to apply the lowland's snow line in this window (tuft_place.comp nf_range).
    bool on_range = false;
    if (globe::current().home || hw_rg.on)
        for (int q = 0; q < 9; ++q) {
            const glm::dvec2 p(double(c.x) + kNfHalf * double(q % 3 - 1), double(c.y) + kNfHalf * double(q / 3 - 1));
            const glm::dvec2 hp = hw_rg.on ? hw_rg.to_home(p) : p;
            on_range = on_range || range::height(hp.x, hp.y) > 1.0f;
        }
    const bool af_cut = globe::current().home;          // (the airfield: no grass on its paving nor under its floors - engine/airfield.h grass_free)
    // A ring of bare soil round every streamed tree's foot (roots round 2, 2026-12-12 - the home tile's lawn mask
    // has its own: vegetation.cpp veg_cut_grass_rings): the trees of the cells made so far, in this window.
    // The same trees' crowns say where the ground is a wood's floor (near_ground.h wood; shaders/wood_floor.glsl).
    struct Tree { float x, z, foot, crown; bool conifer; };
    std::vector<Tree> rings;
    {
        static const bool off = std::getenv("VIBE_NO_ROOT_RINGS") != nullptr;
        for (const auto& kv : S.cells) {
            if (off) break;
            if (!kv.second.data) continue;      // (it was `break` until 2026-12-30: one cell on its way, and no tree of any other had its ring - after every jump)
            const CellData& D = *kv.second.data;
            for (size_t i = 0; i < D.trees && i < D.items.size(); ++i) {
                const VegInstance& v = D.items[i];
                if (std::abs(v.pos_scale.x - c.x) > kNfHalf + 10.0f || std::abs(v.pos_scale.z - c.y) > kNfHalf + 10.0f) continue;
                const size_t a = size_t(veglod::decode_arch(v.rot_arch_phase.y));
                if (a >= eng.veg_arch_.size() || eng.veg_arch_[a].foot <= 0.0f) continue;
                const VegArchetype& A = eng.veg_arch_[a];
                rings.push_back({ v.pos_scale.x, v.pos_scale.z, A.foot * v.pos_scale.w, A.dead ? 0.0f : 0.95f * A.radius * v.pos_scale.w, A.species == 0 });
            }
        }
    }
    const bool in_home_chart = globe::current().home;
    const bool dry_here = !in_home_chart && !globe::ring_now().on;
    const globe::Chart nf_chart_now = globe::current();
    // WHAT THE LAST BAKE HAS ALREADY (2026-12-29): the window moves in steps of 64 m and nine tenths of it were worked out again, a
    // million heights each time - a core's work while one drives. A metre keeps its texel while nothing it was made from changed:
    // the ground dug since, the footprints and lawns that came or went, and the few switches of the whole window.
    S.nf_job_in = NearInputs{ c, &globe::current(), wl, hw_cut ? highway::line_count() : -1, on_cone, on_range,
                              eng.sys<SitesSys>().site_here(), near_sorted(cut_boxes), near_sorted(mown_boxes) };
    std::shared_ptr<const NearRaw> had = S.nf_raw && S.nf_job_in.alike(S.nf_in) ? S.nf_raw : nullptr;
    std::vector<glm::vec4> redo;
    if (had) {
        near_changes(S.nf_in.cuts, S.nf_job_in.cuts, 1.45f * 22.0f + 1.0f, redo);      // (kept_ground.h stamp: how far round a footprint the ground is kept)
        near_changes(S.nf_in.lawns, S.nf_job_in.lawns, 1.0f, redo);
        for (const glm::vec3& g : S.nf_dug) redo.push_back(glm::vec4(g.x - g.z - 1.0f, g.y - g.z - 1.0f, g.x + g.z + 1.0f, g.y + g.z + 1.0f));
    }
    S.nf_dug.clear();
    // Nothing round the eye at all - after a jump, at a hole just dug: at the frame's own priority. At the loaders' a machine busy with
    // something else left the player 15 s in a wood without a blade of grass.
    const bool urgent = !S.nf_valid || glm::distance(e2, S.nf_center) > kNfHalf;
    static const bool check = std::getenv("VIBE_TEST_NF_CHECK") != nullptr;      // VIBE_TEST_NF_CHECK=1: every bake of the near ground is made whole as well and compared with the one that took from the last (with VIBE_LOG_NF=1)
    S.nf_job = std::async(std::launch::async, [had, had_c = S.nf_in.c, redo = std::move(redo), urgent, dry_here, nf_chart_now, in_home_chart, c, wl, cut_boxes, mown_boxes, cut_road, hw_cut, hw_rg, af_cut, decks, rings, on_cone, on_range]() {
        const auto t0 = std::chrono::steady_clock::now();
        std::optional<jobs::LowPriority> bg; if (!urgent) bg.emplace();      // (no slot of the streaming: in a town seen for the first time every one is held for seconds by a building being cooked, and the ground lay bare)
        std::vector<unsigned char> px(size_t(N) * N * 4, 255);
        const float ox = c.x - kNfHalf, oz = c.y - kNfHalf;
        std::vector<float> kept_q(size_t(N) * N, kept::kFar);      // (KEPT GROUND round what is built: engine/kept_ground.h)
        for (const glm::vec4& b : cut_boxes) kept::stamp(kept_q, N, ox, oz, b);
        const unsigned nt = urgent ? std::clamp(std::thread::hardware_concurrency() / 2u, 1u, 8u) : std::clamp(std::thread::hardware_concurrency() / 3u, 1u, 6u);
        std::vector<std::thread> th;
        // The climate every 16 m (engine/climate.h: it changes over hundreds of metres), read between.
        constexpr int kDry = 16, kDryN = N / kDry + 2;
        std::vector<climate::Here> dry;
        bool any_dry = false;
        if (dry_here) {
            dry.resize(size_t(kDryN) * kDryN);
            for (int j = 0; j < kDryN; ++j)
                for (int i = 0; i < kDryN; ++i) {
                    climate::Here& c = dry[size_t(j) * kDryN + i] = climate::here(ox + float(i * kDry), oz + float(j * kDry));
                    any_dry |= c.dry > 0.24f;
                }
        }
        // Which metres are taken from the last bake (its row 0 is the header: not a metre).
        std::vector<unsigned char> keep;
        const int di = int(std::lround(c.x - had_c.x)), dj = int(std::lround(c.y - had_c.y));
        size_t made = size_t(N) * (N - 1);
        if (had && had->any_dry == any_dry && std::abs(di) < N && std::abs(dj) < N) {
            keep.assign(size_t(N) * N, 0);
            for (int j = std::max(1, 1 - dj); j < std::min(N, N - dj); ++j)
                std::memset(&keep[size_t(j) * N + size_t(std::max(0, -di))], 1, size_t(N - std::abs(di)));
            for (const glm::vec4& b : redo) {
                const int i0 = std::max(0, int(std::floor(b.x - ox))), i1 = std::min(N - 1, int(std::ceil(b.z - ox)));
                for (int j = std::max(0, int(std::floor(b.y - oz))); i0 <= i1 && j <= std::min(N - 1, int(std::ceil(b.w - oz))); ++j)
                    std::memset(&keep[size_t(j) * N + size_t(i0)], 0, size_t(i1 - i0 + 1));
            }
            made -= size_t(std::count(keep.begin(), keep.end(), (unsigned char)1));
        }
        const auto fill = [&](std::vector<unsigned char>& px, bool whole) {
        th.clear();
        for (unsigned t = 0; t < nt; ++t)
            th.emplace_back([&, t]() {
                std::optional<jobs::LowPriority> lp; if (!urgent) lp.emplace();
                for (int j = 1 + int(t); j < N; j += int(nt))
                    for (int i = 0; i < N; ++i) {
                        if (!whole && keep[size_t(j) * N + size_t(i)]) {
                            std::memcpy(&px[(size_t(j) * N + size_t(i)) * 4], &had->px[(size_t(j + dj) * N + size_t(i + di)) * 4], 4);
                            continue;
                        }
                        // (9 octaves: what the grass stands on at home too - the bake there is 9 octaves)
                        const float h = world_drawn_ground_height(ox + float(i), oz + float(j), wl, 9);
                        unsigned char* p = &px[(size_t(j) * N + size_t(i)) * 4];
                        near_ground::pack(p,h);
                        float hwd = 1e9f;
                        bool bare=false;
                        // (a stream's or a river's bed: no grass, no flowers in the water - loose stones may lie there. 2026-12-24)
                        if (in_home_chart && wc::stream_surface(glm::vec2(ox + float(i), oz + float(j)), wl) > h - 0.06f) bare = true;
                        // (nor on the bedrock in a river's falls: it wore a wig of grass)
                        if (in_home_chart && !bare && wc::river_bedrock(wc::stream(wl), glm::vec2(ox + float(i), oz + float(j)))) bare = true;
                        if (hw_cut || on_cone || on_range) {
                            const glm::dvec2 hh = hw_rg.on ? hw_rg.to_home(glm::dvec2(double(ox + float(i)), double(oz + float(j)))) : glm::dvec2(double(ox + float(i)), double(oz + float(j)));
                            const float hx=float(hh.x), hz=float(hh.y);
                            if (hw_cut) hwd=highway::distance(hx,hz);
                            if (on_range) bare=bare || range::climate(h,hh.x,hh.y)>138.f+10.f*stand::vnoise(hx/9.f,hz/9.f);
                            if (on_cone) {
                                hwd=std::min(hwd,volcano::sample(hx,hz).road);
                                bare=bare || (h>wl+64.f && (volcano::cold::cover(hx,hz)>=volcano::woodland::bare_bed || volcano::touches_lava(hx,hz,2.5f)));
                            }
                        }
                        {
                            float q = kept_q[size_t(j) * N + size_t(i)];
                            if (hwd < 20.0f) q = std::min(q, kept::road_q(hwd - road_surface::verge_edge(ox + float(i), oz + float(j))));
                            near_ground::tag_kept(p, kept::share(q, ox + float(i), oz + float(j)));
                        }
                        if (!cut_road.empty() || !cut_boxes.empty() || hwd < 12.0f) {
                            const float x = ox + float(i), z = oz + float(j);
                            // (a highway: none on it or its verge - and the verge's outer edge wanders, road_surface.h verge_edge:
                            //  the blades begin where the ground shader ends the gravel, 2026-12-03)
                            const float past = hwd - road_surface::verge_edge(x, z);
                            float keep = glm::clamp((past + 0.5f) / 1.0f, 0.0f, 1.0f);
                            bool  verge = keep < 0.4f && !any_dry && !kept::hook_off();      // (tufts come back through its gravel: near_ground.h verge)
                            for (const glm::vec4& b : cut_boxes)
                                if (x >= b.x && x <= b.z && z >= b.y && z <= b.w) { keep = 0.0f; verge = false; break; }
                            if ((keep > 0.0f || verge) && !cut_road.empty() && x > cut_road.bb_min.x && x < cut_road.bb_max.x &&
                                z > cut_road.bb_min.y && z < cut_road.bb_max.y) {
                                const float d = cut_road.distance(x, z);
                                keep = glm::clamp((d - cut_road.half_width - 0.2f) / 1.4f, 0.0f, 1.0f);
                                verge = false;
                            }
                            // (nor on the paving between a ramp and its road, whose two verges meet there: 2026-12-29, blades stood in the asphalt)
                            if (float gore = 0.0f; hwd < 12.0f && ramp_gore_at(x, z, gore)) { keep = 0.0f; verge = false; }
                            p[3] = (unsigned char)(keep * 255.0f + 0.5f);
                            if (verge) p[3] = near_ground::verge(hwd, past);
                            else if (hwd < 20.0f && past > -0.1f && past < 0.5f && p[3] > 100 && !any_dry && !kept::hook_off()) p[3] = 255;      // (the turf whole from the verge on: no bald step between them)
                            if (p[3] == near_ground::planted) --p[3]; // reserve the tag along graded verges
                        }
                        // Dry country: fewer and fewer tufts, at last none; no stone either on loose sand.
                        if (any_dry && p[3] == 255) {
                            const int a = i / kDry, b = j / kDry;
                            const float fx = float(i % kDry) / kDry, fz = float(j % kDry) / kDry;
                            const climate::Here *q0 = &dry[size_t(b) * kDryN + a], *q1 = q0 + kDryN;
                            climate::Here c;
                            c.dry = glm::mix(glm::mix(q0[0].dry, q0[1].dry, fx), glm::mix(q1[0].dry, q1[1].dry, fx), fz);
                            c.kinds = glm::mix(glm::mix(q0[0].kinds, q0[1].kinds, fx), glm::mix(q1[0].kinds, q1[1].kinds, fx), fz);
                            const climate::Cover cv = climate::cover(c, globe::to_planet(nf_chart_now, double(ox) + i, double(oz) + j), ox + float(i), oz + float(j));
                            // (its readers: smoothstep(64, 191); 204 - 240 would be a mown lawn)
                            if (cv.grass < 0.995f) p[3] = (unsigned char)(64.0f + 127.0f * cv.grass);
                            if (cv.sand > 0.5f) p[3] = 0;
                        }
                        // 63 excludes grass but still permits loose stones.
                        // Preserve zero for paving, where neither can grow.
                        if (bare && p[3]>63) p[3]=63;
                        if (h >= near_ground::limit) p[3] = 0;
                        // (the race circuit from rail to rail: its lawn is the ground's own picture)
                        if (hw_cut && in_home_chart && hwd < 19.0f && northbank::kept_strip(ox + float(i), oz + float(j))) p[3] = 0;
                        if (p[3] == 255 && !mown_boxes.empty()) {
                            const float x = ox + float(i), z = oz + float(j);
                            for (const auto& lawn : mown_boxes) {
                                const auto& b = lawn.bounds;
                                if (x < b.x || x > b.z || z < b.y || z > b.w) continue;
                                p[3] = lawn.planted ? near_ground::planted : near_ground::mown;
                                if (lawn.planted) break;
                            }
                        }
                        if (af_cut && airfield::grass_free(ox + float(i), oz + float(j))) p[3] = 0;
                        // (a cut track: no blades on its bed and raw cut bank - highway.h in_track_works -, a thinner cover where the land's own
                        //  has come back: cut_track.h regrown)
                        bool regrown = false;
                        if (hw_cut && p[3] > 0 && hwd < 64.0f && world_track_works(ox + float(i), oz + float(j), 0.0f, &regrown))
                            p[3] = regrown ? 150 : 0;
                    }
            });
        for (auto& x : th) x.join();
        };
        fill(px, keep.empty());
        NearBake out;
        if (check && !keep.empty()) {
            std::vector<unsigned char> whole(size_t(N) * N * 4, 255);
            fill(whole, true);
            for (size_t k = 0; k < whole.size(); k += 4) out.wrong += std::memcmp(&whole[k], &px[k], 4) != 0 ? 1 : 0;
        }
        out.raw = std::make_shared<const NearRaw>(NearRaw{ px, any_dry });
        // THE TREES (near_ground.h foot, wood). First what stands under their crowns, open ground only: the cover adds up as on the home
        // tile (world_textures.cpp bake_veg_shade_pixels), the conifers' part beside it.
        {
            std::vector<glm::vec2> open(size_t(N) * N, glm::vec2(1.0f));      // the sky left by all crowns, by the broadleaf ones
            for (const Tree& g : rings) {
                const float r = g.crown, inv = 1.0f / std::max(r * r, 1.0f);
                if (r <= 1.0f) continue;
                const int i0 = std::max(0, int(g.x - r - ox)), i1 = std::min(N - 1, int(g.x + r - ox) + 1);
                const int j0 = std::max(1, int(g.z - r - oz)), j1 = std::min(N - 1, int(g.z + r - oz) + 1);
                for (int j = j0; j <= j1; ++j) {
                    const float dz = oz + float(j) - g.z;
                    for (int i = i0; i <= i1; ++i) {
                        const float dx = ox + float(i) - g.x, d2 = (dx * dx + dz * dz) * inv;
                        if (d2 >= 1.0f) continue;
                        const float left = 1.0f - (1.0f - d2) * (1.0f - d2);
                        glm::vec2& o = open[size_t(j) * N + size_t(i)];
                        o.x *= left;
                        if (!g.conifer) o.y *= left;
                    }
                }
            }
            for (size_t k = size_t(N); k < open.size(); ++k)
                if (unsigned char& al = px[k * 4 + 3]; al == 255 && open[k].x < 0.93f)
                    al = near_ground::wood(1.0f - open[k].x, open[k].y > std::sqrt(open[k].x));
        }
        // Then their feet (roots round 3). 0 (a road, a building) stays 0: never raised.
        for (const Tree& g : rings) {
            const float outer = g.foot + 1.2f, inner = 0.45f * g.foot;
            const int i0 = std::max(0, int(g.x - outer - ox)), i1 = std::min(N - 1, int(g.x + outer - ox) + 1);
            const int j0 = std::max(1, int(g.z - outer - oz)), j1 = std::min(N - 1, int(g.z + outer - oz) + 1);
            for (int j = j0; j <= j1; ++j)
                for (int i = i0; i <= i1; ++i) {
                    const float t = std::clamp((std::hypot(ox + float(i) - g.x, oz + float(j) - g.z) - inner) / (outer - inner), 0.0f, 1.0f);
                    unsigned char& al = px[(size_t(j) * N + size_t(i)) * 4 + 3];
                    const float s = 1.0f - t * t * (3.0f - 2.0f * t);
                    al = near_ground::with_foot(al, s, g.conifer);
                }
        }
        cover::cut_alpha(px.data(), N, ox, oz, 1.0f, decks, cover::bake_reach(1.0f), 1);      // (row 0 is the bake's own header)
        const uint32_t ix = uint32_t(int(std::lround(ox / 64.0f)) + 8388608), iz = uint32_t(int(std::lround(oz / 64.0f)) + 8388608);
        px[0] = (unsigned char)(ix >> 16); px[1] = (unsigned char)(ix >> 8); px[2] = (unsigned char)ix;
        px[4] = (unsigned char)(iz >> 16); px[5] = (unsigned char)(iz >> 8); px[6] = (unsigned char)iz;
        px[12] = on_range ? 1 : 0;
        px[8] = 77; px[9] = 123; px[10] = 201;
        // Header alpha saves a terrain texture read in windows without planted turf.
        px[11] = std::any_of(mown_boxes.begin(), mown_boxes.end(), [](const auto& lawn) { return lawn.planted; }) ? 255 : 0;
        out.px = std::move(px); out.made = made;
        out.ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return out;
    });
    if (cut) { S.nf_job.wait(); wv_nf_poll(); }      // (it lands now: nf_center is then the new place, so this ends here)
}

void PlantsSys::wv_update(glm::vec3 eye) {
    if (eng.veg_world_first_ == UINT32_MAX || !eng.veg_inst_buf_ || eng.veg_arch_.empty()) return;
    static const bool off = std::getenv("VIBE_NO_WORLD_VEG") != nullptr;
    if (off) return;
    if (!eng.wv_) {
        eng.wv_ = new WvState();
        WvState& S = *eng.wv_;
        for (size_t a = 0; a < eng.veg_arch_.size(); ++a) {
            const auto& A = eng.veg_arch_[a];
            S.arch_h.push_back(A.height); S.arch_trunk.push_back(A.trunk_r);
            S.arch_foot.push_back(A.foot);
            if (A.garden >= 0) continue;                                         // (garden plants: only in the buildings' planters - garden.h)
            if (A.wild >= 0) { S.newer.model[A.wild] = int(a); continue; }
            if (A.species < 2 && !A.dead && !A.old) S.palette.add(A.lods[0].card_cell, int(a));
            if (A.dead && A.species < 2) {
                auto& pool = S.snags[A.species];
                (A.broken ? pool.broken : pool.bare) = int(a);
            }
            else if (A.species == 0) (A.old ? S.old_pines : S.pines).push_back(int(a));
            else if (A.species == 1) (A.old ? S.old_broads : S.broads).push_back(int(a));
            else if (A.species == 2) (A.riverside ? S.river_shrubs : S.bushes).push_back(int(a));
        }
        S.water_level  = eng.rt_.water_level;
        S.octaves      = std::clamp(eng.rt_.terrain_raymarch_octaves, 4, 24);
        S.tree_density = glm::clamp(eng.rt_.forest_density, 0.0f, 2.0f);
        S.bush_density = glm::clamp(eng.rt_.bush_density, 0.0f, 2.0f);
        wv_reset();
        const unsigned nt = std::clamp(std::thread::hardware_concurrency() / 3u, 1u, 4u);
        for (unsigned t = 0; t < nt; ++t)
            S.workers.emplace_back([this]() {
                jobs::LowPriority lp;
                WvState& W = *eng.wv_;
                for (;;) {
                    WvState::Job k;
                    {
                        std::unique_lock<std::mutex> lk(W.mu);
                        W.cv.wait(lk, [&]() { return W.quit || !W.jobs.empty(); });
                        if (W.quit) return;
                        k = W.jobs.back();
                        W.jobs.pop_back();
                    }
                    const uint32_t serial0 = globe::chart_serial();
                    const uint32_t ground0 = W.ground_serial.load();
                    const auto g0 = std::chrono::steady_clock::now();
                    auto d = generate_cell(k.k, W, k.lite);
                    g_gen_us.fetch_add(uint64_t(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - g0).count()));
                    g_gen_n.fetch_add(1);
                    if (serial0 != globe::chart_serial()) { g_gen_dropped.fetch_add(1); continue; }        // (made while the engine changed chart: half in each - not used)
                    d->ground_serial = ground0;
                    std::lock_guard<std::mutex> lk(W.mu);
                    W.done.emplace_back(k.k, std::move(d));
                }
            });
        log::infof("[wveg] world vegetation: %u slots, %u generator threads", unsigned(kWvPool), nt);
    }
    WvState& S = *eng.wv_;

    // Take what the generators finished.
    {
        std::lock_guard<std::mutex> lk(S.mu);
        for (auto& d : S.done) {
            auto it = S.cells.find(d.first);
            // (made on the ground as it was before a height tile came or went: asked for again by the scan)
            if (d.second->ground_serial != S.ground_serial.load()) { S.dirty = true; continue; }
            if (it == S.cells.end()) continue;
            // A distant request can finish after promotion, including
            // while a terrain refresh is pending. Never downgrade a
            // complete cell or its pending replacement in that case.
            auto& cell = it->second;
            if (d.second->lite && ((cell.data && !cell.data->lite) ||
                                   (cell.fresh && !cell.fresh->lite))) continue;
            if (cell.stale) { cell.fresh = std::move(d.second); S.dirty = true; continue; }
            // (a lite cell never replaces a whole one; a whole one takes over a lite one's live
            //  slots as they are - the lite trees are the head of its list)
            S.feet_came(cell.data.get(), *d.second, glm::vec2(eye.x, eye.z));
            cell.data = std::move(d.second);
            S.dirty = true;
        }
        S.done.clear();
    }
    // The ground has changed somewhere (a region's height tile: regions.cpp): the cells there
    // are made again on the new ground.
    if (!S.ground_changed.empty()) {
        const globe::Chart& GC0 = globe::current();
        for (auto& kv : S.cells) {
            if (!kv.second.data) continue;
            const glm::dvec2 cc = key_to_chart(GC0, glm::dvec2((double(kv.first.x) + 0.5) * double(kCell), (double(kv.first.z) + 0.5) * double(kCell)));
            for (const glm::vec3& g : S.ground_changed)
                if (glm::distance(glm::vec2(cc), glm::vec2(g.x, g.y)) < g.z + kCell) { kv.second.stale = true; kv.second.fresh.reset(); S.dirty = true; break; }
        }
        S.ground_changed.clear();
    }

    const float far_m = std::min(eng.object_far_, eng.rt_.tree_draw_distance) + veglod::kCellMargin;
    // Camera speed. Above the height from which no tree can be seen, and while travelling faster
    // than cells could ever be generated for (space flight covers kilometres a frame), there is
    // nothing to do: everything is given back once and the generators' queue is emptied. This
    // was the frame-rate drop in space - a full rescan and thousands of new requests every frame.
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::max(std::chrono::duration<float>(now - S.last_t).count(), 1e-3f);
    // THE SPEED IS THE GAME'S, NOT THE CLOCK'S (2026-12-01, the owner flying: "trees suddenly
    // disappearing and appearing again ... multiple times"). It was the eye's move divided by the
    // wall clock's time between two calls - but the game moves by its own step: the frame after
    // a hitch catches up a long step in a short moment, a frame-generated frame is half as long
    // as its step, a seat entered or a chart changed is a jump. Each read as thousands of
    // metres a second, and at over 900 everything is given back and made again - every tree in
    // sight gone and growing back, 559 times in one test flight at 290 m/s. Now: the move over
    // the game's step, and "too fast" only when it has been so for half a second on end.
    const float step = std::max(eng.last_frame_dt_, 1e-3f);
    const float speed = S.last_eye.x > 1e8f ? 0.0f : glm::distance(eye, S.last_eye) / step;
    {   // (a jump - a seat, a chart, a cut - is no speed)
        const glm::vec2 v = S.last_eye.x > 1e8f || speed > 2500.0f ? glm::vec2(0.0f) : glm::vec2(eye.x - S.last_eye.x, eye.z - S.last_eye.z) / step;
        S.eye_v += (v - S.eye_v) * (1.0f - std::exp(-step / 0.25f));
    }
    S.last_eye = eye; S.last_t = now;
    static float fast_s = 0.0f;
    // (2026-12-25, the owner: "when flying fast ... all removed and then added again", his log: "the woods given up: height 765 m,
    //  speed 1378 m/s". The free flight does 1400 m/s, so 900 was no limit for space but one the player crosses: the far cells
    //  cost a fraction of a millisecond each and what is in range stays while new ones come. Only what crosses the whole circle
    //  of trees in under a second outruns them.)
    static const float kOutrun = [] { const char* e = std::getenv("VIBE_WVEG_OUTRUN"); return e ? float(std::atof(e)) : 5000.0f; }();      // VIBE_WVEG_OUTRUN=<m/s>: the speed the streamed woods are given up at (900: as before 2026-12-25)
    const bool film = FilmSys::on();      // (a planned flight is filmed picture by picture: it may be as fast as it likes, its woods stay)
    fast_s = speed > kOutrun && !film ? fast_s + step : 0.0f;
    const float eye_h = volcano::snags::eye_height(eye,eng.rt_.water_level);
    const float height = eye_h+60.f;
    // (given up well above where the last tree fades, taken up again lower: going up and down through one height does not
    //  plant the whole circle anew each time)
    if (height > far_m + (S.parked ? 400.0f : 900.0f) || fast_s > 0.5f) {
        if (!S.parked) {
            {
                std::lock_guard<std::mutex> lk(S.mu);
                S.jobs.clear();
            }
            bool any = false;
            for (auto& kv : S.cells) {
                WvState::Cell& c = kv.second;
                if (c.data && !c.slots.empty()) {
                    for (size_t i = 0; i < c.slots.size(); ++i) {
                        const uint32_t sl = c.slots[i];
                        if (sl == UINT32_MAX) continue;
                        eng.touch_veg_instance(eng.veg_world_first_ + sl);
                        eng.veg_inst_cpu_[eng.veg_world_first_ + sl].pos_scale.w = 0.0f;
                        any = true;
                    }
                }
            }
            S.cells.clear();
            S.free_slots.resize(kWvPool);
            for (uint32_t i = 0; i < kWvPool; ++i) S.free_slots[i] = kWvPool - 1 - i;
            S.arch_used.assign(eng.veg_arch_.size(), 0);
            if (!eng.wv_cols_.empty()) { eng.wv_cols_.clear(); eng.near_static_src_[0] = SIZE_MAX; }
            if (any) {
                eng.veg_boxes_.reset();
                eng.veg_rt_valid_ = false;
            }
            S.parked = true;
            log::infof("[wveg] the woods given up: height %.0f m, speed %.0f m/s for %.1f s (the eye moved %.1f m in a step of %.2f ms)", double(height), double(speed), double(fast_s), double(speed * step), double(step) * 1000.0);
        }
        S.scan_eye = eye;                       // (the near-field bake reads it)
        return;
    }
    const bool moved = S.parked || glm::distance(glm::vec2(eye.x, eye.z), glm::vec2(S.scan_eye.x, S.scan_eye.z)) > 24.0f ||
                       std::abs(eye.y - S.scan_eye.y) > 24.0f || std::abs(far_m - S.scan_far) > 1.0f;
    {   // (VIBE_LOG_WVEG: a scan every two seconds even when nothing changed, for its log line)
        static const bool log_scan = std::getenv("VIBE_LOG_WVEG") != nullptr;
        if (log_scan && std::chrono::duration<float>(now - S.scan_t).count() > 2.0f) S.dirty = true;
    }
    if (!moved && !S.dirty) return;
    // At most ten scans a second (a scan walks every cell in range).
    if (!S.parked && !film && std::chrono::duration<float>(now - S.scan_t).count() < 0.1f) { S.dirty = true; return; }
    S.parked = false;
    S.scan_t = now;
    S.scan_eye = eye; S.scan_far = far_m; S.dirty = false;

    // (VIBE_LOG_VEGLOD counts the plants that come or go while they can be seen - "pops": with the
    //  reaches none should, veg_lod.h)
    const float pop_far = std::min(eng.object_far_, eng.rt_.tree_draw_distance);
    auto in_sight = [&](const VegInstance& vi) {
        const float d = glm::distance(glm::vec3(vi.pos_scale), eye);
        if (d > pop_far) return false;
        return veglod::hook_no_fade() || veglod::presence_reach(veglod::decode_reach(vi.rot_arch_phase.y), std::max(d, eye_h)) > 0.03f;
    };
    vegrt::StreamWrites writes;
    // Release every departing slot before filling holes or promoting cells.
    // Previously a failed allocation stayed missing until the cell unloaded.
    struct Request { float distance; WvState::Cell* cell; size_t want; };
    std::vector<Request> requests;
    auto trim_live = [&](WvState::Cell& c, size_t want) {
        c.first_missing = std::min(c.first_missing, want);
        const CellData& D = *c.data;
        while (c.slots.size() > want) {                          // drop the tail
            const uint32_t s = c.slots.back();
            c.slots.pop_back();
            if (s == UINT32_MAX) continue;
            const size_t a = size_t(D.items[c.slots.size()].rot_arch_phase.y + 0.5f);
            if (in_sight(D.items[c.slots.size()])) ++veglod::g_pops;
            const auto& old = eng.veg_inst_cpu_[eng.veg_world_first_ + s].pos_scale;
            eng.touch_veg_instance(eng.veg_world_first_ + s);
            writes.record(eng.veg_rt_candidates_, old.x, old.z);
            eng.veg_inst_cpu_[eng.veg_world_first_ + s].pos_scale.w = 0.0f;
            if (a < S.arch_used.size() && S.arch_used[a]) --S.arch_used[a];
            S.free_slots.push_back(s);
        }
    };

    // The cells are cut out of home coordinates: the eye there, and how a step in those
    // coordinates measures on the ground here (at home: one for one).
    const globe::Chart& GC = globe::current();
    const glm::dvec2 eye_k = chart_to_key(GC, glm::dvec2(eye.x, eye.z));
    glm::vec2 kx(1.0f, 0.0f), kz(0.0f, 1.0f);
    if (!GC.home) {
        const glm::dvec2 e0 = key_to_chart(GC, eye_k);
        kx = glm::vec2((key_to_chart(GC, eye_k + glm::dvec2(64.0, 0.0)) - e0) / 64.0);
        kz = glm::vec2((key_to_chart(GC, eye_k + glm::dvec2(0.0, 64.0)) - e0) / 64.0);
    }
    auto ground_dist = [&](double dkx, double dkz) { return glm::length(kx * float(dkx) + kz * float(dkz)); };
    const float k_stretch = 1.0f / std::max(0.25f, std::min(glm::length(kx), glm::length(kz)));
    const int ccx = int(std::floor(eye_k.x / double(kCell))), ccz = int(std::floor(eye_k.y / double(kCell)));
    const int rc = int(std::ceil(far_m * k_stretch / kCell)) + 1;

    std::vector<std::pair<float, WvState::Job>> want_jobs;
    bool cols_changed = false;
    // Camera height: from the air the forest thins out as a whole (no bushes under an aeroplane).
    // Not by the 3D distance to each cell, as it was: that kept the full forest in a disc under
    // the camera whose radius shrank while climbing - seen from above, a dark circle on the
    // ground that closed in on the spot below. Now a cell's level is the coarser of what its
    // distance along the ground and what the camera's height call for: the thinning by
    // height applies to everything in view at once.
    for (int dz = -rc; dz <= rc; ++dz)
        for (int dx = -rc; dx <= rc; ++dx) {
            const CellKey k{ ccx + dx, ccz + dz };
            const float d_h = ground_dist((double(k.x) + 0.5) * double(kCell) - eye_k.x, (double(k.z) + 0.5) * double(kCell) - eye_k.y);
            if (d_h > far_m) continue;
            // Wholly inside the home tile's planting: never anything there.
            {
                const float x0 = float(k.x) * kCell, z0 = float(k.z) * kCell;
                if (x0 >= -kHomeHalf && x0 + kCell <= kHomeHalf && z0 >= -kHomeHalf && z0 + kCell <= kHomeHalf) continue;
            }
            WvState::Cell& c = S.cells[k];
            if (c.fresh) {
                if (c.data && !c.slots.empty())
                    trim_live(c, veglod::retained_prefix(c.slots.size(), c.data->items, c.fresh->items));
                S.feet_came(c.data.get(), *c.fresh, glm::vec2(eye.x, eye.z));
                c.data = std::move(c.fresh);
                c.fresh.reset();
                c.stale = false;
                // Keep the distance hysteresis across a refresh.
                if (c.cols_live) { c.cols_live = false; cols_changed = true; }
            }
            const float d = std::sqrt(d_h * d_h + eye_h * eye_h);        // (the order cells are generated in)
            int lvl = veglod::cell_level(std::max(d_h, eye_h), c.level);
            // Not made yet, or made lite and now near enough to need all of it. (A lite cell
            // goes on showing its far trees until the whole one arrives.)
            if (!c.data || (c.data->lite && lvl < kNearLevels)) {
                c.requested = true;
                want_jobs.push_back({ d, WvState::Job{ k, lvl >= kNearLevels } });
                if (!c.data) continue;
                lvl = kNearLevels;
            } else if (c.stale) {
                want_jobs.push_back({ d, WvState::Job{ k, c.data->lite } });
            }
            // A whole cell far behind: back to its lite part (the head of its list), the rest freed.
            if (!c.data->lite && lvl > kNearLevels && d_h > kLiteBack) {
                CellData& D = *c.data;
                if (c.slots.size() > D.n_far[0]) trim_live(c, D.n_far[0]);
                D.items.resize(D.n_far[0]); D.items.shrink_to_fit();
                std::vector<collision::AABB>().swap(D.cols);
                D.trees = D.n_far[0]; D.hand = 0;
                D.lite = true;
            }
            const CellData& D = *c.data;
            const size_t want = lvl == 0 ? D.items.size() : veglod::live_trees(lvl, D.trees, D.n_far) + (lvl == 1 ? D.hand : 0);
            if (c.slots.size() > want) trim_live(c, want);
            if (c.first_missing < want) requests.push_back({ d, &c, want });
            c.level = lvl;
            const bool cols = d_h < 200.0f && eye_h < 150.0f && !c.data->lite;
            if (cols != c.cols_live) { c.cols_live = cols; cols_changed = true; }
        }
    // Out of range: give the slots back; forget cells well outside (their data is regenerated on return).
    for (auto it = S.cells.begin(); it != S.cells.end();) {
        const float d = ground_dist((double(it->first.x) + 0.5) * double(kCell) - eye_k.x, (double(it->first.z) + 0.5) * double(kCell) - eye_k.y);
        if (d > far_m && it->second.level != kLevels && it->second.data) {
            trim_live(it->second, 0);
            it->second.level = kLevels;
            if (it->second.cols_live) { it->second.cols_live = false; cols_changed = true; }
        }
        // (a cell that left the range before it was generated is forgotten too: its request goes with it)
        if ((d > far_m + 6.0f * kCell && it->second.data) || (d > far_m && !it->second.data)) it = S.cells.erase(it);
        else ++it;
    }
    // References to kept cells survive unordered_map rehashes. The erase
    // loop only removes cells outside the request radius.
    std::sort(requests.begin(), requests.end(), [](const Request& a, const Request& b) {
        return a.distance < b.distance;
    });
    for (const auto& req : requests) {
        auto& c = *req.cell;
        const bool added = veglod::fill_slots(c.slots, c.first_missing, req.want, [&](size_t i) -> uint32_t {
            const VegInstance& vi = c.data->items[i];
            const size_t a = size_t(vi.rot_arch_phase.y + 0.5f);
            if (S.free_slots.empty() || a >= S.arch_used.size() || S.arch_used[a] >= S.arch_quota[a])
                return UINT32_MAX;
            const uint32_t slot = S.free_slots.back();
            S.free_slots.pop_back();
            ++S.arch_used[a];
            eng.touch_veg_instance(eng.veg_world_first_ + slot);
            writes.record(eng.veg_rt_candidates_, vi.pos_scale.x, vi.pos_scale.z);
            eng.veg_inst_cpu_[eng.veg_world_first_ + slot] = vi;
            if (in_sight(vi)) ++veglod::g_pops;
            return slot;
        });
        if (added && c.cols_live) cols_changed = true;
    }
    if (writes.affects_pick) eng.veg_rt_valid_ = false;
    if (cols_changed) {
        eng.wv_cols_.clear();
        for (const auto& kv : S.cells) {
            const auto& c = kv.second;
            if (!c.cols_live || !c.data || c.data->lite) continue;
            const size_t n = std::min<size_t>(c.slots.size(), c.data->trees);
            for (size_t i = 0; i < n; ++i)
                if (c.slots[i] != UINT32_MAX) eng.wv_cols_.push_back(c.data->cols[i]);
        }
        eng.near_static_src_[0] = SIZE_MAX;         // the player's broadphase takes the new set
    }
    {
        // The queue is exactly what is wanted NOW, nearest last (workers take from the back).
        // (A cell a worker is busy with may be listed again: it is then made twice - harmless.)
        std::sort(want_jobs.begin(), want_jobs.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        std::lock_guard<std::mutex> lk(S.mu);
        S.jobs.clear();
        for (const auto& j : want_jobs) S.jobs.push_back(j.second);
        if (!S.jobs.empty()) { S.dirty = true; S.cv.notify_all(); }
    }
    // VIBE_LOG_WVEG=1: every two seconds, what the streamed woods hold.
    static const bool log_on = std::getenv("VIBE_LOG_WVEG") != nullptr;
    if (log_on) {
        static std::chrono::steady_clock::time_point t_log{};
        if (std::chrono::duration<float>(now - t_log).count() > 2.0f) {
            t_log = now;
            size_t made = 0, lite = 0, bytes = 0;
            for (const auto& kv : S.cells) {
                if (!kv.second.data) continue;
                ++made;
                if (kv.second.data->lite) ++lite;
                bytes += kv.second.data->items.capacity() * sizeof(VegInstance) + kv.second.data->cols.capacity() * sizeof(collision::AABB) + sizeof(CellData);
            }
            { const uint32_t gn = g_gen_n.exchange(0), gd = g_gen_dropped.exchange(0); const uint64_t gu = g_gen_us.exchange(0);
              log::infof("[wveg] generators: %u cells since the last line, %.1f ms each, %u not used (the chart changed), chart serial %u, eye (%.0f, %.0f)", gn, gn ? double(gu) / 1000.0 / double(gn) : 0.0, gd, globe::chart_serial(), double(eye.x), double(eye.z)); }
            log::infof("[wveg] to %.0f m: %zu cells in range, %zu made (%zu lite), %zu waiting, %zu plants live of %u, cell data %zu KB, scan %.2f ms",
                       far_m, S.cells.size(), made, lite, want_jobs.size(), size_t(kWvPool) - S.free_slots.size(), unsigned(kWvPool), bytes / 1024,
                       std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - now).count());
        }
    }
}

}  // namespace vibe
