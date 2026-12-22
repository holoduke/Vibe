#pragma once
// FOREST STANDS (2026-12-19): which kind of tree stands where. Until now a tree was a conifer by a die
// against its height alone, so every wood was the same even salt-and-pepper mix at a given altitude.
// A real wood is made of STANDS: a dark block of conifers on the shaded side of a hill, broadleaves on
// the sunny bank and in the damp ground low by the water, mixed only where two stands meet.
//
// The rule gives the share of conifers at a spot from facts both planters already have:
//   - the height (the old rule, kept as the trend: broadleaves low, conifers toward the treeline);
//   - the aspect (`sunny` = the ground normal's z, +z faces south - as flora_community.h): shaded
//     faces lean to conifers, sunny ones to broadleaves;
//   - the damp ground low over the local water: broadleaves;
//   - a stand noise of ~300 m (two octaves) in WORLD coordinates (chart-independent), which decides
//     the stand where the facts leave it open;
// and sharpens the sum, so that most ground belongs to one kind and the border between two stands
// is a mixed belt of a few tens of metres.
//
// Used by nature/veg_stream.cpp (the streamed woods, a worker) and world_props.cpp (the home tile).
// It only changes WHICH tree stands on a spot, never where a tree stands: the planters draw the same
// dice in the same order as before. Pure arithmetic on floats: the same wood on every machine.
// Tests: tests/test_forest_stand.cpp `[forest]`.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::stand {

inline float fract(float v) { return v - std::floor(v); }
inline float smoothstep(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
// (an integer hash of the lattice point: exact at any distance from home, unlike a hash of the float)
inline float lattice(int x, int z) {
    uint32_t h = uint32_t(x) * 0x9E3779B1u ^ (uint32_t(z) * 0x85EBCA77u + 0xC2B2AE3Du);
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return float(h >> 8) * (1.0f / 16777216.0f);
}
inline float vnoise(float x, float z) {
    const float fx0 = std::floor(x), fz0 = std::floor(z);
    const int ix = int(fx0), iz = int(fz0);
    float tx = x - fx0, tz = z - fz0;
    tx = tx * tx * (3.0f - 2.0f * tx); tz = tz * tz * (3.0f - 2.0f * tz);
    const float a = lattice(ix, iz), b = lattice(ix + 1, iz), c = lattice(ix, iz + 1), d = lattice(ix + 1, iz + 1);
    return (a + (b - a) * tx) * (1.0f - tz) + (c + (d - c) * tx) * tz;
}

constexpr float kStandSize = 300.0f;        // m: the stand noise's first octave

// The old rule: the share of conifers by height alone (kept as the trend, and as what the tests compare with).
inline float pine_share_by_height(float h) { return std::clamp((h - 28.0f) / 30.0f, 0.15f, 0.95f); }

// The share of conifers (0..1) at world (wx, wz): ground height h, the local water level, `sunny` -1..1.
inline float pine_share(float wx, float wz, float h, float water_level, float sunny) {
    const float trend = pine_share_by_height(h);
    const float shade = -0.22f * std::clamp(sunny * 3.0f, -1.0f, 1.0f);              // (a slope of ~20 degrees counts in full)
    const float damp = -0.30f * (1.0f - smoothstep(3.0f, 9.0f, h - water_level));
    const float n = 0.65f * vnoise(wx * (1.0f / kStandSize) + 17.3f, wz * (1.0f / kStandSize) - 41.9f)
                  + 0.35f * vnoise(wx * (2.3f / kStandSize) - 7.1f, wz * (2.3f / kStandSize) + 23.6f);
    // (the noise weighs enough that the lowland's sixth of conifers stands together as stands of its own,
    //  not as a rare stranger among the broadleaves - and the same for broadleaves high up)
    const float s = trend + shade + damp + 2.4f * (n - 0.5f);
    // (never quite pure: a few strangers in every stand)
    return 0.04f + 0.92f * smoothstep(0.22f, 0.78f, s);
}

// Standing dead wood. Keep isolated losses throughout the forest, with
// small patches of heavier damage. Thin out towards open grassland.
// Sample in home coordinates even when rendering from another chart.
inline float snag_share(float x, float z, float cover) {
    const float woods = smoothstep(.10f, .60f, cover);
    if (woods == 0.f) return 0.f;
    const float damage = vnoise(x / 32.f + 73.4f, z / 32.f - 18.2f);
    return woods * (.042f + .16f * smoothstep(.62f, .93f, damage));
}

struct Snags {
    int bare = -1, broken = -1;

    // Use independent hashes for survival and shape, leaving the planter's
    // random sequence, tree spacing, rotation and rank alone.
    int choose(int live, float x, float z, float cover) const {
        const int ix = int(std::floor(x)), iz = int(std::floor(z));
        if (lattice(ix ^ 0x165B7, iz) >= snag_share(x, z, cover)) return live;
        if (broken >= 0 && (bare < 0 || lattice(ix, iz ^ 0x64A19) < .38f)) return broken;
        return bare >= 0 ? bare : live;
    }
};

}  // namespace vibe::stand
