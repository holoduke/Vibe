// PEBBLES OFF THE WHEELS (2026-12-13; docs/ARCHITECTURE.md "Pebbles off the wheels"). The maths is engine/pebbles.h
// (tests [pebbles]); this is the engine's side:
//
//   pebbles_wheel   a wheel on the ground, told every frame by whoever knows the wheel (car_smoke.cpp: the driven car and
//                   remote players' cars from car_tyre_smoke, NPC traffic on dirt from car_smoke_tick): the stones it throws
//                   this frame - thrown clear, or carried up into its arch - and a little grit as GPU particles.
//   pebbles_draw    once a frame from render_world: the simulation (first), then ONE instanced draw per stone shape and
//                   level into the G-buffer - real small meshes (the stone carpet's, engine/stone_carpet.h), lit and
//                   shadowed by the deferred pass like everything else. Stones live on the CPU: a packed array, a fixed
//                   budget by the setting `pebble_quality`.
//   the sound       a spray loop by the stones thrown a second, and pings by the hits in the arch and on bodies
//                   (engine/pebble_synth.h) - a source of its own; engine and tyre sounds are not touched.
//
// Nothing is replicated: every machine makes them from the motion of the cars it shows.
// Hooks: VIBE_NO_PEBBLES=1, VIBE_PEBBLE_QUALITY=<0..3>, VIBE_LOG_PEBBLES=1 (a line a second), VIBE_TEST_PEBBLES=<stones a
// second> (the rear wheels of every car told here throw that many as if spinning at 12 m/s, on any ground, standing too).
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/pebbles.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/pebble_synth.h"
#include "engine/stone_carpet.h"
#include "engine/gpu_particles.h"
#include "engine/world_sound.h"
#include "engine/audio.h"
#include "engine/cpu_prof.h"
#include "engine/vk_pipelines.h"
#include "engine/globe.h"
#include "engine/log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

#ifndef VIBE_SHADER_DIR
#define VIBE_SHADER_DIR "shaders"
#endif

