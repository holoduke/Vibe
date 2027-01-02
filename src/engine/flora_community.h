#pragma once
// THE WILD FLORA (2026-12-13): the plant communities of the procedural world - coast, meadow, wet margins,
// woodland floor, hill heath, alpine, rare patches. This is the C++ twin of shaders/flora_community.glsl
// (the rule itself, comments there) - KEEP THE TWO IN STEP: constants, hashes, order of operations. The
// shaders place it (tuft_place.comp flora_place); this side is for the tests (tests/test_flora.cpp
// `[flora]`) and for plant_gpu.cpp (the kind's numbers, the flora grid).
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace vibe::flora {

constexpr int kComm = 9, kSlots = 33;
constexpr int kPurpleGrass = 32;
enum Comm { kCoast = 0, kMeadow = 1, kWet = 2, kWood = 3, kHill = 4, kAlpine = 5, kRare = 6, kKept = 7, kKeptEdge = 8 };      // (the last two by the place, not by weights(): beside roads, between buildings - engine/kept_ground.h)

// The GPU kind's numbers (plant_gpu.cpp kinds[14]).
constexpr float kRange = 80.0f;            // m
constexpr float kCandidates = 1.8f;        // a square metre, before any rejection
constexpr unsigned kRoom = 5000u;          // room in each list (each level) of the species it uses
// The castle's hand-scattered plants (scatter.cpp: a square of 280 m round the origin): the flora fades in outside it.
constexpr float kCastleSquare0 = 250.0f, kCastleSquare1 = 290.0f;
// THE FLORA GRID (plant_gpu.cpp): the forest's density and the distance to a river round the camera, kGridN x kGridN
// nodes kGridStep apart, two a vec4 after the hard ground's rows (header: origin x z, step, n).
constexpr int kGridN = 40;
constexpr float kGridStep = 16.0f;
constexpr int kGridRows = 1 + kGridN * kGridN / 2;
constexpr int kGridFreshMax = 40;          // nodes worked out a frame at most (the rest the next frames)

inline bool hook_off() { return std::getenv("VIBE_NO_FLORA") != nullptr; }      // VIBE_NO_FLORA=1: no wild flora (plant_gpu.cpp gives its lists no room; the far turf no flower colour)

inline float fract(float v) { return v - std::floor(v); }
inline float saturate(float v) { return std::fmin(std::fmax(v, 0.0f), 1.0f); }
inline float smoothstep(float e0, float e1, float x) {
    const float t = saturate((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float h21(float x, float y) {                        // fl_h21
    float p0 = fract(x * 0.1031f), p1 = fract(y * 0.1031f), p2 = fract(x * 0.1031f);
    const float d = p0 * (p1 + 33.33f) + p1 * (p2 + 33.33f) + p2 * (p0 + 33.33f);
    p0 += d; p1 += d; p2 += d;
    return fract((p0 + p1) * p2);
}
inline float vn(float x, float y) {                         // fl_vn
    const float ix = std::floor(x), iy = std::floor(y);
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3.0f - 2.0f * fx); fy = fy * fy * (3.0f - 2.0f * fy);
    return mix(mix(h21(ix, iy), h21(ix + 1.0f, iy), fx), mix(h21(ix, iy + 1.0f), h21(ix + 1.0f, iy + 1.0f), fx), fy);
}

constexpr int kMesh[kSlots] = { 15, 45, 1, 13, 2, 46, 2, 5, 1, 4, 8, 10, 6, 7, 12, 13, 6, 0, 3, 1, 12, 14, 11, 48, 36, 47, 15, 3, 47, 5, 1, 9, 15 };
constexpr int kFlag[kSlots] = { 24, 1, 1, 1, 1, 9, 1, 1, 1, 1, 9, 1, 1, 8, 1, 1, 1, 8, 2, 2, 1, 4, 8, 9, 25, 8, 24, 1, 1, 1, 1, 8, 24 };
constexpr int kCommSlot[kComm * 8] = {
    0, 1, 2, 3, 4, 5, 31, 10,   6, 7, 8, 9, 10, 11, 31, 12,   13, 14, 15, 16, 17, 7, 22, 10,
    17, 18, 19, 20, 21, 22, 23, 8,   24, 5, 25, 26, 27, 1, 7, 10,   28, 29, 30, 26, 1, 27, 25, 0,
    12, 6, 20, 23, 9, 8, 7, 16,   10, 11, 8, 7, 31, 29, 26, 19,   31, 22, 11, 26, 7, 10, 23, 8 };
// (slot 5, the alpine rose: the hills only, 0 on the coast)
constexpr float kCommW[kComm * 8] = {
    3.0f, 3.0f, 1.5f, 0.6f, 0.5f, 0.0f, 0.3f, 0.3f,
    1.0f, 1.2f, 1.2f, 0.8f, 1.5f, 0.8f, 0.6f, 0.15f,
    3.0f, 1.0f, 1.2f, 0.8f, 0.8f, 0.4f, 0.3f, 0.3f,
    3.0f, 1.5f, 1.0f, 0.5f, 0.6f, 0.6f, 0.5f, 0.15f,
    3.0f, 1.2f, 1.2f, 1.5f, 0.6f, 0.2f, 0.2f, 0.2f,
    2.0f, 0.8f, 1.0f, 1.2f, 0.6f, 0.4f, 0.3f, 0.0f,
    0.0f, 0.0f, 0.0f, 0.0f, 0.25f, 0.25f, 0.25f, 0.15f,
    2.6f, 1.7f, 1.1f, 0.9f, 0.35f, 0.0f, 0.0f, 0.0f,
    1.5f, 0.8f, 1.3f, 1.2f, 0.5f, 0.5f, 0.12f, 0.35f };
constexpr float kDensity[kComm] = { 0.70f, 0.38f, 0.65f, 0.50f, 0.56f, 0.35f, 0.62f, 0.46f, 0.72f };
// The meshes the flora draws into (plant_gpu.cpp gives their lists room): every kMesh value.
constexpr int kSpecies[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 45, 46, 47, 48 };      // (15, 36: the tufts' and the heather's own lists)

struct Ground {
    float x = 0.0f, z = 0.0f, h = 30.0f, hw = 10.0f, sea = 0.0f, slope = 0.0f, sunny = 0.0f, forest = 0.0f, river = 1e4f;
    float lie = 0.0f;      // the lie of the land: +1 in a hollow .. -1 on a crest (land_lie.h)
};

inline void weights(const Ground& g, float w[kComm]) {
    const float coast = smoothstep(0.25f, 0.65f, g.sea) * (1.0f - smoothstep(30.0f, 55.0f, g.hw));
    const float alt = g.h - 12.0f * g.lie - 10.0f * g.sunny + 20.0f * (vn(g.x * (1.0f / 160.0f) + 3.1f, g.z * (1.0f / 160.0f) + 7.9f) - 0.5f);
    const float alpine = std::fmax(smoothstep(105.0f, 130.0f, alt), smoothstep(30.0f, 40.0f, g.slope) * smoothstep(40.0f, 70.0f, alt));
    // (water stands in a hollow of the low land too, far from any river)
    const float seep = 0.75f * smoothstep(0.50f, 0.90f, g.lie) * (1.0f - smoothstep(60.0f, 90.0f, g.h));
    const float wet = std::fmax(std::fmax(1.0f - smoothstep(0.4f, 2.6f, g.hw), 1.0f - smoothstep(6.0f, 22.0f, g.river)), seep) * (1.0f - smoothstep(18.0f, 30.0f, g.slope));
    const float wood = smoothstep(0.22f, 0.55f, g.forest);
    const float hill = std::fmax(smoothstep(46.0f, 66.0f, alt), 0.7f * smoothstep(14.0f, 26.0f, g.slope) * smoothstep(30.0f, 50.0f, alt));
    float left = 1.0f;
    w[0] = coast;          left -= w[0];
    w[5] = alpine * left;  left -= w[5];
    w[2] = wet * left;     left -= w[2];
    w[3] = wood * left;    left -= w[3];
    w[4] = hill * left;    left -= w[4];
    w[1] = std::fmax(left, 0.0f);
    const float rare = 0.9f * smoothstep(0.77f, 0.90f, vn(g.x * (1.0f / 75.0f) + 31.7f, g.z * (1.0f / 75.0f) - 4.3f));
    w[6] = rare * (w[1] + w[4]);
    w[1] *= 1.0f - rare; w[4] *= 1.0f - rare;
    w[7] = w[8] = 0.0f;
}

inline float season_share(int flag, const float season[4]) {
    float m[4] = { 1.0f, 1.0f, 0.9f, 0.6f };
    if (flag & 2) { m[0] = 1.6f; m[1] = 0.6f; m[2] = 0.15f; m[3] = 0.0f; }
    else if (flag & 4) { m[0] = 0.3f; m[1] = 0.6f; m[2] = 2.0f; m[3] = 0.2f; }
    else if (flag & 1) { m[0] = 0.8f; m[1] = 1.0f; m[2] = 0.35f; m[3] = 0.05f; }
    const float s = season[0] + season[1] + season[2] + season[3];
    return (season[0] * m[0] + season[1] * m[1] + season[2] * m[2] + season[3] * m[3]) / std::fmax(s, 1e-3f);
}

inline int pick_in(const Ground& g, const float season[4], int comm, float u1, float u2) {
    const float patchy = 0.3f + 1.4f * smoothstep(0.3f, 0.8f, vn(g.x * (1.0f / 38.0f) + 7.7f, g.z * (1.0f / 38.0f) + 1.3f));
    const bool open = comm == kMeadow || comm == kHill;
    const float freq = open ? 1.0f / 96.0f : 1.0f / 61.0f;
    const float zone = vn(g.x * freq - 3.1f, g.z * freq + 12.9f);
    const float clear = 1.0f - 0.85f * smoothstep(0.72f, 0.86f, zone);
    if (u1 >= kDensity[comm] * patchy * clear) return -1;
    if (open) {
        const float purple = 0.88f * (1.0f - smoothstep(0.23f, 0.50f, zone));
        if (u2 < purple) return kPurpleGrass;
        u2 = (u2 - purple) / (1.0f - purple);
    }
    // Within a community, warmer banks favour poppies and cornflowers.
    // Shaded hollows favour ferns and fungi. River meadows grade into the
    // damp verge, still using exactly one plant candidate at each location.
    const float exposure = std::fmax(smoothstep(-0.42f, 0.46f, g.sunny), 0.9f * smoothstep(0.25f, 0.80f, -g.lie));
    const float damp = std::fmax(std::fmax(1.0f - smoothstep(1.0f, 5.0f, g.hw), 1.0f - smoothstep(8.0f, 44.0f, g.river)), smoothstep(0.20f, 0.80f, g.lie));
    const float shelter = smoothstep(0.25f, 0.88f, g.forest) * (1.0f - 0.55f * exposure);
    const float dry = exposure * (1.0f - damp);
    const int rtype = int(h21(std::floor(g.x * (1.0f / 150.0f)) + 5.0f, std::floor(g.z * (1.0f / 150.0f)) + 9.0f) * 4.0f);
    float sw[8], tot = 0.0f;
    for (int k = 0; k < 8; ++k) {
        const int s = kCommSlot[comm * 8 + k];
        float wk = kCommW[comm * 8 + k];
        if (comm == kRare && k == rtype) wk = 6.0f;
        if (comm != kRare || k >= 4) wk *= 0.12f + 1.8f * smoothstep(0.4f, 0.78f, vn(g.x * (1.0f / 24.0f) + 13.7f * float(s + 1), g.z * (1.0f / 24.0f) + 5.3f * float(s + 1)));
        if (s == 6 || s == 9 || s == 27) wk *= 0.54f + 1.62f * dry;
        if (s == 7 || s == 10 || s == 15) wk *= 0.70f + 1.34f * damp;
        if (s == 17 || s == 21) wk *= 0.65f + 1.85f * shelter;
        if (s == 20 || s == 23) wk *= 1.42f - 1.02f * shelter;
        wk *= season_share(kFlag[s], season);
        if (s == 13) wk *= 1.0f - smoothstep(0.8f, 1.4f, g.hw);
        if (s == 0)  wk *= smoothstep(0.6f, 1.4f, g.hw);
        if (s == 0)  wk *= 1.0f - smoothstep(8.0f, 16.0f, g.hw);
        sw[k] = wk; tot += wk;
    }
    if (tot <= 1e-4f) return -1;
    float t = u2 * tot;
    for (int k = 0; k < 8; ++k) { t -= sw[k]; if (t < 0.0f) return kCommSlot[comm * 8 + k]; }
    return kCommSlot[comm * 8 + 7];
}
inline int pick(const Ground& g, const float season[4], float u0, float u1, float u2, int& comm) {
    float w[kComm];
    weights(g, w);
    comm = 1;
    float acc = 0.0f;
    for (int c = 0; c < kComm; ++c) { acc += w[c]; if (u0 < acc) { comm = c; break; } }
    return pick_in(g, season, comm, u1, u2);
}

inline bool excluded(float grows, float hw, float carpet, bool hard) {
    return grows <= 0.02f || hw < 0.15f || carpet > 0.6f || hard;
}

} // namespace vibe::flora
