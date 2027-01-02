// land_map.glsl - the land round about, every 16 m, 8 km each way of the eye (vk_engine/terrain/land_map.cpp, made on low-priority
// threads): r the ground's height, read by the water's mirrored rays (water_mirror.glsl) and the hills' own sun shadow
// (terrain_rm_shading_helpers.glsl calcShadow); g the lie of the land, +1 in a hollow .. -1 on a crest (engine/land_lie.h), for the ground's
// colour (getMaterial). scene.water_mirror: y over 1.5 = it is there; zw = the corner.
#ifndef LAND_MAP_GLSL
#define LAND_MAP_GLSL
layout(set = 0, binding = 90) uniform sampler2D u_land_map;      // metres, lie
const float kLandMapN = 1024.0, kLandMapStep = 16.0;
float wm_land(vec2 p) {
    vec2 uv = ((p - scene.water_mirror.zw) / kLandMapStep + 0.5) / kLandMapN;
    return scene.water_mirror.y > 1.5 && all(greaterThan(uv, vec2(0.002))) && all(lessThan(uv, vec2(0.998))) ? textureLod(u_land_map, uv, 0.0).r : -1e9;
}
// (fading out over the picture's last 500 m: what lies beyond knows nothing of it)
// What grows at a place grows as if that many metres lower down; and how much of the closed woods stands there (engine/land_lie.h lift, woods: the same).
float lie_lift(float above, float lie) { return lie > 0.0 ? min(0.5 * max(above - 6.0, 0.0), 18.0) * lie : 16.0 * lie; }
float lie_woods(float lie) { return 1.0 - 0.38 * smoothstep(0.30, 0.80, -lie); }
float land_lie(vec2 p) {
    vec2 uv = ((p - scene.water_mirror.zw) / kLandMapStep + 0.5) / kLandMapN, e = 0.5 - abs(uv - 0.5);
    return scene.water_mirror.y > 1.5 ? textureLod(u_land_map, uv, 0.0).g * smoothstep(0.008, 0.04, min(e.x, e.y)) : 0.0;
}
#endif
