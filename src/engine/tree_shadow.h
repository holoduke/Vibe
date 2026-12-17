#pragma once

#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::treesun {

// Keep in step with shaders/tree_shadow_grid.glsl. Both levels share a
// device buffer and a light basis. 10.5 m is exactly 7 fine or 2 coarse
// texels. Moving the origin by that amount leaves world samples fixed.
constexpr uint32_t near_size = 1280, far_size = 1536;
constexpr uint32_t grid_bytes = (near_size * near_size + far_size * far_size) * sizeof(uint32_t);
constexpr float snap = 10.5f;
struct Projection {
    glm::vec4 right{}, up{}, sun{};
};
inline Projection project(glm::vec3 sun, glm::vec3 eye) {
    sun = glm::normalize(sun);
    const glm::vec3 axis = sun.y > 0.9999f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    const glm::vec3 right = glm::normalize(glm::cross(axis, sun));
    const glm::vec3 up = glm::cross(sun, right);
    auto plane = [eye](glm::vec3 dir) {
        return glm::vec4(dir, snap * std::round(glm::dot(eye, dir) / snap));
    };
    return {plane(right), plane(up), plane(sun)};
}

// TLAS selection follows the player, who may be well away from a free camera.
// Terrain rays fade out by 900 m even if the ray instance list extends farther.
inline float ray_coverage(float radius, glm::vec3 eye, glm::vec3 pick) {
    return std::clamp(radius - glm::distance(glm::vec2(eye.x, eye.z), glm::vec2(pick.x, pick.z)), 0.0f, 820.0f);
}

struct Key {
    glm::vec3 eye{}, sun{};
    float range{}, winter{}, pixels{}, rim{}, altitude{};
    uint32_t chart{}, count{}, revision{};
    uint64_t frame{};
};
inline bool refresh(const Key& old, const Key& next) {
    if (!old.count || old.count != next.count || old.chart != next.chart || old.range != next.range) return true;
    const auto delta = next.eye - old.eye;
    const auto light = next.sun - old.sun;
    if (glm::dot(delta, delta) >= 16.0f * 16.0f || glm::dot(light, light) >= 0.004f * 0.004f ||
        std::abs(next.winter - old.winter) > 0.025f || std::abs(next.rim - old.rim) > 32.0f ||
        std::abs(next.altitude - old.altitude) > 16.0f ||
        std::abs(next.pixels - old.pixels) > old.pixels * 0.05f) return true;
    // Coalesce batches of arriving cells. A stopped camera must still
    // see the last batch, with no timer running once the forest settles.
    return old.revision != next.revision && next.frame - old.frame >= 8;
}

} // namespace vibe::treesun
