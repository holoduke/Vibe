#pragma once
// AN AIRCRAFT FLOWN ROUND POINTS AS AN AIRCRAFT FLIES (2026-12-31, the owner: "the plane turns too abrupt. No real flight dynamics visible"). It was carried round them: its
// heading was turned and it was tipped to match. Here nothing is turned: a pilot has a stick. He rolls - the roll gathers and is caught again -, and only what the wings lift to the side
// brings the nose round; he pulls as he rolls, so that it holds its height; the wing that lifts more stands at a greater angle to the air, the nose is into the turn; over the last point
// before a climb he pulls and it goes up. A point mass with its lift along its own top (n g), its speed held. No engine types; tests: tests/test_flown_path.cpp.
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::flown {
constexpr float kG = 9.81f;
struct State {
    glm::vec3 pos{ 0.0f };
    float heading = 0.0f, climb = 0.0f;           // radians: 0 = -z, + to the right (+x); + up
    float bank = 0.0f, roll = 0.0f;               // radians, + the right wing down; radians/s
    float n = 1.0f, alpha = 0.06f;                // the lift in weights; the wing's angle to the air
    float clock = 0.0f;
    glm::vec3 vel{ 0.0f }, fwd{ 0.0f, 0.0f, -1.0f }, up{ 0.0f, 1.0f, 0.0f };
    float aileron = 0.0f, elevator = 0.0f;        // -1 .. 1: right +, back +
};
struct Limits { float speed = 140.0f, bank = 1.15f; };        // m/s; the steepest he banks
constexpr float kRoll = 0.85f, kRollGain = 1.8f, kRollAcc = 1.25f;      // rad/s at most, how eagerly he rolls to the bank he wants, rad/s2 the ailerons give
constexpr float kMostG = 4.2f, kLeastG = 0.35f;

inline float wrap(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
inline float radius(const Limits& l) { return l.speed * l.speed / (kG * std::tan(l.bank)); }
// how far before a corner of so many radians he begins to turn, so that he comes out on the next leg (the roll takes him a second)
inline float lead(const Limits& l, float corner) { return radius(l) * std::tan(0.5f * std::min(std::abs(corner), 2.4f)) + 1.0f * l.speed * std::min(1.0f, std::abs(corner) / 0.5f); }
inline float bearing(glm::vec3 from, glm::vec3 to) { return std::atan2(to.x - from.x, -(to.z - from.z)); }

// a step toward `aim` (its y: the height he wants)
inline void step(State& s, glm::vec3 aim, const Limits& l, float dt) {
    dt = std::clamp(dt, 0.0f, 0.05f); if (dt <= 0.0f) return;
    s.clock += dt;
    // the stick to the side: as much bank as brings him onto the point's bearing
    const float off = wrap(bearing(s.pos, aim) - s.heading), most = kG * std::tan(l.bank) / l.speed, want_turn = std::clamp(0.62f * off, -most, most);
    const float want_vy = std::clamp(0.42f * (aim.y - s.pos.y), -0.30f * l.speed, 0.36f * l.speed), vy = l.speed * std::sin(s.climb);
    const float want_up = std::clamp(0.95f * (want_vy - vy), -5.5f, 12.0f);      // m/s2 over holding its height
    const float want_bank = std::clamp(std::atan2(want_turn * l.speed, std::max(kG + want_up, 3.0f)), -l.bank, l.bank);
    // (the air is never still: a fraction of a degree)
    const float air = 0.010f * std::sin(1.9f * s.clock) + 0.006f * std::sin(3.7f * s.clock + 1.0f);
    const float want_roll = std::clamp(kRollGain * (want_bank + air - s.bank), -kRoll, kRoll), acc = std::clamp((want_roll - s.roll) * 4.0f, -kRollAcc, kRollAcc);
    s.roll += acc * dt; s.bank += s.roll * dt;
    s.aileron = std::clamp(0.55f * s.roll / kRoll + 0.45f * acc / kRollAcc, -1.0f, 1.0f);
    // the stick back: what holds the height at this bank, and what the climb asks
    const float n = std::clamp((kG * std::cos(s.climb) + want_up) / (kG * std::max(std::cos(s.bank), 0.22f)), kLeastG, kMostG), was = s.n;
    s.n += (n - s.n) * (1.0f - std::exp(-dt / 0.22f));
    s.elevator = std::clamp(0.22f * (s.n - 1.0f) + 0.10f * (s.n - was) / dt, -1.0f, 1.0f);
    // the lift bends its way
    const float side = s.n * kG * std::sin(s.bank), lift = s.n * kG * std::cos(s.bank);
    s.heading = wrap(s.heading + side / (l.speed * std::max(std::cos(s.climb), 0.3f)) * dt);
    s.climb = std::clamp(s.climb + (lift - kG * std::cos(s.climb)) / l.speed * dt, -0.6f, 0.9f);
    const float ch = std::cos(s.heading), sh = std::sin(s.heading), cc = std::cos(s.climb), sc = std::sin(s.climb);
    const glm::vec3 along(sh * cc, sc, -ch * cc), right(ch, 0.0f, sh), top = glm::cross(right, along);
    s.vel = along * l.speed; s.pos += s.vel * dt;
    // the wing at its angle to the air: the nose is above where it goes, toward the inside of the turn
    s.alpha += (0.020f + 0.040f * s.n - s.alpha) * (1.0f - std::exp(-dt / 0.12f));
    const glm::vec3 lifts = top * std::cos(s.bank) + right * std::sin(s.bank);
    s.fwd = glm::normalize(along * std::cos(s.alpha) + lifts * std::sin(s.alpha)); s.up = glm::normalize(lifts * std::cos(s.alpha) - along * std::sin(s.alpha));
}
}  // namespace vibe::flown