namespace vibe {

namespace {
pebbles::PebbleState g_pb;

bool hook_off() { static const bool b = std::getenv("VIBE_NO_PEBBLES") != nullptr; return b; }      // VIBE_NO_PEBBLES=1: no stones off the wheels
bool log_on() { static const bool b = std::getenv("VIBE_LOG_PEBBLES") != nullptr; return b; }       // VIBE_LOG_PEBBLES=1: once a second - live, thrown, hits, CPU time
float test_rate() { static const float r = [] { const char* e = std::getenv("VIBE_TEST_PEBBLES"); return e ? float(std::atof(e)) : 0.0f; }(); return r; }      // VIBE_TEST_PEBBLES=<stones a second>: the rear wheels throw that many, on any ground
int quality_of(int setting) {
    static const int forced = [] { const char* e = std::getenv("VIBE_PEBBLE_QUALITY"); return e ? std::clamp(std::atoi(e), 0, 3) : -1; }();      // VIBE_PEBBLE_QUALITY=<0..3>: wins over the setting
    return hook_off() ? 0 : forced >= 0 ? forced : std::clamp(setting, 0, 3);
}
const int kShapeOf[pebbles::kShapes] = { 0, 2, 3, 5, 7 };      // the carpet's shapes used: three angular, a slab, a rounded one

glm::vec3 to_world(const pebbles::Wheel& w, glm::vec3 l) { return w.fw * l.x + w.up * l.y + w.out * l.z; }
}  // namespace

// ---- a wheel's stones of this frame ------------------------------------------------------------------------------------
void CarGroundSys::pebbles_wheel(const void* car, int wheel, const pebbles::Wheel& wh_in, int surf, bool dirt_road, glm::vec3 dust_col, float share, float dt) {
    using namespace pebbles;
    PebbleState& S = g_pb;
    const int cap = budget(quality_of(eng.rt_.pebble_quality));
    if (cap <= 0 || dt <= 0.0f || !globe::current().home) return;
    Wheel wh = wh_in;
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    const float d_eye = glm::distance(wh.centre, eye);
    share *= distance_share(d_eye);
    if (share <= 0.0f) return;
    const float forced = wheel >= 2 ? test_rate() : 0.0f;
    if (forced > 0.0f) { wh.contact = true; wh.loose = 1.0f; wh.tread = glm::dot(wh.vel, wh.fw) + 12.0f; dirt_road = true; }
    // its slot (kept while it is told; one not told for 10 s is taken over)
    Emitter* E = nullptr;
    for (Emitter& e : S.emit) if (e.car == car && e.wheel == wheel) { E = &e; break; }
    if (!E) {
        if (!wh.contact || wh.loose <= 0.0f) return;
        for (Emitter& e : S.emit) if (!e.car || e.seen + 600 < eng.frame_number_) { E = &e; break; }
        if (!E) return;
        *E = Emitter{};
        E->car = car; E->wheel = wheel; E->prev_vel = wh.vel;
    }
    // (the car's own acceleration at the wheel, eased: what a stone in the arch feels)
    const glm::vec3 a_now = glm::clamp((wh.vel - E->prev_vel) / dt, glm::vec3(-15.0f), glm::vec3(15.0f));
    E->acc = E->seen + 1 == eng.frame_number_ ? glm::mix(E->acc, a_now, 0.3f) : glm::vec3(0.0f);
    E->prev_vel = wh.vel;
    E->seen = eng.frame_number_;
    E->w = wh;
    E->ground = ground_of(surf, dirt_road);
    E->dust_col = dust_col;
    E->ground_y = wh.centre.y - wh.radius;
    E->share = share;
    Emission em = emission(wh);
    if (forced > 0.0f) em.rate = forced;
    if (em.rate <= 0.0f) { E->emit_acc = 0.0f; return; }
    // (the budget goes to stones in the air: a new one takes the place of one that lies when the room is full; only when
    //  nearly all of them are moving does the rate fall away)
    const float moving = float(S.n_moving) / float(cap);
    const float rate = em.rate * share * (1.0f - glm::smoothstep(0.80f, 1.0f, moving));
    E->emit_acc += rate * dt;
    int n = int(E->emit_acc);
    E->emit_acc -= float(n);
    n = std::min(n, 32);
    const int slot = int(E - S.emit);
    const bool earthy = dirt_road || surf == 1;           // (clods: earth, not scree or sand)
    int made = 0;
    for (int i = 0; i < n; ++i) {
        Stone s;
        const bool clod = earthy && rnd(S.rng) < kClodShare;
        s.size = clod ? glm::mix(kClodMin, kClodMax, rnd(S.rng)) : size_of(rnd(S.rng));
        float u[6];
        for (float& x : u) x = rnd(S.rng);
        const bool carried = !clod && rnd(S.rng) < em.carry;
        const Launch L = launch(wh, em, carried, s.size, u);
        s.p = L.pos; s.v = L.vel;
        s.state = carried ? kArch : kFly;
        if (!carried) s.p += s.v * (rnd(S.rng) * dt);      // (spread over the frame: no clumps)
        s.prev = carried ? wh.centre + to_world(wh, s.p) : s.p;
        s.emitter = uint16_t(slot);
        s.plane = glm::vec4(wh.up, -glm::dot(wh.up, wh.centre - wh.up * wh.radius));
        // (a stone's colour is THE GROUND'S under the wheel - car_smoke.h ground_dust: dirt brown, scree grey -, greyer and
        //  darker than its dust as stone is, each its own shade; a clod is the earth itself, darker still. Round 3: a fixed
        //  rock grey mixed in and the sky's tint made them pale blue-grey on a brown track)
        const float lum = glm::dot(dust_col, glm::vec3(0.2126f, 0.7152f, 0.0722f));
        s.col = clod ? dust_col * 0.42f : glm::mix(dust_col, glm::vec3(lum), 0.15f + 0.40f * rnd(S.rng)) * (0.42f + 0.30f * rnd(S.rng));
        s.col *= 1.0f - 0.35f * glm::clamp(wh.wet, 0.0f, 1.0f);
        s.seed = rnd(S.rng) * 64.0f;
        s.shape = uint8_t(pcg(S.rng) % uint32_t(kShapes));
        s.flags = clod ? 1 : 0;
        s.rest_life = 0.9f + 1.0f * rnd(S.rng);      // (the room is for stones in the air: one that lies is soon gone)
        // (its spin: about the axle with the tread, scattered)
        const float spin = std::abs(wh.tread) / std::max(wh.radius, 0.1f);
        s.w = wh.out * ((wh.tread < 0.0f ? 1.0f : -1.0f) * spin * (0.5f + rnd(S.rng))) + glm::vec3(rnd(S.rng) - 0.5f, rnd(S.rng) - 0.5f, rnd(S.rng) - 0.5f) * 30.0f;
        const float a = 6.2831853f * rnd(S.rng);
        s.q = glm::angleAxis(a, glm::normalize(glm::vec3(rnd(S.rng) - 0.5f, rnd(S.rng) - 0.5f, rnd(S.rng) - 0.4f)));
        if (int(S.stones.size()) < cap) S.stones.push_back(s);
        else {
            // (full: the place of a stone at rest - looked for from where the last was found, a few tries)
            bool put = false;
            for (int t = 0; t < 24 && !put; ++t) {
                S.recycle = (S.recycle + 1) % uint32_t(S.stones.size());
                if (S.stones[S.recycle].state == kRest) { S.stones[S.recycle] = s; put = true; }
            }
            if (!put) continue;
        }
        ++S.n_moving; ++made;
    }
    S.f_emit += uint32_t(made);
    // THE FINEST FRACTION: grit as GPU particles (chips that fall and bounce - gpu_particles.h Debris), near the eye only;
    // the dust itself is the smoke volume's (car_smoke.cpp)
    if (gpup::on() && d_eye < 30.0f) {
        if (const uint32_t g = gpup::take_rate(E->grit_acc, std::min(rate * 1.5f, 400.0f), dt)) {
            const float u[6] = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
            const Launch L = launch(wh, em, false, 0.006f, u);
            gpup::Burst b; b.kind = gpup::Debris; b.count = std::min(g, 24u);
            b.pos = L.pos; b.pos_jit = glm::vec3(0.06f, 0.03f, 0.06f) + glm::abs(wh.out) * (0.4f * wh.width);
            b.vel = L.vel * 0.8f; b.vel_jit = 0.6f + 0.35f * glm::length(L.vel);
            b.size = 0.004f; b.size_jit = 0.5f;
            b.life = 1.1f; b.life_jit = 0.4f;
            b.color = dust_col * 0.7f; b.opacity = 1.0f;
            b.floor_y = E->ground_y - 0.02f;
            gpup::emit(b);
        }
    }
}

// ---- the simulation ----------------------------------------------------------------------------------------------------
void CarGroundSys::pebbles_sim(float dt) {
    using namespace pebbles;
    PebbleState& S = g_pb;
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    const glm::vec3 wind = eng.wind_vel_ * 0.25f;         // (at the ground the wind is a quarter of the sky's)
    const int cap = std::max(budget(quality_of(eng.rt_.pebble_quality)), 1);
    const bool crowded = float(S.stones.size()) > 0.85f * float(cap);
    // THE CARS' BODIES near the eye, as boxes (sills to roof, between the wheels' outer faces): a stone bounces off another
    // car; its own car is the arch's business
    S.boxes.clear();
    auto add_box = [&](const JeepState* c) {
        if (!c || !c->posed || S.boxes.size() >= 8) return;
        const glm::mat4& B = c->st.body;
        if (glm::distance(glm::vec3(B[3]), eye) > 35.0f) return;
        float hx, z0, z1;
        c->body_box(hx, z0, z1);
        Box b;
        b.m = B; b.inv = glm::inverse(B);
        b.mid = glm::vec3(0.0f, 0.85f, 0.5f * (z0 + z1)); b.half = glm::vec3(hx, 0.60f, 0.5f * (z1 - z0));
        b.vel = c->st.velocity; b.car = c;
        b.centre = glm::vec3(B * glm::vec4(b.mid, 1.0f)); b.reach2 = glm::dot(b.half, b.half);
        S.boxes.push_back(b);
    };
    for (const JeepState* c : eng.jeep_all_) add_box(c);
    for (const NpcCar& c : eng.npc_cars_) if (c.agent >= 0) add_box(c.car);

    int asked_left = 24;       // real ground lookups a frame
    int puffs_left = 6, ticks_left = 12;
    // (the real ground under a stone: its height there, the slope the wheel's own - one height, not three: with two
    //  thousand stones the lookups were a third of the cost)
    auto real_plane = [&](glm::vec3 p, glm::vec3 n) {
        const float h = car_ground(p.x, p.z);
        return glm::vec4(n, -glm::dot(n, glm::vec3(p.x, h, p.z)));
    };
    auto spin_step = [&](Stone& s) {
        // (q += 1/2 w q dt, made unit again: no sine, no cosine - a stone's turn in a frame is small enough)
        const glm::quat dq(0.0f, s.w.x * (0.5f * dt), s.w.y * (0.5f * dt), s.w.z * (0.5f * dt));
        s.q = glm::normalize(s.q + dq * s.q);
    };
    auto release = [&](Stone& s, const Emitter& E) {      // out of the arch, into the world
        const Wheel& w = E.w;
        s.p = w.centre + to_world(w, s.p);
        s.v = w.vel + to_world(w, s.v);
        s.state = kFly;
        s.rest_t = 0.0f;
        s.plane = glm::vec4(w.up, -glm::dot(w.up, w.centre - w.up * w.radius));
    };
    for (size_t i = 0; i < S.stones.size();) {
        Stone& s = S.stones[i];
        bool dead = false;
        s.age += dt;
        const Emitter& E = S.emit[s.emitter % kEmitters];
        switch (s.state) {
        case kArch: {
            if (E.seen + 2 < eng.frame_number_) { release(s, E); break; }      // (its car is no longer told: let go where it was)
            const Wheel& w = E.w;
            const Arch A = arch_of(w.radius, w.width);
            const glm::vec3 a_w = glm::vec3(0.0f, -kG, 0.0f) - E.acc;
            const glm::vec3 acc(glm::dot(a_w, w.fw), glm::dot(a_w, w.up), glm::dot(a_w, w.out));
            // (small steps: the gap between tyre and liner is a hand wide and the tread is fast)
            const int steps = std::clamp(int(std::ceil(dt / 0.003f)), 1, 8);
            const float h = dt / float(steps);
            bool out = false;
            for (int k = 0; k < steps && !out; ++k) {
                const ArchHit hit = arch_step(A, s.p, s.v, s.size, w.tread, acc, h, rnd(S.rng) * 2.0f - 1.0f);
                if ((hit.liner || hit.side) && hit.speed > 1.0f) {
                    ++S.f_arch_hits;
                    if (hit.speed > S.f_hit_speed) { S.f_hit_speed = hit.speed; S.f_hit_pos = w.centre + to_world(w, s.p); }
                }
                out = hit.out;
            }
            s.rest_t += dt;
            // (the tyre turns it over as it goes)
            s.w = w.out * (-w.tread / std::max(w.radius, 0.1f) * 0.5f) + s.w * 0.9f;
            spin_step(s);
            if (out || s.rest_t > 1.5f) release(s, E);
            break;
        }
        case kFly: {
            fly(s.p, s.v, s.size, wind, dt);
            spin_step(s);
            for (const Box& b : S.boxes) {
                if (b.car == E.car) continue;
                const glm::vec3 dc = s.p - b.centre;
                if (glm::dot(dc, dc) > b.reach2) continue;         // (far from it: no matrix work)
                glm::vec3 pl = glm::vec3(b.inv * glm::vec4(s.p, 1.0f)) - b.mid;
                if (std::abs(pl.x) > b.half.x || std::abs(pl.y) > b.half.y || std::abs(pl.z) > b.half.z) continue;
                glm::vec3 vl = glm::mat3(b.inv) * (s.v - b.vel);
                const float sp = glm::length(vl);
                if (box_bounce(pl, vl, b.half)) {
                    s.p = glm::vec3(b.m * glm::vec4(pl + b.mid, 1.0f));
                    s.v = glm::mat3(b.m) * vl + b.vel;
                    if (sp > 1.5f) { ++S.f_arch_hits; if (sp > S.f_hit_speed) { S.f_hit_speed = sp; S.f_hit_pos = s.p; } }
                }
            }
            glm::vec3 n(s.plane);
            float d = glm::dot(n, s.p) + s.plane.w - 0.3f * s.size;
            if (d < 0.0f && !(s.flags & 2) && asked_left > 0) {
                // (the first time it comes down: the ground that is really there, not the wheel's plane carried on)
                --asked_left; ++S.f_asked;
                s.plane = real_plane(s.p, n);
                s.flags |= 2;
                n = glm::vec3(s.plane);
                d = glm::dot(n, s.p) + s.plane.w - 0.3f * s.size;
            }
            if (d < 0.0f) {
                s.p -= n * d;
                Ground g = E.ground;
                g.e *= 0.7f + 0.5f * rnd(S.rng);
                const float sp_in = glm::length(s.v);
                const Bounce b = bounce(s.v, n, g);
                if (b.speed > 1.0f) ++S.f_ground_hits;
                if ((s.flags & 1) && b.speed > 1.5f) {
                    // A CLOD breaks where it lands: three or four crumbs and a puff of its earth
                    const int crumbs = 3 + int(pcg(S.rng) & 1u);
                    const Stone src = s;
                    for (int k = 0; k < crumbs && int(S.stones.size()) < kMaxStones; ++k) {
                        Stone c = src;
                        c.size = src.size * (0.28f + 0.2f * rnd(S.rng));
                        c.flags = uint8_t(src.flags & ~1);
                        c.age = 0.0f;
                        c.v = src.v * (0.5f + 0.6f * rnd(S.rng)) + n * (0.5f + 1.5f * rnd(S.rng)) + glm::vec3(rnd(S.rng) - 0.5f, 0.0f, rnd(S.rng) - 0.5f) * (0.35f * sp_in + 0.5f);
                        c.w = glm::vec3(rnd(S.rng) - 0.5f, rnd(S.rng) - 0.5f, rnd(S.rng) - 0.5f) * 40.0f;
                        c.shape = uint8_t(pcg(S.rng) % uint32_t(kShapes));
                        c.seed = rnd(S.rng) * 64.0f;
                        c.bounces = 1;
                        S.stones.push_back(c);
                    }
                    Stone& s2 = S.stones[i];      // (the vector may have moved)
                    if (gpup::on() && puffs_left > 0 && glm::distance(s2.p, eye) < 40.0f) {
                        --puffs_left;
                        gpup::Burst pb; pb.kind = gpup::Dust; pb.count = 2;
                        pb.pos = s2.p; pb.pos_jit = glm::vec3(0.04f); pb.vel = n * 0.6f + src.v * 0.15f; pb.vel_jit = 0.5f;
                        pb.size = 0.10f; pb.size_jit = 0.4f; pb.life = 0.9f; pb.life_jit = 0.3f;
                        pb.color = E.dust_col * 0.85f; pb.opacity = 0.22f; pb.floor_y = s2.p.y - 0.03f;
                        gpup::emit(pb);
                    }
                    dead = true;
                    break;
                }
                ++s.bounces;
                // (it comes off the ground turning the way it goes)
                const float sp = glm::length(s.v);
                if (sp > 0.05f) s.w = glm::cross(n, s.v) / std::max(0.5f * s.size, 0.003f) * 0.6f + glm::vec3(rnd(S.rng) - 0.5f, rnd(S.rng) - 0.5f, rnd(S.rng) - 0.5f) * 12.0f;
                // A LANDING SEEN: a tick of dust where a stone strikes the ground hard, near the eye
                if (b.speed > 2.5f && ticks_left > 0 && gpup::on() && s.size > 0.012f && glm::distance(s.p, eye) < 25.0f) {
                    --ticks_left;
                    gpup::Burst tb; tb.kind = gpup::Dust; tb.count = 1;
                    tb.pos = s.p; tb.pos_jit = glm::vec3(0.02f); tb.vel = n * (0.25f * b.speed) + s.v * 0.2f; tb.vel_jit = 0.3f;
                    tb.size = 0.05f + 1.5f * s.size; tb.size_jit = 0.3f; tb.life = 0.55f; tb.life_jit = 0.3f;
                    tb.color = E.dust_col * 0.85f; tb.opacity = 0.30f; tb.floor_y = s.p.y - 0.03f;
                    gpup::emit(tb);
                }
                if (b.rest || s.bounces >= 6) { s.state = kRoll; s.rest_t = 0.0f; }
            }
            if (s.age > 6.0f || d < -4.0f) dead = true;       // (lost: over an edge, through something)
            break;
        }
        case kRoll: {
            const glm::vec3 n(s.plane);
            const bool stopped = roll_step(s.p, s.v, n, E.ground, dt);
            s.w = glm::cross(n, s.v) / std::max(0.5f * s.size, 0.003f);
            spin_step(s);
            s.rest_t += dt;
            if (stopped || s.rest_t > 1.5f) { s.state = kRest; s.rest_t = 0.0f; s.v = glm::vec3(0.0f); s.w = glm::vec3(0.0f); }
            break;
        }
        default: {
            // AT REST: it lies a few seconds, then sinks into the ground and is gone (sooner when the room runs out)
            s.rest_t += dt * (crowded ? 3.0f : 1.0f);
            if (s.rest_t > s.rest_life + 0.5f) dead = true;
            break;
        }
        }
        if (dead) { S.stones[i] = S.stones.back(); S.stones.pop_back(); }
        else ++i;
    }
}

// ---- the sound ---------------------------------------------------------------------------------------------------------
void CarGroundSys::pebbles_sound(float dt) {
    using namespace pebbles;
    PebbleState& S = g_pb;
    if (!eng.audio_ || !eng.audio_->ok() || !eng.world_sound_ || dt <= 0.0f) return;
    static const bool off = std::getenv("VIBE_NO_PEBBLE_SOUND") != nullptr;      // VIBE_NO_PEBBLE_SOUND=1: the stones are silent
    if (off) return;
    // (who throws most, nearest: where the spray is heard from)
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    float best = 0.0f;
    for (const Emitter& e : S.emit) {
        if (!e.car || e.seen != eng.frame_number_) continue;
        const float r = emission(e.w).rate * e.share / (1.0f + 0.02f * glm::distance(e.w.centre, eye));
        if (r > best) { best = r; S.spray_pos = e.w.centre - e.w.up * e.w.radius; S.spray_vel = e.w.vel; }
    }
    const float per_s = float(S.f_emit) / dt;
    const float want = std::min(0.9f, 0.045f * std::pow(per_s, 0.45f)) * (S.f_emit > 0 ? 1.0f : 0.0f);
    S.spray_level += (want - S.spray_level) * std::min(1.0f, dt * (want > S.spray_level ? 14.0f : 5.0f));
    if (S.clips == 0 && (S.spray_level > 0.01f || S.f_arch_hits > 0)) {
        // (made the first time they are needed and missing: engine/pebble_synth.h)
        std::error_code ec;
        const char* spray = "assets/sounds/pebble_spray.wav";
        if (!std::filesystem::exists(spray, ec)) pebble_synth::write_spray_wav(spray);
        bool ok = std::filesystem::exists(spray, ec);
        if (ok) eng.audio_->load_clip(ClipID::PebbleSpray, spray);
        for (int k = 0; k < 3; ++k) {
            const std::string p = "assets/sounds/pebble_ping_" + std::to_string(k + 1) + ".wav";
            if (!std::filesystem::exists(p, ec)) pebble_synth::write_ping_wav(p, k);
            if (std::filesystem::exists(p, ec)) eng.audio_->load_clip(static_cast<ClipID>(int(ClipID::PebblePing1) + k), p); else ok = false;
        }
        S.clips = ok ? 1 : -1;
    }
    if (S.clips <= 0) return;
    // THE SPRAY: a source while stones are thrown, let go three seconds after the last (kSprayGain: a bed under the
    // tyres and the engine - a passing car's tyre roll is given up to 0.4 x its gain, the spray at most 0.27)
    constexpr float kSprayGain = 0.30f;
    S.spray_idle = S.spray_level > 0.01f ? 0.0f : S.spray_idle + dt;
    if (!S.spray && S.spray_level > 0.01f) {
        S.spray = eng.world_sound_->source_start(ClipID::PebbleSpray, sound_space::Shape{ 4.0f, 9000.0f }, true, 0.0f);
        ++S.spray_starts;
        if (log_on()) log::infof("[pebbles] sound: the spray's source starts (%u thrown a second, level %.3f)", uint32_t(per_s), double(S.spray_level * kSprayGain));
    }
    if (S.spray) {
        const AudioEngine::Heard h = eng.world_sound_->source_update(S.spray, S.spray_pos, S.spray_vel, S.spray_level * kSprayGain, 1.0f);
        S.spray_heard = h.gain; S.spray_given = S.spray_level * kSprayGain;
        S.s_spray_heard = std::max(S.s_spray_heard, h.gain);
        if (S.spray_idle > 3.0f) {
            eng.world_sound_->source_stop(S.spray);
            S.spray = 0; S.spray_heard = 0.0f; S.spray_given = 0.0f;
            ++S.spray_stops;
            if (log_on()) log::info("[pebbles] sound: the spray's source stops (nothing thrown for 3 s)");
        }
    }
    // THE PINGS: by the hits of this frame - one a frame at most, the hardest blow's place and loudness; the more hits
    // the sooner the next
    S.ping_wait -= dt;
    if (S.f_arch_hits > 0 && S.ping_wait <= 0.0f) {
        const int k = int(pcg(S.rng) % 3u);
        const float vol = std::clamp(0.05f + 0.02f * S.f_hit_speed, 0.06f, 0.30f);
        eng.world_sound_->play_at(static_cast<ClipID>(int(ClipID::PebblePing1) + k), S.f_hit_pos, vol, 0.22f, 0.25f);
        S.ping_wait = (0.05f + 0.07f * rnd(S.rng)) / std::min(float(S.f_arch_hits), 2.0f);
        ++S.s_pings;
        S.s_ping_vol = std::max(S.s_ping_vol, vol);
    }
}

// ---- set-up ------------------------------------------------------------------------------------------------------------
void CarGroundSys::init_pebbles() {
    using namespace pebbles;
    PebbleState& S = g_pb;
    S.inited = true;
    S.stones.reserve(kMaxStones + 8);
    // THE MESHES: the stone carpet's shapes (engine/stone_carpet.h make_stone), levels 1 and 2, in one buffer
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    for (int lv = 0; lv < kLevels; ++lv)
        for (int k = 0; k < kShapes; ++k) {
            const scarpet::StoneMesh M = scarpet::make_stone(kShapeOf[k], lv + 1);
            PebbleState::Part& P = S.part[lv][k];
            P.first_index = uint32_t(idx.size()); P.index_count = uint32_t(M.idx.size()); P.vertex_offset = int32_t(verts.size()); P.half_h = M.half_h;
            for (size_t i = 0; i < M.p.size(); ++i) verts.push_back(Vertex{ M.p[i], M.n[i], glm::vec2(0.0f) });
            idx.insert(idx.end(), M.idx.begin(), M.idx.end());
        }
    S.mesh = create_mesh_from_data(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_, verts.data(), uint32_t(verts.size()), idx.data(), uint32_t(idx.size()));
    for (uint32_t f = 0; f < kFrameOverlap; ++f) {
        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = VkDeviceSize(kMaxStones + 8) * sizeof(Inst);
        bci.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo info{};
        if (vmaCreateBuffer(eng.allocator_, &bci, &aci, &S.inst[f].buf, &S.inst[f].alloc, &info) != VK_SUCCESS) { log::warn("[pebbles] no instance buffer - off"); return; }
        vmaSetAllocationName(eng.allocator_, S.inst[f].alloc, "pebbles instances");
        S.inst[f].ptr = info.pMappedData;
    }
    // THE PIPELINES: the scene's layout, the mesh at binding 0, an instance at 1.
    //   - into the G-buffer (as the ground clutter's): every stone, lit and shadowed by the deferred pass;
    //   - OVER THE DUST (the FX pass, after the smoke volume and the particles): the stones in the air once more, lit
    //     there and then, tested against the scene's depth but not against the dust - the wheel's own dust hid the
    //     whole spray (pebbles_fx.frag).
    const std::string sd = VIBE_SHADER_DIR;
    S.vert = vkpipe::load_shader_module(eng.device_, sd + "/pebbles.vert.spv");
    S.frag = vkpipe::load_shader_module(eng.device_, sd + "/pebbles.frag.spv");
    S.frag_fx = vkpipe::load_shader_module(eng.device_, sd + "/pebbles_fx.frag.spv");
    if (!S.vert || !S.frag || !S.frag_fx) { log::warn("[pebbles] shaders missing - off"); return; }
    vkpipe::GraphicsPipelineConfig cfg{};
    cfg.vert = S.vert; cfg.frag = S.frag;
    cfg.layout = eng.pipeline_layout_;
    cfg.color_formats = { eng.scene_color_format_, eng.motion_vec_format_, eng.gbuffer0_format_, eng.gbuffer1_format_ };
    cfg.depth_format = eng.depth_format_;
    cfg.cull = VK_CULL_MODE_BACK_BIT;
    cfg.depth_compare = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkVertexInputBindingDescription b0{}, b1{};
    b0.binding = 0; b0.stride = sizeof(Vertex); b0.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    b1.binding = 1; b1.stride = sizeof(Inst); b1.inputRate = VK_VERTEX_INPUT_RATE_INSTANCE;
    cfg.vbindings = { b0, b1 };
    auto attr = [](uint32_t loc, uint32_t binding, VkFormat fmt, uint32_t off) {
        VkVertexInputAttributeDescription a{};
        a.location = loc; a.binding = binding; a.format = fmt; a.offset = off;
        return a;
    };
    cfg.vattrs = {
        attr(0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)),
        attr(1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)),
        attr(2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)),
        attr(3, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0),
        attr(4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 16),
        attr(5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 32),
        attr(6, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 48),
    };
    S.pipeline = vkpipe::build_graphics_pipeline(eng.device_, cfg);
    vkpipe::GraphicsPipelineConfig fx = cfg;
    fx.frag = S.frag_fx;
    fx.color_formats.clear();
    fx.color_format = eng.scene_color_format_;
    fx.color_attachment_count = 1;
    fx.depth_test = true;
    fx.depth_write = false;
    fx.premultiplied_blend = true;
    S.pipeline_fx = vkpipe::build_graphics_pipeline(eng.device_, fx);
    S.ok = S.pipeline != VK_NULL_HANDLE;
    log::infof("[pebbles] ready: %d shapes x %d levels, %zu vertices, room for %d stones", kShapes, kLevels, verts.size(), kMaxStones);
}

