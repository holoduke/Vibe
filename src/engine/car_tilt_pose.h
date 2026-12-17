#pragma once
#include "engine/car_tilt.h"
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace vibe::car_tilt {

// Carry the last elastic pose into the simpler road-relative tilt model.
// Preserve wrecks at their actual rest height, including roof compression.
struct Handoff {
    glm::mat4 local{1};
    float remaining=0;
    bool resting=false;
    static constexpr float duration=.22f;

    State capture(const glm::mat4& road,const glm::mat4& body,glm::vec3 omega) {
        const auto inv=glm::transpose(glm::mat3(road));
        local=glm::mat4(inv*glm::mat3(body));
        local[3]=glm::vec4(inv*glm::vec3(body[3]-road[3]),1);
        State s;
        s.pitch=std::asin(std::clamp(-local[2].y,-1.f,1.f));
        s.roll=std::atan2(-local[1].x,local[0].x);
        // Only called on separation, after the fast rotation has stopped.
        resting=local[1].y<.22f && std::abs(s.roll)>1.30f;
        s.lying=resting;
        if (!resting) {
            const auto rates=inv*omega;
            s.wp=rates.x;
            s.wr=rates.z/std::max(.5f,std::cos(s.pitch));
        }
        remaining=duration;
        return s;
    }

    void advance(float dt) {
        if (!resting) remaining=std::max(0.f,remaining-dt);
    }

    glm::mat4 draw(const glm::mat4& tilt) const {
        if (remaining<=0) return tilt;
        if (resting || remaining>=duration) return local;
        const float t=glm::smoothstep(0.f,duration,remaining);
        auto pose=glm::mat4_cast(glm::slerp(glm::quat_cast(tilt),glm::quat_cast(local),t));
        pose[3]=glm::mix(tilt[3],local[3],t);
        return pose;
    }
};
}
