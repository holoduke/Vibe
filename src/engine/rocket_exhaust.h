#pragma once
#include "engine/smoke_volume.h"

namespace vibe::rocket_exhaust {

// Model the impinging exhaust after the flame deflector has turned it
// into a radial wall jet. The grid transports momentum, heat and density
// together, with the apron as a no-through-flow boundary.
inline bool feed(smokevol::Inputs& sv, glm::vec3 pad, glm::vec3 wind,
                 float thrust, float altitude, float time, float coast) {
    if (!sv.volume || sv.on || (thrust<=0 && (coast<0 || coast>12))) return false;
    const glm::vec3 drift=glm::vec3(wind.x,0,wind.z)/std::max(1.f,glm::length(wind)/9.f);
    sv.on=true;
    sv.car=pad;
    sv.focus=pad+glm::vec3(0,1.3f,0);
    sv.focus_outer=pad+drift*.75f;
    sv.focus_field=pad+drift*3.f;
    sv.floor_y=sv.floor_d=pad.y;
    sv.floor_n={0,1,0};
    sv.boxes.clear();
    sv.src.clear();
    const float power=glm::clamp(thrust,0.f,1.f)/(1.f+std::max(altitude,0.f)*.012f);
    if (power>.001f) {
        for (int i=0;i<8;++i) {
            const float a=glm::radians(22.5f+45.f*i);
            const glm::vec3 radial(std::cos(a),0,std::sin(a));
            const float pulse=1.f+.12f*std::sin(3.4f*time+3*a);
            smokevol::Source q;
            q.kind=smokevol::KEngine;
            q.radius=.62f;
            q.centre=q.patch=pad+radial*3.1f+glm::vec3(0,.64f,0);
            q.throw_vel=(radial*13.f+glm::vec3(0,1.8f,0))*std::sqrt(power)*pulse;
            q.smoke=2.65f*power*pulse;
            q.soot=.035f;
            q.heat=1.6f*power;
            sv.src.push_back(q);
        }
    }
    sv.wheels=int(sv.src.size());
    return true;
}

// A rising parcel entrains the ambient air. Integrate linear drag
// analytically so variable frame times leave the trail continuous.
inline glm::vec3 transport(glm::vec3 p, glm::vec3 velocity, glm::vec3 wind, float age, float height) {
    const float air=1.f-glm::smoothstep(6000.f,45000.f,height);
    const float drag=.28f+.47f*air;
    const float impulse=(1.f-std::exp(-drag*age))/drag;
    const float rise=air*1.1f*(1.f-std::exp(-age*.32f))*(1.f-std::exp(-age*.055f))*18.f;
    return p+velocity*impulse+wind*(air*(age-impulse))+glm::vec3(0,rise,0);
}
} // namespace vibe::rocket_exhaust
