// stone_carpet.glsl - THE STONE CARPET's rule (2026-12-13, agent "stones2"; docs/ARCHITECTURE.md "The stone carpet"):
// how stony the ground is, how big a stone is, where they clump. Read by tuft_place.comp (the placement and the grass
// that gives way to the stones). C++ twin: src/engine/stone_carpet.h (KEEP IN STEP: constants, hashes, order).
// Self-contained (the tile's hash and value noise are copies of scene_ubo.glsl tile_* - the same in every tile).
#ifndef STONE_CARPET_GLSL
#define STONE_CARPET_GLSL
const float kScpTile = 6400.0;
const int   kScpShapes = 8;
const float kScpSizeMin = 0.02, kScpSizeMax = 0.30, kScpAlpha = 2.2;
const uint  kScpBlocks = 12u;                                               // (the first ranks of a cell: blocks)
const float kScpBlockMax = 1.15, kScpBlockAlpha = 2.6, kScpBlockRange = 230.0;
vec2  scp_wrap(vec2 id, float n) { return id - n * floor(id / n + 0.5); }
float scp_h21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 19.19);
    return fract((p3.x + p3.y) * p3.z);
}
#include "corner_hash.glsl"
float scp_noise(vec2 wp, float k, vec2 off) {
    float n = max(round(kScpTile * k), 1.0);
    vec2 p = wp * (n / kScpTile) + off;
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    vec2 i0 = scp_wrap(i, n), i1 = scp_wrap(i + 1.0, n);
    vec4 h4 = ch_h21(i0, i1, 19.19);
    float a = h4.x, b = h4.y, c = h4.z, d = h4.w;
    return a + (b - a) * u.x + (c - a) * u.y + (a - b - c + d) * u.x * u.y;
}
#include "stony_land.glsl"
float scp_stony(vec2 xz, float above, vec2 land) {      // land: the lie of the land and the loose rock there (stony_land.glsl stonyPlace)
    return stonyPlace(scp_noise(xz, 1.0 / 520.0, vec2(91.0, 17.0)), scp_noise(xz, 1.0 / 170.0, vec2(7.0, 53.0)),
                     scp_noise(xz, 1.0 / 47.0, vec2(29.0, 3.0)), above, xz.x, xz.y, land.x, land.y);
}
// a stone's size across (m) from its rank in the cell and a hash (0..1 within it): the power law's inverse, the blocks first
float scp_power(float u, float lo, float hi, float alpha) {
    float e = 1.0 - alpha, a = pow(lo, e), b = pow(hi, e);
    return pow(a + u * (b - a), 1.0 / e);
}
float scp_rank_size(uint rank, float u, float per_cell) {
    return rank < kScpBlocks ? scp_power(1.0 - (float(rank) + u) / float(kScpBlocks), kScpSizeMax, kScpBlockMax, kScpBlockAlpha)
                             : scp_power(1.0 - (float(rank - kScpBlocks) + u) / (per_cell - float(kScpBlocks)), kScpSizeMin, kScpSizeMax, kScpAlpha);
}
// HOW STONY THE GROUND IS, 0..1: rock by the slope and the scree's patches (terrain_rm_main_ground.glsl "GROUND LAYERS"),
// the stony high ground, the sandstone country, slopes' feet and crests (land: scp_stony). ny: the landscape's normal's y; wl: the water's level there.
float scp_weight(vec2 xz, float h, float ny, float wl, float sand, vec2 land) {
    if (h < wl + 0.25) return 0.0;
    float rockw = 1.0 - smoothstep(0.5, 0.8, ny);
    float hold  = smoothstep(0.28, 0.45, ny);
    float scr = smoothstep(0.06, 0.32, rockw) * (1.0 - smoothstep(0.62, 0.95, rockw));
    scr *= smoothstep(0.34, 0.60, scp_noise(xz, 0.19, vec2(57.0)) * 0.7 + scp_noise(xz, 0.71, vec2(11.0)) * 0.3);
    float rock   = smoothstep(0.15, 0.6, rockw);
    float patchy = smoothstep(0.35, 0.75, scp_noise(xz, 0.11, vec2(23.0, 71.0)));
    float high   = smoothstep(75.0, 95.0, h) * (0.25 + 0.75 * patchy);      // (round 2: over the grass's line)
    float w = max(scr, 0.65 * rock * (0.45 + 0.55 * patchy));
    w = max(w, max(0.45 * high, 0.75 * sand * (0.45 + 0.55 * patchy)));
    w = max(w, 0.92 * scp_stony(xz, h - wl, land) * (0.45 + 0.55 * patchy));      // (the rich rocky stretches: stony_land.glsl)
    return clamp(w * hold, 0.0, 1.0);
}
float scp_clump(vec2 xz) { return smoothstep(0.25, 0.70, scp_noise(xz, 0.55, vec2(5.0, 9.0)) * 0.65 + scp_noise(xz, 1.7, vec2(2.0, 3.0)) * 0.35); }
float scp_keep_share(float w, float c) { return min(w * (0.45 + 0.85 * c), 1.0); }      // (round 3: denser in the clumps)
// (round 2: bare stretches between the stony ones - a 7 m patch noise; the placement multiplies the weight by it)
float scp_bare(vec2 xz) { return mix(0.15, 1.0, smoothstep(0.16, 0.30, scp_noise(xz, 0.14, vec2(41.0, 13.0)))); }      // (round 3: occasional gaps only)
#endif
