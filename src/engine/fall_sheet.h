#pragma once
#include <algorithm>
#include <cmath>

namespace vibe::wc::sheet {
constexpr float gravity = 9.81f, launch_speed = 2.f;
inline float flight_time(float drop) {
    return std::sqrt(2.f * std::max(0.f, drop) / gravity);
}
// The river's surface is also in the depth buffer. At each point along a
// falling column solve y = crest - g * ((x - launch) / speed)^2 / 2 for
// the earliest launch which stays above it. A shallow dip ahead of a
// ledge must never cause the entire sheet to dive into that ledge.
inline float launch(float start, float limit, float crest, float pool, const auto& surface) {
    float x0 = start;
    for (float x = start; x < limit; x += .05f) {
        const float h = surface(x);
        if (h <= pool + .22f) continue;
        const float flight = flight_time(crest - .075f - h);
        x0 = std::max(x0, x - launch_speed * flight);
    }
    return x0;
}
} // namespace vibe::wc::sheet
