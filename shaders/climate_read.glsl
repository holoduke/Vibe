// The climate at a place of the ground, for whoever has the scene block and its set (climate.glsl; docs/systems/terrain.md,
// "Deserts"): from the two pictures of the world's slow fields drawn round the camera (vk_engine/wm_cache.cpp: 4 m a texel out
// to 4 km, 160 m a texel out to 82 km, both made by terrain_rm_noise_road.glsl rm_world_vr_f).
#ifndef CLIMATE_READ_GLSL
#define CLIMATE_READ_GLSL
#include "climate.glsl"
#ifdef WM_CACHE_BAKE
vec4 rm_world_vr_f(vec2 wp);
vec4 rm_world_vr4(vec2 wp) { return rm_world_vr_f(wp); }
#else
layout(set = 0, binding = 39) uniform sampler2D u_wm_cache;
layout(set = 0, binding = 40) uniform sampler2D u_wm_cache1;
// (The four texels are summed here, not by the sampler: a filtered read moves in 1/256 steps of a texel, and the normal takes
//  its slope over 2 cm.)
vec4 rm_wm_tex(sampler2D s, vec4 c, vec2 wp) {
    vec2  q = clamp((wp - c.xy) * c.z, vec2(0.0), vec2(c.w - 1.001));
    ivec2 i = ivec2(q);
    vec2  f = q - vec2(i);
    vec4 a = texelFetch(s, i, 0), b = texelFetch(s, i + ivec2(1, 0), 0);
    vec4 d = texelFetch(s, i + ivec2(0, 1), 0), e = texelFetch(s, i + ivec2(1, 1), 0);
    return mix(mix(a, b, f.x), mix(d, e, f.x), f.y);
}
// .x land (> 0) or sea, .y the ranges, .z how dry, .w sand or rock
vec4 rm_world_vr4(vec2 wp) {
    // (how many texels inside the near picture's edge; over its last 64 - 256 m - the far
    // picture is blended in, so the two meet without a step)
    vec2  q = (wp - scene.wm_cache.xy) * scene.wm_cache.z;
    float edge = min(min(q.x, q.y), scene.wm_cache.w - 1.0 - max(q.x, q.y));
    if (edge > 65.0) return rm_wm_tex(u_wm_cache, scene.wm_cache, wp);
    vec4 far = rm_wm_tex(u_wm_cache1, scene.wm_cache1, wp);
    if (edge <= 1.0) return far;
    return mix(far, rm_wm_tex(u_wm_cache, scene.wm_cache, wp), (edge - 1.0) / 64.0);
}
#endif
// (home's chart, and any chart within 130 km of home, has no dry country)
bool rm_dry_on() { return scene.globe_info.x > 0.5 && scene.ring_info.x < 0.5; }
float rm_dry(vec2 wp) { return rm_dry_on() ? rm_world_vr4(wp).z : 0.0; }
#ifndef WM_CACHE_BAKE
// The same from one read, right to 80 m: for the plants' vertices.
float rm_dry_lo(vec2 wp) {
    if (!rm_dry_on()) return 0.0;
    vec2 q = clamp((wp - scene.wm_cache1.xy) * scene.wm_cache1.z + 0.5, vec2(0.0), vec2(scene.wm_cache1.w - 1.0));
    return texelFetch(u_wm_cache1, ivec2(q), 0).z;
}
#endif
// The place on the dunes' map (the walked ground: src/engine/climate.cpp dune_map).
vec2 rm_dune_q(vec2 wp) {
    vec2 l = wp - scene.dune_map[0].xy;
    return scene.dune_map[0].zw + scene.dune_map[1].xy * l.x + scene.dune_map[1].zw * l.y +
           scene.dune_map[2].xy * (l.x * l.x) + scene.dune_map[2].zw * (l.x * l.y) + scene.dune_map[3].xy * (l.y * l.y);
}
// How far loose sand covers the ground, 0..1 (beach_place.glsl beach_sand asks it away from home). Asked several times for one place.
vec2  g_dry_sand_p = vec2(1e30);
float g_dry_sand_v = 0.0;
float dry_sand_here(vec2 p) {
    if (!rm_dry_on()) return 0.0;
    if (p == g_dry_sand_p) return g_dry_sand_v;
    vec4 vr = rm_world_vr4(p);
    g_dry_sand_p = p; g_dry_sand_v = 0.0;
    if (vr.z > 0.68) {
        float sea = cl_kinds(vr.z, vr.w, vr.x).x;
        if (sea > 0.0) g_dry_sand_v = cl_cover(cl_dunes(rm_dune_q(p), sea), sea);
    }
    return g_dry_sand_v;
}
#endif
