// Shots at cars. Test a swept segment in the local frames of the painted panels
// and wheels. Models without panels use the cabin and hull bounds. A shot through
// glass can still reach the person behind it (car_glass_ray and npc_bolt_hits).
//   the damage   car_damage::shot (engine/car_damage.h): a scorch and a small dent where it lands, a tyre
//                blown, a piece whose hinge it lands next to loosened, heat in the engine bay or the fuel
//                tank - the engine's health follows the heat (car_engine_health), it smokes, then burns
//                (flames from the bonnet), and a burning car blows up about 16 s later if left burning.
//                car_explode_fx - the blast (fx.cpp spawn_explosion: fireball, debris, a fire
//                on the ground, the crowd's threat), every piece and window gone, two wheels off, the body
//                charred, cars near it hit and heated, people near it killed, its driver too.
//   a flat tyre  drawn squashed onto its rim (car_wheel_m), sparks off the rim while the car rolls; the
//                car simulated here loses grip and drags on that wheel (jeep.cpp: it pulls to that side).
//   NPC drivers  a shot car brakes to a stop (npc::World::push_car - the host's; a client sends
//                Event::NpcCarPush), the people round hear it (a threat).
//   the network  the shot itself is replayed on every machine (a remote laser shot is the same ray), and
//                a players' car's owner sends its damage (format 4 of the wire: tyres, burn, blown up).
//
// Hooks: VIBE_LOG_CAR_DAMAGE=1 (every shot at a car), VIBE_TEST_CAR_SHOOT=<car>,<frame>,<what>,<n>
// (the player turns to that car - jeep_all_ index, or -1: the nearest NPC car - and fires n laser
// shots 8 frames apart at what: 0 its front left tyre, 1 its engine bay, 2 its fuel tank,
// 3 a row along the side that faces him, every third one at its windows; ,0 at the end: the
// player does not turn - the shot goes off to the side of the view, for a picture of the beam).
#include "engine/world_sound.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/smoke.h"
#include "engine/vk_engine/systems/combat.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/rolling_tyre.h"
#include "engine/vk_engine/state/car_damage.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/car_damage.h"
#include "engine/car_crashfx.h"
#include "engine/gpu_particles.h"
#include "engine/impact_sparks.h"
#include "engine/vk_engine/player/gun_fx_api.h"
#include "engine/fire_plume.h"
#include "engine/net/net.h"
#include "engine/log.h"
#include "npc/npc.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace vibe {

namespace {
bool g_log() { static const bool b = std::getenv("VIBE_LOG_CAR_DAMAGE") != nullptr; return b; }
bool g_off() { static const bool b = std::getenv("VIBE_NO_CAR_DAMAGE") != nullptr; return b; }
// The segment la + t ld (t 0..1) against a box: where it enters (t) and the face's normal. False: missed, or it starts inside.
bool seg_box(glm::vec3 la, glm::vec3 ld, glm::vec3 lo, glm::vec3 hi, float& t, glm::vec3& n, float& t_out) {
    float t0 = 0.0f, t1 = 1.0f;
    int ax = -1; float sg = 0.0f;
    for (int k = 0; k < 3; ++k) {
        if (std::abs(ld[k]) < 1e-8f) { if (la[k] < lo[k] || la[k] > hi[k]) return false; continue; }
        float ta = (lo[k] - la[k]) / ld[k], tb = (hi[k] - la[k]) / ld[k];
        float s = -1.0f;
        if (ta > tb) { std::swap(ta, tb); s = 1.0f; }
        if (ta > t0) { t0 = ta; ax = k; sg = s; }
        t1 = std::min(t1, tb);
        if (t0 > t1) return false;
    }
    if (ax < 0) return false;                 // (inside it from the start: the car the shooter sits in)
    t = t0; t_out = t1; n = glm::vec3(0.0f); n[ax] = sg;
    return true;
}
}  // namespace

bool CarCrashSys::car_tyre_flat(const JeepState& J, int w) const {
    if (!eng.cdmg_ || w < 0 || w > 3) return false;
    auto it = eng.cdmg_->cars.find(&J);
    return it != eng.cdmg_->cars.end() && it->second && (it->second->st.flat & (1u << w));
}

