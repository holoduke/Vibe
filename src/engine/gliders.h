#pragma once
// THE PARAGLIDERS at the volcano's east side (2026-12-25): three that circle in the lift over the slope, before the lookout on the upper
// hairpin and above the trail. Pure rules (tests/test_gliders.cpp); drawn by vk_engine/places/gliders.cpp, the model
// tools/outdoor/make_wing.py. A closed sum of the shared clock: a circle of 26 m in 18 s (9 m/s; a wing leans 18 degrees into that),
// its middle drifting slowly along the slope, rising in the lift for ten minutes and sinking again for five.
#include "engine/sailing.h"
#include <functional>

namespace vibe::gliders {
using glm::vec2;
using glm::vec3;
constexpr int   kCount = 3;
constexpr float kRound = 18.0f, kRadius = 26.0f, kDrift = 900.0f;
constexpr float kClear = 55.0f;      // over the ground under the whole of its circle, at the least
struct Home { vec2 at; vec2 drift; float rise, shift; int way; };      // drift: the half axes of its middle's round (x, z); way: +1 turns to the right
constexpr Home kHome[kCount] = { { { -2335.0f, 3255.0f }, { 22.0f, 95.0f }, 90.0f, 0.0f, 1 }, { { -2190.0f, 3010.0f }, { 25.0f, 70.0f }, 120.0f, 430.0f, -1 }, { { -2360.0f, 1420.0f }, { 30.0f, 100.0f }, 100.0f, 200.0f, 1 } };

inline vec2 middle(int i, float t) { const float a = 2.0f * sailing::kPi * (t + kHome[i].shift) / kDrift; return kHome[i].at + vec2(kHome[i].drift.x * std::cos(a), kHome[i].drift.y * std::sin(a)); }
struct Lift {      // the slope under the middle's round, smoothed: the height over the sea it circles at
    static constexpr int n = 90; float y[n]{};
    Lift() = default;
    Lift(int i, const std::function<float(float, float)>& ground) {
        float top[n];
        for (int k = 0; k < n; ++k) { const vec2 m = middle(i, float(k) * kDrift / n); top[k] = -1e9f; for (int a = 0; a < 12; ++a) for (float r : { 12.0f, 30.0f, 42.0f }) top[k] = std::max(top[k], ground(m.x + r * std::cos(float(a) * 0.5236f), m.y + r * std::sin(float(a) * 0.5236f))); }
        for (int k = 0; k < n; ++k) {
            float s = -1e9f; for (int j = -7; j <= 7; ++j) s = std::max(s, top[(k + j + n) % n] - 1.2f * std::abs(float(j)));
            const float u = std::fmod(float(k) / n + 0.13f * float(i), 1.0f), up = u < 0.66f ? sailing::smooth(0.0f, 0.66f, u) : 1.0f - sailing::smooth(0.66f, 1.0f, u);
            y[k] = s + kClear + kHome[i].rise * up;
        }
        float z[n]; for (int r = 0; r < 3; ++r) { for (int k = 0; k < n; ++k) { float a = 0; for (int j = -4; j <= 4; ++j) a += y[(k + j + n) % n]; z[k] = a / 9.0f; } for (int k = 0; k < n; ++k) y[k] = std::max(z[k], top[k] + kClear * 0.8f); }
    }
    float at(float t) const { float x = std::fmod(t, kDrift) / kDrift * n; if (x < 0) x += n; const int k = int(x) % n; const float u = x - std::floor(x); return glm::mix(y[k], y[(k + 1) % n], u); }
};
struct Pose { vec3 at; float yaw, bank, pitch; };      // at: the pilot's hips; bank + to the right
inline vec3 where(int i, const Lift& l, float t) {
    const float a = 2.0f * sailing::kPi * t / kRound * float(kHome[i].way) + float(i) * 2.1f; const vec2 m = middle(i, t);
    return { m.x + kRadius * std::cos(a), l.at(t) + 1.4f * std::sin(a + 0.6f), m.y + kRadius * std::sin(a) };
}
inline Pose pose(int i, const Lift& l, float t) {
    constexpr float h = 0.4f; const vec3 a = where(i, l, t - h), b = where(i, l, t), c = where(i, l, t + h);
    const vec2 u(b.x - a.x, b.z - a.z), w(c.x - b.x, c.z - b.z); const float y0 = std::atan2(u.x, -u.y), y1 = std::atan2(w.x, -w.y), rate = sailing::wrap(y1 - y0) / h, v = glm::length(w) / h;
    const float k = 2.0f * sailing::kPi / 3600.0f;
    return { b, y0 + 0.5f * sailing::wrap(y1 - y0), std::atan(v * rate / 9.81f) + 0.03f * std::sin(t * k * 700.0f + float(i)), 0.025f * std::sin(t * k * 520.0f + 2.0f * float(i)) };
}
inline bool out(float hour, float wind, float rain, float thunder, float snowfall, float fog, float night) {
    return hour > 9.0f && hour < 19.0f && night < 0.2f && wind < 8.0f && rain < 0.03f && thunder < 0.05f && snowfall < 0.03f && fog < 0.3f;
}
}  // namespace vibe::gliders
