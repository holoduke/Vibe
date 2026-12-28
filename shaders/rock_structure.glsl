// rock_structure.glsl - THE ROCK'S BEDS: which way its layers run (2026-12-28: one field of wide, gentle folds for the whole world;
// before, regions of 600 m each with a steep dip of its own).
// CPU twin: src/engine/rock_folds.h - the same numbers, a test compares them.
//
// rs_unfold(p) is the place with the folds taken out: two points of one bed have the same y there, however the bed bends between
// them. A pattern of beds is drawn level in that space and lies bent in the world. Used by: the breaker pattern and the joints
// (rock_breaker.glsl, rock_fracture.glsl), the bands of colour (rock_form.glsl, sea_cliffs.glsl, terrain_rm_main_ground.glsl).
#ifndef ROCK_STRUCTURE_GLSL
#define ROCK_STRUCTURE_GLSL

const vec4 kRsFold0 = vec4(10.0, 0.0112, 0.0252, 0.8);
const vec4 kRsFold1 = vec4(6.0, 0.0230, -0.0090, 2.3);
const vec4 kRsFold2 = vec4(60.0, 0.0011, 0.0007, 0.0);
float rs_bed(vec2 xz) {
    vec3 a = vec3(dot(kRsFold0.yz, xz) + kRsFold0.w, dot(kRsFold1.yz, xz) + kRsFold1.w, dot(kRsFold2.yz, xz) + kRsFold2.w);
    return dot(vec3(kRsFold0.x, kRsFold1.x, kRsFold2.x), sin(a));
}
vec3 rs_unfold(vec3 wp) { return vec3(wp.x, wp.y - rs_bed(wp.xz), wp.z); }

float rs_h21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float rs_vn(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(rs_h21(i), rs_h21(i + vec2(1.0, 0.0)), f.x), mix(rs_h21(i + vec2(0.0, 1.0)), rs_h21(i + vec2(1.0, 1.0)), f.x), f.y);
}
// How massive the rock is here, 0 (well bedded) .. 1: by regions of ~600 m (rockf::structure_at's third value).
float rs_massive(vec2 xz) {
    vec2 w = vec2(rs_vn(xz * (1.0 / 410.0) + vec2(3.1, 7.7)), rs_vn(xz * (1.0 / 410.0) + vec2(-11.3, 2.9))) - 0.5;
    return smoothstep(0.6, 0.75, rs_h21(floor((xz + 260.0 * w) * (1.0 / 600.0)) + vec2(9.0, -23.0)));
}

#endif
