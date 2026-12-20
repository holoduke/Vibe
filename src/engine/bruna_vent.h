#pragma once
#include "engine/volcano.h"
#include "../../shaders/lava_flow.glsl"

namespace vibe::volcano {
inline bool touches_lava(float px,float pz,float margin) {
    const glm::vec2 d(px-x+56.f,pz-z+28.f);
    if (glm::dot(d,d)>(102.f+margin)*(102.f+margin)) return false;
    return flow::lavaEdge(d,flow::lavaCoord(d))<=margin;
}

inline const glm::vec3 vent{x-56.f,flow::lavaLevel,z-28.f};

// Only the hottest areas heat the air and light nearby objects. Use
// the same sources for both effects and fade them out beyond the crater.
template<class Emit>
inline void hot_sources(glm::vec3 eye,float seconds,Emit emit) {
    const auto offset=eye-vent;
    if (glm::dot(offset,offset)>=270.f*270.f || textures().empty()) return;
    const float fade=1.f-glm::smoothstep(120.f,270.f,glm::length(offset));
    const float pulse=flow::lavaSurge(flow::lavaPhase(seconds));
    emit(vent+glm::vec3(0,3.8f,0),14.f,fade*(.71f+.29f*pulse));
    for (float s:{28.f,54.f}) {
        const auto d=s*flow::lavaAxis+flow::lavaCentre(s)*flow::lavaAcross;
        emit(glm::vec3(vent.x+d.x,flow::lavaSurface(s)+1.55f,vent.z+d.y),
             5.5f,fade*(s<40.f ? .49f : .31f));
    }
}

struct Spatter {
    glm::vec3 position,velocity;
    float age,flight,radius;
};
// Ballistic fragments in metres relative to the lake surface. Seed from
// the eruption and birth time so launch points stay fixed during flight.
inline Spatter spatter(float seconds,int index) {
    const float i=float(index), cycle=std::floor(seconds*.1f);
    const float delay=.19f+.031f*i;
    const float age=flow::lavaPhase(seconds)-delay;
    const float theta=2.4f*i+cycle*1.73f;
    const float speed=10.f+19.f*glm::fract(i*.618034f+cycle*.231f);
    const float lateral=1.6f+4.9f*glm::fract(i*.41421f+cycle*.173f);
    const glm::vec3 dir(std::sin(theta),0.f,std::cos(theta));
    const float birth=cycle*10.f+delay;
    const glm::vec3 source(-1.9f*std::sin(.47f*birth),0.f,-1.5f*std::sin(.62f*birth));
    const glm::vec3 initial=dir*lateral+glm::vec3(0,speed,0);
    const glm::vec3 gravity(0,-9.81f,0);
    const float size=glm::fract(i*.732f+cycle*.418f);
    return {source+dir*1.25f+(initial+.5f*gravity*age)*age,initial+gravity*age,
            age,2.f*speed/9.81f,.036f+.109f*size*size};
}
} // namespace vibe::volcano
