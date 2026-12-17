#pragma once

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::aircraft {

// The hinge centres in make_trainer.py, in aircraft space (+Z aft).
struct TrainerTail {
    static constexpr float rudder_z = 4.34f;
    static constexpr float elevator_z = 3.96f;
    static constexpr float elevator_y = .204f;
    glm::vec2 angles{0.f}, previous{0.f};   // rudder, elevator

    void step(float dt, float yaw, float pitch) {
        previous = angles;
        const glm::vec2 target = glm::clamp(glm::vec2(yaw, pitch), -1.f, 1.f)
                               * glm::radians(glm::vec2(26.f, -23.f));
        angles += (target - angles) * (1.f - std::exp(-std::max(dt, 0.f) * 14.f));
    }

    static glm::mat4 pose(glm::vec2 a, bool rudder) {
        const glm::vec3 pin = rudder ? glm::vec3(0,0,rudder_z) : glm::vec3(0,elevator_y,elevator_z);
        const auto axis = rudder ? glm::vec3(0,1,0) : glm::vec3(1,0,0);
        const auto joint = glm::translate(glm::mat4(1), pin);
        return glm::translate(glm::rotate(joint, rudder ? a.x : a.y, axis), -pin);
    }
};

} // namespace vibe::aircraft
