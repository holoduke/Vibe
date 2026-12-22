// Winter accumulation is separate. This only filters the summer snow
// supplied by snow_summer, using the same drainage texels on rocks and ground.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::volcano {
using glm::smoothstep;
#define BRUNA_SNOW_FN inline
#else
layout(set=0,binding=82) uniform sampler2D u_bruna_crust;
#define BRUNA_SNOW_FN
#endif

BRUNA_SNOW_FN float brunaRetention(float summer, float up, float south, float vent,
                                    float road, float drainage, float shelter) {
    // Shaded gullies keep old drifts. Exposed ridges, active lava, the pass
    // and the apron of the car park should all remain visible.
    float hollow = drainage + .34f*(shelter-.5f) - .21f*south;
    return summer * smoothstep(.32f,.63f,hollow) * smoothstep(.52f,.86f,up)
         * smoothstep(119.f,166.f,vent) * smoothstep(7.f,13.f,road);
}
#undef BRUNA_SNOW_FN
#ifdef __cplusplus
}
#else
vec3 brunaIce(float dirt) {
    return mix(vec3(.655,.678,.712),vec3(.270,.240,.205),smoothstep(.34,.92,dirt));
}
#endif
