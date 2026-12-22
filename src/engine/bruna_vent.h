#pragma once
#include "engine/bruna_activity.h"
#include "../../shaders/lava_flow.glsl"
#include "../../shaders/lava_stream_flow.glsl"
#include <algorithm>

namespace vibe::volcano {
inline bool touches_lava(float px,float pz,float margin) {
    const glm::vec2 d(px-x+56.f,pz-z+28.f);
    if (glm::dot(d,d)>(102.f+margin)*(102.f+margin)) return streams::lavaStream(d).edge<=margin;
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

// The open stretches of the flank streams near the eye, a point every `step` metres: emit(point on the liquid, half width,
// m down the stream, 0..1 how near). The lamps, the hot air, the glow in the haze and the fumes stand on them.
template<class Emit>
inline void stream_points(glm::vec3 eye,float reach,int stride,Emit emit) {
    if (textures().empty()) return;
    const glm::vec2 e(eye.x-vent.x,eye.z-vent.z);
    for (int k=0;k<streams::kStreams;++k) {
        const auto& b=streams::kStreamBound[k];
        if (glm::distance(e,glm::vec2(b))>b.z+reach) continue;
        for (int i=1;i+1<streams::kStreamNodes;i+=stride) {
            const auto& n=streams::kStreamPath[k*streams::kStreamNodes+i];
            if (n.w<=0.f) continue;
            const glm::vec3 p(vent.x+n.x,n.z,vent.z+n.y);
            const float d=glm::distance(p,eye);
            if (d<reach) emit(p,n.w,float(i)*streams::kStreamStep,1.f-glm::smoothstep(.5f*reach,reach,d));
        }
    }
}
} // namespace vibe::volcano
