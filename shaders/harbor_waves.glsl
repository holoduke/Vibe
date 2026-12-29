// Wave transmission into Port Shoreside. The rubble arms run from x=2240
// to 2397 at z=4373 and 4547. The opening faces east at z=4440..4480.
// Keep the tide, the mean water level and local wakes independent of shelter.
#ifndef HARBOR_WAVES_GLSL
#define HARBOR_WAVES_GLSL
#ifdef __cplusplus
#include <glm/glm.hpp>
namespace vibe::harbor {
using glm::vec2;
using glm::abs;
using glm::smoothstep;
using glm::dot;
using glm::sin;
#define HW_FN inline
#else
#define HW_FN
#endif
// THE STATION RIVER'S MOUTH (2026-12-29): the river's water stands a hair over the sea's and dives under it across a line some 90 m
// inside its end - at low tide at the end itself (home.streams `station_river`, (1560, -3130) along (0.970, -0.243)). Its water is
// level, the sea's had its waves: they stopped on that line, a ruled edge across the bay. The bay lies calm there (its ripples stay,
// as in the harbour) and its waves come back over 160 m; the edge of the calm wanders.
HW_FN float riverMouthWaveScale(vec2 p) {
    vec2 e=p-vec2(1560.f,-3130.f);
    float al=dot(e,vec2(.970f,-.243f)), ac=abs(dot(e,vec2(.243f,.970f)));
    if (al>=150.f || al<=-320.f || ac>=215.f) return 1.f;
    al+=12.f*sin(ac*.045f+1.3f)+6.f*sin(ac*.11f+al*.03f);
    return 1.f-.96f*smoothstep(-300.f,-220.f,al)*(1.f-smoothstep(-30.f,130.f,al))*(1.f-smoothstep(110.f,215.f,ac));
}
HW_FN float harborWaveScale(vec2 p) {
    if (p.y<0.f) return riverMouthWaveScale(p);
    vec2 d=abs(p-vec2(2315.f,4460.f));
    if (d.x>=105.f || d.y>=93.f) return 1.f;
    float inside=smoothstep(2210.f,2240.f,p.x)*(1.f-smoothstep(80.f,93.f,d.y))
                 *(1.f-smoothstep(2392.f,2420.f,p.x));
    float channel=(1.f-smoothstep(13.f,36.f,d.y))*smoothstep(2280.f,2400.f,p.x);
    return 1.f-.88f*inside*(1.f-channel);
}
#undef HW_FN
#ifdef __cplusplus
} // namespace vibe::harbor
#endif
#endif
