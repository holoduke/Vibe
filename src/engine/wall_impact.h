#pragma once
#include "engine/bullet_mark.h"

namespace vibe::bullet_mark {

// A static face can already intersect the initial cylinder. Resolve that
// short segment with the same nearest-hit tests used by the straight beam.
inline bool blocks_launch(bool hit, bool dynamic, glm::vec3 normal) {
    return hit && !dynamic && std::abs(normal.y) < .8f;
}

// Frame::z is normal cross X. Keep this in step with bm_local in bullet_mark.glsl.
inline glm::vec3 wall_normal(const Frame& mark) {
    return glm::normalize(glm::cross(mark.x,mark.z));
}

// A building's cladding can stand proud of its collision box. Preserve the
// impact at the collision plane and follow the shot back towards the shooter
// so the centre lands on the same ray at the visible face. Only the projection
// axis changes direction. X and Z still measure the footprint in the surface.
inline void project_wall(Frame& mark, glm::vec3 incoming) {
    if (mark.surface != Stone) return;
    const auto normal = glm::normalize(mark.y);
    if (std::abs(normal.y) >= .48f) return;
    const auto x = glm::normalize(mark.x);
    const float incidence = -glm::dot(incoming,normal);
    if (incidence < .15f) return;
    const float slope = glm::dot(incoming,x) / incidence;
    const auto axis = normal - slope*x;
    // Limit both the depth into the building and the lateral sweep at grazing angles.
    const float front = std::min(.25f,.46f/std::max(.01f,std::abs(slope)));
    const float back = std::min(.095f,front);
    mark.pos += axis*(.5f*(front-back));
    mark.y = axis*(.5f*(front+back));
}

} // namespace vibe::bullet_mark
