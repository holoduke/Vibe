// THE MILITARY CARGO SHIP (2026-12-25; the owner: "the boat approaching the big harbor is super ugly low polygon. make a super
// high detailed realistic cargo ship. its military ... with exterior and interior. everything."). The rules: engine/cargo_ship.h;
// the model: tools/harbor/make_cargo_ship.py (assets/boats/cargo_ship.mesh, .col); her paint: shaders/naval_finish.glsl.
//   cargo_ship_step     the fixed step (game_loop.cpp): her clock and place, the body that shots, crates and boats meet
//   cargo_ship_boxes    what the player walks on (props.cpp: among the standing things, so that he climbs her stairs)
//   cargo_ship_carry    who stands on her goes with her
//   cargo_ship_stream   the model's coming and going, in two banks by the eye's distance
//   cargo_ship_after    the pose drawn, the water she throws, the funnel
//   cargo_ship_lamps    her rooms' lamps by day too, the deck's at night (lights.cpp)
// The harbour's clock for pictures: VIBE_TEST_ANIM_TIME (150 at the jetty, 280 swinging in the basin, 385 in the heads going out, 560 far out turning, 60 coming in), VIBE_TEST_ANIM_FROM.
#include "engine/vk_engine/internal.h"
#include "engine/resource.h"
#include "engine/vk_engine/systems/water.h"
#include "cargo_ship_city.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/state/cargo_ship.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/lights.h"
#include "engine/globe.h"
#include "engine/gpu_particles.h"
#include "engine/log.h"
#include "engine/platform_carry.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/speedboat.h"
#include "game/level.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <chrono>
#include <cstdlib>

