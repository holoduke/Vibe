// WHAT HANGS OVER THE ROCK, round the camera (engine/rock_plants.h: the rule and why). The land is looked at from above in tiles of
// 16 m, an eighth of a metre a texel: the ground as it is drawn, and over it every rock formation's own triangles (its middle level).
// A worker makes the tiles that came into range, the nearest first, and hands over the whole list; a tile is made again when a rock on it
// changed. The list lies behind the hand-placed plants in the buffer plant_cull.comp goes through (plant_gpu.cpp), as three species of
// its own (ScatterSet::kRockPlants), so range, sight and levels of detail are decided there, per plant, on the card.
// VIBE_NO_ROCK_PLANTS=1: none. VIBE_LOG_ROCK_PLANTS=1: what each round made, and how long it took.
#include "engine/climate.h"
#include "engine/globe.h"
#include "engine/green_land.h"
#include "engine/jobs.h"
#include "engine/log.h"
#include "engine/range.h"
#include "engine/rock_plants.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/rock_formations.h"
#include "engine/vk_engine/rock_sandstone.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/plant_gpu.h"
#include "engine/vk_engine/systems/plants.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <future>
#include <unordered_map>
#include <vector>

namespace vibe {

namespace {

namespace rp = rock_plants;
constexpr float kTile = 16.0f, kRange = 176.0f, kTexel = 0.125f;
constexpr int   kTileTexels = int((kTile + 2.0f * rp::kMargin) / kTexel);
constexpr int   kBatch = 24;                            // tiles a round
constexpr float kStep = 6.0f;                           // m the eye moves before the tiles are looked at again
constexpr uint32_t kRoom[rp::kKinds] = { 22000u, 4000u, 4000u };
constexpr uint32_t kRoomAll = kRoom[0] + kRoom[1] + kRoom[2];
static_assert(rp::kKinds == ScatterSet::kRockKinds && rp::kRepeat == float(globe::kTile));
static_assert(kRoomAll == ScatterSet::kRockPlantRoom);

struct Tile { uint64_t sig = 0; std::vector<rp::Plant> plants; };
struct Geo { std::vector<glm::vec3> p; std::vector<uint32_t> idx; };
struct Rock { rockf::Inst in; bool bare = false; };
// What only the worker touches (one round at a time).
struct Shop { std::unordered_map<uint64_t, Tile> tiles; std::unordered_map<int, Geo> geo; };
struct Made { std::vector<ScatterInstance> inst; uint32_t count[rp::kKinds] = {}; bool more = false; uint64_t of = 0; uint32_t chart = 0; int tiles = 0, fresh = 0; double ms = 0.0; };

Shop              g_shop;
std::future<Made> g_job;
Made              g_list;                               // what is shown
bool              g_new = false, g_more = true, g_hold = false;
glm::vec3         g_at{1e9f};
uint32_t          g_gen = 0xFFFFFFFFu, g_chart = 0xFFFFFFFFu;
glm::ivec2        g_tile{0};

uint64_t key_of(int x, int z) { return (uint64_t(uint32_t(x)) << 32) | uint32_t(z); }

void rasterise(rp::Land& L, const std::vector<glm::vec3>& p, const std::vector<uint32_t>& idx, bool bare) {
    const int N = L.n;
    for (size_t t = 0; t + 2 < idx.size(); t += 3) {
        const glm::vec3 &A = p[idx[t]], &B = p[idx[t + 1]], &C = p[idx[t + 2]];
        const glm::vec2 a((A.x - L.org.x) / L.cell, (A.z - L.org.y) / L.cell), b((B.x - L.org.x) / L.cell, (B.z - L.org.y) / L.cell), c((C.x - L.org.x) / L.cell, (C.z - L.org.y) / L.cell);
        const int x0 = std::max(0, int(std::floor(std::min({ a.x, b.x, c.x })))), x1 = std::min(N - 1, int(std::ceil(std::max({ a.x, b.x, c.x }))));
        const int z0 = std::max(0, int(std::floor(std::min({ a.y, b.y, c.y })))), z1 = std::min(N - 1, int(std::ceil(std::max({ a.y, b.y, c.y }))));
        if (x0 > x1 || z0 > z1) continue;
        const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (std::abs(area) < 1e-6f) continue;
        const float inv = 1.0f / area;
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) {
                const float px = float(x) + 0.5f, pz = float(z) + 0.5f;
                const float w0 = ((b.x - px) * (c.y - pz) - (c.x - px) * (b.y - pz)) * inv, w1 = ((c.x - px) * (a.y - pz) - (a.x - px) * (c.y - pz)) * inv, w2 = 1.0f - w0 - w1;
                if (w0 < -0.02f || w1 < -0.02f || w2 < -0.02f) continue;
                const float y = A.y * w0 + B.y * w1 + C.y * w2;
                const size_t i = size_t(z) * size_t(N) + size_t(x);
                if (y <= L.h[i]) continue;
                L.h[i] = y; L.under[i] = bare ? rp::kBare : rp::kRock;
            }
    }
}

// The height the climate sees at ground height y (shaders/range.glsl rangeClimateY): the long range is green far higher up.
float climate_y(const globe::Ring& rg, bool home, float y, glm::vec2 p) {
    if (!home && !rg.on) return y;
    const glm::dvec2 h = home ? glm::dvec2(p) : rg.to_home(glm::dvec2(p));
    return range::climate(green_land::height(y, h.x, h.y), h.x, h.y);
}

Made round(glm::vec3 eye, std::vector<Rock> rocks, rockf::Ground ground, globe::Ring ring, bool home, uint32_t chart) {
    jobs::Background bg;
    const auto t0 = std::chrono::steady_clock::now();
    Made out;
    out.chart = chart;
    std::unordered_map<uint64_t, std::vector<uint32_t>> on;
    for (size_t i = 0; i < rocks.size(); ++i) {
        const rockf::Inst& in = rocks[i].in;
        for (int z = int(std::floor((in.lo.z - rp::kMargin) / kTile)); z <= int(std::floor((in.hi.z + rp::kMargin) / kTile)); ++z)
            for (int x = int(std::floor((in.lo.x - rp::kMargin) / kTile)); x <= int(std::floor((in.hi.x + rp::kMargin) / kTile)); ++x) on[key_of(x, z)].push_back(uint32_t(i));
    }
    struct Want { float d; int x, z; const std::vector<uint32_t>* rocks; };
    std::vector<Want> want;
    for (const auto& [k, list] : on) {
        const int x = int(int32_t(uint32_t(k >> 32))), z = int(int32_t(uint32_t(k & 0xFFFFFFFFu)));
        const float d = glm::length(glm::vec2((float(x) + 0.5f) * kTile - eye.x, (float(z) + 0.5f) * kTile - eye.z));
        if (d < kRange) want.push_back({ d, x, z, &list });
    }
    std::sort(want.begin(), want.end(), [](const Want& a, const Want& b) { return a.d < b.d; });
    std::unordered_map<uint64_t, Tile> kept;
    std::unordered_map<uint32_t, std::vector<glm::vec3>> placed;      // (a rock lies on several tiles: turned into the world once)
    for (const Want& w : want) {
        uint64_t sig = 1469598103934665603ull;
        for (const uint32_t i : *w.rocks) {
            const rockf::Inst& in = rocks[i].in;
            const float f[7] = { in.pos.x, in.pos.y, in.pos.z, in.yaw, in.tilt, in.roll, in.scale };
            uint32_t u[7]; std::memcpy(u, f, sizeof f);
            sig = (sig ^ uint64_t(in.piece + 1)) * 1099511628211ull;
            for (const uint32_t q : u) sig = (sig ^ q) * 1099511628211ull;
        }
        const uint64_t k = key_of(w.x, w.z);
        const auto old = g_shop.tiles.find(k);
        const bool have = old != g_shop.tiles.end();
        if (have && old->second.sig == sig) { kept.emplace(k, std::move(old->second)); continue; }
        if (out.fresh >= kBatch) { out.more = true; if (have) kept.emplace(k, std::move(old->second)); continue; }
        ++out.fresh;
        Tile& T = kept[k];
        T.sig = sig;
        const glm::vec2 lo(float(w.x) * kTile, float(w.z) * kTile), mid = lo + glm::vec2(0.5f * kTile);
        // what grows here at all: not in the snow, hardly in a desert, not on the white sandstone
        const float y = climate_y(ring, home, ground(mid.x, mid.y), mid);
        const float grows = (1.0f - glm::smoothstep(116.0f, 150.0f, y)) * std::clamp(1.0f - 1.3f * climate::here(mid.x, mid.y).dry, 0.0f, 1.0f);
        if (grows <= 0.01f || rockf::sand_ground(mid.x, mid.y) > 0.0f) continue;
        rp::Land L;
        L.n = kTileTexels; L.cell = kTexel; L.org = lo - glm::vec2(rp::kMargin);
        L.h.resize(size_t(L.n) * size_t(L.n)); L.under.assign(L.h.size(), rp::kSoil);
        {   // the ground, every half metre
            constexpr int kEvery = 4, kG = kTileTexels / kEvery + 2;
            static_assert(kTileTexels % kEvery == 0);
            std::vector<float> g(size_t(kG) * kG);
            for (int j = 0; j < kG; ++j) for (int i = 0; i < kG; ++i) g[size_t(j) * kG + size_t(i)] = ground(L.org.x + float(i * kEvery) * kTexel, L.org.y + float(j * kEvery) * kTexel);
            for (int z = 0; z < L.n; ++z)
                for (int x = 0; x < L.n; ++x) {
                    const float fx = (float(x) + 0.5f) / float(kEvery), fz = (float(z) + 0.5f) / float(kEvery);
                    const int i = int(fx), j = int(fz);
                    const float u = fx - float(i), v = fz - float(j);
                    const float* q = &g[size_t(j) * kG + size_t(i)];
                    L.h[size_t(z) * size_t(L.n) + size_t(x)] = glm::mix(glm::mix(q[0], q[1], u), glm::mix(q[kG], q[kG + 1], u), v);
                }
        }
        for (const uint32_t i : *w.rocks) {
            const rockf::Inst& in = rocks[i].in;
            Geo& G = g_shop.geo[in.piece];
            if (G.idx.empty()) {
                const game::LevelMesh m = rockf::kit()[size_t(in.piece)].lod[rockf::kCollisionLevel].whole();
                G.p.reserve(m.verts.size());
                for (const auto& v : m.verts) G.p.push_back(v.p);
                G.idx = m.idx;
            }
            std::vector<glm::vec3>& P = placed[i];
            if (P.empty()) {
                const glm::mat4 M = rockf::transform(in);
                P.reserve(G.p.size());
                for (const glm::vec3& v : G.p) P.push_back(glm::vec3(M * glm::vec4(v, 1.0f)));
            }
            rasterise(L, P, G.idx, rocks[i].bare);
        }
        rp::find(L, lo, lo + glm::vec2(kTile), grows, T.plants);
    }
    g_shop.tiles = std::move(kept);
    if (!out.more) g_shop.geo.clear();
    // the list: by kind, the nearest tiles first
    for (int kind = 0; kind < rp::kKinds; ++kind)
        for (const Want& w : want) {
            const auto t = g_shop.tiles.find(key_of(w.x, w.z));
            if (t == g_shop.tiles.end()) continue;
            if (kind == 0) { ++out.tiles; out.of ^= (t->first * 0x9E3779B97F4A7C15ull) ^ t->second.sig; }
            for (const rp::Plant& p : t->second.plants) {
                if (p.kind != kind || out.count[kind] >= kRoom[kind]) continue;
                ++out.count[kind];
                out.inst.push_back({ glm::vec4(p.root, p.size), glm::vec4(p.yaw, p.lip, p.lean, p.seed) });
            }
        }
    out.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return out;
}

} // namespace