void CarGroundSys::destroy_pebbles() {
    pebbles::PebbleState& S = g_pb;
    if (!S.inited) return;
    if (S.spray && eng.world_sound_) eng.world_sound_->source_stop(S.spray);
    if (S.pipeline) vkDestroyPipeline(eng.device_, S.pipeline, nullptr);
    if (S.pipeline_fx) vkDestroyPipeline(eng.device_, S.pipeline_fx, nullptr);
    if (S.vert) vkDestroyShaderModule(eng.device_, S.vert, nullptr);
    if (S.frag) vkDestroyShaderModule(eng.device_, S.frag, nullptr);
    if (S.frag_fx) vkDestroyShaderModule(eng.device_, S.frag_fx, nullptr);
    for (auto& b : S.inst) if (b.buf) vmaDestroyBuffer(eng.allocator_, b.buf, b.alloc);
    destroy_mesh(eng.allocator_, S.mesh);
    S = pebbles::PebbleState{};
}

// ---- once a frame, in the world pass -----------------------------------------------------------------------------------
// The simulation the first time it is called in a frame, then the draw. False: nothing was drawn (the caller's pipeline
// and buffers are still bound).
bool CarGroundSys::pebbles_draw(VkCommandBuffer cmd, const glm::mat4& vp, const glm::mat4& prev_vp) {
    using namespace pebbles;
    PebbleState& S = g_pb;
    if (!S.ok) return false;
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    const uint32_t slot = uint32_t(eng.frame_number_ % kFrameOverlap);
    if (S.sim_frame != eng.frame_number_) {
        S.sim_frame = eng.frame_number_;
        CPU_SCOPE("+pebbles");
        const auto t0 = std::chrono::steady_clock::now();
        const float dt = S.last_time < 0.0f ? 0.0f : std::clamp(eng.anim_time_ - S.last_time, 0.0f, 0.05f);
        S.last_time = eng.anim_time_;
        if (dt > 0.0f && !S.stones.empty()) pebbles_sim(dt);
        pebbles_sound(dt);
        // THE INSTANCES: by air / ground, shape and level, from an origin near the eye (the positions stay small numbers)
        S.origin = glm::floor(eye);
        std::memset(S.n_part, 0, sizeof(S.n_part));
        struct Vis { uint32_t i; uint8_t air, lv; glm::vec3 p; float size; };
        static std::vector<Vis> vis;
        vis.clear();
        uint32_t moving = 0;
        for (size_t i = 0; i < S.stones.size(); ++i) {
            Stone& s = S.stones[i];
            glm::vec3 p = s.p;
            if (s.state != kRest) ++moving;
            if (s.state == kArch) { const Wheel& w = S.emit[s.emitter % kEmitters].w; p = w.centre + to_world(w, s.p); }
            const float d = glm::distance(p, eye);
            const bool air = s.state == kFly;
            // (never under about a pixel across, two in the air - pebbles.h kDrawMin; one that lies is lifted by what it
            //  was made larger)
            float size = std::max(s.size, (air ? kDrawMinAir : kDrawMin) * std::min(d, kDrawMinReach));
            if (s.state == kRoll || s.state == kRest) p += glm::vec3(s.plane) * (0.3f * (size - s.size));
            if (s.state == kRest && s.rest_t > s.rest_life) {
                // (going: smaller and into the ground)
                const float k = std::clamp(1.0f - 2.0f * (s.rest_t - s.rest_life), 0.0f, 1.0f);
                p -= glm::vec3(s.plane) * (0.5f * size * (1.0f - k));
                size *= k;
            }
            if (!(s.flags & 4)) { s.prev = p; s.flags |= 4; }
            // (the small ones far off: not drawn)
            if (d < 60.0f || s.size > 0.02f) {
                const uint8_t lv = d < kLevelNear ? 0 : 1;
                vis.push_back({ uint32_t(i), uint8_t(air ? 1 : 0), lv, p, size });
                ++S.n_part[air ? 1 : 0][lv][s.shape % kShapes];
            } else s.prev = p;
        }
        S.n_moving = moving;
        uint32_t at = 0;
        uint32_t cursor[2][kLevels][kShapes];
        for (int a = 0; a < 2; ++a) for (int lv = 0; lv < kLevels; ++lv) for (int k = 0; k < kShapes; ++k) { S.first_part[a][lv][k] = at; cursor[a][lv][k] = at; at += S.n_part[a][lv][k]; }
        S.n_inst = at;
        S.n_air = 0;
        for (int lv = 0; lv < kLevels; ++lv) for (int k = 0; k < kShapes; ++k) S.n_air += S.n_part[1][lv][k];
        Inst* out = static_cast<Inst*>(S.inst[slot].ptr);
        for (const Vis& v : vis) {
            Stone& s = S.stones[v.i];
            Inst& I = out[cursor[v.air][v.lv][s.shape % kShapes]++];
            I.pos_size = glm::vec4(v.p - S.origin, v.size);
            I.quat = glm::vec4(s.q.x, s.q.y, s.q.z, s.q.w);
            // (where it was: the motion vector, and - in the air - the streak; a stone on the ground or in an arch has none)
            // (.w: its real width - the streak is shorter for a big stone; negative: in an arch, no shade under it)
            I.prev = glm::vec4((v.air ? s.prev : v.p) - S.origin, s.state == kArch ? -s.size : s.size);
            I.col_seed = glm::vec4(s.col, s.seed);
            s.prev = v.p;
        }
        if (at) vmaFlushAllocation(eng.allocator_, S.inst[slot].alloc, 0, VkDeviceSize(at) * sizeof(Inst));
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        S.s_cpu_ms += ms; S.s_cpu_max = std::max(S.s_cpu_max, ms);
        ++S.s_frames;
        S.s_emit += S.f_emit; S.s_arch_hits += S.f_arch_hits; S.s_ground_hits += S.f_ground_hits; S.s_asked += S.f_asked;
        S.s_peak = std::max(S.s_peak, uint32_t(S.stones.size())); S.s_drawn = std::max(S.s_drawn, at); S.s_air = std::max(S.s_air, S.n_air);
        S.f_emit = S.f_arch_hits = S.f_ground_hits = S.f_asked = 0; S.f_hit_speed = 0.0f;
        S.log_t += dt;
        if (log_on() && S.log_t >= 1.0f) {
            int st[4] = {};
            for (const Stone& s : S.stones) ++st[s.state & 3];
            log::infof("[pebbles] live %zu (peak %u; flying %d, rolling %d, at rest %d, in an arch %d), drawn %u (in the air, over the dust: %u), thrown %u/s, arch and body hits %u/s, ground hits %u/s, ground asked %u/s; cpu %.3f ms a frame (worst %.3f) over %u frames; quality %d; sound: spray %s given %.3f heard %.4f (most %.4f), pings %u (loudest %.2f), starts %u stops %u",
                       S.stones.size(), S.s_peak, st[kFly], st[kRoll], st[kRest], st[kArch], S.s_drawn, S.s_air, S.s_emit, S.s_arch_hits, S.s_ground_hits, S.s_asked,
                       S.s_frames ? S.s_cpu_ms / double(S.s_frames) : 0.0, S.s_cpu_max, S.s_frames, quality_of(eng.rt_.pebble_quality),
                       S.spray ? "on" : "off", double(S.spray_given), double(S.spray_heard), double(S.s_spray_heard), S.s_pings, double(S.s_ping_vol), S.spray_starts, S.spray_stops);
            S.log_t = 0.0f; S.s_emit = S.s_arch_hits = S.s_ground_hits = S.s_frames = S.s_asked = S.s_peak = S.s_drawn = S.s_pings = S.s_air = 0; S.s_cpu_ms = S.s_cpu_max = 0.0;
            S.s_spray_heard = 0.0f; S.s_ping_vol = 0.0f;
        }
    }
    if (S.n_inst == 0) return false;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, S.pipeline);
    VkBuffer bufs[2] = { S.mesh.vertex_buffer, S.inst[slot].buf };
    VkDeviceSize offs[2] = { 0, 0 };
    vkCmdBindVertexBuffers(cmd, 0, 2, bufs, offs);
    vkCmdBindIndexBuffer(cmd, S.mesh.index_buffer, 0, VK_INDEX_TYPE_UINT32);
    PushConstants pc{};
    pc.mvp = vp;
    pc.prev_mvp = prev_vp;
    pc.color = glm::vec4(S.origin, 0.0f);
    pc.emissive = glm::vec4(0.0f, kStreak, 0.0f, 0.0f);
    vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
    for (int a = 0; a < 2; ++a)
        for (int lv = 0; lv < kLevels; ++lv)
            for (int k = 0; k < kShapes; ++k)
                if (S.n_part[a][lv][k])
                    vkCmdDrawIndexed(cmd, S.part[lv][k].index_count, S.n_part[a][lv][k], S.part[lv][k].first_index, S.part[lv][k].vertex_offset, S.first_part[a][lv][k]);
    return true;
}

