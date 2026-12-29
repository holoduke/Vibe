// buried.h - WHAT LIES WHOLLY UNDER THE GROUND (2026-12-29, the owner: "It's really important that we don't have hidden objects
// under terrain. That's wasted cpu gpu"). A triangle is buried when its corners and its middle are all deeper than `margin`
// under the ground above them. VIBE_LOG_BURIED=1 counts them in everything that stands still, place by place (buried.cpp).
#pragma once
#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace vibe::game { struct LevelMesh; }
namespace vibe::buried {

// What is left out must be this far under the CPU's ground: the drawn one is not the same to the centimetre.
inline constexpr float kMargin = 0.10f;

struct Count { size_t tris = 0, under = 0, deep = 0; };      // all, deeper than 5 cm, deeper than 1.5 m

// `depth(p)`: how far p is under the ground there (m, < 0: over it)
template <class D>
float least_depth(const D& depth, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
    float d = glm::min(depth(a), glm::min(depth(b), depth(c)));
    if (d <= 0.0f) return d;
    return glm::min(d, depth((a + b + c) / 3.0f));
}

// Is a body whose surface has these points (in its own axes) wholly under the ground? Asked point by point, the highest first:
// what shows is known after one or two.
template <class D>
bool wholly(const D& depth, const std::vector<glm::vec3>& points, const glm::mat4& X) {
    for (const glm::vec3& p : points)
        if (depth(glm::vec3(X * glm::vec4(p, 1.0f))) < kMargin) return false;
    return !points.empty();
}

bool on();                                                     // VIBE_LOG_BURIED
void part(const char* what, const game::LevelMesh& m, const glm::mat4& X);      // one mesh as it stands in the world (X: from its own coordinates)
void rocks();                                                  // the big rocks and cliff pieces now in the world
void water(float level);                                       // the sea's height, asked for by the ground's formula
void report();
}  // namespace vibe::buried