namespace vibe {
float water_level_off(float x, float z);

namespace {
using namespace cargo_ship;
constexpr glm::vec3 kPlace = speedboat::kPlace;
constexpr float kDrawn = kBank[0].in, kNear = 170.0f;
struct Mat { const char* name; int tex; glm::vec3 tint; glm::vec3 glow; float tile; bool day; };
constexpr int kNaval = 80;      // (vk_engine.h kTexShip)
const Mat kMats[] = {      // tex >= 80: her own pictures; -1 flat, -2 brushed, -4 polished steel, -3 glass, -8 mirror, -73 painted steel, -74 plastic, -75 cloth, -77 timber, -79 upholstery
    { "haze", kNaval + 0, { 1.28f, 1.31f, 1.31f }, {}, 5.0f, false },     { "foul", kNaval + 3, { 0.62f, 0.50f, 0.48f }, {}, 3.0f, false },
    { "nonskid", kNaval + 2, { 0.74f, 0.78f, 0.80f }, {}, 2.4f, false },  { "dark", kNaval + 2, { 0.50f, 0.52f, 0.54f }, {}, 2.0f, false },
    { "lining", kNaval + 4, { 0.76f, 0.77f, 0.75f }, {}, 1.6f, false },   { "lino", kNaval + 5, { 0.80f, 0.86f, 0.90f }, {}, 1.5f, false },
    { "sheet", kNaval + 6, { 1.0f, 1.0f, 1.0f }, {}, 1.0f, false },       { "screen", kNaval + 6, { 1.25f, 1.25f, 1.25f }, { 0.004f, 0.006f, 0.007f }, 1.0f, true },
    { "screen2", kNaval + 6, { 0.30f, 0.30f, 0.30f }, { 0.002f, 0.003f, 0.004f }, 1.0f, true },      // (a chart on a screen: dimmed)
    { "canvas", kNaval + 7, { 0.62f, 0.66f, 0.50f }, {}, 1.4f, false },
    { "haze2", -73, { 0.225f, 0.245f, 0.255f }, {}, 1, false },  { "boot", -1, { 0.016f, 0.017f, 0.019f }, {}, 1, false },
    { "white", -73, { 0.60f, 0.61f, 0.59f }, {}, 1, false },     { "whitebox", -73, { 0.58f, 0.58f, 0.55f }, {}, 1, false }, { "ivory", -1, { 0.70f, 0.69f, 0.63f }, {}, 1, false },
    { "shade", -1, { 0.055f, 0.062f, 0.068f }, {}, 1, false },   { "grey", -73, { 0.13f, 0.14f, 0.15f }, {}, 1, false },     { "dark2", -73, { 0.032f, 0.034f, 0.037f }, {}, 1, false },
    { "black", -1, { 0.014f, 0.015f, 0.017f }, {}, 1, false },   { "iron", -73, { 0.040f, 0.042f, 0.045f }, {}, 1, false },  { "steel", -2, { 0.50f, 0.52f, 0.54f }, {}, 1, false },
    { "chain", -73, { 0.075f, 0.072f, 0.068f }, {}, 1, false },  { "wire", -73, { 0.055f, 0.055f, 0.055f }, {}, 1, false },  { "cable", -74, { 0.10f, 0.11f, 0.13f }, {}, 1, false },
    { "brass", -2, { 0.62f, 0.44f, 0.17f }, {}, 1, false },      { "yellow", -73, { 0.62f, 0.38f, 0.030f }, {}, 1, false },  { "buff", -73, { 0.50f, 0.34f, 0.10f }, {}, 1, false },
    { "red", -73, { 0.42f, 0.035f, 0.022f }, {}, 1, false },     { "sigred", -1, { 0.46f, 0.028f, 0.020f }, {}, 1, false },  { "orange", -74, { 0.75f, 0.19f, 0.025f }, {}, 1, false },
    { "navy", -1, { 0.020f, 0.040f, 0.095f }, {}, 1, false },    { "green", -73, { 0.03f, 0.15f, 0.08f }, {}, 1, false },
    { "olive", -73, { 0.082f, 0.094f, 0.043f }, {}, 1, false },  { "olive2", -73, { 0.105f, 0.110f, 0.058f }, {}, 1, false }, { "sand", -73, { 0.36f, 0.28f, 0.17f }, {}, 1, false },
    { "rubber", -74, { 0.020f, 0.021f, 0.022f }, {}, 1, false }, { "rope", -75, { 0.36f, 0.31f, 0.21f }, {}, 1, false },     { "net", -75, { 0.060f, 0.070f, 0.035f }, {}, 1, false },
    { "timber", -77, { 0.40f, 0.28f, 0.16f }, {}, 1, false },    { "timber2", -77, { 0.26f, 0.145f, 0.070f }, {}, 1, false }, { "corkboard", -75, { 0.36f, 0.23f, 0.12f }, {}, 1, false },
    { "desk", -74, { 0.155f, 0.185f, 0.190f }, {}, 1, false },   { "desk2", -74, { 0.060f, 0.070f, 0.076f }, {}, 1, false }, { "cabinet", -73, { 0.34f, 0.40f, 0.36f }, {}, 1, false },
    { "leaf", -74, { 0.36f, 0.41f, 0.40f }, {}, 1, false },      { "laminate", -74, { 0.42f, 0.35f, 0.25f }, {}, 1, false }, { "panel", -74, { 0.62f, 0.62f, 0.59f }, {}, 1, false },
    { "seat", -79, { 0.045f, 0.065f, 0.115f }, {}, 1, false },   { "mattress", -75, { 0.55f, 0.54f, 0.50f }, {}, 1, false }, { "blanket", -75, { 0.10f, 0.115f, 0.090f }, {}, 1, false },
    { "curtain", -75, { 0.045f, 0.065f, 0.095f }, {}, 1, false },
    { "ensign", -75, { 0.10f, 0.17f, 0.30f }, {}, 1, false },    { "flagr", -75, { 0.55f, 0.04f, 0.03f }, {}, 1, false },    { "flagb", -75, { 0.03f, 0.10f, 0.32f }, {}, 1, false },
    { "flagw", -75, { 0.70f, 0.70f, 0.66f }, {}, 1, false },     { "flagy", -75, { 0.70f, 0.48f, 0.05f }, {}, 1, false },
    { "glass", -3, { 0.050f, 0.075f, 0.080f }, {}, 1, false },   { "window", -6, { 0.012f, 0.018f, 0.022f }, {}, 1, false }, { "mirror", -8, { 0.92f, 0.92f, 0.92f }, {}, 1, false },
    { "winlit", -6, { 0.10f, 0.085f, 0.055f }, { 1.1f, 0.78f, 0.42f }, 1, false },
    { "light0", -1, { 0.72f, 0.72f, 0.68f }, {}, 1, false },     { "amber", -1, { 0.75f, 0.28f, 0.02f }, {}, 1, false },
    { "light", -1, { 0.85f, 0.84f, 0.78f }, { 3.2f, 2.7f, 1.9f }, 1, false },    { "tubeout", -1, { 0.85f, 0.83f, 0.76f }, { 2.6f, 2.1f, 1.4f }, 1, false },
    { "tube", -1, { 0.90f, 0.90f, 0.86f }, { 1.55f, 1.50f, 1.36f }, 1, true },   { "tubedim", -1, { 0.50f, 0.48f, 0.42f }, { 0.55f, 0.48f, 0.36f }, 1, true },
    { "navred", -1, { 0.60f, 0.03f, 0.02f }, { 4.5f, 0.16f, 0.08f }, 1, false }, { "navgreen", -1, { 0.03f, 0.50f, 0.20f }, { 0.18f, 4.0f, 1.1f }, 1, false },
    { "navwhite", -1, { 0.85f, 0.84f, 0.80f }, { 4.2f, 3.9f, 3.3f }, 1, false },
};
glm::mat4 between(const glm::mat4& a, const glm::mat4& b, float t) {
    glm::mat4 m = glm::mat4_cast(glm::slerp(glm::quat_cast(a), glm::quat_cast(b), t));
    m[3] = glm::vec4(glm::mix(glm::vec3(a[3]), glm::vec3(b[3]), t), 1.0f);
    return m;
}
} // namespace

void CargoShipCity::cargo_ship_destroy() {
    if (!eng.cargo_ship_) return;
    CargoShipState& S = *eng.cargo_ship_;
    if (eng.physics_ && S.id) eng.physics_->remove_body(S.id);
    std::vector<CastleMeshGpu> all;
    for (auto& B : S.banks) {
        if (B.loading.valid()) B.loading.wait();
        for (auto& p : B.parts) all.push_back(p.g);
    }
    eng.sys<PackagesSys>().destroy_mesh_parts(all);
    delete eng.cargo_ship_; eng.cargo_ship_ = nullptr;
}

// STREAMED (2026-12-25, the owner: "make sure all new objects are part of the streaming system"): each bank is read by a worker when
// the eye comes within its reach, made into parts 2 ms a frame, and given back when the eye has left (cargo_ship.h kBank).
void CargoShipCity::cargo_ship_stream(float away) {
    for (int bank = 0; bank < 2; ++bank) {
        CargoShipState::Bank& B = eng.cargo_ship_->banks[bank];
        if (B.missing) continue;
        const bool have = B.made || B.loading.valid() || !B.got.groups.empty();
        const bool want = bank_wanted(bank, have, away);
        const bool read = B.loading.valid() && B.loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
        if (!want) {
            if (read) B.loading.get();                       // (still being read: let go of once it is there)
            if (B.parts.empty() && B.got.groups.empty()) { B.made = false; continue; }
            std::vector<CastleMeshGpu> gone;
            for (auto& p : B.parts) gone.push_back(p.g);
            const size_t n = gone.size();
            eng.sys<PackagesSys>().destroy_mesh_parts(gone);                        // (freed once the frames that may still use them are done)
            B.parts.clear(); B.got = {}; B.next = 0; B.made = false;
            log::infof("[ship] %s given back at %.0f m: %zu parts", bank ? "the fine things" : "the ship", double(away), n);
            continue;
        }
        if (B.made) continue;
        if (B.got.groups.empty()) {
            if (!B.loading.valid()) {
                B.loading = std::async(std::launch::async, [bank] {
                    CargoShipState::Read r;
                    for (auto& g : game::load_mesh_groups("assets/boats/cargo_ship.mesh")) {
                        if (bank_of(show_of(g.name)) != bank) continue;
                        r.lods.push_back(build_mesh_lods_cached(reinterpret_cast<const Vertex*>(g.mesh.verts.data()), g.mesh.verts.size(), g.mesh.idx.data(), g.mesh.idx.size()));
                        r.groups.push_back(std::move(g));
                    }
                    return r;
                });
                continue;
            }
            if (!read) continue;
            B.got = B.loading.get(); B.next = 0;
            if (B.got.groups.empty()) { B.missing = true; log::warnf("[ship] assets/boats/cargo_ship.mesh is missing"); continue; }
        }
        cargo_ship_make(bank);
    }
}

void CargoShipCity::cargo_ship_make(int bank) {
    CargoShipState::Bank& B = eng.cargo_ship_->banks[bank];
    static_assert(kNaval == kTexShip);
    const auto t0 = std::chrono::steady_clock::now();
    for (; B.next < B.got.groups.size(); ++B.next) {
        if (std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count() > 2.0f) return;
        auto& grp = B.got.groups[B.next];
        const size_t dot = grp.name.find('.');
        if (dot == std::string::npos || grp.mesh.verts.empty()) continue;
        const std::string set = grp.name.substr(0, dot), mat = grp.name.substr(dot + 1);
        game::LevelMesh& m = grp.mesh;
        m.tex_albedo = -1; m.tex_normal = -1; m.relief = 0.0f; m.clean = true; m.tint = glm::vec3(0.5f);
        bool known = false;
        for (const Mat& k : kMats) if (mat == k.name) {
            known = true;
            m.tex_albedo = k.tex; m.tint = k.tint; m.uv_scale = 1.0f / k.tile;
            if (k.tex >= kNaval) m.tex_normal = k.tex;
            if (k.glow != glm::vec3(0.0f)) { m.emissive = k.glow; m.full_emissive = true; m.lit_by_day = k.day; }
        }
        if (!known) log::warnf("[ship] no such material: %s", mat.c_str());
        m.fallback = m.tex_albedo >= kNaval ? m.tint * 0.2f : m.tint;
        if (const float show = show_of(grp.name); show > 0.0f) m.show_m = show;      // (d<metres>_<name>: drawn within that)
        m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
        for (const auto& v : m.verts) { m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p); }
        stash_mesh_lods(reinterpret_cast<const Vertex*>(m.verts.data()), m.verts.size(), m.idx.data(), m.idx.size(), std::move(B.got.lods[B.next]));
        std::vector<CastleMeshGpu> one{ eng.sys<PackagesSys>().make_mesh_part(m) };
        eng.sys<PackagesSys>().build_mesh_part_blas(one);
        one[0].articulated = one[0].afloat = true;
        CargoShipState::Part p; p.g = one[0]; p.lmin = m.bmin; p.lmax = m.bmax;
        p.lantern = m.full_emissive && !m.lit_by_day; p.glow = m.emissive;
        p.rig = set == "ramp" ? CargoShipState::Part::Ramp : set == "scan1" ? CargoShipState::Part::Scan1 : set == "scan2" ? CargoShipState::Part::Scan2 : CargoShipState::Part::Hull;
        B.parts.push_back(std::move(p));
    }
    B.made = true; B.got = {};
    log::infof("[ship] %s: %zu parts", bank ? "the fine things" : "the ship", B.parts.size());
}