bool CarCrashSys::car_shot_find(glm::vec3 a, glm::vec3 b, glm::vec3& hit, glm::vec3& n_out, JeepState*& car, size_t* panel) {
    car = nullptr;
    if (panel) *panel = SIZE_MAX;
    if (!eng.cdmg_ || g_off()) return false;
    const glm::vec3 ab = b - a;
    const float L2 = glm::dot(ab, ab);
    if (L2 < 1e-10f) return false;
    const glm::vec3 low = glm::min(a,b), high = glm::max(a,b);
    float best = 2.0f;
    auto test = [&](JeepState* c) {
        if (!c || !c->posed || !c->loaded) return;
        const glm::vec3 cc(c->st.body[3]);
        const float tc = std::clamp(glm::dot(cc - a, ab) / L2, 0.0f, 1.0f);
        const glm::vec3 gap = a + ab * tc - cc;
        if (glm::dot(gap, gap) > 81.f) return;
        // Trace the actual doors, bonnet and body. Their draw transforms include
        // hinge motion. Glass and the unoccupied space above a door stay open.
        auto model = eng.cdmg_->models.find(c->dir);
        const bool trace = panel && model != eng.cdmg_->models.end() && model->second && !model->second->sheets().empty();
        if (trace) {
            for (const auto& part : model->second->panels) {
                const size_t slot = c->draw_first + part.offset;
                if (slot >= eng.jeep_draw_.size()) continue;
                const auto& g = eng.jeep_draw_[slot];
                if (glm::any(glm::greaterThan(low,g.bmax)) || glm::any(glm::lessThan(high,g.bmin))) continue;
                const glm::mat4 inv = glm::inverse(g.xf);
                const glm::vec3 o(inv * glm::vec4(a,1)), delta = glm::mat3(inv)*ab;
                glm::vec3 normal;
                if (part.trace(o,delta,best,normal)) {
                    *panel = slot;
                    car = c;
                    n_out = glm::normalize(glm::transpose(glm::mat3(inv))*normal);
                }
            }
        }
        glm::vec3 lo(-0.9f, 0.2f, -2.2f), hi(0.9f, 1.5f, 2.2f);
        float hx = 0.9f;
        const auto* body=model!=eng.cdmg_->models.end() ? model->second.get():nullptr;
        if (body && body->shape.hi.y>body->shape.lo.y) {
            lo=body->shape.lo; hi=body->shape.hi; hx=body->shape.hull_x;
        } else { float z0, z1; c->body_box(hx, z0, z1); lo = { -hx, 0.2f, z0 }; hi = { hx, 1.5f, z1 }; }
        hx = std::clamp(hx, 0.3f, std::max(std::abs(lo.x), std::abs(hi.x)));
        // the windows: the belt line (the side windows' foot) and the cabin's length
        float belt = hi.y, cz0 = 1e9f, cz1 = -1e9f;
        bool any_win = false;
        for (int w = 0; w < car_damage::kWindows; ++w) {
            if (!c->n_win[w]) continue;
            any_win = true;
            if (w >= car_damage::kWinDoorL) belt = std::min(belt, c->win_lo[w].y);
            cz0 = std::min(cz0, c->win_lo[w].z); cz1 = std::max(cz1, c->win_hi[w].z);
        }
        if (!any_win || cz0 > cz1) { cz0 = lo.z; cz1 = hi.z; }
        const glm::mat4 inv = glm::inverse(c->st.body);
        const glm::vec3 la(inv * glm::vec4(a, 1.0f)), ld = glm::vec3(inv * glm::vec4(b, 1.0f)) - la;
        float t_car = 2.0f, t_exit = 2.0f; glm::vec3 n_car(0.0f);
        int which = -1;                                   // 0 the body below the windows, 1 the cabin, 2 a wheel
        auto box = [&](glm::vec3 bl, glm::vec3 bh, int kind) {
            float t, t1; glm::vec3 n;
            if (bh.y > bl.y && seg_box(la, ld, bl, bh, t, n, t1) && t < t_car) { t_car = t; t_exit = t1; n_car = n; which = kind; }
        };
        if (!trace) {
            box({ -hx, lo.y, lo.z }, { hx, belt, hi.z }, 0);
            if (belt < hi.y - 0.05f) box({ -hx * 0.92f, belt, cz0 }, { hx * 0.92f, hi.y, cz1 }, 1);
        }
        const auto* damage=eng.cdmg_->car(*c,false);
        for (int w = 0; w < 4; ++w) {
            if (damage && (damage->st.lost & (1u<<(car_damage::kWheelBit+w)))) continue;
            const auto centre=body ? body->pieces.wheel[w]:c->wheel_pos[w];
            const float width=body ? body->pieces.tyre_width(w):c->wheel_width;
            const float radius=body ? body->pieces.tyre_radius(w):c->wheel_radius;
            if (bullet_mark::tyre(la-centre,ld,.5f*width,radius,t_car,n_car)) which=2;
        }
        if (t_car > 1.0f || t_car >= best) return;
        // (in through a window - the cabin's face within a window's box: the glass is car_glass_ray's, whoever sits
        //  there npc_bolt_hits'; the shot goes on 0.8 m into the car - the seats, the dashboard, the bulkhead - and lands there)
        if (which == 1) {
            const glm::vec3 lp = la + ld * t_car;
            for (int w = 0; w < car_damage::kWindows; ++w)
                if (c->n_win[w] && glm::all(glm::greaterThanEqual(lp, c->win_lo[w] - glm::vec3(0.06f))) && glm::all(glm::lessThanEqual(lp, c->win_hi[w] + glm::vec3(0.06f)))) {
                    t_car = std::min(t_car + 0.8f / std::max(glm::length(ld), 1e-3f), std::max(t_car, t_exit - 0.01f));
                    break;
                }
            if (t_car > 1.0f || t_car >= best) return;
        }
        best = t_car;
        if (panel) *panel = SIZE_MAX;
        car = c;
        n_out = glm::normalize(glm::vec3(c->st.body * glm::vec4(n_car, 0.0f)));
    };
    for (JeepState* c : eng.jeep_all_) test(c);
    for (const NpcCar& nc : eng.npc_cars_) if (nc.agent >= 0) test(nc.car);
    if (!car) return false;
    hit = a + ab * best;
    return true;
}

