#pragma once
// A ROAD THAT HAS BEEN DRIVEN ON (2026-12-28, the owner: "the roads need to be nice with random patches and random dents, so it's not
// completely flat"). For the roads of places and between places (engine/sector_roads.h). Two parts:
//
//   ITS SHAPE, here: it has settled a little everywhere (sag: a few cm over 30 m and a centimetre over 7, its two sides not alike), and there are dents in
//   the wheels' tracks (2 to 5 cm deep, 1 to 3 m long; one in three has broken open into a pothole). The model is made with the settling, the physics' triangles and the floor for
//   feet and placed cars with both: a car rocks over them. IN A TUNNEL it lies nearly as it was laid: rock settles nowhere, and no frost
//   breaks its sheet (Wear::bores). A dent is so shallow that the model has none: it is lit as one.
//
//   ITS LOOK, in the shader (shaders/road_mesh.glsl): patches, tarred joints, sealed cracks, wheel tracks, potholes and worn paint are the
//   same function as the city's roads have (rm_hw_asphalt). The model's texture coordinates tell it where on the road a point lies:
//   metres along + kUv, metres across. dent_in is written twice, here and in shaders/road_wear.glsl: the same integers give the same dents.
//
// All of it hangs on the metres along the road alone (each road starts at a number of its own, Line::s0), so every maker and every
// player has the same road, and a piece of a long road goes on where the one before it stopped. No engine types: tests/test_road_wear.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vibe::road_wear {

constexpr float kUv = 12288.0f;      // m, added to the metres along in the model: "this is a road" (nothing else has coordinates that high)
constexpr float kFlag = 64.0f;       // m, added to the metres across: once for "no dents here", twice for "no paint here", four times for "one lane, a ramp's"
constexpr float kRamp = 7.0f * kFlag;      // a ramp of the interchange (2026-12-29; bridges.cpp): no dents, its paint is home.paint's, one lane wide
constexpr float kCell = 17.0f;       // m of a lane that have at most one dent
constexpr float kDentMost = 0.065f, kSagUp = 0.070f, kSagDown = 0.046f;

