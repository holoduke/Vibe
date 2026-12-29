#ifndef VIBE_SHORE_TURF
#define VIBE_SHORE_TURF
// WHERE THE TURF ENDS TOWARD THE SEA, beyond the home tile: 0 bare ground .. 1 turf, by the height over the water's datum (m), the
// edge wandering by half a metre of height either way. The grass is placed by it (tuft_place.comp) and the ground is coloured by it
// (terrain_rm_shading_helpers.glsl getMaterial, grass_ground.glsl). (2026-12-29: the ground was green down to the water and
// the grass began 2 - 3 m over it: a belt of green moss with a ruled edge along every shore.) Needs tile_noise2.
const float kShoreTurfTop = 3.2;      // (above this it is turf everywhere)
float shore_turf(vec2 xz, float above) {
    if (above >= kShoreTurfTop) return 1.0;
    float n = 0.62 * tile_noise2(xz, 0.115, vec2(9.0, 27.0)) + 0.38 * tile_noise2(xz, 0.62, vec2(33.0, 4.0));
    return smoothstep(1.2, 2.6, above + 1.2 * (n - 0.5));
}
// The bare ground's colour there: sand with the earth of the slope above washed into it. `local`: the material's slow noise.
vec3 shore_ground(vec3 sand, float local, vec2 xz) {
    float grit = tile_noise2(xz, 1.7, vec2(3.0, 14.0));
    return mix(sand * 0.78, vec3(0.205, 0.160, 0.105), 0.18 + 0.34 * local) * mix(0.86, 1.08, grit);
}
#endif
