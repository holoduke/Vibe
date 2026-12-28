#pragma once
// WHAT A ROAD FEELS LIKE (2026-12-28, the owner: "a bit bouncy roads sometimes, without the cars going into the air ... onboard should
// get the feeling of a real road, not an unrealistic flat road"). Every laid road here is smooth to the millimetre: its shape is the
// survey's. A real one is not, and how much it is not has a measure: the power of its unevenness falls with the square of the
// waves a metre (ISO 8608), so the waves of 1 to 40 m each have their share, the long ones the most. This is that unevenness, in the
// world's own coordinates: the two sides of a car have the same long waves and short ones of their own (it bounces, and it rocks).
//
//   at        the height (m, about -0.035 .. 0.035 at strength 1: a road in fair use, class C) and the slope there
//   strength  how good the road is just here: most of it fair, now and then 100 to 200 m that want mending
//   share     how much of it a wheel follows at a speed: over 26 m/s less and less, so that what a wheel is asked to follow never falls
//             faster than its spring and the car's weight can push it - the car bounces, its wheels stay down. And from 32 km/h down
//             less, to nothing where it stands: it is parked on the road that is seen
//
// The wheels alone feel it (cage_car.cpp, the plane under each wheel; WheelFit::rough): the picture, feet and what lies on the road do not
// know it, nobody sees 2 cm under a rolling tyre. No engine types: tests/test_road_ride.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>

namespace vibe::road_ride {

struct Point { float h = 0.0f; glm::vec2 slope{0.0f}; };

inline float corner(int x, int z, uint32_t seed) {
    uint32_t h = uint32_t(x) * 0x9e3779b1u ^ uint32_t(z) * 0x85ebca77u ^ seed;
    h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
    return float(h & 0xffffffu) * (2.0f / 16777215.0f) - 1.0f;
}
// Smooth noise, -1 .. 1, another value every `cell` metres: its curve has no kink (a kink is a knock).
inline Point wave(float x, float z, float cell, uint32_t seed) {
    const float u = x / cell, v = z / cell, fu = std::floor(u), fv = std::floor(v), a = u - fu, b = v - fv;
    const int i = int(fu), j = int(fv);
    const float p = a * a * a * (a * (a * 6.0f - 15.0f) + 10.0f), q = b * b * b * (b * (b * 6.0f - 15.0f) + 10.0f);
    const float dp = 30.0f * a * a * (a - 1.0f) * (a - 1.0f) / cell, dq = 30.0f * b * b * (b - 1.0f) * (b - 1.0f) / cell;
    const float c00 = corner(i, j, seed), c10 = corner(i + 1, j, seed), c01 = corner(i, j + 1, seed), c11 = corner(i + 1, j + 1, seed);
    const float n = c00 + (c10 - c00) * p, s = c01 + (c11 - c01) * p;
    return { n + (s - n) * q, { ((c10 - c00) * (1.0f - q) + (c11 - c01) * q) * dp, (s - n) * dq } };
}

struct Octave { float cell, high; };
// (a wave is two to three cells long; below a metre the tyre's own footprint lies over it)
inline constexpr Octave kOctaves[] = { { 0.8f, 0.0022f }, { 1.7f, 0.0045f }, { 3.6f, 0.0105f }, { 7.5f, 0.0230f }, { 16.0f, 0.0150f } };

inline Point at(float x, float z) {
    Point r; uint32_t seed = 0x51f3u;
    for (const Octave& o : kOctaves) { const Point p = wave(x, z, o.cell, seed); r.h += o.high * p.h; r.slope += o.high * p.slope; seed += 0x1f35u; }
    return r;
}
inline float strength(float x, float z) {
    const float n = 0.5f + 0.5f * wave(x, z, 130.0f, 0x77a1u).h;      // (0 .. 1, about 0.5)
    const float k = std::clamp((n - 0.50f) / 0.28f, 0.0f, 1.0f);
    return 0.62f + 0.30f * n + 0.75f * k * k * (3.0f - 2.0f * k);
}
inline float share(float speed) {
    const float t = std::clamp(speed / 9.0f, 0.0f, 1.0f);
    return speed <= 26.0f ? t * t * (3.0f - 2.0f * t) : 26.0f / speed;
}

}  // namespace vibe::road_ride