inline uint32_t mix(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
inline float part(uint32_t h, int k) { return float((h >> (10 * k)) & 1023u) / 1023.0f; }

struct Dent { float s = 0, x = 0, rs = 1, rx = 1, deep = 0; };
// The dent of one 17 m of one lane (side -1, 1), if it has one.
inline bool dent_in(int cell, int side, Dent& d) {
    const uint32_t a = mix(uint32_t(cell) * 2u + (side > 0 ? 1u : 0u) + 77u), b = mix(a);
    if (part(a, 0) > 0.62f) return false;
    d.s = (float(cell) + 0.2f + 0.6f * part(a, 1)) * kCell;
    d.x = float(side) * (1.58f + (part(a, 2) < 0.5f ? -0.78f : 0.78f) + 0.24f * (part(b, 0) - 0.5f));
    d.rs = 0.5f + 1.0f * part(b, 1);
    d.rx = 0.30f + 0.28f * part(b, 2);
    d.deep = part(a, 0) < 0.20f ? 0.045f + 0.020f * part(b, 0) : 0.020f + 0.030f * part(b, 0);      // (a third have broken open: a pothole)
    return true;
}
// How deep it is there.
inline float dent_depth(const Dent& d, float s, float x) {
    const float u = (s - d.s) / d.rs, v = (x - d.x) / d.rx, q = 1.0f - u * u - v * v;
    return q > 0.0f ? d.deep * q * q : 0.0f;
}

// THE CITY'S POTHOLES (2026-12-28: they were drawn, and no wheel knew them). Some of a highway's 53 m stretches of a lane have one, in a
// wheel's track. Written twice, here and in shaders/road_field.glsl (rm_hw_hole): the same integers, the same holes. `side`: the side of the
// middle (-1, 1), `one`: a road of one lane. The bowl a tyre meets reaches over the broken rim: a tyre is no point, it goes in over 10 cm.
constexpr float kHoleCell = 53.0f, kHoleMost = 0.045f;
inline bool hole_in(int cell, int side, bool one, Dent& d) {
    const uint32_t a = mix(uint32_t(cell) * 2u + (side > 0 ? 1u : 0u) + 5003u), b = mix(a);
    if (part(a, 0) > 0.28f) return false;
    const float big = part(b, 0), size = 0.20f + 0.22f * big;
    d.s = (float(cell) + 0.25f + 0.5f * part(a, 1)) * kHoleCell;
    d.x = float(side) * (one ? 0.80f : 1.95f + (part(a, 2) > 0.5f ? 0.85f : -0.85f));
    d.rs = size / 0.7f + 0.17f; d.rx = size + 0.12f;
    d.deep = 0.022f + 0.023f * big;
    return true;
}

// One road's wear: where it has any. It fades out where a road ends or meets another one (they are joined at the heights they were laid at).
struct Wear {
    bool  on = false, dents = false;
    float a = 0, b = 0;                      // its first and last metre
    float from_a = 1.5f, from_b = 1.5f;      // how far from them it is as new; negative: the road goes on there
    float half = 3.0f;
    std::vector<float> calm;                 // where others meet it
    struct Span { float a = 0, b = 0; };
    std::vector<Span>  bores;                // its tunnels, whole ones (also what lies in the next piece of the road)

    static float ease(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
    float amount(float s) const {
        if (!on) return 0.0f;
        float k = 1.0f;
        if (from_a >= 0.0f) k *= ease((s - a - from_a) / 14.0f);
        if (from_b >= 0.0f) k *= ease((b - s - from_b) / 14.0f);
        for (const float c : calm) k *= ease((std::abs(s - c) - 6.0f) / 14.0f);
        for (const Span& t : bores) k *= 0.08f + 0.92f * ease((std::max(t.a - s, s - t.b) - 4.0f) / 24.0f);
        return k;
    }
    static float wave(float s, float len, uint32_t seed) {      // (-1 .. 1, smooth, another value every `len` metres)
        const float u = s / len, f = std::floor(u); const int i = int(f);
        const float p = float(mix(uint32_t(i) + seed) & 0xffffu) / 32767.5f - 1.0f, q = float(mix(uint32_t(i + 1) + seed) & 0xffffu) / 32767.5f - 1.0f;
        return p + (q - p) * ease(u - f);
    }
    // The settling: up from the bed a little more than down into it. Its short waves stay under a centimetre: at 85 km/h a car's body swings
    // by itself on waves of 15 to 20 m, and hopped on those of 3 cm that were here first.
    float sag(float s, float x) const {
        const float k = amount(s);
        if (k <= 0.0f) return 0.0f;
        const float side = std::clamp(x / std::max(half, 1.0f), -1.2f, 1.2f);
        return k * (0.012f + 0.009f * wave(s, 7.3f, 0x1000u) + 0.026f * wave(s, 29.0f, 0x2000u) + side * (0.005f * wave(s, 9.1f, 0x3000u) + 0.014f * wave(s, 31.0f, 0x4000u)));
    }
    // A dent is there whole or not at all.
    bool dent(int cell, int side, Dent& d) const {
        if (!on || !dents || !dent_in(cell, side, d) || std::abs(d.x) + d.rx > half - 0.1f) return false;
        const float m = d.rs + 2.6f;
        return amount(d.s - m) >= 0.999f && amount(d.s + m) >= 0.999f && (from_a < 0.0f || d.s - m > a) && (from_b < 0.0f || d.s + m < b);
    }
    float height(float s, float x) const {
        if (!on) return 0.0f;
        float h = sag(s, x);
        if (Dent d; dents && dent(int(std::floor(s / kCell)), x < 0.0f ? -1 : 1, d)) h -= dent_depth(d, s, x);
        return h;
    }
};
// What a road starts counting its metres at, by its name (so that no two are alike).
inline float first_metre(const char* name) { uint32_t h = 2166136261u; for (; *name; ++name) h = (h ^ uint8_t(*name)) * 16777619u; return 64.0f + float(mix(h) % 2048u); }

}  // namespace vibe::road_wear
