#pragma once
// AN OFFICER'S DUTY BY THE WANTED LEVEL (2026-12-13; the owner: "police men stepping out or arresting me are not shooting
// or doing anything"). What a police officer on foot does about a wanted player, decided by the host only
// (vk_engine/people/wanted_world.cpp), no engine types (tests/test_wanted.cpp "[duty]"). It sits ABOVE the two things
// that already move him: npc_traffic.cpp step_officer (out of the car, after the player, back in) and npc/combat_ai.h
// (cover, fire) - it says which of them has him, whether his pistol is out, whether he aims, and what he calls.
//
//   IDLE      nobody wanted near: the pistol in its holster, his own day (the scene, the walk back to the car).
//   APPROACH  below the level officers fire from, the player further than kWarnM or not seen: he runs to him, the
//             pistol still holstered.
//   WARN      within kWarnM and seen: the pistol out, aimed at him in both hands; he calls ("POLICE! Stand still!" -
//             once, and again every kCallAgainS while the player keeps moving) and walks up to arrest distance.
//             The player runs: he runs after him (step_officer's chase), aiming again when he is near.
//   ARREST    the player keeps still within kArrestM (on foot, or in a car that stands): he holds him at gunpoint; the
//             arrest's own clock (game/wanted.h Arrest) ends it - the stars go, the fine is paid.
//   FIGHT     from the level officers fire at: the fight has him (combat_ai.h: cover - his own car first - fire, move).
//   Surrendered, arrested or down (no stars): IDLE at once; the pistol goes back after kHolsterS.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

#include <glm/glm.hpp>

namespace vibe::npc::duty {

enum class Do : uint8_t { Idle = 0, Approach, Warn, Arrest, Fight };
inline const char* name(Do d) {
    switch (d) { case Do::Idle: return "idle"; case Do::Approach: return "approach"; case Do::Warn: return "warn";
                 case Do::Arrest: return "arrest"; case Do::Fight: return "fight"; }
    return "?";
}

constexpr float kWarnM = 16.0f;        // m: from here he has the pistol out and aims
constexpr float kWarnOutM = 22.0f;     // ... and keeps it out until the player is this far again (no flicker at the edge)
constexpr float kArrestM = 2.8f;       // m: game/wanted.h kArrestR - he holds him from here
constexpr float kStopM = 2.2f;         // m: where he stops walking up to him
constexpr float kStillV = 1.0f;        // m/s: slower than this the player "keeps still" (game/wanted.h kArrestStill)
constexpr float kCallAgainS = 8.0f;    // s between two calls while the player does not stop
constexpr float kHolsterS = 2.5f;      // s the pistol stays out after there is nobody to point it at

struct In {
    int   stars = 0;             // the level of the wanted player he is after (0: nobody)
    int   fire_from = 2;         // the level officers fire from (game/wanted.h kOfficerFireStars)
    bool  sees = false;          // a clear line to him
    float dist = 1e9f;           // m to him (flat)
    float speed = 0.0f;          // m/s he moves at
    bool  can_arrest = true;     // on foot, or in a car that stands
};
struct Out {
    Do    what = Do::Idle;
    bool  gun_out = false;       // the pistol in his hands (else in the holster)
    bool  aim = false;           // both hands, the sights on the player
    bool  call = false;          // he calls out now (once: the HUD / a voice)
    bool  arrest_call = false;   // ... "you are under arrest" (entering ARREST)
    float stop_at = 7.0f;        // m from the player he stops at (step_officer's chase)
};

struct Duty {
    Do    st = Do::Idle;
    float call_t = 0.0f;         // s to the next call
    float holster_t = 0.0f;      // s the pistol still stays out
    bool  warned = false;