auto CarCrashSys::car_at(glm::vec3 p, float skin) const -> JeepState* {
    if (!eng.cdmg_) return nullptr;
    const auto holds = [&](const JeepState& J) {
        if (!J.posed || glm::distance(glm::vec3(J.st.body[3]), p) > 9.0f) return false;
        glm::vec3 lo(-0.9f, 0.2f, -2.2f), hi(0.9f, 1.5f, 2.2f);
        if (auto it = eng.cdmg_->models.find(J.dir); it != eng.cdmg_->models.end() && it->second) { lo = it->second->shape.lo; hi = it->second->shape.hi; }
        const glm::vec3 l(glm::inverse(J.st.body) * glm::vec4(p, 1.0f));
        return l.x > lo.x - skin && l.x < hi.x + skin && l.y > lo.y + 0.06f && l.y < hi.y + skin && l.z > lo.z - skin && l.z < hi.z + skin;
    };
    for (JeepState* J : eng.jeep_all_) if (J && holds(*J)) return J;
    for (const NpcCar& nc : eng.npc_cars_) if (nc.agent >= 0 && holds(*nc.car)) return nc.car;
    return nullptr;
}

void CarCrashSys::car_shot_apply(JeepState& J, glm::vec3 hit, glm::vec3 dir, bool ours, size_t panel, glm::vec3 normal, float scale) {
    if (!eng.cdmg_ || g_off()) return;
    auto* C = eng.cdmg_->car(J, true);
    if (!C || !C->model) return;
    const glm::mat4 inv = glm::inverse(J.st.body);
    const glm::vec3 lp(inv * glm::vec4(hit, 1.0f)), ld(inv * glm::vec4(dir, 0.0f));
    if (panel < eng.jeep_draw_.size() && !C->st.exploded) {
        Decal d;
        d.panel = panel;
        d.ttl = 300.f;
        const auto local = glm::inverse(eng.jeep_draw_[panel].xf);
        d.mark = bullet_mark::make(hit, normal, dir, bullet_mark::Paint, scale, frand(eng.spawn_rng_state_)).transformed(local);
        eng.sys<CombatSys>().add_impact_decal(d);
    }
    const float burn0 = C->st.burn;
    const car_damage::ShotOut o = car_damage::shot(C->st, C->model->pieces, lp, ld, C->model->toughness, scale);
    ++C->changes; C->placed_dirty = true;
    if (eng.world_sound_) eng.world_sound_->impact(o.tyre >= 0 ? impact_audio::Tyre : impact_audio::Panel, hit);
    // sparks off the metal (a tyre: its air comes out in a thin jet with crumbs of rubber instead)
    if (gpup::on()) {
        gpup::Burst s; s.kind = o.tyre >= 0 ? gpup::Debris : gpup::Spark;
        s.count = o.tyre >= 0 ? 8 : 10;
        s.pos = hit - dir * 0.03f; s.pos_jit = glm::vec3(0.02f);
        const glm::vec3 n = glm::dot(normal, normal) > 0.5f && glm::dot(normal, dir) < 0.0f ? glm::normalize(normal) : glm::normalize(-dir + glm::vec3(0.0f, 0.3f, 0.0f));
        s.vel = glm::normalize(n + glm::reflect(dir, n) * 0.8f) * (o.tyre >= 0 ? 2.6f : 6.0f); s.cone = 0.5f; s.speed_jit = 0.6f; s.vel_jit = 1.0f;
        s.size = o.tyre >= 0 ? 0.006f : 0.0016f; s.life = o.tyre >= 0 ? 2.2f : 0.3f; s.life_jit = 0.4f;      // (steel's flecks: engine/impact_sparks.h, 2026-12-04)
        s.color = o.tyre >= 0 ? glm::vec3(0.03f) : glm::vec3(1.0f, 0.6f, 0.25f);
        s.floor_y = eng.sys<CarGroundSys>().car_ground(hit.x, hit.z) - 0.02f;
        gpup::emit(s);
        if (o.tyre >= 0) { gunfx_wisp(hit + n * 0.01f, n, 0.8f, 0.55f, 0.6f); gunfx_wisp(hit + n * 0.01f, glm::normalize(n + glm::vec3(0.0f, 0.35f, 0.0f)), 0.6f, 0.75f, 0.9f); }
        // ON SHEET METAL (2027-01-01): the strike's flash and its wisp, now and then a ricochet (gun_fx.cpp), and the paint that
        // springs off round the dent: flakes of the panel's own colour, with a little of the filler under it
        if (o.tyre < 0) {
            if (gunfx_impact(hit, n, dir, int(impact_sparks::Mat::Metal), s.floor_y) && eng.world_sound_) eng.world_sound_->impact(impact_audio::Ricochet, hit);
            glm::vec3 paint(0.6f);
            if (panel < eng.jeep_draw_.size()) { const auto& g = eng.jeep_draw_[panel]; paint = g.tex_albedo >= 0 ? g.tint * 0.75f : g.fallback; }
            gpup::Burst f; f.kind = gpup::Debris; f.count = 7;
            f.pos = hit + n * 0.015f; f.pos_jit = glm::vec3(0.02f);
            f.vel = n * 2.4f + glm::vec3(0.0f, 0.7f, 0.0f); f.cone = 0.5f; f.speed_jit = 0.6f; f.vel_jit = 0.8f;
            f.size = 0.0045f; f.size_jit = 0.6f; f.life = 2.4f; f.life_jit = 0.4f;
            f.color = glm::clamp(paint, glm::vec3(0.02f), glm::vec3(0.9f)); f.floor_y = s.floor_y;
            gpup::emit(f);
            f.count = 3; f.size = 0.003f; f.color = glm::vec3(0.42f, 0.40f, 0.38f);
            gpup::emit(f);
        }
    }
    // the NPC world: people hear it; its car brakes to a stop (a blown tyre, a hot engine: at once; else it may drive on)
    int agent = -1;
    for (const NpcCar& nc : eng.npc_cars_) if (nc.car == &J) agent = nc.agent;
    if (eng.npc_ && ours) {
        eng.npc_->threat(npc::Threat{ hit, npc::crowd::kShotDb - 6.0f, npc::ThreatKind::Shot });
        if (agent >= 0 && agent < int(eng.npc_views_.size()) && (o.tyre >= 0 || C->st.burn > 0.25f)) {
            const npc::View& v = eng.npc_views_[size_t(agent)];
            const glm::vec3 dv = -glm::vec3(std::sin(v.yaw), 0.0f, -std::cos(v.yaw)) * v.speed;
            if (glm::length(dv) > 0.3f) {
                if (!eng.npc_->replica()) eng.npc_->push_car(agent, dv, 0.0f);
                else if (eng.net_) {
                    net::Event e{};
                    e.kind = net::Event::NpcCarPush; e.from = eng.net_->id(); e.to = uint32_t(agent);
                    e.a[0] = dv.x; e.a[2] = dv.z; e.b[0] = 0.0f;
                    eng.net_->send_event(e);
                }
            }
        }
    }
    if (g_log() || std::getenv("VIBE_LOG_BOLT"))
        log::infof("[car shot] %s%s at (%.2f, %.2f, %.2f) of the car: %s%s%s, burn %.2f -> %.2f%s",
                   J.dir.c_str(), agent >= 0 ? " (NPC)" : "", double(lp.x), double(lp.y), double(lp.z),
                   o.tyre >= 0 ? "a tyre blown" : o.bay ? "the engine bay" : o.tank ? "the fuel tank" : "the body",
                   o.off ? ", a piece off" : "", o.tyre >= 0 ? (o.tyre == 0 ? " (front left)" : o.tyre == 1 ? " (front right)" : o.tyre == 2 ? " (rear left)" : " (rear right)") : "",
                   double(burn0), double(C->st.burn), o.ignited ? ", fuel fire started" : "");
}

