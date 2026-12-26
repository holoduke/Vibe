#pragma once
// BUTTERFLIES AND BUMBLEBEES over flowering ground (2026-12-25). Pure rules (tests/test_butterflies.cpp); drawn by vk_engine/places/insects.cpp,
// the models tools/outdoor/make_insects.py. The land is cut in squares of 8 m; a square has one insect or none by its own number, the
// more the denser the flowers there. Each keeps to its square and the ones beside it: a wandering sum of the shared clock, a rest on a flower now and then.
#include "engine/sailing.h"

namespace vibe::butterflies {
using glm::vec2;
using glm::vec3;
constexpr float kCell = 8.0f, kReach = 17.0f, kFade = 4.0f;      // seen to kReach; they grow from nothing over the last kFade metres
constexpr int kSpecies = 4;                                       // 0 orange, 1 white, 2 blue, 3 the bumblebee
inline float hash(int x, int z, int k) { uint32_t h = uint32_t(x) * 374761393u + uint32_t(z) * 668265263u + uint32_t(k) * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; return float(h & 0xffffffu) / 16777216.0f; }
struct One { bool there = false; int species = 0; vec2 home{}; float seed = 0; };
inline One of(int cx, int cz, float flowers) {
    One o; o.there = hash(cx, cz, 0) < 0.62f * std::clamp(flowers, 0.0f, 1.0f); if (!o.there) return o;
    const float s = hash(cx, cz, 1); o.species = s < 0.30f ? 0 : s < 0.62f ? 1 : s < 0.80f ? 2 : 3;
    o.home = (vec2(float(cx), float(cz)) + 0.2f + 0.6f * vec2(hash(cx, cz, 2), hash(cx, cz, 3))) * kCell; o.seed = hash(cx, cz, 4) * 100.0f; return o;
}
// (whole numbers of turns in the clock's hour, a few per insect more or less)
inline float turns(const One& o, int base, int k) { return 2.0f * sailing::kPi / 3600.0f * float(base + int(o.seed * float(7 + 3 * k)) % 37); }
// How much it rests, 0 flies .. 1 sits: a third of the butterflies' time, in spells of some ten seconds; a bee never long.
inline float rest(const One& o, float t) {
    const float s = std::sin(t * turns(o, o.species == 3 ? 620 : 105, 0) + o.seed); return sailing::smooth(o.species == 3 ? 0.80f : 0.42f, o.species == 3 ? 0.92f : 0.62f, s);
}
struct Pose { vec3 at; float yaw, pitch, wing; float rest; };      // at.y over the ground; wing: radians up from flat
inline float way(const One& o, float t) {      // flying slows to a stop as it settles: the wandering runs on a clock of its own, whose speed is 1 - sin(a): nothing in the middle of a rest
    const float w = turns(o, o.species == 3 ? 620 : 105, 0), a = t * w + o.seed; return (a + std::cos(a)) / w;
}
inline vec2 path(const One& o, float u) {
    const float big = o.species == 3 ? 1.5f : 2.0f;
    return o.home + big * vec2(std::sin(u * 0.41f + o.seed), std::sin(u * 0.33f + 1.7f * o.seed)) + 0.55f * vec2(std::sin(u * 1.13f + 2.0f * o.seed), std::cos(u * 0.97f + o.seed));
}
inline vec3 where(const One& o, float t) {
    const float u = way(o, t), r = rest(o, t); const vec2 p = path(o, u) + (1.0f - r) * 0.10f * vec2(std::sin(t * 5.236f + o.seed), std::cos(t * 4.189f + 3.0f * o.seed));
    const float hover = o.species == 3 ? 0.30f + 0.22f * std::sin(u * 0.9f + o.seed) : 0.62f + 0.30f * std::sin(u * 0.55f + 2.0f * o.seed) + 0.11f * std::sin(t * 7.330f + o.seed);
    return { p.x, glm::mix(std::max(hover, 0.16f), 0.34f, r), p.y };
}
inline Pose pose(const One& o, float t) {
    Pose p; p.at = where(o, t); p.rest = rest(o, t);
    const float u = way(o, t); const vec2 d = path(o, u + 0.15f) - path(o, u - 0.15f);
    p.yaw = std::atan2(d.x, -d.y); p.pitch = 0.30f * (1.0f - p.rest);
    if (o.species == 3) { p.wing = 0.9f * std::sin(t * 2.0f * sailing::kPi * 37.0f); return p; }
    const float hz = 8.0f + float(int(o.seed * 3.0f) % 4), beat = std::sin(t * 2.0f * sailing::kPi * hz), glide = sailing::smooth(0.45f, 0.8f, std::sin(t * 3.1416f + o.seed));
    const float fly = glm::mix(0.28f + 1.02f * beat, 0.30f, glide), sit = 0.95f + 0.45f * std::sin(t * 1.0472f + o.seed);      // (sitting it opens and closes them slowly)
    p.wing = glm::mix(fly, sit, p.rest); return p;
}
inline float size(float away) { return 1.0f - sailing::smooth(kReach - kFade, kReach, away); }
inline float busy(float hour, float wind, float rain, float snowfall, float night) {      // 0..1: how much of them is about
    return sailing::smooth(8.0f, 9.2f, hour) * (1.0f - sailing::smooth(18.2f, 19.2f, hour)) * (1.0f - sailing::smooth(6.5f, 9.0f, wind)) * (1.0f - sailing::smooth(0.0f, 0.05f, rain)) * (1.0f - sailing::smooth(0.0f, 0.02f, snowfall)) * (1.0f - sailing::smooth(0.1f, 0.4f, night));
}
}  // namespace vibe::butterflies
