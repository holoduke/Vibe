// Object fields: lots of objects of a few shared kinds, streamed by map cell
// (engine/object_field.h; docs/ARCHITECTURE.md "Object fields").
//
// Every other mesh part in the engine is one CastleMeshGpu of its own: 500 bytes, its own box,
// its place in the flat list every pass walks. That is right for a castle's hundred pieces; it is
// not a way to stand fifty thousand crates, posts, stones or huts in a landscape.
//
// Here an object is 24 bytes (place, turn, size, kind). A KIND holds the meshes - made once by
// make_mesh_part, so they have the levels of detail every part gets and ONE ray-tracing structure
// however many of them stand. Objects live in map cells that a worker thread fills from a rule
// (a pure function of the cell's coordinates) when the eye comes within reach, and that are let
// go beyond it.
//
//   DRAW     objects_visible, once a frame from cull_mesh_parts: cell by cell (box against the
//            view), then run by run (all of one kind in the cell: too small from here? beyond the
//            far cut?), and only then object by object (sphere against the view, size, level). What
//            passes goes into the batched mesh-part draws (mesh_part_cull.cpp): the GPU tests each
//            against last frame's depth and every one of them is drawn by the pass's ONE indirect
//            draw, from ONE copy of the kind's geometry in the shared buffers.
//   TRACE    objects_near_rt: the objects that look biggest from the eye (radius / distance), a few
//            thousand at most, as instances of their kind's structure (rt.cpp) - so they cast and
//            take ray-traced shadows.
//   COLLIDE  obj_cols_: boxes of the solid kinds within 60 m (props.cpp's near set, the cars' set).
//
// Not here: the sun's shadow MAP (read by grass and water only; the objects' own shadows are rays),
// far cards for groups of objects (a kind's coarsest level is a few dozen triangles and the cuts
// above drop what is under a pixel and a half), other charts than home's.
//
// VIBE_TEST_OBJECTS=<n>: a test field - n objects per 64 m cell of four made-up kinds (crate,
// barrel, boulder, post), out to VIBE_TEST_OBJECTS_R metres (default 1500). VIBE_LOG_OBJECTS=1:
// every 2 s what is loaded, what was drawn and what it cost. VIBE_NO_OBJECTS=1: none.

#include "engine/rock_rule.h"      // (belly_seat: no boulder on its end)
#include "engine/stream_director.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/props.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/jobs.h"
#include "engine/trails.h"
#include "engine/vk_engine/part_lod.h"
#include "engine/object_field.h"
#include "engine/crater_stones.h"
#include "engine/vk_engine/state/regions.h"
#include "engine/frustum.h"
#include "engine/globe.h"
#include "engine/land_lie.h"
#include "engine/highway.h"
#include "engine/log.h"
#include "engine/terrain.h"
#include "engine/ground_cells.h"
#include "engine/kept_ground.h"
#include "engine/road_surface.h"
#include "engine/bruna_rocks.h"
#include "engine/bruna_stones.h"
#include "engine/rock_lod.h"
#include "engine/bruna_columns.h"
#include <array>
#include "engine/stone_carpet.h"
#include "engine/vk_engine/rock_sandstone.h"
#include "game/level.h"
#include "engine/road_clear.h"
#include "engine/world_places.h"
#include "engine/vk_engine/rock_formations.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <future>
#include <mutex>
#include <utility>
#include <memory>
#include <string>