void CarCrashSys::car_damage_reset(JeepState& J) {
    if (!eng.cdmg_) return;
    auto it = eng.cdmg_->cars.find(&J);
    if (it == eng.cdmg_->cars.end() || !it->second || !it->second->model) return;
    CarDamageState::Car& C = *it->second;
    std::erase_if(eng.decals_, [&](const Decal& d) {
        return d.panel >= J.draw_first && d.panel - J.draw_first < J.n_parts();
    });
    if (C.st.gen==0 && C.st.marks.empty() && C.scorch.saved.empty() &&
        C.engine>=1.f && C.running_gear.repair_need()==0 && C.running_gear.heat==0) return;
    for (int p = 1; p < car_damage::kPieces; ++p) if (C.debris[p] && eng.physics_) { eng.physics_->remove_body(C.debris[p]); C.debris[p] = 0; }
    for (int w = 0; w < 4; ++w) if (C.wdebris[w] && eng.physics_) { eng.physics_->remove_body(C.wdebris[w]); C.wdebris[w] = 0; }
    C.scorch.restore(eng.jeep_draw_,J.draw_first);
    const uint16_t g = C.st.gen;
    C.st.reset(C.model->cage);
    for (auto& s:C.flap) s={};
    for (auto& mount:C.mounted) mount={};
    for (auto& pose:C.debris_pose) pose={};
    for (auto& launch:C.release) launch={};
    C.flap_have=false;
    C.flap_acc=glm::vec3(0);
    J.broken_heads=0; C.lens_gen=~0u; C.drip_in=0;
    C.st.gen = uint16_t(g + 1);
    C.lost_seen = 0; C.windows_seen = 0; C.exploded_seen = false; C.blasted = 0;
    C.running_gear = {}; C.exhaust_leak = 0;
    C.engine = 1.0f; C.engine_gen = 0xFFFFFFFFu;
    C.cabin_hit = false;
    C.fire_acc = C.spark_acc = C.since_blast = 0.0f;
    C.fire_trail = glm::vec3(0.f);
    C.morph_pending = false;       // (a blow's dent not yet handed to the simulated cage is no longer the car's shape)
    // (the crash spectacle's: car_crashfx.cpp)
    for (int w = 0; w < 4; ++w) { C.wthrow_set[w] = false; C.wbody_hh[w] = 0.0f; }
    C.fire_light = C.scrape_light = 0.0f; C.fire_decided = false; C.fire_check_t = 0.0f; C.last_closing = 0.0f;
    C.fx_wheels_sent = 0; for (uint8_t& k : C.fx_crack_sent) k = 0; C.fx_windows_sent = 0; C.fx_fire_sent = 0;
    ++C.changes; C.placed_dirty = true;
}

