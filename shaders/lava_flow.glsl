// Cross-section of the channel cut by Bruna.cs. Tests read the same
// functions against the baked land. Coordinates are metres from the vent.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::volcano::flow {
using glm::vec2;
using glm::length;
using glm::clamp;
using glm::smoothstep;
using glm::sin;
using glm::min;
using glm::max;
using glm::fract;
#define LAVA_FN inline
#else
#define LAVA_FN
#endif

const float lavaLevel = 897.25f;
const vec2 lavaAxis = vec2(.89442719f,.44721360f);
const vec2 lavaAcross = vec2(-.44721360f,.89442719f);
LAVA_FN float lavaCentre(float u) {
    return 3.6f*sin(.12f*(u-8.f))+1.45f*sin(.231f*(u+4.f))+.04f*u;
}
LAVA_FN float lavaWidth(float u) {
    return 4.4f+.9f*sin(.17f*u)+.6f*sin(.39f*u)+4.8f*smoothstep(66.f,84.f,u);
}
LAVA_FN float lavaSurface(float u) {
    float run=max(0.f,u-17.f);
    return lavaLevel-.046f*run*run/(run+8.f)-.8f*smoothstep(28.f,42.f,u);
}
LAVA_FN vec2 lavaCoord(vec2 d) {
    float s=dot(d,lavaAxis);
    return vec2(s,dot(d,lavaAcross)-lavaCentre(clamp(s,0.f,88.f)));
}
LAVA_FN float lavaEdge(vec2 d,vec2 flow) {
    float pool=length(d)-19.f-1.6f*sin(.27f*d.x+.092f*d.y)-1.2f*sin(.325f*d.y-.12f*d.x);
    float u=clamp(flow.x,0.f,88.f);
    float stream=length(vec2(flow.x-u,flow.y))-lavaWidth(u);
    return min(pool,stream);
}
// Shared clock for the pressure surge, spatter and light in the vapour.
LAVA_FN float lavaPhase(float seconds) { return 10.f*fract(seconds*.1f); }
LAVA_FN float lavaSurge(float phase) {
    return smoothstep(.05f,.64f,phase)*(1.f-smoothstep(1.05f,2.95f,phase));
}
#undef LAVA_FN
#ifdef __cplusplus
} // namespace vibe::volcano::flow
#endif