void CargoShipCity::cargo_ship_step(float dt) {
    if (res::no_level()) return;      // (she calls at the city's quay)
    if (!eng.cargo_ship_) eng.cargo_ship_ = new CargoShipState();
    CargoShipState& S = *eng.cargo_ship_;
    if (!S.read) { S.read = true; if (!read("assets/boats/cargo_ship.col", S.body)) log::warnf("[ship] assets/boats/cargo_ship.col is missing"); }
    // her clock: the harbour's, in even steps - that one moves once a frame, and a walker on her deck would shake against it
    if (S.seen != eng.anim_time_) S.clock += dt;
    S.seen = eng.anim_time_;
    float d = eng.anim_time_ - S.clock; d -= 3600.0f * std::round(d / 3600.0f);
    S.clock += !S.set || std::abs(d) > 0.4f ? d : d * 0.03f;
    const glm::vec3 berth = kPlace + kBerth;
    const float sea = eng.rt_.water_level + water_level_off(berth.x, berth.z);
    S.prev = S.now; S.ramp_prev = S.ramp;
    S.pose = pose(S.clock, sea - kPlace.y);
    S.now = matrix(S.pose, kPlace);
    S.ramp = ramp_angle(ramp_down(S.clock), S.now[3].y + kHinge.y - (kPlace.y + kJettyTop));
    if (!S.set || glm::distance(glm::vec3(S.now[3]), glm::vec3(S.prev[3])) > 3.0f) { S.prev = S.now; S.ramp_prev = S.ramp; S.set = true; }
    const glm::vec3 to = glm::abs(glm::vec3(glm::inverse(S.now) * glm::vec4(eng.player_.position, 1.0f))) - glm::vec3(kHalfLength, 0.0f, kHalfBeam);
    const float away = std::max(std::max(to.x, to.z), 0.0f);
    const bool here = globe::current().home && eng.rt_.water_enabled;
    S.near_by = here && away < kNear && !S.body.boxes.empty();
    if (!eng.physics_) return;
    if (!S.near_by) { if (S.id && (!here || away > kNear + 60.0f)) { eng.physics_->remove_body(S.id); S.id = 0; S.handle = 0; } }
    else if (!S.id) {
        std::vector<PhysicsWorld::StaticBox> b;
        for (const Box& q : S.body.boxes) {
            const glm::vec3 h = 0.5f * (q.hi - q.lo);
            if (std::min(h.x, std::min(h.y, h.z)) > 0.02f) b.push_back({ 0.5f * (q.lo + q.hi), h });
        }
        S.id = eng.physics_->add_debris_compound(b.data(), b.size(), glm::vec3(S.now[3]), glm::normalize(glm::quat_cast(S.now)), 4.2e6f, {}, {});
        S.handle = S.id ? eng.physics_->handle_of(S.id) : 0;
    }
    if (S.id) {
        eng.physics_->set_body_pose_h(S.handle, glm::vec3(S.now[3]), glm::normalize(glm::quat_cast(S.now)), true);
        eng.physics_->set_body_motion_h(S.handle, glm::vec3(S.pose.vel.x, 0.0f, S.pose.vel.y), glm::vec3(0.0f, -S.pose.turn, 0.0f));
    }
}

