#pragma once
#include <glm/glm.hpp>
#include <cmath>

namespace vibe::game {
// Continue an existing contact down a continuous incline. The steep face
// still cannot grant a jump or restore ground traction. Reject cliffs and
// steps whose change in height disagrees with the sampled tangent.
template<class Height>
bool follows_slope(glm::vec3 previous, glm::vec3 current, float half, float floor,
                   glm::vec3 normal, float vy, Height height) {
    const float gap = current.y - half - floor;
    if (gap < 0.f || gap > .18f || normal.y < .37f || normal.y > .85f ||
        vy > .5f || vy < -1.f) return false;
    const auto delta = current - previous;
    const float expected = (normal.x*delta.x + normal.z*delta.z) / normal.y;
    if (expected < 0.f || std::abs(previous.y-half-floor-expected) > .045f) return false;
    return std::abs(previous.y-half-height(previous.x,previous.z)) < .015f;
}
} // namespace vibe::game
