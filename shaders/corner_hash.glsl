// THE CORNERS OF A NOISE CELL, ALL AT ONCE (2026-12-28; docs/systems/build-and-release.md "Shader size"). Value noise asks a hash of
// the four (eight) corners of its cell. Asked one by one, each worked out the same halves again - the corners share their x and
// their y -, and pasted in at every call that was two fifths of the ground's and the water's shaders. Here the halves are made once
// and the corners in one go: the same sums in the same order, so the same numbers.
// The order of the corners: x (0, 0), y (1, 0), z (0, 1), w (1, 1). `i0`, `i1`: the cell's low and high corner (wrapped or not).
#ifndef CORNER_HASH_GLSL
#define CORNER_HASH_GLSL
// `precise`, all of it: left free, the driver rounds the four sums each in its own way, and a corner then differs between the two
// cells that share it - broken edges in every stain on a wall. Pinned, it is the same number in every program and on the CPU.
// fract(p * 0.1031) mixed with itself (`k` 19.19 or 33.33: hash21, tile_h21, rf_h21 ...).
vec4 ch_h21(vec2 i0, vec2 i1, float k) {
    precise vec2 X = fract(vec2(i0.x, i1.x) * 0.1031), Y = fract(vec2(i0.y, i1.y) * 0.1031);
    precise vec2 Xk = X + k, Yk = Y + k, XX = X * Xk;
    precise vec4 d = X.xyxy * Yk.xxyy + Y.xxyy * Xk.xyxy + XX.xyxy;
    precise vec4 px = X.xyxy + d, h = (px + (Y.xxyy + d)) * px;
    return h - floor(h);
}
// fract(sin(dot(p, (127.1, 311.7))) * 43758.5453): the sine throws every rounding of the dot out of all proportion, so its one
// rounding is spelled out (fma) - the one the driver chose for the dot, so the stains stay where they were.
vec4 ch_sin(vec2 i) {
    precise vec2 X = vec2(i.x, i.x + 1.0), Y = vec2(i.y, i.y + 1.0);
    precise vec4 d = fma(X.xyxy, vec4(127.1), Y.xxyy * 311.7);
    precise vec4 h = sin(d) * 43758.5453;
    return h - floor(h);
}
// The eight corners in space, fract(17 * fract(p / pi + 0.1)): the four below, the four above.
void ch_h3(vec3 i, out vec4 lo, out vec4 hi) {
    precise vec2 X = fract(vec2(i.x, i.x + 1.0) * 0.3183099 + 0.1) * 17.0, Y = fract(vec2(i.y, i.y + 1.0) * 0.3183099 + 0.1) * 17.0,
                 Z = fract(vec2(i.z, i.z + 1.0) * 0.3183099 + 0.1) * 17.0;
    precise vec4 m = X.xyxy * Y.xxyy, s = X.xyxy + Y.xxyy, l = m * Z.x * (s + Z.x), h = m * Z.y * (s + Z.y);
    lo = l - floor(l); hi = h - floor(h);
}
// Between them (`f`: the place in the cell, eased).
float ch_mix(vec4 h, vec2 f) { vec2 r = mix(h.xz, h.yw, f.x); return mix(r.x, r.y, f.y); }
float ch_mix3(vec4 lo, vec4 hi, vec3 f) { return mix(ch_mix(lo, f.xy), ch_mix(hi, f.xy), f.z); }
#endif