void CargoShipCity::cargo_ship_boxes(std::vector<collision::AABB>& out) const {
    if (!eng.cargo_ship_ || !eng.cargo_ship_->near_by) return;
    const CargoShipState& S = *eng.cargo_ship_;
    const Turned turned(S.now);
    if (turned.any()) return;      // (cargo_ship_walk)
    const glm::vec3 p = eng.player_.position;
    const float lift = tilt_lift(S.now, p);
    auto put = [&](const Box& b) {
        const collision::AABB w = world_box(S.now, b, lift);
        if (w.max.x > p.x - 5.0f && w.min.x < p.x + 5.0f && w.max.z > p.z - 5.0f && w.min.z < p.z + 5.0f && w.max.y > p.y - 9.0f && w.min.y < p.y + 6.0f) out.push_back(w);
    };
    for (const Box& b : S.body.boxes) put(b);
    static std::vector<Box> r; r.clear();
    ramp_boxes(S.ramp, r);
    for (const Box& b : r) put(b);
}

bool CargoShipCity::cargo_ship_walk(game::Player& pl, const game::PlayerInput& in, const std::vector<collision::AABB>& others, float dt) const {
    if (!eng.cargo_ship_ || !eng.cargo_ship_->near_by) return false;
    const CargoShipState& S = *eng.cargo_ship_;
    const Turned T(S.now);
    const glm::vec3 l(glm::inverse(S.now) * glm::vec4(pl.position, 1.0f));
    if (!T.any() || std::abs(l.x) > kHalfLength + 3.0f || std::abs(l.z) > kHalfBeam + 3.0f || l.y > 40.0f) return false;
    static std::vector<collision::AABB> all; static std::vector<Box> r; all.clear(); r.clear();
    const float lift = tilt_lift(S.now, pl.position);
    const glm::vec3 p = T.point(pl.position);
    auto near_by = [&](const collision::AABB& w) { return w.max.x > p.x - 5.0f && w.min.x < p.x + 5.0f && w.max.z > p.z - 5.0f && w.min.z < p.z + 5.0f && w.max.y > p.y - 9.0f && w.min.y < p.y + 6.0f; };
    for (const Box& b : S.body.boxes) if (const auto w = world_box(S.now, b, lift); near_by(w)) all.push_back(w);
    ramp_boxes(S.ramp, r);
    for (const Box& b : r) if (const auto w = world_box(S.now, b, lift); near_by(w)) all.push_back(w);
    for (const auto& b : others)
        if (b.max.x > pl.position.x - 4.0f && b.min.x < pl.position.x + 4.0f && b.max.z > pl.position.z - 4.0f && b.min.z < pl.position.z + 4.0f) all.push_back(T.box(b, pl.position, 4.0f));
    const auto turn = [&](float to) {
        const auto flat = [&](glm::vec2& d) { const glm::vec3 v = T.dir({ d.x, 0.0f, d.y }, to); d = { v.x, v.z }; };
        pl.position = T.point(pl.position, to); pl.velocity = T.dir(pl.velocity, to); pl.yaw += to * T.by;
        pl.vault.from = T.point(pl.vault.from, to); flat(pl.vault.dir);
        for (glm::vec3* q : { &pl.swim_out.from, &pl.swim_out.to, &pl.swim_out.edge }) *q = T.point(*q, to);
        flat(pl.swim_out.dir);
    };
    game::PlayerInput at = in; at.around = nullptr;      // (what it knows of the way ahead is in the world's frame)
    turn(1.0f); game::update_player(pl, at, all, dt, all.size()); turn(-1.0f);
    return true;
}

