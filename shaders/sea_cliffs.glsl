// sea_cliffs.glsl - THE SEA CLIFFS (2026-12-13): the land itself is the cliff along the coast south-east of home - its
// ground ships as height tiles (levels/city/regions, written by `vibe_placeauthor sea_cliffs` from src/engine/sea_cliffs.h) -
// and here are where they are (scl_zone) and their colour, black basalt since 2026-12-25 (scl_colour: the terrain's steep face there, the cliff walls and stacks in the sea cliff's look).
// CPU twin: src/engine/sea_cliffs.h - KEEP IN STEP (the line, the height, the zone).
#ifndef SEA_CLIFFS_GLSL
#define SEA_CLIFFS_GLSL
#include "rock_structure.glsl"   // (rs_unfold: its beds bend as the rock's)
const float kSclWater = 20.9, kSclZ0 = -2400.0;
const vec4  kSclBox = vec4(1200.0, -2420.0, 1760.0, -1380.0);
const vec3  kSclCoveZ = vec3(-2140.0, -1905.0, -1715.0);
const vec4  kSclRockMap = vec4(1560.0, -2420.0, 200.0, 1040.0);      // (the sea with the rocks in it: nature/sea_rocks.cpp)
// THE LINE: the natural waterline at z - a fifth-degree fit (within 5 m) of the formula's waterline read every 50 m
// (a table was tried first: the terrain shader then ran out of the compiler's ids) - and its slope dx/dz.
float scl_line_x(float z) {
    float t = clamp((z + 1900.0) / 500.0, -1.0, 1.0);
    return 1662.5879 + t * (1.8818 + t * (-123.2877 + t * (113.8191 + t * (62.5410 + t * -129.5553))));
}
float scl_line_m(float z) {
    float t = clamp((z + 1900.0) / 500.0, -1.0, 1.0);
    return (1.8818 + t * (2.0 * -123.2877 + t * (3.0 * 113.8191 + t * (4.0 * 62.5410 + t * 5.0 * -129.5553)))) / 500.0;
}
float scl_cove(float z) {
    vec3 d = (vec3(z) - kSclCoveZ) / 17.0;
    vec3 e = exp(-d * d);
    return max(e.x, max(e.y, e.z));
}
float scl_along_w(float z) { return smoothstep(kSclZ0, kSclZ0 + 100.0, z) * (1.0 - smoothstep(-1500.0, -1400.0, z)); }
float scl_height(float z) {
    float n = 0.6 * sin(z * 0.0123 + 0.4) + 0.4 * sin(z * 0.0291 + 2.7);
    float h = clamp(37.0 + 15.0 * n, 20.0, 56.0);
    return h * (1.0 - 0.5 * scl_cove(z)) * scl_along_w(z);
}
float scl_off(float z) {
    float n = 0.5 * sin(z * 0.0371 + 1.3) + 0.3 * sin(z * 0.0893 + 4.1) + 0.2 * sin(z * 0.191 + 2.2);
    float b = pow(max(sin(z * 0.0700 + 0.5), 0.0), 3.0);
    return 6.0 * n + 6.0 * b - 16.0 * scl_cove(z);
}
float scl_inland(vec2 p) {
    float m = scl_line_m(p.y);
    return (scl_line_x(p.y) + scl_off(p.y) - p.x) / sqrt(1.0 + m * m);
}
// (how much of the surf there is: sea_cliffs.h surf_weight)
float scl_surf(vec2 p) {
    if (p.x < 1500.0 || p.x > kSclBox.z + 100.0 || p.y < kSclBox.y || p.y > kSclBox.w) return 1.0;
    return 1.0 - smoothstep(27.0, 40.0, -8.0 - scl_inland(p)) * smoothstep(0.0, 0.15, scl_along_w(p.y));
}
float scl_zone(vec2 p) {
    if (p.x < kSclBox.x - 200.0 || p.x > kSclBox.z + 300.0 || p.y < kSclBox.y - 100.0 || p.y > kSclBox.w + 100.0) return 0.0;
    float u = scl_inland(p);
    return smoothstep(0.0, 0.3, scl_along_w(p.y)) * (1.0 - smoothstep(250.0, 330.0, u)) * smoothstep(-420.0, -300.0, u);
}
// (GPU only from here)
// The same veins carry from the rock meshes into the ground exposed between
// them. Continuous coordinates keep the waterline and joints steady in motion.
// (k: how much of the drawn beds, seams and seeps - a scanned wall brings its own and takes half: rock_form.glsl rf_scan_colour)
vec3 scl_colour_k(vec3 wp, float face, float k) {
    float x = dot(wp.xz, vec2(0.54, 0.84));
    float h = wp.y - kSclWater;
    float fold = sin(.063*x + .37*sin(.19*h)) + .36*sin(.135*x + .17*h);
    float bed = .29*(rs_unfold(wp).y - kSclWater) + .16*fold + .09*sin(1.13*h + .29*x);
    float fissure = sin(1.86*bed + .72*sin(3.47*bed));
    float seep = sin(.57*x + .18*h + 1.7*fold) * sin(.22*x - .042*h);
    float band = .5 + .31*sin(.91*bed + .27*seep) + .19*fissure;
    // Black basalt: charcoal beds, a little warmer where they weather.
    vec3 stone = mix(vec3(.052,.055,.061), vec3(.128,.121,.115), mix(.5, band, k));
    // Thin grey seams along the dip and cool, wet recesses.
    stone = mix(stone, vec3(.235,.225,.205), k*.32*smoothstep(.86,1.0,fissure)*smoothstep(-.8,.65,fold));
    stone *= 1.0 - k*.29*face*smoothstep(.23,.89,seep);
    float splash = h - .64*fold - .34*seep;
    stone *= mix(.45,1.0 + .11*face,smoothstep(.2,4.7,splash));
    float wrack = smoothstep(-1.3,-.24,splash)*(1.0-smoothstep(.35,2.1,splash));
    return mix(stone,vec3(.047,.063,.029),.71*wrack);
}
vec3 scl_colour(vec3 wp, float face) { return scl_colour_k(wp, face, 1.0); }
#endif
