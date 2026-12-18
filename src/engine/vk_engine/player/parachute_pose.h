#pragma once

#include "engine/net/net_anim.h"
#include "game/parachute.h"

namespace vibe::parachute_pose {

inline glm::mat4 body(const game::parachute::Flight& wing, glm::vec3 eye, float eye_height) {
    const auto rig = wing.harness(eye);
    const auto base = rig.origin - rig.up * (eye_height - .29f);
    return net::player_body_frame(glm::mat4(glm::vec4(rig.right,0),glm::vec4(rig.up,0),
                                             glm::vec4(-rig.forward,0),glm::vec4(base,1)));
}

inline void grip(anim::CharacterAnimationInput& in, const glm::mat4& model,
                 const game::parachute::Flight& wing, glm::vec3 eye) {
    const auto body_inv = glm::inverse(model);
    const auto rig = wing.harness(eye);
    in.hold_hands = 3;
    in.hold_halflife = .06f;
    for (int h = 0; h < 2; ++h) {
        const auto target = rig.grip(h,h ? wing.right : wing.left,wing.front);
        in.hold_grip[h] = glm::vec3(body_inv * glm::vec4(target, 1.f));
        in.hold_curl[h] = .94f;
    }
}

} // namespace vibe::parachute_pose
