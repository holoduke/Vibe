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

// Keep one in six cells. The seed leaves the tracks, airfield and existing
// flower meadows clear (checked in test_heath.cpp). Cast through signed int
// so negative cells wrap identically in C++ and GLSL.
WH_FN HeathStand heath_stand(vec2 cell) {
    uint h = uint(int(cell.x)) * 0x9e3779b9u ^ uint(int(cell.y)) * 0x85ebca6bu ^ 405u;
    h = (h ^ (h >> 16u)) * 0x7feb352du;
    h = (h ^ (h >> 15u)) * 0x846ca68bu;
    h ^= h >> 16u;
    HeathStand s;
    s.centre = vec2(0.0f);
    s.reach = s.width = s.angle = 0.0f;
    if ((h & 255u) >= 43u) return s;

    // At most 46.5 m of jitter + 131 m of reach. Each stand fades out
    // inside its cell, so a ground sample never needs its neighbours.
    vec2 jitter = vec2(float((h >> 8u) & 31u), float((h >> 13u) & 31u)) - 15.5f;
    s.centre = (cell + 0.5f) * kWildHeathCell + jitter * 3.0f;
    s.reach = 86.0f + 3.0f * float((h >> 18u) & 15u);
    s.width = 47.0f + 2.0f * float((h >> 22u) & 15u);
    s.angle = float(h >> 26u) * (3.14159265f / 64.0f);
    return s;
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
