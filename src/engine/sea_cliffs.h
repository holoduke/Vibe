#pragma once
// THE SEA CLIFFS (2026-12-13; the owner: "greatly improve the cliffs. make them higher. variations. also fill the
// gap behind. there is nothing behind it. make it realistic and nice"). The open coast south-east of home
// (z -2400 .. -1400, the sea to the east) is a `ground feature` (number 3; place `sea_cliffs` of
// levels/city/world/home.places; shaders/sea_cliffs.glsl is its twin - KEEP IN STEP): the land itself is the cliff.
// Before, a row of white face meshes stood on a 40-degree slope; the land behind their tops was lower than the
// tops (a thin wall with nothing behind it). Now:
//   - THE LINE: the natural waterline, a fit of it (kLineC, read from the formula at sea level 20.9 m),
//     pushed out into buttresses and back into three coves (off);
//   - THE HEIGHT: 20 - 56 m over the sea by two slow waves along the coast, lower in each cove, faded to nothing
//     over the last 100 m at each end (the cliff dies into the slopes);
//   - THE FACE: from a wave-cut platform just under the water up to the top in sandstone BEDS - five to seven
//     steep risers with narrow ledges between (heightfield: no overhangs); about 75 degrees overall;
//   - BEFORE IT (2026-12-28): a shelf of rock 45 m wide, down to 3 m under the sea, where what has fallen lies (rock_formations.cpp
//     place_coast) and the waves break; then the drop into deep water. Until then the sea was 7 m deep 6 m from the beach;
//   - BEHIND: a clifftop plateau at the top's height, gently rolling, that comes down to the natural ground over
//     90 - 300 m inland. Never lower than the natural ground (max): only fills, never digs - except nowhere.
// The steep face is dressed by the cliff walls (rock_cliffs.cpp: layered kind, the sea cliff's look) and coloured
// as red / ochre sandstone strata by the terrain (terrain_rm_main_ground.glsl, sea_cliffs.glsl scl_colour).
// No engine types.
#include <algorithm>
#include <cmath>

#include "engine/russet_point.h"

