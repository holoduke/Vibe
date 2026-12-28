// CRASH SPECTACLE, the engine's side (2026-12-05; the rules: engine/car_crashfx.h; docs/ARCHITECTURE.md "Crash
// spectacle"). The owner: "wheels breaking off, glass shattering out of a crashed car, sparks off scraping metal, fire
// and smoke from a wrecked engine".
//
//   loose wheels  a wheel torn off (car_damage hit / corner_landing: the bit in State::lost) is a rubber tyre on its rim:
//                 PhysicsWorld::add_tyre_stack with one tyre (the race track's tyre walls' body: linear-cast, gyroscopic,
//                 the mass and inertia of crashfx::wheel_body), spinning as it rolled, thrown out along its axle. The car
//                 drops onto that corner (cage_car.h wheel_off: no spring, tyre or drive there) and its hub scrapes.
//   glass         a pane's crack is drawn by glass.frag round where it was first struck (car_glass_crack hands fx.cpp the
//                 place and the web's size); a toughened pane that goes crumbles into dice (car_glass_burst: small square
//                 pieces that fall, bounce, settle and lie on the road for half a minute, glinting).
//   sparks        every players' car that moves is probed at its body's corners, its roof and the hubs of wheels it has
//                 lost against the ground as drawn (car_ground): where steel touches, sparks at crashfx::spark_rate by
//                 how fast it slides and how hard it is pressed - dust on dirt, grass, sand (the same rule of the ground as
//                 the wheels' grip, jeep.cpp "THE GROUND UNDER EACH WHEEL"); the simulated car's own contacts with walls,
//                 rails and cars too. A hard blow throws a shower (CarDamageState::fx_hits). A scrape lights what is near
//                 it, flickering (car_crashfx_lights).
//   fire          a destroyed engine catches fire (crashfx: a chance, decided once by the machine that speaks for the car
//                 - every machine alike for an NPC car -, always after an engine-end hit of 86 km/h): black smoke, then flames
//                 out of the bonnet's gaps growing over 8 s, a flickering light, thick black smoke into the smoke volume
//                 (car_fire_smoke, read by car_smoke.cpp); out after ~95 s, or - a total wreck - into the cabin after 40 s,
//                 the body charred, out after ~3 minutes. It does not blow up by itself.
//   the network   Event::CarFx (protocol 41): the machine that speaks for a players' car tells each wheel that came off
//                 (how it was thrown), each pane's crack and burst, the fire's start and stage; the host passes it on
//                 unless somebody else drives that car. A late joiner gets it all in the car's damage (format 6).
//
// Hooks: VIBE_LOG_CRASHFX=1 (every event, the cost every 300 frames), VIBE_NO_CRASHFX=1 (no sparks, no fire; the
// glass and wheels as the damage says), VIBE_TEST_CRASHFX="<s>:<what>;<s>:<what>..." (by the seconds at the wheel -
// VIBE_TEST_KEYS's clock - or since the start when nobody drives; for the simulated car): wheel<w> a blow on that wheel's
// face at 24 m/s (it comes off), roof (turned over onto its roof, keeping its speed), roll (thrown into a sideways roll),
// crack<w> / smash<w> a blow at that window at 7 / 15 m/s, engine (a 26 m/s blow into the engine bay),
// fire (it burns now), total (the fire spreads to the whole car), age<s> (the fire that many seconds on), push<km/h>
// (shoved forward to that speed).
#include "engine/road_walk.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/car_damage.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/state/lights.h"
#include "engine/car_crashfx.h"
#include "engine/car_damage.h"
#include "engine/car_smoke.h"
#include "engine/gpu_particles.h"
#include "engine/fire_plume.h"
#include "engine/highway.h"
#include "engine/northbank_surface.h"
#include "engine/terrain.h"
#include "engine/net/net.h"
#include "npc/npc.h"
#include "engine/log.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace vibe {

namespace {
using Clock = std::chrono::steady_clock;
bool fx_log() { static const bool b = std::getenv("VIBE_LOG_CRASHFX") != nullptr; return b; }      // every crash-spectacle event (wheel off, pane, fire), the cost every 300 frames
bool fx_off() { static const bool b = std::getenv("VIBE_NO_CRASHFX") != nullptr; return b; }       // no scrape sparks, no engine fires (the damage's glass and wheels stay)
int lost_pieces(uint16_t lost) { int n = 0; for (int p = 1; p < car_damage::kPieces; ++p) if (lost & (1u << p)) ++n; return n; }
uint32_t g_fx_rng = 0x6A09E667u;
float r01() { return frand_range(g_fx_rng, 0.0f, 1.0f); }
double g_ms = 0.0; int g_frames = 0; uint64_t g_sparks = 0, g_flames = 0;
}  // namespace

glm::vec3 CarCrashSys::cam_eye() const {
    return eng.frame_number_ > 2 ? glm::vec3(eng.current_frame_view_.inv_view[3]) : eng.player_.eye_position();
}

// ---------------------------------------------------------------------------------------------- the loose wheel
void CarCrashSys::car_crashfx_wheel_spawn(JeepState& J, int w) {
    if (!eng.cdmg_ || !eng.physics_ || w < 0 || w > 3) return;
    auto* C = eng.cdmg_->car(J, false);
    if (!C) return;
    const glm::mat4& B = J.st.body;
    const glm::vec3 up = glm::normalize(glm::vec3(B[1]));
    const glm::vec3 axle = glm::normalize(glm::vec3(B[0])) * (J.wheel_pos[w].x < 0.0f ? -1.0f : 1.0f);
    const crashfx::WheelBody wb = crashfx::wheel_body(J.wheel_radius, J.wheel_width, J.tune.mass);
    // (born clear of its arch, out along the axle: a body born inside the car's outline is thrown hard)
    glm::vec3 c = glm::vec3(B * glm::vec4(J.wheel_pos[w], 1.0f)) + axle * (wb.hh + 0.12f) + up * 0.03f;
    const glm::vec3 v = C->wthrow_set[w] ? C->wthrow_v[w] : crashfx::throw_velocity(J.st.velocity, axle, up, C->last_closing);
    // (rolling as it was, and a little wobble about the car's up - it leans and weaves as it runs off)
    const glm::vec3 spin = C->wthrow_set[w] ? C->wthrow_w[w] : crashfx::rolling_spin(J.st.velocity, up, wb.r) + up * (r01() * 3.0f - 1.5f);
    glm::quat q = glm::rotation(glm::vec3(0.0f, 1.0f, 0.0f), axle);
    C->debris_pose[car_damage::kWheelBit+w].take(c,q);
    const glm::vec3 foot = c - (q*glm::vec3(0,1,0))*wb.hh;
    const uint32_t id = eng.physics_->add_tyre_stack(1, wb.r, wb.hh, foot, q, wb.mass, wb.inertia, wb.restitution, wb.friction, v, spin, true);
    if (id) {
        C->wdebris[w] = id; C->wdebris_t[w] = 0.0f; C->wbody_hh[w] = wb.hh;
        C->wdebris_xf[w] = glm::translate(glm::mat4(1.0f), c) * glm::mat4_cast(q);
    }
    // (sparks where the hub let go)
    if (gpup::on() && !fx_off()) {
        gpup::Burst s; s.kind = gpup::Spark; s.count = 40;
        s.pos = glm::vec3(B * glm::vec4(J.wheel_pos[w], 1.0f)); s.pos_jit = glm::vec3(0.08f);
        s.vel = J.st.velocity * 0.7f + axle * 3.0f + up * 2.0f; s.vel_jit = 4.0f;
        s.size = 0.007f; s.life = 0.45f; s.life_jit = 0.5f; s.color = glm::vec3(1.0f, 0.62f, 0.25f); s.opacity = 1.0f;
        s.floor_y = eng.sys<CarGroundSys>().car_ground(s.pos.x, s.pos.z) - 0.02f;
        gpup::emit(s);
    }
    // the machine that speaks for the car tells how it was thrown (the others' wheel then leaves the same way)
    if (eng.net_ && (J.net_mine || (&J == eng.jeep_ && J.spawned)) && J.net_key) {
        eng.net_->send_event(net::release_pose(eng.net_->id(),J.net_key,car_damage::kWheelBit+w,c,q));
        net::Event e{};
        e.kind = net::Event::CarFx; e.from = eng.net_->id();
        e.to = crashfx::pack_to(J.net_key, crashfx::kWheelOff, w, 1);
        e.a[0] = v.x; e.a[1] = v.y; e.a[2] = v.z; e.b[0] = spin.x; e.b[1] = spin.y; e.b[2] = spin.z;
        eng.net_->send_event(e);
        C->fx_wheels_sent |= uint16_t(1u << (car_damage::kWheelBit + w));
    }
    if (fx_log()) log::infof("[crashfx] %s: wheel %d off - a %.0f kg tyre on its rim, thrown at %.1f m/s, spinning %.1f rad/s%s", J.dir.c_str(), w, double(wb.mass), double(glm::length(v)), double(glm::length(spin)), C->wthrow_set[w] ? " (as its owner told)" : "");
}

