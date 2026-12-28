#pragma once
// WHERE A CAR IS SHOWN (2026-12-13): one even motion at every level of simulation, and no lag.
//
// The NPC world steps a car every step (FULL), every second step (MEDIUM) or once a second (FAR) - npc/brain.h. Until now
// what was shown of it went from where it was shown to where the car was over the car's interval, catching up at a
// quarter more than its pace: BEHIND the car by its interval and more, and a car at a coarse level was cut to its true
// place whenever the stretch was longer than the rule allowed or its lagging outline met the TRUE outline of the car
// that followed it (every queue on the highway): put on 20 - 40 m, let stand, moved on. The player's car met an
// outline metres behind the car; crashes round 3 gave its physics the car's own place instead, which moves in steps.
//
// Now: a car stepped in this step of the world is shown AT ITS OWN PLACE when the step ends (World::views blends
// from the step before, evenly: the car's place between two steps IS that blend - nothing is carried beyond what the
// simulation has decided, so a car the guard stopped dead or a slide a rail stopped is never shown past its stop).
// In the steps between two of its own steps (MEDIUM, FAR) it is CARRIED ON from that place along the way it was
// measured to go - its velocity over its last interval, the rate that turns, the rate its pace changes (a braking
// car is carried to its stop and no further) - and what its next own step corrects is eased out over a few steps of
// the world, at kCatch at most. A car that drives steadily is shown where it is at every level; a level change
// changes only how often it is corrected. The picture, the body the player's car meets and the outline a blow is
// found on are ONE place.
//
// Pure (no world): tests/test_car_show.cpp. The world's part (who was stepped, the outlines of the others): npc_step.cpp show.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include <glm/glm.hpp>

