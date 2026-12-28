#pragma once
// THE ROCK'S BEDS (2026-12-28): which way the layers of the landscape's rock run. One field for the whole world: wide, gentle folds.
// A bed is level nowhere for long and steep nowhere: along a cliff it bends one way over a hundred metres or so and then back.
// (Until then every 600 m had a direction and a dip of its own, 22 to 90 degrees, and a scanned cliff piece kept the angle it was
// photographed with: side by side the layers ran every way.) Who follows it: the cliff walls (rock_cliffs.cpp turns each on the
// face until its own beds run along these), the formations and boulders (rockf::structure_at) and every drawn pattern of beds
// (shaders/rock_structure.glsl has the same numbers: a test compares them).
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::rock_folds {

// a wave of the beds: its height (m), its two frequencies (x, z: radians a metre), its phase
constexpr float kFold[3][4] = {
    { 10.0f, 0.0112f, 0.0252f, 0.8f },
    { 6.0f, 0.0230f, -0.0090f, 2.3f },
    { 60.0f, 0.0011f, 0.0007f, 0.0f },
};
// How high the bed that lies at 0 stands here, and its slope.
inline float bed(float x, float z) {
    float h = 0.0f;
    for (const auto& f : kFold) h += f[0] * std::sin(f[1] * x + f[2] * z + f[3]);
    return h;
}
inline glm::vec2 slope(float x, float z) {
    glm::vec2 g(0.0f);
    for (const auto& f : kFold) g += f[0] * std::cos(f[1] * x + f[2] * z + f[3]) * glm::vec2(f[1], f[2]);
    return g;
}
// The angle (radians) at which the beds climb to the RIGHT on a face, seen from in front of it. down: the way the face falls (unit,
// in plan), angle: how steep it is.
inline float climb(float x, float z, glm::vec2 down, float angle) {
    const glm::vec2 right(down.y, -down.x), g = slope(x, z);          // (facing it from below, x to the right: rock_cliffs.cpp's pieces' own x)
    // up the face: (-down cos a, sin a). A bed's trace: along ds to the right it rises dt up the face with dt sin a = g . (right ds - down cos a dt)
    return std::atan(glm::dot(g, right) / std::max(std::sin(angle) + glm::dot(g, down) * std::cos(angle), 0.2f));
}

} // namespace vibe::rock_folds