// ---------------------------------------------------------------------------------------------- the panes' webs
bool CarCrashSys::car_glass_crack(const CastleMeshGpu* gp, glm::vec4& at, float& code) const {
    if (!eng.cdmg_ || eng.jeep_draw_.empty() || gp < eng.jeep_draw_.data() || gp >= eng.jeep_draw_.data() + eng.jeep_draw_.size()) return false;
    const size_t idx = size_t(gp - eng.jeep_draw_.data());
    for (const auto& kv : eng.cdmg_->cars) {
        const CarDamageState::Car& C = *kv.second;
        bool any = false;
        for (int w = 0; w < car_damage::kWindows; ++w) any = any || (C.st.crack[w] && !(C.st.windows & (1u << w)));
        if (!any) continue;
        const JeepState& J = *static_cast<const JeepState*>(kv.first);
        size_t base = J.draw_first + J.n_body + 4 * J.n_wheel + J.n_steer + J.n_door[0] + J.n_door[1];
        for (int p = 3; p < car_damage::kPieces; ++p) base += J.n_piece[p];
        for (int p = 0; p < car_damage::kPieces; ++p) base += J.n_cap[p];
        if (idx < base || idx >= J.draw_first + J.n_parts()) continue;
        for (int w = 0; w < car_damage::kWindows; ++w) {
            if (idx >= base && idx < base + J.n_win[w]) {
                const uint8_t k = C.st.crack[w];
                if (!k || (C.st.windows & (1u << w))) return false;
                const glm::vec3 lo = J.win_lo[w], hi = J.win_hi[w], d = hi - lo;
                const float u = float(C.st.crack_uv[w][0]) / 255.0f, v = float(C.st.crack_uv[w][1]) / 255.0f;
                glm::vec3 lp;
                if (w >= car_damage::kWinDoorL) lp = { 0.5f * (lo.x + hi.x), lo.y + v * d.y, lo.z + u * d.z };
                else if (w == car_damage::kWinFront) lp = { lo.x + u * d.x, lo.y + v * d.y, lo.z + v * d.z };      // (its foot ahead: it leans back)
                else lp = { lo.x + u * d.x, lo.y + v * d.y, hi.z - v * d.z };
                at = glm::vec4(glm::vec3(gp->xf * glm::vec4(lp, 1.0f)), float(k) / 255.0f);
                code = (crashfx::pane_kind(w) == crashfx::Pane::Tempered ? 3.0f : 1.0f) + float(C.st.crack_seed[w]) / 256.0f;
                return true;
            }
            base += J.n_win[w];
        }
        return false;
    }
    return false;
}

// ---------------------------------------------------------------------------------------------- the fire's smoke
bool CarCrashSys::car_fire_smoke(const JeepState& J, float& mass, float& soot, float& heat, float& rise, float& rate, float& bright, float& radius_k) const {
    if (!eng.cdmg_ || fx_off()) return false;
    auto it = eng.cdmg_->cars.find(&J);
    if (it == eng.cdmg_->cars.end() || !it->second) return false;
    const car_damage::State& s = it->second->st;
    if (s.fire == crashfx::kNoFire) return false;
    const crashfx::FireLook f = crashfx::fire_look(s.fire_age, s.fire_total);
    if (f.out) return false;
    // (a fire's smoke is soot: black, hot - it climbs fast and high; thicker than a dead engine's plume, which was kept
    //  thin on purpose: car_smoke.h engine_smoke "a plume, not a wall")
    mass = std::max(mass, 0.12f + 0.20f * f.smoke);
    soot = 1.0f;
    heat = std::max(heat, 2.5f + 2.5f * std::max(f.flame, f.cabin));
    rise = std::max(rise, 2.0f + 1.5f * std::max(f.flame, f.cabin));
    rate = std::max(rate, 10.0f + 30.0f * f.smoke);
    bright = 0.06f;
    radius_k = 1.0f + 0.6f * f.flame + 1.4f * f.cabin;
    return true;
}

