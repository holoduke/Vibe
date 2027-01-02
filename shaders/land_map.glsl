// land_map.glsl - the land round about as three pictures (vk_engine/terrain/land_map.cpp, made on low-priority threads):
//   0  every 16 m, 8 km each way: r the ground's height, g the lie of the land, +1 in a hollow .. -1 on a crest, b where loose rock gathers (engine/land_lie.h)
//   1  every 4 m, 2 km each way, and  2  every 64 m, 32 km each way: the height alone, r + g
// Read by the search for the ground beyond the patches (terrain_rm_heightfield.glsl raymarch_far_impl: land_cast), the hills' own sun shadow
// (terrain_rm_shading_helpers.glsl calcShadow: land_cast), the water's mirrored rays (water_mirror.glsl),
// the ground's colour (getMaterial) and the stones' old snow (volcanic_rock.glsl). scene.water_mirror: y over 1.5 = the first is there; zw =
// its corner. scene.land_maps: the corners of the other two.
#ifndef LAND_MAP_GLSL
#define LAND_MAP_GLSL
layout(set = 0, binding = 90) uniform sampler2D u_land_map[3];
const float kLandMapN = 1024.0, kLandMapStep = 16.0;
const float kLandLow = -128.0, kLandSpan = 65535.0 / 16.0;      // the first picture's metres (land_map.cpp kLow, kSpan)
float wm_land(vec2 p) {
    vec2 uv = ((p - scene.water_mirror.zw) / kLandMapStep + 0.5) / kLandMapN;
    return scene.water_mirror.y > 1.5 && all(greaterThan(uv, vec2(0.002))) && all(lessThan(uv, vec2(0.998))) ? textureLod(u_land_map[0], uv, 0.0).r * kLandSpan + kLandLow : -1e9;
}
vec2 land_more_uv(vec2 p, vec2 corner, float cell) { return ((p - corner) / cell + 0.5) / kLandMapN; }
// The height of the land under a shadow ray at p, as fine as the eye can tell there: every 4 m to some 1.3 km from it, every 16 m to 6 km, then
// every 64 m, each running into the next (so nothing jumps where a picture ends or moves along). -1e9: not known.
float land_cast(vec3 p) {
    float d = distance(p, scene.camera_pos.xyz), h = -1e9, w = 0.0;      // w: how much of the answer the coarser one still has
    if (d > 5600.0) {
        vec2 uv = land_more_uv(p.xz, scene.land_maps.zw, 64.0);
        if (all(greaterThan(uv, vec2(0.002))) && all(lessThan(uv, vec2(0.998)))) { vec2 v = textureLod(u_land_map[2], uv, 0.0).rg; h = v.x + v.y; }
        w = h > -1e8 ? smoothstep(5600.0, 7000.0, d) : 0.0;
    }
    if (w < 1.0 && d > 1300.0) {
        float m = wm_land(p.xz);
        h = m < -1e8 ? h : (w > 0.0 ? mix(m, h, w) : m);
        w = h > -1e8 ? smoothstep(1300.0, 1700.0, d) : 0.0;
    }
    if (w < 1.0) {
        vec2 uv = land_more_uv(p.xz, scene.land_maps.xy, 4.0);
        if (all(greaterThan(uv, vec2(0.002))) && all(lessThan(uv, vec2(0.998)))) { vec2 v = textureLod(u_land_map[1], uv, 0.0).rg; h = w > 0.0 ? mix(v.x + v.y, h, w) : v.x + v.y; }
        else if (h < -1e8) h = wm_land(p.xz);      // (just arrived: the finer one is still being made)
    }
    return h;
}
// What grows at a place grows as if that many metres lower down; and how much of the closed woods stands there (engine/land_lie.h lift, woods: the same).
float lie_lift(float above, float lie) { return lie > 0.0 ? min(0.5 * max(above - 6.0, 0.0), 18.0) * lie : 16.0 * lie; }
float lie_woods(float lie) { return 1.0 - 0.38 * smoothstep(0.30, 0.80, -lie); }
// (fading out over the picture's last 500 m: what lies beyond knows nothing of it)
float land_lie(vec2 p) {
    vec2 uv = ((p - scene.water_mirror.zw) / kLandMapStep + 0.5) / kLandMapN, e = 0.5 - abs(uv - 0.5);
    return scene.water_mirror.y > 1.5 ? (textureLod(u_land_map[0], uv, 0.0).g * 2.0 - 1.0) * smoothstep(0.008, 0.04, min(e.x, e.y)) : 0.0;
}
// ... and, y, how much loose rock gathers at p, 0 .. 1: at a slope's foot, on a sharp crest
vec2 land_lie_loose(vec2 p) {
    vec2 uv = ((p - scene.water_mirror.zw) / kLandMapStep + 0.5) / kLandMapN, e = 0.5 - abs(uv - 0.5);
    return scene.water_mirror.y > 1.5 ? (textureLod(u_land_map[0], uv, 0.0).gb * vec2(2.0, 1.0) - vec2(1.0, 0.0)) * smoothstep(0.008, 0.04, min(e.x, e.y)) : vec2(0.0);
}
#endif
