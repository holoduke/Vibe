#pragma once
#include <algorithm>
#include <cstdint>
#include <glm/vec4.hpp>

namespace vibe::near_ground {
// A lawn is either clipped wild grass or planted turf covering the soil.
// The two mask values both fall in the short-grass band for flowers.
struct Lawn {
    glm::vec4 bounds;
    bool planted = false;
};
constexpr uint8_t mown = 222, planted = 221;
// 1 m streamed ground grid. RGB holds metres above -64 in unsigned 12.12
// fixed point. The origin in row zero and the cut mask in A are separate.
// Keep in step with shaders/near_ground.glsl.
constexpr float limit = 4032.f;
inline void pack(unsigned char* rgb, float height) {
    const auto v = uint32_t(std::clamp((height+64.f)*4096.f,0.f,16777215.f));
    rgb[0]=uint8_t(v>>16);
    rgb[1]=uint8_t(v>>8);
    rgb[2]=uint8_t(v);
}
inline float unpack(const unsigned char* rgb) {
    return float((rgb[0]<<16) | (rgb[1]<<8) | rgb[2])/4096.f-64.f;
}
} // namespace vibe::near_ground
