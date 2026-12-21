#pragma once
#include "engine/bruna_activity.h"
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
    const float pulse=activity::brunaBurst(seconds).pulse;
    emit(vent+glm::vec3(0,3.8f,0),14.f,fade*(.71f+.29f*pulse));
    for (float s:{28.f,54.f}) {
        const auto d=s*flow::lavaAxis+flow::lavaCentre(s)*flow::lavaAcross;
        emit(glm::vec3(vent.x+d.x,flow::lavaSurface(s)+1.55f,vent.z+d.y),
             5.5f,fade*(s<40.f ? .49f : .31f));
    }
}
} // namespace vibe::volcano
