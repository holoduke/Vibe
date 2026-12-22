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
inline
#endif
float harborWaveScale(vec2 p) {
    vec2 d=abs(p-vec2(2315.f,4460.f));
    if (d.x>=105.f || d.y>=93.f) return 1.f;
    float inside=smoothstep(2210.f,2240.f,p.x)*(1.f-smoothstep(80.f,93.f,d.y))
                 *(1.f-smoothstep(2392.f,2420.f,p.x));
    float channel=(1.f-smoothstep(13.f,36.f,d.y))*smoothstep(2280.f,2400.f,p.x);
    return 1.f-.88f*inside*(1.f-channel);
}
#ifdef __cplusplus
} // namespace vibe::harbor
#endif
#endif
