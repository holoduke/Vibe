// Noise for rock and what grows on it (rk_vnoise, rk_fbm: used by many surfaces).
#ifndef VIBE_ROCK_GLSL
#define VIBE_ROCK_GLSL

float rk_h3(vec3 p) {
    p = fract(p * 0.3183099 + vec3(0.1));
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}
#include "corner_hash.glsl"
float rk_vnoise(vec3 x) {
    vec3 i = floor(x), f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    vec4 lo, hi; ch_h3(i, lo, hi);
    return ch_mix3(lo, hi, f);
}
float rk_fbm(vec3 p, int oct) {
    float a = 0.5, s = 0.0;
    for (int i = 0; i < oct; ++i) { s += a * rk_vnoise(p); p = p * 2.03 + vec3(5.1, 1.7, 9.3); a *= 0.5; }
    return s;
}

// (2026-12-28, the owner: "snake trail like spots on those rocks". Cracks were drawn here where a smooth noise passes its middle
// value: the contour lines of a map, which wind and close into loops - a hand wide on a large boulder. The fine relief is the rock
// scan's now, in cube.frag and scatter.frag. Never draw a crack as abs(noise - 0.5).)
//
#endif
