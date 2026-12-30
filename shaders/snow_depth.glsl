#ifndef VIBE_SNOW_DEPTH_GLSL
#define VIBE_SNOW_DEPTH_GLSL
// HOW DEEP THE WINTER'S SNOW LIES ON OPEN LAND (m, at full winter): one text for the shaders and the C++ (engine/snow_depth.h). The drawn
// ground stands on it (terrain_rm_heightfield.glsl rm_snow_on), stones stand in it (ground_paste.glsl), feet and wheels sink into it
// (vk_engine/terrain/snow_feet.cpp). Drifts several metres across, knee deep at their highest, ankle deep between them.
// noise2: road_field.glsl; engine/terrain_noise.h is its twin.
#ifdef __cplusplus
#define SNOW_FN inline
#else
#define SNOW_FN
#endif
const float kSnowThin = 0.09, kSnowDrift = 0.42, kSnowMound = 0.10, kSnowLump = 0.03;
const float kSnowDeepest = kSnowThin + kSnowDrift + kSnowMound + kSnowLump;
SNOW_FN float snow_drift_h(vec2 wp) {      // (without its lumps)
    float d1 = noise2(wp * 0.15f + 31.0f);      // drifts, several metres across
    float d2 = noise2(wp * 0.50f + 7.0f);       // mounds
    return kSnowThin + kSnowDrift * d1 * d1 + kSnowMound * d2;
}
SNOW_FN float snow_layer_h(vec2 wp) { return snow_drift_h(wp) + kSnowLump * noise2(wp * 2.6f + 3.0f); }
#ifndef __cplusplus
// The same with its slope, in one go (x: snow_layer_h, yz: how it changes along x and z): the noise knows its own.
vec3 snow_layer_hg(vec2 wp, float lumps) {
    vec3 d1 = noised(wp * 0.15 + 31.0), d2 = noised(wp * 0.50 + 7.0);
    vec3 h = vec3(kSnowThin, 0.0, 0.0) + kSnowDrift * vec3(d1.x * d1.x, 2.0 * d1.x * d1.yz * 0.15) + kSnowMound * vec3(d2.x, d2.yz * 0.50);
    if (lumps > 0.0) { vec3 d3 = noised(wp * 2.6 + 3.0); h += kSnowLump * vec3(mix(0.5, d3.x, lumps), d3.yz * (2.6 * lumps)); }
    else h.x += kSnowLump * 0.5;
    return h;
}
#endif
// Towards open water it thins out (over: how far the ground stands over the water, m).
SNOW_FN float snow_shore(float over) { return smoothstep(0.05f, 0.90f, over); }
// Beside a ploughed road (ad: metres from its middle in units of the main road, highway.h): none on it, half on the verge, all from 20 m.
SNOW_FN float snow_beside_road(float ad) { return smoothstep(5.8f, 9.0f, ad) * mix(0.5f, 1.0f, smoothstep(11.0f, 20.0f, ad)); }
#endif
