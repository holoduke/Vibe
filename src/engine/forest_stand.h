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
// Only the kind and size change. Keep positions fixed by letting the planters draw the same
// dice in the same order as before. Pure arithmetic on floats: the same wood on every machine.
// Tests: tests/test_forest_stand.cpp `[forest]`.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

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

// The canopy breaks into smaller patches within a stand. Use home metres
// for both planters. Two rotated fields avoid rows along the terrain grid.
// Regrowth shortens trees after spacing has been decided. It also lets
// light down to the bushes, which otherwise stay low under a closed canopy.
struct Patch {
    float regrowth;
    float light;
    float woods;

    float tree_scale(float size_roll) const {
        return 1.f - regrowth * (.56f - .22f * size_roll);
    }
    float bush_scale() const {
        return 1.f + woods * (.24f * light - .32f) + .28f * regrowth;
    }
};

inline Patch patch(float x, float z, float cover) {
    const float woods = smoothstep(.08f, .52f, cover);
    if (woods == 0.f) return {};
    const float a = .8f*x + .6f*z, b = .8f*z - .6f*x;
    const float opening = vnoise(a / 36.f + 19.7f, b / 36.f - 53.1f);
    const float fringe = vnoise(x / 14.f - 31.7f, z / 14.f + 8.3f);
    const float regrowth = woods * smoothstep(.54f, .79f, .73f * opening + .27f * fringe);
    const float light = vnoise(b / 73.f - 16.3f, a / 73.f + 24.7f);
    return {regrowth, light, woods};
}

// Pool order is shared with the five ordinary shrub meshes. A local
// thicket favours one habit while keeping unrelated plants among it.
enum Shrub { Bramble, BirchShoot, Hazel, LowScrub, Osier, ShrubCount };
inline int shrub_index(const Patch& p, float x, float z, float above_water, float roll, int count) {
    const int original = std::min(int(roll * count), count - 1);
    if (count != ShrubCount || p.woods == 0.f) return original;
    const float r = lattice(int(std::floor(x*2.f)) ^ 0x37AC, int(std::floor(z*2.f)) ^ 0x116A);
    if (r >= .63f * p.woods) return original;
    const float thicket = vnoise(x/11.f + 10.3f, z/11.f - 18.1f);
    if (above_water < 5.f + 5.f * thicket) return Osier;
    if (p.regrowth > .35f && thicket > .28f) return BirchShoot;
    if (thicket + .32f * p.light > .83f) return Bramble;
    return thicket < .39f ? LowScrub : Hazel;
}

// Indices in the two foliage atlas sheets. Build the pools from the
// generated models, since different seeds can have different leaf mixes.
enum Leaf { Oak, Spruce, Birch, Pine, Maple, Larch, Willow, LeafCount };

struct Palette {
    std::vector<int> models[LeafCount];

    void add(int cell, int model) {
        if (cell >= 0 && cell < LeafCount) models[cell].push_back(model);
    }

    int choose(int fallback, bool conifer, const Patch& p, float x, float z,
               float above_water, float sunny, float which) const {
        if (p.woods == 0.f) return fallback;
        // Leave interlopers even at the centre of a patch. Single-model
        // species get a smaller share to avoid rows of identical crowns.
        const float moisture = 1.f - smoothstep(3.f, 13.f, above_water);
        const float sun = std::clamp(sunny * 2.5f, -1.f, 1.f);
        const float warmth = p.light + .14f * sun;
        Leaf kind;
        if (conifer) {
            kind = warmth < .43f ? Spruce : warmth > .72f ? Larch : Pine;
        } else if (moisture > .36f && p.light < .32f + .44f * moisture) {
            kind = Willow;
        } else if (p.regrowth > .38f || warmth > .62f) {
            kind = Birch;
        } else {
            kind = warmth < .32f ? Maple : Oak;
        }
        // Keep the new willow crowns off dry uplands even if the original
        // uniform roll happened to land on one.
        if (!conifer && moisture == 0.f && !models[Birch].empty()) {
            const auto& wet = models[Willow];
            if (std::find(wet.begin(), wet.end(), fallback) != wet.end())
                fallback = models[Birch][size_t(which * float(models[Birch].size())) % models[Birch].size()];
        }
        const auto& group = models[kind];
        if (group.empty()) return fallback;
        const float bias = group.size() == 1 ? .44f : .76f;
        const float mix = lattice(int(std::floor(x)) ^ 0x359D, int(std::floor(z)) ^ 0x5E71);
        if (mix >= bias * p.woods) return fallback;
        return group[std::min(size_t(which * float(group.size())), group.size() - 1)];
    }
};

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

// Both home and streamed trees use this after the spacing test and before
// building collisions. Veteran trees and volcanic snags bypass it.
struct Tree { int model; float scale; };

inline Tree grow(const Palette& palette, const Snags& snags, int model, bool conifer,
                 float x, float z, float cover, float above_water, float sunny,
                 float which, float size, float scale) {
    const int selected = snags.choose(model, x, z, cover);
    if (selected != model || cover <= .08f) return {selected, scale};
    const auto p = patch(x, z, cover);
    return {palette.choose(model, conifer, p, x, z, above_water, sunny, which),
            scale * p.tree_scale(size)};
}

}  // namespace vibe::stand