void CargoShipCity::cargo_ship_carry() {
    if (!eng.cargo_ship_) return;
    CargoShipState& S = *eng.cargo_ship_;
    platform::Pending& P = platform::pending();
    bool on = false;
    if (S.near_by && !P.carry.on && eng.player_.on_ground && !eng.fly_mode_) {
        const glm::vec3 feet = eng.player_.position + glm::vec3(0.0f, eng.player_.shape().min.y, 0.0f);
        const float lift = tilt_lift(S.prev, feet);
        const glm::vec3 at = Turned(S.prev).point(feet);
        auto under = [&](const Box& b) {
            const collision::AABB w = world_box(S.prev, b, lift);
            return at.x > w.min.x - 0.28f && at.x < w.max.x + 0.28f && at.z > w.min.z - 0.28f && at.z < w.max.z + 0.28f && feet.y > w.max.y - 0.12f && feet.y < w.max.y + 0.12f;
        };
        for (const Box& b : S.body.boxes) if (under(b)) { on = true; break; }
        if (!on) { static std::vector<Box> r; r.clear(); ramp_boxes(S.ramp_prev, r); for (const Box& b : r) if (under(b)) { on = true; break; } }
        if (on) { P.carry = platform::carry(S.prev, S.now, feet); P.carry.move = deck_move(S.prev, S.now, feet); }
    }
    const glm::vec2 from(eng.player_.position.x - S.now[3].x, eng.player_.position.z - S.now[3].z);      // (her speed where he stands: she turns under him)
    const glm::vec3 deck(S.pose.vel.x - S.pose.turn * from.y, 0.0f, S.pose.vel.y + S.pose.turn * from.x);
    if (on) { P.got_on = !S.riding; P.vel = deck; }
    else if (S.riding && !P.carry.on) { P.got_off = true; P.vel = deck; }
    S.riding = on;
}

