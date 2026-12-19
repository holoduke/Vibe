// Open ground in the terrain bake, the per-pixel pass and the fallback for unbaked stones.
#ifndef GROUND_RELIEF_COLOUR_GLSL
#define GROUND_RELIEF_COLOUR_GLSL
#include "ground_relief_cells.glsl"
#include "ground_cover.glsl"
#include "sandstone_region.glsl"
#include "heath_region.glsl"

#define GND_RELIEF ((scene.rm_perf.flags & 4096) != 0)
const float kGrColReach = 80.0;
const float kGrCover = 0.92;
const vec3 kGrClay = vec3(0.255, 0.212, 0.160);
const vec3 kGrClayMean = vec3(0.242, 0.201, 0.152);

float gr_detail(float dist) { return 1.0 - smoothstep(0.75 * kGrColReach, kGrColReach, dist); }
vec3 gr_loam() {
    return mix(vec3(0.128, 0.090, 0.058), scene.rm_ground_dry.rgb * vec3(0.80, 0.66, 0.52), 0.25);
}
float gr_open(vec3 pos) {
    return (1.0 - smoothstep(0.05, 0.35, sand_ground(pos.xz))) * (1.0 - smoothstep(0.05, 0.4, heath_open(pos.xz)))
         * (1.0 - clamp(qr_haul(pos.xz), 0.0, 1.0)) * (1.0 - scene_cleared(pos))
         * (scene.water_params.x > 0.5 ? smoothstep(0.25, 0.6, pos.y - scene.water_params.y) : 1.0);
}
float gr_above_shore(float y, float level) { return smoothstep(level + 1.2, level + 2.6, y); }

#endif