// ---------------------------------------------------------------------------------------------- lights
void CarCrashSys::car_crashfx_lights(std::vector<glm::vec4>& out) const {
    if (!gpup::on()) return;
    const glm::vec3 eye = cam_eye();
    const float night = eng.env_ && eng.env_->night >= 0.f ? eng.env_->night : 1.f - glm::smoothstep(4.f, 16.f, eng.rt_.sun_pitch_deg);
    const bool listed = light_port_pick_on(eng.rt_.lp_lamp_pick);
    auto illuminate = [&](glm::vec3 pos, const fire_light::Light& fire) {
        pos += fire.offset;
        if (listed) {
            // Moving shadows and highlights on paint and wet pavement.
            // The old glow slots only shade diffuse.
            LightIn l;
            l.pos = pos; l.col = fire.colour; l.reach = fire.reach;
            l.size = fire.radius; l.falloff = -3.6f; l.flags = kVlShadow | kVlFire;
            light_list_add(l);
        } else {
            out.emplace_back(pos, fire.reach);
            out.emplace_back(fire.colour * .5f, 0.f);
        }
    };
    // Fires in craters or left behind by a wreck live independently of
    // the vehicle and keep burning when outside the smoke volume.
    static std::vector<gpup::FirePatch> patches;
    gpup::fire_candidates(eye, fire_plume::kRange, 0, patches);
    for (const auto& p : patches) {
        const float size = std::min(p.size, 2.f);
        if (p.intensity > .01f)
            illuminate(p.pos + glm::vec3(0, .75f * size, 0),
                       fire_light::sample(p.age, uint32_t(p.id), size * p.intensity, night));
    }

    if (!eng.cdmg_ || fx_off()) return;
    for (const auto& kv : eng.cdmg_->cars) {
        const CarDamageState::Car& C = *kv.second;
        if (C.scrape_light > 0.01f) {
            out.push_back(glm::vec4(C.scrape_at, 5.0f));
            out.push_back(glm::vec4(glm::vec3(1.0f, 0.70f, 0.38f) * (1.1f * C.scrape_light), 0.0f));
        }
        const auto& s = C.st;
        const auto f = crashfx::fire_sources(s.fire, s.fire_age, s.fire_total, s.burn, s.exploded, C.since_blast);
        if (!C.model || (f.flame <= .01f && f.cabin <= .01f)) continue;
        const auto& J = *static_cast<const JeepState*>(kv.first);
        const auto& B = J.st.body;
        if (!J.posed || glm::distance(glm::vec3(B[3]), eye) >= 400.f) continue;
        const auto& shape = C.model->shape;
        const auto& parts = C.model->pieces;
        const auto vel = C.flap_have && !J.driving ? C.flap_v : J.st.velocity;
        const auto wind = fire_plume::road_wind(eng.wind_vel_);
        const auto toward_cabin = glm::normalize(glm::vec3(B[2])) * (parts.rear_engine ? -1.f : 1.f);
        const bool volume = C.flame_vol_frame != 0 && C.flame_vol_frame + 3 >= eng.frame_number_;
        // The fluid carries hot gas down the road. Short fallback sprites
        // stay at their vent, and the legacy glow list has only eight slots.
        fire_light::Trail trail(listed && volume ? glm::length(C.fire_trail) : 0.f);
        auto source = [&](glm::vec3 local, float rise, float strength, uint32_t seed, bool bay) {
            glm::vec3 pos(B * glm::vec4(car_damage::on_crushed(s.cage, local), 1.f));
            const auto arm = pos - glm::vec3(B[3]);
            auto air = fire_plume::vent_airflow(vel, wind, J.st.angular_velocity.y, arm);
            if (bay) air = air.over_bonnet(toward_cabin, shape.hi.y - local.y, shape.hi.z - shape.lo.z);
            pos.y = std::max(pos.y, B[3].y + .25f) + rise * air.lift();
            pos += air.slip * .075f;
            auto light = fire_light::sample(eng.cdmg_->fire_seconds, seed, strength, night);
            trail.split(pos, light);
            illuminate(pos, light);
        };
        if (f.flame > .01f) {
            const float z = parts.engine_z(shape.lo.z, shape.hi.z, .19f);
            source({0, parts.deck_height(shape), z}, .40f + .46f * f.flame, f.flame, J.net_key, true);
        }
        if (f.cabin > .01f) {
            const float z = .5f * (shape.lo.z + shape.hi.z);
            source({0, shape.hi.y, z}, .50f, f.cabin, crashfx::cabin_seed(J.net_key), false);
        }
        if (trail.weight > .001f) illuminate(trail.centre / trail.weight, trail.light(C.fire_trail));
    }
}

// the hot air over the flames shimmers (lens_fx.cpp; the same pairs as airfield_heat_sources): above the fire, where it is clear gas
void CarCrashSys::car_crashfx_heat(std::vector<glm::vec4>& out, glm::vec3 eye) const {
    if (!eng.cdmg_ || fx_off()) return;
    for (const auto& kv : eng.cdmg_->cars) {
        const CarDamageState::Car& C = *kv.second;
        if (C.fire_light < 0.05f || glm::distance(C.fire_at, eye) > 120.0f) continue;
        const float cabin = C.st.fire_total ? 1.0f : 0.0f;
        out.push_back(glm::vec4(C.fire_at + glm::vec3(0.0f, 1.3f + 0.6f * cabin, 0.0f), 0.9f + 0.8f * cabin));
        out.push_back(glm::vec4(0.35f * C.fire_light, 0.4f, 0.6f, 6.0f));
    }
}

// ---------------------------------------------------------------------------------------------- Event::CarFx
void CarCrashSys::car_crashfx_event(const net::Event& e) {
    if (!eng.cdmg_ || e.kind != net::Event::CarFx) return;
    const crashfx::Unpacked u = crashfx::unpack_to(e.to);
    if (!crashfx::event_ok(u)) return;
    JeepState* J = nullptr;
    for (JeepState* c : eng.jeep_all_) if (c && c->net_key == u.key) J = c;
    if (!J || J->net_mine || (J == eng.jeep_ && J->spawned)) return;      // (ours: we say what it is)
    auto* C = eng.cdmg_->car(*J, true);
    if (!C) return;
    car_damage::State& s = C->st;
    if (u.what==crashfx::kRestPose) {
        const int p=u.index;
        const uint16_t bit=uint16_t(1u<<p);
        glm::vec3 centre;
        glm::quat rotation;
        // A resting transform needs no simulated body. Retain it even
        // outside the debris physics radius for a later approach.
        if (!(s.lost&bit) || !eng.physics_ || !net::read_pose(e.a,e.b,e.v,centre,rotation)) return;
        const bool wheel=p>=car_damage::kWheelBit;
        const int w=p-car_damage::kWheelBit;
        auto& body=wheel ? C->wdebris[w]:C->debris[p];
        auto& xf=wheel ? C->wdebris_xf[w]:C->debris_xf[p];
        if (body) {eng.physics_->remove_body(body); body=0;}
        xf=glm::translate(glm::mat4(1),centre)*glm::mat4_cast(rotation);
        C->lost_seen|=bit;
        C->debris_pose[p]={};
        C->debris_pose[p].rest_sent=true;
        C->placed_dirty=true;
        return;
    }
    if (u.what==crashfx::kReleasePose) {
        if (!(C->lost_seen&(1u<<u.index))) C->debris_pose[u.index].receive(e);
        return;
    }
    if (u.what == crashfx::kWheelOff) {
        const uint16_t bit = uint16_t(1u << (car_damage::kWheelBit + u.index));
        if (C->lost_seen & bit) return;
        const glm::vec3 v(e.a[0], e.a[1], e.a[2]), w(e.b[0], e.b[1], e.b[2]);
        if (glm::length(v) < 80.0f && glm::length(w) < 200.0f) { C->wthrow_v[u.index] = v; C->wthrow_w[u.index] = w; C->wthrow_set[u.index] = true; }
        if (!(s.lost & bit)) { s.lost |= bit; s.wheel_hp[u.index] = 0.0f; ++s.gen; ++C->changes; C->placed_dirty = true; }
    } else if (u.what==crashfx::kPanelOff) {
        static_assert(car_damage::kPieces==12); // grille is the last panel before the four wheel bits
        const uint16_t bit=uint16_t(1u<<u.index);
        const glm::vec3 v(e.a[0],e.a[1],e.a[2]), spin(e.b[0],e.b[1],e.b[2]);
        if ((C->lost_seen&bit) || !(glm::length(v)<180.f && glm::length(spin)<250.f)) return;
        C->release[u.index]={v,spin,true};
        if (!(s.lost&bit)) {
            s.lost|=bit; s.hp[u.index]=0;
            ++s.gen; ++C->changes; C->placed_dirty=true;
        }
    } else if (u.what == crashfx::kPane) {
        const int w = u.index;
        if (s.crack[w] == 0) { s.crack_uv[w][0] = uint8_t(std::clamp(e.a[0], 0.0f, 255.0f)); s.crack_uv[w][1] = uint8_t(std::clamp(e.a[1], 0.0f, 255.0f)); s.crack_seed[w] = uint8_t(std::clamp(e.a[2], 0.0f, 255.0f)); }
        s.crack[w] = std::max(s.crack[w], u.value);
        s.win_hp[w] = std::min(s.win_hp[w], crashfx::hp_of_crack(w, s.crack[w]));
        if (e.v > 0.5f && !(s.windows & (1u << w))) { s.windows |= uint8_t(1u << w); s.win_hp[w] = 0.0f; }
        ++s.gen; ++C->changes; C->placed_dirty = true;
    } else if (u.what == crashfx::kFire) {
        s.fire = u.value; s.fire_age = std::clamp(e.v, -60.0f, 400.0f); s.fire_total = e.b[0] > 0.5f;
        s.fire_saved=uint8_t(std::clamp(e.b[1],0.f,15.f));
        ++s.gen; ++C->changes;
    }
    if (fx_log()) log::infof("[crashfx] told: %s %s %d value %u", J->dir.c_str(), u.what == crashfx::kWheelOff ? "wheel off" : u.what==crashfx::kPanelOff ? "panel off" : u.what == crashfx::kPane ? "pane" : "fire", u.index, unsigned(u.value));
}

