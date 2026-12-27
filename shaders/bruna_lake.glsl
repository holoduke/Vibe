// The survey, swimming, map and surface shader share one basin in home metres.
// The ellipse ends in dry ground. The surveyed bed defines the actual shore.
#ifndef BRUNA_LAKE_GLSL
#define BRUNA_LAKE_GLSL
#ifdef __cplusplus
#include <glm/glm.hpp>
namespace vibe::volcano::lake {
using glm::vec2;
using glm::dot;
#define LAKE_FN inline
bool there();      // (volcano.cpp: the volcano is the level's - without its survey no mountain stands here and no lake lies on it)
#else
#define LAKE_FN
#ifndef BRUNA_LAKE_THERE
#define BRUNA_LAKE_THERE (scene.globe_info.x > -.5f)      // (home without the level's volcano: no lake)
#endif
#endif
const vec2 brunaLakeCentre = vec2(-2560.f, 4860.f);
const float brunaLakeRise = 278.1f;
LAKE_FN vec2 brunaLakeAxes(vec2 d) {
    return vec2(.8f*d.x-.6f*d.y, .6f*d.x+.8f*d.y) / vec2(280.f,220.f);
}
LAKE_FN bool brunaLakeZone(vec2 p) {
    vec2 d = p - brunaLakeCentre;
    if (dot(d,d) > 360.f*360.f) return false;
#ifdef __cplusplus
    if (!there()) return false;
#else
    if (!BRUNA_LAKE_THERE) return false;
#endif
    vec2 q = brunaLakeAxes(d);
    return dot(q,q) < 1.26f*1.26f;
}
#undef LAKE_FN
#ifdef __cplusplus
} // namespace vibe::volcano::lake
#endif
#endif
