// Bilinear value noise, 0 .. 1 (cube_noise_rays.glsl says what for; veg.vert has a tree's hue from it).
#ifndef VIBE_VALUE_NOISE_GLSL
#define VIBE_VALUE_NOISE_GLSL
float thash21(vec2 p) {
    p = fract(p * vec2(123.34, 345.45));
    p += dot(p, p + 34.345);
    return fract(p.x * p.y);
}
#include "corner_hash.glsl"
float tnoise(vec2 x) {
    vec2 i = floor(x), f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    vec2 X = fract(vec2(i.x, i.x + 1.0) * 123.34), Y = fract(vec2(i.y, i.y + 1.0) * 345.45);      // (thash21 of the four corners)
    vec4 d = (X * (X + 34.345)).xyxy + (Y * (Y + 34.345)).xxyy;
    return ch_mix(fract((X.xyxy + d) * (Y.xxyy + d)), f);   // [0,1], isotropic
}
#endif