// ---------------------------------------------------------------------------------------------- once a frame
void CarCrashSys::car_crashfx_tick(float dt) {
    if (!eng.cdmg_ || !eng.physics_ || dt <= 0.0f) return;
    const auto t0 = Clock::now();
    CarDamageState& X = *eng.cdmg_;
    const glm::vec3 eye = cam_eye();
    const bool fx = gpup::on() && !fx_off();

    // ---- staged crashes (the file's head)
    if (static const char* tc = std::getenv("VIBE_TEST_CRASHFX"); tc && eng.jeep_ && eng.jeep_->spawned && eng.jeep_->posed && eng.physics_->vehicle_exists()) {      // VIBE_TEST_CRASHFX="<s>:<what>;...": crashes staged on the simulated car by the seconds at the wheel - wheel<w>, roof, roll, crack<w>, smash<w>, engine, fire, total, age<s>, push<km/h>
        static float tt = 0.0f; static size_t done = 0;
        if (eng.jeep_->driving || !std::getenv("VIBE_TEST_JEEP")) tt += dt;
        size_t k = 0;
        for (const char* q = tc; q && *q; ++k) {
            const float s = float(std::atof(q));
            const char* c = std::strchr(q, ':');
            if (!c) break;
            const char* semi = std::strchr(c, ';');
            const std::string what(c + 1, semi ? size_t(semi - c - 1) : std::strlen(c + 1));
            q = semi ? semi + 1 : nullptr;
            if (k < done || tt < s) continue;
            done = k + 1;
            // VIBE_TEST_CRASHFX=1:npcfire exercises traffic's own damage
            // state without turning the test vehicle itself into the source.
            // npccabin starts the same test as flames reach a moving car's occupants.
            if (what == "npcfire" || what == "npccabin" || what == "npcout") {
                JeepState* nearest = nullptr;
                float best = 120.f;
                for (const NpcCar& n : eng.npc_cars_) {
                    if (n.agent < 0 || !n.car || !n.car->posed || n.car == eng.jeep_) continue;
                    if (what == "npccabin" && (size_t(n.agent) >= eng.npc_views_.size() ||
                        eng.npc_views_[n.agent].pose != npc::Pose::Drive)) continue;
                    const float d = glm::distance(eye,glm::vec3(n.car->st.body[3]));
                    if (d < best) { best = d; nearest = n.car; }
                }
                if (nearest) if (auto* damage = X.car(*nearest,what != "npcout")) {
                    if (what == "npcout") {
                        if (damage->st.fire) {
                            crashfx::cool_fire(damage->st.fire_age,damage->st.fire_total,200.f);
                            ++damage->changes;
                            log::infof("[crashfx] test: cooled NPC fire on %s",nearest->dir.c_str());
                        }
                        continue;
                    }
                    car_damage::start_fire(damage->st,0.f);
                    damage->st.fire_age = 14.f;
                    if (what == "npccabin") {
                        damage->st.fire_total = true;
                        damage->st.fire_age = crashfx::kSpreadAt + .5f * crashfx::kSpreadGrow;
                    }
                    ++damage->changes;
                    log::infof("[crashfx] test: NPC fire on %s at %.1f m",nearest->dir.c_str(),double(best));
                }
                continue;
            }
            JeepState& J = *eng.jeep_;
            const glm::mat4& B = J.st.body;
            const glm::vec3 up = glm::normalize(glm::vec3(B[1])), right = glm::normalize(glm::vec3(B[0])), fwd = -glm::normalize(glm::vec3(B[2]));
            auto* C = X.car(J, true);
            if (!C) break;
            log::infof("[crashfx] test: %s at %.1f s (%s, %.0f km/h)", what.c_str(), double(tt), J.dir.c_str(), double(3.6f * glm::length(J.st.velocity)));
            if (what.rfind("wheel", 0) == 0) {
                const int w = std::clamp(std::atoi(what.c_str() + 5), 0, 3);
                const auto& pc=C->model->pieces;
                const float sx=pc.wheel[w].x<0.f ? -1.f:1.f;
                const glm::vec3 p(B*glm::vec4(pc.wheel[w]+glm::vec3(sx*.5f*pc.tyre_width(w),0.f,0.f),1.f));
                X.hit(J, p, right * sx, 24.0f, 0.0f, "test: a blow on a wheel's face");
            } else if (what == "roof" || what == "roll") {
                PhysicsWorld::VehicleState vs;
                if (eng.physics_->vehicle_state(vs)) {
                    const glm::vec3 v = vs.velocity;
                    const glm::vec3 o(vs.body[3]);
                    const float yaw = std::atan2(-fwd.x, -fwd.z);
                    if (what == "roof") {
                        eng.physics_->vehicle_teleport(o + glm::vec3(0.0f, 1.6f, 0.0f), yaw, 3.14159265f);
                        eng.physics_->vehicle_push(glm::vec3(v.x, 0.0f, v.z) * J.tune.mass);
                    } else {
                        const float I = J.tune.mass * (1.8f * 1.8f + 1.4f * 1.4f) / 12.0f * 1.3f;
                        eng.physics_->vehicle_push(up * (J.tune.mass * 4.5f));
                        eng.physics_->vehicle_angular_impulse(fwd * (I * 7.0f));
                    }
                    X.blow_skip = 3;
                }
            } else if (what.rfind("crack", 0) == 0 || what.rfind("smash", 0) == 0) {
                const int w = std::clamp(std::atoi(what.c_str() + 5), 0, car_damage::kWindows - 1);
                if (J.n_win[w]) {
                    const glm::vec3 mid = 0.5f * (J.win_lo[w] + J.win_hi[w]);
                    glm::vec3 nl = w >= car_damage::kWinDoorL ? glm::vec3(mid.x < 0.0f ? -1.0f : 1.0f, 0.0f, 0.0f) : w == car_damage::kWinFront ? glm::normalize(glm::vec3(0.0f, 0.6f, -1.0f)) : glm::normalize(glm::vec3(0.0f, 0.6f, 1.0f));
                    // (off the middle a little: the web is not drawn dead centre)
                    const glm::vec3 lp = mid + glm::vec3(w >= car_damage::kWinDoorL ? 0.0f : 0.18f * (J.win_hi[w].x - mid.x), -0.15f * (J.win_hi[w].y - mid.y), w >= car_damage::kWinDoorL ? 0.2f * (J.win_hi[w].z - mid.z) : 0.0f);
                    X.hit(J, glm::vec3(B * glm::vec4(lp, 1.0f)), glm::normalize(glm::vec3(B * glm::vec4(nl, 0.0f))), what[0] == 'c' ? 7.0f : 15.0f, 0.0f, "test: a blow at a window");
                }
            } else if (what == "engine") {
                float hx, z0, z1; J.body_box(hx, z0, z1);
                const bool rear=C->model->pieces.rear_engine;
                X.hit(J,glm::vec3(B*glm::vec4(.1f,.6f,rear ? z1:z0,1.f)),rear ? -fwd:fwd,26.f,0.f,
                      rear ? "test: rear engine hit":"test: front engine hit");
            } else if (what == "fire") {
                car_damage::start_fire(C->st, 0.0f); ++C->changes;
            } else if (what == "total") {
                C->st.fire_total = true; ++C->st.gen; ++C->changes;
            } else if (what.rfind("age", 0) == 0) {
                C->st.fire_age = float(std::atof(what.c_str() + 3)); if (C->st.fire == crashfx::kNoFire) C->st.fire = crashfx::kBurning; ++C->st.gen; ++C->changes;
            } else if (what.rfind("push", 0) == 0) {
                PhysicsWorld::VehicleState vs;
                if (eng.physics_->vehicle_state(vs)) {
                    const float want = float(std::atof(what.c_str() + 4)) / 3.6f;
                    eng.physics_->vehicle_push(fwd * (J.tune.mass * std::max(0.0f, want - glm::dot(vs.velocity, fwd))));
                    X.blow_skip = 3;
                }
            }
        }
    }

    // which cars the NPC world lends (every machine works their damage out alike: no events for them)
    static std::vector<const JeepState*> npc;
    npc.clear();
    for (const NpcCar& nc : eng.npc_cars_) if (nc.agent >= 0 && nc.car) npc.push_back(nc.car);

    for (auto& kv : X.cars) {
        JeepState& J = *const_cast<JeepState*>(static_cast<const JeepState*>(kv.first));
        CarDamageState::Car& C = *kv.second;
        if (!C.model) continue;
        car_damage::State& S = C.st;
        const bool is_npc = std::find(npc.begin(), npc.end(), &J) != npc.end();
        // (this machine decides for this car: it simulates it, or nobody does - alone, or the host for a car nobody owns)
        const bool speak = J.net_mine || (&J == eng.jeep_ && J.spawned) || !eng.net_ || (J.net_owner == 0 && eng.net_->role() == net::Role::Host);
        C.last_closing *= std::exp(-4.0f * dt);
        // THE TUMBLE (car_damage hit: panes cost more while the car turns over): over past 70 degrees, or turning fast about a level axis
        if (J.posed) {
            const glm::vec3 up(J.st.body[1]);
            S.tumble = (glm::normalize(up).y < 0.35f) ? 1.0f : 0.0f;
        }
        // ---- FIRE
        if (!fx_off()) {
            // (a destroyed engine: its chance once - the machine that speaks for the car; an NPC car on every machine alike)
            if (S.fire == crashfx::kNoFire && !C.fire_decided && (speak || is_npc) && J.posed) {
                C.fire_check_t -= dt;
                if (C.fire_check_t <= 0.0f) {
                    C.fire_check_t = 0.5f;
                    if (car_engine_health(J) <= crashfx::kFireDeadHealth) {
                        C.fire_decided = true;
                        const uint32_t seed = uint32_t(S.gen) * 2654435761u ^ uint32_t(J.net_key) * 40503u ^ uint32_t(S.marks.size()) * 977u;
                        if (crashfx::fire_from_dead_engine(seed)) {
                            car_damage::start_fire(S, crashfx::ignite_delay(seed));
                            ++C.changes;
                            if (fx_log()) log::infof("[crashfx] %s: the destroyed engine catches fire in %.1f s", J.dir.c_str(), double(-S.fire_age));
                        } else if (fx_log()) log::infof("[crashfx] %s: the engine is destroyed - it does not catch fire", J.dir.c_str());
                    }
                }
            }
            // A reloaded wreck can already have finished smoking.
            if (S.exploded || (S.fire && S.fire_total && crashfx::fire_look(S.fire_age,true).charred))
                C.scorch.apply(eng.jeep_draw_,J.draw_first,J.n_parts());
            if (S.fire != crashfx::kNoFire && S.fire_age < crashfx::fire_end(S.fire_total) + crashfx::kSmokeAfter) {      // (its last smoke too)
                S.fire_age += dt;
                // (a total wreck spreads into the cabin: decided by the one that speaks for it, upgraded only)
                if (!S.fire_total && (speak || is_npc) && S.fire_age < crashfx::kSpreadAt &&
                    crashfx::total_wreck(lost_pieces(S.lost), car_damage::max_displacement(S.cage), S.exploded)) { S.fire_total = true; ++S.gen; ++C.changes; }
                auto f = crashfx::fire_look(S.fire_age, S.fire_total);
                // Decide before distance culling, flame flicker or particle settings.
                // A blast already handled its occupants in car_explode_fx.
                if (is_npc && J.posed && !C.cabin_hit && !S.exploded && f.cabin >= .5f) {
                    C.cabin_hit = true;
                    car_cabin_hit(J, glm::vec3(J.st.body * glm::vec4(J.hip,1.f)), glm::vec3(J.st.body[1]), true);
                }
                if (uint8_t(f.stage) != S.fire) { S.fire = uint8_t(f.stage); ++S.gen; ++C.changes; if (fx_log()) log::infof("[crashfx] %s: the fire %s", J.dir.c_str(), f.stage == crashfx::kBurning ? "burns" : "is out"); }
                C.fire_light = 0.0f;
                if (J.posed && fx && glm::distance(glm::vec3(J.st.body[3]), eye) < 400.0f) {
                    f.flame *= fire_light::fuel(X.fire_seconds, J.net_key);
                    f.cabin *= fire_light::fuel(X.fire_seconds, crashfx::cabin_seed(J.net_key));
                    const glm::mat4& B = J.st.body;
                    const glm::vec3& lo = C.model->shape.lo;
                    const glm::vec3& hi = C.model->shape.hi;
                    const float len = hi.z - lo.z, wid = hi.x - lo.x;
                    const auto& parts=C.model->pieces;
                    const auto bay_z=[&](float depth){return parts.engine_z(lo.z,hi.z,depth);};
                    const float by=parts.deck_height(C.model->shape);
                    const bool bonnet_gone=(S.lost & (1u<<parts.engine_cover()))!=0;
                    const auto toward_cabin=glm::normalize(glm::vec3(B[2]))*(parts.rear_engine ? -1.f:1.f);
                    // Traffic follows a path and has no physics speed. The panel
                    // integrator already measured its displacement this frame.
                    const glm::vec3 vel = is_npc && C.flap_have ? C.flap_v : J.st.velocity;
                    const glm::vec3 wind = fire_plume::road_wind(eng.wind_vel_);
                    const auto air_at = [&](glm::vec3 pos, bool bonnet = true) {
                        const float yaw = is_npc ? 0.f : J.st.angular_velocity.y;
                        const glm::vec3 d = pos - glm::vec3(B[3]);
                        const auto air = fire_plume::vent_airflow(vel, wind, yaw, d);
                        return bonnet ? air.over_bonnet(toward_cabin, hi.y - by, len) : air;
                    };
                    const float floor_y = eng.sys<CarGroundSys>().car_ground(B[3].x, B[3].z);
                    const glm::vec3 wup(0.0f, 1.0f, 0.0f);
                    // (2026-12-13: every point on the CRUSHED body - a front crash pushes the nose back up to half a metre; by the
                    // box as built the grille's flames hung in the air ahead of it. car_damage::on_crushed: the cage's move there)
                    auto at_body = [&](glm::vec3 l) { return glm::vec3(B * glm::vec4(car_damage::on_crushed(S.cage, l), 1.0f)); };
                    // the bay's flames: out of the bonnet's gaps - its back edge at the windscreen, the grille - and under
                    // the nose; a bay with no bonnet burns open, bigger
                    const bool in_vol = C.flame_vol_frame + 3 >= eng.frame_number_;
                    // A panel gap can be narrower than a fluid cell. Give its
                    // surface a short, bright jet carried by the local air.
                    // Only the volume supplies the large plume in this path.
                    if (in_vol && glm::distance(glm::vec3(B[3]), eye) < 55.0f) {
                        auto emit_jet = [&](float& acc, float strength, bool window) {
                            if (strength <= 0.01f) return;
                            const uint32_t n = gpup::take_rate(acc, (window ? 36.0f : 54.0f) * strength, dt);
                            if (!n) return;
                            const float side = r01() < 0.5f ? -1.f : 1.f;
                            const float z = bonnet_gone ? .19f : (r01() < .65f ? .30f : .10f);
                            const glm::vec3 lc = window
                                ? glm::vec3(side*.48f*wid, lo.y+.70f*(hi.y-lo.y), lo.z+(.41f+.23f*r01())*len)
                                : glm::vec3((r01()-.5f)*.60f*wid, by+.10f, bay_z(z));
                            gpup::Burst jet;
                            jet.kind = gpup::Flame;
                            jet.count = n;
                            jet.pos = at_body(lc);
                            jet.pos_jit = glm::vec3(.055f);
                            air_at(jet.pos, !window).launch(jet, 1.9f + 1.1f*strength, .28f + .18f*strength);
                            if (window) jet.vel += glm::vec3(B[0]) * (side*.72f);
                            jet.vel_jit = .50f;
                            jet.size = .14f + .12f*strength;
                            jet.size_jit = .30f;
                            jet.life_jit = .30f;
                            jet.opacity = .20f;
                            jet.floor_y = floor_y;
                            gpup::emit(jet);
                            g_flames += n;
                        };
                        emit_jet(C.ff_flame, f.flame, false);
                        emit_jet(C.ff_ember, f.cabin, true);
                    }
                    if (f.flame > 0.01f && !in_vol) {
                        if (const uint32_t n = gpup::take_rate(C.ff_flame, (bonnet_gone ? 45.0f : 30.0f) * f.flame, dt)) {
                            const int spot = int(r01() * 3.0f);
                            glm::vec3 lc(0.0f, by + 0.02f, bay_z(.30f));
                            if (spot == 1) lc = glm::vec3(0.0f, by - 0.05f, bay_z(.10f));
                            if (spot == 2) lc = glm::vec3(0.0f, lo.y + 0.20f, bay_z(.18f));
                            if (bonnet_gone) lc = glm::vec3(0.0f, by - 0.05f, bay_z(.17f));
                            gpup::Burst b; b.kind = gpup::Flame; b.count = n;
                            b.pos = at_body(lc);
                            b.pos_jit = glm::vec3(0.30f * wid * (0.4f + 0.6f * f.flame), 0.06f, bonnet_gone ? 0.12f * len : 0.16f);
                            air_at(b.pos).launch(b, 1.2f + 1.4f * f.flame, 0.55f + 0.35f * f.flame);
                            b.vel_jit = 0.45f;
                            b.size = (bonnet_gone ? 0.24f : 0.16f) * (0.5f + 0.7f * f.flame); b.size_jit = 0.4f;
                            b.life_jit = 0.35f;
                            b.opacity = 0.42f;      // Additive tongues overlap.
                            b.floor_y = floor_y;
                            gpup::emit(b); g_flames += n;
                        }
                    }
                    // the whole car: out of its windows and from under it
                    if (f.cabin > 0.01f && !in_vol) {
                        if (const uint32_t n = gpup::take_rate(C.ff_ember, 70.0f * f.cabin, dt)) {
                            const glm::vec3 lc(0.0f, lo.y + 0.55f * (hi.y - lo.y), lo.z + (0.35f + 0.45f * r01()) * len);
                            gpup::Burst b; b.kind = gpup::Flame; b.count = n;
                            b.pos = at_body(lc); b.pos_jit = glm::vec3(0.35f * wid, 0.25f, 0.25f * len);
                            air_at(b.pos, false).launch(b, 2.2f, 0.85f);
                            b.vel_jit = 0.6f;
                            b.size = 0.45f; b.size_jit = 0.45f; b.life_jit = 0.35f;
                            b.opacity = 0.5f; b.floor_y = floor_y;
                            gpup::emit(b); g_flames += n;
                        }
                    }
                    // Embers still fly out of the simulated column.
                    if (const float burn = std::max(f.flame, f.cabin); burn > 0.05f && r01() < dt * 6.0f * burn) {
                        gpup::Burst k; k.kind = gpup::Spark; k.hot = true; k.count = 1 + uint32_t(2.0f * burn);
                        k.pos = at_body(glm::vec3(0.0f, by + 0.1f, bay_z(.25f))); k.pos_jit = glm::vec3(0.3f, 0.1f, 0.3f);
                        k.vel = air_at(k.pos).jet(wup * 3.5f); k.vel_jit = 1.5f; k.size = 0.0045f; k.life = 1.15f; k.life_jit = 0.5f;
                        k.color = glm::vec3(1.0f, 0.45f, 0.12f); k.opacity = 0.8f; k.floor_y = floor_y;
                        gpup::emit(k);
                    }
                    // Traffic and player vehicles both feed the smoke solver
                    // in car_smoke_tick, which owns the fallback as well.
                    C.fire_light = f.light;
                    const auto base = at_body(glm::vec3(0.0f, by, bay_z(.22f+.28f*f.cabin)));
                    const auto air = air_at(base, f.cabin < .5f);
                    C.fire_at = base + wup * ((.45f + .3f * f.cabin) * air.lift()) + air.slip * .075f;
                }
            } else C.fire_light = 0.0f;
        }
        const bool lit = C.fire_light > .01f || (S.exploded ? C.since_blast < 60.f : S.burn >= .6f);
        if (fx && lit && J.posed) {
            const auto velocity = is_npc && C.flap_have ? C.flap_v : J.st.velocity;
            C.fire_trail = fire_light::advance_trail(C.fire_trail, fire_plume::road_wind(eng.wind_vel_) - velocity, dt);
        } else C.fire_trail = glm::vec3(0.f);
        // ---- THE NETWORK: what the machine that speaks for a players' car tells (NPC cars: every machine works it out)
        if (eng.net_ && !is_npc && J.net_key && speak) {
            auto send = [&](crashfx::What what, int index, uint8_t value, glm::vec3 a, glm::vec3 b, float v) {
                net::Event e{};
                e.kind = net::Event::CarFx; e.from = eng.net_->id(); e.to = crashfx::pack_to(J.net_key, what, index, value);
                e.a[0] = a.x; e.a[1] = a.y; e.a[2] = a.z; e.b[0] = b.x; e.b[1] = b.y; e.b[2] = b.z; e.v = v;
                eng.net_->send_event(e);
            };
            // (a wheel that came off far from the eye has no body here: it is told all the same)
            for (int w = 0; w < 4; ++w) {
                const uint16_t bit = uint16_t(1u << (car_damage::kWheelBit + w));
                if ((S.lost & bit) && !(C.fx_wheels_sent & bit)) { C.fx_wheels_sent |= bit; send(crashfx::kWheelOff, w, 1, crashfx::throw_velocity(J.st.velocity, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), 0.0f), glm::vec3(0.0f), 0.0f); }
            }
            for (int w = 0; w < car_damage::kWindows; ++w) {
                const bool gone = (S.windows & (1u << w)) != 0;
                // (in steps of 32 of the crack's 255, and when it goes)
                if ((S.crack[w] >> 5) != (C.fx_crack_sent[w] >> 5) || (gone && !(C.fx_windows_sent & (1u << w)))) {
                    C.fx_crack_sent[w] = S.crack[w];
                    if (gone) C.fx_windows_sent |= uint8_t(1u << w);
                    send(crashfx::kPane, w, S.crack[w], glm::vec3(S.crack_uv[w][0], S.crack_uv[w][1], S.crack_seed[w]), glm::vec3(0.0f), gone ? 1.0f : 0.0f);
                }
            }
            const uint8_t fs = uint8_t(S.fire | (S.fire_total ? 4 : 0) | (S.fire_saved<<3));
            if (fs != C.fx_fire_sent) {
                C.fx_fire_sent = fs;
                send(crashfx::kFire,0,S.fire,glm::vec3(0.f),glm::vec3(S.fire_total ? 1.f:0.f,float(S.fire_saved),0.f),S.fire_age);
            }
        }
    }

    // ---- SPARKS OFF SCRAPING STEEL: the players' cars that move, probed against the ground as drawn
    if (fx) {
        // (the ground is hard where the wheels find it so: jeep.cpp "THE GROUND UNDER EACH WHEEL" - the road, paving, a deck)
        auto hard_at = [&](float x, float z, float g) {
            if (on_dirt_road(x, z)) return false;
            return northbank::on_pavement(x,z) || sector_road_paved(x,z,g) || g > world_ground_height(x, z, eng.rt_.water_level, 9) + 0.15f;
        };
        for (JeepState* jp : eng.jeep_all_) {
            if (!jp || !jp->posed) continue;
            JeepState& J = *jp;
            const glm::vec3 o(J.st.body[3]);
            const glm::vec3 vel = J.st.velocity;
            const float speed = glm::length(glm::vec2(vel.x, vel.z));
            auto* C = X.car(J, false);
            if (C) C->scrape_light *= std::exp(-14.0f * dt);
            if (speed < crashfx::kScrapeMin || glm::distance(o, eye) > 220.0f) continue;
            const glm::mat4& B = J.st.body;
            float hx, z0, z1; J.body_box(hx, z0, z1);
            float roof = 1.2f;
            for (const auto& b : J.boxes) roof = std::max(roof, b.center.y + b.half_extents.y);
            const float ylo = C && C->model ? C->model->shape.lo.y + 0.06f : 0.25f;
            const float zm = 0.5f * (z0 + z1);
            glm::vec3 pts[20]; int np = 0;
            for (float sx : { -1.0f, 1.0f }) {
                pts[np++] = { 0.85f * hx * sx, ylo, z0 + 0.15f }; pts[np++] = { 0.85f * hx * sx, ylo, z1 - 0.15f };      // (the sills' ends, the bumpers' corners)
                pts[np++] = { 0.70f * hx * sx, roof, zm - 0.5f }; pts[np++] = { 0.70f * hx * sx, roof, zm + 0.5f };    // (the roof)
                pts[np++] = { hx * sx, 0.5f * (ylo + roof), zm };                                                  // (the flank, on its side)
            }
            pts[np++] = { 0.0f, ylo, z0 + 0.05f }; pts[np++] = { 0.0f, ylo, z1 - 0.05f };      // (a bumper's middle: dragging)
            if (C) for (int w = 0; w < 4; ++w)
                if (C->st.lost & (1u << (car_damage::kWheelBit + w))) pts[np++] = J.wheel_pos[w] - glm::vec3(0.0f, 0.13f, 0.0f);      // (a hub with no wheel on it)
            float total = 0.0f; glm::vec3 lit(0.0f); float lit_w = 0.0f;
            float closest=100.f;
            for (int i = 0; i < np; ++i) {
                const glm::vec3 wp(B * glm::vec4(pts[i], 1.0f));
                const float g = eng.sys<CarGroundSys>().car_ground(wp.x, wp.z);
                const float gap = wp.y - g;
                closest=std::min(closest,gap);
                const float rate = crashfx::road_scrape_rate(speed,gap);
                if (rate <= 0.0f) continue;
                const glm::vec3 at(wp.x, g + 0.02f, wp.z);
                if (!C) C = X.car(J, true);
                if (!C) break;
                if (hard_at(wp.x, wp.z, g)) {
                    if (const uint32_t n = gpup::take_rate(C->ff_scrape, rate, dt)) {
                        gpup::Burst s; s.kind = gpup::Spark; s.count = n;
                        s.pos = at; s.pos_jit = glm::vec3(0.06f, 0.01f, 0.06f);
                        s.vel = vel * 0.8f + glm::vec3(0.0f, 1.0f + 0.05f * speed, 0.0f); s.vel_jit = 1.2f + 0.12f * speed;
                        s.size = 0.0065f; s.size_jit = 0.4f; s.life = 0.30f; s.life_jit = 0.6f;
                        s.color = glm::vec3(1.0f, 0.66f, 0.30f); s.opacity = 1.0f; s.floor_y = g;
                        gpup::emit(s); g_sparks += n;
                    }
                    total += rate; lit += at * rate; lit_w += rate;
                } else if (const uint32_t n = gpup::take_rate(C->ff_dust, 0.12f * rate, dt)) {      // (dirt, grass, sand: dust)
                    gpup::Burst d; d.kind = gpup::Dust; d.count = n;
                    d.pos = at; d.pos_jit = glm::vec3(0.15f, 0.02f, 0.15f);
                    d.vel = vel * 0.3f + glm::vec3(0.0f, 0.8f, 0.0f); d.vel_jit = 0.8f;
                    d.size = 0.25f; d.size_jit = 0.4f; d.life = 1.8f; d.life_jit = 0.4f;
                    d.color = glm::vec3(0.42f, 0.36f, 0.29f); d.opacity = 0.5f; d.floor_y = g;
                    gpup::emit(d);
                }
            }
            if (fx_log() && &J==eng.jeep_ && eng.frame_number_%12==0)
                log::infof("[scrape] %s speed %.1f ylo %.3f gap %.3f rate %.1f contacts %zu",
                    J.dir.c_str(),speed,ylo,closest,total,X.contacts.size());
            // the simulated car's own contacts with what stands: walls, rails, other cars
            if (&J == eng.jeep_ && J.spawned)
                for (const auto& c : X.contacts) {
                    if (c.slide < crashfx::kScrapeMin || std::abs(c.normal.y) > 0.6f) continue;
                    const float rate = crashfx::spark_rate(c.slide, 0.5f);
                    if (!C) C = X.car(J, true);
                    if (!C) break;
                    if (const uint32_t n = gpup::take_rate(C->ff_scrape, rate, dt)) {
                        gpup::Burst s; s.kind = gpup::Spark; s.count = n;
                        s.pos = c.point; s.pos_jit = glm::vec3(0.04f);
                        s.vel = vel * 0.75f - c.normal * 1.0f + glm::vec3(0.0f, 1.2f, 0.0f); s.vel_jit = 1.2f + 0.1f * c.slide;
                        s.size = 0.0065f; s.size_jit = 0.4f; s.life = 0.30f; s.life_jit = 0.6f;
                        s.color = glm::vec3(1.0f, 0.66f, 0.30f); s.opacity = 1.0f; s.floor_y = eng.sys<CarGroundSys>().car_ground(c.point.x, c.point.z);
                        gpup::emit(s); g_sparks += n;
                    }
                    total += rate; lit += c.point * rate; lit_w += rate;
                }
            if (C && lit_w > 0.0f) {
                // (flickering: each frame's sparks are a few, bright for a moment)
                C->scrape_light = std::max(C->scrape_light, crashfx::spark_light(total) * (0.55f + 0.45f * r01()));
                C->scrape_at = lit / lit_w + glm::vec3(0.0f, 0.15f, 0.0f);
            }
        }
        // a hard blow: a shower (steel on steel or stone); on soft ground, dust
        for (const CarDamageState::FxHit& h : X.fx_hits) {
            const int n = crashfx::shower_count(h.closing);
            if (n <= 0 || glm::distance(h.p, eye) > 250.0f) continue;
            const float g = eng.sys<CarGroundSys>().car_ground(h.p.x, h.p.z);
            const bool soft = h.p.y - g < 0.15f && !hard_at(h.p.x, h.p.z, g);
            gpup::Burst s; s.kind = soft ? gpup::Dust : gpup::Spark; s.count = uint32_t(soft ? n / 3 + 1 : n);
            s.pos = h.p; s.pos_jit = glm::vec3(0.1f);
            s.vel = h.n_out * 2.5f + glm::vec3(0.0f, 2.0f, 0.0f); s.vel_jit = soft ? 1.5f : 3.0f + 0.15f * h.closing;
            s.size = soft ? 0.3f : 0.007f; s.size_jit = 0.4f; s.life = soft ? 1.6f : 0.45f; s.life_jit = 0.5f;
            s.color = soft ? glm::vec3(0.42f, 0.36f, 0.29f) : glm::vec3(1.0f, 0.66f, 0.30f); s.opacity = soft ? 0.5f : 1.0f; s.floor_y = g;
            gpup::emit(s);
            if (!soft) g_sparks += uint64_t(n);
            if (!soft && h.closing>6.f) {
                // Dark trim tumbles low, brighter metal chips scatter farther.
                s.kind=gpup::Debris;
                s.count=uint32_t(std::clamp(n/4,2,12));
                s.size=.023f; s.life=2.4f; s.vel_jit=2.6f;
                s.color=glm::vec3(.055f,.061f,.067f);
                gpup::emit(s);
                if (h.closing>12.f) {
                    s.count=1+s.count/2; s.size=.013f; s.vel_jit=4.8f;
                    s.color=glm::vec3(.49f,.50f,.53f);
                    gpup::emit(s);
                    // Torn strips of painted trim and a brief fan of hot
                    // fragments follow the seam sideways across the road.
                    const auto tangent=glm::cross(h.n_out,glm::vec3(0,1,0));
                    for (float side:{-1.f,1.f}) {
                        s.kind=gpup::Debris; s.size=.046f; s.count=uint32_t(std::clamp(int(h.closing/9),1,5));
                        s.life=3.5f; s.vel=h.n_out*1.6f+tangent*(side*2.7f)+glm::vec3(0,1.35f,0);
                        s.vel_jit=1.6f; s.color=glm::vec3(.095f,.099f,.108f);
                        gpup::emit(s);
                        s.kind=gpup::Spark; s.count*=3; s.size=.005f; s.life=.24f;
                        s.vel+=tangent*(side*std::min(10.f,.24f*h.closing));
                        s.color=glm::vec3(1,.42f,.09f);
                        gpup::emit(s); g_sparks+=s.count;
                    }
                }
            }
        }
    }
    X.fx_hits.clear();

    // ---- cost (VIBE_LOG_CRASHFX)
    g_ms += std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    if (++g_frames >= 300) {
        if (fx_log()) {
            int burning = 0, cracked = 0, wheels = 0;
            for (const auto& kv : X.cars) {
                const car_damage::State& S = kv.second->st;
                burning += (S.fire == crashfx::kSmoulder || S.fire == crashfx::kBurning) ? 1 : 0;
                for (int w = 0; w < car_damage::kWindows; ++w) cracked += S.crack[w] ? 1 : 0;
                for (int w = 0; w < 4; ++w) wheels += kv.second->wdebris[w] ? 1 : 0;
            }
            log::infof("[crashfx] cost over 300 frames: %.4f ms a frame (%zu damaged cars, %d fires, %d cracked panes, %d loose wheels; %llu sparks, %llu flames emitted)",
                       g_ms / 300.0, X.cars.size(), burning, cracked, wheels, static_cast<unsigned long long>(g_sparks), static_cast<unsigned long long>(g_flames));
        }
        g_ms = 0.0; g_frames = 0; g_sparks = g_flames = 0;
    }
}

}  // namespace vibe
