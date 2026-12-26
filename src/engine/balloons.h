#pragma once
// THE HOT-AIR BALLOONS (2026-12-25): three of them, up in the calm hours after sunrise and before sunset. Pure rules (tests/test_balloons.cpp);
// drawn by vk_engine/places/balloons.cpp, the model tools/outdoor/make_balloon.py. A balloon goes where the wind goes and nowhere
// else: each drifts down the wind over the low land between the volcano and the coast, a flight every half hour of the shared clock,
// so that every machine has it in the same place. It is there or not only as nobody sees it change (vk_engine/places/outdoor.cpp).
#include "engine/sailing.h"
#include <functional>

namespace vibe::balloons {
using glm::vec2;
using glm::vec3;
constexpr int   kCount = 3;
constexpr float kPeriod = 1800.0f, kAir = 1440.0f;       // s: from one flight to the next; how long it is in the air
constexpr float kTall = 26.0f, kWide = 17.0f;
constexpr vec3  kBurner{ 0.0f, 2.70f, 0.0f };            // the flames' foot over the basket's underside
constexpr float kLow = 75.0f;                            // it keeps this far over the ground
struct Flight { vec2 from; float speed, high, shift; };  // speed m/s over the ground (the wind's), high: how much it climbs over kLow
constexpr Flight kFlight[kCount] = { { { -1700.0f, 700.0f }, 2.3f, 95.0f, 300.0f }, { { -1500.0f, 4350.0f }, 2.1f, 120.0f, 960.0f }, { { -1550.0f, 1550.0f }, 2.5f, 70.0f, 1450.0f } };

inline float phase(int i, float clock) { float p = std::fmod(clock + kFlight[i].shift, kPeriod); return p < 0 ? p + kPeriod : p; }
inline vec2 over(int i, float p) { return kFlight[i].from + sailing::kWind * (kFlight[i].speed * p) + vec2(-sailing::kWind.y, sailing::kWind.x) * (26.0f * std::sin(p * 0.0061f + float(i))); }

// The land under a flight, smoothed: a balloon rises long before a hill and does not follow every dip.
struct Course {
    static constexpr float kStep = 20.0f; std::vector<float> y;      // (metres of the basket's underside, every kStep seconds of the flight)
    Course() = default;
    Course(int i, const std::function<float(float, float)>& ground) {
        const int n = int(kPeriod / kStep) + 2; std::vector<float> top(size_t(n), 0.0f);
        for (int k = 0; k < n; ++k) { const vec2 p = over(i, float(k) * kStep); float g = -1e9f; for (float a : { 0.0f, 1.57f, 3.14f, 4.71f }) for (float r : { 0.0f, 25.0f, 55.0f }) g = std::max(g, ground(p.x + r * std::cos(a), p.y + r * std::sin(a))); top[size_t(k)] = g; }
        std::vector<float> wide(size_t(n), 0.0f); y.resize(size_t(n));
        for (int k = 0; k < n; ++k) { float g = -1e9f; for (int j = -4; j <= 4; ++j) g = std::max(g, top[size_t(std::clamp(k + j, 0, n - 1))]); wide[size_t(k)] = g; }
        for (int k = 0; k < n; ++k) {
            float s = 0, w = 0; for (int j = -4; j <= 4; ++j) { const float q = 5.0f - std::abs(float(j)); s += q * wide[size_t(std::clamp(k + j, 0, n - 1))]; w += q; }
            const float p = float(k) * kStep; y[size_t(k)] = s / w + kLow + kFlight[i].high * (0.5f - 0.5f * std::cos(p * 0.0072f + 0.9f * float(i)));
        }
    }
    float at(float p) const { const float x = std::clamp(p / kStep, 0.0f, float(y.size()) - 1.001f); const size_t k = size_t(x); const float u = x - float(k), c = (1.0f - std::cos(u * sailing::kPi)) * 0.5f; return y[k] + (y[k + 1] - y[k]) * glm::mix(u, c, 0.4f); }
};
inline float turn(int i, float clock) { return 2.0f * sailing::kPi * (float(i) / 3.0f + clock * float(5 + i) / 3600.0f); }      // (it turns slowly on itself, a whole number of times an hour)

// How hard it burns, 0..1: a blast of three seconds every 24, now and then a short one after it.
inline float burn(int i, float clock) {
    const float t = std::fmod(clock + 7.0f * float(i), 24.0f), n = std::floor((clock + 7.0f * float(i)) / 24.0f);
    const bool twice = std::fmod(n, 3.0f) < 0.5f;
    return std::max(sailing::smooth(0.0f, 0.15f, t) * (1.0f - sailing::smooth(2.8f, 3.05f, t)), twice ? sailing::smooth(5.0f, 5.15f, t) * (1.0f - sailing::smooth(6.1f, 6.3f, t)) : 0.0f);
}
// Is it flown now? Calm and clear, in the first hours of the day or the last ones, and never by night.
inline bool out(int i, float clock, float hour, float wind, float rain, float thunder, float snowfall, float fog, float cover, float night) {
    const bool calm = wind < 4.5f && rain < 0.03f && thunder < 0.05f && snowfall < 0.03f && fog < 0.35f && cover < 0.7f;
    return calm && night < 0.5f && ((hour > 6.2f && hour < 10.0f) || (hour > 16.3f && hour < 20.2f)) && phase(i, clock) < kAir;
}
}  // namespace vibe::balloons