// The stones in the air once more, OVER the smoke volume and the particles (render_fx, after gpu_particles_draw): the same
// instances and vertex shader, drawn a hair nearer the eye so they pass their own depth, lit by pebbles_fx.frag. Binds the
// scene set itself (the particles' layout is another).
void CarGroundSys::pebbles_draw_fx(VkCommandBuffer cmd) {
    using namespace pebbles;
    PebbleState& S = g_pb;
    static const bool off = std::getenv("VIBE_NO_PEBBLE_OVER") != nullptr;      // VIBE_NO_PEBBLE_OVER=1: flying stones are not drawn again over the dust (as the first round)
    static const bool no_blob = std::getenv("VIBE_NO_PEBBLE_SHADE") != nullptr;      // VIBE_NO_PEBBLE_SHADE=1: no dark patch on the ground under a stone that lies or rolls
    const bool blobs = !no_blob && S.n_inst > S.n_air, air = !off && S.n_air > 0;
    if (!S.ok || !S.pipeline_fx || S.sim_frame != eng.frame_number_ || (!blobs && !air)) return;
    const uint32_t slot = uint32_t(eng.frame_number_ % kFrameOverlap);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, S.pipeline_fx);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.pipeline_layout_, 0, 1, &eng.scene_desc_set_, 0, nullptr);
    VkBuffer bufs[2] = { S.mesh.vertex_buffer, S.inst[slot].buf };
    VkDeviceSize offs[2] = { 0, 0 };
    vkCmdBindVertexBuffers(cmd, 0, 2, bufs, offs);
    vkCmdBindIndexBuffer(cmd, S.mesh.index_buffer, 0, VK_INDEX_TYPE_UINT32);
    PushConstants pc{};
    pc.mvp = eng.current_frame_view_.vp;
    pc.prev_mvp = eng.prev_view_proj_;
    pc.color = glm::vec4(S.origin, 0.0f);
    if (blobs) {
        // THE SHADE UNDER A STONE that lies or rolls (round 3: "so it doesn't float"; stones are not in the ray-tracing
        // structure and cast no shadow): the same mesh pressed flat on the ground under it, 1.9 widths across, drawn dark
        // and soft into the lit picture (pebbles.vert / pebbles_fx.frag, emissive.z = 1). Level 2 meshes: it is a disc.
        pc.emissive = glm::vec4(0.002f, 0.0f, 1.0f, 0.0f);
        vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
        for (int lv = 0; lv < kLevels; ++lv)
            for (int k = 0; k < kShapes; ++k)
                if (S.n_part[0][lv][k])
                    vkCmdDrawIndexed(cmd, S.part[kLevels - 1][k].index_count, S.n_part[0][lv][k], S.part[kLevels - 1][k].first_index, S.part[kLevels - 1][k].vertex_offset, S.first_part[0][lv][k]);
    }
    if (!air) return;
    pc.emissive = glm::vec4(0.004f, kStreak, 0.0f, 0.0f);       // (x: pulled this share of its distance toward the eye)
    vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
    for (int lv = 0; lv < kLevels; ++lv)
        for (int k = 0; k < kShapes; ++k)
            if (S.n_part[1][lv][k])
                vkCmdDrawIndexed(cmd, S.part[lv][k].index_count, S.n_part[1][lv][k], S.part[lv][k].first_index, S.part[lv][k].vertex_offset, S.first_part[1][lv][k]);
}

}  // namespace vibe
