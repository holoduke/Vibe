// One footprint for the plant dispatch, the turf underneath and the distant ground.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::shoreside_meadow {
using glm::vec2;
using glm::abs;
using glm::dot;
using glm::length;
using glm::fract;
using glm::mix;
using glm::max;
using glm::floor;
using glm::smoothstep;
#define COAST_FN inline
#else
#define COAST_FN
#endif

// Local metres along the ridge from the lookout to the residential gate.
COAST_FN vec2 coast_local(vec2 xz) {
    vec2 d = xz - vec2(1646.46f, 1742.22f);
    return vec2(0.968246f*d.x - 0.25f*d.y, 0.25f*d.x + 0.968246f*d.y);
}

COAST_FN bool coast_near(vec2 p, float reach) {
    return abs(p.x) < 225.0f + reach && abs(p.y - 415.0f) < 570.0f + reach;
}


// World-locked value noise. Offset grids keep the smaller stands off the axes of the large ones.
COAST_FN float coast_seed(vec2 i) {
    vec2 v = fract(i * vec2(0.1031f, 0.11369f));
    v += dot(v, vec2(v.y,v.x) + 33.33f);
    return fract((v.x + v.y) * v.x);
}
COAST_FN float coast_noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f*f*(3.0f - 2.0f*f);
    return mix(mix(coast_seed(i), coast_seed(i+vec2(1,0)), f.x),
               mix(coast_seed(i+vec2(0,1)), coast_seed(i+vec2(1,1)), f.x), f.y);
}

COAST_FN float coast_meadow(vec2 xz) {
    vec2 p = coast_local(xz);
    if (!coast_near(p, 0.0f)) return 0.0f;
    vec2 q = vec2(0.8f*p.x + 0.6f*p.y, 0.8f*p.y - 0.6f*p.x);
    float broad = coast_noise(p / vec2(87,121) + vec2(18,31));
    float mid = coast_noise(q / vec2(36,53) + vec2(12,65));
    float detail = coast_noise(xz * 0.078f);
    float edge = smoothstep(106.0f,193.0f,abs(p.x + 62.0f*(mid-0.5f)))
               + smoothstep(461.0f,570.0f,abs(p.y-415.0f));
    float stand = max(broad, 0.95f - smoothstep(0.25f,1.0f,length(q/vec2(63,92))));
    return smoothstep(0.38f,0.56f,0.62f*stand + 0.26f*mid + 0.12f*detail - edge);
}
#ifdef __cplusplus
}
#endif
#undef COAST_FN
