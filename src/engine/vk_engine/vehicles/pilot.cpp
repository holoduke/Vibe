// THE AIRCRAFT A PLAYER FLIES (2026-11-28, the owner: "make it possible to fly the airplanes, craft a
// nice cockpit with Blender" - and "the network should also work with the planes").
//
//   THE AIRCRAFT    every stand of the airfield holds a flyable aircraft (airfield.cpp airfield_flyable_place:
//                   left out of the parked model there): SpacejetFlights in mode Player, drawn, lit, traced
//                   and heard as the field's own (their gear, wheels, exhaust: airfield.cpp). pilot_keep_planes
//                   makes them on their stands, and again 20 s after one is lost.
//   BOARDING        E within 7 m of one that nobody else flies (pilot_use); E again, stopped on the ground,
//                   and the pilot climbs out beside it. In flight E jumps clear of the wing at any height.
//   FLYING          engine/flight_model.h: the controls (pilot_tick) - the mouse moves the stick (it springs
//                   back), W / S the throttle, A / D the rudder and the nose wheel, Space the brakes, R the
//                   gear, C the view; the afterburner, flaps, weapons, flares and the controller's buttons:
//                   air_combat.cpp (its header lists them all). Buildings and the airfield's structures are
//                   solid: flying into one is a crash; so is touching down too hard, banked, nose first, or on
//                   the water fast; gear up gently is a belly landing (flight_model.h, air_combat.cpp).
//   THE VIEW        the cockpit (assets/aircraft/cockpit.mesh, tools/aircraft/make_cockpit.py) from the
//                   pilot's eye, rolling with the aircraft (the aircraft's own model is not drawn then), or
//                   behind it; the HUD (pilot_hud): speed, height, climb, heading, throttle, gear, g, the
//                   pitch ladder and horizon, the flight path marker, STALL and PULL UP.
//   THE NETWORK     net_state.h "the aircraft players fly": the machine that flies one sends its state (30 a
//                   second moving, 1 standing); the others draw it from those, a little smoothed, and do not
//                   let anybody board one that another player sits in. A crash is told; every machine makes
//                   the aircraft again on its stand after it.
//
// Hooks: VIBE_TEST_PILOT=<frame>[,<auto>[,<plane>]] - at that frame the player is put in flyable aircraft
// <plane> (0; -1 the nearest parked one); auto 1: it takes off by itself (full power, the stick back at
// take-off speed, the gear up at 30 m, level at 150 m); auto 2: it taxis to the runway first, then the same;
// VIBE_TEST_PILOT_CAM=1 the view from behind; VIBE_PILOT_EYE=<x>,<y>,<z> the eye in the aircraft's frame
// (right, up, ahead of its middle); VIBE_LOG_PILOT=1.
#include "engine/flown_path.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/film.h"
#include "engine/vk_engine/systems/charter.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/smoke.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/air_defence.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/vk_engine/systems/airfield.h"
#include "engine/vk_engine/systems/speedboats.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/net/net.h"
#include "engine/vk_engine/state/spacejets.h"
#include "engine/vk_engine/state/airfield.h"
#include "engine/vk_engine/ui/hud_style.h"
#include "engine/window.h"
#include "engine/flight_model.h"
#include "engine/airfield.h"
#include "engine/globe.h"
#include "engine/log.h"
#include "engine/audio.h"
#include "engine/jingle.h"
#include "engine/world_sound.h"
#include "engine/jet_synth.h"
#include "engine/trainer_sound.h"
#include "engine/regional_sound.h"
#include "engine/trainer_climb.h"
#include "engine/jet_roar.h"
#include "engine/jobs.h"
#include "engine/road_synth.h"

#include <chrono>
#include <future>
#include <memory>
#include <unordered_map>

#include <imgui.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <GLFW/glfw3.h>

