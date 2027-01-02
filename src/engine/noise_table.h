#pragma once
#include "engine/terrain_noise.h"
// THE NOISE TABLE (2027-01-01; shaders/noise_table.glsl, scene binding 93): the numbers a value noise stands on, one a cell, in a small
// picture instead of a formula. A program that draws water calls its noise some 120 times and every call was written out in full, forty
// instructions each: the card spent its time fetching the program. One gather reads a cell's four corners.
// The numbers are hash21's own (terrain_noise.h), so the patterns are those the formula gave round the origin; they repeat after kSide
// cells. NOT for the ground's height or anything else the processor works out too, nor for what must fit a chart's tile
// (scene_ubo.glsl tile_noise2).
#include <cmath>
#include <cstdint>
#include <vector>

namespace vibe::noise_table {
constexpr int kSide = 512;            // (shaders/noise_table.glsl kNoiseSide)
constexpr unsigned kBinding = 93;

inline float value(int x, int y) { return terrain_noise::rm_hash21(glm::vec2(float(x), float(y))); }
inline std::vector<uint16_t> pixels() {
    std::vector<uint16_t> px(size_t(kSide) * kSide);
    for (int y = 0; y < kSide; ++y)
        for (int x = 0; x < kSide; ++x) px[size_t(y) * kSide + size_t(x)] = uint16_t(std::lround(value(x, y) * 65535.0f));
    return px;
}
}  // namespace vibe::noise_table
