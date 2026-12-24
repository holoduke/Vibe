#pragma once

#include "anim/types.h"
#include <algorithm>
#include <cmath>

namespace vibe::anim {

// Controller velocities are in model metres per second. +X is right and
// +Z is back. A signed speed change distinguishes braking from accelerating
// backwards even if the body is turning to face its new direction.
struct PlayerMotion {
    float pace=-1.f;
    float tuck=0.f, tuck_v=0.f;
    glm::vec3 load{}, load_v{}; // lateral acceleration, push-off, braking

    void update(float speed, glm::vec2 acceleration, float standing, bool sprint,
                bool ready, float dt, float run_tuck=0.f) {
        if (dt<=0.f) return;
        // A little speed variation around 6 m/s should not keep starting
        // and undoing the sprint pose. Release quickly to free the hands.
        const float target=sprint && ready ? standing*glm::smoothstep(4.35f,6.65f,speed) :
            ready ? standing*run_tuck*glm::smoothstep(2.9f,3.8f,speed) : 0.f;      // (run_tuck: at a run the gun comes across the chest by this share)
        spring_to(tuck,tuck_v,target,target>tuck ? .105f : ready ? .080f : .042f,dt);
        if (tuck<0.f || tuck>1.f) {
            tuck=std::clamp(tuck,0.f,1.f);
            tuck_v=0.f;
        }

        // Ease the change in speed over the push or catch step. Integrate
        // the velocity difference, including a stop within a single frame.
        if (pace<0.f) pace=speed;
        const float old=pace;
        pace+=(speed-pace)*(1.f-std::exp(-dt/.078f));
        const float rate=std::clamp((pace-old)/(dt*23.f),-1.f,1.f);
        const float side=std::clamp(acceleration.x/30.f,-1.f,1.f);
        const glm::vec3 impulse(side,std::max(rate,0.f),std::max(-rate,0.f));
        spring_to(load,load_v,standing*impulse,.047f,dt);
    }
};

}  // namespace vibe::anim
