// Shared by the sky passes and their numerical tests.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::sky_math {
using glm::vec2;
using glm::sqrt;
using glm::smoothstep;
using glm::max;
using glm::min;
using glm::atan;
using glm::length;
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

// The azimuthal chart used by globe::home_az. 'radial' is the horizontal
// part of the unit direction in the planet frame.
SKY_FN vec2 cloud_home(vec2 radial, float up, float radius) {
    float s = length(radial);
    return radial * (radius * atan(s, up) / max(s, 1.e-8f));
}

// Only the part of the view ray inside the air can obscure a cloud.
// The upper atmosphere approaches one scale height on a vertical ray.
SKY_FN float cloud_air_path(float distance_m, float above_top, float incidence) {
    float column = 8000.f / max(incidence, .04f);
    float w = smoothstep(0.f, 18000.f, above_top);
    return distance_m * (1.f-w) + min(distance_m, column) * w;
}

// One shape tile holds several towers. Blend to their mean coverage
// while a tower is still a few cloud texels wide, before isolated bright
// samples start drawing the regular spacing of the atlas from orbit.
SKY_FN float cloud_unresolved(float footprint, float incidence, float cell) {
    float ratio = footprint / (cell * sqrt(max(.04f, incidence)));
    return smoothstep(.04f, .21f, ratio);
}

// The home chart stretches to a whole circle at the opposite point.
// Take weather fronts there from a chart centred on that point. The
// two charts measure complementary arcs along the same great circle.
SKY_FN float cloud_far_weight(float arc) {
    return smoothstep(1.6f,2.25f,arc);
}
SKY_FN vec2 cloud_far_chart(vec2 radial, float arc) {
    return radial * (max(0.f,3.14159265f-arc) / max(arc,1.e-6f));
}

// Keep a minimum number of samples across thin layers. Increase the step
// gradually as a cloud shrinks and the footprint of each ray grows.
SKY_FN float cloud_step(float base, float above_top, float path) {
    float far_step = min(650.f, path / 13.f);
    float medium = min(215.f, path / 30.f);
    float s = base + (medium - base) * smoothstep(0.f, 34000.f, above_top);
    return s + (far_step - s) * smoothstep(34000.f, 180000.f, above_top);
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
