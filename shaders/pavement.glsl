// Home coordinates in metres. The same relief feeds the terrain pass,
// the car's ground grid and the circuit's finer tyre and body contacts.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::pavement {
using glm::vec2;
using glm::dot;
using glm::smoothstep;
using std::abs;
using std::sin;
#define PAVE_FN inline
#else
#define PAVE_FN
#endif

// Superpose different directions and wavelengths (8 to 37 m). Long
// swells move both axles, shorter ones work the springs independently.
// No station, random state or tile origin to change at a seam or lap.
PAVE_FN float pavementWaves(vec2 p) {
    return .0110f*sin(dot(p,vec2( .137f, .103f)) + 1.38f)
         + .0080f*sin(dot(p,vec2(-.167f, .221f)) - 2.71f)
         + .0065f*sin(dot(p,vec2( .377f, .187f)) + 0.53f)
         + .0045f*sin(dot(p,vec2( .103f,-.602f)) + 2.16f)
         + .0025f*sin(dot(p,vec2( .711f,-.324f)) - 1.67f);
}

PAVE_FN float roadRelief(vec2 p,float distanceFromLine,float width) {
    // Dirt roads, the hill cut and the dirt circuit have their own beds.
    if (distanceFromLine>=5.5f || abs(width-.47f)<.006f ||
        abs(width-.33f)<.006f || abs(width-.92f)<.006f) return 0.f;
    // Northbank's .98 width class has longer, lower undulations. Fade
    // them out before its separate concrete strips start at 5.2 metres.
    bool circuit=abs(width-.98f)<.006f;
    float edge=circuit ? 5.3f : 5.5f;
    float gain=1.f-smoothstep(3.f,edge,distanceFromLine);
    return gain*(circuit ? .68f : 1.f)*pavementWaves(p*(circuit ? .68f : 1.f));
}

PAVE_FN float passRelief(vec2 p,float road) {
    if (road>=4.65f) return 0.f;
    // At the foot of the pass the coast road already carries its own
    // profile. Preserve its surveyed junction and the level lookout apron.
    vec2 foot=p-vec2(-1481.f,1476.609f);
    float climb=smoothstep(35.f*35.f,75.f*75.f,dot(foot,foot));
    vec2 d=p-vec2(-2520.f,3195.f);
    float apron=smoothstep(30.f*30.f,49.f*49.f,dot(d,d));
    return .65f*climb*apron*(1.f-smoothstep(2.6f,4.65f,road))*pavementWaves(p);
}

#undef PAVE_FN
#ifdef __cplusplus
} // namespace vibe::pavement
#endif
