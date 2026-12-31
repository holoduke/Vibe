// river_bank.glsl - THE STONY BANKS OF THE SMALL STREAMS (2026-12-14). GLSL twin of src/engine/river_bank.h (KEEP IN STEP).
// Needs `par[]` (tuft_place.comp's Params) and stone_carpet.glsl (scp_noise). THE BANK ROWS (plant_gpu.cpp): par[3].w = their
// start B; par[B].x = segments n; then 3 rows a segment: (ax, az, bx, bz), (surface at a, at b, half width, depth),
// (turn toward the left of the flow (rad/m), current (m/s), 1 a river + 0.5 x its gravel flat at a, that at b).
#ifndef RIVER_BANK_GLSL
#define RIVER_BANK_GLSL
// scene_ubo.glsl green_valley, from the table's rows (KEEP IN STEP): par[B].y = where they start (0: none), z how many points, two a row after the box.
float tile_noise2(vec2 wp, float k, vec2 off);
const float kValleyLow = 34.0;
float green_valley(vec2 p) {
    uint B = uint(par[3].w + 0.5);
    if (B == 0u || par[B].y < 0.5) return 0.0;
    uint G = uint(par[B].y + 0.5);
    vec4 X = par[G];
    float in_m = min(min(p.x - X.x, p.y - X.y), min(X.z - p.x, X.w - p.y));
    if (in_m <= 0.0) return 0.0;
    float d2 = 8100.0;
    int n = int(par[B].z + 0.5);
    vec2 a = par[G + 1u].xy;
    for (int i = 1; i < n; ++i) {
        vec4 r = par[G + 1u + uint(i >> 1)];
        vec2 b = (i & 1) == 1 ? r.zw : r.xy, ab = b - a, dv = p - (a + ab * clamp(dot(p - a, ab) / max(dot(ab, ab), 1e-4), 0.0, 1.0));
        d2 = min(d2, dot(dv, dv));
        a = b;
    }
    return smoothstep(0.0, 50.0, in_m) * (1.0 - smoothstep(40.0, 74.0, sqrt(d2) + 26.0 * (tile_noise2(p, 1.0 / 37.0, vec2(11.0)) - 0.5)));
}
float rb_width(float size, float inner, float ny) {
    float s = clamp(size, 0.3, 3.0);
    float w = (1.4 + 0.9 * s) * (1.0 + 0.8 * max(inner, 0.0)) * (1.0 - 0.6 * max(-inner, 0.0)) * (0.4 + 0.6 * smoothstep(0.55, 0.90, ny));
    return clamp(w, 0.25, 5.0);
}
float rb_flood(float size, float inner) { return (0.70 + 0.45 * clamp(size, 0.3, 3.0)) * (1.0 + 0.4 * max(inner, 0.0)); }
float rb_stony(float e, float hab, float size, float inner, float speed, float ny, float n) {
    if (e > 7.0 || hab > 3.5) return 0.0;
    float W = rb_width(size, inner, ny) * (0.65 + 0.7 * n);
    float F = rb_flood(size, inner) * (0.75 + 0.5 * n);
    float s = (1.0 - smoothstep(W - 0.3, W + 0.3, e)) * (1.0 - smoothstep(F - 0.15, F + 0.15, hab));
    s *= smoothstep(-1.0, -0.4, e);
    float slow = 1.0 - smoothstep(0.78, 0.95, speed);
    s *= 1.0 - 0.75 * slow * (1.0 - 0.6 * max(inner, 0.0));
    return clamp(s, 0.0, 1.0);
}
// The band at xz (h the ground's height, ny its normal's y): x stony 0..1, y metres out from the water's edge.
vec2 rb_at(vec2 xz, float h, float ny) {
    uint B = uint(par[3].w + 0.5);
    if (B == 0u) return vec2(0.0, 1e9);
    int n = int(par[B].x + 0.5);
    float bd = 1e9; int bi = -1; float bt = 0.0;
    for (int i = 0; i < n; ++i) {
        vec4 S = par[B + 1u + uint(3 * i)];
        vec2 ab = S.zw - S.xy;
        float t = clamp(dot(xz - S.xy, ab) / max(dot(ab, ab), 1e-4), 0.0, 1.0);
        float d = distance(xz, S.xy + t * ab);
        if (d < bd) { bd = d; bi = i; bt = t; }
    }
    if (bi < 0 || bd > 12.0 + par[B + 2u + uint(3 * bi)].z) return vec2(0.0, 1e9);
    vec4 S0 = par[B + 1u + uint(3 * bi)], S1 = par[B + 2u + uint(3 * bi)], S2 = par[B + 3u + uint(3 * bi)];
    vec2 ab = S0.zw - S0.xy;
    float side = (ab.x * (xz.y - S0.y) - ab.y * (xz.x - S0.x)) >= 0.0 ? 1.0 : -1.0;
    float inner = clamp(S2.x * 12.0 * side, -1.0, 1.0);
    float e = bd - (S1.z + S1.w / 0.55);
    float hab = h - mix(S1.x, S1.y, bt);
    float nz = 0.6 * scp_noise(xz, 0.35, vec2(31.0, 7.0)) + 0.4 * scp_noise(xz, 1.3, vec2(3.0, 61.0));
    // (A RIVER - rbank::river_stony: by the height over the water alone - its bar runs out flat and wide, its cut bank stands up)
    // (A GRAVEL FLAT, 2026-12-31: every flood washes it - stones over its whole width and up to the flood line, and nothing grows)
    if (S2.z > 2.5) return vec2(0.0, max(hab / 0.35, -3.0));      // (pools and ledges: grass to the water, no gravel)
    bool river = S2.z > 0.75;
    float flat_k = mix(2.0 * (S2.z - (river ? 1.0 : 0.0)), S2.w, bt);
    if (river) {
        inner = clamp(S2.x * 120.0 * side, -1.0, 1.0);
        float F = (0.30 + 0.55 * nz + 0.35 * max(inner, 0.0)) * (1.0 - 0.6 * max(-inner, 0.0));
        float s = (1.0 - smoothstep(F - 0.15, F + 0.15, hab)) * smoothstep(-0.7, -0.15, hab) * smoothstep(0.45, 0.75, ny);
        s = clamp(s, 0.0, 1.0) * (0.55 + 0.45 * smoothstep(0.25, 0.55, scp_noise(xz, 0.09, vec2(17.0, 43.0))));
        // (an island in the channel is stones all over: 2026-12-26)
        float isl = (1.0 - smoothstep(mix(0.74, 1.04, flat_k), mix(0.90, 1.22, flat_k), bd / max(S1.z, 0.1))) * smoothstep(-0.6, -0.1, hab) * smoothstep(0.35, 0.6, ny);
        return vec2(max(s, isl), max(hab / 0.35, -3.0));
    }
    float s = rb_stony(e, hab, S1.z, inner, S2.y, ny, nz);
    if (flat_k > 0.0) s = max(s, flat_k * (1.0 - smoothstep(0.6, 1.8, e + 0.8 * nz)) * smoothstep(-0.35, -0.05, hab) * (1.0 - smoothstep(0.7, 1.1, hab)));
    return vec2(s, e);
}
#endif
