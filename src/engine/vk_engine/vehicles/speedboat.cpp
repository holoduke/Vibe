// THE SPEEDBOATS (2026-12-22; the owner: "add a few speedboats that we can use"): six runabouts, three at Port Shoreside's
// middle pontoon, two at Gannet Rock's piers, one at the river jetty. E boards the nearest and gets out again; W / S the throttle, A / D the wheel, the middle mouse button or
// the camera key the view (behind, at the wheel). What is where:
//   boat_use        E: aboard, or ashore on whatever stands beside it (a pontoon, a beach), or into the water
//   boat_tick       the controls and the view, before the simulation; the model's loading
//   boat_physics    the fixed step (game_loop.cpp): engine/speedboat.h over the live water
//   boat_after      after the simulation: the pose drawn, the camera, the spray, the sound
//   boat_seat       the driver's body in the seat (player_body.cpp; another player's: jeep.cpp jeep_seat_of)
//   boat_net_*      a boat goes over the wire as an aircraft does (net::PlaneState, numbers from net::kBoatFirst)
// Hooks: VIBE_TEST_BOAT=<frame>[,<boat>[,<throttle>[,<steer>[,<camera>]]]] sits in a boat and drives it; VIBE_LOG_BOAT=1.
#include "engine/vk_engine/internal.h"
#include "engine/resource.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/yachts.h"
#include "engine/vk_engine/systems/speedboats.h"
#include "engine/vk_engine/systems/film.h"
#include "engine/vk_engine/state/speedboat.h"
#include "engine/speedboat_wake.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/hud_mode.h"
#include "anim/seat_extras.h"
#include "engine/net/net.h"
#include "engine/globe.h"
#include "engine/highway.h"
#include "engine/gpu_particles.h"
#include "engine/vk_engine/state/cargo_ship.h"
#include "engine/log.h"
#include "engine/world_sound.h"
#include "engine/window.h"
#include "game/collision.h"
#include "game/level.h"
#include <imgui.h>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cstdlib>
#include <filesystem>

