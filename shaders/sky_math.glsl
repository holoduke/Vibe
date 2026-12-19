// Shared by the sky passes and their numerical tests.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::sky_math {
using glm::vec2;
using glm::sqrt;
using glm::smoothstep;
using glm::max;
#define SKY_FN inline
#else
#define SKY_FN
#endif

// Coordinates in metres relative to sea level. Factor the difference
// of squared radii and use the product of the roots for the near hit.
SKY_FN vec2 cloud_shell(float radius, float eye, float vertical, float layer) {
    float b = (radius + eye) * vertical;
    float c = (eye - layer) * (2.0f * radius + eye + layer);
    float h = b * b - c;
    if (h < 0.f) return vec2(-1.f);
    h = sqrt(h);
    float q = -b - (b < 0.f ? -h : h);
    if (q == 0.f) return vec2(0.f);
    return b < 0.f ? vec2(c / q, q) : vec2(q, c / q);
}

// At low altitude most extinction is in the first few kilometres of
// an upward ray. Looking down from high up puts it at the far end.
SKY_FN float sky_slice(float u, float bend) {
    return u + bend * u * (u - 1.f);
}

// The illuminated fraction fades across the apparent width of the sun.
// Both radii are in kilometres in the atmospheric tables.
SKY_FN float sky_sun_visibility(float r, float ground, float mu) {
    float horizon = -sqrt(max((r - ground) * (r + ground), 0.f)) / r;
    return smoothstep(-0.00465f, 0.00465f, mu - horizon);
}

#undef SKY_FN
#ifdef __cplusplus
} // namespace vibe::sky_math
#endif