namespace vibe::npc::car_show {

inline constexpr float kStep = 0.1f;          // (npc::kStep)
inline constexpr float kMaxAhead = 2.0f;      // carried on this long past its last step at most (a FAR car: 1 s, 1.3 s when it waited for the budget)
inline constexpr float kEase = 0.75f;         // what is left of a correction after a step (half of it gone in 0.25 s)
inline constexpr float kEaseFar = 0.85f;      // ... of a car stepped once a second (its corrections are metres: slower, no surge)
inline constexpr float kCatch = 6.25f;         // m/s a correction adds to (or takes from) the car's pace at most

struct State {
    glm::vec3 p{0.0f};         // the car's place at its last own step (the anchor)
    glm::vec3 vel{0.0f};       // its velocity there, as measured over its last interval and carried to the interval's end
    glm::vec3 at{0.0f};        // where it is shown (the end of the present step)
    float yaw = 0.0f, yaw_at = 0.0f;
    float w_path = 0.0f;       // rad/s its way turns (the velocity's direction)
    float w_yaw = 0.0f;        // rad/s its heading turns (a spin after a blow is not its way)
    float acc = 0.0f;          // m/s2 along its way
    float acc_for = 0.0f;      // s a gain of pace is carried on for (the interval it was measured over; a loss: to the stop)
    float mean = 0.0f, mean_dt = 0.0f;      // its pace over its last interval, as measured, and that interval (0: not measured yet)
    glm::vec2 chord{0.0f};     // ... and the way it went over it (x, z per second: its heading at the interval's MIDDLE)
    float spd = 0.0f;          // the pace it is shown at (what is shown went that far in the last step; backwards: negative)
    glm::vec3 back{0.0f};      // the way it went in the last step of the world before the anchor (what is shown came that way)
    float back_yaw = 0.0f;
    uint8_t catch_steps = 0;    // ease residual prediction error after leaving the distant level
    int16_t lead = 0;          // steps since the anchor
    bool have = false, hidden = false;
};

inline float wrap(float a) { return std::remainder(a, 6.28318531f); }

// The car `t` seconds past its anchor, as it was measured to go.
inline glm::vec3 ahead(const State& s, float t, float* yaw = nullptr) {
    t = std::clamp(t, 0.0f, kMaxAhead);
    if (yaw) *yaw = wrap(s.yaw + s.w_yaw * t);
    const float sp = std::sqrt(s.vel.x * s.vel.x + s.vel.z * s.vel.z);
    if (sp < 1e-3f) return s.p;
    float d;
    if (s.acc < 0.0f) { const float te = std::min(t, sp / -s.acc); d = sp * te + 0.5f * s.acc * te * te; }
    else { const float te = std::min(t, s.acc_for); d = sp * t + s.acc * te * (t - 0.5f * te); }
    const float a = 0.5f * s.w_path * t, c = std::cos(a), sn = std::sin(a);
    const float dx = (s.vel.x * c - s.vel.z * sn) / sp, dz = (s.vel.x * sn + s.vel.z * c) / sp;
    return s.p + glm::vec3(dx * d, s.vel.y / sp * d, dz * d);
}

// A new start: nothing known of how it moves but the simulation's speed along its heading.
inline void begin(State& s, glm::vec3 pos, float yaw, float speed) {
    s.catch_steps = 0;
    s.p = pos; s.yaw = yaw; s.vel = glm::vec3(std::sin(yaw), 0.0f, -std::cos(yaw)) * speed;
    s.w_path = s.w_yaw = s.acc = s.acc_for = 0.0f; s.mean = std::abs(speed); s.mean_dt = 0.0f; s.chord = glm::vec2(s.vel.x, s.vel.z); s.back = s.vel * kStep; s.back_yaw = 0.0f; s.lead = 0; s.have = true;
}

// The car was stepped (or moved): it is at `pos` now, `dt` after the anchor before. False: it was put somewhere else
// (no car drives that far in that time) - the caller begins anew.
inline bool anchor(State& s, glm::vec3 pos, float yaw, float sim_speed, float dt) {
    dt = std::max(dt, kStep);
    const glm::vec3 d = pos - s.p;
    const float len = std::sqrt(d.x * d.x + d.z * d.z);
    const float was = std::sqrt(s.vel.x * s.vel.x + s.vel.z * s.vel.z);
    if (len > 8.0f && len / dt >= 45.0f && len > std::max(was, std::abs(sim_speed)) * dt * 1.5f + 2.0f) return false;
    glm::vec3 nv = d / dt;
    const float now = len / dt;
    float w = 0.0f;
    // (two ways measured over two intervals: their middles are half of each apart - the first after a new start: half of this one)
    const float apart = 0.5f * (dt + s.mean_dt);
    if (now > 1.0f && glm::dot(s.chord, s.chord) > 1.0f) w = std::atan2(s.chord.x * nv.z - s.chord.y * nv.x, s.chord.x * nv.x + s.chord.y * nv.z) / apart;
    s.chord = glm::vec2(nv.x, nv.z);
    s.w_path = std::clamp(w, -1.2f, 1.2f);
    s.w_yaw = std::clamp(wrap(yaw - s.yaw) / dt, -5.0f, 5.0f);
    s.acc = std::clamp((now - s.mean) / apart, -8.0f, 4.0f);
    s.mean = now; s.mean_dt = dt;
    s.acc_for = dt;
    s.back = nv * kStep; s.back_yaw = s.w_yaw * kStep;      // (stepped every step: exactly where it was - what is shown is then exactly where it is)
    // (what was measured is the interval's MIDDLE: carried to its end)
    if (now > 1e-3f) {
        // (the simulation says it STANDS now - it came up to a queue, a light, something in its way within the interval:
        //  not carried on at the interval's pace. Its speed otherwise is not used: a slide has none, and the pace is measured.)
        const float end = std::abs(sim_speed) < 0.5f && dt > 1.5f * kStep ? 0.0f : std::max(0.0f, now + 0.5f * s.acc * dt);
        const float a = 0.5f * s.w_path * dt, c = std::cos(a), sn = std::sin(a);
        nv = glm::vec3(nv.x * c - nv.z * sn, nv.y, nv.x * sn + nv.z * c) * (end / now);
        if (end <= 0.0f) s.acc = 0.0f;
    } else { nv = glm::vec3(0.0f); s.acc = 0.0f; }
    if (dt > 1.5f * kStep) s.back = nv * kStep;             // (a longer interval: its last step at the pace it ended with)
    s.vel = nv; s.p = pos; s.yaw = yaw; s.lead = 0;
    return true;
}

// One step of the world on: where it is shown at the step's end - its own place if it was stepped in this step (lead 0),
// else carried on from there. `far`: stepped once a second.
// (the correction: what was shown a step ago against where the car was then as it is known now, eased out)
inline void advance(State& s, bool far) {
    float y0, y1;
    glm::vec3 p0;
    if (s.lead == 0) { p0 = s.p - s.back; y0 = wrap(s.yaw - s.back_yaw); }
    else p0 = ahead(s, float(s.lead - 1) * kStep, &y0);
    const glm::vec3 p1 = ahead(s, float(s.lead) * kStep, &y1);
    ++s.lead;
    glm::vec3 err = s.at - p0;
    float yerr = wrap(s.yaw_at - y0);
    const float k = far ? kEaseFar : kEase;
    yerr *= k;
    {   // (a large correction - a car that pulled out of a site while it was stepped once a second - at kCatch at most: no surge)
        const float len = glm::length(err), take = (1.0f - k) * len;
        err *= take > kCatch * kStep ? (len - kCatch * kStep) / len : k;
    }
    if (glm::dot(err, err) < 0.02f * 0.02f) err = glm::vec3(0.0f);
    if (std::abs(yerr) < 0.002f) yerr = 0.0f;
    // When a distant queue starts moving, its new pace and the correction
    // of the old prediction can both arrive on the same step. Spread that
    // catch-up over the following steps. Leave braking and fresh starts alone.
    const auto target=p1+err;
    // A closer level can inherit up to a second of prediction error.
    // Keep easing it even if the new anchor came just one tick later, and until it is
    // made up: ended after ten steps, what was left of it came in one (3.6 m/s in a tenth).
    if (far) s.catch_steps=10;
    if (s.catch_steps && s.mean_dt>0.f) {
        const auto d=target-s.at;
        const float reach=(std::abs(s.spd)+1.0f)*kStep;
        const float length2=d.x*d.x+d.z*d.z;
        if (length2>reach*reach) s.at+=d*(reach/std::sqrt(length2));
        else { s.at=target; if (!far) --s.catch_steps; }
    } else s.at=target;
    s.yaw_at = wrap(y1 + yerr);
}

}  // namespace vibe::npc::car_show
