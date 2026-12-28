// Shared with the renderer tests. The texture covers sixteen whole weather
// cells. Texel 256 is anchored to the centre of the current cell.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::cloud_sampling {
using glm::vec2;
using glm::min;
using glm::max;
using glm::abs;
using glm::smoothstep;
using glm::floor;
#define CLOUD_FN inline
#else
#define CLOUD_FN
#endif

const float cloud_shadow_limit = 8.5f;
const int cloud_weather_side = 512;
const float cloud_weather_cells = 16.f;
CLOUD_FN vec2 cloud_weather_offset(vec2 texel) {
    return (texel / float(cloud_weather_side) - .5f) * cloud_weather_cells + .5f;
}
CLOUD_FN vec2 cloud_weather_uv(vec2 offsetCell) {
    return (offsetCell - .5f) / cloud_weather_cells + .5f + .5f / float(cloud_weather_side);
}
// Measure the blend from the eye so it does not jump when the cache
// moves by a whole cell. Reserve half a cell plus the filtering margin.
CLOUD_FN float cloud_weather_weight(vec2 fromEye) {
    float edge = cloud_weather_cells*.5f - max(abs(fromEye.x),abs(fromEye.y));
    return smoothstep(.625f,1.375f,edge);
}
// The view pass switches from inverse projection to an orbital ray
// basis above the layer. The CPU and shader must make the same choice.
CLOUD_FN bool cloud_above_layer(float eyeHeight, float base, float thickness) {
    return eyeHeight > base + thickness;
}
// The clouds' light is worked out on a grid of cells round the eye. The grid stands in the world and goes along a whole cell
// at a time: one that slid with the eye met another part of every cloud each frame, and in fast flight the light of what was
// near went up and down - inside a cloud that is the whole picture. The middle of the grid for an eye at `eye` (x or z, m):
const float cloud_light_cell = 192.f;
const float cloud_light_cells = 128.f;
CLOUD_FN float cloud_light_middle(float eye) {
    return floor(eye / cloud_light_cell + .5f) * cloud_light_cell;
}
// A cut segment has its own integration length and jitter interval.
CLOUD_FN float cloud_segment(float t, float endDistance, float stepLength) {
    return min(stepLength,max(endDistance-t,0.f));
}

#undef CLOUD_FN
#ifdef __cplusplus
} // namespace vibe::cloud_sampling
#endif