namespace vibe {
namespace {
using namespace speedboat;
struct Paint { glm::vec3 hull, accent, cowl, seat, seat2; };      // (seat: the cushions, seat2: their wings, the bolsters, the dash's knee pads)
const Paint kPaint[kCount] = {
    { { 0.030f, 0.085f, 0.20f }, { 0.72f, 0.13f, 0.045f }, { 0.045f, 0.050f, 0.058f }, { 0.74f, 0.71f, 0.65f }, { 0.36f, 0.085f, 0.045f } },
    { { 0.52f, 0.045f, 0.030f }, { 0.90f, 0.88f, 0.82f },  { 0.80f, 0.80f, 0.78f },    { 0.76f, 0.74f, 0.70f }, { 0.090f, 0.092f, 0.10f } },
    { { 0.030f, 0.23f, 0.21f },  { 0.95f, 0.52f, 0.06f },  { 0.050f, 0.055f, 0.060f }, { 0.78f, 0.74f, 0.66f }, { 0.27f, 0.155f, 0.085f } },
    { { 0.040f, 0.044f, 0.050f }, { 0.93f, 0.58f, 0.04f }, { 0.035f, 0.038f, 0.043f }, { 0.60f, 0.60f, 0.59f }, { 0.050f, 0.053f, 0.058f } },
    { { 0.66f, 0.61f, 0.50f },   { 0.020f, 0.065f, 0.16f }, { 0.025f, 0.060f, 0.13f }, { 0.78f, 0.75f, 0.69f }, { 0.055f, 0.095f, 0.17f } },
    { { 0.030f, 0.105f, 0.055f }, { 0.80f, 0.74f, 0.58f }, { 0.040f, 0.050f, 0.045f }, { 0.70f, 0.62f, 0.48f }, { 0.20f, 0.105f, 0.050f } } };      // (the river jetty's: bottle green and cream)
struct Mat { const char* name; int tex; glm::vec3 tint; glm::vec3 glow; float tile; };
const Mat kMats[] = {      // (-6 gelcoat under its shine, -1 flat paint, -2 brushed and -4 polished steel, -3 glass, -74 moulded plastic, -75 cloth, -79 upholstery; 17 the deck's timber)
    { "gel", -6, { 0.86f, 0.87f, 0.85f }, {}, 1 },          { "bottom", -1, { 0.035f, 0.045f, 0.060f }, {}, 1 },
    { "paint", -6, { 0.5f, 0.5f, 0.5f }, {}, 1 },           { "accent", -6, { 0.5f, 0.5f, 0.5f }, {}, 1 },
    { "cowl", -6, { 0.5f, 0.5f, 0.5f }, {}, 1 },            { "gloss", -6, { 0.018f, 0.019f, 0.021f }, {}, 1 },
    { "trim", -74, { 0.040f, 0.042f, 0.046f }, {}, 1 },     { "steel", -4, { 0.70f, 0.72f, 0.74f }, {}, 1 },
    { "satin", -2, { 0.52f, 0.54f, 0.56f }, {}, 1 },        { "teak", 17, { 1.10f, 0.82f, 0.56f }, {}, 1.1f },
    { "caulk", -74, { 0.030f, 0.029f, 0.028f }, {}, 1 },    { "liner", -74, { 0.50f, 0.51f, 0.51f }, {}, 1 },
    { "vinyl", -79, { 0.78f, 0.75f, 0.69f }, {}, 1 },       { "accentvinyl", -79, { 0.36f, 0.09f, 0.05f }, {}, 1 },
    { "dashpad", -79, { 0.034f, 0.035f, 0.038f }, {}, 1 },  { "stitch", -75, { 0.80f, 0.76f, 0.66f }, {}, 1 },
    { "stitchdark", -75, { 0.16f, 0.15f, 0.14f }, {}, 1 },  { "glass", -3, { 0.050f, 0.085f, 0.095f }, {}, 1 },
    { "tinted", -6, { 0.010f, 0.014f, 0.018f }, {}, 1 },    { "towel", -75, { 0.20f, 0.42f, 0.52f }, {}, 1 },
    { "rubber", -74, { 0.030f, 0.031f, 0.034f }, {}, 1 },   { "leg", -1, { 0.27f, 0.285f, 0.30f }, {}, 1 },
    { "grip", -74, { 0.40f, 0.42f, 0.43f }, {}, 1 },        { "fender", -74, { 0.82f, 0.82f, 0.79f }, {}, 1 },
    { "rope", -75, { 0.72f, 0.66f, 0.50f }, {}, 1 },        { "grille", -2, { 0.13f, 0.14f, 0.15f }, {}, 1 },
    { "red", -1, { 0.62f, 0.05f, 0.03f }, {}, 1 },          { "mark", -1, { 0.92f, 0.92f, 0.88f }, { 0.30f, 0.32f, 0.34f }, 1 },
    { "needle", -1, { 0.95f, 0.22f, 0.04f }, { 0.8f, 0.14f, 0.03f }, 1 }, { "dial", -1, { 0.012f, 0.013f, 0.016f }, {}, 1 },
    { "screen", -1, { 0.03f, 0.13f, 0.24f }, { 0.030f, 0.13f, 0.24f }, 1 }, { "scrshoal", -1, { 0.10f, 0.34f, 0.46f }, { 0.09f, 0.30f, 0.42f }, 1 },
    { "scrland", -1, { 0.46f, 0.38f, 0.17f }, { 0.42f, 0.34f, 0.14f }, 1 }, { "scrline", -1, { 0.9f, 0.1f, 0.6f }, { 0.85f, 0.10f, 0.55f }, 1 },
    { "scrtext", -1, { 0.85f, 0.95f, 1.0f }, { 0.75f, 0.90f, 1.0f }, 1 }, { "scrbar", -1, { 0.015f, 0.022f, 0.032f }, { 0.012f, 0.018f, 0.026f }, 1 },
    { "led", -1, { 0.55f, 0.80f, 1.0f }, { 0.50f, 0.85f, 1.25f }, 1 }, { "ledred", -1, { 0.9f, 0.08f, 0.03f }, { 1.2f, 0.09f, 0.03f }, 1 },
    { "lamp", -1, { 0.92f, 0.92f, 0.88f }, {}, 1 },
    { "navred", -1, { 0.9f, 0.05f, 0.03f }, { 2.2f, 0.10f, 0.05f }, 1 }, { "navgreen", -1, { 0.05f, 0.9f, 0.3f }, { 0.12f, 2.0f, 0.6f }, 1 },
    { "navwhite", -1, { 1.0f, 0.97f, 0.88f }, { 1.6f, 1.5f, 1.3f }, 1 },
};
bool online(const net::Session* s) { return s && (s->role() == net::Role::Host || s->role() == net::Role::Client); }
uint32_t my_id(const net::Session* s) { return online(s) ? s->id() : 1u; }
bool logs() { static const bool on = std::getenv("VIBE_LOG_BOAT") != nullptr; return on; }
// The boat's pose between the last two steps of the physics.
glm::mat4 between(const glm::mat4& a, const glm::mat4& b, float t) {
    glm::mat4 m = glm::mat4_cast(glm::slerp(glm::quat_cast(a), glm::quat_cast(b), t));
    m[3] = glm::vec4(glm::mix(glm::vec3(a[3]), glm::vec3(b[3]), t), 1.0f);
    return m;
}
struct Test { int frame = -1, boat = 0, cam = 0; float throttle = 0.0f, steer = 0.0f; };
const Test& test() {
    static const Test t = [] { Test q; if (const char* e = std::getenv("VIBE_TEST_BOAT")) std::sscanf(e, "%d,%d,%f,%f,%d", &q.frame, &q.boat, &q.throttle, &q.steer, &q.cam); q.boat = std::clamp(q.boat, 0, kCount - 1); return q; }();
    return t;
}
// THE BED UNDER THE BOAT (2026-12-25; the owner: "tryting to go with boat into the river near nuclear center. there seems to be a wall
// under the bridge. invisible wall"). `ground` is what a car stands on there (car_ground), and under a bridge that is its deck: the
// boat took a road 15 m over it for the river's bed, ran aground on it and was thrown back.
float under_bridge(float ground, float x, float z, float water) {
    float deck = 0.0f;
    if (!highway::deck(x, z, deck) || deck < water + 1.5f || ground < deck - 0.05f) return ground;
    return world_ground_height(x, z, water, 9);
}
} // namespace

bool SpeedboatsSys::boat_driving() const { return eng.speedboats_ && eng.speedboats_->at >= 0; }
bool SpeedboatsSys::boat_cockpit() const { return boat_driving() && (eng.speedboats_->cam == 1 || eng.speedboats_->cam == 5); }
float SpeedboatsSys::boat_fov_extra() const { return boat_driving() ? eng.speedboats_->fov : 0.0f; }

// The model, once somebody comes near a boat: read on another thread, then one record a part and boat.
void SpeedboatsSys::boat_load() {
    SpeedboatState& S = *eng.speedboats_;
    if (S.made) return;
    if (!S.asked) {
        S.asked = true;
        S.loading = std::async(std::launch::async, [&S] {
            auto g = game::load_mesh_groups("assets/boats/speedboat.mesh");
            for (auto& q : g) S.lods.push_back(build_mesh_lods_cached(reinterpret_cast<const Vertex*>(q.mesh.verts.data()), q.mesh.verts.size(), q.mesh.idx.data(), q.mesh.idx.size()));
            return g;
        });
        return;
    }
    if (S.groups.empty()) {
        if (!S.loading.valid() || S.loading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        S.groups = S.loading.get();
    }
    // (a few parts a frame: all 45 at once were a frame of 45 ms)
    const auto t0 = std::chrono::steady_clock::now();
    for (; S.next < S.groups.size(); ++S.next) {
        if (std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count() > 2.0f) return;
        auto& grp = S.groups[S.next];
        const size_t dot = grp.name.find('.');
        if (dot == std::string::npos || grp.mesh.verts.empty()) continue;
        const std::string set = grp.name.substr(0, dot), mat = grp.name.substr(dot + 1);
        game::LevelMesh& m = grp.mesh;
        m.tex_albedo = -1; m.tex_normal = -1; m.relief = 0.0f; m.clean = true; m.tint = glm::vec3(0.5f);
        for (const Mat& k : kMats) if (mat == k.name) {
            m.tex_albedo = k.tex; m.tint = k.tint; m.uv_scale = 1.0f / k.tile;
            if (k.glow != glm::vec3(0.0f)) { m.emissive = k.glow; m.full_emissive = true; m.lit_by_day = true; }
        }
        m.fallback = m.tint;
        const bool prop = set=="propL" || set=="propR";
        const bool motor = set=="motorL" || set=="motorR";
        if (prop) m.show_m = 40.0f;
        else if (set.size() > 2 && set[0] == 'd' && std::isdigit(uint8_t(set[1]))) m.show_m = float(std::atoi(set.c_str() + 1));      // (d<metres>_<name>: drawn within that)
        m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
        for (const auto& v : m.verts) { m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p); }
        stash_mesh_lods(reinterpret_cast<const Vertex*>(m.verts.data()), m.verts.size(), m.idx.data(), m.idx.size(), std::move(S.lods[S.next]));
        std::vector<CastleMeshGpu> one{ eng.sys<PackagesSys>().make_mesh_part(m) };
        eng.sys<PackagesSys>().build_mesh_part_blas(one);
        one[0].articulated = one[0].afloat = true;
        S.model.push_back(one[0]);
        for (int i = 0; i < kCount; ++i) {
            SpeedboatState::Part p; p.g = one[0]; p.lmin = m.bmin; p.lmax = m.bmax;
            p.side = (set=="motorR" || set=="propR") ? 1 : 0;
            p.rig = motor ? SpeedboatState::Part::Motor : prop ? SpeedboatState::Part::Prop
                  : set == "wheel" ? SpeedboatState::Part::Wheel : set == "lever" ? SpeedboatState::Part::Lever
                  : set == "fender" ? SpeedboatState::Part::Fender : SpeedboatState::Part::Hull;
            const glm::vec3* c = mat == "paint" ? &kPaint[i].hull : mat == "accent" ? &kPaint[i].accent : mat == "cowl" ? &kPaint[i].cowl
                               : mat == "vinyl" ? &kPaint[i].seat : mat == "accentvinyl" ? &kPaint[i].seat2 : nullptr;
            if (c) p.g.tint = p.g.fallback = *c;
            S.boats[i].parts.push_back(std::move(p));
        }
    }
    S.made = true; S.groups = {}; S.lods.clear();
    log::infof("[boat] the model: %zu parts, %d boats", S.model.size(), kCount);
}

void SpeedboatsSys::boat_unload() {
    SpeedboatState& S = *eng.speedboats_;
    if (S.loading.valid()) {                                  // (still being read: let go of once it is there)
        if (S.loading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        S.loading.get();
    }
    for (auto& o : S.boats) o.parts.clear();                  // (records only: the geometry is the model's)
    const size_t n = S.model.size();
    eng.sys<PackagesSys>().destroy_mesh_parts(S.model);                              // (freed once the frames that may still use it are done)
    S.model.clear(); S.groups = {}; S.lods.clear(); S.next = 0;
    S.asked = S.made = false;
    log::infof("[boat] the model given back: %zu parts", n);
}

void SpeedboatsSys::boats_destroy() {
    if (!eng.speedboats_) return;
    if (eng.speedboats_->loading.valid()) eng.speedboats_->loading.wait();
    if (eng.physics_) for (auto& o : eng.speedboats_->boats) o.b.release(*eng.physics_);
    eng.sys<PackagesSys>().destroy_mesh_parts(eng.speedboats_->model);
    delete eng.speedboats_; eng.speedboats_ = nullptr;
}

bool SpeedboatsSys::boat_use() {
    if (!eng.speedboats_ || eng.state_ != State::Playing || !globe::current().home) return false;
    SpeedboatState& S = *eng.speedboats_;
    if (S.at >= 0) {
        auto& o = S.boats[S.at];
        if (glm::length(o.b.v) > 5.0f) return true;                       // (under way: slow down first)
        // ashore: the first thing beside it to stand on, the jetty over it by its ladder (4.2 m) or a beach, no deeper than the knees
        const glm::vec3 right(o.b.body[0]), fwd = o.b.ahead(), c(o.b.body[3]);
        const float sea = o.b.sea[3].y;
        glm::vec3 out = c - right * 2.2f; out.y = sea - 0.2f; bool found = false;
        for (float along : { 0.0f, 1.6f, -1.6f, 3.0f, -3.0f, 4.6f, -4.6f }) {
            for (float side : { -2.1f, 2.1f, -3.1f, 3.1f, 0.0f }) {
                if (found || (side == 0.0f && std::abs(along) < 4.0f)) continue;
                const glm::vec3 p = c + right * side + fwd * along;
                float y = under_bridge(eng.sys<CarGroundSys>().car_ground(p.x, p.z), p.x, p.z, eng.rt_.water_level);
                if (eng.physics_) if (const auto h = eng.physics_->raycast_static(glm::vec3(p.x, c.y + 5.6f, p.z), glm::vec3(0, -1, 0), 6.9f); h.hit) y = std::max(y, h.position.y);
                if (y < sea - 0.45f || y > c.y + 5.0f) continue;
                out = glm::vec3(p.x, y, p.z); found = true;
            }
        }
        o.manned = false; o.b.in = {}; o.running = false; o.send_t = 0.0f;
        // left where it is: held there on its line - at its own berth when that is near
        const auto& home = kBerth[S.at];
        const glm::vec3 berth = home.at();
        const bool near_home = glm::distance(glm::vec2(berth.x, berth.z), glm::vec2(c.x, c.z)) < 5.0f;
        o.b.berth = near_home ? berth : c;
        o.b.berth_yaw = near_home ? home.yaw : std::atan2(fwd.x, -fwd.z);
        o.b.moored = true;
        S.at = -1; S.fov = 0.0f;
        eng.player_.position = out + glm::vec3(0.0f, 0.92f, 0.0f); eng.prev_player_position_ = eng.player_.position;
        eng.player_.velocity = glm::vec3(0.0f); eng.player_.pitch = 0.0f;
        log::infof("[boat] out at (%.1f, %.1f, %.1f), %s", out.x, out.y, out.z, found ? "ashore" : "into the water");
        return true;
    }
    if (eng.jeep_driving() || eng.jeep_ride_ >= 0 || eng.sys<PilotSys>().pilot_flying() || eng.fly_mode_) return false;
    int best = -1; float bd = kReach;
    for (int i = 0; i < kCount; ++i) {
        const auto& o = S.boats[i];
        if (o.manned || !o.b.id) continue;
        const float d = beside(o.b.body, eng.player_.position);
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) return false;
    auto& o = S.boats[best];
    S.at = best; S.cam = test().frame >= 0 ? test().cam : 0; S.view_set = false; S.look_yaw = S.look_pitch = 0.0f;
    o.manned = true; o.owner = my_id(eng.net_); o.b.moored = false; o.b.in = {}; o.running = true; o.started = 0.0f; o.send_t = 0.0f;
    if (eng.world_sound_ && S.clips) eng.world_sound_->play_at(ClipID::BoatStart, glm::vec3(o.b.body[3]), 0.9f);
    log::infof("[boat] at the wheel of boat %d", best);
    return true;
}

void SpeedboatsSys::boat_tick(InputFrame& in, float dt) {
    if (res::no_level()) return;      // (the boats lie at the city's jetties)
    if (!eng.speedboats_) {
        eng.speedboats_ = new SpeedboatState();
        for (int i = 0; i < kCount; ++i) {
            auto& b = eng.speedboats_->boats[i].b;
            b.berth = kBerth[i].at(); b.berth_yaw = kBerth[i].yaw;
            // VIBE_TEST_BOAT cameras 2 (wake), 3 (shafts), 4 (transom), 5 (helm looking aft), 6 (cockpit overhead), 7 (low beside the bow), 8 (high over the bow, looking aft), 9 (the driver, from over the port side)
            // start in the clear channel. Standard cameras start at the pontoon.
            if (test().frame>=0 && test().cam>=2 && test().boat==i) {
                b.berth=glm::vec3(2350.f,0.f,4460.f);
                b.berth_yaw=1.57079633f;
            }
            // VIBE_TEST_BOAT_AT=<x>,<z>,<yaw>: with VIBE_TEST_BOAT, that boat starts there
            if (const char* e = std::getenv("VIBE_TEST_BOAT_AT"); e && test().frame >= 0 && test().boat == i) std::sscanf(e, "%f,%f,%f", &b.berth.x, &b.berth.z, &b.berth_yaw);
            b.go_home(eng.rt_.water_level);
            eng.speedboats_->boats[i].drawn = eng.speedboats_->boats[i].drawn_prev = b.body;
        }
    }
    SpeedboatState& S = *eng.speedboats_;
    {   // (streamed: read as somebody comes near a boat, given back when he has left them all - half as far again, so that it never flickers)
        float nearest = 1e9f;
        if (globe::current().home) for (const auto& o : S.boats) nearest = std::min(nearest, glm::distance(eng.player_.position, glm::vec3(o.b.body[3])));
        if (nearest < kDrawn) boat_load();
        else if (S.asked && S.at < 0 && nearest > 1.5f * kDrawn) boat_unload();
    }
    // VIBE_TEST_BOAT: beside the boat at that frame, aboard on the first one it can be
    const Test& T = test();
    if (T.frame >= 0 && int(eng.frame_number_) >= T.frame && S.at < 0 && int(eng.frame_number_) < T.frame + 600) {
        eng.player_.position = glm::vec3(S.boats[T.boat].b.body[3]) + glm::vec3(0.0f, 1.2f, 0.0f);
        boat_use();
    }
    if (S.at < 0) return;
    auto& o = S.boats[S.at];
    float thr = (in.fwd ? 1.0f : 0.0f) - (in.back ? 1.0f : 0.0f), steer = (in.right ? 1.0f : 0.0f) - (in.left ? 1.0f : 0.0f);
    if (std::abs(in.move_y) > 0.05f) thr = std::clamp(in.move_y, -1.0f, 1.0f);
    if (std::abs(in.move_x) > 0.05f) steer = std::clamp(in.move_x, -1.0f, 1.0f);
    if (T.frame >= 0) { thr = T.throttle; steer = T.steer; }
    if (eng.state_ != State::Playing) thr = steer = 0.0f;
    o.b.in = { thr, steer };
    if ((in.cam_key && !S.prev_cam) || (in.mid_mouse && !S.prev_mid)) { S.cam ^= 1; S.view_set = false; S.look_yaw = S.look_pitch = 0.0f; }
    S.prev_cam = in.cam_key; S.prev_mid = in.mid_mouse;
    // the mouse or the right stick looks round; let go, the view comes back ahead
    const float dx = float(in.mouse_dx) * 0.0022f + in.look_x * dt * 2.4f, dy = float(in.mouse_dy) * 0.0022f + in.look_y * dt * 1.6f;
    S.look_idle = std::abs(dx) + std::abs(dy) > 1e-4f ? 0.0f : S.look_idle + dt;
    S.look_yaw = std::remainder(S.look_yaw + dx, 6.2831853f);
    S.look_pitch = std::clamp(S.look_pitch - dy, -0.7f, 0.9f);
    if (S.look_idle > 1.6f && glm::length(o.b.v) > 3.0f) { const float k = std::exp(-dt * 2.2f); S.look_yaw *= k; S.look_pitch *= k; }
    in.fwd = in.back = in.left = in.right = in.jump = in.sprint = in.crawl = in.cam_key = false;
    in.move_x = in.move_y = 0.0f; in.mouse_dx = in.mouse_dy = 0.0; in.look_x = in.look_y = 0.0f;
    in.fire = in.fire_held = in.alt_fire_held = false;
}

// One fixed step, before the world's own (game_loop.cpp).
void SpeedboatsSys::boat_physics(float dt) {
    if (!eng.speedboats_ || !eng.physics_) return;
    SpeedboatState& S = *eng.speedboats_;
    const bool here = globe::current().home && eng.rt_.water_enabled;
    const double now = eng.net_ ? eng.net_->session_ms() * 0.001 : 0.0;
    for (int i = 0; i < kCount; ++i) {
        auto& o = S.boats[i];
        const bool mine = i == S.at, remote = o.owner && o.owner != my_id(eng.net_) && now - o.heard < 4.0;
        if (!mine && !remote && o.owner && o.owner != my_id(eng.net_)) { o.owner = 0; o.manned = false; }      // (its driver has gone from the session)
        const glm::vec3 p(o.b.body[3]);
        const float away = glm::distance(p, eng.player_.position);
        if (!here || !o.b.in_range(away,mine,remote)) {
            o.b.release(*eng.physics_);
            if (mine) S.at = -1;
            // left somewhere out of sight, and nobody has it: back at its berth
            const glm::vec3 berth = kBerth[i].at();
            // (2026-12-24, the owner: "when you leave the speedboat and travel away and come back the speedboat is gone": it went the moment he was 700 m
            //  away. It stays where it was left; only after a quarter of an hour with nobody near has the harbour fetched it)
            o.left = remote || away < 700.0f ? 0.0f : o.left + dt;
            if (!remote && o.left > 900.0f && away > 700.0f && glm::distance(eng.player_.position, berth) > 700.0f && glm::distance(p, berth) > 6.0f) {
                o.b.berth = berth; o.b.berth_yaw = kBerth[i].yaw; o.b.go_home(eng.rt_.water_level); o.owner = 0; o.manned = false;
            }
            if (remote) { o.b.previous = o.b.body; o.b.place(o.net_p, 0.0f); const glm::mat4 r = glm::mat4_cast(o.net_q); for (int k = 0; k < 3; ++k) o.b.body[k] = r[k]; }
            continue;
        }
        o.left = 0.0f;
        if (!o.b.id) { o.b.body[3].y = eng.sys<WaterSys>().water_surface_live(p.x, p.z); if (!o.b.spawn(*eng.physics_)) continue; }
        if (remote) {
            // another machine drives it: steered to where that says it is now
            const float lead = glm::clamp(float(now - o.heard), 0.0f, 0.25f);
            const glm::vec3 want = o.net_p + o.net_v * lead;
            const float k = glm::distance(want, p) > 4.0f ? 1.0f : 1.0f - std::exp(-dt * 9.0f);
            const glm::vec3 at = glm::mix(p + o.net_v * dt, want, k);
            const glm::quat q = glm::normalize(glm::slerp(glm::quat_cast(o.b.body), o.net_q, k));
            o.b.previous = o.b.body; o.b.body = glm::mat4_cast(q); o.b.body[3] = glm::vec4(at, 1.0f); o.b.v = o.net_v;
            o.b.sample_props([&](float x,float z) { return Sea{eng.sys<WaterSys>().water_surface_live(x,z),eng.sys<WaterSys>().water_flow_at(x,z),under_bridge(eng.sys<CarGroundSys>().car_ground(x,z),x,z,eng.rt_.water_level)}; }, (o.b.tick&1)==0);
            o.b.tick=(o.b.tick+1)%120;
            eng.physics_->set_body_pose_h(o.b.handle, at, q, true); eng.physics_->set_body_motion_h(o.b.handle, o.net_v, glm::vec3(0.0f));
            continue;
        }
        o.b.step(*eng.physics_, dt, [&](float x, float z) { return Sea{ eng.sys<WaterSys>().water_surface_live(x, z), eng.sys<WaterSys>().water_flow_at(x, z), under_bridge(eng.sys<CarGroundSys>().car_ground(x, z), x, z, eng.rt_.water_level) }; }, away);
        // the cargo ship under way: she gives way to nobody
        if (eng.cargo_ship_ && eng.cargo_ship_->set) o.b.keep_out(*eng.physics_, dt, glm::vec3(eng.cargo_ship_->now[3]), { cargo_ship::kHalfLength + 0.8f, cargo_ship::kHalfBeam + 0.4f }, eng.cargo_ship_->pose.vel, eng.cargo_ship_->ahead());
        eng.sys<YachtsSys>().yachts_keep_out([&](glm::vec3 mid, glm::vec2 half, glm::vec2 v) { o.b.keep_out(*eng.physics_, dt, mid, half, v); });
    }
}

void SpeedboatsSys::boat_after(float dt) {
    if (!eng.speedboats_) return;
    SpeedboatState& S = *eng.speedboats_;
    const float a = glm::clamp(eng.physics_accumulator_ / (1.0f / 120.0f), 0.0f, 1.0f);
    const glm::vec3 ear = eng.player_.eye_position();
    static uint32_t seed = 7; auto rnd = [] { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return float(seed >> 8) / 16777216.0f; };
    for (int i = 0; i < kCount; ++i) {
        auto& o = S.boats[i];
        o.drawn_prev = o.drawn;
        if (!o.b.id && !o.manned) o.b.body[3].y = o.b.previous[3].y = eng.rt_.water_level;      // (asleep: it rides the tide)
        o.drawn = between(o.b.previous, o.b.body, a);
        const bool jumped = glm::distance(glm::vec3(o.drawn[3]), glm::vec3(o.drawn_prev[3])) > 12.0f;
        if (jumped) o.drawn_prev = o.drawn;
        o.helm += (o.b.swing * 5.2f - o.helm) * std::min(1.0f, dt * 12.0f);
        o.shaft = advance_shaft(o.shaft,o.b.shaft_rpm(),dt);
        const float d = glm::distance(glm::vec3(o.drawn[3]), ear);
        // ---- the parts: the outboards about their leg, the wheel about its column, the lever with the throttle
        if (d < kDrawn && !o.parts.empty()) {
            const glm::mat4 motors[2]={motor_pose(0,o.b.swing),motor_pose(1,o.b.swing)};
            for (auto& p : o.parts) {
                glm::mat4 L(1.0f);
                if (p.rig == SpeedboatState::Part::Motor) L = motors[p.side];
                if (p.rig == SpeedboatState::Part::Prop) L = prop_pose(p.side,motors[p.side],o.shaft);
                if (p.rig == SpeedboatState::Part::Wheel) L = glm::translate(glm::rotate(glm::translate(L, kWheel), -o.helm, glm::vec3(0.0f, std::sin(kWheelTilt), std::cos(kWheelTilt))), -kWheel);
                if (p.rig == SpeedboatState::Part::Lever) { const glm::vec3 c(0.735f, 0.72f, -0.06f); L = glm::translate(glm::rotate(glm::translate(L, c), -0.75f * o.b.push, glm::vec3(1, 0, 0)), -c); }
                const glm::mat4 M = o.drawn * L;
                // Reuse the actual previous steering and blade angles for motion vectors.
                p.g.xf_prev = p.drawn && !jumped ? p.g.xf : M;
                p.g.xf = M; p.drawn = true;
                const glm::vec3 c = 0.5f * (p.lmin + p.lmax), h = 0.5f * (p.lmax - p.lmin), w(M * glm::vec4(c, 1.0f));
                const glm::vec3 r = glm::abs(glm::vec3(M[0])) * h.x + glm::abs(glm::vec3(M[1])) * h.y + glm::abs(glm::vec3(M[2])) * h.z;
                p.g.bmin = w - r; p.g.bmax = w + r;
            }
        }
        // ---- THE WATER IT THROWS: sheets off both chines, the tail behind the propellers, mist; a burst where the hull slams
        const float u = o.b.speed(), v = glm::length(o.b.v);
        const glm::vec3 fwd = o.b.ahead(), right(o.b.body[0]);
        if (o.b.id && d < 380.0f && dt > 0.0f && (v > 1.5f || o.b.engaged()) && gpup::on()) {
            const float k = std::clamp(v / 25.0f, 0.0f, 1.0f), fine_k = d < 120.0f ? 1.0f : 0.4f, sea = o.b.sea[3].y;
            auto burst = [&](gpup::Kind kind, uint32_t n, glm::vec3 at, glm::vec3 jit, glm::vec3 vel, float spread, float size, float life, float dense, float surface = -1.e9f) {
                if (!n) return;
                gpup::Burst b; b.kind = kind; b.count = n; b.pos = at; b.pos_jit = jit; b.vel = vel; b.vel_jit = spread; b.size = size; b.size_jit = 0.6f;
                b.life = life; b.life_jit = 0.35f; b.color = glm::vec3(0.86f, 0.92f, 0.95f); b.opacity = dense;
                b.floor_y = (surface < -1.e8f ? sea : surface) - 0.05f; gpup::emit(b);
            };
            const float wet = std::clamp(o.b.wet * 1.6f, 0.0f, 1.0f);
            const uint32_t n_side = gpup::take_rate(o.acc_side, fine_k * wet * 5600.0f * k * k, dt), n_mist = gpup::take_rate(o.acc_mist, fine_k * wet * 190.0f * k * k, dt);      // (2026-12-23: 900, 46 - a boat at speed threw a few drops; later that day 2300, 120 and drops of 4 cm: grit. Half the size, more than twice as many)
            for (float s : { -1.0f, 1.0f }) {
                glm::vec3 at = o.b.point({ s * 1.02f, 0.0f, glm::mix(-1.9f, 0.4f, k) }); at.y = sea + 0.06f;
                const float lean = 1.0f - s * std::clamp(o.b.body[0].y * 2.4f, -0.7f, 0.7f);      // (more on the side it leans to)
                // (the bow's own sheet, where the keel meets the water: out and low, broken into drops and mist)
                glm::vec3 bow = o.b.point({ s * 0.62f, 0.0f, glm::mix(-2.6f, -0.9f, k) }); bow.y = sea + 0.05f;
                burst(gpup::Spray, uint32_t(float(n_side) * 0.45f * lean), bow, glm::vec3(0.08f, 0.03f, 0.08f) + glm::abs(fwd) * 0.55f, fwd * u * 0.60f + right * s * (2.4f + 5.0f * k) + glm::vec3(0, 1.4f + 1.7f * k, 0), 0.8f + 1.0f * k, 0.0105f, 1.0f, 0.75f);
                burst(gpup::Smoke, uint32_t(float(n_mist) * 0.6f * lean), bow + right * s * 0.35f, glm::vec3(0.25f, 0.05f, 0.25f) + glm::abs(fwd) * 0.4f, fwd * u * 0.50f + right * s * (2.0f + 3.6f * k) + glm::vec3(0, 0.8f + 0.8f * k, 0), 0.7f, 0.28f, 0.8f, 0.24f);
                burst(gpup::Spray, uint32_t(float(n_side) * 0.5f * lean), at, glm::vec3(0.12f, 0.03f, 0.12f) + glm::abs(fwd) * 0.7f, fwd * u * 0.42f + right * s * (1.6f + 4.2f * k) + glm::vec3(0, 1.0f + 2.4f * k, 0), 0.9f + 1.1f * k, 0.011f, 1.2f, 1.0f);
                burst(gpup::Smoke, uint32_t(float(n_mist) * 0.5f * lean), at + right * s * 0.5f, glm::vec3(0.3f, 0.05f, 0.3f), fwd * u * 0.30f + right * s * (1.2f + 2.6f * k) + glm::vec3(0, 0.6f + 0.6f * k, 0), 0.6f, 0.30f, 0.9f, 0.10f);
            }
            for (int j=0;j<2;++j) {
                const float drive=o.b.thrust(j), power=std::abs(drive);
                if (power<.001f) continue;
                const glm::vec3 axis=o.b.shaft_axis()*(drive<0.f ? -1.f : 1.f);
                const float level=o.b.at_prop[j].y;
                glm::vec3 at=o.b.prop_centre(j)+.22f*axis;
                at.y=level+.045f;
                const float speed=std::sqrt(power);
                const glm::vec3 spray=glm::vec3(axis.x,0.f,axis.z)*(2.f+5.f*speed)
                                    +glm::vec3(0,.65f+speed*(1.15f+k),0);
                const uint32_t count=gpup::take_rate(o.acc_tail[j],fine_k*power*(420.f+460.f*k),dt);
                burst(gpup::Spray,count,at,{.14f,.03f,.14f},spray,.65f+.6f*k,.011f,1.1f,.88f,level);
                if (d<30.f) {
                    // Air picked up by the blades leaves in the slipstream and
                    // slows into the measured local current as the jet disperses.
                    const auto flow=o.b.at_prop[j].current;
                    gpup::Burst air;
                    air.kind=gpup::Bubble;
                    air.count=gpup::take_rate(o.acc_air[j],1300.f*speed,dt);
                    air.pos=o.b.prop_centre(j)+.09f*axis;
                    air.pos.y=std::min(air.pos.y,level-.115f);
                    air.pos_jit={.09f,.09f,.09f};
                    air.color={flow.x,0.f,flow.y};
                    air.vel=air.color+axis*(10.f*speed);
                    air.cone=.968f; air.speed_jit=.38f;
                    air.size=.008f; air.size_jit=.70f;
                    air.life=.72f; air.opacity=.82f; air.floor_y=level;
                    gpup::emit(air);
                }
            }
            if (o.b.slam > 2.4f && d < 260.0f) {
                const float h = std::clamp((o.b.slam - 2.0f) / 4.0f, 0.1f, 1.0f);
                for (float s : { -1.0f, 1.0f }) {
                    glm::vec3 at = o.b.point({ s * 1.0f, 0.0f, -1.6f }); at.y = sea + 0.05f;
                    burst(gpup::Spray, uint32_t(380.0f * h * fine_k), at, glm::vec3(0.2f, 0.04f, 0.2f) + glm::abs(fwd) * 0.9f, fwd * u * 0.5f + right * s * (3.0f + 3.0f * h) + glm::vec3(0, 2.0f + 2.5f * h, 0), 1.6f, 0.013f, 1.5f, 1.0f);
                    burst(gpup::Smoke, uint32_t(5.0f * h * fine_k), at, glm::vec3(0.4f, 0.1f, 0.4f), fwd * u * 0.4f + right * s * 2.0f + glm::vec3(0, 1.0f, 0), 0.7f, 0.45f, 1.1f, 0.12f);
                }
                if (eng.world_sound_ && S.clips && o.slap_t <= 0.0f) { eng.world_sound_->play_at(ClipID::BoatSlap, glm::vec3(o.drawn[3]), 0.25f + 0.6f * h, 0.12f, 0.1f); o.slap_t = 0.28f; }
            }
            // Distant fallback only. Rings in the local solver would inject
            // a second, circular splash into the propeller wash.
            o.ring += v * dt;
            if (o.ring > 2.2f && d < 150.0f) {
                o.ring = 0.0f;
                const auto tail=.5f*(o.b.prop_centre(0)+o.b.prop_centre(1));
                if (!speedboat::has_local_wake({tail.x,tail.z})) eng.sys<WaterSys>().add_water_ripple(tail.x, tail.z, 0.020f + 0.045f * k);
            }
        }
        o.b.slam = 0.0f; o.slap_t = std::max(0.0f, o.slap_t - dt);
        // ---- ITS SOUND: idling and running one over the other by the revs, the water along the hull by the speed
        if (eng.world_sound_ && S.clips) {
            const bool on = o.manned && d < 700.0f;
            o.started += dt;
            const float up = o.running && o.started < 1.4f ? 0.0f : 1.0f;
            o.snd_vol += ((on ? up : 0.0f) - o.snd_vol) * std::min(1.0f, dt * 3.0f);
            const bool alive = on || o.snd_vol > 0.01f;
            const sound_space::Shape engine{ 9.0f, 6500.0f, 700.0f }, wash{ 6.0f, 7000.0f, 260.0f };
            auto voice = [&](uint32_t& h, ClipID clip, const sound_space::Shape& sh, float level, float pitch) {
                if (!alive || level < 0.004f) { if (h) eng.world_sound_->source_stop(h); h = 0; return; }
                if (!h) h = eng.world_sound_->source_start(clip, sh, true, rnd() * 5.0f);
                if (h) eng.world_sound_->source_update(h, o.b.point({ 0.0f, 0.4f, 3.4f }), o.b.v, level, pitch);
            };
            const float r = o.b.rpm, run = glm::smoothstep(0.16f, 0.42f, r);
            voice(o.snd_idle, ClipID::BoatIdle, engine, o.snd_vol * 0.55f * std::sqrt(1.0f - run), 0.92f + 1.1f * r);
            voice(o.snd_run, ClipID::BoatRun, engine, o.snd_vol * (0.30f + 0.62f * r) * std::sqrt(run), 0.46f + 0.62f * r);
            voice(o.snd_wash, ClipID::BoatWash, wash, 0.75f * glm::smoothstep(2.0f, 18.0f, v) * std::clamp(o.b.wet * 1.8f, 0.0f, 1.0f), 0.85f + 0.012f * v);
        }
    }
    if (S.at < 0) return;
    // ---- THE VIEW
    auto& o = S.boats[S.at];
    const glm::vec3 fwd = -glm::vec3(o.drawn[2]), c(o.drawn[3]);
    { glm::vec3 e, l; eng.sys<FilmSys>().follows(o.drawn, o.b.v, e, l); }      // (a film: written down, and what its camera is held to)
    const float yaw = std::atan2(fwd.x, -fwd.z), v = glm::length(o.b.v);
    glm::vec3 eye; float y = 0.0f, p = 0.0f;
    if (S.cam>=3 && S.cam<=9) {
        const auto local=[&](glm::vec3 at){return glm::vec3(o.drawn*glm::vec4(at,1.f));};
        // For the view aft from the helm lean inboard to clear the seat back.
        constexpr glm::vec3 eyes[]={{.18f,-.58f,5.08f},{1.35f,1.95f,7.35f},{0,1.54f,.52f},{1.6f,4.7f,2.4f},{7.5f,1.5f,-6.5f},{3.f,11.f,-9.f},{-1.15f,1.75f,-.75f}};
        constexpr glm::vec3 targets[]={{0,-.50f,4.02f},{0,.32f,4.02f},{0,0,1.88f},{0,0,.45f},{0,.25f,1.f},{0,0,13.f},{.36f,.72f,.20f}};
        eye=local(eyes[S.cam-3]);
        const auto aim=glm::normalize(local(targets[S.cam-3])-eye);
        y=std::atan2(aim.x,-aim.z); p=std::asin(aim.y);
    } else if (S.cam == 1) {
        eye = glm::vec3(o.drawn * glm::vec4(kHelm + glm::vec3(0.0f, 0.74f, -0.06f), 1.0f));
        y = yaw + S.look_yaw; p = std::asin(glm::clamp(fwd.y, -1.0f, 1.0f)) * 0.55f - 0.14f + S.look_pitch;
    } else {
        if (!S.view_set) S.chase_yaw = yaw;
        S.chase_yaw += std::remainder(yaw - S.chase_yaw, 6.2831853f) * (1.0f - std::exp(-dt * 3.2f));
        y = S.chase_yaw + S.look_yaw; p = -0.17f + S.look_pitch;
        if (S.cam==2) p=-.48f;
        const glm::vec3 look(std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p));
        glm::vec3 mid = c + glm::vec3(0.0f, 1.35f, 0.0f);
        if (!S.view_set) S.eye = mid;
        S.eye.x = mid.x; S.eye.z = mid.z; S.eye.y += (mid.y - S.eye.y) * (1.0f - std::exp(-dt * 6.0f));      // (the chop is the boat's, not the picture's)
        const float back = S.cam==2 ? 24.f : 8.6f + 0.06f * v;
        eye = S.eye - look * back;
        if (eng.physics_) if (const auto h = eng.physics_->raycast_static(S.eye, -look, back + 0.3f); h.hit) eye = S.eye - look * std::max(2.2f, glm::distance(h.position, S.eye) - 0.3f);
        eye.y = std::max(eye.y, std::max(eng.sys<WaterSys>().water_surface_live(eye.x, eye.z), under_bridge(eng.sys<CarGroundSys>().car_ground(eye.x, eye.z), eye.x, eye.z, eng.rt_.water_level)) + 0.55f);
    }
    S.view_set = true;
    S.fov += (7.0f * glm::smoothstep(8.0f, 26.0f, v) - S.fov) * std::min(1.0f, dt * 2.0f);
    eng.player_.yaw = std::remainder(y, 6.2831853f); eng.player_.pitch = glm::clamp(p, -1.4f, 1.4f);
    eng.player_.position = eye - (eng.player_.eye_position() - eng.player_.position);
    eng.prev_player_position_ = eng.player_.position; eng.player_.velocity = o.b.v; eng.player_.on_ground = true;
    if (logs() && eng.frame_number_ % 60 == 0)
        log::infof("[boat] %d: %.1f m/s, at (%.1f, %.2f, %.1f), over the sea %.2f, trim %.1f deg, heel %.1f deg, revs %.2f, wet %.2f", S.at, double(o.b.speed()), double(c.x), double(c.y), double(c.z),
                   double(c.y - o.b.sea[3].y), double(glm::degrees(std::asin(glm::clamp(fwd.y, -1.0f, 1.0f)))), double(glm::degrees(std::asin(glm::clamp(o.drawn[0].y, -1.0f, 1.0f)))), double(o.b.rpm), double(o.b.wet));
}

void SpeedboatsSys::boat_parts(std::vector<const CastleMeshGpu*>& out) const {
    if (!eng.speedboats_ || !globe::current().home) return;
    const glm::vec3 eye = eng.player_.eye_position();
    for (const auto& o : eng.speedboats_->boats) {
        if (glm::distance(glm::vec3(o.drawn[3]), eye) > kDrawn) continue;
        for (const auto& p : o.parts) if (p.rig != SpeedboatState::Part::Fender || !o.manned) out.push_back(&p.g);
    }
}

bool SpeedboatsSys::boat_seat(uint32_t player, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::SeatExtras* more) const {
    if (!eng.speedboats_) return false;
    const SpeedboatState::One* o = nullptr;
    if (!player) { if (eng.speedboats_->at >= 0) o = &eng.speedboats_->boats[eng.speedboats_->at]; }
    else for (const auto& q : eng.speedboats_->boats) if (q.manned && q.owner == player) o = &q;
    if (!o) return false;
    const glm::mat4& B = o->drawn;
    auto at = [&](glm::vec3 p) { return glm::vec3(B * glm::vec4(p, 1.0f)); };
    hip = B * glm::translate(glm::mat4(1.0f), kHelm);
    // the hands at a quarter to three on the rim, going with it as far as the arms do
    const glm::vec3 axis(0.0f, std::sin(kWheelTilt), std::cos(kWheelTilt)), side(1.0f, 0.0f, 0.0f), up = glm::cross(axis, side);
    const float t = std::clamp(o->helm, -1.1f, 1.1f);
    const glm::vec3 r = (side * std::cos(t) - up * std::sin(t)) * 0.185f;
    hand_l = at(kWheel - r); hand_r = at(kWheel + r);
    legs = 0.0f;
    if (more) {
        more->wheel = true; more->hub = at(kWheel); more->axis = glm::vec3(B * glm::vec4(axis, 0.0f)); more->steer = t;
        more->feet = true; more->back = 0.10f;
        more->heel_l = at({ 0.22f, 0.02f, -0.22f }); more->ball_l = at({ 0.21f, 0.05f, -0.40f });
        more->heel_r = at({ 0.50f, 0.02f, -0.22f }); more->ball_r = at({ 0.51f, 0.05f, -0.40f });
    }
    return true;
}

// The boats a walker or a swimmer meets, but for the one he sits in: short upright boxes along the hull.
void SpeedboatsSys::boat_player_colliders(std::vector<collision::AABB>& out) const {
    if (!eng.speedboats_ || !globe::current().home) return;
    for (int i = 0; i < kCount; ++i) {
        const auto& b = eng.speedboats_->boats[i].b;
        if (i == eng.speedboats_->at || glm::distance(glm::vec3(b.body[3]), eng.player_.position) > 14.0f) continue;
        for (int k = 0; k < 8; ++k) {
            const float z = -3.0f + 0.86f * float(k), half = k == 0 ? 0.40f : k == 1 ? 0.75f : 1.02f;
            const glm::vec3 c = b.point({ 0.0f, 0.16f, z });
            const glm::vec3 h = glm::abs(glm::vec3(b.body[0])) * half + glm::vec3(0.0f, 0.50f, 0.0f) + glm::abs(glm::vec3(b.body[2])) * 0.43f;
            out.push_back({ c - h, c + h });
        }
    }
}

void SpeedboatsSys::boat_net_send(float dt) {
    if (!eng.speedboats_ || !online(eng.net_)) return;
    for (int i = 0; i < kCount; ++i) {
        auto& o = eng.speedboats_->boats[i];
        if (o.owner != my_id(eng.net_)) continue;
        o.send_t -= dt;
        if (o.send_t > 0.0f) continue;
        o.send_t = o.manned || glm::length(o.b.v) > 0.5f ? 1.0f / 20.0f : 1.0f;
        net::PlaneState s;
        s.plane = uint8_t(net::kBoatFirst + i); s.flags = o.manned ? net::kPlanePiloted : 0;
        const glm::vec3 f = o.b.ahead(), u(o.b.body[1]), p(o.b.body[3]);
        for (int k = 0; k < 3; ++k) { s.p[k] = p[k]; s.fwd[k] = f[k]; s.up[k] = u[k]; s.v[k] = o.b.v[k]; }
        s.throttle = o.b.rpm;
        if (o.manned) s.flags |= o.b.drive_flags();
        eng.net_->send_plane(s);
    }
}
void SpeedboatsSys::boat_net_take(const net::PlaneState& s, uint32_t from) {
    const int i = int(s.plane) - net::kBoatFirst;
    if (!eng.speedboats_ || i < 0 || i >= kCount) return;
    auto& o = eng.speedboats_->boats[i];
    const bool piloted = (s.flags & net::kPlanePiloted) != 0;
    if (i == eng.speedboats_->at) {      // (two took it in the same moment: the lower number keeps it)
        if (!piloted || from > my_id(eng.net_)) return;
        boat_use();
    }
    const glm::vec3 f = glm::normalize(glm::vec3(s.fwd[0], s.fwd[1], s.fwd[2])), r = glm::normalize(glm::cross(f, glm::vec3(s.up[0], s.up[1], s.up[2])));
    o.owner = from; o.manned = piloted; o.heard = eng.net_ ? eng.net_->session_ms() * 0.001 : 0.0;
    o.net_p = glm::vec3(s.p[0], s.p[1], s.p[2]); o.net_v = glm::vec3(s.v[0], s.v[1], s.v[2]);
    o.net_q = glm::normalize(glm::quat_cast(glm::mat3(r, glm::cross(r, f), -f)));
    o.b.rpm = s.throttle; o.b.wet = 0.8f; o.b.moored = !piloted;
    o.b.read_drive(s.flags);
    for (auto& w : o.b.sea) w.y = eng.sys<WaterSys>().water_surface_live(o.net_p.x, o.net_p.z);
}

void SpeedboatsSys::boat_hud() {
    if (!eng.speedboats_ || !eng.imgui_initialized_ || eng.state_ != State::Playing || !globe::current().home) return;
    SpeedboatState& S = *eng.speedboats_;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float k = disp.y / 1080.0f;
    auto text = [&](const char* t, float size, float x, float y, ImU32 col, float align) {
        const float px = size * k; const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(px, FLT_MAX, 0.0f, t);
        dl->AddText(nullptr, px, ImVec2(x - ts.x * align + 1.5f * k, y + 1.5f * k), IM_COL32(0, 0, 0, 150), t);
        dl->AddText(nullptr, px, ImVec2(x - ts.x * align, y), col, t);
    };
    if (S.at < 0) {
        if (eng.jeep_driving() || eng.jeep_ride_ >= 0 || eng.sys<PilotSys>().pilot_flying() || eng.sys<HudSys>().hud_mode() != HudMode::OnFoot) return;
        for (const auto& o : S.boats)
            if (!o.manned && o.b.id && beside(o.b.body, eng.player_.position) < kReach) { text("E  take the speedboat", 26.0f, 0.5f * disp.x, disp.y * 0.62f, IM_COL32(255, 255, 255, 230), 0.5f); break; }
        return;
    }
    if (!eng.sys<HudSys>().hud_set().vehicle) return;
    const auto& o = S.boats[S.at];
    char b[32]; std::snprintf(b, sizeof b, "%d", int(std::lround(std::abs(o.b.speed()) * 1.94384f)));
    const float x = disp.x - 70.0f * k, y = disp.y - 150.0f * k;
    text(b, 72.0f, x, y, IM_COL32(255, 255, 255, 240), 1.0f);
    text("KNOTS", 20.0f, x, y + 74.0f * k, IM_COL32(210, 225, 232, 220), 1.0f);
    const float w = 170.0f * k, h = 6.0f * k, by = y + 102.0f * k;
    dl->AddRectFilled(ImVec2(x - w, by), ImVec2(x, by + h), IM_COL32(0, 0, 0, 120), 3.0f * k);
    dl->AddRectFilled(ImVec2(x - w, by), ImVec2(x - w + w * std::clamp(o.b.rpm, 0.0f, 1.0f), by + h), IM_COL32(120, 214, 232, 235), 3.0f * k);
    if (o.b.aground) text("AGROUND", 20.0f, x - w, y + 74.0f * k, IM_COL32(255, 176, 96, 235), 0.0f);
}

} // namespace vibe
