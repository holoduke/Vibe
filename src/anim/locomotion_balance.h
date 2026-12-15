#pragma once
#include "anim/types.h"
#include <algorithm>
#include <cmath>

namespace vibe::anim {
// Model axes are right, up, back. Distances are in metres, turns in radians.
// A curb has a rise in front but no matching rise behind. A continuous
// gradient has both. Never plan a step onto a wall or across a cliff.
struct GroundProfile {
    float grade = 0.f, step = 0.f;
};
inline GroundProfile ground_profile(float ahead, float behind) {
    if (!std::isfinite(ahead) || !std::isfinite(behind) ||
        std::abs(ahead)>1.25f || std::abs(behind)>1.25f) return {};
    const float grade = std::clamp((ahead-behind)/1.2f,-1.f,1.f);
    const float edge = std::abs(ahead+behind);
    if (edge>.15f && std::abs(ahead)>.48f) return {};
    return {grade, std::clamp(ahead,0.f,.45f)*std::clamp((edge-.04f)/.12f,0.f,1.f)};
}

struct LocomotionBalance {
    glm::vec3 load{}, velocity{}; // knee compression, forward pitch, lateral transfer
    float clearance=0.f, clearance_v=0.f;
    void update(glm::vec2 speed, glm::vec2 wish, glm::vec2 acceleration, GroundProfile ground,
                float support, float weight, float dt) {
        const float pace=glm::length(speed);
        const float moving=std::clamp((pace-.15f)/1.1f,0.f,1.f);
        const glm::vec2 direction=speed/std::max(.3f,pace);
        const float brake=std::clamp(-glm::dot(acceleration,direction)/18.f,0.f,1.f);
        const float drive=std::clamp((speed.y-wish.y)/3.f,0.f,1.f);
        const float down=std::max(-ground.grade,0.f)*moving;
        const float up=std::max(ground.grade,0.f)*moving;
        const float push=std::clamp(glm::length(wish-speed)/4.f,0.f,1.f);
        // Fast clips already contain a high knee drive. Keep their swing arc.
        const float adapt=1.f-std::clamp((pace-2.f)/2.f,0.f,1.f);
        const float load_y=.022f*brake+.012f*push+adapt*(.032f*down+.012f*up);
        const float pitch=.045f*drive+.105f*up-.022f*down;
        const float lateral=support*moving*(.012f+.026f*push);
        spring_to(load,velocity,weight*glm::vec3(load_y,pitch,lateral),.065f,dt);
        const float lift=std::min(.09f,.35f*ground.step+.035f*up);
        spring_to(clearance,clearance_v,weight*moving*adapt*lift,.05f,dt);
    }
};
}