// Match the seat occupants used by npc_pose, including a traffic car with
// a generated driver and a separate passenger. Never target a person on foot.
void CarCrashSys::car_cabin_hit(JeepState& J, glm::vec3 centre, glm::vec3 up, bool fire) {
    if (!eng.npc_) return;
    for (const NpcCar& nc : eng.npc_cars_) {
        if (nc.car != &J || nc.agent < 0 || size_t(nc.agent) >= eng.npc_views_.size()) continue;
        bool driver = false;
        for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
            const auto& v = eng.npc_views_[i];
            if (v.kind != npc::Kind::Person || int(v.car) != nc.agent) continue;
            if (v.seat == 0) driver = true;
            if (v.hidden) eng.sys<InjurySys>().npc_hit(int(i), centre, up, false, {}, fire);
        }
        if (!driver && eng.npc_views_[nc.agent].pose == npc::Pose::Drive)
            eng.sys<InjurySys>().npc_hit(nc.agent, centre, up, false, {}, fire);
        return;
    }
}

void CarCrashSys::car_explode_fx(JeepState& J) {
    if (!eng.cdmg_) return;
    auto it = eng.cdmg_->cars.find(&J);
    if (it == eng.cdmg_->cars.end() || !it->second) return;
    CarDamageState::Car& C = *it->second;
    const glm::vec3 lo = C.model ? C.model->shape.lo : glm::vec3(-0.9f, 0.2f, -2.2f), hi = C.model ? C.model->shape.hi : glm::vec3(0.9f, 1.5f, 2.2f);
    const glm::mat4& B = J.st.body;
    const glm::vec3 centre(B * glm::vec4(0.0f, lo.y + 0.45f * (hi.y - lo.y), 0.5f * (lo.z + hi.z), 1.0f));
    const glm::vec3 up = glm::normalize(glm::vec3(B[1]));
    // the blast: fireball, debris, a fire left burning on the ground under it, the windows round it, the crowd
    eng.sys<SmokeSys>().spawn_explosion(centre, 0.8f, true);
    C.since_blast = 0.0f; C.blasted = 0;
    // the body charred: every part of it drawn near black (kept to be put back if the model is lent again)
    C.scorch.apply(eng.jeep_draw_,J.draw_first,J.n_parts());
    // the car itself thrown: the one simulated here up and over a little; an NPC car shoved
    const float mass = std::max(J.tune.mass, 600.0f);
    if (&J == eng.jeep_ && J.spawned && eng.physics_ && eng.physics_->vehicle_exists()) {
        eng.physics_->vehicle_impulse(up * (mass * 5.5f), centre + glm::vec3(B * glm::vec4(0.4f, 0.0f, -0.6f, 0.0f)));
        if (eng.cdmg_->self_bending == &J) C.morph_pending = true;      // (the simulated cage takes the blown shape)
    }
    car_cabin_hit(J, centre, up, false);
    // people near it (6 m), the cars near it (8 m: struck from the blast's side, and heated - a burning car may follow)
    // (2026-12-03: THROWN by it - car_hits.cpp npc_blast, npc/hit_physics.h: away from the blast and up, 11 m/s right
    //  at it falling to nothing at 7 m; within 6 m it kills. Was a shot's reaction: they sank where they stood.)
    npc_blast(centre, 7.0f, 11.0f);
    auto near_car = [&](JeepState* c) {
        if (!c || c == &J || !c->posed) return;
        const glm::vec3 cc(c->st.body[3]);
        const float d = glm::distance(cc, centre);
        if (d > 8.0f) return;
        const glm::vec3 to = glm::normalize(centre - cc + glm::vec3(0.0f, 1e-3f, 0.0f));
        const float k = 1.0f - d / 8.0f;
        eng.cdmg_->hit(*c, cc + to * 1.0f + glm::vec3(0.0f, 0.5f, 0.0f), to, 4.0f + 12.0f * k, 0.0f, "a car blew up beside it");
        if (auto* O = eng.cdmg_->car(*c, true); O && !O->st.exploded) { O->st.burn = std::min(0.97f, O->st.burn + 0.45f * k); ++O->st.gen; ++O->changes; }
    };
    for (JeepState* c : eng.jeep_all_) near_car(c);
    for (const NpcCar& nc : eng.npc_cars_) if (nc.agent >= 0) near_car(nc.car);
    log::infof("[car shot] %s blew up at (%.1f, %.1f, %.1f)", J.dir.c_str(), double(centre.x), double(centre.y), double(centre.z));
}