    Out tick(const In& in, float dt) {
        Out o;
        const Do was = st;
        if (in.stars <= 0) st = Do::Idle;
        else if (in.stars >= in.fire_from) st = Do::Fight;
        else {
            const bool near_now = in.sees && in.dist <= ((was == Do::Warn || was == Do::Arrest) ? kWarnOutM : kWarnM);
            if (!near_now) st = Do::Approach;
            else if (in.can_arrest && in.dist <= kArrestM && in.speed <= kStillV) st = Do::Arrest;
            else st = Do::Warn;
        }
        call_t = std::max(call_t - dt, 0.0f);
        switch (st) {
        case Do::Idle:
            warned = false; call_t = 0.0f;
            holster_t = std::max(holster_t - dt, 0.0f);
            o.gun_out = holster_t > 0.0f;
            break;
        case Do::Approach:
            holster_t = std::max(holster_t - dt, 0.0f);      // (he ran out of reach: the pistol goes back while he runs)
            o.gun_out = holster_t > 0.0f;
            o.stop_at = kStopM;
            break;
        case Do::Warn:
            o.gun_out = o.aim = true; holster_t = kHolsterS;
            o.stop_at = kStopM;
            if (call_t <= 0.0f && (!warned || in.speed > kStillV)) { o.call = true; warned = true; call_t = kCallAgainS; }
            break;
        case Do::Arrest:
            o.gun_out = o.aim = true; holster_t = kHolsterS;
            o.stop_at = kStopM;
            if (was != Do::Arrest) o.arrest_call = true;
            break;
        case Do::Fight:
            o.gun_out = true; holster_t = kHolsterS;      // (whether he aims and fires: the fight's - combat_ai.h)
            o.stop_at = 7.0f;
            break;
        }
        o.what = st;
        return o;
    }
};

// THE WAY ROUND HIS OWN CAR (2026-12-13). He gets out at the driver's door; the cover he wants is the car's other side.
// The straight line there goes through the car - he ran on the spot against it. `via`: the next point to walk to when
// the line from `me` to `goal` crosses the box (centre `c`, turned `yaw`, half length `hl` along its way, half width
// `hw`; flat, 0.45 m of room): along his own side to the nearer end, then across that end; from there the line is free.
// False: nothing in the way.
inline bool way_round_box(glm::vec3 me, glm::vec3 goal, glm::vec3 c, float yaw, float hl, float hw, glm::vec3& via) {
    const glm::vec2 f(std::sin(yaw), -std::cos(yaw)), r(std::cos(yaw), std::sin(yaw));
    const auto loc = [&](glm::vec3 p) { const glm::vec2 d(p.x - c.x, p.z - c.z); return glm::vec2(glm::dot(d, r), glm::dot(d, f)); };
    const glm::vec2 a = loc(me), b = loc(goal);
    // (the segment against the box with room: slabs)
    const float bx = hw + 0.45f, bz = hl + 0.45f;
    float t0 = 0.0f, t1 = 1.0f;
    const glm::vec2 d = b - a;
    const auto slab = [&](float p, float dp, float lim) {
        if (std::abs(dp) < 1e-6f) return std::abs(p) < lim;
        float u0 = (-lim - p) / dp, u1 = (lim - p) / dp;
        if (u0 > u1) std::swap(u0, u1);
        t0 = std::max(t0, u0); t1 = std::min(t1, u1);
        return t0 < t1;
    };
    if (!slab(a.x, d.x, bx) || !slab(a.y, d.y, bz)) return false;
    const float L = hl + 0.9f, X = hw + 0.8f;
    const float e = std::abs(a.y - L) + std::abs(b.y - L) <= std::abs(a.y + L) + std::abs(b.y + L) ? 1.0f : -1.0f;      // (the nearer end)
    // (the mover stops a quarter of a metre short of a point: with that same measure here he stood at the corner for good)
    const float side = e * a.y < L - 0.42f ? (a.x >= 0.0f ? 1.0f : -1.0f) : (b.x >= 0.0f ? 1.0f : -1.0f);            // (not yet past the end: his own side)
    const glm::vec2 w(side * X, e * L);
    via = glm::vec3(c.x + r.x * w.x + f.x * w.y, me.y, c.z + r.y * w.x + f.y * w.y);
    return true;
}

}  // namespace vibe::npc::duty
