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
float fw_h(vec2 p) { p = fract(p * vec2(0.1031, 0.1030)); p += dot(p, vec2(p.y, p.x) + 33.33); return fract((p.x + p.y) * p.x * 7.13 + p.y * 3.77); }
float fw_n(vec2 p) {
    vec2 i = floor(p), f = p - i;
    f = f * f * (vec2(3.0) - 2.0 * f);
    return mix(mix(fw_h(i), fw_h(i + vec2(1.0, 0.0)), f.x), mix(fw_h(i + vec2(0.0, 1.0)), fw_h(i + vec2(1.0, 1.0)), f.x), f.y);
}
// Clumps: one to a cell, somewhere in it, a round head below and a tail above (c grows upward: later water).
float fw_clumps(vec2 p) {
    vec2 i = floor(p);
    float m = 0.0;
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        vec2 g = i + vec2(float(x), float(y));
        float r = fw_h(g + vec2(7.0, 3.0));
        vec2 d = p - g - vec2(fw_h(g), fw_h(g + vec2(19.0, 41.0)));
        d.x /= mix(0.34, 0.62, r) * (d.y > 0.0 ? max(1.0 - 0.75 * d.y, 0.12) : 1.0);
        d.y /= d.y > 0.0 ? 1.05 : 0.30;
        m = max(m, (1.0 - smoothstep(0.15, 1.0, length(d))) * mix(0.55, 1.0, r));
    }
    return m;
}
struct FallWater {
    float body;      // how much water there, 0..1 (its mean some 0.5)
    float clump;     // the dense heads
    float grain;     // the froth's own grain
    vec2  slope;     // the body's slope across and down the fall, for its light
};
// How the octave changes over with the speed v (m/s): the cell's length down the fall is v / f seconds, wanted `len` metres.
float fw_mass(vec2 q, float f, float sd) { return fw_n(vec2(q.x, q.y * f) + vec2(sd, sd * 1.7)); }
float fw_body(float lat, float c, float t, float v, float px, out float clump, out float grain) {
    float amp = min(0.10 + 0.75 * t, 0.9);
    float x = lat + amp * 0.75 * (fw_n(vec2(lat * 0.55 + 3.0, c * 1.1)) - 0.5) + amp * 0.42 * (fw_n(vec2(lat * 1.9 + 11.0, c * 3.1)) - 0.5);
    float lv = max(log2(max(v, 0.8)), -0.3), l0 = floor(lv), w = smoothstep(0.15, 0.85, lv - l0);
    float mass = 0.0, mid = 0.0;
    clump = 0.0; grain = 0.0;
    float kc = 1.0 - smoothstep(0.16, 0.45, px), kg = 1.0 - smoothstep(0.02, 0.06, px);
    for (int i = 0; i < 2; ++i) {
        float wi = i == 0 ? 1.0 - w : w, f = exp2(l0 + float(i)), sd = (l0 + float(i)) * 13.0;
        if (wi <= 0.0) continue;
        // (cells some 1.7, 0.55, 0.36 and 0.06 m across; twice as long)
        mass  += wi * fw_mass(vec2(x * 0.60, c), f * 0.36, sd);
        mid   += wi * mix(0.5, 0.55 * fw_n(vec2(x * 1.8, c * f * 0.95) + vec2(sd + 5.0, 2.0)) + 0.45 * fw_n(vec2(x * 4.3 + 0.5 * mid, c * f * 2.2) + vec2(sd + 9.0, 4.0)), kc);
        if (kc > 0.0) {      // (torn by the finer water about them: ragged heads, no drops drawn with a pen)
            float fr = fw_n(vec2(x * 6.5, c * f * 3.4) + vec2(sd + 2.0, 12.0)) - 0.5, fs = fw_n(vec2(x * 3.1, c * f * 1.6) + vec2(sd + 8.0, 14.0)) - 0.5;
            vec2 cp = vec2(x + 0.30 * fs + 0.16 * fr, c * f + 0.42 * fs + 0.30 * fr);
            float big = fw_clumps(vec2(cp.x * 1.35, cp.y * 0.62) + vec2(sd, 31.0)), small = fw_clumps(vec2(cp.x * 3.4, cp.y * 1.7) + vec2(sd, 57.0));
            clump += wi * kc * clamp(max(big, 0.85 * small) * (0.62 + 0.9 * (fr + 0.45)), 0.0, 1.0);
        }
        grain += wi * mix(0.5, 0.6 * fw_n(vec2(x * 15.0, c * f * 8.5) + vec2(sd + 3.0, 6.0)) + 0.4 * fw_n(vec2(x * 34.0, c * f * 20.0) + vec2(sd + 1.0, 8.0)), kg);
    }
    return clamp(0.40 * mass + 0.40 * mid + 0.26 * clump + 0.20 * (grain - 0.5), 0.0, 1.0);
}
// lat: metres across; t: seconds since the lip; now; v: its speed; px: a pixel's size there in metres.
FallWater fall_water(float lat, float t, float now, float v, float px) {
    FallWater F;
    now = mod(now, 512.0);      // (a clock hours long has no milliseconds left in it: the pattern went down in rows)
    px = max(px, 0.009 * v);      // (what falls further than its own size from one picture to the next is a blur, to the eye too)
    float c = now - t, cl, gr, e = max(0.05, px);
    F.body = fw_body(lat, c, t, v, px, F.clump, F.grain);
    F.slope = vec2(0.0, (fw_body(lat, c - e / max(v, 1.0), t, v, px, cl, gr) - F.body) / e);
    float cx = 0.55 * 1.8;      // (across: the two broad sizes only)
    F.slope.x = (fw_n(vec2((lat + e) * cx + 71.0, c * 1.6)) - fw_n(vec2(lat * cx + 71.0, c * 1.6))) / e;
    return F;
}
// (x: how much of what is behind it hides; y: its light, 1 a full clump in the open). `flow`: fall_flow; t: seconds since the lip.
vec2 fall_look(FallWater F, float flow, float t) {
    float torn = smoothstep(0.05, 0.75, t);
    float need = mix(mix(0.16, 0.36, torn), mix(0.02, 0.17, torn), flow);      // (the veils let the ledge through between their clumps, the tongues hardly)
    float cover = smoothstep(need, need + mix(0.16, 0.26, torn), F.body + 0.10 * (F.grain - 0.5));
    float up = clamp(0.5 - 0.055 * F.slope.y - 0.035 * F.slope.x, 0.0, 1.0);      // (lit from above: the heads bright, the hollows under them grey)
    float lit = mix(0.40, 0.92, smoothstep(0.20, 0.72, F.body)) * mix(0.72, 1.24, up) * mix(0.90, 1.10, F.grain) + 0.07 * F.clump;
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
