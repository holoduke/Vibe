#pragma once
// The ground of Raven Point (levels/city/places/russet_point): the car park, the path, the plaza and the terrace are levelled
// in the sea cliffs' own rule (sea_cliffs.h ground), which is stored as height tiles. A ground shape in viewpoint.places
// would level the LAND UNDER the cliff instead: 33 m of bank at the cliff's edge that the tiles have to take back sample
// by sample, and a ridge 3 m high along the terrace came out of it (2026-12-25). x and z from the place's `at`, x east,
// z south; levels over it, 8 cm under the paving (the terrace: 16). After a change: vibe_placeauthor sea_cliffs, then vibe_roadbake. No engine types.
#include <algorithm>
#include <cmath>

namespace russet_point {

inline constexpr float kX = 1610.0f, kY = 73.2f, kZ = -1977.0f;
// x0, z0, x1, z1, the level at x0 and at x1, the bank's length all round
struct Level { float x0, z0, x1, z1, h0, h1, bank; };
inline constexpr float kPark = 1.52f, kPlaza = 0.92f, kTerrace = -0.16f;
inline constexpr Level kLevels[] = {
    { -62.4f, -10.1f, -33.6f, 10.1f, kPark, kPark, 13.0f },
    { -34.0f, -9.9f, -28.5f, 2.1f, kPark, kPark, 8.0f },
    { -28.5f, -2.1f, -21.0f, 2.1f, kPark, kPlaza, 6.0f },
    { -21.0f, -10.0f, -8.0f, 7.6f, kPlaza, kPlaza, 8.0f },
    { -8.0f, -2.1f, 8.0f, 2.1f, kPlaza, kTerrace, 7.0f },
    { 8.0f, -8.8f, 31.2f, 8.8f, kTerrace, kTerrace, 7.0f },
    { 13.5f, -12.8f, 24.5f, 12.8f, kTerrace, kTerrace, 7.0f },
};
// The stretch of the cliff's edge before the terrace (z from north to south): its crags are chosen by hand (rock_formations.cpp place_coast).
inline bool on_terrace(float z) { return std::abs(z - kZ - 1.5f) < 25.0f; }
// The clifftop h at (x, z) -> with the levels in it. The nearest shape is the one that counts; between two of one height
// there is no seam, and where they meet at different ones the ramp's end has the level's height.
inline float ground(float h, float x, float z) {
    x -= kX; z -= kZ;
    if (x < -80.0f || x > 45.0f || z < -30.0f || z > 30.0f) return h;
    float sum = 0.0f, weight = 0.0f, keep = 1.0f;
    for (const Level& l : kLevels) {
        const float dx = std::max({ l.x0 - x, x - l.x1, 0.0f }), dz = std::max({ l.z0 - z, z - l.z1, 0.0f });
        const float d = std::sqrt(dx * dx + dz * dz);
        if (d >= l.bank) continue;
        const float t = d / l.bank, k = t * t * (3.0f - 2.0f * t), w = (1.0f - k) / (d * d + 0.0004f);
        sum += w * (l.h0 + (l.h1 - l.h0) * std::clamp((x - l.x0) / (l.x1 - l.x0), 0.0f, 1.0f));
        weight += w;
        keep = std::min(keep, k);
    }
    return weight > 0.0f ? h * keep + (kY + sum / weight) * (1.0f - keep) : h;
}

}  // namespace russet_point