// Where she is for whoever keeps clear of her or sounds her horn: amidships at the waterline (world), and the way she makes ahead.
glm::vec4 CargoShipCity::cargo_ship_at() const {
    if (!eng.cargo_ship_ || !eng.cargo_ship_->set) return glm::vec4(kPlace + kBerth, 0.0f);
    return glm::vec4(glm::vec3(eng.cargo_ship_->now[3]), eng.cargo_ship_->pose.speed);
}

void CargoShipCity::cargo_ship_after(float dt) {
    if (!eng.cargo_ship_ || !eng.cargo_ship_->set) return;
    CargoShipState& S = *eng.cargo_ship_;
    const glm::vec3 eye = eng.player_.eye_position();
    const float d = glm::distance(eye, glm::vec3(S.now[3]));
    cargo_ship_stream(globe::current().home ? d : 1e9f);
    S.wake = globe::current().home && d < 5000.0f ? wake::make(S.clock, { kPlace.x, kPlace.z }) : wake::Wake{};
    if (!globe::current().home) return;
    const float a = glm::clamp(eng.physics_accumulator_ / (1.0f / 120.0f), 0.0f, 1.0f);
    S.drawn = between(S.prev, S.now, a);
    const float ramp = glm::mix(S.ramp_prev, S.ramp, a);
    const float night = eng.env_ && eng.env_->night >= 0.0f ? eng.env_->night : 1.0f - glm::smoothstep(4.0f, 16.0f, eng.rt_.sun_pitch_deg);
    if (d < kDrawn + 200.0f) for (auto& B : S.banks) for (auto& p : B.parts) {
        if (p.lantern) p.g.emissive = night > 0.01f ? glm::vec4(p.glow * night, 1.0f) : glm::vec4(0.0f);
        glm::mat4 M = S.drawn;
        if (p.rig == CargoShipState::Part::Ramp) M = glm::rotate(glm::translate(M, kHinge), ramp, glm::vec3(1, 0, 0));
        if (p.rig == CargoShipState::Part::Scan1) M = glm::rotate(glm::translate(M, S.body.scan[0]), -S.clock * 6.2831853f * 0.40f, glm::vec3(0, 1, 0));      // (24 and 45 turns a minute: whole numbers in the clock's hour)
        if (p.rig == CargoShipState::Part::Scan2) M = glm::rotate(glm::translate(M, S.body.scan[1]), -S.clock * 6.2831853f * 0.75f, glm::vec3(0, 1, 0));
        const bool jumped = !p.drawn || glm::distance(glm::vec3(p.g.xf[3]), glm::vec3(M[3])) > 6.0f;
        p.g.xf_prev = jumped ? M : p.g.xf;
        p.g.xf = M; p.drawn = true;
        const glm::vec3 c = 0.5f * (p.lmin + p.lmax), h = 0.5f * (p.lmax - p.lmin), w(M * glm::vec4(c, 1.0f));
        const glm::vec3 r = glm::abs(glm::vec3(M[0])) * h.x + glm::abs(glm::vec3(M[1])) * h.y + glm::abs(glm::vec3(M[2])) * h.z;
        p.g.bmin = w - r; p.g.bmax = w + r;
    }
    if (dt <= 0.0f || d > 700.0f || !gpup::on()) return;
    // ---- THE WATER SHE THROWS: a low roll of white at the end that goes ahead, the propellers' boil at the stern, rings on the solver's sea
    const glm::vec3 V(S.pose.vel.x, 0.0f, S.pose.vel.y), F(S.ahead().x, 0.0f, S.ahead().y), side(-F.z, 0.0f, F.x);
    const float v = std::abs(S.pose.speed), k = std::clamp(v / 5.0f, 0.0f, 1.0f), sea = S.now[3].y, fine_k = d < 260.0f ? 1.0f : 0.45f;
    auto world = [&](glm::vec3 p) { return glm::vec3(S.drawn * glm::vec4(p, 1.0f)); };
    static uint32_t seed = 11; auto rnd = [] { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return float(seed >> 8) / 16777216.0f; };
    auto burst = [&](uint32_t n, glm::vec3 at, glm::vec3 jit, glm::vec3 vel, float spread, float size, float life, float dense) {
        if (!n) return;
        gpup::Burst b; b.kind = gpup::Spray; b.count = n; b.pos = at; b.pos_jit = jit; b.vel = vel; b.vel_jit = spread; b.size = size; b.size_jit = 0.6f;
        b.life = life; b.life_jit = 0.35f; b.color = glm::vec3(0.86f, 0.92f, 0.95f); b.opacity = dense; b.floor_y = sea - 0.05f; gpup::emit(b);
    };
    if (v > 0.5f) {
        const bool ahead = S.pose.speed > 0.0f;                                    // (astern only as she draws off the jetty)
        const uint32_t n = gpup::take_rate(S.bow, fine_k * 3200.0f * k * k, dt);
        const float big = 1.0f + std::min(d, 300.0f) / 110.0f;                     // (from afar fewer and larger: the solver's foam reaches 50 m round the eye)
        for (float s : { -1.0f, 1.0f }) {
            const float u = rnd();
            const glm::vec3 at = ahead ? world({ 43.2f - 8.0f * u, 0.15f, s * (0.3f + 3.6f * u) }) : world({ -47.8f, 0.10f, s * 6.8f * u });
            burst(n / 2, at, { 0.9f, 0.05f, 0.35f }, V * 0.55f + side * (s * (0.7f + 1.0f * k)) + glm::vec3(0.0f, 0.5f + 1.1f * k, 0.0f), 0.55f, 0.026f * big, 0.9f, 0.8f);
        }
        if (d < 420.0f) {
            burst(gpup::take_rate(S.wash, fine_k * 900.0f * k, dt), world({ -45.0f, 0.05f, (rnd() - 0.5f) * 9.0f }), { 1.6f, 0.05f, 1.2f }, V * 0.2f + F * (ahead ? -1.0f : 1.0f) + glm::vec3(0.0f, 0.65f, 0.0f), 0.75f, 0.028f * big, 0.8f, 0.7f);
            S.ring += dt * (1.0f + v);
            while (S.ring > 1.1f) {
                S.ring -= 1.1f;
                const float s = rnd() < 0.5f ? -1.0f : 1.0f; const glm::vec3 p = world(rnd() < 0.5f ? glm::vec3(ahead ? 41.0f : -48.5f, 0.0f, s * (ahead ? 2.2f : 7.0f)) : glm::vec3(ahead ? -49.5f : 40.0f, 0.0f, s * 4.5f));
                eng.sys<WaterSys>().add_water_ripple(p.x, p.z, 0.05f + 0.05f * k);
            }
        }
    }
    // her thrusters while she swings: white water driven out of the tunnel at the bow and past the rudders at the stern
    if (const float t = std::clamp(std::abs(S.pose.turn) / 0.030f, 0.0f, 1.0f); t > 0.12f && v < 3.0f && d < 420.0f) for (int e = 0; e < 2; ++e) {
        const float s = (S.pose.turn > 0.0f) == (e == 0) ? -1.0f : 1.0f, big = 1.0f + d / 110.0f, u = rnd();      // (to starboard: the bow's jet goes to port)
        const uint32_t n = gpup::take_rate(S.thrust[e], fine_k * 900.0f * t, dt);
        burst(n, world(e == 0 ? glm::vec3(33.0f + 9.0f * u, 0.08f, s * (4.0f + 7.0f * rnd())) : glm::vec3(-47.0f + 9.0f * u, 0.08f, s * (8.0f + 7.0f * rnd()))), { 2.4f, 0.05f, 2.4f }, V * 0.3f + side * (s * (1.2f + 1.6f * t)) + glm::vec3(0.0f, 0.7f, 0.0f), 0.8f, 0.022f * big, 0.9f, 0.5f);
        if (rnd() < 3.0f * dt) { const glm::vec3 p = world({ e == 0 ? 38.0f : -45.0f, 0.0f, s * (6.0f + 5.0f * rnd()) }); eng.sys<WaterSys>().add_water_ripple(p.x, p.z, 0.08f * t); }
    }
    // the engines' exhaust: thin at rest, a little more under way
    if (const uint32_t n = gpup::take_rate(S.smoke, 5.0f + 11.0f * k, dt)) {
        gpup::Burst b; b.kind = gpup::Smoke; b.count = n; b.pos = world({ -33.7f, 19.4f, rnd() < 0.5f ? -0.5f : 0.5f }); b.pos_jit = glm::vec3(0.12f);
        b.vel = V * 0.7f + glm::vec3(0.0f, 2.2f + k, 0.0f); b.vel_jit = 0.35f; b.size = 0.42f; b.size_jit = 0.4f; b.life = 3.2f; b.life_jit = 0.4f; b.color = glm::vec3(0.20f, 0.20f, 0.21f); b.opacity = 0.10f + 0.10f * k; gpup::emit(b);
    }
}

