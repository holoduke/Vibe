#pragma once
// A PLAIN JUMP SEEN FROM OUTSIDE (2027-01-01; the owner: pressing space over a fence "should have its own animation, different than normal
// jump" - and the normal one from a stand was a doll lifted by the head: 1.1 m up on straight legs, nothing bent before, no knee drawn up,
// next to nothing given on landing). The controller leaves the ground in the frame of the key, at 8.5 m/s, and must: the jump answers at once.
// So the DRAWN body does what the controller has no time for:
//
//   PUSH-OFF  for a tenth of a second the feet stay where they stood while the knees bend, then he springs after the capsule and has caught it
//             up before its highest point. From a stand in full, at a walk in part, at a run not at all (a runner pushes off one leg, the take has it)
//   KNEES UP  on the way up both feet are drawn up under him, one a little more and a little sooner, and go down again in time for the ground
//   TRUNK     forward over the knees at the push-off, a little in the air, and again as the legs give way on landing
//
// Numbers in, numbers out; CharacterAnimator puts them on the body (the feet with its own leg solver). Tests: tests/anim/test_jump_pose.cpp.
#include <algorithm>
#include <cmath>

namespace vibe::anim::jump {

inline float ease(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

constexpr float kBend = 0.17f, kBendS = 0.13f;             // m the hips sink before the push, s until they are back up
constexpr float kLagFrom = 0.035f, kLagS = 0.23f;          // s: from then on he comes after the capsule, this long
constexpr float kTuckLead = 0.33f, kTuckOther = 0.25f;     // m each foot is drawn up
constexpr float kTuckFrom = 0.11f, kTuckS = 0.15f, kDownS = 0.19f;      // s after the key the knees start up, how long it takes; before the ground they are down again
constexpr float kLandDip = 0.031f, kLandMost = 0.27f;      // m the hips give per m/s on landing from a stand, at the most

struct State {
    float t = -1.0f;            // s since he left the ground (-1: he is on it, or fell)
    float from = 0.0f;          // the height he jumped from
    float still = 0.0f;         // 1 from a stand .. 0 at a run
    float behind = 0.0f;        // m he is after the capsule (the camera from outside goes with him, not with it: vk_engine/player/tps.cpp)
    bool  ground = false;       // on the ground a frame ago
    // what the body does now
    float hips = 0.0f;          // m the hips are drawn lower than the capsule has them
    float foot[2]{};            // m each foot is drawn higher than hanging from the capsule (below 0: it is still on the ground)
    float back = 0.0f;          // m both feet further back
    float lean = 0.0f;          // radians the trunk leans forward
};

// One frame. `y` the capsule's feet, `vy` its rise, `flat` its speed over the ground, `contact` the seconds until it lands (large: unknown).
inline void update(State& s, bool grounded, bool may, float y, float vy, float flat, float contact, float dt) {
    if (grounded || !may) {
        // (down before he had caught the capsule up - a ledge, a low roof: what was left is given to the knees, and goes)
        s.hips = may ? std::min(s.hips, 0.30f) * std::exp(-dt / 0.06f) : 0.0f;
        if (s.hips < 1e-3f) s.hips = 0.0f;
        s.t = -1.0f; s.behind = 0.0f; s.foot[0] = s.foot[1] = s.back = s.lean = 0.0f;
        s.ground = grounded;
        return;
    }
    if (s.ground && vy > 3.0f) { s.t = 0.0f; s.from = y - vy * dt; s.still = 1.0f - ease((flat - 0.6f) / 2.6f); }
    s.ground = false;
    if (s.t < 0.0f) { s.hips = s.behind = 0.0f; return; }
    s.t += dt;
    const float h = std::max(y - s.from, 0.0f), bend = std::clamp(s.t / kBendS, 0.0f, 1.0f), b = std::sin(3.14159265f * bend) * std::sin(3.14159265f * bend);
    s.behind = s.still * h * (1.0f - ease((s.t - kLagFrom) / kLagS));
    s.hips = s.behind + s.still * kBend * b;
    const float down = ease((contact - 0.02f) / kDownS), much = 0.35f + 0.65f * s.still;
    for (int k = 0; k < 2; ++k) {
        const float up = ease((s.t - kTuckFrom - (k ? 0.03f : 0.0f)) / kTuckS) * down * much;
        s.foot[k] = (k ? kTuckOther : kTuckLead) * up - std::min(s.hips, h);
        if (k == 0) { s.back = 0.07f * up; s.lean = 0.16f * up + 0.34f * s.still * b; }
    }
}

}  // namespace vibe::anim::jump
