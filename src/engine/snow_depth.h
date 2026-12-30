#pragma once
// How deep the winter's snow lies (shaders/snow_depth.glsl, the same text), and what it does to somebody who walks in it.
// Pure functions: tests/test_snow_depth.cpp.
#include "engine/terrain_noise.h"

#include <glm/glm.hpp>
#include <algorithm>

namespace vibe::snow_depth {
using glm::vec2; using glm::mix; using glm::smoothstep;
inline float noise2(vec2 p) { vec2 d; return terrain_noise::rm_noised(p, d); }
#include "../../shaders/snow_depth.glsl"

// The snow lying at (x, z): `snow` the season's amount 0..1, `over_water` m, `road` metres from the nearest road's middle.
inline float lying(float snow, float x, float z, float over_water, float road) {
    if (snow < 0.01f) return 0.0f;
    return snow * snow_layer_h({ x, z }) * snow_shore(over_water) * snow_beside_road(road);
}
// How fast one walks in snow `d` m deep against bare ground: nothing to feel up to the ankle, half as fast over the knee.
inline float pace(float d) { return 1.0f - 0.5f * smoothstep(0.10f, 0.55f, d); }
}  // namespace vibe::snow_depth
