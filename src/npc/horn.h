#pragma once
// THE HORN (2026-12-26): when a driver of the traffic sounds it. Pure rules, no world: vehicles/car_horn.cpp
// says what he sees and plays the sound; tests/test_horn.cpp ([horn]).
//
//   BLOCKED  he stands and a player - on foot or in a car - stands in his lane right in front of him, with
//            nothing that excuses it (a red light, a queue ahead of the player's car: the caller's `blocked`).
//            After kFirst seconds x his patience (jam_ladder.h jam_patience, 0.6 - 1.6) a tap; then two taps;
//            then longer and longer, kTimes at most: after that he has understood that it does not help
//            (and goes round, or waits). It begins anew once he has driven on.
//   BRAKED   he had to brake hard for a player close in front of him: one blast at once, then not again for
//            kCalm s.
// Never for an ordinary queue, never at a light: a town that honks all day is noise, one that honks at YOU is alive.
// Every machine works it out for itself from the views it has: nothing on the network.
#include "npc/jam_ladder.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::npc::horn {

constexpr float kFirst = 1.7f;          // seconds he waits before the first tap (x patience)
constexpr int   kTimes = 5;             // blasts for one block, at most
constexpr float kCalm  = 9.0f;          // seconds between two blasts for braking (x patience)
constexpr float kLagS  = 0.30f;         // the slow speed's time constant: slow - speed = deceleration x this
constexpr float kHard  = 1.35f;         // ... and this much of it (4.5 m/s2 held) is braking hard
constexpr float kCreep = 1.6f;          // m/s: edging up to what stands in the way is being held up by it too
constexpr float kFrom  = 5.0f;          // from under this speed (m/s) nobody was startled

struct Seen {
    float speed = 0.0f;                 // his own, m/s
    bool  blocked = false;              // a player in his way for no good reason, right in front
    bool  close = false;                // a player in his way within the distance he brakes for
};
struct Driver {
    float slow = -1.0f;                 // his speed, followed slowly (-1: not seen yet)
    float stood = 0.0f, gap = 0.0f;     // seconds he has been blocked; until the next blast
    float free = 0.0f;                  // seconds since he was last blocked
    float calm = 0.0f;                  // until he may sound it for braking again
    int   n = 0;                        // blasts given for this block
    float on = 0.0f;                    // it sounds for so long yet
    float off = 0.0f, tap = 0.0f;       // ... a pause, then a second tap of this length
};

// How long blast k (0, 1, ...) of one block lasts, and the wait after it (both before patience).
inline float blast_s(int k) { constexpr float s[kTimes] = { 0.16f, 0.15f, 0.55f, 0.95f, 1.60f }; return s[std::clamp(k, 0, kTimes - 1)]; }
inline float wait_s(int k)  { constexpr float s[kTimes] = { 2.6f, 3.2f, 4.0f, 6.0f, 9.0f };      return s[std::clamp(k, 0, kTimes - 1)]; }

// One frame of a driver. Returns whether his horn sounds now.
inline bool step(Driver& d, const Seen& s, float patience, float dt) {
    const float v = std::abs(s.speed), p = std::clamp(patience, 0.3f, 3.0f);
    if (d.slow < 0.0f) d.slow = v;
    d.slow += (v - d.slow) * (1.0f - std::exp(-dt / kLagS));
    d.calm = std::max(0.0f, d.calm - dt);
    // the taps under way
    if (d.on > 0.0f) d.on -= dt;
    else if (d.off > 0.0f && (d.off -= dt) <= 0.0f) { d.on = d.tap; d.tap = 0.0f; }
    // braked for somebody
    if (s.close && d.calm <= 0.0f && d.slow > kFrom && d.slow - v > kHard) {
        d.on = 0.45f + 0.5f * std::clamp((d.slow - v - kHard) / 2.0f, 0.0f, 1.0f);
        d.off = 0.0f; d.calm = kCalm * p;
    }
    // blocked
    if (s.blocked && v < kCreep) {
        d.free = 0.0f;
        d.stood += dt; d.gap -= dt;
        if (d.n == 0 ? d.stood >= kFirst * p : (d.n < kTimes && d.gap <= 0.0f)) {
            d.on = blast_s(d.n);
            if (d.n == 1) { d.off = 0.13f; d.tap = 0.24f; }
            d.gap = d.on + wait_s(d.n) * p;
            ++d.n;
        }
    } else if (v > 2.0f || (d.free += dt) > 6.0f) { d.stood = 0.0f; d.n = 0; }      // (a step aside and back does not begin it anew)
    return d.on > 0.0f;
}

// Is `p` (metres; x, z) in the way of a car at `c` that looks along `yaw`: between `from` and `to` metres
// ahead of its middle and no further than `half` beside its line. Returns how far ahead, < 0 = not in its way.
inline float ahead(glm::vec2 c, float yaw, glm::vec2 p, float from, float to, float half) {
    const glm::vec2 f(std::sin(yaw), -std::cos(yaw)), d = p - c;
    const float along = glm::dot(d, f);
    if (along < from || along > to || std::abs(d.x * -f.y + d.y * f.x) > half) return -1.0f;
    return along;
}

// WHO HEARS IT and looks up (crowd.h ThreatKind::Horn): within kEar metres, not everybody, and not twice
// within kEarRest seconds - for kLook seconds, without a trace of fear.
constexpr float kEar = 16.0f, kEarRest = 25.0f, kLook = 1.8f;
// ... and somebody on foot right in front of the car that sounds it makes haste for this long.
constexpr float kScurry = 3.0f, kScurryPace = 1.55f;

}  // namespace vibe::npc::horn
