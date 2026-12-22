#pragma once
#include <algorithm>
#include <cmath>

namespace vibe::wc::sheet {
constexpr float gravity = 9.81f, launch_speed = 2.f;
// (2026-12-22) A SMALL STEP is water pouring over a ledge too: from min_drop up every step of a stream has a sheet; under
// big_drop it leaves its lip slower, and stays glassy longer (fx_ribbon.frag kind 14, tint.z over 4).
constexpr float min_drop = .28f, big_drop = 1.2f, launch_speed_small = 1.4f;
inline float speed_of(float drop) { return drop < big_drop ? launch_speed_small : launch_speed; }
inline float flight_time(float drop) {
    return std::sqrt(2.f * std::max(0.f, drop) / gravity);
}
// The river's surface is also in the depth buffer. At each point along a
// falling column solve y = crest - g * ((x - launch) / speed)^2 / 2 for
// the earliest launch which stays above it. A shallow dip ahead of a
// ledge must never cause the entire sheet to dive into that ledge.
inline float launch(float start, float limit, float crest, float pool, const auto& surface, float speed = launch_speed) {
    float x0 = start;
    for (float x = start; x < limit; x += .05f) {
        const float h = surface(x);
        if (h <= pool + .22f) continue;
        const float flight = flight_time(crest - .075f - h);
        x0 = std::max(x0, x - speed * flight);
    }
    return x0;
}
} // namespace vibe::wc::sheet
