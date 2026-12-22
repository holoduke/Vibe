#pragma once
#include <cstdint>
#include <vector>
#include <glm/vec3.hpp>

// Home coordinates in metres. The CPU and GPU both sample the same surveyed
// grid, including the road cut. tools/volcano/Bruna.cs writes both textures.
namespace vibe::volcano {
inline constexpr float x = -3064.635f, z = 2984.268f;
inline constexpr int side = 2305, tile = 1024;
inline constexpr float left = -7140, top = 108, spacing = 3;
inline constexpr float half_width = 4.65f;
inline constexpr int field_bytes = side * side * 4;
const std::vector<uint8_t>& textures();
const std::vector<glm::vec3>& route();

struct Sample {
    float height = 0, road = 1000000, weight = 0;
    float ground(float h) const { return h + (height - h) * weight; }
};
// Road planning reads the survey before any fine relief or pavement.
Sample lookup(float px, float pz, bool detail=true);
inline Sample sample(float px, float pz, bool detail=true) {
    if (px >= -360 || pz <= 340 || px <= -7100 || pz >= 6960) return {};
    return lookup(px, pz, detail);
}
inline bool bare(float px, float pz) {
    const auto s = sample(px,pz);
    return s.road < 9 || (s.weight > .85f && s.height > 540);
}
} // namespace vibe::volcano
