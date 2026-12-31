#ifndef FALLING_WATER_GLSL
#define FALLING_WATER_GLSL
// FALLING WHITE WATER (2026-12-25, the owner: "it really looks ugly vertical stripes, with a hard border at the edges"): the one
// pattern of every fall - the thrown curtain (fx_ribbon.frag kind 14) and the chutes on the rock (terrain_rm_main_water.glsl).
// It was noise drawn out ten to one straight down: barcodes. Water that falls does not stay in threads. It comes over in
// surges, tears into clumps, each a dense round head with a tail of drops above it, pushed sideways by the air as they go;
// the finer ones hurry past the big ones. So:
//  - everything is laid in `c`, the moment a parcel left the lip (now - its time in the air): it falls at the water's speed;
//  - a pattern's length down the fall stays some two to three times its width however fast it falls: two octaves in c,
//    changed over by the speed (fw_level), as a mip chain is. Nothing is stretched into a line;
//  - its place across is bent by a slow and a quick sway which grow on the way down.
// Plain enough to be compiled as C++ too: tools/water/fall_preview.cpp draws it without the game.
// (2026-12-31: in whole numbers. It was fract(p * 0.1031) and so on: a cell's corner reached from below and from above is the same
//  number, but the card works out `i + 1` its own way each time, and after a few minutes of clock the last digits that
//  differ there were the whole answer - the pattern was cut and shifted at every cell's edge, level lines right across a fall)
float fw_h(vec2 p) {
    uint h = uint(int(p.x)) * 374761393u + uint(int(p.y)) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float(h ^ (h >> 16)) * 2.3283064e-10;
}
float fw_n(vec2 p) {
    vec2 i = floor(p), f = p - i;
    f = f * f * (vec2(3.0) - 2.0 * f);
    return mix(mix(fw_h(i), fw_h(i + vec2(1.0, 0.0)), f.x), mix(fw_h(i + vec2(0.0, 1.0)), fw_h(i + vec2(1.0, 1.0)), f.x), f.y);
}
struct FallWater {
    float body;      // how much water there, 0..1 (its mean some 0.5)
    float grain;     // the froth's own grain, 0..1
    vec2  slope;     // the body's slope across and down the fall, for its light
};
// TORN AT EVERY SIZE (2026-12-31). Until now: two broad noises bent by half a metre, with egg-shaped clumps cut out of them. Smooth
// shapes with smooth outlines, and the light polished them: the falls were folded satin. White water has no outline at any size. Five
// sizes of it now, each some 2.3 times finer than the last (0.9 m to 3 cm across, two to four times as long), the finer three
// as ropes (a ridge along the middle of each), bent only a little. `fine` 0 leaves the last two out: what the light needs.
float fw_rope(vec2 p) { float n = fw_n(p); return 1.0 - abs(2.0 * n - 1.0) * 1.25; }
float fw_level(vec2 q, float f, float sd, float k3, float k4, float k5, out float grain) {
    float n2 = fw_n(vec2(q.x * 2.3, q.y * f * 0.62) + vec2(sd + 5.0, 2.0));
    float r3 = k3 > 0.0 ? mix(0.5, fw_rope(vec2(q.x * 5.3 + 1.1 * n2, q.y * f * 1.15) + vec2(sd + 9.0, 4.0)), k3) : 0.5;
    float r4 = k4 > 0.0 ? mix(0.5, fw_rope(vec2(q.x * 12.4 + 1.5 * n2 + 0.7 * r3, q.y * f * 2.4) + vec2(sd + 2.0, 12.0)), k4) : 0.5;
    grain = k5 > 0.0 ? mix(0.5, fw_n(vec2(q.x * 30.0 + 3.0 * n2 + 1.0 * r4, q.y * f * 6.0) + vec2(sd + 3.0, 6.0)), k5) : 0.5;
    return 0.30 * fw_n(vec2(q.x * 0.95, q.y * f * 0.30) + vec2(sd, sd * 1.7)) + 0.27 * n2
         + 0.20 * r3 + 0.14 * r4 + 0.09 * grain;
}
// How the octave changes over with the speed v (m/s): a cell's length down the fall is v / f seconds.
float fw_body(vec2 q, float v, float px, bool fine, out float grain) {
    float lv = max(log2(max(v, 0.8)), -0.3), l0 = floor(lv), w = smoothstep(0.15, 0.85, lv - l0);
    float k3 = 1.0 - smoothstep(0.06, 0.16, px), k4 = fine ? 1.0 - smoothstep(0.025, 0.07, px) : 0.0, k5 = fine ? 1.0 - smoothstep(0.010, 0.030, px) : 0.0;
    float g0 = 0.5, g1 = 0.5, b0 = 0.0, b1 = 0.0;
    if (w < 1.0) b0 = fw_level(q, exp2(l0), l0 * 13.0, k3, k4, k5, g0);
    if (w > 0.0) b1 = fw_level(q, exp2(l0 + 1.0), (l0 + 1.0) * 13.0, k3, k4, k5, g1);
    grain = mix(g0, g1, w);
    return clamp(mix(b0, b1, w), 0.0, 1.0);
}
// lat: metres across; t: seconds since the lip; now; v: its speed; px: a pixel's size there in metres.
FallWater fall_water(float lat, float t, float now, float v, float px) {
    FallWater F;
    now = mod(now, 512.0);      // (a clock hours long has no milliseconds left in it: the pattern went down in rows)
    float c = now - t, amp = min(0.10 + 0.75 * t, 0.9), gr;
    vec2  q = vec2(lat + amp * 0.34 * (fw_n(vec2(lat * 0.55 + 3.0, c * 1.1)) - 0.5) + amp * 0.13 * (fw_n(vec2(lat * 1.9 + 11.0, c * 3.1)) - 0.5), c);
    F.body = fw_body(q, v, px, true, F.grain);
    float e = max(0.06, px), b = fw_body(q, v, px, false, gr);
    F.slope = vec2(fw_body(q + vec2(e, 0.0), v, px, false, gr) - b, fw_body(q - vec2(0.0, e / max(v, 1.0)), v, px, false, gr) - b) / e;
    return F;
}
// (x: how much of what is behind it hides; y: its light, 1 a full clump in the open). `flow`: fall_flow; t: seconds since the lip.
vec2 fall_look(FallWater F, float flow, float t) {
    float torn = smoothstep(0.05, 0.75, t);
    float need = mix(mix(0.20, 0.38, torn), mix(0.05, 0.22, torn), flow);      // (the veils let the ledge through between their clumps, the tongues hardly)
    float cover = smoothstep(need, need + mix(0.14, 0.27, torn), F.body);
    float up = clamp(0.5 - 0.11 * F.slope.y - 0.075 * F.slope.x, 0.0, 1.0);      // (lit from above: the heads bright, the hollows under them grey)
    float lit = mix(0.40, 1.02, smoothstep(0.33, 0.64, F.body)) * mix(0.70, 1.26, up) * mix(0.84, 1.14, F.grain);
    return vec2(cover * mix(0.80, 1.0, flow), lit);
}
// How much water goes over this stretch of the ledge: tongues a metre or three wide which stay where they are, thin veils between.
float fall_flow(float lat, float sd, float now) {
    return smoothstep(0.30, 0.64, 0.60 * fw_n(vec2(lat * 0.42, sd * 3.1 + 21.0)) + 0.40 * fw_n(vec2(lat * 1.25, sd * 3.1 + 27.0)) + 0.04 * sin(now * 1.1 + lat * 1.3));
}
// What is left of it near its side, `d` metres in from there: no ruled edge. The water thins over a metre and more and comes apart into its own clumps first.
float fall_edge(float d, float t, float body, float lat, float c) {
    float wide = 0.5 + 2.2 * min(t, 0.8);
    float k = clamp(d / wide - 0.8 * (fw_n(vec2(lat * 0.9 + 5.0, c * 1.9)) - 0.30), 0.0, 1.0);
    return smoothstep(0.0, 0.35, k) * smoothstep(1.0 - 1.25 * k, 1.35 - 1.1 * k, body + 0.28);
}
#endif
