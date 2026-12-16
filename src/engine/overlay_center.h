#pragma once
#include <glm/glm.hpp>

namespace vibe::render {
// Eye-relative artwork. Preserve the view depth while easing towards the HUD centre.
inline glm::vec3 overlay_shift(glm::mat3 camera, glm::vec3 anchor, float amount) {
    const glm::vec3 local = glm::transpose(camera) * anchor;
    return camera * glm::vec3(local.x, local.y, 0) * glm::smoothstep(0.f, 1.f, amount);
}
}