namespace sea_cliffs {

constexpr float kWater = 20.9f;                                 // (the sea's level the line was read at: settings water_level)
constexpr float kZ0 = -2400.0f;
constexpr float kBox[4] = { 1200.0f, -2420.0f, 1760.0f, -1380.0f };      // min x, min z, max x, max z (home.places sea_cliffs)
constexpr float kRockMap[4] = { 1560.0f, -2420.0f, 200.0f, 1040.0f };         // min x, min z, size x, size z: the sea with the rocks in it (sea_rocks.cpp; the shader has it too)
constexpr float kCoveZ[3] = { -2140.0f, -1905.0f, -1715.0f };

constexpr float kShore = 8.0f;                                  // the waterline, so far out from the foot of the face
inline float ss(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
// THE LINE: the natural waterline's x at z - a fifth-degree fit (within 5 m) of the formula's waterline read every 50 m
// at sea level 20.9 (a table was tried first: the terrain shader ran out of the compiler's ids) - and its slope dx/dz.
constexpr float kLineC[6] = { 1662.5879f, 1.8818f, -123.2877f, 113.8191f, 62.5410f, -129.5553f };
inline float line_x(float z) {
    const float t = std::clamp((z + 1900.0f) / 500.0f, -1.0f, 1.0f);
    return kLineC[0] + t * (kLineC[1] + t * (kLineC[2] + t * (kLineC[3] + t * (kLineC[4] + t * kLineC[5]))));
}
inline float line_m(float z) {
    const float t = std::clamp((z + 1900.0f) / 500.0f, -1.0f, 1.0f);
    return (kLineC[1] + t * (2.0f * kLineC[2] + t * (3.0f * kLineC[3] + t * (4.0f * kLineC[4] + t * 5.0f * kLineC[5])))) / 500.0f;
}
inline float cove(float z) {
    float c = 0.0f;
    for (float zc : kCoveZ) { const float d = (z - zc) / 17.0f; c = std::max(c, std::exp(-d * d)); }
    return c;
}
// How much of the cliff there is along the coast (0 at the ends).
inline float along_w(float z) { return ss(kZ0, kZ0 + 100.0f, z) * (1.0f - ss(-1500.0f, -1400.0f, z)); }
// The cliff's height over the sea at z.
inline float height(float z) {
    const float n = 0.6f * std::sin(z * 0.0123f + 0.4f) + 0.4f * std::sin(z * 0.0291f + 2.7f);
    const float h = std::clamp(37.0f + 15.0f * n, 20.0f, 56.0f);
    return h * (1.0f - 0.5f * cove(z)) * along_w(z);
}
// The face line's push out to sea at z (m; buttresses out, coves back).
inline float off(float z) {
    const float n = 0.5f * std::sin(z * 0.0371f + 1.3f) + 0.3f * std::sin(z * 0.0893f + 4.1f) + 0.2f * std::sin(z * 0.191f + 2.2f);
    const float b = std::pow(std::max(std::sin(z * 0.0700f + 0.5f), 0.0f), 3.0f);
    return 6.0f * n + 6.0f * b - 16.0f * cove(z);
}
// Metres inland from the foot of the face (negative: out at sea), and the face's horizontal run.
inline float inland(float x, float z) {
    const float m = line_m(z);
    return (line_x(z) + off(z) - x) / std::sqrt(1.0f + m * m);
}
inline float face_run(float H) { return 0.27f * H + 2.0f; }
// The beds' profile across the face: 0 at the foot, 1 at the top (steep risers, narrow ledges).
inline float beds(float t, float z) {
    const float nb = 6.0f;
    const float tc = std::clamp(t, 0.0f, 1.0f);
    const float s = tc * nb + 0.22f * std::sin(z * 0.047f) * 4.0f * tc * (1.0f - tc);      // (the beds wander along the face; foot and top stay put)
    const float k = std::floor(s), f = s - k;
    return std::clamp((k + ss(0.28f, 1.0f, f)) / nb, 0.0f, 1.0f);
}
// THE RULE: the ground h at (x, z) -> the ground with the cliffs.
inline float ground(float h, float x, float z) {
    if (x < kBox[0] || x > kBox[2] || z < kBox[1] || z > kBox[3]) return h;
    const float H = height(z);
    if (H < 0.5f) return h;
    const float u = inland(x, z);
    if (u < -82.0f) return h;
    const float F = face_run(H);
    float y, w;
    if (u < 0.0f) {                       // the wave-cut platform at the foot, just under the water, and the shallow shelf before it (2026-12-28)
        // (it falls evenly, a little less steep the further out: the surf reads how far the shore is from depth / slope, and a bed with
        //  bumps in it drew a thin white line round each of them - water_surf.glsl su_at)
        const float d = -kShore - u;                                    // metres out from the waterline
        y = kWater - 0.8f - (d > 0.0f ? 0.075f * d + 0.35f * (1.0f - std::exp(-d / 4.0f)) : 0.1625f * d);
        const float o = 5.0f * std::sin(0.061f * z + 1.0f) + 3.0f * std::sin(0.173f * z);      // (its outer edge is no line, and goes down over 34 m)
        w = ss(-74.0f + o, -40.0f + o, u);
    } else if (u < F) {                   // the face
        y = kWater + 0.5f + (H - 0.5f) * beds(u / F, z);
        w = 1.0f;
    } else {                              // the clifftop and the land behind it
        y = kWater + H + 2.2f * std::sin(x * 0.031f + 0.7f) * std::sin(z * 0.027f + 1.9f) * ss(F, F + 25.0f, u);
        w = 1.0f - ss(F + 90.0f, F + 300.0f, u);
    }
    w *= ss(0.0f, 0.15f, along_w(z));
    return russet_point::ground(h + (std::max(h, y) - h) * w, x, z);
}
// Inside the cliff stretch (0..1) - what the shaders colour as sandstone and tint the sea by.
inline float zone(float x, float z) {
    if (x < kBox[0] - 200.0f || x > kBox[2] + 300.0f || z < kBox[1] - 100.0f || z > kBox[3] + 100.0f) return 0.0f;
    const float u = inland(x, z);
    return ss(0.0f, 0.3f, along_w(z)) * (1.0f - ss(250.0f, 330.0f, u)) * ss(-420.0f, -300.0f, u);
}

// How much of the surf there is (water_surf.glsl): the fronts rise over the shelf, not again at its outer edge, where the bed drops away -
// a steep bed under a few metres of water reads as a shore close by.
inline float surf_weight(float x, float z) {
    if (x < 1500.0f || x > kBox[2] + 100.0f || z < kBox[1] || z > kBox[3]) return 1.0f;
    return 1.0f - ss(27.0f, 40.0f, -kShore - inland(x, z)) * ss(0.0f, 0.15f, along_w(z));
}

}  // namespace sea_cliffs