// Once a frame while rocks stand in this chart (rock_formations_gpu.cpp rockf_poll). `gen`: changes with the list of rocks.
void PlantsSys::rock_plants_poll(const std::vector<rockf::Inst>& all, uint32_t gen, const rockf::Ground& ground) {
    static const bool off = std::getenv("VIBE_NO_ROCK_PLANTS") != nullptr, lg = std::getenv("VIBE_LOG_ROCK_PLANTS") != nullptr;
    if (off || !eng.pg_->inst_buf) return;
    if (g_job.valid()) {
        if (g_job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        Made m = g_job.get();
        if (m.chart != globe::chart_serial()) { g_shop = {}; g_more = true; }      // (made while the chart changed: of neither)
        else {
            g_more = m.more;
            if (lg && (m.fresh || m.of != g_list.of)) log::infof("[rock_plants] %d tiles (%d made, %.1f ms%s): %u grass, %u creepers, %u ferns", m.tiles, m.fresh, m.ms, m.more ? ", more to come" : "", m.count[0], m.count[1], m.count[2]);
            if (!m.more) g_hold = false;
            if (!g_hold && m.of != g_list.of) { g_list = std::move(m); g_new = true; }
        }
    }
    if (g_chart != globe::chart_serial()) {
        // Into the next chart by whole tiles: what is shown stays where it is on the planet until all of it is made anew.
        const glm::ivec2 tile = globe::current().tile;
        const glm::vec2 d = glm::vec2(tile - g_tile) * float(globe::kTile);
        for (ScatterInstance& i : g_list.inst) { i.pos_scale.x -= d.x; i.pos_scale.z -= d.y; }
        g_at.x -= d.x; g_at.z -= d.y;
        g_list.of = 0;
        g_chart = globe::chart_serial(); g_tile = tile;
        g_shop = {}; g_more = true; g_new = true; g_hold = !g_list.inst.empty();
    }
    const glm::vec3 eye = eng.player_.eye_position();
    const glm::vec2 moved(eye.x - g_at.x, eye.z - g_at.z);
    if (!g_more && gen == g_gen && glm::dot(moved, moved) < kStep * kStep) return;
    if (glm::dot(moved, moved) > kRange * kRange) g_hold = false;              // (a journey: the old ones are far away)
    g_at = eye; g_gen = gen;
    std::vector<Rock> rocks;
    const float R = kRange + kTile;
    for (const rockf::Inst& in : all) {
        if (in.piece < 0 || in.lo.x > eye.x + R || in.hi.x < eye.x - R || in.lo.z > eye.z + R || in.hi.z < eye.z - R || in.hi.y - in.lo.y < 0.5f) continue;
        // (what the water or the sea breaks over is washed bare, chalk and sandstone as well: rockf_tops_poll's rule)
        const bool bare = in.why == 8 || in.why == 10 || (in.why == 6 && in.hi.y < eng.rt_.water_level + 6.0f) || (in.look >= 1 && in.look != 6);
        rocks.push_back({ in, bare });
    }
    g_job = std::async(std::launch::async, round, eye, std::move(rocks), ground, globe::ring_now(), globe::current().home, globe::chart_serial());
}

// None here (high up, in another sky): what was shown goes.
void PlantsSys::rock_plants_leave() {
    if (!g_list.inst.empty()) { g_list = {}; g_new = true; }
    g_more = true;
}

// Before the buffer they lie in goes.
void PlantsSys::rock_plants_stop() {
    if (g_job.valid()) g_job.wait();
    for (auto& s : rock_stage_) { if (s.buf) vmaDestroyBuffer(eng.allocator_, s.buf, s.alloc); s = {}; }
    g_new = !g_list.inst.empty();
    eng.pg_->rock_count[0] = eng.pg_->rock_count[1] = eng.pg_->rock_count[2] = 0;
}

// A new list into the culling pass's buffer, behind the hand-placed plants (cull_plants, before its barrier).
void PlantsSys::rock_plants_record(VkCommandBuffer cmd) {
    if (!g_new) return;
    Stage& S = rock_stage_[rock_stage_at_];
    if (S.buf && eng.frame_number_ < S.frame + kFrameOverlap + 1) return;      // (a frame in flight may still copy from it)
    if (!S.buf) {
        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = VkDeviceSize(kRoomAll) * sizeof(ScatterInstance);
        bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo ai{};
        if (vmaCreateBuffer(eng.allocator_, &bci, &aci, &S.buf, &S.alloc, &ai) != VK_SUCCESS) { S = {}; return; }
        S.map = ai.pMappedData;
    }
    if (!g_list.inst.empty()) {
        const VkDeviceSize bytes = g_list.inst.size() * sizeof(ScatterInstance);
        std::memcpy(S.map, g_list.inst.data(), size_t(bytes));
        vmaFlushAllocation(eng.allocator_, S.alloc, 0, bytes);
        const VkBufferCopy c{ 0, VkDeviceSize(eng.pg_->total) * sizeof(ScatterInstance), bytes };
        vkCmdCopyBuffer(cmd, S.buf, eng.pg_->inst_buf, 1, &c);
    }
    for (int k = 0; k < rp::kKinds; ++k) eng.pg_->rock_count[k] = g_list.count[k];
    S.frame = eng.frame_number_;
    rock_stage_at_ = (rock_stage_at_ + 1) % int(std::size(rock_stage_));
    g_new = false;
}

} // namespace vibe
