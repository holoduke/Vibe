// Shared by the CPU dispatch check, plant placement and distant ground shading.
#ifdef __cplusplus
#pragma once
#include <cstdint>
#include <glm/glm.hpp>
namespace vibe::wild_heath {
using uint = std::uint32_t;
using glm::vec2;
using glm::floor;
using glm::dot;
using glm::cos;
using glm::sin;
using glm::smoothstep;
using glm::min;
#define WH_FN inline
#else
#define WH_FN
#endif

#ifdef __cplusplus
constexpr
#endif
const float kWildHeathCell = 384.0f;
struct HeathStand {
    vec2 centre;
    float reach;
    float width;
    float angle;
};

// WHICH CELLS NEAR HOME MAY HAVE A STAND (32 x 32 of them, from cell -16; a row of z a word, bit = x + 16): clear of the
// tracks, the airfield, the flower meadows and every place of the level (test_heath.cpp holds it against their files;
// `vibe_tests "[heathmask]"` prints a new one). Beyond them every cell may.
#ifdef __cplusplus
constexpr uint kWildHeathMay[32] = {
#else
const uint kWildHeathMay[32] = uint[32](
#endif
    0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xfff3ffffu, 0xffe8ffffu, 0xffe4ffffu, 0xffefffffu,
    0xffffffffu, 0xffefffffu, 0xfff7ffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xfff4ffffu, 0xfff47fffu,
    0xfffbf7ffu, 0xffe33fffu, 0xfdffffffu, 0xffffdfffu, 0xfff5ffffu, 0xffe3ffffu, 0xfffbffffu, 0xffdfffffu,
    0xffffffffu, 0xffffffffu, 0xffefffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu
#ifdef __cplusplus
};
#else
);
#endif
WH_FN bool heath_cell_may(vec2 cell) {
    int x = int(cell.x) + 16, z = int(cell.y) + 16;
    if (x < 0 || z < 0 || x > 31 || z > 31) return true;
    return ((kWildHeathMay[z] >> uint(x)) & 1u) != 0u;
}

// More than half of the cells (2026-12-24, the owner: "i want to see more of it"; one in six before). Cast through
// signed int so negative cells wrap identically in C++ and GLSL.
WH_FN HeathStand heath_stand_any(vec2 cell) {
    uint h = uint(int(cell.x)) * 0x9e3779b9u ^ uint(int(cell.y)) * 0x85ebca6bu ^ 405u;
    h = (h ^ (h >> 16u)) * 0x7feb352du;
    h = (h ^ (h >> 15u)) * 0x846ca68bu;
    h ^= h >> 16u;
    HeathStand s;
    s.centre = vec2(0.0f);
    s.reach = s.width = s.angle = 0.0f;
    if ((h & 255u) >= 150u) return s;

    // At most 46.5 m of jitter + 131 m of reach. Each stand fades out
    // inside its cell, so a ground sample never needs its neighbours.
    vec2 jitter = vec2(float((h >> 8u) & 31u), float((h >> 13u) & 31u)) - 15.5f;
    s.centre = (cell + 0.5f) * kWildHeathCell + jitter * 3.0f;
    s.reach = 86.0f + 3.0f * float((h >> 18u) & 15u);
    s.width = min(s.reach, 66.0f + 4.0f * float((h >> 22u) & 15u));
    s.angle = float(h >> 26u) * (3.14159265f / 64.0f);
    return s;
}

WH_FN HeathStand heath_stand(vec2 cell) {
    HeathStand s = heath_stand_any(cell);
    if (s.reach > 0.0f && !heath_cell_may(cell)) s.reach = 0.0f;
    return s;
}

// HOW HIGH THE HEATH CLIMBS: past the green grass (52 - 75 m) to 108 - 134 m, under the summer snow; on the volcano's own
// land (a box 300 m soft inward: ash) it ends at 52 - 70 m.
WH_FN float heath_alt(vec2 p, float y) {
    if (y <= 52.0f) return 1.0f;
    if (y >= 134.0f) return 0.0f;
    float ash = smoothstep(0.0f, 300.0f, min(min(-360.0f - p.x, p.x + 7100.0f), min(p.y - 340.0f, 6960.0f - p.y)));
    return 1.0f - smoothstep(108.0f - 56.0f * ash, 134.0f - 64.0f * ash, y);
}

WH_FN float wild_heath_open(vec2 p) {
    HeathStand s = heath_stand(floor(p / kWildHeathCell));
    if (s.reach == 0.0f) return 0.0f;
    vec2 d = p - s.centre;
    if (dot(d, d) >= s.reach * s.reach) return 0.0f;
    vec2 axis = vec2(cos(s.angle), sin(s.angle));
    vec2 q = vec2(dot(d, axis) / s.reach, dot(d, vec2(-axis.y, axis.x)) / s.width);
    // Same density as the race infield. heath_drift breaks up the interior
    // and draws the fine, irregular fringe in both grass and terrain.
    return 0.78f * (1.0f - smoothstep(0.16f, 1.0f, dot(q, q)));
}

#undef WH_FN
#ifdef __cplusplus
} // namespace vibe::wild_heath
#endif