namespace vibe {

namespace {
constexpr float kPlaneScale = 1.6f;          // the field's aircraft: of the model's 6 m (airfield.cpp kJetScale)
constexpr float kBoardReach = 7.0f;
constexpr float kRespawn = 20.0f;
bool p_log() { static const bool b = std::getenv("VIBE_LOG_PILOT") != nullptr; return b; }
glm::vec3 eye_offset() {
    static const glm::vec3 e = [] { glm::vec3 v(0.0f, 0.62f, 2.35f); if (const char* s = std::getenv("VIBE_PILOT_EYE")) std::sscanf(s, "%f,%f,%f", &v.x, &v.y, &v.z); return v; }();
    return e;
}
glm::vec3 eye_at(glm::vec3 pos, glm::vec3 fwd, glm::vec3 up) {
    const glm::vec3 right = glm::cross(fwd, up), e = eye_offset();
    return pos + right * e.x + up * e.y + fwd * e.z;
}
struct CockpitMat { const char* name; glm::vec3 tint; glm::vec3 emissive; bool self_lit; };
const CockpitMat kCockpitMats[] = {
    { "shell",  { 0.16f, 0.17f, 0.18f }, { 0, 0, 0 }, false },
    { "panel",  { 0.05f, 0.055f, 0.06f }, { 0, 0, 0 }, false },
    { "screen", { 0.10f, 0.45f, 0.38f }, { 0.25f, 1.10f, 0.85f }, true },
    { "frame",  { 0.10f, 0.10f, 0.11f }, { 0, 0, 0 }, false },
    { "seat",   { 0.20f, 0.22f, 0.14f }, { 0, 0, 0 }, false },
    { "metal",  { 0.42f, 0.42f, 0.44f }, { 0, 0, 0 }, false },
    { "grip",   { 0.035f, 0.035f, 0.035f }, { 0, 0, 0 }, false },
    { "trim",   { 0.75f, 0.60f, 0.08f }, { 0, 0, 0 }, false },
    { "knob",   { 0.07f, 0.07f, 0.075f }, { 0, 0, 0 }, false },
};
}  // namespace

static bool pilot_online(const net::Session* s) { return s && (s->role() == net::Role::Host || s->role() == net::Role::Client); }
static uint32_t pilot_my_id(const net::Session* s) { return pilot_online(s) ? s->id() : 1u; }

VulkanEngine::SpacejetFlight* PilotSys::pilot_plane() {
    if (!eng.pilot_id_ || !eng.spacejet_) return nullptr;
    for (auto& f : eng.spacejet_->flights) if (f.id == eng.pilot_id_ && !f.dead && f.flyable) return &f;
    return nullptr;
}
bool PilotSys::pilot_flying() const { return eng.pilot_id_ != 0; }
float PilotSys::pilot_view_roll() const { return eng.pilot_id_ != 0 ? eng.pilot_view_roll_ : 0.0f; }

namespace { constexpr int kPilotCams = 7; }      // (pilot_after: the cameras)

void PilotSys::pilot_keep_planes() {
    if (!eng.spacejet_ || eng.spacejet_->meshes.empty() || !globe::current().home) return;
    const int n = std::min(eng.sys<AirfieldSys>().airfield_flyable_count(), net::kMaxPlanes);
    for (int i = 0; i < n; ++i) {
        bool have = false;
        for (const auto& f : eng.spacejet_->flights) if (f.flyable && f.plane == i && !f.dead) have = true;
        if (have) continue;
        if (eng.pilot_respawn_t_[i] > 0.0f) continue;
        glm::vec3 pos, fwd; float gh = 1.5f;
        if (!eng.sys<AirfieldSys>().airfield_flyable_place(i, pos, fwd, gh)) continue;
        SpacejetFlight f{};
        f.flyable = true; f.plane = i; f.mode = JetMode::Player; f.scale = kPlaneScale;
        f.pos = pos; f.fwd = fwd; f.up = glm::vec3(0.0f, 1.0f, 0.0f); f.speed = 0.0f;
        f.gear_up = 0.0f; f.on_wheels = true; f.thr = 0.0f; f.ab = 0.0f;
        f.id = ++eng.spacejet_->next_id;
        f.prev_pos = f.pos; f.prev_fwd = f.fwd; f.prev_up = f.up;
        f.fm.pos = pos; f.fm.fwd = fwd; f.fm.up = f.up; f.fm.vel = glm::vec3(0.0f); f.fm.on_ground = true;
        f.fc.gear_down = true; f.fc.brake = 1.0f;
        eng.spacejet_->flights.push_back(f);
        if (p_log()) log::infof("[pilot] flyable aircraft %d on its stand at (%.1f, %.1f, %.1f)", i, pos.x, pos.y, pos.z);
    }
}

bool PilotSys::pilot_use() {
    if (!eng.spacejet_ || eng.state_ != State::Playing) return false;
    if (SpacejetFlight* f = pilot_plane()) {
        // Only a rolling aircraft locks the exit. A low jump can leave
        // too little time for the next Use press to inflate the canopy.
        const bool bail = !f->fm.on_ground;
        if (!bail && glm::length(f->fm.vel) > 3.f) return true;
        const glm::vec3 right = glm::cross(f->fwd, f->up);
        // Exit over the higher wing when banking close to the ground.
        const auto side = bail && right.y > .05f ? right : -right;
        glm::vec3 out = f->pos + side * (aircraft::trainer(f->plane) ? 5.55f : 4.0f);
        if (bail) out += f->up * 3.f + side * 3.f;
        else out.y = eng.sys<CarGroundSys>().car_ground(out.x, out.z) + 1.0f;
        f->pilot = 0; f->hidden = false; f->fc.throttle = 0.0f; f->fc.afterburner = false; f->fc.brake = 1.0f;
        eng.pilot_id_ = 0; eng.pilot_view_roll_ = 0.0f;
        eng.player_.position = out; eng.player_.velocity = glm::vec3(0.0f); eng.prev_player_position_ = out;
        if (bail) {
            eng.player_.on_ground = false;
            eng.player_.velocity = f->fm.vel * std::min(1.f, 37.f / std::max(1.f,glm::length(f->fm.vel))) + side*3.f;
            eng.player_.yaw = std::atan2(f->fwd.x, -f->fwd.z);
        }
        eng.player_.pitch = 0.0f;
        log::infof("[pilot] out of aircraft %d at (%.1f, %.1f, %.1f)", f->plane, out.x, out.y, out.z);
        return true;
    }
    if (eng.jeep_driving() || eng.jeep_ride_ >= 0 || eng.sys<SpeedboatsSys>().boat_driving()) return false;
    const glm::vec3 me = eng.player_.position;
    SpacejetFlight* best = nullptr; float bd = kBoardReach;
    const uint32_t my = pilot_my_id(eng.net_);
    for (auto& f : eng.spacejet_->flights) {
        if (!f.flyable || f.dead || f.destroying) continue;
        if (f.pilot == 2 && f.owner != my) continue;                                  // (another player sits in it)
        const float d = glm::distance(glm::vec2(f.pos.x, f.pos.z), glm::vec2(me.x, me.z));
        if (d < bd && std::abs(f.pos.y - me.y) < 6.0f) { bd = d; best = &f; }
    }
    if (!best) return false;
    SpacejetFlight& f = *best;
    f.pilot = 1; f.owner = my; f.hidden = false;
    f.fm.pos = f.pos; f.fm.fwd = f.fwd; f.fm.up = f.up;
    if (!f.fm.on_ground && glm::length(f.fm.vel) < 1.0f) f.fm.vel = f.fwd * f.speed;
    f.fc = flight::Controls{}; f.fc.gear_down = f.gear_up < 0.5f;
    eng.pilot_id_ = f.id; eng.pilot_throttle_ = 0.0f; eng.pilot_stick_[0] = eng.pilot_stick_[1] = 0.0f; eng.pilot_gear_ = f.fc.gear_down;
    // (VIBE_TEST_PILOT_CAM=n: start in camera n; set to anything else it is 1, as it was)
    { const char* e = std::getenv("VIBE_TEST_PILOT_CAM"); eng.pilot_cam_ = e ? ((e[0] >= '0' && e[0] <= '9') ? (e[0] - '0') % kPilotCams : 1) : 0; }
    eng.fly_mode_ = false;
    log::infof("[pilot] in aircraft %d (flight %u) at (%.1f, %.1f, %.1f)", f.plane, f.id, f.pos.x, f.pos.y, f.pos.z);
    return true;
}

void PilotSys::pilot_tick(InputFrame& in, float dt) {
    pilot_net_receive();
    for (float& t : eng.pilot_respawn_t_) t = std::max(0.0f, t - dt);
    pilot_keep_planes();
    // VIBE_TEST_PILOT=<frame>[,<auto>[,<plane>]]: into flyable aircraft <plane> (default 0; -1: the
    // parked one nearest the player) at that frame (tests). auto 2: it taxis from its stand onto the
    // runway (the end with more runway ahead), lines up and takes off as auto 1. auto 3: it starts in the AIR, 300 m over the
    // runway's middle at 90 m/s along it, gear up, and the controls are the player's (tests of the controller: VIBE_TEST_PAD).
    static int t_at = -1, t_auto = 0, t_plane = 0;
    static bool t_init = false;
    if (!t_init) { t_init = true; if (const char* s = std::getenv("VIBE_TEST_PILOT")) std::sscanf(s, "%d,%d,%d", &t_at, &t_auto, &t_plane); }
    if (t_at >= 0 && int(eng.frame_number_) == t_at && !pilot_flying() && eng.spacejet_) {
        SpacejetFlight* pick = nullptr; float bd = 1e30f;
        for (auto& f : eng.spacejet_->flights) {
            if (!f.flyable || f.dead || f.pilot != 0) continue;
            const float d = t_plane < 0 ? glm::distance(f.pos, eng.player_.position) : (f.plane == t_plane ? 0.0f : 1e30f);
            if (d < bd) { bd = d; pick = &f; }
        }
        if (pick) eng.player_.position = pick->pos - glm::cross(pick->fwd, pick->up) * 3.0f;
        const bool ok = pilot_use();
        if (ok && t_auto == 3) if (SpacejetFlight* af = pilot_plane()) {
            const float mx = 0.5f * (airfield::kRwyX0 + airfield::kRwyX1);
                        const char* tcl = std::getenv("VIBE_TEST_PILOT_CLIMB");      // VIBE_TEST_PILOT_CLIMB=<y0>,<y1>,<frames>: with VIBE_TEST_PILOT=<f>,3 the aircraft starts at height y0 and the test autopilot climbs evenly to y1 at ~90 m/s
            const float y0 = tcl ? float(std::atof(tcl)) : eng.sys<CarGroundSys>().car_ground(mx, airfield::kRwyZ) + 300.0f;
            af->fm.pos = af->pos = glm::vec3(mx, y0, airfield::kRwyZ);
            af->fm.fwd = af->fwd = glm::vec3(1.0f, 0.0f, 0.0f); af->fm.up = af->up = glm::vec3(0.0f, 1.0f, 0.0f);
            af->fm.vel = af->fm.fwd * 90.0f; af->fm.on_ground = false;
            eng.pilot_throttle_ = 0.8f; eng.pilot_gear_ = false;
            log::infof("[pilot] test: in the air, 300 m over the runway at 90 m/s - the controls are the player's");
        }
        log::infof("[pilot] test: boarding aircraft %d -> %d", pick ? pick->plane : -1, int(ok));
    }
    SpacejetFlight* f = pilot_plane();
    if (eng.pilot_id_ && !f) {                                   // (lost: it crashed, or went - the player is on foot again where it was)
        eng.pilot_id_ = 0; eng.pilot_view_roll_ = 0.0f;
    }
    if (!f) return;
    // ---- the controls ----
    const bool pad = in.using_pad;
    if (pad) { eng.pilot_stick_[0] = in.look_x; eng.pilot_stick_[1] = in.look_y; }
    else {
        const float k = 0.0035f;
        eng.pilot_stick_[0] = glm::clamp(eng.pilot_stick_[0] + float(in.mouse_dx) * k, -1.0f, 1.0f);
        eng.pilot_stick_[1] = glm::clamp(eng.pilot_stick_[1] + float(in.mouse_dy) * k, -1.0f, 1.0f);       // (mouse back: the nose up)
        const float spring = std::exp(-dt * 2.2f);
        eng.pilot_stick_[0] *= spring; eng.pilot_stick_[1] *= spring;
    }
    float thr_in = (in.fwd ? 1.0f : 0.0f) - (in.back ? 1.0f : 0.0f) + in.move_y;
    eng.pilot_throttle_ = glm::clamp(eng.pilot_throttle_ + thr_in * 0.45f * dt, 0.0f, 1.0f);
    const float yaw_in = glm::clamp((in.right ? 1.0f : 0.0f) - (in.left ? 1.0f : 0.0f) + in.move_x, -1.0f, 1.0f);
    if (in.reload && !eng.pilot_prev_gear_key_ && !f->fm.on_ground) eng.pilot_gear_ = !eng.pilot_gear_;
    if (f->fm.on_ground && !f->fm.belly) eng.pilot_gear_ = true;      // (on its belly the gear stays where it is: air_combat.cpp)
    eng.pilot_prev_gear_key_ = in.reload;
    // THE NEXT CAMERA: the middle mouse button, or the camera key (kPilotCams of them, pilot_after)
    if ((in.cam_key && !eng.pilot_prev_cam_key_) || (in.mid_mouse && !eng.pilot_prev_mid_)) eng.pilot_cam_ = (eng.pilot_cam_ + 1) % kPilotCams;
    eng.pilot_prev_cam_key_ = in.cam_key; eng.pilot_prev_mid_ = in.mid_mouse;
    // L: THE LIGHTS (2026-11-29, the owner: "enable 'l' lighting on aircraft" - as in a car): the
    // landing light under the nose, and the navigation lights - red on the left wing tip, green
    // on the right, white on the tail. (jeep.cpp pilot_landing_light, pilot_nav_lights)
    {
        const bool l = glfwGetKey(eng.window_->handle(), GLFW_KEY_L) == GLFW_PRESS;
        if (l && !eng.pilot_prev_l_) eng.pilot_lights_ = !eng.pilot_lights_;
        eng.pilot_prev_l_ = l;
        if (static const bool tl = std::getenv("VIBE_TEST_PILOT_LIGHTS") != nullptr; tl) eng.pilot_lights_ = true;
    }
    flight::Controls& c = f->fc;
    c.roll = eng.pilot_stick_[0]; c.pitch = eng.pilot_stick_[1]; c.yaw = yaw_in;
    c.throttle = eng.pilot_throttle_; c.afterburner = in.sprint && eng.pilot_throttle_ > 0.95f;
    c.brake = in.jump ? 1.0f : 0.0f; c.gear_down = eng.pilot_gear_;
    eng.sys<AirDefenceSys>().air_input(in, *f, dt);      // (the afterburner, flaps, the gun, bombs, flares, the controller's buttons: air_combat.cpp)
    // the test's autopilot: full power, rotate at take-off speed, gear up at 30 m, level off at 150 m
    // (auto 2: first the taxi from the stand - steered at a point on the runway's centre line, ~9 m/s -
    //  then, lined up on it, the same take-off along it)
    const int ta = t_auto == 3 ? 0 : t_auto;
    static int tx_phase = 0; static float tx_dir = 0.0f;
    bool taxiing = false;
    if (ta == 2 && f->fm.on_ground) {
        const glm::vec3 p = f->fm.pos;
        if (tx_dir == 0.0f) tx_dir = (p.x - airfield::kRwyX0) > (airfield::kRwyX1 - p.x) ? -1.0f : 1.0f;
        const float dz = std::abs(p.z - airfield::kRwyZ);
        const glm::vec3 fh = glm::normalize(glm::vec3(f->fm.fwd.x, 0.0f, f->fm.fwd.z) + glm::vec3(1e-5f));
        if (tx_phase == 0 && dz < 4.0f && fh.x * tx_dir > 0.97f) { tx_phase = 1; log::infof("[pilot] test: lined up at x %.0f, rolling", p.x); }
        const glm::vec3 aim(p.x + tx_dir * (tx_phase == 0 ? (dz > 25.0f ? 70.0f : 35.0f) : 150.0f), p.y, airfield::kRwyZ);
        const glm::vec3 to = glm::normalize(glm::vec3(aim.x - p.x, 0.0f, aim.z - p.z) + glm::vec3(1e-5f));
        const glm::vec3 rh = glm::cross(fh, glm::vec3(0.0f, 1.0f, 0.0f));
        c.yaw = glm::clamp(2.5f * std::atan2(glm::dot(to, rh), glm::dot(to, fh)), -1.0f, 1.0f);
        if (tx_phase == 0) {
            const float sp = glm::length(f->fm.vel);
            c.throttle = eng.pilot_throttle_ = sp < 8.0f ? 0.6f : 0.0f; c.afterburner = false;
            c.brake = sp > 11.0f ? 0.6f : 0.0f; c.roll = c.pitch = 0.0f;
            taxiing = true;
        }
    }
    if (ta && !taxiing) {
        const float sp = glm::length(f->fm.vel), h = f->fm.pos.y - eng.sys<CarGroundSys>().car_ground(f->fm.pos.x, f->fm.pos.z);
        c.throttle = eng.pilot_throttle_ = 1.0f; c.afterburner = h < 150.0f; c.brake = 0.0f; c.roll = 0.0f;
        c.pitch = f->fm.on_ground ? (sp > 1.15f * flight::stall_speed(flight::for_stand(f->plane)) ? 0.55f : 0.0f) : (h < 150.0f ? 0.25f : -0.1f * std::asin(glm::clamp(f->fm.fwd.y, -1.0f, 1.0f)) * 10.0f);
        if (h > 30.0f) eng.pilot_gear_ = c.gear_down = false;
        if (!f->fm.on_ground && ta == 2) c.yaw = 0.0f;
        if (aircraft::trainer(f->plane) && !f->fm.on_ground) flight::trainer_climb(f->fm, c, h);
    }
    // VIBE_TEST_PILOT_CLIMB=<y0>,<y1>,<frames>: with VIBE_TEST_PILOT=<frame>,3 the aircraft starts at height y0 (world y)
    // and the test autopilot climbs it evenly to y1 over that many frames at about 90 m/s, wings level (timing flights
    // through a band of heights, 2026-12-10)
    if (static const char* tcl = std::getenv("VIBE_TEST_PILOT_CLIMB"); tcl && t_auto == 3 && t_at >= 0) {      // VIBE_TEST_PILOT_CLIMB=<y0>,<y1>,<frames>: with VIBE_TEST_PILOT=<f>,3 the test autopilot climbs evenly from y0 to y1 at ~90 m/s
        static const glm::vec3 cl = [] { glm::vec3 v(100.0f, 500.0f, 6000.0f); std::sscanf(std::getenv("VIBE_TEST_PILOT_CLIMB"), "%f,%f,%f", &v.x, &v.y, &v.z); return v; }();
        const float fr = std::max(cl.z, 1.0f);
        const float k = glm::clamp((float(eng.frame_number_) - float(t_at)) / fr, 0.0f, 1.0f);
        const float sp = std::max(glm::length(f->fm.vel), 1.0f);
        const float want_vy = (k < 1.0f ? (cl.y - cl.x) / fr * 60.0f : 0.0f) + 0.5f * (glm::mix(cl.x, cl.y, k) - f->fm.pos.y);
        const float gamma_want = std::asin(glm::clamp(want_vy / sp, -0.3f, 0.3f));
        const float gamma = std::asin(glm::clamp(f->fm.vel.y / sp, -1.0f, 1.0f));
        c.pitch = glm::clamp(3.0f * (gamma_want - gamma), -0.6f, 0.6f);
        c.roll = 0.0f; c.yaw = 0.0f; c.afterburner = false; c.brake = 0.0f;
        c.throttle = eng.pilot_throttle_ = glm::clamp(0.7f + 0.05f * (90.0f - sp), 0.2f, 1.0f);
        eng.pilot_gear_ = c.gear_down = false;
    }
    // VIBE_TEST_PILOT_ROLL=<frame>,<stick>,<frames>: from that frame the roll stick is held that far over (-1 .. 1) for that many frames -
    // a roll flown under the test autopilot (video captures of the flown aircraft)
    if (static const char* trl = std::getenv("VIBE_TEST_PILOT_ROLL"); trl) {      // VIBE_TEST_PILOT_ROLL=<frame>,<stick>,<frames>: the test autopilot holds the roll stick over for that long
        static const glm::vec3 rl = [] { glm::vec3 v(0.0f, 1.0f, 90.0f); std::sscanf(std::getenv("VIBE_TEST_PILOT_ROLL"), "%f,%f,%f", &v.x, &v.y, &v.z); return v; }();
        if (float(eng.frame_number_) >= rl.x && float(eng.frame_number_) < rl.x + rl.z) c.roll = glm::clamp(rl.y, -1.0f, 1.0f);
    }
    if (aircraft::trainer(f->plane)) {
        eng.pilot_gear_ = c.gear_down = true;
        c.afterburner = false;
    }
    if (static const bool tp = std::getenv("VIBE_TEST_PAD") != nullptr; tp && eng.frame_number_ % 30 == 0)      // (the synthetic controller's test: what the aircraft made of it - window.cpp)
        log::infof("[pad] aircraft: stick pitch %+.2f roll %+.2f rudder %+.2f throttle %.2f afterburner %d brakes %.0f gear %s lights %d view %d -> %.0f km/h, %.0f m up, nose %+.0f deg, bank %+.0f deg",
                   double(c.pitch), double(c.roll), double(c.yaw), double(c.throttle), int(c.afterburner), double(c.brake), c.gear_down ? "down" : "up", int(eng.pilot_lights_), eng.pilot_cam_,
                   double(glm::length(f->fm.vel) * 3.6f), double(f->fm.pos.y - eng.sys<CarGroundSys>().car_ground(f->fm.pos.x, f->fm.pos.z)),
                   double(glm::degrees(std::asin(glm::clamp(f->fm.fwd.y, -1.0f, 1.0f)))),
                   double(glm::degrees(std::asin(glm::clamp(glm::dot(glm::normalize(glm::cross(f->fm.fwd, f->fm.up)), glm::vec3(0.0f, -1.0f, 0.0f)), -1.0f, 1.0f)))));
    // the player's own body does nothing while flying
    in.fwd = in.back = in.left = in.right = in.jump = in.sprint = in.crawl = false;
    in.move_x = in.move_y = 0.0f; in.look_x = in.look_y = 0.0f;
    in.mouse_dx = in.mouse_dy = 0.0;
    in.fire = in.fire_held = in.alt_fire_held = false;
    in.cam_key = false; in.fly_key = false; in.reload = false;
}

void PilotSys::pilot_fly(SpacejetFlight& f, float dt) {
    const uint32_t my = pilot_my_id(eng.net_);
    const bool mine = f.owner == 0 || f.owner == my;
    if (!mine) {
        // ANOTHER MACHINE'S: towards its last state, carried on along its velocity since (mode_t: the age)
        const glm::vec3 want = f.fm.pos + f.fm.vel * std::min(f.mode_t, 0.5f);
        const float k = 1.0f - std::exp(-dt * 12.0f);
        if (f.mode_t < 0.5f) f.pos += f.fm.vel * dt;                                   // (it flies on by itself: the blend only mends the error, or it trailed 20 m behind at 250 m/s)
        if (glm::distance(f.pos, want) > 50.0f) f.pos = want; else f.pos += (want - f.pos) * k;
        f.fwd = glm::normalize(glm::mix(f.fwd, f.fm.fwd, k));
        f.up = glm::normalize(glm::mix(f.up, f.fm.up, k));
        f.up = glm::normalize(f.up - f.fwd * glm::dot(f.up, f.fwd));
        f.speed = glm::length(f.fm.vel);
        f.gear_up += glm::clamp((f.fc.gear_down ? 0.0f : 1.0f) - f.gear_up, -dt / 3.0f, dt / 3.0f);
        f.turn_g = 0.0f;
        return;
    }
    // THIS MACHINE'S: flown by its player, or standing (and settling) where it was left
    if (f.pilot != 1) { f.fc.throttle = 0.0f; f.fc.afterburner = false; f.fc.brake = 1.0f; f.fc.roll = f.fc.pitch = f.fc.yaw = 0.0f; f.fc.gear_down = true; }
    if (f.pilot != 1 && f.fm.on_ground && glm::length(f.fm.vel) < 0.05f) {        // (standing: nothing to work out)
        f.speed = 0.0f; f.turn_g = 0.0f; f.gear_up = f.fm.belly ? 1.0f : 0.0f;
        return;
    }
    flight::Airframe a = flight::for_stand(f.plane);
    a.gear_h = (eng.spacejet_ ? eng.spacejet_->half_h : 0.6f) * f.scale + 0.02f;
    { glm::vec3 p, fw; float gh; if (eng.sys<AirfieldSys>().airfield_flyable_place(std::max(f.plane, 0), p, fw, gh)) a.gear_h = gh; }
    const float wl0 = eng.rt_.water_level;
    flight::Ground g;
    g.height = [this, wl0](float x, float z) { return std::max(eng.sys<CarGroundSys>().car_ground(x, z), wl0 + water_level_off(x, z)); };
    g.water = [this, wl0](float x, float z) { return eng.sys<CarGroundSys>().car_ground(x, z) < wl0 + water_level_off(x, z) - 0.05f; };
    eng.sys<AirDefenceSys>().air_airframe(f, a);         // (its damage, the flaps, the gear's travel: air_combat.cpp)
    const int n = std::max(1, int(std::ceil(dt * 120.0f)));
    for (int i = 0; i < n && !f.fm.crashed; ++i) flight::step(f.fm, f.fc, a, g, dt / float(n));
    // VIBE_TEST_PILOT_PATH=<m/s>[,<rad/s>];<h1>,<h2>,..;x,z[,h];x,z[,h];..: the flown aircraft is carried round the points (a closed
    // circuit) once at each height over the sea's level, turning at most 1 rad/s; a `[path]` line says the frame each
    // lap starts, and the run ends after the last (timing flights over the same places at several heights, 2026-12-11).
    // With <rad/s> it is flown there as an aircraft flies (engine/flown_path.h): banked at most as a turn that fast asks, round each corner onto the next leg; h: that height on the way to the point (the film)
    if (static const char* tpp = std::getenv("VIBE_TEST_PILOT_PATH"); tpp && f.pilot != 0) {      // VIBE_TEST_PILOT_PATH=<m/s>;<h1>,<h2>,..;x,z;x,z;..: the flown aircraft does the circuit once at each height; [path] lines; the run ends after the last lap
        static float v = 120.0f, yaw = 0.0f, most = 0.0f; static flown::State air; static std::vector<float> hs; static std::vector<glm::vec3> pts;      // (z: the height on the way to that point, over the sea; 0: the lap's)
        static int lap = -1, wp = 0; static glm::vec3 at(0.0f);      // (its own place: the flight model has moved the aircraft already this step)
        if (lap < 0) {
            v = float(std::atof(tpp));
            const char* c = std::strchr(tpp, ';');
            if (const char* m = std::strchr(tpp, ','); m && c && m < c) most = float(std::atof(m + 1));
            if (c) for (const char* s = c + 1; *s && *s != ';';) { hs.push_back(float(std::atof(s))); while (*s && *s != ',' && *s != ';') ++s; if (*s == ',') ++s; }
            for (c = c ? std::strchr(c + 1, ';') : nullptr; c; c = std::strchr(c + 1, ';')) { glm::vec3 p(0.0f); if (std::sscanf(c + 1, "%f,%f,%f", &p.x, &p.y, &p.z) >= 2) pts.push_back(p); }
            if (!hs.empty() && pts.size() >= 2) {
                lap = 0; at = glm::vec3(pts[0].x, eng.rt_.water_level + (pts[0].z > 0.0f ? pts[0].z : hs[0]), pts[0].y); wp = 1;
                yaw = std::atan2(pts[1].x - pts[0].x, -(pts[1].y - pts[0].y)); air.pos = at; air.heading = yaw;
                log::infof("[path] lap 0 at %.0f m starts at frame %llu", double(hs[0]), static_cast<unsigned long long>(eng.frame_number_));
            }
        }
        if (lap >= 0 && lap < int(hs.size())) {
            const glm::vec3 p = at;
            const glm::vec2 d = glm::vec2(pts[size_t(wp)]) - glm::vec2(p.x, p.z);
            const flown::Limits lim{ v, std::atan(v * most / flown::kG) };
            const glm::vec3 after = pts[size_t(wp + 1) % pts.size()], here = pts[size_t(wp)];
            const float corner = most > 0.0f ? flown::wrap(std::atan2(after.x - here.x, -(after.y - here.y)) - std::atan2(d.x, -d.y)) : 0.0f;
            if (glm::length(d) < (most > 0.0f ? std::max(flown::lead(lim, corner), 60.0f) : 260.0f)) {
                if (wp == 0) {
                    if (++lap >= int(hs.size())) { log::infof("[path] done at frame %llu", static_cast<unsigned long long>(eng.frame_number_)); eng.opts_.max_frames = int(eng.frame_number_) + 3; }
                    else log::infof("[path] lap %d at %.0f m starts at frame %llu", lap, double(hs[size_t(lap)]), static_cast<unsigned long long>(eng.frame_number_));
                }
                wp = (wp + 1) % int(pts.size());
            }
            float turn = std::atan2(d.x, -d.y) - yaw;
            while (turn > 3.14159265f) turn -= 6.2831853f;
            while (turn < -3.14159265f) turn += 6.2831853f;
            yaw += glm::clamp(turn, -1.0f * dt, 1.0f * dt);
            const float own = pts[size_t(wp)].z, hy = eng.rt_.water_level + (own > 0.0f ? own : hs[size_t(std::min(lap, int(hs.size()) - 1))]);
            if (most > 0.0f) {
                const glm::vec3 to = pts[size_t(wp)];
                flown::step(air, glm::vec3(to.x, hy, to.y), lim, dt);
                at = air.pos; f.fm.pos = at; f.fm.vel = air.vel; f.fm.fwd = air.fwd; f.fm.up = air.up; f.fm.g_load = air.n;
                f.fc.roll = air.aileron; f.fc.pitch = air.elevator;      // (its surfaces work as it is flown)
            } else {
                const float vy = glm::clamp((hy - p.y) * 0.5f, -80.0f, 80.0f);
                const glm::vec3 vel(std::sin(yaw) * v, vy, -std::cos(yaw) * v);
                at = p + vel * dt; f.fm.pos = at; f.fm.vel = vel; f.fm.fwd = glm::normalize(vel);
                f.fm.up = glm::normalize(glm::cross(glm::cross(f.fm.fwd, glm::vec3(0.0f, 1.0f, 0.0f)), f.fm.fwd));
            }
            f.fm.on_ground = false; f.fm.crashed = false;
        }
    }
    // what stands in the way: the world's boxes (buildings, the castle, the airfield's structures)
    if (!f.fm.crashed && glm::length(f.fm.vel) > 12.0f) {
        auto inside = [&](const collision::AABB& b) {
            const glm::vec3 p = f.fm.pos;
            return p.x > b.min.x && p.x < b.max.x && p.z > b.min.z && p.z < b.max.z && p.y > b.min.y && p.y < b.max.y;
        };
        for (const auto& b : eng.world_.aabbs) if (inside(b)) { f.fm.crashed = true; break; }
        if (!f.fm.crashed) for (const auto& b : eng.sys<PackagesSys>().pkg_colliders()) if (inside(b)) { f.fm.crashed = true; break; }
        if (!f.fm.crashed && eng.sys<RoadFurnitureSys>().power_wire_hit(f.fm.pos, 3.0f)) f.fm.crashed = true;       // (a power line's conductors: power_lines.cpp)
    }
    eng.sys<AirDefenceSys>().air_after_fly(f, dt);       // (a belly's scrape, shot down: air_combat.cpp)
    f.pos = f.fm.pos; f.fwd = f.fm.fwd; f.up = f.fm.up;
    f.speed = glm::length(f.fm.vel);
    f.turn_g = std::max(0.0f, f.fm.g_load - 1.0f);
    f.gear_up += glm::clamp((f.fc.gear_down ? 0.0f : 1.0f) - f.gear_up, -dt / 3.0f, dt / 3.0f);
    if (f.fm.crashed && !f.dead) {
        // THE CRASH: the blast where it went in, more along its way; the pilot thrown clear (the blast hurts)
        eng.sys<SmokeSys>().spawn_explosion(f.pos, 2.3f, true);
        glm::vec3 hv(f.fm.vel.x, 0.0f, f.fm.vel.z);
        const glm::vec3 hd = glm::length(hv) > 1.0f ? glm::normalize(hv) : f.fwd;
        for (int k = 1; k <= 2; ++k) {
            glm::vec3 p = f.pos + hd * (9.0f * float(k));
            p.y = eng.sys<CarGroundSys>().car_ground(p.x, p.z);
            eng.pending_booms_.push_back({ p, 1.0f, true, 0.3f * float(k) });
        }
        log::infof("[pilot] aircraft %d crashed at (%.0f, %.0f, %.0f), %.0f m/s, coming down at %.1f m/s", f.plane, f.pos.x, f.pos.y, f.pos.z, f.speed, double(f.fm.impact));
        if (f.pilot == 1) {
            glm::vec3 out = f.pos - hd * 6.0f;
            out.y = eng.sys<CarGroundSys>().car_ground(out.x, out.z) + 1.2f;
            eng.player_.position = out; eng.player_.velocity = glm::vec3(0.0f); eng.prev_player_position_ = out;
            eng.pilot_id_ = 0; eng.pilot_view_roll_ = 0.0f;
        }
        if (pilot_online(eng.net_) && f.plane >= 0) {
            net::PlaneState s; s.plane = uint8_t(f.plane); s.flags = net::kPlaneCrashed;
            for (int k = 0; k < 3; ++k) { s.p[k] = f.pos[k]; s.fwd[k] = f.fwd[k]; s.up[k] = f.up[k]; }
            eng.net_->send_plane(s);
        }
        f.dead = true; f.hidden = false;
        if (f.plane >= 0 && f.plane < net::kMaxPlanes) eng.pilot_respawn_t_[f.plane] = kRespawn;
    }
}

// THE ENGINE'S SOUND (2026-11-30). An aircraft somebody sits in has a jet engine that is
// synthesised as it sounds (engine/jet_synth.h, 2026-12-07: the inlet's compressor whine, fan tone
// and buzz-saw forward, the exhaust's roar, turbine tone, crackle and afterburner aft, hiss and core
// rumble all round, each by the power) - the player's own and one another player flies alike,
// through the world's sounds (engine/world_sound.h): from outside it has its distance, direction,
// Doppler and what is in the way; the player's own is in the middle, duller from inside the
// cockpit. Its N1: idle at 22 %, full throttle 100 %, spooled as a jet's (jet_roar.h spool_step:
// ~4 s up, ~3 s down). Left by its pilot it runs down (~10 s), and is let go when it stands.
// VIBE_LOG_PILOT=1 tells it.
namespace {
struct AircraftVoice : JetSynth {
    AircraftVoice(uint32_t id, bool trainer) : JetSynth(id), prop(trainer), piston(id) {}
    const bool prop;
    TrainerSound piston;
    std::atomic<float> airspeed{0};
    std::atomic<bool> in_trainer{false};
    size_t read(float* out, size_t frames) {
        if (!prop) return JetSynth::read(out, frames);
        const TrainerSound::View view{airspeed.load(std::memory_order_relaxed), aim.load(std::memory_order_relaxed),
                                      in_trainer.load(std::memory_order_relaxed)};
        piston.render(out, frames, want.load(std::memory_order_relaxed), float(kRate), view);
        now.store(piston.rpm / aircraft::kTrainerMaxRpm, std::memory_order_relaxed);
        return frames;
    }
};
struct JetVoice { std::unique_ptr<AircraftVoice> syn; uint32_t snd = 0; bool seen = false; glm::vec3 at{0.0f}, vel{0.0f}; };
std::unordered_map<uint32_t, JetVoice> g_jet_voices;
std::unique_ptr<RoadSynth> g_air;       // the air past the flown aircraft (lives to the end: the audio thread reads it)
uint32_t g_air_snd = 0;
size_t jet_read(void* user, float* out, size_t frames) { return static_cast<AircraftVoice*>(user)->read(out, frames); }
// A jet carries: full loudness within 30 m, heard to 3 km (less by its power and on the ground:
// jet_roar.h level_factor). Its whine does not: the air takes the highs (the cut-off is halved
// every 100 m - 5.5 kHz at 100 m, 2.8 kHz at 300 m, 1 kHz at 1 km), so from far off it is a rumble. (2026-11-30, "some cars have really high pitch sound
// when from the outside": the cars' live engines measured the same as their loops; what was
// new and high was this - the jets the game flies, bright to 600 m a halving and at level 4,
// whined at 3 - 4 kHz from a kilometre off as loud as a car beside the listener, and only the
// cabin's low-pass hid it.)
// (2026-12-01: its loudness by the jets' physical level - engine/jet_roar.h "HOW LOUD": the air's
// loss a metre is that curve's, ref its kRef; the highs still go as before, by the low-pass.)
// The trainer has its own near field and carries less far than a jet.
constexpr sound_space::Shape kTrainerShape{16.f, 10500.f, 1450.f, .006f, 105.f};
constexpr sound_space::Shape kJetShape{ jet_roar::kRef, 11000.0f, 3000.0f, jet_roar::kAirDbPerM, 100.0f };      // (2026-12-07: the highs halved every 100 m, not 140 - an idling jet 500 m off kept its 4 kHz whine; now 1.8 kHz at 500 m, 1 kHz at 1 km)
float g_jet_duck = 1.0f;                // the rest of the mix under loud jets (AudioEngine::set_duck), followed
float g_jets_db = -120.0f;              // the jets together, as the curve has them (dBFS)
// JETS HEARD FROM AFAR (2026-12-01, engine/jet_roar.h): every aircraft in the air, its track (for the
// moment its sound left), where it is heard from, its share of the recordings' roar, and the roar's voice.
struct JetHeard {
    jet_roar::Track track;
    bool live = false, own = false, runs = false;
    glm::vec3 now{0.0f}, p{0.0f}, v{0.0f};          // where it is; where it is heard from and its velocity then
    float tau = 0.0f, agl = 0.0f, d = 0.0f, thr = 1.0f;
    float n1 = -1.0f, ab = 0.0f, heard_db = -120.0f, aim = 0.0f, aim_db = 0.0f;  // its engine's spool (jet_roar.h spool_step), afterburner, how loud it is heard (heard_dbfs + aim_db), cos(nose, listener), the direction's dB
    float share = -1.0f, duck = 1.0f;               // the roar's share (followed); under a recorded pass
    std::unique_ptr<jet_roar::RoarStream> roar; uint32_t snd = 0; float fade = 0.0f;
    float syn_gain = 0.0f, syn_out = 0.0f, roar_gain = 0.0f, roar_out = 0.0f, refl_ms = 0.0f, refl_g = 0.0f;
    bool pass = false;
};
std::unordered_map<uint32_t, JetHeard> g_heard;
std::vector<float> g_roar_loop;                     // (lives to the end: the roar streams read it)
bool g_roar_tried = false;
double g_heard_clock = 0.0;
size_t roar_read(void* user, float* out, size_t frames) { return static_cast<jet_roar::RoarStream*>(user)->read(out, frames); }
double dbfs(float rms) { return rms > 1.0e-6f ? 20.0 * std::log10(double(rms)) : -120.0; }

// The GH-08s are flown by the charter (npc/charter.h), not in the fighter flight
// list. Keep the two stream addresses stable until stream_stop completes.
struct RegionalAudio {
    struct Voice {
        RegionalFan fan;
        std::atomic<float> n1{0}, aim{0}, reverse{0}, auxiliary{0};
        uint32_t sound = 0;
        explicit Voice(uint32_t seed) : fan(seed) {}
        static size_t read(void* user, float* out, size_t frames) {
            auto& v = *static_cast<Voice*>(user);
            constexpr auto order = std::memory_order_relaxed;
            v.fan.render(out,frames,{v.n1.load(order),v.aim.load(order),
                                     v.reverse.load(order),v.auxiliary.load(order)});
            return frames;
        }
    };
    Voice voices[2]{Voice{4103},Voice{8729}};
    RegionalPower power;
    void stop(WorldSound* world) {
        for (auto& v : voices) {
            if (world && v.sound) world->stream_stop(v.sound);
            v.sound=0;
        }
        power={};
    }
    void tick(WorldSound& world, const npc::Regional* flight, glm::vec3 eye, float dt, bool log_mix) {
        if (!flight || flight->phase==npc::Regional::Away) {
            if (power.live) stop(&world);
            return;
        }
        power.step(*flight,dt);
        constexpr sound_space::Shape shape{20.f,11500.f,2900.f,.0045f,125.f};
        const bool cabin = flight->passenger || flight->aboard(eye);
        for (int i=0;i<2;++i) {
            const auto& engine=power.engine[i];
            auto& v=voices[i];
            const float aux = i==0 ? power.apu : 0.f;
            const float distance = glm::distance(eye,engine.at);
            // The auxiliary unit, a rolling jet and takeoff thrust carry
            // progressively farther. Fade before surrendering the slot.
            const float reach=160.f+2740.f*npc::Regional::ease((engine.n1-.10f)/.75f);
            const float attenuation=npc::Regional::ease((reach-distance)/(.25f*reach));
            // Keep the spools advancing while inaudible, but release both
            // mixer slots out of range and the unused engine at the gate.
            if (distance>reach+50 || (engine.n1<.007f && aux<.004f)) {
                if (v.sound) world.stream_stop(v.sound);
                v.sound=0;
                continue;
            }
            if (!v.sound && distance>=reach) continue;
            const float aim=glm::dot(power.forward,eye-engine.at)/std::max(.1f,distance);
            constexpr auto order = std::memory_order_relaxed;
            v.n1.store(engine.n1,order);
            v.aim.store(aim,order);
            v.reverse.store(power.reverse,order);
            v.auxiliary.store(aux,order);
            if (!v.sound) {
                v.fan=RegionalFan(i ? 8729u : 4103u,engine.n1);
                v.sound=world.stream_start(i ? "GH-08 right" : "GH-08 left",Voice::read,&v,RegionalFan::rate,shape);
                if (!v.sound) continue;
            }
            const auto heard=world.stream_update(v.sound,engine.at,engine.velocity,
                                                 cabin ? .58f : 1.26f*attenuation,cabin ? 1650.f : 0.f);
            if (log_mix)
                log::infof("[regional-audio] %s phase %d speed %.1f m/s N1 %.1f%% rpm %.0f aux %.2f distance %.1f m out %.1f dBFS",
                           i ? "right" : "left",int(flight->phase),double(power.speed),double(engine.n1*100),
                           double(engine.n1*RegionalFan::maxRpm),double(aux),double(distance),dbfs(heard.out_rms));
        }
    }
};
RegionalAudio g_regional_audio[npc::CharterLine::kJets];
}  // namespace

void PilotSys::pilot_audio_stop() {
    for (auto& a : g_regional_audio) a.stop(eng.world_sound_.get());
    if (eng.world_sound_) for (auto& kv : g_jet_voices) eng.world_sound_->stream_stop(kv.second.snd);
    if (eng.world_sound_ && g_air_snd) eng.world_sound_->stream_stop(g_air_snd);
    g_air_snd = 0;
    g_jet_voices.clear();
    if (eng.world_sound_) for (auto& kv : g_heard) if (kv.second.snd) eng.world_sound_->stream_stop(kv.second.snd);
    g_heard.clear();
}

void PilotSys::pilot_audio_tick(float dt) {
    if (!eng.audio_ || !eng.audio_->ok() || !eng.world_sound_ || !eng.spacejet_) return;
    for (auto& kv : g_jet_voices) kv.second.seen = false;
    bool own_seen = false;
    // The aircraft the game flies itself: the nearest three within 3 km have an engine too (one
    // that has a voice counts as a little nearer: two equally far do not take it in turn).
    static const bool recorded = std::getenv("VIBE_JET_RECORDED") != nullptr;
    const glm::vec3 eye = eng.player_.eye_position();
    for (int k = 0; k < npc::CharterLine::kJets; ++k)
        g_regional_audio[k].tick(*eng.world_sound_, globe::current().home ? &eng.sys<CharterSys>().line.jet[k] : nullptr,
                                 eye, dt, p_log() && eng.frame_number_ % 120 == 0);
    // JETS HEARD FROM AFAR (engine/jet_roar.h). First, for every aircraft in the air: its track, where
    // its sound heard now left from (the moment found in the track), its height over the ground there,
    // and its share of the recordings' roar, followed. VIBE_NO_JET_ROAR=1: the engine alone, as before.
    static const bool no_roar = recorded || std::getenv("VIBE_NO_JET_ROAR") != nullptr;
    static const float mix_log_every = [] { const char* e = std::getenv("VIBE_LOG_JET_MIX"); return e ? std::max(0.25f, float(std::atof(e))) : 0.0f; }();
    // (the loop is made off the game thread - three files decoded, ~60 ms - and taken when it is ready;
    //  until then the engine alone)
    static std::future<std::vector<float>> roar_job;
    if (!g_roar_tried && !no_roar) {
        g_roar_tried = true;
        AudioEngine* au = eng.audio_.get();
        roar_job = std::async(std::launch::async, [au] {
            jobs::Background bg;
            const auto t0 = std::chrono::steady_clock::now();
            std::vector<std::vector<float>> clips;
            for (ClipID c : { ClipID::JetFlyby1, ClipID::JetFlyby2, ClipID::JetFlyby3 }) clips.push_back(au->clip_pcm(c, jet_roar::RoarStream::kRate));
            jet_roar::RoarLoopInfo info;
            std::vector<float> loop = jet_roar::build_roar_loop(clips, { 3.70f, 6.60f, 3.50f }, jet_roar::RoarStream::kRate, &info);       // (the passes' loudest moments: spacejets.cpp kClips)
            log::infof("[jet-mix] the roar loop from the recorded passes: %d parts, %.1f s, rms %.3f (%.1f dBFS); made in %.0f ms (in the background)",
                       info.parts, double(info.seconds), double(info.rms), dbfs(info.rms),
                       std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            return loop;
        });
    }
    if (roar_job.valid() && roar_job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) g_roar_loop = roar_job.get();
    g_heard_clock += double(dt);
    const float ear_gh = std::max(eng.sample_terrain_height(eye.x, eye.z), eng.rt_.water_level), ear_agl = eye.y - ear_gh;
    for (auto& kv : g_heard) kv.second.live = false;
    float jets_e = 0.0f;                                  // (the jets' energy together, as the curve has them)
    for (const auto& f : eng.spacejet_->flights) {
        if (f.dead || f.destroying) continue;
        JetHeard& J = g_heard[f.id];
        J.live = true; J.own = f.id == eng.pilot_id_; J.now = f.pos; J.syn_gain = J.syn_out = 0.0f;
        J.runs = (!f.flyable && (f.taxi < 0 || f.taxi_engine)) || f.pilot != 0;      // (a parked aircraft of npc/taxi.h: silent until it starts up)
        J.thr = std::clamp(std::max(f.thr, f.fc.throttle), 0.0f, 1.0f);
        {   // THE SPOOL (2026-12-07): N1 follows the throttle slowly, a shut-down engine runs down. A parked aircraft
            // whose engine is off is at 0 from the start: silent.
            const float want_n1 = J.runs ? jet_roar::n1_for_throttle(J.thr) : 0.0f;
            J.n1 = J.n1 < 0.0f ? want_n1 : jet_roar::spool_step(J.n1, want_n1, dt);
            J.ab = J.runs ? std::clamp(std::max(f.ab, f.fc.afterburner ? 1.0f : 0.0f), 0.0f, 1.0f) : 0.0f;
        }
        const glm::vec3 vel = f.flyable ? f.fm.vel : f.fwd * f.speed;
        J.track.push(g_heard_clock, f.pos, vel);
        if (J.own || !J.track.heard(g_heard_clock, eye, J.p, J.v, J.tau)) { J.p = f.pos; J.v = vel; J.tau = 0.0f; }
        J.agl = J.p.y - std::max(eng.sample_terrain_height(J.p.x, J.p.z), eng.rt_.water_level);
        J.d = glm::distance(J.p, eye);
        J.aim = glm::dot(glm::normalize(f.fwd), (eye - J.p) / std::max(J.d, 0.1f));
        J.aim_db = jet_layers::aim_db(std::max(J.n1, 0.0f), J.ab, J.aim);      // (the inlet forward, the exhaust aft: jet_synth.h)
        J.heard_db = jet_roar::heard_dbfs(J.d, J.n1, J.ab, J.agl, ear_agl) + J.aim_db;
        float want = jet_roar::roar_share(J.agl, J.d);
        if (aircraft::trainer(f.plane) || no_roar || g_roar_loop.empty() || !J.runs || (J.own && eng.pilot_cam_ == 0)) want = 0.0f;      // (from the cockpit: its own engine)
        J.share = J.share < 0.0f ? want : J.share + (want - J.share) * (1.0f - std::exp(-dt / jet_roar::kFollowS));
        J.pass = f.snd_voice != 0 && eng.world_sound_->voice_playing(f.snd_voice);
        J.duck += ((J.pass ? jet_roar::kPassDuck : 1.0f) - J.duck) * (1.0f - std::exp(-dt / 0.8f));
        if (J.n1 > 0.02f && !J.own && !aircraft::trainer(f.plane)) jets_e += std::pow(10.0f, J.heard_db / 10.0f) * jet_roar::audible(J.heard_db);      // (by its power and the ground: an idling jet on the ground is not a jet overhead)
    }
    // THE KNEE ON THE JETS TOGETHER (jet_roar.h group_knee: every jet alike), and LOUDNESS MASKING: jets
    // this loud duck the rest of the mix (duck_db; in 0.25 s, back over 1.5 s); every jet layer gives its
    // level x 1/duck, so the jets alone keep theirs.
    const float jets_raw_db = jets_e > 0.0f ? 10.0f * std::log10(jets_e) : -120.0f;
    g_jets_db = jet_roar::knee_db(jets_raw_db);
    jet_roar::live.knee = jet_roar::group_knee(jets_raw_db);
    {
        const float want = jet_roar::db_to_amp(jet_roar::duck_db(g_jets_db));
        g_jet_duck += (want - g_jet_duck) * (1.0f - std::exp(-dt / (want < g_jet_duck ? 0.25f : 1.5f)));
        float talk_world_duck();      // (people/talk.cpp: a talk lowers the world a little)
        eng.audio_->set_duck(g_jet_duck * talk_world_duck() * jingle::tick(*eng.audio_, dt) * eng.sys<StorySys>().story_duck());      // (engine/jingle.h: the signature tune's frame, and the world 6 dB down under "busted")
    }
    const float undo_duck = 1.0f / std::max(eng.audio_->duck(), 0.05f);
    jet_roar::live.undo_duck = undo_duck;
    const float jets_gain = jet_roar::live.knee * undo_duck;
    // The engines' voices: the three LOUDEST as heard (jet_roar.h heard_dbfs: power, distance, the ground), not
    // the nearest - an idling jet on the apron 900 m off does not take a voice from one taking off 2 km away.
    // (one with a voice counts 1.5 dB louder: two alike do not take it in turn; one that is mostly the
    //  recordings' roar - high up, far off - counts quieter: the engine's voices go to the low and close)
    uint32_t ai[3] = { 0, 0, 0 }; float ai_d[3] = { 1.0e9f, 1.0e9f, 1.0e9f };
    if (!recorded)
        for (const auto& f : eng.spacejet_->flights) {
            if (f.flyable || f.dead || f.destroying || f.hidden) continue;
            const JetHeard& J = g_heard[f.id];
            if (J.n1 <= 0.02f || jet_roar::audible(J.heard_db) <= 0.0f) continue;      // (shut down and run down, or too far to hear)
            float d = -J.heard_db - (g_jet_voices.count(f.id) ? 1.5f : 0.0f) + 12.0f * std::max(J.share, 0.0f);
            uint32_t id = f.id;
            for (int k = 0; k < 3; ++k) if (d < ai_d[k]) { std::swap(d, ai_d[k]); std::swap(id, ai[k]); }
        }
    for (auto& f : eng.spacejet_->flights) {
        if (f.dead || f.destroying) continue;
        const bool flown_by_game = !f.flyable;
        if (flown_by_game && f.id != ai[0] && f.id != ai[1] && f.id != ai[2]) continue;
        const bool runs = (flown_by_game && (f.taxi < 0 || f.taxi_engine)) || f.pilot != 0;
        auto it = g_jet_voices.find(f.id);
        if (it == g_jet_voices.end()) {
            if (!runs) continue;                        // (it stands, nobody in it: no engine runs)
            JetVoice v;
            v.syn = std::make_unique<AircraftVoice>(f.id, aircraft::trainer(f.plane));
            v.snd = eng.world_sound_->stream_start(v.syn->prop ? "trainer" : "jet", jet_read, v.syn.get(), JetSynth::kRate,
                                               v.syn->prop ? kTrainerShape : kJetShape);
            if (!v.snd) continue;
            it = g_jet_voices.emplace(f.id, std::move(v)).first;
            if (p_log()) log::infof("[pilot] aircraft %d: its engine starts (synthesised)", f.plane);
        }
        JetVoice& v = it->second;
        v.seen = true;
        const bool own = f.id == eng.pilot_id_;
        JetHeard& J = g_heard[f.id];
        if (v.syn->prop) {
            // The radial sits ahead of the cockpit. Use the actual camera's
            // bearing from the nose, including the side, tail and forward views.
            const glm::vec3 forward = glm::normalize(f.fwd);
            v.at = J.p + forward * 2.1f;
            v.vel = J.v;
            const float distance = glm::distance(eye, v.at);
            const float aim = glm::dot(forward, eye - v.at) / std::max(distance, .1f);
            const bool inside = own && eng.pilot_cam_ == 0;
            v.syn->aim.store(aim, std::memory_order_relaxed);
            v.syn->airspeed.store(glm::length(J.v), std::memory_order_relaxed);
            v.syn->in_trainer.store(inside, std::memory_order_relaxed);
            v.syn->want.store(runs ? f.fc.throttle : -1.f, std::memory_order_relaxed);
            // Attached cameras move with the plane. Other listeners get full
            // world propagation, Doppler, obstruction and distance falloff.
            const float level = inside ? 1.18f : own ? 1.52f / (1.f + .018f * distance) : 1.48f;
            const float hz = inside ? 5400.f : own ? 10500.f : 0.f;
            const auto heard = eng.world_sound_->stream_update(v.snd, v.at, v.vel, level, hz);
            J.syn_gain = heard.gain;
            J.syn_out = heard.out_rms;
            const float rpm = v.syn->now.load(std::memory_order_relaxed) * aircraft::kTrainerMaxRpm;
            if (p_log() && eng.frame_number_ % 120 == 0)
                log::infof("[pilot] trainer %d %s: %.0f rpm, %.0f m/s, aim %+.2f, %.1f dBFS",
                           f.plane, inside ? "cockpit" : "exterior", double(rpm), double(glm::length(J.v)),
                           double(aim), dbfs(heard.out_rms));
            if (!runs && rpm < 40.f) v.seen = false;
            continue;
        }
        // The jets are heard from the tail, where the sound left.
        // (its spool, afterburner and the direction it is heard in - the inlet's whine forward, the exhaust's roar
        //  aft: jet_synth.h. From the cockpit: beside the intakes)
        v.syn->want.store(std::max(J.n1, 0.0f), std::memory_order_relaxed);
        v.syn->burner.store(J.ab, std::memory_order_relaxed);
        v.syn->aim.store(own && eng.pilot_cam_ == 0 ? 0.3f : J.aim, std::memory_order_relaxed);
        const glm::vec3 at = J.p - glm::normalize(f.fwd) * 4.0f;
        // (the synthesiser's own output is low - about 0.05 rms at full power: a jet beside it is
        // four times that, the flown one's 1.5 in the cockpit and 2.2 from the outside cameras;
        // set by numbers against the cars' engines, not by ear)
        float level = flown_by_game ? 1.6f : 3.0f, ridden_hz = 0.0f;
        if (own) { ridden_hz = eng.pilot_cam_ == 0 ? 2600.0f : 6000.0f; level = (eng.pilot_cam_ == 0 ? 1.5f : 2.2f) * jet_roar::db_to_amp(0.5f * jet_roar::power_db(std::max(J.n1, 0.01f), J.ab)); }      // (2026-12-07: the synthesiser's output is the same at every power - half its loudness range, the rest of the cockpit's)
        // THE AIR PAST THE FLOWN AIRCRAFT (2026-11-30): the rush over the canopy, by the airspeed
        // (road_synth.h's wind alone, no tyres): little at 60 m/s, all of
        // it at 250 m/s. In the cockpit it is most of what is heard beside the engine.
        if (own) {
            own_seen = true;
            const float air = glm::length(f.fm.vel);
            if (!g_air_snd) {
                if (!g_air) g_air = std::make_unique<RoadSynth>();
                g_air_snd = eng.world_sound_->stream_start("air", [](void* u, float* out, size_t n) { return static_cast<RoadSynth*>(u)->read(out, n); }, g_air.get(), RoadSynth::kRate, sound_space::Shape{ 6.0f, 9000.0f });
            }
            if (g_air_snd) {
                g_air->wind.store(std::clamp(0.25f + 0.75f * (air - 40.0f) / 210.0f, 0.0f, 1.0f) * std::min(1.0f, air / 40.0f));
                g_air->roll.store(0.0f);
                const AudioEngine::Heard ah = eng.world_sound_->stream_update(g_air_snd, f.pos, f.fm.vel, eng.pilot_cam_ == 0 ? 0.55f : 0.35f, eng.pilot_cam_ == 0 ? 2200.0f : 7000.0f);
                if (p_log() && eng.frame_number_ % 120 == 0) log::infof("[pilot] the air past it: %.0f m/s, out rms %.4f, heard %.4f", double(air), double(g_air->rms.load()), double(ah.gain));
            }
        }
        v.at = at; v.vel = J.v;
        // (heard from outside: on the jets' physical curve - jet_roar.h layer_level, the knee - by its power and
        //  the ground (level_factor: an idling jet on the apron is faint at 600 m and gone past 1 km), and high
        //  up or far off it goes over into the recordings' roar)
        if (!own) level = jet_roar::layer_level(jet_roar::kSynthRms) * jets_gain * jet_roar::level_factor(J.d, std::max(J.n1, 0.0f), J.ab, J.agl, ear_agl, J.aim_db);
        level *= jet_roar::mix_of(J.share).synth * J.duck;
        const AudioEngine::Heard h = eng.world_sound_->stream_update(v.snd, at, v.vel, level, ridden_hz);
        J.syn_gain = h.gain; J.syn_out = h.out_rms;
        if (p_log() && eng.frame_number_ % 120 == 0)
            log::infof("[pilot] aircraft %d engine: asked %.2f, turns at %.2f, afterburner %.2f, heard %.4f at %.0f m%s", f.plane,
                       double(v.syn->want.load()), double(v.syn->now.load()), double(v.syn->burner.load()), double(h.gain), double(h.distance), own ? " (flown)" : "");
        if (!runs && v.syn->now.load(std::memory_order_relaxed) < 0.02f) v.seen = false;       // (run down: let go below)
    }
    if (!own_seen && g_air_snd && eng.world_sound_->stream_update(g_air_snd, eye, glm::vec3(0.0f), 0.0f, 7000.0f).gain < sound_space::kFloor) { eng.world_sound_->stream_stop(g_air_snd); g_air_snd = 0; }
    for (auto it = g_jet_voices.begin(); it != g_jet_voices.end();) {
        if (it->second.seen) { ++it; continue; }
        // (let go - a nearer one took its place, it is gone: turned down to nothing where it was, then freed; nothing is cut)
        it->second.at += it->second.vel * dt;
        if (eng.world_sound_->stream_update(it->second.snd, it->second.at, it->second.vel, 0.0f, 0.0f).gain >= sound_space::kFloor) { ++it; continue; }
        eng.world_sound_->stream_stop(it->second.snd);
        it = g_jet_voices.erase(it);
    }
    // THE ROAR: the nearest kRoarVoices aircraft that have a share of it get the loop (jet_roar.h
    // RoarStream: each from its own place in it), heard from where the sound left, with that moment's
    // velocity (the Doppler), through the spatialiser (kRoarShape: distance, the air's low-pass, what
    // is between, the echo). Faded in and out over kFadeInS; a pass's recording ducks it.
    uint32_t pick[jet_roar::kRoarVoices] = {}; float pick_d[jet_roar::kRoarVoices];
    for (float& x : pick_d) x = jet_roar::kRoarShape.hear_m;
    for (const auto& kv : g_heard) {
        const JetHeard& J = kv.second;
        if (!J.live || !J.runs || J.share < 0.02f) continue;
        float d = J.d * (J.snd ? 0.85f : 1.0f); uint32_t id = kv.first;
        for (int k = 0; k < jet_roar::kRoarVoices; ++k) if (d < pick_d[k]) { std::swap(d, pick_d[k]); std::swap(id, pick[k]); }
    }
    static float mix_log_t = 0.0f;
    const bool mix_log = mix_log_every > 0.0f && (mix_log_t -= dt) <= 0.0f;
    if (mix_log) {
        mix_log_t = mix_log_every;
        log::infof("[jet-mix] the jets together %.1f dBFS (the curve): the rest of the mix ducked %.1f dB; the output limiter's lowest gain %.3f",
                   double(g_jets_db), 20.0 * std::log10(double(std::max(eng.audio_->duck(), 1.0e-4f))), double(eng.audio_->limiter_take()));
    }
    for (auto it = g_heard.begin(); it != g_heard.end();) {
        JetHeard& J = it->second;
        bool chosen = false;
        for (uint32_t id : pick) chosen = chosen || (id != 0 && id == it->first);
        if (chosen && !J.snd) {
            J.roar = std::make_unique<jet_roar::RoarStream>(&g_roar_loop, it->first);
            J.snd = eng.world_sound_->stream_start("jet roar", roar_read, J.roar.get(), jet_roar::RoarStream::kRate, jet_roar::kRoarShape);
            J.fade = 0.0f;
            if (!J.snd) J.roar.reset();
        }
        if (J.snd) {
            J.fade = std::clamp(J.fade + (chosen ? dt : -dt) / jet_roar::kFadeInS, 0.0f, 1.0f);
            if (!J.live) J.p += J.v * dt;               // (gone: it fades where it was going)
            const glm::vec2 dh(J.p.x - eye.x, J.p.z - eye.z);
            const float rs = jet_roar::reflect_delay_s(glm::length(dh), J.p.y - ear_gh, ear_agl), rg = jet_roar::reflect_gain(ear_agl);
            J.roar->refl_s.store(rs, std::memory_order_relaxed);
            J.roar->refl_g.store(rg, std::memory_order_relaxed);
            J.roar->turb.store(jet_roar::smooth01((J.d - 500.0f) / 2500.0f), std::memory_order_relaxed);
            J.refl_ms = rs * 1000.0f; J.refl_g = rg;
            // (on the jets' physical curve as the engine is: by its power - patrol power is the curve's - and the ground)
            const float level = jet_roar::layer_level(jet_roar::kRoarRms) * jets_gain * jet_roar::mix_of(J.share).roar * J.duck * J.fade
                              * jet_roar::level_factor(J.d, std::max(J.n1, 0.0f), J.ab, J.agl, ear_agl, J.aim_db);
            const AudioEngine::Heard h = eng.world_sound_->stream_update(J.snd, J.p, J.v, level);
            J.roar_gain = h.gain; J.roar_out = h.out_rms;
            if (!chosen && J.fade <= 0.0f && h.gain < sound_space::kFloor) {
                eng.world_sound_->stream_stop(J.snd); J.snd = 0; J.roar.reset(); J.roar_gain = J.roar_out = 0.0f;
            }
        }
        if (mix_log && J.live && (J.snd || g_jet_voices.count(it->first))) {
            const jet_roar::Mix m = jet_roar::mix_of(J.share);
            const double both = 10.0 * std::log10(double(J.syn_out) * J.syn_out + double(J.roar_out) * J.roar_out + 1.0e-12);
            log::infof("[jet-mix] id %u%s agl %5.0f m  dist %5.0f m  N1 %.2f ab %.2f aim %+.2f -> %.1f dBFS by power + ground (x%.3f) | heard %.2f s late, %4.0f m behind it | roar share %.2f -> engine x%.2f roar x%.2f duck %.2f | ENGINE heard %.4f OUT %6.1f dBFS | ROAR heard %.4f OUT %6.1f dBFS (stream %6.1f) | BOTH %6.1f dBFS heard (after the mix's duck), the curve %6.1f -> with the knee %6.1f | ground echo %.1f ms x%.2f | pass %d",
                       it->first, J.own ? " (flown)" : "", double(J.agl), double(J.d), double(J.n1), double(J.ab), double(J.aim), double(J.heard_db), double(jet_roar::level_factor(J.d, std::max(J.n1, 0.0f), J.ab, J.agl, ear_agl, J.aim_db)),
                       double(J.tau), double(glm::distance(J.now, J.p)),
                       double(J.share), double(m.synth), double(m.roar), double(J.duck),
                       double(J.syn_gain), dbfs(J.syn_out), double(J.roar_gain), dbfs(J.roar_out), J.roar ? dbfs(J.roar->rms.load()) : -120.0,
                       both - 20.0 * std::log10(double(undo_duck)), double(jet_roar::target_dbfs(J.d)), double(jet_roar::target_dbfs(J.d)) + 20.0 * std::log10(double(jet_roar::live.knee)),
                       double(J.refl_ms), double(J.refl_g), int(J.pass));
        }
        if (!J.live && !J.snd) it = g_heard.erase(it);
        else ++it;
    }
}

void PilotSys::pilot_after(float dt) {

    SpacejetFlight* f = pilot_plane();
    if (!f) { if (eng.spacejet_) for (auto& o : eng.spacejet_->flights) o.hidden = false; return; }
    const glm::vec3 right = glm::cross(f->fwd, f->up);
    glm::vec3 eye, look, up;
    // THE CAMERAS (2026-11-29, the owner: "can we have more camera positions. with middle mouse"):
    //   0 the cockpit            3 from the left side         6 from above, heading up
    //   1 behind, far, level     4 from ahead, looking back
    //   2 behind, close, rolling 5 on the tail fin, rolling
    // "rolling": fixed to the aircraft, the horizon tilts as it banks. L: half the aircraft's length.
    const glm::vec3 Y(0.0f, 1.0f, 0.0f);
    const float L = aircraft::trainer(f->plane) ? 3.8f : 6.4f * (eng.spacejet_ ? eng.spacejet_->base_scale : 1.0f) * f->scale;
    const glm::vec3 fl = glm::normalize(f->fwd);
    bool rolling = false;
    f->hidden = false;
    if (eng.pilot_cam_ == 0) {
        eye = eye_at(f->pos, f->fwd, f->up); look = f->fwd; up = f->up;
        f->hidden = !aircraft::trainer(f->plane); rolling = true;
        if (!f->hidden) eye = f->pos - fl * 0.88f + f->up * 0.91f;
    } else if (eng.pilot_cam_ == 2) {
        eye = f->pos - fl * (L * 2.3f) + f->up * (L * 0.55f);
        look = glm::normalize(fl - f->up * 0.14f); up = f->up; rolling = true;
    } else if (eng.pilot_cam_ == 5) {
        eye = f->pos - fl * (L * 1.15f) + f->up * (L * 0.62f);
        look = glm::normalize(fl - f->up * 0.20f); up = f->up; rolling = true;
    } else if (eng.pilot_cam_ == 3) {
        eye = f->pos - right * (L * 2.6f) + Y * (L * 0.25f) + fl * (L * 0.3f);
        look = glm::normalize(f->pos - eye); up = Y;
    } else if (eng.pilot_cam_ == 4) {
        eye = f->pos + fl * (L * 2.8f) + Y * (L * 0.35f) + right * (L * 0.5f);
        look = glm::normalize(f->pos - eye); up = Y;
    } else if (eng.pilot_cam_ == 6) {
        glm::vec3 hd(fl.x, 0.0f, fl.z);
        hd = glm::length(hd) > 1e-3f ? glm::normalize(hd) : glm::vec3(0.0f, 0.0f, -1.0f);
        eye = f->pos + Y * (L * 5.5f) - hd * (L * 1.2f);
        look = glm::normalize(f->pos + hd * (L * 0.4f) - eye); up = Y;
    } else {
        // behind it, a little above, following its heading and climb (not its roll), late
        const float yaw_t = std::atan2(fl.x, -fl.z), pitch_t = std::asin(glm::clamp(fl.y, -1.0f, 1.0f)) * 0.6f - 0.12f;
        const float k = 1.0f - std::exp(-dt * 4.0f);
        eng.pilot_chase_yaw_ += std::remainder(yaw_t - eng.pilot_chase_yaw_, 6.2831853f) * k;
        eng.pilot_chase_pitch_ += (pitch_t - eng.pilot_chase_pitch_) * k;
        look = glm::vec3(std::sin(eng.pilot_chase_yaw_) * std::cos(eng.pilot_chase_pitch_), std::sin(eng.pilot_chase_pitch_), -std::cos(eng.pilot_chase_yaw_) * std::cos(eng.pilot_chase_pitch_));
        eye = f->pos - look * 24.0f + glm::vec3(0.0f, 4.0f, 0.0f);
        up = Y;
    }
    if (eng.pilot_cam_ != 0) {                      // (an outside camera never goes under the ground)
        const float gy = eng.sys<CarGroundSys>().car_ground(eye.x, eye.z) + 1.5f;
        if (eye.y < gy) eye.y = gy;
    }
    if (eng.sys<AirDefenceSys>().air_test_cam(eye, look)) rolling = false;      // (VIBE_TEST_AIR w: air_combat.cpp)
    if (glm::vec3 e, at; eng.sys<FilmSys>().follows(glm::mat4(glm::vec4(right, 0.0f), glm::vec4(f->up, 0.0f), glm::vec4(-fl, 0.0f), glm::vec4(f->pos, 1.0f)), f->fm.vel, e, at)) { eye = e; look = glm::normalize(at - e); rolling = false; }
    eng.player_.yaw = std::atan2(look.x, -look.z);
    eng.player_.pitch = glm::clamp(std::asin(glm::clamp(look.y, -1.0f, 1.0f)), -1.55f, 1.55f);
    {
        const glm::vec3 lf = eng.player_.forward();
        glm::vec3 lr = glm::cross(lf, glm::vec3(0.0f, 1.0f, 0.0f));
        lr = glm::length(lr) > 1e-4f ? glm::normalize(lr) : glm::vec3(std::cos(eng.player_.yaw), 0.0f, std::sin(eng.player_.yaw));
        const glm::vec3 lu = glm::cross(lr, lf);
        eng.pilot_view_roll_ = rolling ? std::atan2(glm::dot(up, lr), glm::dot(up, lu)) : 0.0f;
    }
    eng.player_.position = eye - (eng.player_.eye_position() - eng.player_.position);
    eng.player_.velocity = f->fm.vel;
    eng.player_.on_ground = true;
    eng.prev_player_position_ = eng.player_.position;
    if (aircraft::trainer(f->plane)) return; // the rear seat is part of the exterior mesh
    // the cockpit's parts, at the eye
    if (!eng.pilot_cockpit_tried_) {
        eng.pilot_cockpit_tried_ = true;
        for (auto& g : game::load_mesh_groups("assets/aircraft/cockpit.mesh")) {
            if (g.name == "hud") continue;                    // (the HUD's glass: the symbols are pilot_hud's, over the picture)
            game::LevelMesh& m = g.mesh;
            m.tex_albedo = m.tex_normal = -1; m.relief = 0.0f;
            m.tint = glm::vec3(0.12f);
            for (const CockpitMat& k : kCockpitMats)
                if (g.name == k.name) { m.tint = k.tint; m.emissive = k.emissive; m.full_emissive = k.self_lit; }
            m.fallback = m.tint;
            m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
            for (const auto& v : m.verts) { m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p); }
            std::vector<CastleMeshGpu> one{ eng.sys<PackagesSys>().make_mesh_part(m) };
            eng.sys<PackagesSys>().build_mesh_part_blas(one);
            eng.pilot_cockpit_.push_back(one[0]);
        }
        log::infof("[pilot] the cockpit: %zu parts", eng.pilot_cockpit_.size());
    }
    const glm::vec3 ce = eye_at(f->pos, f->fwd, f->up);
    const glm::mat4 M(glm::vec4(right, 0.0f), glm::vec4(f->up, 0.0f), glm::vec4(-f->fwd, 0.0f), glm::vec4(ce, 1.0f));
    for (CastleMeshGpu& g : eng.pilot_cockpit_) {
        g.xf_prev = g.xf; g.xf = M;
        if (g.xf_prev == glm::mat4(0.0f)) g.xf_prev = M;
        g.bmin = ce - glm::vec3(1.6f); g.bmax = ce + glm::vec3(1.6f);
    }
}

void PilotSys::pilot_parts(std::vector<const CastleMeshGpu*>& out) const {
    if (!eng.spacejet_ || !eng.pilot_id_ || eng.pilot_cam_ != 0) return;
    for (const auto& f : eng.spacejet_->flights)
        if (f.id == eng.pilot_id_ && aircraft::trainer(f.plane)) return;
    for (const CastleMeshGpu& g : eng.pilot_cockpit_) out.push_back(&g);
}

void PilotSys::pilot_net_send(float dt) {
    if (!pilot_online(eng.net_) || !eng.spacejet_) return;
    eng.pilot_net_t_ -= dt;
    const uint32_t my = eng.net_->id();
    bool moving = false;
    for (const auto& f : eng.spacejet_->flights) if (f.flyable && !f.dead && f.owner == my && (f.pilot == 1 || glm::length(f.fm.vel) > 0.1f)) moving = true;
    if (eng.pilot_net_t_ > 0.0f) return;
    eng.pilot_net_t_ = moving ? 1.0f / 30.0f : 1.0f;
    for (const auto& f : eng.spacejet_->flights) {
        if (!f.flyable || f.dead || f.owner != my || f.plane < 0 || f.plane >= net::kMaxPlanes) continue;
        net::PlaneState s;
        s.plane = uint8_t(f.plane);
        s.flags = uint8_t((f.pilot == 1 ? net::kPlanePiloted : 0) | (f.fc.gear_down ? net::kPlaneGearDown : 0) |
                          (f.fc.afterburner ? net::kPlaneAfterburner : 0) | (f.fm.on_ground ? net::kPlaneOnGround : 0));
        for (int k = 0; k < 3; ++k) { s.p[k] = f.fm.pos[k]; s.fwd[k] = f.fm.fwd[k]; s.up[k] = f.fm.up[k]; s.v[k] = f.fm.vel[k]; }
        s.throttle = f.fc.throttle;
        eng.net_->send_plane(s);
    }
}

void PilotSys::pilot_net_receive() {
    if (!eng.net_ || !eng.spacejet_) return;
    net::PlaneState s; uint32_t from = 0;
    while (eng.net_->take_plane(s, from)) {
        if (s.plane >= net::kBoatFirst) { eng.sys<SpeedboatsSys>().boat_net_take(s, from); continue; }      // (a speedboat: speedboat.cpp)
        if (s.plane >= net::kMaxPlanes) continue;
        SpacejetFlight* f = nullptr;
        for (auto& o : eng.spacejet_->flights) if (o.flyable && o.plane == int(s.plane) && !o.dead) f = &o;
        if (s.flags & net::kPlaneCrashed) {
            if (f) {
                if (f->id == eng.pilot_id_) { eng.pilot_id_ = 0; eng.pilot_view_roll_ = 0.0f; }
                eng.sys<SmokeSys>().spawn_explosion(glm::vec3(s.p[0], s.p[1], s.p[2]), 2.3f, true);
                f->dead = true;
            }
            eng.pilot_respawn_t_[s.plane] = kRespawn;
            continue;
        }
        if (!f) {
            if (eng.pilot_respawn_t_[s.plane] > 0.0f) continue;
            SpacejetFlight n{};
            n.flyable = true; n.plane = int(s.plane); n.mode = JetMode::Player; n.scale = kPlaneScale;
            n.id = ++eng.spacejet_->next_id;
            n.pos = glm::vec3(s.p[0], s.p[1], s.p[2]);
            n.fwd = glm::normalize(glm::vec3(s.fwd[0], s.fwd[1], s.fwd[2])); n.up = glm::normalize(glm::vec3(s.up[0], s.up[1], s.up[2]));
            n.prev_pos = n.pos; n.prev_fwd = n.fwd; n.prev_up = n.up;
            eng.spacejet_->flights.push_back(n);
            f = &eng.spacejet_->flights.back();
        }
        if (f->pilot == 1) continue;                          // (this player flies it: what another machine says of it is old news)
        f->owner = from;
        f->pilot = (s.flags & net::kPlanePiloted) ? 2 : 0;
        f->fm.pos = glm::vec3(s.p[0], s.p[1], s.p[2]);
        f->fm.fwd = glm::normalize(glm::vec3(s.fwd[0], s.fwd[1], s.fwd[2]));
        f->fm.up = glm::normalize(glm::vec3(s.up[0], s.up[1], s.up[2]));
        f->fm.vel = glm::vec3(s.v[0], s.v[1], s.v[2]);
        f->fm.on_ground = (s.flags & net::kPlaneOnGround) != 0;
        f->fc.throttle = s.throttle; f->fc.afterburner = (s.flags & net::kPlaneAfterburner) != 0; f->fc.gear_down = (s.flags & net::kPlaneGearDown) != 0;
        if (aircraft::trainer(s.plane)) { f->fc.gear_down = true; f->fc.afterburner = false; }
        f->mode_t = 0.0f;
    }
}

// F9: THE WORLD'S SOUNDS ON THE SCREEN (engine/world_sound.h). A round chart - the listener in
// the middle looking up the screen, every active sound a dot at its bearing, further out the
// further off (to 400 m, beyond on the rim), the brighter the louder, red when something is
// between - and the list beside it: what, how far, where, how much is between, how loud, its
// tone, and LIVE for an engine that is simulated or synthesised as it sounds.
void PilotSys::world_sound_hud() {
    if (!eng.imgui_initialized_ || !eng.world_sound_ || !eng.window_) return;
    static bool show = std::getenv("VIBE_SOUND_HUD") != nullptr, was = false;
    const bool down = glfwGetKey(eng.window_->handle(), GLFW_KEY_F9) == GLFW_PRESS;
    if (down && !was) show = !show;
    was = down;
    if (!show || eng.state_ != State::Playing) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float k = disp.y / 1080.0f, R = 110.0f * k;
    const ImVec2 c(40.0f * k + R, 300.0f * k + R);
    const auto& list = eng.world_sound_->active();
    const float rows = float(std::min<size_t>(list.size(), 24));
    dl->AddRectFilled(ImVec2(c.x - R - 14.0f * k, c.y - R - 44.0f * k), ImVec2(c.x + R + 645.0f * k, c.y + std::max(R + 14.0f * k, -R + 34.0f * k + rows * 22.0f * k)), IM_COL32(8, 10, 14, 170), 8.0f * k);
    dl->AddCircleFilled(c, R, IM_COL32(20, 26, 34, 200), 48);
    dl->AddCircle(c, R, IM_COL32(120, 140, 160, 200), 48, 1.5f * k);
    dl->AddCircle(c, R * 0.5f, IM_COL32(80, 95, 110, 140), 48, 1.0f * k);
    dl->AddLine(ImVec2(c.x, c.y - R), ImVec2(c.x, c.y + R), IM_COL32(80, 95, 110, 110), 1.0f * k);
    dl->AddLine(ImVec2(c.x - R, c.y), ImVec2(c.x + R, c.y), IM_COL32(80, 95, 110, 110), 1.0f * k);
    dl->AddTriangleFilled(ImVec2(c.x, c.y - 7.0f * k), ImVec2(c.x - 5.0f * k, c.y + 5.0f * k), ImVec2(c.x + 5.0f * k, c.y + 5.0f * k), IM_COL32(230, 235, 240, 255));
    char b[200];
    const WorldSound::LiveCost lc = eng.world_sound_->live_cost();
    std::snprintf(b, sizeof(b), "WORLD SOUND  %zu active   live engines: %d sounding, %.0f%% of a core   (F9)", list.size(), lc.sounding, double(lc.core_share) * 100.0);
    dl->AddText(nullptr, 20.0f * k, ImVec2(c.x - R, c.y - R - 36.0f * k), IM_COL32(235, 240, 245, 255), b);
    static const char* kKind[] = { "engine", "source", "voice", "shot" };
    float y = c.y - R;
    const float x = c.x + R + 22.0f * k;
    // (columns at fixed places: the font is not one of equal widths)
    const float fs = 18.0f * k, cx[6] = { 0.0f, 190.0f * k, 270.0f * k, 345.0f * k, 455.0f * k, 535.0f * k };
    static const char* kHead[6] = { "what", "dist", "bearing", "between", "heard", "tone" };
    for (int i = 0; i < 6; ++i) dl->AddText(nullptr, fs * 0.85f, ImVec2(x + cx[i], y - 6.0f * k), IM_COL32(150, 165, 180, 255), kHead[i]);
    y += 17.0f * k;
    int n = 0;
    for (const WorldSound::Sound& s : list) {
        const float loud = std::clamp(0.25f + 0.25f * (std::log10(std::max(s.gain, 1.0e-4f)) + 4.0f), 0.2f, 1.0f);      // (-80 dB .. 0 dB)
        const ImU32 col = s.blocked > 0.5f ? IM_COL32(255, 110, 90, int(255 * loud)) : s.live ? IM_COL32(110, 255, 170, int(255 * loud)) : IM_COL32(120, 200, 255, int(255 * loud));
        const float r = R * std::min(std::sqrt(s.distance / 400.0f), 1.0f), a = s.bearing_deg * 0.0174533f;
        dl->AddCircleFilled(ImVec2(c.x + std::sin(a) * r, c.y - std::cos(a) * r), (s.kind == WorldSound::Kind::Engine ? 5.0f : 3.5f) * k, col);
        if (n++ >= 24) continue;
        const ImU32 tc = col | IM_COL32(0, 0, 0, 255);
        std::snprintf(b, sizeof(b), "%s %s%s", kKind[size_t(s.kind)], s.name.c_str(), s.live ? "  LIVE" : "");
        dl->AddText(nullptr, fs, ImVec2(x + cx[0], y), tc, b);
        std::snprintf(b, sizeof(b), "%.0f m", double(s.distance));          dl->AddText(nullptr, fs, ImVec2(x + cx[1], y), tc, b);
        std::snprintf(b, sizeof(b), "%+.0f", double(s.bearing_deg));        dl->AddText(nullptr, fs, ImVec2(x + cx[2], y), tc, b);
        {   // how much of the highs is gone, and what takes them (sound_occlusion.h): Land Wall Building Solid Car Trees Forest, cabin room source-in-room
            static const char kWhat[] = "LWBSCTFcrs";
            char w[12]; int nw = 0;
            for (int i = 0; i < 10; ++i) if (s.between & (1u << i)) w[nw++] = kWhat[i];
            w[nw] = 0;
            std::snprintf(b, sizeof(b), "%.0f%% %s", double(s.blocked) * 100.0, w);
            dl->AddText(nullptr, fs, ImVec2(x + cx[3], y), tc, b);
        }
        std::snprintf(b, sizeof(b), "%.0f dB", s.gain > 0.0f ? 20.0 * std::log10(double(s.gain)) : -99.0); dl->AddText(nullptr, fs, ImVec2(x + cx[4], y), tc, b);
        std::snprintf(b, sizeof(b), "%.0f Hz%s", double(s.lowpass_hz), s.ridden ? " (ridden)" : ""); dl->AddText(nullptr, fs, ImVec2(x + cx[5], y), tc, b);
        y += 22.0f * k;
    }
}

void PilotSys::pilot_hud() {

    if (!eng.imgui_initialized_ || eng.state_ != State::Playing) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float k = disp.y / 1080.0f;
    SpacejetFlight* f = pilot_plane();
    if (!f) {
        // on foot by a flyable aircraft: the prompt
        if (!eng.spacejet_ || eng.jeep_driving()) return;
        const glm::vec3 me = eng.player_.position;
        for (const auto& o : eng.spacejet_->flights) {
            if (!o.flyable || o.dead || o.destroying || o.pilot == 2) continue;
            if (glm::distance(glm::vec2(o.pos.x, o.pos.z), glm::vec2(me.x, me.z)) > kBoardReach || std::abs(o.pos.y - me.y) > 6.0f) continue;
            const char* t = aircraft::trainer(o.plane) ? "E  fly the tandem trainer" : "E  fly the aircraft";
            const ImVec2 ts = ImGui::CalcTextSize(t);
            dl->AddText(nullptr, 26.0f * k, ImVec2(0.5f * disp.x - ts.x * 0.65f * k, disp.y * 0.62f), IM_COL32(255, 255, 255, 230), t);
            break;
        }
        return;
    }
    const ImU32 G = IM_COL32(120, 255, 150, 230), Gd = IM_COL32(120, 255, 150, 140), R = IM_COL32(255, 80, 60, 240);
    // (this frame's camera, as pilot_after left it: current_frame_view_ is the last frame's - at 175 m/s its eye
    //  stood 3 m back, and the displays and the flight path marker came out where the HUD's frame is)
    const glm::mat4 vp_now = eng.current_frame_view_.proj * glm::rotate(glm::mat4(1.0f), pilot_view_roll(), glm::vec3(0.0f, 0.0f, 1.0f)) * eng.player_.view_matrix();
    // THE DISPLAYS in the cockpit (the three screens of make_cockpit.py - their corners in the cockpit's frame,
    // projected): what each shows is drawn into its quad - the engine (left), the attitude (middle), a map
    // heading up with the runway and the aircraft about (right). Only from the cockpit.
    if (eng.pilot_cam_ == 0 && !aircraft::trainer(f->plane)) {
        const glm::vec3 right = glm::cross(f->fwd, f->up);
        const glm::vec3 ce = eye_at(f->pos, f->fwd, f->up);
        const glm::mat4 M(glm::vec4(right, 0.0f), glm::vec4(f->up, 0.0f), glm::vec4(-f->fwd, 0.0f), glm::vec4(ce, 1.0f));
        auto to_screen = [&](glm::vec3 bl, ImVec2& out) {           // (a point in Blender's axes of the cockpit model)
            const glm::vec4 w = M * glm::vec4(bl.x, bl.z, -bl.y, 1.0f);
            const glm::vec4 cl = vp_now * w;
            if (cl.w < 0.05f) return false;
            out = ImVec2((cl.x / cl.w * 0.5f + 0.5f) * disp.x, (cl.y / cl.w * 0.5f + 0.5f) * disp.y);
            return true;
        };
        const glm::vec3 up_s(0.0f, std::sin(glm::radians(15.0f)), std::cos(glm::radians(15.0f)));      // (the screens lean back 15 degrees)
        for (int si = 0; si < 3; ++si) {
            const glm::vec3 c(-0.25f + 0.25f * float(si), 0.759f, -0.44f);
            const float hw = 0.0775f, hh = 0.0725f;
            ImVec2 q[4];                                             // (0,0) bottom left, (1,0), (1,1), (0,1)
            if (!to_screen(c - glm::vec3(hw, 0, 0) - up_s * hh, q[0]) || !to_screen(c + glm::vec3(hw, 0, 0) - up_s * hh, q[1]) ||
                !to_screen(c + glm::vec3(hw, 0, 0) + up_s * hh, q[2]) || !to_screen(c - glm::vec3(hw, 0, 0) + up_s * hh, q[3])) continue;
            auto P = [&](float u, float v) {                         // (u right, v up, 0..1: bilinear in the quad)
                const float a = (1 - u) * (1 - v), b = u * (1 - v), cc = u * v, d = (1 - u) * v;
                return ImVec2(q[0].x * a + q[1].x * b + q[2].x * cc + q[3].x * d, q[0].y * a + q[1].y * b + q[2].y * cc + q[3].y * d);
            };
            const float px = std::max(1.0f, std::hypot(q[1].x - q[0].x, q[1].y - q[0].y) / 180.0f);       // (a line's width: the screen's size)
            const float tsz = std::max(9.0f, 15.0f * px);
            dl->AddQuadFilled(q[0], q[1], q[2], q[3], IM_COL32(4, 12, 10, 235));
            const ImU32 C = IM_COL32(110, 255, 170, 235), Cd = IM_COL32(110, 255, 170, 120), Am = IM_COL32(255, 190, 60, 235);
            auto text = [&](float u, float v, ImU32 col, const char* s) { dl->AddText(nullptr, tsz, P(u, v), col, s); };
            char b[48];
            if (si == 0) {
                // ENGINE: the throttle as a bar, the afterburner, the gear's three lights, g, the speed
                text(0.06f, 0.95f, Cd, "ENG");
                const float th = f->fc.throttle;
                dl->AddQuad(P(0.10f, 0.12f), P(0.26f, 0.12f), P(0.26f, 0.78f), P(0.10f, 0.78f), Cd, px);
                dl->AddQuadFilled(P(0.11f, 0.13f), P(0.25f, 0.13f), P(0.25f, 0.13f + 0.64f * th), P(0.11f, 0.13f + 0.64f * th), f->fc.afterburner ? Am : C);
                std::snprintf(b, sizeof(b), "%3.0f%%", th * 100.0f); text(0.06f, 0.10f, C, b);
                if (f->fc.afterburner) text(0.36f, 0.78f, Am, "A/B");
                for (int g = 0; g < 3; ++g) {
                    const float u = 0.42f + 0.16f * float(g), v = g == 0 ? 0.52f : 0.40f;
                    const ImU32 gc = f->fc.gear_down ? (f->gear_up < 0.05f ? C : Am) : Cd;
                    dl->AddCircleFilled(P(u, v), 6.0f * px, gc);
                }
                text(0.40f, 0.30f, Cd, "GEAR");
                std::snprintf(b, sizeof(b), "G %.1f", f->fm.g_load); text(0.38f, 0.17f, C, b);
            } else if (si == 1) {
                // ATTITUDE: the horizon (sky over ground) turned by the bank, moved by the pitch; the aircraft symbol
                const float pitch = std::asin(glm::clamp(f->fm.fwd.y, -1.0f, 1.0f)), roll = flight::bank_angle(f->fm);
                const float cr = std::cos(roll), sr = std::sin(roll);
                const float off = glm::clamp(pitch / glm::radians(40.0f), -0.9f, 0.9f) * 0.5f;     // (40 degrees: from the middle to the edge)
                auto H = [&](float x, float y) {                     // (a point in the horizon's frame -> the screen's 0..1)
                    return P(glm::clamp(0.5f + x * cr - y * sr, 0.02f, 0.98f), glm::clamp(0.5f + x * sr + y * cr, 0.02f, 0.98f));
                };
                const ImVec2 g0 = H(-1.2f, -off), g1 = H(1.2f, -off), g2 = H(1.2f, -off - 1.5f), g3 = H(-1.2f, -off - 1.5f);
                dl->AddQuadFilled(g0, g1, g2, g3, IM_COL32(70, 45, 20, 230));      // (the ground, under the horizon line)
                dl->AddLine(g0, g1, IM_COL32(255, 255, 255, 230), 1.5f * px);
                for (int dg = -20; dg <= 20; dg += 10) {
                    if (dg == 0) continue;
                    const float y = -off + float(dg) / 40.0f * 0.5f;
                    dl->AddLine(H(-0.10f, y), H(0.10f, y), Cd, px);
                }
                dl->AddLine(P(0.32f, 0.5f), P(0.45f, 0.5f), Am, 2.0f * px);
                dl->AddLine(P(0.55f, 0.5f), P(0.68f, 0.5f), Am, 2.0f * px);
                dl->AddCircleFilled(P(0.5f, 0.5f), 3.0f * px, Am);
                const float hdg = std::fmod(glm::degrees(std::atan2(f->fm.fwd.x, -f->fm.fwd.z)) + 360.0f, 360.0f);
                std::snprintf(b, sizeof(b), "%03.0f", hdg); text(0.42f, 0.95f, C, b);
                std::snprintf(b, sizeof(b), "%.0f", glm::length(f->fm.vel) * 1.944f); text(0.04f, 0.55f, C, b);    // (knots)
                std::snprintf(b, sizeof(b), "%.0f", f->fm.pos.y * 3.281f); text(0.74f, 0.55f, C, b);              // (feet)
            } else {
                // MAP, heading up, 4 km across: the runway, the other aircraft, this one in the middle
                text(0.05f, 0.95f, Cd, "MAP 4KM");
                const glm::vec2 me(f->fm.pos.x, f->fm.pos.z);
                const glm::vec2 fw = glm::normalize(glm::vec2(f->fm.fwd.x, f->fm.fwd.z) + glm::vec2(1e-5f, 0.0f));
                const glm::vec2 rt(-fw.y, fw.x);
                auto Mp = [&](glm::vec2 w, ImVec2& o) {
                    const glm::vec2 d = w - me;
                    const float u = 0.5f + glm::dot(d, -rt) / 4000.0f, v = 0.5f + glm::dot(d, fw) / 4000.0f;
                    if (u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f) return false;
                    o = P(u, v); return true;
                };
                ImVec2 a, bb;
                if (Mp(glm::vec2(airfield::kRwyX0, airfield::kRwyZ), a) | Mp(glm::vec2(airfield::kRwyX1, airfield::kRwyZ), bb))
                    dl->AddLine(a, bb, IM_COL32(220, 220, 220, 220), 3.0f * px);
                if (eng.spacejet_)
                    for (const auto& o : eng.spacejet_->flights) {
                        if (&o == f || o.dead) continue;
                        ImVec2 p;
                        if (Mp(glm::vec2(o.pos.x, o.pos.z), p)) dl->AddCircleFilled(p, 3.5f * px, o.flyable ? C : IM_COL32(255, 90, 70, 235));
                    }
                dl->AddTriangleFilled(P(0.5f, 0.55f), P(0.47f, 0.46f), P(0.53f, 0.46f), Am);
            }
        }
    }
    const float cx = 0.5f * disp.x, cy = 0.5f * disp.y;
    const flight::State& s = f->fm;
    const float spd = glm::length(s.vel);
    const float agl = s.pos.y - std::max(eng.sys<CarGroundSys>().car_ground(s.pos.x, s.pos.z), eng.rt_.water_level);
    const float hdg = std::fmod(glm::degrees(std::atan2(s.fwd.x, -s.fwd.z)) + 360.0f, 360.0f);
    const float pitch = std::asin(glm::clamp(s.fwd.y, -1.0f, 1.0f));
    const float roll = flight::bank_angle(s);
    // the pitch ladder and the horizon: 10 degree rungs, turned by the bank
    const float fov_y = 1.2f;                                                       // (~70 degrees; close enough for the ladder's spacing)
    const float ppr = disp.y / fov_y;
    const float cr = std::cos(-roll), sr = std::sin(-roll);
    auto rot = [&](float x, float y) { return ImVec2(cx + x * cr - y * sr, cy + x * sr + y * cr); };
    // (from the cockpit the symbols stay above the glare shield, as a real head-up display's: not over the panel)
    const bool clip_hud = eng.pilot_cam_ == 0;
    if (clip_hud) dl->PushClipRect(ImVec2(0.0f, 0.0f), ImVec2(disp.x, disp.y * 0.6f), true);
    for (int deg = -30; deg <= 30; deg += 10) {
        const float y = (pitch - glm::radians(float(deg))) * ppr;
        if (std::abs(y) > disp.y * 0.38f) continue;
        const float w = deg == 0 ? 260.0f * k : 110.0f * k, gap = deg == 0 ? 40.0f * k : 30.0f * k;
        dl->AddLine(rot(-w, y), rot(-gap, y), deg == 0 ? G : Gd, 2.0f * k);
        dl->AddLine(rot(gap, y), rot(w, y), deg == 0 ? G : Gd, 2.0f * k);
        if (deg != 0) { char b[8]; std::snprintf(b, sizeof(b), "%d", deg); dl->AddText(nullptr, 16.0f * k, rot(w + 6.0f * k, y - 8.0f * k), Gd, b); }
    }
    // the nose (a W) and the flight path marker (where it is going)
    dl->AddLine(ImVec2(cx - 22 * k, cy), ImVec2(cx - 10 * k, cy + 8 * k), G, 2.0f * k);
    dl->AddLine(ImVec2(cx - 10 * k, cy + 8 * k), ImVec2(cx, cy), G, 2.0f * k);
    dl->AddLine(ImVec2(cx, cy), ImVec2(cx + 10 * k, cy + 8 * k), G, 2.0f * k);
    dl->AddLine(ImVec2(cx + 10 * k, cy + 8 * k), ImVec2(cx + 22 * k, cy), G, 2.0f * k);
    if (spd > 5.0f) {
        const glm::vec4 cl = vp_now * glm::vec4(eng.player_.eye_position() + s.vel / spd * 500.0f, 1.0f);
        if (cl.w > 0.1f) {
            const ImVec2 p((cl.x / cl.w * 0.5f + 0.5f) * disp.x, (cl.y / cl.w * 0.5f + 0.5f) * disp.y);
            dl->AddCircle(p, 8.0f * k, G, 16, 2.0f * k);
            dl->AddLine(ImVec2(p.x - 20 * k, p.y), ImVec2(p.x - 8 * k, p.y), G, 2.0f * k);
            dl->AddLine(ImVec2(p.x + 8 * k, p.y), ImVec2(p.x + 20 * k, p.y), G, 2.0f * k);
            dl->AddLine(ImVec2(p.x, p.y - 8 * k), ImVec2(p.x, p.y - 16 * k), G, 2.0f * k);
        }
    }
    if (clip_hud) dl->PopClipRect();
    // the tapes: speed left, height right, heading top
    char b[64];
    const float fs = 24.0f * k;
    std::snprintf(b, sizeof(b), "%4.0f km/h", spd * 3.6f);
    dl->AddText(nullptr, fs, ImVec2(cx - 340 * k, cy - 12 * k), G, b);
    std::snprintf(b, sizeof(b), "%5.0f m", s.pos.y);
    dl->AddText(nullptr, fs, ImVec2(cx + 250 * k, cy - 12 * k), G, b);
    std::snprintf(b, sizeof(b), "%+4.0f m/s", s.vel.y);
    dl->AddText(nullptr, 18.0f * k, ImVec2(cx + 250 * k, cy + 16 * k), Gd, b);
    std::snprintf(b, sizeof(b), "%03.0f", hdg);
    dl->AddText(nullptr, fs, ImVec2(cx - 18 * k, cy - 300 * k), G, b);
    std::snprintf(b, sizeof(b), "THR %3.0f%%%s", f->fc.throttle * 100.0f, f->fc.afterburner ? "  AB" : "");
    dl->AddText(nullptr, 20.0f * k, ImVec2(cx - 340 * k, cy + 118 * k), G, b);
    std::snprintf(b, sizeof(b), "G %.1f", s.g_load);
    dl->AddText(nullptr, 20.0f * k, ImVec2(cx - 340 * k, cy + 142 * k), G, b);
    dl->AddText(nullptr, 20.0f * k, ImVec2(cx + 250 * k, cy + 118 * k), f->fc.gear_down ? G : Gd, f->fc.gear_down ? "GEAR DOWN" : "GEAR UP");
    std::snprintf(b, sizeof(b), "RA %4.0f", agl);
    dl->AddText(nullptr, 20.0f * k, ImVec2(cx + 250 * k, cy + 142 * k), Gd, b);
    // warnings
    if (!s.on_ground && flight::angle_of_attack(s) > 0.9f * flight::for_stand(f->plane).alpha_stall)
        dl->AddText(nullptr, 34.0f * k, ImVec2(cx - 52 * k, cy + 90 * k), R, "STALL");
    if (!s.on_ground && agl < 120.0f && s.vel.y < -8.0f && s.vel.y * 4.0f < -agl)
        dl->AddText(nullptr, 34.0f * k, ImVec2(cx - 72 * k, cy + 130 * k), R, "PULL UP");
    // the keys, for the first seconds
    eng.sys<AirDefenceSys>().air_hud();                  // (weapons, flaps, damage, the lock and the missile warning: air_combat.cpp)
    if (!s.on_ground) {
        const std::string key = eng.in_using_pad_ ? pad_binding_name(eng.input_.air_pad[static_cast<int>(game::AirAct::Exit)])
                                              : eng.sys<HudSys>().bind_label(Action::Use);
        hud::key_prompt(dl, eng.font_hud_ ? eng.font_hud_ : ImGui::GetFont(), .75f * hud::scale(disp.y),
                        cx, disp.y - 78.f * k, key.c_str(), "JUMP OUT");
    } else if (f->t < 2.0f || spd < 1.0f) {
        auto ap = [&](game::AirAct a) { return std::string(pad_binding_name(eng.input_.air_pad[static_cast<int>(a)])); };      // (the pilot's pad table, game/pad_map.h)
        const std::string pad_t = "L stick pitch, roll   " + ap(game::AirAct::ThrottleUp) + "/" + ap(game::AirAct::ThrottleDown) + " throttle   " +
            ap(game::AirAct::RudderLeft) + "/" + ap(game::AirAct::RudderRight) + " rudder   " + ap(game::AirAct::Afterburner) + " afterburner   " + ap(game::AirAct::Gun) + " gun   " +
            ap(game::AirAct::Bomb) + " bomb   " + ap(game::AirAct::Flares) + " flares   " + ap(game::AirAct::Gear) + " gear   " + ap(game::AirAct::FlapsUp) + "/" + ap(game::AirAct::FlapsDown) + " flaps   " +
            ap(game::AirAct::Brakes) + " brakes   " + ap(game::AirAct::Camera) + " view   " + ap(game::AirAct::Exit) + " get out";
        const char* t = eng.in_using_pad_ ? pad_t.c_str()
                                      : "W/S throttle   mouse: pitch, roll   A/D rudder   Shift afterburner   LMB gun   RMB/B bomb   X/Ctrl flares   R gear   F flaps   Space brakes   C view   E get out";
        if (aircraft::trainer(f->plane)) t = eng.in_using_pad_ ?
            "Tandem trainer    L stick pitch and roll    Fixed gear    Rotate at 80 km/h" :
            "Tandem trainer    W/S throttle    mouse pitch and roll    A/D rudder    Space brakes    C view    E exit    Rotate at 80 km/h";
        const ImVec2 ts = ImGui::CalcTextSize(t);
        dl->AddText(nullptr, 18.0f * k, ImVec2(cx - ts.x * 0.5f * (18.0f / 13.0f) * k, disp.y - 60.0f * k), IM_COL32(255, 255, 255, 210), t);
    }
}

}  // namespace vibe
