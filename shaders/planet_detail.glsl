// Shared by the planet surface and its resolution tests. Distances are
// metres. Both composition passes use the same pre-upscale ray width.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::planet_detail {
using glm::max;
using glm::sqrt;
using glm::smoothstep;
#define PLANET_FN inline
#else
#define PLANET_FN
#endif

// At an oblique angle the footprint lengthens on one axis. Use the
// side of a square of equal area to filter isotropic noise.
PLANET_FN float planet_footprint(float distance_m, float ray_width, float incidence) {
    return distance_m * ray_width / sqrt(max(incidence, .04f));
}

PLANET_FN float planet_resolve(float footprint, float period) {
    return 1.f - smoothstep(.22f * period, .65f * period, footprint);
}

// Seen through the atmosphere the planet meets the sky gradually.
// In orbit the outer atmosphere itself continues across the tangent.
PLANET_FN float planet_horizon(float incidence, float altitude_km, float space) {
    float haze = smoothstep(.3f, 3.f, altitude_km) * (1.f - space);
    return 1.f - haze * (1.f - smoothstep(0.f, .14f, incidence));
}

// Vertical component of the unit ray tangent to the planet.
PLANET_FN float planet_skyline(float radius, float ground) {
    return -sqrt(max((radius-ground)*(radius+ground),0.f)) / radius;
}

#undef PLANET_FN
#ifdef __cplusplus
}
#endif