void CargoShipCity::cargo_ship_parts(std::vector<const CastleMeshGpu*>& out) const {
    if (!eng.cargo_ship_ || !globe::current().home) return;
    const glm::vec3 eye = eng.player_.eye_position();
    if (glm::distance(glm::vec3(eng.cargo_ship_->drawn[3]), eye) > kDrawn) return;
    for (const auto& B : eng.cargo_ship_->banks) for (const auto& p : B.parts) if (p.drawn) out.push_back(&p.g);
}

void CargoShipCity::cargo_ship_lamps(glm::vec3 eye, float night) const {
    if (!eng.cargo_ship_ || !eng.cargo_ship_->banks[0].made || !globe::current().home) return;
    const glm::mat4& M = eng.cargo_ship_->drawn;
    if (glm::distance(eye, glm::vec3(M[3])) > 700.0f) return;
    for (const Lamp& l : eng.cargo_ship_->body.lamps) {
        if (!l.room && night <= 0.02f) continue;
        const glm::vec3 p(M * glm::vec4(l.at, 1.0f));
        const float d = glm::distance(p, eye);
        if (d > (l.room ? 95.0f : 700.0f)) continue;
        LightIn L;
        L.pos = p; L.reach = l.reach; L.size = 0.10f; L.falloff = l.room ? -2.5f : l.cone > 0.0f && l.reach > 12.0f ? -7.0f : -0.8f;
        L.col = l.col * l.power * (l.room ? 0.42f : night) * (l.room ? 1.0f - glm::smoothstep(70.0f, 95.0f, d) : 1.0f);
        if (l.cone > 0.0f) { L.dir = glm::normalize(glm::vec3(M * glm::vec4(l.dir, 0.0f))); L.cos_outer = std::cos(glm::radians(l.cone)); L.cos_inner = std::cos(glm::radians(l.cone * 0.55f)); }
        else if (l.room) { L.dir = glm::vec3(0.0f, -1.0f, 0.0f); L.cos_outer = -0.25f; L.cos_inner = 0.1f; L.pos.y -= 0.25f; }      // (a tube under a ceiling: most of it goes down)
        light_list_add(L);
    }
}

} // namespace vibe