namespace vibe {

struct VulkanEngine::ObjectsState {
    struct Part {
        glm::vec3 lo{0.0f}, hi{0.0f};
        int levels = 0;
        glm::vec4 consts[4]{};
        rock_lod::MeshThresholds thresholds;
    };
    struct Kind {
        std::string name;
        std::vector<CastleMeshGpu> parts;      // the model, round its own origin (foot at y = 0)
        std::vector<Part> info;
        glm::vec3 lo{0.0f}, hi{0.0f};
        bool collide = false;
    };
    std::vector<Kind> kinds;
    std::vector<objf::Kind> kinfo;                // the same, as the field's table
    struct Layer {
        objf::Field field;
        float rock_limit = 0.f;
        bool rock_ring_full = false;
        bool stale = false;                       // (the craters changed while the job ran: what it brings is not taken)
        glm::vec2 filled_at{};
        ObjFill fill;
        std::future<std::vector<objf::Cell>> job;
        std::vector<glm::ivec2> pending;
    };
    std::vector<Layer> layers;
    // Was the ground under this one blown away?
    bool crater_gone(const objf::Inst& I) const {
        for (const CraterRec& c : craters->all) if (crater_takes(c, I.pos.x, I.pos.z, kinfo[I.kind].radius * I.scale)) return true;      // (read on the main thread, which alone writes it)
        return false;
    }
    std::vector<ObjDraw> draw;                    // this frame's (objects_visible)
    uint64_t draw_frame = ~0ull;
    std::vector<ObjDraw> near_rt;                 // the ray-traced ones (objects_poll)
    glm::vec3 near_eye{1e9f};
    uint32_t near_rev = 0;                        // near_rt was made anew (rt.cpp: the ray scene is built again)
    uint64_t changed = 0, near_changed = ~0ull;   // the fields' contents changed / what the near lists were made from
    // VIBE_LOG_OBJECTS
    double vis_us = 0.0;
    uint32_t vis_frames = 0;
    uint64_t st_cells = 0, st_cells_in = 0, st_runs = 0, st_inst = 0, st_drawn = 0;
    bool test_tried = false;
    // THE CRATERS (crater_stones.h): the list the blocks' layer is filled from (a copy, for its worker), what of it has been
    // dealt with, and that layer's number.
    struct Craters { std::mutex m; std::vector<CraterRec> all; };
    std::shared_ptr<Craters> craters = std::make_shared<Craters>();
    struct Seen { uint32_t id; bool dug; float depth; glm::vec3 pos; float rc; };
    std::vector<Seen> seen;
    uint32_t seen_rev = 0;
    int crater_layer = -1;
    bool outcrops_tried = false; bool trails_tried = false;                  // (the open ground's outcrops: objects_poll)
};

namespace {

const bool kOff = std::getenv("VIBE_NO_OBJECTS") != nullptr;
const bool kLog = std::getenv("VIBE_LOG_OBJECTS") != nullptr;

// model = translate(pos) x turn(yaw) x scale
glm::mat4 inst_matrix(const objf::Inst& I) {
    const float c = std::cos(I.yaw) * I.scale, s = std::sin(I.yaw) * I.scale;
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(c, 0.0f, -s, 0.0f);
    m[1] = glm::vec4(0.0f, I.scale, 0.0f, 0.0f);
    m[2] = glm::vec4(s, 0.0f, c, 0.0f);
    m[3] = glm::vec4(I.pos, 1.0f);
    return m;
}

// The box lo .. hi of the model, where the instance stands (the box round the turned box).
void inst_box(const objf::Inst& I, const glm::vec3& lo, const glm::vec3& hi, glm::vec3& wlo, glm::vec3& whi) {
    const float c = std::cos(I.yaw), s = std::sin(I.yaw);
    const glm::vec3 m = 0.5f * (lo + hi), e = 0.5f * (hi - lo);
    const glm::vec3 wc = I.pos + I.scale * glm::vec3(c * m.x + s * m.z, m.y, -s * m.x + c * m.z);
    const glm::vec3 we = I.scale * glm::vec3(std::abs(c) * e.x + std::abs(s) * e.z, e.y, std::abs(s) * e.x + std::abs(c) * e.z);
    wlo = wc - we; whi = wc + we;
}

// ---- the test field's made-up models ----
void quad(game::LevelMesh& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {      // a b c d round the outward normal
    const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
    const uint32_t base = uint32_t(m.verts.size());
    const glm::vec3 p[4] = { a, b, c, d };
    const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    for (int k = 0; k < 4; ++k) { m.verts.push_back({ p[k], n, uv[k][0], uv[k][1] }); m.bmin = glm::min(m.bmin, p[k]); m.bmax = glm::max(m.bmax, p[k]); }
    for (uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) m.idx.push_back(base + i);
}
void box(game::LevelMesh& m, glm::vec3 lo, glm::vec3 hi) {
    const glm::vec3 a(lo.x, lo.y, lo.z), b(hi.x, lo.y, lo.z), c(hi.x, lo.y, hi.z), d(lo.x, lo.y, hi.z);
    const glm::vec3 e(lo.x, hi.y, lo.z), f(hi.x, hi.y, lo.z), g(hi.x, hi.y, hi.z), h(lo.x, hi.y, hi.z);
    quad(m, e, h, g, f);      // top
    quad(m, a, b, c, d);      // bottom
    quad(m, d, c, g, h);      // +z
    quad(m, b, a, e, f);      // -z
    quad(m, c, b, f, g);      // +x
    quad(m, a, d, h, e);      // -x
}
// A surface of revolution round the y axis: rings (radius, height), `seg` sides, smooth; closed at the top.
void lathe(game::LevelMesh& m, const std::vector<glm::vec2>& prof, int seg, float bump = 0.0f, uint32_t seed = 0) {
    const uint32_t base = uint32_t(m.verts.size());
    const int rings = int(prof.size());
    auto noise = [&](int r, int s) {
        uint32_t h = uint32_t(r) * 73856093u ^ uint32_t(s % seg) * 19349663u ^ seed * 83492791u;
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        return float(h & 0xFFFFu) / 65535.0f - 0.5f;
    };
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s <= seg; ++s) {
            const float a = 6.2831853f * float(s) / float(seg);
            const float rad = prof[size_t(r)].x * (1.0f + bump * noise(r, s));
            const glm::vec3 p(std::cos(a) * rad, prof[size_t(r)].y * (1.0f + 0.4f * bump * noise(r + 97, s)), std::sin(a) * rad);
            m.verts.push_back({ p, glm::vec3(0.0f, 1.0f, 0.0f), float(s) / float(seg), float(r) / float(rings - 1) });
            m.bmin = glm::min(m.bmin, p); m.bmax = glm::max(m.bmax, p);
        }
    for (int r = 0; r + 1 < rings; ++r)
        for (int s = 0; s < seg; ++s) {
            const uint32_t i0 = base + uint32_t(r * (seg + 1) + s), i1 = i0 + 1, i2 = i0 + uint32_t(seg + 1), i3 = i2 + 1;
            for (uint32_t i : { i0, i2, i1, i1, i2, i3 }) m.idx.push_back(i);
        }
    // normals from the faces
    std::vector<glm::vec3> nn(m.verts.size() - base, glm::vec3(0.0f));
    for (size_t i = 0; i + 2 < m.idx.size(); i += 3) {
        const uint32_t a = m.idx[i], b = m.idx[i + 1], c = m.idx[i + 2];
        if (a < base) continue;
        const glm::vec3 n = glm::cross(m.verts[b].p - m.verts[a].p, m.verts[c].p - m.verts[a].p);
        nn[a - base] += n; nn[b - base] += n; nn[c - base] += n;
    }
    for (int r = 0; r < rings; ++r) { nn[size_t(r * (seg + 1) + seg)] += nn[size_t(r * (seg + 1))]; nn[size_t(r * (seg + 1))] = nn[size_t(r * (seg + 1) + seg)]; }      // (the seam)
    for (size_t i = 0; i < nn.size(); ++i) m.verts[base + i].n = glm::length(nn[i]) > 1e-12f ? glm::normalize(nn[i]) : glm::vec3(0.0f, 1.0f, 0.0f);
}

uint32_t hash2(int x, int z, uint32_t k) {
    uint32_t h = uint32_t(x) * 0x8da6b343u ^ uint32_t(z) * 0xd8163841u ^ k * 0xcb1ab31fu;
    h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
    return h;
}
float rnd(uint32_t& s) { s = s * 1664525u + 1013904223u; return float((s >> 8) & 0xFFFFFFu) / 16777216.0f; }

}  // namespace

// A kind from its meshes (round the model's own origin, its foot at y = 0). Returns its number.
int PropsSys::objects_add_kind(const char* name, std::vector<game::LevelMesh>& meshes, bool collide) {
    if (!eng.objects_) eng.objects_ = new ObjectsState();
    ObjectsState& O = *eng.objects_;
    ObjectsState::Kind K;
    K.name = name;
    K.collide = collide;
    K.lo = glm::vec3(1e30f); K.hi = glm::vec3(-1e30f);
    for (const game::LevelMesh& lm : meshes) {
        if (lm.verts.empty() || lm.idx.empty()) continue;
        K.parts.push_back(eng.sys<PackagesSys>().make_mesh_part(lm));
        ObjectsState::Part P;
        P.lo = lm.bmin; P.hi = lm.bmax;
        P.levels = part_lod_levels(K.parts.back());
        P.thresholds.prepare(K.parts.back().mesh.index_count, K.parts.back().lod_count, P.levels);
        K.info.push_back(P);
        K.lo = glm::min(K.lo, lm.bmin); K.hi = glm::max(K.hi, lm.bmax);
    }
    if (K.parts.empty()) return -1;
    eng.sys<PackagesSys>().build_mesh_part_blas(K.parts);
    objf::Kind I;
    I.centre = 0.5f * (K.lo + K.hi);
    I.radius = 0.5f * glm::length(K.hi - K.lo);
    const glm::vec3 e = 0.5f * (K.hi - K.lo);
    I.half_sum = e.x + e.y + e.z;
    size_t tris = 0;
    int levels = 0;
    for (const CastleMeshGpu& g : K.parts) { tris += g.mesh.index_count / 3; levels = std::max(levels, g.lod_levels); }
    log::infof("[objects] kind %zu '%s': %zu parts, %zu triangles, up to %d coarser levels, %.1f m across%s", O.kinds.size(), name, K.parts.size(), tris,
               levels, double(2.0f * I.radius), collide ? ", solid" : "");
    O.kinds.push_back(std::move(K));
    O.kinfo.push_back(I);
    return int(O.kinds.size()) - 1;
}

// A layer: what stands in a cell is what `fill` says (called on a worker thread: it may read the
// ground and the roads, nothing that changes). Cells of cell_m metres, loaded within load_r of the eye.
int PropsSys::objects_add_layer(float cell_m, float load_r, ObjFill fill) {
    if (!eng.objects_) eng.objects_ = new ObjectsState();
    eng.objects_->layers.emplace_back();
    ObjectsState::Layer& L = eng.objects_->layers.back();
    L.field.cell_m = cell_m;
    L.field.load_r = load_r;
    L.field.free_margin = 1.5f * cell_m;
    L.fill = std::move(fill);
    return int(eng.objects_->layers.size()) - 1;
}

// VIBE_TEST_OBJECTS=<n>: four kinds, n to a 64 m cell, on the land and off the roads.
void PropsSys::objects_test_setup() {
    const char* e = std::getenv("VIBE_TEST_OBJECTS");
    if (!e) return;
    const int per_cell = std::clamp(std::atoi(e), 1, 2000);
    const float reach = std::getenv("VIBE_TEST_OBJECTS_R") ? std::clamp(float(std::atof(std::getenv("VIBE_TEST_OBJECTS_R"))), 100.0f, 8000.0f) : 1500.0f;
    auto base = [](glm::vec3 tint) { game::LevelMesh m; m.tex_albedo = m.tex_normal = -1; m.relief = 0.0f; m.tint = m.fallback = tint; return m; };
    int kind[4];
    {   // a crate with battens
        std::vector<game::LevelMesh> ms;
        game::LevelMesh m = base(glm::vec3(0.52f, 0.38f, 0.22f));
        box(m, glm::vec3(-0.5f, 0.0f, -0.5f), glm::vec3(0.5f, 1.0f, 0.5f));
        game::LevelMesh b = base(glm::vec3(0.34f, 0.24f, 0.13f));
        for (int k = 0; k < 4; ++k) {
            const float sx = (k & 1) ? 0.44f : -0.52f, sz = (k & 2) ? 0.44f : -0.52f;
            box(b, glm::vec3(sx, 0.0f, sz), glm::vec3(sx + 0.08f, 1.02f, sz + 0.08f));
        }
        ms.push_back(std::move(m)); ms.push_back(std::move(b));
        kind[0] = objects_add_kind("crate", ms, true);
    }
    {   // a barrel
        std::vector<game::LevelMesh> ms;
        game::LevelMesh m = base(glm::vec3(0.16f, 0.30f, 0.48f));
        std::vector<glm::vec2> p;
        p.push_back({ 0.0f, 0.0f }); p.push_back({ 0.30f, 0.0f });
        for (int i = 0; i <= 16; ++i) { const float t = float(i) / 16.0f; p.push_back({ 0.30f + 0.045f * std::sin(t * 3.14159f) + ((i % 5 == 0) ? 0.012f : 0.0f), 0.02f + 0.86f * t }); }
        p.push_back({ 0.27f, 0.90f }); p.push_back({ 0.27f, 0.86f }); p.push_back({ 0.0f, 0.86f });
        lathe(m, p, 40);
        ms.push_back(std::move(m));
        kind[1] = objects_add_kind("barrel", ms, true);
    }
    {   // a boulder (detailed on purpose: the levels of detail have work to do)
        std::vector<game::LevelMesh> ms;
        game::LevelMesh m = base(glm::vec3(0.42f, 0.40f, 0.37f));
        std::vector<glm::vec2> p;
        for (int i = 0; i <= 40; ++i) { const float t = float(i) / 40.0f; p.push_back({ std::max(0.0f, std::sin(t * 3.14159f)) * 0.9f * (0.75f + 0.25f * t), -0.15f + 1.25f * t * (1.4f - 0.4f * t) }); }
        lathe(m, p, 96, 0.22f, 7u);
        ms.push_back(std::move(m));
        kind[2] = objects_add_kind("boulder", ms, true);
    }
    {   // a post with a head
        std::vector<game::LevelMesh> ms;
        game::LevelMesh m = base(glm::vec3(0.30f, 0.31f, 0.33f));
        lathe(m, { { 0.0f, 0.0f }, { 0.12f, 0.0f }, { 0.10f, 0.3f }, { 0.06f, 0.5f }, { 0.05f, 4.2f }, { 0.0f, 4.2f } }, 12);
        box(m, glm::vec3(-0.35f, 4.1f, -0.12f), glm::vec3(0.35f, 4.25f, 0.12f));
        ms.push_back(std::move(m));
        kind[3] = objects_add_kind("post", ms, false);
    }
    for (int k : kind) if (k < 0) return;
    const float wl = eng.rt_.water_level;
    objects_add_layer(64.0f, reach, [per_cell, wl, kind](glm::ivec2 c, float cell_m, std::vector<objf::Inst>& out) {
        uint32_t s = hash2(c.x, c.y, 1u);
        for (int i = 0; i < per_cell; ++i) {
            const float x = (float(c.x) + rnd(s)) * cell_m, z = (float(c.y) + rnd(s)) * cell_m;
            const float pick = rnd(s), size = rnd(s), yaw = rnd(s) * 6.2831853f;
            const float y = world_ground_height(x, z, wl, 9);
            if (y < wl + 0.3f || highway::distance(x, z) < 9.0f) continue;
            objf::Inst I;
            I.pos = glm::vec3(x, y, z);
            I.yaw = yaw;
            if (pick < 0.50f)      { I.kind = uint32_t(kind[0]); I.scale = 0.7f + 0.7f * size; }
            else if (pick < 0.75f) { I.kind = uint32_t(kind[1]); I.scale = 0.9f + 0.3f * size; }
            else if (pick < 0.95f) { I.kind = uint32_t(kind[2]); I.scale = 0.5f + 2.5f * size * size; }
            else                   { I.kind = uint32_t(kind[3]); I.scale = 1.0f; }
            out.push_back(I);
        }
    });
    log::infof("[objects] test field: %d objects to a 64 m cell, loaded within %.0f m", per_cell, double(reach));
}

// Once a frame in the update (game_loop.cpp): cells in and out, and the near lists.
// OTHER GROUND LIES THERE NOW (2026-12-28): the cells a place's own ground touches are made again on it. They were made in the first moments
// on the land before it, and the boulders hung in the air over the mill's lane. (A hole is objects_craters' work.)
void PropsSys::objects_ground_changed(glm::vec2 lo, glm::vec2 hi) {
    if (!eng.objects_) return;
    ObjectsState& O = *eng.objects_;
    for (ObjectsState::Layer& L : O.layers) {
        if (L.field.renew_box(lo, hi)) L.rock_ring_full = false;
        if (!L.job.valid() || L.stale) continue;
        for (const glm::ivec2 c : L.pending) {
            const glm::vec2 a = glm::vec2(c) * L.field.cell_m, b = a + glm::vec2(L.field.cell_m);
            if (a.x < hi.x && b.x > lo.x && a.y < hi.y && b.y > lo.y) { L.stale = true; L.rock_ring_full = false; break; }      // (made on the ground before: not taken)
        }
    }
}

// THE CRATERS CHANGED (a bomb, a hole filled in, the hole of a far crater now in the ground): the stones that stood there
// go in the same frame, the broken blocks round it are laid again on the ground as it is now.
void PropsSys::objects_craters() {
    ObjectsState& O = *eng.objects_;
    const std::vector<CraterRec>& all = crater_list_home();
    if (O.crater_layer < 0 || (all.empty() && O.seen.empty())) return;
    bool same = all.size() == O.seen.size() && O.seen_rev == region_ground_rev();
    for (size_t i = 0; same && i < all.size(); ++i) same = all[i].id == O.seen[i].id && std::abs(all[i].depth - O.seen[i].depth) < 0.05f && (O.seen[i].dug || !all[i].stored);
    if (same) return;
    O.seen_rev = region_ground_rev();
    std::vector<ObjectsState::Seen> now;
    std::vector<CraterRec> dug;
    auto redo = [&](glm::vec3 p, float rc) {
        ObjectsState::Layer& L = O.layers[size_t(O.crater_layer)];
        const glm::vec2 c(p.x, p.z), e(2.4f * rc);
        if (L.field.drop_box(c - e, c + e)) ++O.changed;
        L.rock_ring_full = false;
        L.stale = L.job.valid();
    };
    for (const CraterRec& c : all) {
        ObjectsState::Seen s{ c.id, true, c.depth, c.pos, c.rc };
        // (the hole's middle well under the ground that was: it has been dug)
        if (c.stored) s.dug = world_drawn_ground_height(c.pos.x, c.pos.z, eng.rt_.water_level, 9) < c.pos.y - 0.35f * c.depth;
        const auto old = std::find_if(O.seen.begin(), O.seen.end(), [&](const auto& q) { return q.id == c.id; });
        if (old == O.seen.end() || old->dug != s.dug || std::abs(old->depth - s.depth) >= 0.05f) redo(c.pos, c.rc);
        else s.depth = old->depth;
        now.push_back(s);
        if (s.dug) dug.push_back(c);
    }
    for (const auto& s : O.seen)
        if (std::none_of(all.begin(), all.end(), [&](const CraterRec& c) { return c.id == s.id; })) redo(s.pos, s.rc);
    std::vector<uint32_t> fresh;
    for (const auto& s : now) if (s.dug && std::none_of(O.seen.begin(), O.seen.end(), [&](const auto& q) { return q.id == s.id && q.dug; })) fresh.push_back(s.id);
    O.seen = std::move(now);
    { std::lock_guard<std::mutex> lk(O.craters->m); O.craters->all = std::move(dug); }
    for (const CraterRec& c : O.craters->all) {
        if (std::find(fresh.begin(), fresh.end(), c.id) == fresh.end()) continue;
        size_t n = 0;
        const glm::vec2 m(c.pos.x, c.pos.z), e(3.0f * c.rc + 6.0f);
        for (size_t l = 0; l < O.layers.size(); ++l)
            if (int(l) != O.crater_layer) n += O.layers[l].field.prune(m - e, m + e, O.kinfo, [&](const objf::Inst& I) { return crater_takes(c, I.pos.x, I.pos.z, O.kinfo[I.kind].radius * I.scale); });
        if (n) ++O.changed;
        log::infof("[crater] at (%.0f, %.0f): %zu outcrop stones gone, %zu broken blocks", double(c.pos.x), double(c.pos.z), n, crater_blocks(c).size());
    }
}

void PropsSys::objects_poll() {
    if (kOff) return;
    if (!eng.objects_) eng.objects_ = new ObjectsState();
    if (!eng.objects_->test_tried) {
        eng.objects_->test_tried = true;
        objects_test_setup();
    }
    ObjectsState& O = *eng.objects_;
    // THE OPEN GROUND'S OUTCROPS (2026-12-12, agent "ground", round 2; docs/ARCHITECTURE.md "The open ground close up,
    // round 2"). Rock breaking the surface of a field: a boulder of the rock kit (assets/rocks/boulders.rockf boulder_s* / _m* /
    // _l1 / _l3, with its own bake - rock_piece), half sunk into the ground, wherever the open ground's cells say an
    // outcrop is (engine/ground_cells.h - the twin of shaders/ground_relief_cells.glsl, where the terrain draws the
    // collar of earth round it, the grass leaves its gap and the debris lays stones round its foot). A layer of 32 m
    // cells ahead of the visible edge; each cell's rocks a pure function of the cell (a worker makes them). Kept off every
    // road (road_clear.h), the places that keep rocks off ("rocks" in levels/city/world/home.places), the shore's band
    // (1.2 - 2.6 m over the water, as the terrain's relief), steep ground. VIBE_NO_GROUND_RELIEF=1 or
    // VIBE_NO_OUTCROP_ROCKS=1: none.
    if (!O.trails_tried) { O.trails_tried = true; eng.sys<TownLifeSys>().trail_things_init(); }      // (the walking trails' logs, posts and cairns: trail_things.cpp)
    if (!O.outcrops_tried && !rockf::kit().empty()) {
        O.outcrops_tried = true;
        static const bool off = std::getenv("VIBE_NO_GROUND_RELIEF") != nullptr || std::getenv("VIBE_NO_OUTCROP_ROCKS") != nullptr;      // VIBE_NO_OUTCROP_ROCKS=1: the open ground's outcrops without their rock meshes (the earth collars, the grass's gaps and the stone rings stay)
        if (!off && eng.rt_.terrain_raymarch_enabled && eng.rt_.textures_enabled) {
            struct OcKind { int kind; float rxz, top, lo, reach, belly; };
            std::vector<OcKind> fam[3];
            static const char* kNames[3][4] = { { "boulder_s1", "boulder_s2", "boulder_s3", "boulder_s4" },
                                                { "boulder_m1", "boulder_m2", "boulder_m3", "boulder_m4" },
                                                { "boulder_l1", "boulder_l3", nullptr, nullptr } };
            const auto& kit = rockf::kit();
            for (int f = 0; f < 3; ++f)
                for (const char* nm : kNames[f]) {
                    if (!nm) continue;
                    for (size_t p = 0; p < kit.size(); ++p) {
                        if (kit[p].name != nm) continue;
                        std::vector<game::LevelMesh> ms{ kit[p].lod[0].whole() };
                        const game::LevelMesh nearest = ms[0];
                        const int k = objects_add_kind(nm, ms, f > 0);
                        if (k < 0) break;
                        for (CastleMeshGpu& g : O.kinds[size_t(k)].parts) g.rock_piece = int(p);      // (the piece's bake: rock_bake.cpp)
                        const glm::vec3 lo = nearest.bmin, hi = nearest.bmax;
                        float reach=0.f;
                        for (const auto& v : nearest.verts)
                            reach=std::max(reach,v.p.x*v.p.x+v.p.z*v.p.z);
                        fam[f].push_back({ k, 0.5f * std::max(hi.x - lo.x, hi.z - lo.z), hi.y, lo.y, std::sqrt(reach),
                                           rockrule::belly(nearest.verts.size(), [&](size_t i) { return nearest.verts[i].p; }) });
                        if (kLog) log::infof("[objects] %s: belly at %.2f of %.2f .. %.2f m", nm, double(fam[f].back().belly), double(lo.y), double(hi.y));
                        break;
                    }
                }
            if (!fam[0].empty() && !fam[1].empty()) {
                if (fam[2].empty()) fam[2] = fam[1];
                const float wl = eng.rt_.water_level;
                const int rocks_layer = places::home().layer("rocks");
                // BUILT GROUND (2026-12-13, the stone carpet's round 3 - the owner: "stones and pebbles are also in carparks ...
                // they come through the terrain": the open ground's outcrop rocks stood up through the tower's car park, whose
                // place claims no `rocks` margin). Any place's levelled or sunk ground - a `ground flat / slope / sink` shape:
                // a terrace, a car park, paving - is built: no rock there, from the same shapes the ground is levelled by, so a
                // new place is covered without a word here. (Its blend - the bank round it - stays open ground.)
                auto built = [](float x, float z, float r) {
                    if (r < 20.0f && trails::home().within(x, z, trails::kHalf + r)) return true;      // (a walking trail goes round no boulder: the boulder lies elsewhere)
                    for (const places::Stamp& S : places::home().stamps()) {
                        if (S.kind != places::Stamp::Flat && S.kind != places::Stamp::Slope && S.kind != places::Stamp::Sink) continue;
                        if (x < S.box.x - r || x > S.box.z + r || z < S.box.y - r || z > S.box.w + r) continue;
                        for (const places::StampShape& sh : S.shapes)
                            if (std::abs(x - sh.c.x) < sh.e.x + r && std::abs(z - sh.c.y) < sh.e.y + r) return true;
                    }
                    return false;
                };
                // KEPT GROUND (engine/kept_ground.h): no rock breaks through beside a road or between buildings - the shaders'
                // rule (ground_relief_cells.glsl grc_outcrop), on the same footprints.
                auto kept_here = [cuts = std::make_shared<const std::vector<glm::vec4>>(eng.home_grass_cuts_)](float x, float z) {
                    float q = kept::kFar;
                    if (globe::current().home || globe::ring_now().on) if (const float d = highway::distance(x, z); d < 20.0f) q = kept::road_q(d - road_surface::verge_edge(x, z));
                    for (const glm::vec4& b : *cuts) if (q > 0.0f) q = std::min(q, kept::box_q(b, x, z));
                    return kept::share(q, x, z) > 0.4f;
                };
                log::infof("[objects] kept ground: %zu footprints known", eng.home_grass_cuts_.size());
                auto ground = [this, wl](float x, float z) {
                    return (std::abs(x) < 1020.0f && std::abs(z) < 1020.0f) ? eng.sample_terrain_height(x, z) : world_drawn_ground_height(x, z, wl, 9);
                };
                auto rock_layer = [&](float cell, float limit, ObjFill fill) {
                    const int layer = objects_add_layer(cell, limit + rock_lod::rock_prefetch, std::move(fill));
                    O.layers[size_t(layer)].rock_limit = limit;
                };
                // THE BROKEN ROCK OF A BOMB'S CRATER (2026-12-23; engine/crater_stones.h): blocks on its floor, in its wall, on
                // the rim and round it, each stood on the lowest ground under it - the ground as it is AFTER the hole was dug
                // (away from home's grid the hole is written on a worker: none until it is there - objects_craters).
                rock_layer(32.f, rock_lod::outcrop_range, [fam0=fam[0], fam1=fam[1], fam2=fam[2], ground, wl, built, list=O.craters](glm::ivec2 cell, float size, std::vector<objf::Inst>& out) {
                    std::vector<CraterRec> all;
                    { std::lock_guard<std::mutex> lk(list->m); all = list->all; }
                    const glm::vec2 lo = glm::vec2(cell) * size, hi = lo + glm::vec2(size);
                    for (const CraterRec& c : all) {
                        const float far_out = 2.3f * c.rc;
                        if (c.pos.x + far_out < lo.x || c.pos.x - far_out > hi.x || c.pos.z + far_out < lo.y || c.pos.z - far_out > hi.y) continue;
                        for (const CraterBlock& b : crater_blocks(c)) {
                            if (b.p.x < lo.x || b.p.x >= hi.x || b.p.y < lo.y || b.p.y >= hi.y) continue;
                            if (b.rr > 1.1f && (road_clear::on_road(b.p.x, b.p.y, b.r) || built(b.p.x, b.p.y, b.r))) continue;      // (what still is road or paving stays clear)
                            bool other = false;                                      // (over another crater's bowl: that one has its own)
                            for (const CraterRec& q : all) if (q.id > c.id && glm::distance(glm::vec2(q.pos.x, q.pos.z), b.p) < 1.3f * q.rc) { other = true; break; }
                            if (other) continue;
                            float h = ground(b.p.x, b.p.y);
                            for (int k = 0; k < 6; ++k) {
                                const float a = b.yaw + 1.0471976f * float(k);
                                h = std::min(h, ground(b.p.x + 0.8f * b.r * std::cos(a), b.p.y + 0.8f * b.r * std::sin(a)));
                            }
                            if (h < wl + 0.3f) continue;
                            const auto& F = b.r < 0.45f ? fam0 : (b.r < 0.85f ? fam1 : fam2);
                            const OcKind& K = F[std::min(size_t(b.pick * float(F.size())), F.size() - 1)];
                            const float scale = b.r / std::max(K.rxz, 0.05f);
                            out.push_back({ glm::vec3(b.p.x, rockrule::belly_seat(h - K.top * scale * b.bury, h, ground(b.p.x, b.p.y), K.belly * scale, K.top * scale), b.p.y), b.yaw, scale, uint32_t(K.kind) });
                        }
                    }
                });
                O.crater_layer = int(O.layers.size()) - 1;
                // Columnar basalt in the exposed flanks of the older flows.
                // Each shaft has its own bounds for shadows and collision.
                std::array<int,volcano::columns::variants> basalt;
                for (int i=0;i<volcano::columns::variants;++i) {
                    std::vector<game::LevelMesh> parts;
                    parts.push_back(volcano::columns::mesh(i,kTexRock));
                    const std::string name="bruna_basalt_"+std::to_string(i);
                    basalt[i]=objects_add_kind(name.c_str(),parts,i<volcano::columns::shafts);
                }
                rock_layer(volcano::columns::cell,500.f,
                    [basalt,built,rocks_layer](glm::ivec2 cell,float,std::vector<objf::Inst>& out) {
                        const size_t start=out.size();
                        int standing=0;
                        volcano::columns::place(cell.x,cell.y,[&](const volcano::columns::Column& col) {
                            const float x=col.pos.x, z=col.pos.z, r=col.reach();
                            const int kind=basalt[col.variant];
                            if (kind<0 || road_clear::on_road(x,z,r) || built(x,z,r) ||
                                places::home().blocked(rocks_layer,x,z,r)) return;
                            if (!col.fallen()) ++standing;
                            out.push_back({col.pos,col.yaw,col.scale,uint32_t(kind)});
                        });
                        // A lone unbroken pillar looks like a survey post.
                        if (standing<6) out.resize(start);
                    });
                // Weathered standing stones. Individual colliders keep the gaps
                // walkable. All randomness is tied to the streaming cell.
                std::vector<int> stones;
                for (uint32_t variant=0; variant<5; ++variant) {
                    game::LevelMesh mesh;
                    mesh.tex_albedo=mesh.tex_normal=kTexBed+2;
                    mesh.tint=glm::mix(glm::vec3(.52f,.56f,.51f),glm::vec3(.75f,.70f,.59f),float(variant)*.24f);
                    mesh.fallback=mesh.tint*.42f;
                    mesh.relief=.8f;
                    uint32_t seed=0x9c5e74u+variant;
                    using V=glm::vec3;
                    constexpr int sides=16, levels=9;
                    V ring[levels][sides];
                    const float lean=(rnd(seed)-.5f)*.49f;
                    for (int j=0;j<sides;++j) {
                        const float a=6.2831853f*float(j)/sides;
                        const float rx=std::cos(a), rz=std::sin(a);
                        const float facet=.88f+.19f*rnd(seed);
                        for (int k=0;k<levels;++k) {
                            float u=float(k)/float(levels-1);
                            float r=facet*(1.07f-.23f*u+.082f*rnd(seed))*(k==levels-1?.69f:1.f);
                            ring[k][j]=V(.81f*rx*r+lean*u,-.64f+u*(3.92f+rx*.21f)+(rnd(seed)-.5f)*.19f,.54f*rz*r);
                        }
                    }
                    auto triangle=[&](V a,V b,V c) {
                        const V n=glm::normalize(glm::cross(b-a,c-a));
                        for (V v : {a,b,c}) {
                            mesh.idx.push_back(uint32_t(mesh.verts.size()));
                            mesh.verts.push_back({v,n,(v.x+v.z)*.68f,(v.y+.24f*v.z)*.68f});
                            mesh.bmin=glm::min(mesh.bmin,v); mesh.bmax=glm::max(mesh.bmax,v);
                        }
                    };
                    for (int j=0;j<sides;++j) {
                        int t=(j+1)%sides;
                        for (int k=0;k+1<levels;++k) {
                            triangle(ring[k][j],ring[k+1][j],ring[k+1][t]);
                            triangle(ring[k][j],ring[k+1][t],ring[k][t]);
                        }
                        triangle(ring[levels-1][j],V(lean,3.34f,0),ring[levels-1][t]);
                        triangle(ring[0][j],ring[0][t],V(0,-.65f,0));
                    }
                    std::vector<game::LevelMesh> parts;
                    parts.push_back(std::move(mesh));
                    const std::string name="standing_stone_"+std::to_string(variant);
                    const int kind=objects_add_kind(name.c_str(),parts,true);
                    if (kind>=0) stones.push_back(kind);
                }
                if (!stones.empty()) objects_add_layer(448.f,720.f,
                    [stones,ground,wl,rocks_layer,built](glm::ivec2 cell,float size,std::vector<objf::Inst>& out) {
                        uint32_t seed=hash2(cell.x,cell.y,0x217ac1u);
                        if (rnd(seed)>.34f) return;
                        // One circle at most. Try another site in the same cell when
                        // the first point falls on a road, in the sea or on a cliff.
                        for (int attempt=0;attempt<4;++attempt) {
                            const float x=(float(cell.x)+.16f+.68f*rnd(seed))*size;
                            const float z=(float(cell.y)+.16f+.68f*rnd(seed))*size;
                            if (road_clear::on_road(x,z,54.f) || built(x,z,60.f) || places::home().blocked(rocks_layer,x,z,28.f)) continue;
                            const float h=ground(x,z);
                            if (h<wl+9.f || h>260.f) continue;
                            const int count=9+int(6.f*rnd(seed));
                            const float radius=6.1f+3.7f*rnd(seed), offset=6.28f*rnd(seed);
                            const size_t start=out.size();
                            for (int i=0;i<count;++i) {
                                if (i==1 || i==count-2) continue;
                                const float a=offset+6.2831853f*float(i)/float(count);
                                const float r=radius+.51f*rnd(seed);
                                const float px=x+r*std::cos(a), pz=z+r*std::sin(a);
                                const float y=ground(px,pz);
                                if (std::abs(y-h)>1.65f || std::abs(y-ground(px+1,pz))>.35f ||
                                    std::abs(y-ground(px,pz+1))>.35f) { out.resize(start); break; }
                                const float scale=i==0?1.32f:.48f+.64f*rnd(seed);
                                const auto kind=stones[size_t(seed)%stones.size()];
                                out.push_back({glm::vec3(px,y-.08f,pz),1.57f-a+.22f*rnd(seed),scale,uint32_t(kind)});
                            }
                            if (out.size()==start) continue;
                            if (kLog) log::infof("[stones] circle %.1f %.1f %.1f",x,h,z);
                            return;
                        }
                    });
                // Flat jointed stone in open grass. A separate layer leaves the established
                // outcrop distribution unchanged. Placement and ground probes run on its worker.
                struct Shelf { int kind; glm::vec3 extent; float top; };
                std::vector<Shelf> beds;
                for (auto& group : game::load_mesh_groups("assets/rocks/shelves.mesh")) {
                    auto& m = group.mesh;
                    if (m.idx.empty()) continue;
                    m.tex_albedo = m.tex_normal = kTexBed + 2;
                    m.tint = (beds.size() % 2) ? glm::vec3(.58f,.61f,.63f) : glm::vec3(.76f,.71f,.64f);
                    m.fallback = m.tint * .42f;
                    m.relief = 1.f;
                    m.bmin = glm::vec3(1e9f); m.bmax = -m.bmin;
                    for (auto& v : m.verts) {
                        m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p);
                        v.u *= .34f; v.v *= .34f;
                    }
                    const auto e = glm::max(glm::abs(m.bmin), glm::abs(m.bmax));
                    const float top = m.bmax.y;
                    std::vector<game::LevelMesh> parts;
                    parts.push_back(std::move(m));
                    const int kind = objects_add_kind(group.name.c_str(), parts, true);
                    if (kind >= 0) beds.push_back({kind, e, top});
                }
                if (!beds.empty()) rock_layer(24.f, 205.f,
                    [beds, ground, wl, rocks_layer, built, kept_here, mask = std::make_shared<const std::vector<uint8_t>>(eng.grass_mask_data_)](glm::ivec2 cell, float size, std::vector<objf::Inst>& out) {
                    uint32_t seed = hash2(cell.x, cell.y, 0x540c1u);
                    if (rnd(seed) > .71f) return;
                    const float x = (float(cell.x) + .18f + .64f * rnd(seed)) * size;
                    const float z = (float(cell.y) + .18f + .64f * rnd(seed)) * size;
                    const auto& bed = beds[size_t(rnd(seed) * float(beds.size()))];
                    const float yaw = rnd(seed) * 6.2831853f;
                    const float scale = .8f + .34f * rnd(seed);
                    const float radius = scale * glm::length(glm::vec2(bed.extent.x, bed.extent.z));
                    if (road_clear::on_road(x,z,radius+2.f) || built(x,z,radius) || kept_here(x,z) ||
                        places::home().blocked(rocks_layer,x,z,radius) || rockf::sand_ground(x,z) > 0.f) return;
                    const float h = ground(x,z);
                    if (h < wl + 6.f || h > 125.f || scarpet::weight(x,z,h,1.f,wl,0.f) > .32f) return;
                    float low = h, high = h;
                    const float cs = std::cos(yaw), sn = std::sin(yaw);
                    for (int i = -4; i <= 4; ++i) for (int j = -2; j <= 2; ++j) {
                        const float u = float(i) * .25f * bed.extent.x * scale;
                        const float v = float(j) * .5f * bed.extent.z * scale;
                        const float px = x + cs*u + sn*v, pz = z - sn*u + cs*v;
                        if (!mask->empty() && std::abs(px) < 1024.f && std::abs(pz) < 1024.f) {
                            const int mx = int((px / 2048.f + .5f)*kGrassMaskDim);
                            const int mz = int((pz / 2048.f + .5f)*kGrassMaskDim);
                            const size_t a = size_t(mz*kGrassMaskDim + mx)*2;
                            if (a >= mask->size() || (*mask)[a] < 60) return;
                        }
                        // Same two dry-clay octaves as grc_dry in ground_relief_cells.glsl.
                        if (gcell::noise(px,pz,.09f,13,13)*.7f + gcell::noise(px,pz,.31f,5,5)*.3f > .73f) return;
                        const float gy = ground(px,pz);
                        low = std::min(low,gy); high = std::max(high,gy);
                        if (high - low > .22f) return;
                    }
                    const float y = std::min(h - .046f, low + .365f - bed.top * scale);
                    if (y + bed.top * scale < high + .035f) return;
                    out.push_back({glm::vec3(x,y,z),yaw,scale,uint32_t(bed.kind)});
                    if (std::getenv("VIBE_LOG_SHELVES")) log::infof("[shelf] %.2f %.2f %.2f exposure %.3f", x,y,z,y+bed.top*scale-low);
                });
                rock_layer(32.0f, rock_lod::outcrop_range, [fam0 = fam[0], fam1 = fam[1], fam2 = fam[2], ground, wl, rocks_layer, built, kept_here, octaves=std::clamp(eng.rt_.terrain_raymarch_octaves,4,24)](glm::ivec2 c, float cell_m, std::vector<objf::Inst>& out) {
                    // Use the full close-up surface to seat the blocks and the chips
                    // independently. Check the rotated footprint of every piece.
                    const auto surface=[&](float x,float z) {
                        const float h=world_drawn_ground_height(x,z,wl,octaves);
                        return h+raymarch_ground_relief(x,z,h,wl);
                    };
                    const auto place_lava=[&](volcano::lava::Block b, bool cone) {
                        // (on the stretches no large boulders: half sunk those two are smooth domes, and against the sea they stood in a row like helmets)
                        if (!cone) b.radius=std::min(b.radius,1.15f*(.72f+.28f*b.burial));
                        const auto& family=b.radius<.75f ? fam0 : (b.radius<1.15f || !cone ? fam1 : fam2);
                        const OcKind& kind=family[size_t(b.variant*float(family.size()))];
                        const float scale=b.radius/kind.rxz, extent=scale*kind.reach;
                        if ((cone && !volcano::lava::clear(b,extent,volcano::sample(b.x,b.z))) ||
                            road_clear::on_road(b.x,b.z,extent) || built(b.x,b.z,extent) ||
                            places::home().blocked(rocks_layer,b.x,b.z,extent)) return;
                        const float h=surface(b.x,b.z);
                        if (h<wl+2.6f) return;
                        float low=h,high=h;
                        for (int k=0;k<6;++k) {
                            const float a=b.yaw+k*1.0471976f;
                            const float g=surface(b.x+.95f*b.radius*std::cos(a),b.z+.95f*b.radius*std::sin(a));
                            low=std::min(low,g);
                            high=std::max(high,g);
                        }
                        if (high-low>2.25f*b.radius) return;
                        const float top=kind.top*scale;
                        const float y=rockrule::belly_seat(volcano::lava::base(h,low,top,kind.lo*scale,b.burial),low,h,kind.belly*scale,top);
                        // (above 400 m the old snow can lie on it: bruna_stones.glsl brunaShows)
                        const float shows=cone ? 1.1f*volcano::litter::brunaShows(3.f*volcano::brunaSummit(h)) : 0.f;
                        if (y+top<h+std::max(.08f*b.radius,shows)) return;
                        out.push_back({glm::vec3(b.x,y,b.z),b.yaw,scale,uint32_t(kind.kind)});
                    };
                    const float kR = gcell::cell_size(5.0f);
                    const float x0 = float(c.x) * cell_m, z0 = float(c.y) * cell_m, x1 = x0 + cell_m, z1 = z0 + cell_m;
                    // (where rock gathers by the lie of the land, slopes' feet and crests: engine/land_lie.h)
                    const auto land = land_lie::over(x0 - 16.0f, z0 - 16.0f, x1 + 16.0f, z1 + 16.0f, globe::chart_serial(), wl, true, [&](float x, float z) { return world_drawn_ground_height(x, z, wl, 6); });
                    for (float iz = std::floor(z0 / kR) - 1.0f; iz <= std::floor(z1 / kR); iz += 1.0f)
                        for (float ix = std::floor(x0 / kR) - 1.0f; ix <= std::floor(x1 / kR); ix += 1.0f) {
                            // (the landscape's slope at the cell's middle, as the terrain's coarse normal gives it)
                            const float mx = (ix + 0.5f) * kR, mz = (iz + 0.5f) * kR;
                            const float hxp = ground(mx + 2.0f, mz), hxn = ground(mx - 2.0f, mz), hzp = ground(mx, mz + 2.0f), hzn = ground(mx, mz - 2.0f);
                            const glm::vec3 n = glm::normalize(glm::vec3(hxn - hxp, 4.0f, hzn - hzp));
                            // (the loose stones on rocky ground are the stone carpet's: engine/stone_carpet.h)
                            const gcell::Outcrop oc = gcell::outcrop_of_cell(ix, iz, n.y);
                            if (n.y < 0.6f) continue;
                            const float lava=volcano::lava::cover(mx,mz,n.y,volcano::sample(mx,mz));
                            // (away from the cone: the same blocks and chips on the rich rocky stretches - shaders/stony_land.glsl)
                            // (not in the sandstone country: black blocks there, the sand on their tops the ground's own colour, looked like bowls in the air)
                            const float stretch=lava>0.f ? 0.f : .80f*scarpet::stony(mx,mz,ground(mx,mz)-wl,land->at(mx,mz),land->loose_at(mx,mz))*glm::smoothstep(.62f,.80f,n.y)*(1.f-glm::smoothstep(0.f,.35f,rockf::sand_ground(mx,mz)));
                            if (stretch>.02f) {
                                if (mx>=x0 && mx<x1 && mz>=z0 && mz<z1 && !volcano::touches_lava(mx,mz,6.f)) {
                                    const auto group=volcano::lava::group(ix,iz,stretch,oc);
                                    for (int i=0;i<group.count;++i) place_lava(group.rocks[i],false);
                                }
                                continue;
                            }
                            if (lava>0.f) {
                                if (mx>=x0 && mx<x1 && mz>=z0 && mz<z1) {
                                    const auto group=volcano::lava::group(ix,iz,lava,oc);
                                    for (int i=0;i<group.count;++i) place_lava(group.rocks[i],true);
                                }
                                continue;
                            }
                            if (oc.r <= 0.0f || oc.cx < x0 || oc.cx >= x1 || oc.cz < z0 || oc.cz >= z1) continue;      // (each in the cell its middle lies in)
                            if (volcano::touches_lava(oc.cx,oc.cz,1.f+oc.r)) continue;
                            if (road_clear::on_road(oc.cx, oc.cz, oc.r) || places::home().blocked(rocks_layer, oc.cx, oc.cz, oc.r) || built(oc.cx, oc.cz, oc.r) || kept_here(oc.cx, oc.cz)) continue;
                            // (stood on the lowest ground under it, so no edge hangs in the air on a slope)
                            const float mid = ground(oc.cx, oc.cz);
                            float gy = mid;
                            for (int k = 0; k < 6; ++k) {
                                const float a = 1.0471976f * float(k) + oc.yaw;
                                gy = std::min(gy, ground(oc.cx + 0.95f * oc.r * std::cos(a), oc.cz + 0.95f * oc.r * std::sin(a)));
                            }
                            if (gy < wl + 2.6f) continue;
                            const std::vector<OcKind>& F = oc.r < 0.75f ? fam0 : (oc.r < 1.15f ? fam1 : fam2);
                            const OcKind& K = F[size_t(std::min(int(oc.rr[1] * float(F.size())), int(F.size()) - 1))];
                            objf::Inst I;
                            I.scale = oc.r / std::max(K.rxz, 0.05f);
                            const float sink = K.top * I.scale * (0.25f + 0.25f * oc.rr[2]);       // (a quarter to a half of it in the ground)
                            I.pos = glm::vec3(oc.cx, rockrule::belly_seat(gy - sink, gy, mid, K.belly * I.scale, K.top * I.scale), oc.cz);
                            I.yaw = oc.yaw;
                            I.kind = uint32_t(K.kind);
                            out.push_back(I);
                        }
                });
                log::infof("[objects] the open ground's outcrops: %zu / %zu / %zu kinds of the rock kit, 32 m cells, visible to %.0f m", fam[0].size(), fam[1].size(), fam[2].size(), double(rock_lod::outcrop_range));
                // (round 6 laid clusters of the kit's small pieces on rocky ground here; the stone carpet - engine/stone_carpet.h - lays
                //  rocky ground's stones since 2026-12-13, the kit pieces read as blotched shards among them and were off from then
                //  on: taken out in the 2026-12-13 review with their two kit models, which were still built at every start.)
            } else log::warnf("[objects] the open ground's outcrops: the rock kit has no boulder_s* / boulder_m* pieces - no rocks (tools/rocks/make_formations.py)");
        }
    }
    if (O.layers.empty() || !globe::current().home) { eng.obj_cols_.clear(); O.near_rt.clear(); O.near_changed = ~0ull; return; }
    const glm::vec3 eye = eng.player_.eye_position();
    const glm::vec2 e2(eye.x, eye.z);
    const director::Second& second = director::the().second;      // (a scene's next shot: its boulders too)
    const glm::vec2 s2(second.at.x, second.at.z), *sp = second.on ? &s2 : nullptr;
    static glm::vec4 second_was(0.0f);
    if (second_was != second.key()) { second_was = second.key(); for (ObjectsState::Layer& L : O.layers) L.rock_ring_full = false; }
    objects_craters();
    for (ObjectsState::Layer& L : O.layers) {
        // Once the prefetched ring is full, a few metres of camera motion
        // cannot expose its edge. Keep polling pending work every frame.
        if (L.rock_ring_full && glm::distance(L.filled_at, e2) < 6.f) continue;
        L.rock_ring_full = false;
        if (L.job.valid() && L.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const auto now = std::chrono::steady_clock::now().time_since_epoch();
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
            const bool blocks = O.crater_layer >= 0 && &L == &O.layers[size_t(O.crater_layer)];
            const bool stale = std::exchange(L.stale, false);
            for (objf::Cell& C : L.job.get()) {
                if (stale) break;
                C.ready_ms = uint64_t(ms);
                // (a cell made on the ground before a crater: its stones there are gone)
                if (!blocks && !O.seen.empty()) {
                    const size_t before = C.inst.size();
                    C.inst.erase(std::remove_if(C.inst.begin(), C.inst.end(), [&](const objf::Inst& I) { return O.crater_gone(I); }), C.inst.end());
                    if (C.inst.size() != before) objf::finish_cell(C, O.kinfo);
                }
                if (L.field.add(std::move(C), e2, sp)) ++O.changed;
            }
            L.pending.clear();
        }
        if (L.field.drop_far(e2, sp) > 0) ++O.changed;
        if (!L.job.valid()) {
            L.pending = L.field.missing(e2, 48);
            if (L.pending.empty() && sp) L.pending = L.field.missing(s2, 48);
            if (L.pending.empty() && L.rock_limit > 0.f) {
                L.rock_ring_full = true;
                L.filled_at = e2;
            }
            if (!L.pending.empty()) {
                // (the worker: fill is a pure function of the cell; the kinds' table by value)
                L.job = std::async(std::launch::async, [cells = L.pending, fill = L.fill, kinds = O.kinfo, cm = L.field.cell_m]() { jobs::Background bg;
                    std::vector<objf::Cell> out(cells.size());
                    for (size_t i = 0; i < cells.size(); ++i) {
                        out[i].c = cells[i];
                        fill(cells[i], cm, out[i].inst);
                        objf::finish_cell(out[i], kinds);
                    }
                    return out;
                });
            }
        }
    }
    // The near lists, when the eye has moved 2 m or the cells changed: the ray-traced set by how big
    // each looks (radius / distance), each growing in (rock_lod.h traced_share), the solid ones' boxes within 60 m.
    if (O.near_changed == O.changed && glm::distance(eye, O.near_eye) < rock_lod::kTracedStep) return;
    O.near_changed = O.changed;
    O.near_eye = eye;
    constexpr float kRtReach = 320.0f, kColReach = 60.0f;
    constexpr size_t kRtMax = 3000;
    struct Cand { float pr, d; const objf::Inst* I; };
    static std::vector<Cand> cand;
    cand.clear();
    eng.obj_cols_.clear();
    for (const ObjectsState::Layer& L : O.layers)
        for (const objf::Cell& C : L.field.cells()) {
            const float dc = glm::distance(eye, glm::clamp(eye, C.bmin, C.bmax));
            if (dc > kRtReach) continue;
            for (const objf::Inst& I : C.inst) {
                const objf::Kind& K = O.kinfo[I.kind];
                const float d = std::max(glm::distance(eye, I.pos + K.centre * I.scale), 1.0f);
                const float pr = K.radius * I.scale / d;
                if (pr > rock_lod::kTracedLook || d < rock_lod::kTracedNear) cand.push_back({ pr, d, &I });
                if (d < kColReach && O.kinds[I.kind].collide) {
                    collision::AABB a;
                    inst_box(I, O.kinds[I.kind].lo, O.kinds[I.kind].hi, a.min, a.max);
                    eng.obj_cols_.push_back(a);
                }
            }
        }
    float least = 1.0f;      // (the smallest look that is held)
    if (cand.size() > kRtMax) {
        std::nth_element(cand.begin(), cand.begin() + ptrdiff_t(kRtMax), cand.end(), [](const Cand& a, const Cand& b) { return a.pr > b.pr; });
        cand.resize(kRtMax);
        for (const Cand& c : cand) if (c.d >= rock_lod::kTracedNear) least = std::min(least, c.pr);
    } else least = rock_lod::kTracedLook;
    O.near_rt.clear();
    ++O.near_rev;
    for (const Cand& c : cand) {
        const ObjectsState::Kind& K = O.kinds[c.I->kind];
        const float share = rock_lod::traced_share(c.pr, c.d, least);
        if (share < 0.02f) continue;
        objf::Inst grown = *c.I;
        grown.scale *= share;
        const glm::mat4 xf = inst_matrix(grown);
        for (size_t p = 0; p < K.parts.size(); ++p) {
            if (K.parts[p].show_m < 0.0f) continue;       // (a far shape is not what casts the shadow near)
            ObjDraw d;
            d.proto = &K.parts[p];
            d.consts = nullptr;
            d.xf = xf;
            inst_box(grown, K.info[p].lo, K.info[p].hi, d.lo, d.hi);
            d.lod = -1;
            O.near_rt.push_back(d);
        }
    }
}