void CarCrashSys::car_shot_tick(float dt) {
    if (!eng.cdmg_ || g_off()) return;
    const glm::vec3 eye = eng.player_.eye_position();
    // VIBE_TEST_CAR_SHOOT=<car>,<frame>,<what>,<n>: real laser shots from the eye, 8 frames apart
    if (static const char* ts = std::getenv("VIBE_TEST_CAR_SHOOT"); ts) {
        int car = 0, at = 150, what = 0, n = 1, turn = 1;
        std::sscanf(ts, "%d,%d,%d,%d,%d", &car, &at, &what, &n, &turn);
        const int f = int(eng.frame_number_) - at;
        if (f >= 0 && f % 8 == 0 && f / 8 < n) {
            JeepState* J = nullptr;
            if (car >= 0) J = size_t(car) < eng.jeep_all_.size() ? eng.jeep_all_[size_t(car)] : nullptr;
            else {
                float bd = 1e9f;
                for (const NpcCar& nc : eng.npc_cars_)
                    if (nc.agent >= 0 && nc.car->posed) { const float d = glm::distance(glm::vec3(nc.car->st.body[3]), eye); if (d < bd) { bd = d; J = nc.car; } }
            }
            if (J && J->posed) {
                glm::vec3 lo(-0.9f, 0.2f, -2.2f), hi(0.9f, 1.5f, 2.2f);
                if (auto mit = eng.cdmg_->models.find(J->dir); mit != eng.cdmg_->models.end() && mit->second) { lo = mit->second->shape.lo; hi = mit->second->shape.hi; }
                const float len = hi.z - lo.z;
                glm::vec3 l = what == 0 ? J->wheel_pos[0] + glm::vec3(-0.5f * J->wheel_width, 0.0f, 0.0f)
                            : what == 1 ? glm::vec3(0.0f, lo.y + 0.45f * (hi.y - lo.y), lo.z + (J->tune.rear_engine ? .96f:.04f) * len)
                                        : glm::vec3(lo.x * 0.95f, lo.y + 0.30f * (hi.y - lo.y), lo.z + (J->tune.rear_engine ? .55f:.80f) * len);
                if (what == 3) {
                    const int i = f / 8;
                    const float side = glm::dot(eye - glm::vec3(J->st.body[3]), glm::vec3(J->st.body[0])) < 0.0f ? lo.x : hi.x;
                    l = glm::vec3(side * 0.9f, lo.y + (i % 3 == 2 ? 0.74f : 0.42f + 0.05f * float(i % 4)) * (hi.y - lo.y), lo.z + (0.16f + 0.62f * std::fmod(float(i) * 0.618f, 1.0f)) * len);
                }
                const glm::vec3 p(J->st.body * glm::vec4(l, 1.0f));
                const glm::vec3 d = glm::normalize(p - eye);
                if (turn) { eng.player_.yaw = std::atan2(d.x, -d.z); eng.player_.pitch = std::asin(glm::clamp(d.y, -1.0f, 1.0f)); }
                eng.sys<CombatSys>().fire_projectile(eye, d, what == 3);
                log::infof("[car shot] test: shot %d of %d at %s of %s at (%.1f, %.1f, %.1f), %.1f m away (eye %.1f %.1f %.1f)", f / 8 + 1, n, what == 0 ? "the front left tyre" : what == 1 ? "the engine bay" : what == 3 ? "the side" : "the fuel tank", J->dir.c_str(), double(p.x), double(p.y), double(p.z), double(glm::distance(p, eye)), double(eye.x), double(eye.y), double(eye.z));
            }
        }
    }
    for (auto& kv : eng.cdmg_->cars) {
        JeepState& J = *const_cast<JeepState*>(static_cast<const JeepState*>(kv.first));
        CarDamageState::Car& C = *kv.second;
        if (!C.model) continue;
        C.since_blast += dt;
        // a burning car burns on to the blast (~16 s from the first flames)
        if (!C.st.exploded && C.st.burn >= crashfx::kFuelIgnition) {
            C.st.burn = std::min(1.0f, C.st.burn + dt * crashfx::kTankBurnRate);
            if (C.st.burn >= 1.0f) { car_damage::explode(C.st, C.model->pieces); ++C.changes; C.placed_dirty = true; }
        }
        if (C.st.exploded && !C.exploded_seen) {
            C.exploded_seen = true;
            if (J.posed && glm::distance(glm::vec3(J.st.body[3]), eye) < 1500.0f) car_explode_fx(J);
        }
        if (!J.posed || glm::distance(glm::vec3(J.st.body[3]), eye) > 300.0f || !gpup::on()) continue;
        const glm::vec3& lo = C.model->shape.lo;
        const glm::vec3& hi = C.model->shape.hi;
        const glm::mat4& B = J.st.body;
        // the pieces the blast tore off are thrown out hard (they were made by car_damage_tick this frame or the last)
        if (C.st.exploded && C.since_blast < 0.5f && eng.physics_)
            for (int p = 1; p < car_damage::kPieces; ++p)
                if (C.debris[p] && !(C.blasted & (1u << p))) {
                    C.blasted |= uint16_t(1u << p);
                    const glm::vec3 h = glm::max(C.model->pieces.h[p], glm::vec3(0.03f));
                    const float mass = 350.0f * 8.0f * h.x * h.y * h.z;
                    glm::vec3 out(B * glm::vec4(C.model->pieces.c[p].x, 0.0f, C.model->pieces.c[p].z, 0.0f));
                    out = glm::length(out) > 1e-3f ? glm::normalize(out) : glm::vec3(0.0f);
                    eng.physics_->apply_impulse(C.debris[p], (out * 7.0f + glm::vec3(0.0f, 9.0f, 0.0f)) * mass);
                }
        // flames: from the bonnet while it burns, from the whole wreck for a minute after the blast
        const auto fire = crashfx::fuel_sources(C.st.burn, C.st.exploded, C.since_blast);
        if (fire.flame > 0.f || fire.cabin > 0.f) {
            const float rate = C.st.exploded
                ? 70.f * fire.cabin * fire_light::fuel(eng.cdmg_->fire_seconds, crashfx::cabin_seed(J.net_key))
                : 35.f * fire.flame * fire_light::fuel(eng.cdmg_->fire_seconds, J.net_key);
            if (const uint32_t nf = gpup::take_rate(C.fire_acc, rate, dt)) {
                const auto& parts=C.model->pieces;
                const glm::vec3 lc = C.st.exploded ? glm::vec3(0.0f, lo.y + 0.55f * (hi.y - lo.y), 0.5f * (lo.z + hi.z))
                    : car_damage::on_crushed(C.st.cage,{0.f,parts.deck_height(C.model->shape),parts.engine_z(lo.z,hi.z,.15f)});
                gpup::Burst b; b.kind = gpup::Flame; b.count = nf;
                b.pos = glm::vec3(B * glm::vec4(lc, 1.0f)); b.pos_jit = glm::vec3(0.5f * (hi.x - lo.x) * 0.6f, 0.15f, C.st.exploded ? 0.35f * (hi.z - lo.z) : 0.3f);
                const glm::vec3 vel = C.flap_have && !J.driving ? C.flap_v : J.st.velocity;
                auto air = fire_plume::airflow(vel, fire_plume::road_wind(eng.wind_vel_));
                if (!C.st.exploded)
                    air = air.over_bonnet(glm::normalize(glm::vec3(B[2]))*(parts.rear_engine ? -1.f:1.f), hi.y - lc.y, hi.z - lo.z);
                const bool in_vol = C.flame_vol_frame != 0 && C.flame_vol_frame + 3 >= eng.frame_number_;
                air.launch(b, 1.4f, in_vol ? .32f : .7f);
                b.vel_jit = 0.5f;
                b.size = C.st.exploded ? 0.45f : 0.30f; b.size_jit = 0.4f; b.life_jit = 0.35f;
                b.opacity = in_vol ? .20f : .85f;
                b.floor_y = eng.sys<CarGroundSys>().car_ground(b.pos.x, b.pos.z);
                gpup::emit(b);
            }
        }
        // a flat tyre's rim on the road: sparks while the car rolls
        const float v = glm::length(J.st.velocity);
        if ((C.st.flat & 0x0F) && v > 3.0f)
            if (const uint32_t ns = gpup::take_rate(C.spark_acc, std::min(60.0f, 4.0f * v), dt))
                for (int w = 0; w < 4; ++w) {
                    if (!(C.st.flat & (1u << w)) || (C.st.lost & (1u << (car_damage::kWheelBit + w)))) continue;
                    gpup::Burst s; s.kind = gpup::Spark; s.count = ns;
                    if (J.st.rolling_scale[w]>0 && (!J.st.wheel_contact[w] || J.st.rolling_scale[w]>.8f)) continue;
                    s.pos=glm::vec3(J.st.wheel[w][3])-glm::vec3(B[1])*rolling_radius(J.st,w,J.wheel_radius);
                    s.pos_jit=glm::vec3(.04f);
                    s.vel = -J.st.velocity * 0.35f + glm::vec3(0.0f, 1.5f, 0.0f); s.cone = 0.6f; s.speed_jit = 0.6f; s.vel_jit = 1.5f;
                    s.size = 0.008f; s.life = 0.5f; s.life_jit = 0.4f; s.color = glm::vec3(1.0f, 0.62f, 0.25f);
                    s.floor_y = eng.sys<CarGroundSys>().car_ground(s.pos.x, s.pos.z) - 0.02f;
                    gpup::emit(s);
                }
    }
}

}  // namespace vibe
