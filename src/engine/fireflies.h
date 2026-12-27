#pragma once
// FIREFLIES on warm evenings in the woods and along the river (2026-12-27). Pure rules (tests/test_fireflies.cpp); lit by
// vk_engine/places/fireflies.cpp. The land is cut in squares of 4 m, a square has one firefly or none by its own number. One is only
// ever seen while it glows, so nothing is kept of it: when its clock comes to a flash, ONE GPU particle (gpup::Firefly) is sent off
// from where it is then. The clock is the shared one: every player sees the same ones.
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::fireflies {
constexpr float kCell = 4.0f, kReach = 70.0f;
constexpr float kGlow = 1.6f;                       // s, a flash from dark to dark
inline float hash(int x, int z, int k) { uint32_t h = uint32_t(x) * 374761393u + uint32_t(z) * 668265263u + uint32_t(k) * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; return float(h & 0xffffffu) / 16777216.0f; }
inline float smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// They keep together: drifts of some 40 m with many, few between them. 0.25 .. 1
inline float drift(float x, float z) {
    const float n = std::sin(x * 0.071f + 1.3f * std::sin(z * 0.043f)) + std::sin(z * 0.083f + 1.1f * std::sin(x * 0.037f) + 2.0f);
    return 0.25f + 0.75f * smooth(-0.5f, 1.2f, n);
}
// How many of the squares there have one, 0..1: `wood` 0..1 how much forest, `river` m from the channel's edge (the waterline lies some
// 5 m out), `up` m over the sea, `ny` the ground's normal.
inline float living(float x, float z, float wood, float river, float up, float ny) {
    const float bank = smooth(3.0f, 7.0f, river) * (1.0f - smooth(22.0f, 45.0f, river));
    const float land = std::max(0.9f * smooth(0.15f, 0.6f, wood), 0.9f * bank);
    return land * drift(x, z) * (1.0f - smooth(170.0f, 260.0f, up)) * smooth(0.70f, 0.86f, ny) * smooth(0.6f, 1.5f, up);
}
// How much of them is out, 0..1. warm: 1 summer, 0 winter; night 0..1; most from dusk to one o'clock, a few until the morning.
inline float out(float hour, float night, float warm, float rain, float snow, float wind) {
    const float late = hour < 12.0f ? 1.0f - 0.7f * smooth(0.8f, 2.5f, hour) : 1.0f;
    return smooth(0.35f, 0.75f, night) * late * smooth(0.25f, 0.8f, warm) * (1.0f - smooth(0.0f, 0.12f, rain)) * (1.0f - smooth(0.0f, 0.03f, snow)) * (1.0f - smooth(7.0f, 10.0f, wind));
}

// Which flash of its row the square (cx, cz) is at (a whole number of them in the clock's hour, 3.6 to 5.5 s apart), -1 before its first.
inline int flash(int cx, int cz, float t) {
    const float n = 655.0f + std::floor(345.0f * hash(cx, cz, 1));
    return int(std::floor(t * n / 3600.0f - hash(cx, cz, 2)));
}
struct Glow { bool lit = false; glm::vec2 at{ 0.0f }; float over = 0.0f; glm::vec3 vel{ 0.0f }; float bright = 1.0f; };      // over: m over the ground
inline Glow glow(int cx, int cz, int k, float chance) {
    Glow g;
    if (hash(cx, cz, 0) >= chance || hash(cx * 7 + k, cz, 3) > 0.82f) return g;      // (now and then it leaves one out)
    const float s = 40.0f * hash(cx, cz, 4), a = 6.2832f * hash(cx + 13 * k, cz, 5);
    g.lit = true;
    g.at = (glm::vec2(float(cx), float(cz)) + 0.5f) * kCell + 1.8f * glm::vec2(std::sin(float(k) * 0.61f + s), std::sin(float(k) * 0.47f + 1.7f * s));
    g.over = 0.5f + 1.7f * hash(cx, cz + 5 * k, 6) * hash(cx, cz, 7) + 0.25f * hash(cx, cz, 8);
    const float v = 0.18f + 0.34f * hash(cx, cz + 11 * k, 9);
    g.vel = { v * std::cos(a), -0.16f, v * std::sin(a) };      // (it dips and swings up while it glows: gpu_particles.comp)
    g.bright = 0.65f + 0.7f * hash(cx, cz, 10);
    return g;
}
}  // namespace vibe::fireflies