uint32_t PropsSys::objects_rt_revision() const { return eng.objects_ ? eng.objects_->near_rev : 0u; }

const std::vector<VulkanEngine::ObjDraw>& PropsSys::objects_near_rt() const {
    static const std::vector<ObjDraw> none;
    return eng.objects_ && globe::current().home ? eng.objects_->near_rt : none;
}

// The objects the camera may see this frame, each part with its level (once a frame: cull_mesh_parts).
// lod_scale: pixels a metre covers at 1 m; half_h: half the view height (px); lod_px: the error allowed.
const std::vector<VulkanEngine::ObjDraw>& PropsSys::objects_visible(float lod_scale, float half_h, float lod_px) {
    static const std::vector<ObjDraw> none;
    if (kOff || !eng.objects_ || eng.objects_->layers.empty() || !globe::current().home) return none;
    ObjectsState& O = *eng.objects_;
    if (O.draw_frame == eng.frame_number_) return O.draw;
    O.draw_frame = eng.frame_number_;
    O.draw.clear();
    const auto t0 = std::chrono::steady_clock::now();
    const FrameView& fv = eng.current_frame_view_;
    const glm::vec3 eye = fv.eye_pos;
    const PartLodParams& LP = part_lod_params();
    for (ObjectsState::Kind& K : O.kinds)
        for (size_t p = 0; p < K.parts.size(); ++p) eng.sys<PackagesSys>().mesh_part_consts(&K.parts[p], K.info[p].consts);
    const auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t0.time_since_epoch()).count();
    struct Vis { const objf::Inst* I; float d, coverage; };
    static std::vector<Vis> vis;
    for (const ObjectsState::Layer& L : O.layers)
        for (const objf::Cell& C : L.field.cells()) {
            ++O.st_cells;
            if (C.inst.empty() || !aabb_visible(fv.frustum, C.bmin, C.bmax)) continue;
            ++O.st_cells_in;
            const float dc = glm::distance(eye, glm::clamp(eye, C.bmin, C.bmax));
            if (L.rock_limit > 0.f && dc >= L.rock_limit) continue;
            const float age_ms = float(uint64_t(now_ms) - C.ready_ms);
            for (const objf::Run& R : C.runs) {
                const objf::Kind& KI = O.kinfo[R.kind];
                // (nothing of this kind in the cell can be bigger or nearer than this)
                if (!LP.off && objf::sphere_px(KI.radius * R.max_scale, dc, lod_scale) < 1.5f * lod_px) continue;
                if (objf::far_cut(KI.half_sum * R.max_scale, dc)) continue;
                ++O.st_runs;
                vis.clear();
                for (uint32_t i = R.first; i < R.first + R.count; ++i) {
                    const objf::Inst& I = C.inst[i];
                    const glm::vec3 m = I.pos + KI.centre * I.scale;
                    const float r = KI.radius * I.scale;
                    bool out = false;
                    for (int pl = 0; pl < 6 && !out; ++pl) out = glm::dot(glm::vec3(fv.frustum.planes[pl]), m) + fv.frustum.planes[pl].w < -r;
                    if (out) continue;
                    const float d = std::max(glm::distance(eye, m) - r, 0.0f);
                    const float px = objf::sphere_px(r, d, lod_scale);
                    if (!LP.off && px < 1.5f * lod_px) continue;
                    if (objf::far_cut(KI.half_sum * I.scale, d)) continue;
                    float coverage = 1.f;
                    if (L.rock_limit > 0.f) {
                        coverage = rock_lod::rock_coverage(d, r, L.rock_limit, px, LP.off ? 0.f : 1.5f * lod_px, age_ms);
                        if (coverage <= .001f) continue;
                    }
                    vis.push_back({ &I, d, coverage });
                }
                if (vis.empty()) continue;
                O.st_inst += vis.size();
                const ObjectsState::Kind& K = O.kinds[R.kind];
                for (size_t p = 0; p < K.parts.size(); ++p) {
                    const CastleMeshGpu& g = K.parts[p];
                    const ObjectsState::Part& P = K.info[p];
                    const float diag0 = glm::length(P.hi - P.lo);
                    for (const Vis& v : vis) {
                        // (a part's own distances, 2026-12-06: show_m > 0 = fine detail, drawn only within it; < 0 = a far
                        //  shape - a lattice tower's silhouette -, drawn only beyond it. Times the object's size.)
                        // ... and the change from one to the other is a dithered cross-fade over 0.85 .. 1.15 of that distance
                        //  (2026-12-07: a lattice tower popped to its silhouette): the near part thins out, the far one fills
                        //  in - ObjDraw::fade, the batched parts' own screen-door dither (part_batch.glsl part_lod_dither_drop).
                        float coverage = v.coverage;
                        if (g.show_m != 0.0f) {
                            const float lim = std::abs(g.show_m) * v.I->scale;
                            const float t = glm::smoothstep(0.85f * lim, 1.15f * lim, v.d);
                            const float cover = g.show_m > 0.0f ? 1.0f - t : t;
                            coverage *= cover;
                            if (coverage <= 0.01f) continue;
                        }
                        ObjDraw d;
                        d.fade = coverage < .999f ? coverage : 0.f;
                        d.proto = &g;
                        d.consts = P.consts;
                        inst_box(*v.I, P.lo, P.hi, d.lo, d.hi);
                        d.lod = -1;
                        if (!LP.off && P.levels > 0) {
                            const float sc = v.I->scale;
                            const float dist = glm::distance(eye, glm::clamp(eye, d.lo, d.hi));
                            if (LP.error_only) {
                                const float px = lod_scale / std::max(dist, 0.5f);
                                for (int k = 0; k < P.levels; ++k) if (g.lod_error[k] * sc * px < LP.lod_px) d.lod = k;
                            } else if (L.rock_limit > 0.f && eng.plot_fades_ready_) {
                                const auto blend = P.thresholds.blend(g.lod_error, P.levels, g.mesh.index_count,
                                    diag0, sc, dist, lod_scale, half_h, LP.lod_px, LP.quality);
                                d.lod = blend.coarse;
                                d.fine_lod = blend.fine;
                                d.coarse_share = blend.coarse_share;
                            } else {
                                float err[kMeshLods];
                                for (int k = 0; k < P.levels; ++k) err[k] = g.lod_error[k] * sc;
                                d.lod = pick_mesh_lod(err, g.lod_count, P.levels, g.mesh.index_count, diag0 * sc, dist, lod_scale, half_h, LP.lod_px, LP.quality);
                            }
                        }
                        d.xf = inst_matrix(*v.I);
                        O.draw.push_back(d);
                    }
                }
            }
        }
    O.st_drawn += O.draw.size();
    O.vis_us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    if (++O.vis_frames >= 120) {
        if (kLog) {
            size_t cells = 0, inst = 0;
            for (const ObjectsState::Layer& L : O.layers) { cells += L.field.cells().size(); inst += L.field.instances(); }
            const double f = 1.0 / double(O.vis_frames);
            log::infof("[objects] loaded: %zu cells, %zu objects (%.1f MB); a frame: %.0f of %.0f cells in view, %.0f runs walked, %.0f objects, %.0f parts sent to the GPU cull; picking them %.0f us; %zu ray-traced parts, %zu solid boxes near",
                       cells, inst, double(inst * sizeof(objf::Inst)) / 1048576.0, double(O.st_cells_in) * f, double(O.st_cells) * f, double(O.st_runs) * f,
                       double(O.st_inst) * f, double(O.st_drawn) * f, O.vis_us * f, O.near_rt.size(), eng.obj_cols_.size());
        }
        O.vis_us = 0.0; O.vis_frames = 0;
        O.st_cells = O.st_cells_in = O.st_runs = O.st_inst = O.st_drawn = 0;
    }
    return O.draw;
}

void PropsSys::objects_destroy() {
    if (!eng.objects_) return;
    for (ObjectsState::Layer& L : eng.objects_->layers) if (L.job.valid()) L.job.wait();
    for (ObjectsState::Kind& K : eng.objects_->kinds) eng.sys<PackagesSys>().destroy_mesh_parts(K.parts);
    delete eng.objects_;
    eng.objects_ = nullptr;
    eng.obj_cols_.clear();
}

}  // namespace vibe
