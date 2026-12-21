#pragma once
#include <glm/glm.hpp>
#include <cmath>

namespace vibe::terrain_noise {
inline glm::vec3 rm_fract(glm::vec3 v) { return v - glm::floor(v); }
inline float     rm_fract1(float v)    { return v - std::floor(v); }

// hash21 — exactly mirrors the shader's hash function.
inline float rm_hash21(glm::vec2 p) {
    glm::vec3 p3 = rm_fract(glm::vec3(p.x, p.y, p.x) * 0.1031f);
    p3 += glm::dot(p3, glm::vec3(p3.y, p3.z, p3.x) + 19.19f);
    return rm_fract1((p3.x + p3.y) * p3.z);
}

inline float rm_noised(glm::vec2 p, glm::vec2& deriv) {
    glm::vec2 i = glm::floor(p);
    glm::vec2 f = p - i;
    // Hermite cubic — MUST stay byte-identical in meaning to
    // terrain_raymarch.frag / grass_raymarch.frag noised(). This is
    // the CPU FBM that bakes the physics heightfield + grass baseline;
    // if it diverges from the shader the collision surface no longer
    // matches the visible terrain. (Reverted quintic experiment.)
    glm::vec2 u  = f * f * (3.0f - 2.0f * f);
    glm::vec2 du = 6.0f * f * (1.0f - f);
    float a = rm_hash21(i + glm::vec2(0, 0));
    float b = rm_hash21(i + glm::vec2(1, 0));
    float c = rm_hash21(i + glm::vec2(0, 1));
    float d = rm_hash21(i + glm::vec2(1, 1));
    float val = a + (b - a) * u.x + (c - a) * u.y + (a - b - c + d) * u.x * u.y;
    deriv = du * (glm::vec2(b - a, c - a) +
                  (a - b - c + d) * glm::vec2(u.y, u.x));
    return val;
}

// Mirror of shader m2 = mat2(0.8, -0.6, 0.6, 0.8). GLSL is column-major;
// applying m * p = (col0*p.x + col1*p.y) gives:
//   x' =  0.8*p.x + 0.6*p.y
//   y' = -0.6*p.x + 0.8*p.y
inline glm::vec2 rm_rotate(glm::vec2 p) {
    return glm::vec2(0.8f * p.x + 0.6f * p.y,
                     -0.6f * p.x + 0.8f * p.y);
}
} // namespace vibe::terrain_noise
