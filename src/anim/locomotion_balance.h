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

// A raised tread must be wide enough for a sole. Reject a continuous
// ramp (the midpoint follows the chord), a single spike and a wall.
inline float tread_clearance(float rise, float middle, float beside) {
    if (!(rise>.055f && rise<=.45f && std::abs(rise-beside)<.055f &&
          middle>=-.04f && middle<=rise+.04f)) return 0.f;
    const float edge=std::clamp((std::abs(middle-.5f*rise)-.018f)/.055f,0.f,1.f);
    return edge*std::min(.085f,.38f*rise);
}

struct LocomotionBalance {
    float squeeze=0.f, squeeze_v=0.f, settle=0.f, settle_v=0.f;
    void pedestrian(float side,float yield,float dt) {
        spring_to(squeeze,squeeze_v,std::clamp(side,-1.f,1.f),.065f,dt);
        spring_to(settle,settle_v,std::clamp(yield,0.f,1.f),.095f,dt);
    }
    float turn=0.f, turn_v=0.f, previous_pace=0.f, impact=0.f, cooldown=0.f;
    glm::vec3 load{}, velocity{}; // knee compression, forward pitch, lateral transfer
    float clearance=0.f, clearance_v=0.f;
    void update(glm::vec2 speed, glm::vec2 wish, glm::vec2 acceleration, GroundProfile ground,
                float support, float weight, float dt, float bank=0.f) {
        const float pace=glm::length(speed);
        const float moving=std::clamp((pace-.15f)/1.1f,0.f,1.f);
        const glm::vec2 direction=speed/std::max(.3f,pace);
        const float brake=std::clamp(-glm::dot(acceleration,direction)/18.f,0.f,1.f);
        const float drive=std::clamp((speed.y-wish.y)/3.f,0.f,1.f);
        // Intent changes before velocity does. Load the legs on release
        // and let the chest lead a cut by up to four degrees.
        const float stop=std::clamp((pace-glm::dot(direction,wish))/3.f,0.f,1.f)*moving;
        const float cross=direction.y*wish.x-direction.x*wish.y;
        spring_to(turn,turn_v,weight*moving*.07f*cross/std::max(2.f,glm::length(wish)),.055f,dt);

        // A sudden loss of forward speed with continued input suggests a
        // blocked stride. One pulse per impact, never on a voluntary stop.
        cooldown=std::max(0.f,cooldown-dt);
        impact*=std::exp(-12.f*dt);
        const float loss=previous_pace-pace;
        if (dt>0.f && cooldown==0.f && previous_pace>2.5f && loss>std::max(1.2f,25.f*dt)
            && wish.y<-.7f*previous_pace && acceleration.y>0.f && weight>.5f) {
            impact=std::clamp(loss/5.f,0.f,1.f);
            cooldown=.32f;
        }
        previous_pace=pace;
        const float down=std::max(-ground.grade,0.f)*moving;
        const float up=std::max(ground.grade,0.f)*moving;
        const float push=std::clamp(glm::length(wish-speed)/4.f,0.f,1.f);
        // Fast clips already contain a high knee drive. Keep their swing arc.
        const float adapt=1.f-std::clamp((pace-2.f)/2.f,0.f,1.f);
        const float load_y=.022f*std::max(brake,.65f*stop)+.030f*impact+.012f*push+adapt*(.032f*down+.012f*up);
        const float pitch=.045f*drive+.09f*impact+.105f*up-.022f*down;
        const float lateral=support*moving*(.012f+.026f*push)-.18f*bank*moving;
        spring_to(load,velocity,weight*glm::vec3(load_y,pitch,lateral),.065f,dt);
        const float lift=std::min(.09f,.35f*ground.step+.035f*up);
        spring_to(clearance,clearance_v,weight*moving*adapt*lift,.05f,dt);
    }
};
}
