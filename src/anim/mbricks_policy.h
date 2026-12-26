#pragma once
// WHICH OF THE PLAYER'S MOVES THE MOTIONBRICKS MODEL HAS (2026-12-11, agent "mbfix"; docs/animation/motionbricks.md section 6d).
// The owner: "my character walks like a drunk now. Legs are flying and erratic movements. Strafing and just walking is weird."
// Measured side by side with motion matching (section 6d): on plain walking, jogging, strafing and turning the model's body
// leans and sways 1.5 - 3x as much (trunk tilt), its feet slide up to twice as much sideways and its hips jump 2 - 4x as
// much - so plain locomotion is motion matching's again, and the model keeps what it does better: the landing (read from the fall: the knees bend), stairs and steep slopes (the owner's choice: the targets stand on
// the treads), and walking up to a seat and sitting down on it.
// ONE TABLE (kPolicy) says which state is whose; the settings key `player_mbricks` picks the mode: 0 never the model,
// 1 selective (the table; the default), 2 the model for every state on foot (as 2026-12-10 - 12-11). VIBE_NO_MBRICKS=1: 0.
// Pure (no engine): tests [mbricks].

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace vibe::anim::mbricks {

enum class Loco : uint8_t {
    Idle,          // standing (turning on the spot included)
    Walk,          // forward, under 2.5 m/s
    Run,           // forward, 2.5 m/s and over
    Strafe,        // sideways or diagonal (the wish more than 30 degrees off the facing)
    Backpedal,     // backwards (more than 120 degrees off the facing)
    Crouch,        // crouched, still or moving
    Stairs,        // the ground 0.6 m ahead on the wish more than kStairsRise over or under the feet (a flight, a steep slope)
    Vault,         // over a box (game/vault.h)
    Landing,       // the landing after a jump or a fall: from the touchdown's ask (0.5 s before) to kLandHold after it
    Seat,          // walking up to a chair or a stool and sitting down on it (the seated loop and getting up are clips)
    Count
};

// STAIRS AND STEEP SLOPES (2026-12-12, agent "gait"; the owner, playing: "the animations of our player are drunk"). The probe:
// the ground kStairsProbe metres ahead on the wish against the ground under the feet. It was 0.12 m - a slope of 11 degrees,
// which the hills of the home island pass all the time, so on ordinary hillsides the model walked (its trunk leans and sways
// 1.5 - 3x as much as the matcher's: the drunk look the selective mode was made against). 0.25 m is 23 degrees: two treads
// of a flight (0.17 - 0.20 m each) and a really steep slope pass it, a hill does not.
// (2026-12-14, agent "hills2": "when running on steep hills the character is constantly falling") THE RISE ALONE WAS A HILL TOO:
// 0.25 m in 0.6 m is 23 degrees, which ordinary hillsides pass all the time - and the model's steep-slope motion (the trunk
// down, the arms out) reads as falling. Now the ground is sampled every kProbeStep along the wish, and it is the model's only for
//   STAIRS - a STEP PATTERN: over the first 0.6 m the rise is past kStairsRise AND the ground leaves the straight line between
//     its ends by more than kStepDev somewhere (a flight's treads and risers: 0.07 - 0.10 m off it; a hillside, however
//     uneven, a few centimetres), or
//   A SCRAMBLE - truly steep: past kSteepTan (38 degrees) both over the first 0.6 m and over the whole kSteepProbe (1.2 m), so a
//     short steep bump on a gentler hill does not count.
// A smooth hill of 10 - 35 degrees is the matcher's whatever its pace (tests/anim/test_mbricks.cpp, test_gait.cpp [mbricks]).
inline constexpr float kStairsProbe = 0.6f, kStairsRise = 0.25f;
inline constexpr float kProbeStep = 0.1f, kSteepProbe = 1.2f, kStepDev = 0.05f, kSteepTan = 0.78f, kEdgeStep = 0.45f;
inline constexpr int   kProbeN = 13;                       // samples 0, 0.1 .. 1.2 m ahead
// ground(s): the ground's height s metres ahead on the wish (s = 0: under the feet).
struct GroundProbe { float rise = 0.0f, rise_far = 0.0f, dev = 0.0f; bool steps = false, steep = false; };      // (the numbers behind it: logs)
template <class GroundAhead>
inline GroundProbe probe_ground(GroundAhead&& ground) {
    float g[kProbeN];
    for (int i = 0; i < kProbeN; ++i) g[i] = ground(float(i) * kProbeStep);
    // (2026-12-14, agent "outfit_floor") AN EDGE IS NEITHER A STAIR NOR A SLOPE: from one sample to the next (10 cm) the ground
    // changes by more than kEdgeStep - more than the controller steps up or down (0.45 m) - where a floor ends: a slab's edge, a
    // window, a lift shaft, a doorway between two floor boxes, a cliff. Beyond it the lookup gives what lies below (on floor 33
    // the terrain 132 m down) and the profile read a scramble or a flight of stairs. The profile stops there: the samples after
    // an edge keep the last height before it.
    for (int i = 1; i < kProbeN; ++i)
        if (std::abs(g[i] - g[i - 1]) > kEdgeStep) { for (int j = i; j < kProbeN; ++j) g[j] = g[i - 1]; break; }
    constexpr int n6 = 6;                                   // (0.6 m: kStairsProbe / kProbeStep)
    const float rise = g[n6] - g[0];
    float dev = 0.0f;
    for (int i = 1; i < n6; ++i) dev = std::max(dev, std::abs(g[i] - (g[0] + rise * float(i) / float(n6))));
    const bool steps = std::abs(rise) > kStairsRise && dev > kStepDev;
    const bool steep = std::abs(rise) > kSteepTan * kStairsProbe && std::abs(g[kProbeN - 1] - g[0]) > kSteepTan * kSteepProbe;
    return GroundProbe{ rise, g[kProbeN - 1] - g[0], dev, steps, steep };
}
template <class GroundAhead>
inline bool stairs_ahead(GroundAhead&& ground) { const GroundProbe p = probe_ground(ground); return p.steps || p.steep; }

struct PolicyRow { Loco state; bool model; const char* why; };

// THE TABLE (selective mode). Numbers: docs/animation/motionbricks.md section 6d.
inline constexpr PolicyRow kPolicy[] = {
    { Loco::Idle,      false, "the matcher's idle and its turn on the spot (the model pivots with the feet down: step 1)" },
    { Loco::Walk,      false, "as steady as the matcher only straight ahead; a walk turns into strafes, turns and stops, and every switch is a blend" },
    { Loco::Run,       false, "trunk tilt 12.7 vs 8.4 degrees, hips jumping 13.6 vs 4.2 cm (max)" },
    { Loco::Strafe,    false, "feet slide 30 vs 15 cm/s, trunk tilt 15.6 vs 5.9 degrees at a run, legs flung (the drunk look)" },
    { Loco::Backpedal, false, "no better than the matcher (equal slide, hips jumping 2x)" },
    { Loco::Crouch,    false, "an arm rises to the head at times (step 1); no gain over the matcher" },
    { Loco::Stairs,    true,  "the owner's choice (2026-12-11): the model on flights and steep slopes; step 2 offline: feet slide 37 vs 28 cm/s, trunk lean 2.5x on a run up a flight - the hips band and foot fit hold it" },
    { Loco::Vault,     false, "the clip itself on the leap's path (game/vault.h, 2026-12-26): the model needed 0.85 s of lead, and ran at the box on its knees" },
    { Loco::Landing,   true,  "the landing read from the fall (a deep knee bend from 2 m); the matcher lands upright" },
    { Loco::Seat,      true,  "walks up, turns round and sits on the seat in one motion" },
};
static_assert(sizeof(kPolicy) / sizeof(kPolicy[0]) == size_t(Loco::Count), "one row per state");

enum Mode : int { kOff = 0, kSelective = 1, kAll = 2 };

inline bool uses_model(Loco s, int mode) {
    if (mode <= kOff) return false;
    if (mode >= kAll) return true;
    for (const PolicyRow& r : kPolicy) if (r.state == s) return r.model;
    return false;
}

// What the player's body is doing this frame (the glue fills it: player/mbricks_player.cpp).
struct LocoIn {
    bool seat = false, vaulting = false, landing = false, crouch = false, stairs = false;
    float wish_fwd = 0.0f, wish_right = 0.0f;   // the wish (desired velocity) in the facing's frame, m/s
};

inline Loco classify(const LocoIn& in) {
    if (in.seat) return Loco::Seat;
    if (in.vaulting) return Loco::Vault;
    if (in.landing) return Loco::Landing;
    if (in.stairs) return Loco::Stairs;
    if (in.crouch) return Loco::Crouch;
    const float f = in.wish_fwd, r = in.wish_right;
    const float sp2 = f * f + r * r;
    if (sp2 < 0.3f * 0.3f) return Loco::Idle;
    // (angles off the facing: cos 30 deg = 0.866, cos 120 deg = -0.5)
    const float c = f / std::sqrt(sp2);
    if (c < -0.5f) return Loco::Backpedal;
    if (c < 0.866f) return Loco::Strafe;
    return sp2 >= 2.5f * 2.5f ? Loco::Run : Loco::Walk;
}

// The gate between the two: the model is let in at once when a state wants it, and held kHold after the last frame that
// did (no flicker in and out - a flight of stairs with landings, a landing followed by a step); every change is the
// planner's blend (in 0.25 s, out 0.20 s).
struct PolicyGate {
    static constexpr float kHold = 0.60f;      // (a flight's landing of 1 m at a walk: the model stays on)
    float left = 0.0f;
    bool update(bool want, float dt) {
        if (want) left = kHold;
        else left = left > dt ? left - dt : 0.0f;
        return want || left > 0.0f;
    }
};

}  // namespace vibe::anim::mbricks
