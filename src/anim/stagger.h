#pragma once
// THROWN BACK A STEP (2026-12-22; the owner: "better animations when someone is hit"). Somebody who is shot and keeps his feet is
// carried off his place along the shot - quickly, then braked by the steps he takes - and comes back onto his own way over the
// next seconds. It is a displacement of the drawn body with its velocity: the animator steps the feet to it as to any movement.
// The NPC world's own place of him is not touched. Pure functions of the time since the hit: the same at every frame rate.
#include "game/hit_site.h"

#include <algorithm>
#include <cmath>

namespace vibe::anim::stagger {

constexpr float kOut = 0.62f, kHold = 1.15f, kBack = 3.4f;      // s: carried off, stands there, is back on his way

// How far he is thrown (m). A leg gives under him instead of carrying him back; an arm turns him more than it moves him.
inline float reach(bodyhit::Site site, float speed) {
    using Z = bodyhit::Zone;
    const float r = site.leg() ? 0.16f : site.arm() ? 0.22f : site.zone == Z::Abdomen ? 0.34f : 0.42f;
    return r * (site.heavy ? 1.0f : 0.6f) * (1.0f - 0.5f * std::clamp(speed / 4.0f, 0.0f, 1.0f));
}
// The share of the way at t seconds, and its rate (1/s).
inline float at(float t) {
    if (t <= 0.0f || t >= kBack) return 0.0f;
    if (t < kOut) { const float u = 1.0f - t / kOut; return 1.0f - u * u * u; }
    if (t < kHold) return 1.0f;
    const float u = (t - kHold) / (kBack - kHold);
    return 1.0f - u * u * (3.0f - 2.0f * u);
}
inline float rate(float t) {
    if (t <= 0.0f || t >= kBack) return 0.0f;
    if (t < kOut) { const float u = 1.0f - t / kOut; return 3.0f * u * u / kOut; }
    if (t < kHold) return 0.0f;
    const float u = (t - kHold) / (kBack - kHold);
    return -6.0f * u * (1.0f - u) / (kBack - kHold);
}

} // namespace vibe::anim::stagger
