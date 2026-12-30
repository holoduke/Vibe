// ground_relief_cells.glsl - WHERE THE OPEN GROUND'S BARE FEATURES ARE (2026-12-12, agent "ground"): one rule for the
// terrain, which draws them (terrain_rm_ground_relief.glsl), and the plants' placement (tuft_place.comp), where the
// grass gives way on them and stones lie round an outcrop's foot. The features: dried-mud patches, worn earth, mole
// hills, burrows, rock outcrops. Self-contained: tuft_place.comp has no scene block, so the tile's hash and value noise
// are copies of scene_ubo.glsl tile_wrap / tile_h21 / tile_noise2 (KEEP IN STEP; kGrcTile = kTile) - the same in every
// tile, so nothing moves when the engine re-centres.
// KEPT GROUND (2026-12-27; engine/kept_ground.h): beside roads and between buildings none of them - whoever asks sets this
// share first (near_ground.glsl near_kept); 0 = open country.
float g_grc_kept = 0.0;
const float kGrcTile = 6400.0;
vec2  grc_wrap(vec2 id, float n) { return id - n * floor(id / n + 0.5); }
float grc_h21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 19.19);
    return fract((p3.x + p3.y) * p3.z);
}
#include "corner_hash.glsl"
float grc_noise(vec2 wp, float k, vec2 off) {
    float n = max(round(kGrcTile * k), 1.0);
    vec2 p = wp * (n / kGrcTile) + off;
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    vec2 i0 = grc_wrap(i, n), i1 = grc_wrap(i + 1.0, n);
    vec4 h4 = ch_h21(i0, i1, 19.19);
    float a = h4.x, b = h4.y, c = h4.z, d = h4.w;
    return a + (b - a) * u.x + (c - a) * u.y + (a - b - c + d) * u.x * u.y;
}
// a cell's random number s (the cell's number wrapped at the tile, n cells a tile)
float grc_cell(vec2 id, float n, float s) { return grc_h21(grc_wrap(id, n) + vec2(s, 0.37 * s)); }
float grc_cell_size(float c) { return kGrcTile / max(round(kGrcTile / c), 1.0); }
float grc_cells(float c) { return max(round(kGrcTile / c), 1.0); }

// DRIED MUD: level patches of clay of a few metres (ny = the ground's normal's y), 0..1
float grc_clay_slope(float ny) { return smoothstep(0.88, 0.97, ny); }
float grc_dry(vec2 xz, float ny) {
    float dn = grc_noise(xz, 0.09, vec2(13.0)) * 0.7 + grc_noise(xz, 0.31, vec2(5.0)) * 0.3;
    return smoothstep(0.73, 0.79, dn) * grc_clay_slope(ny) * (1.0 - g_grc_kept);
}
// WORN EARTH: where the sward is broken and the soil shows, 0..1 (ragged at its edge: grc_worn_fray)
float grc_worn(vec2 xz) {
    float wn = grc_noise(xz, 0.17, vec2(29.0)) * 0.65 + grc_noise(xz, 0.83, vec2(31.0)) * 0.35;
    return smoothstep(0.585, 0.725, wn) * (1.0 - g_grc_kept);
}
float grc_worn_fray(vec2 xz) { return grc_noise(xz, 1.4, vec2(13.0)) * 0.7 + grc_noise(xz, 4.3, vec2(17.0)) * 0.3; }

// MOLE HILLS and BURROWS: one at most in a cell of 3.2 m. Returns 1 a mole hill, 2 a burrow, 0 none; c its middle,
// R its radius (a burrow: the hole's), H a mole hill's height.
int grc_heap(vec2 xz, float want, out vec2 c, out float R, out float H) {
    float kM = grc_cell_size(3.2), nM = grc_cells(3.2);
    vec2 im = floor(xz / kM);
    float r = grc_cell(im, nM, 11.0) + (g_grc_kept > 0.4 ? 1.0 : 0.0);
    c = (im + 0.5 + 0.5 * (vec2(grc_cell(im, nM, 12.0), grc_cell(im, nM, 13.0)) - 0.5)) * kM;
    R = 0.0; H = 0.0;
    if (r < 0.035 * want) { R = mix(0.26, 0.40, grc_cell(im, nM, 14.0)); H = mix(0.14, 0.20, grc_cell(im, nM, 15.0)); return 1; }      // (round 2: 14 - 20 cm - the turf here is 25 cm; the displacement's cap is 20)
    if (r < 0.065 * want) { R = mix(0.06, 0.12, grc_cell(im, nM, 16.0)); return 2; }
    return 0;
}

// OUTCROPS: rock breaking the surface, at most one in a cell of about 5 m - a mesh of the rock kit, placed on the CPU
// (engine/ground_cells.h, the C++ twin of these two: KEEP IN STEP; vk_engine/places/objects.cpp "THE OPEN GROUND'S
// OUTCROPS"). grc_stony: how likely (0..~0.7; more on sloping ground), asked at the cell's middle so a rock is never
// cut by its cell's own threshold. grc_outcrop: its radius (0: none), middle c, random numbers rr, its turn a, H.
float grc_stony(vec2 xz, float ny) {
    return 0.06 + 0.35 * smoothstep(0.45, 0.75, grc_noise(xz, 0.035, vec2(71.0))) + 0.30 * (1.0 - smoothstep(0.80, 0.95, ny));
}
float grc_outcrop(vec2 xz, float ny, out vec2 c, out vec3 rr, out float a, out float H) {
    float kR = grc_cell_size(5.0), nR = grc_cells(5.0);
    vec2 ir = floor(xz / kR);
    c = vec2(0.0); rr = vec3(0.0); a = 0.0; H = 0.0;
    if (g_grc_kept > 0.4 || grc_cell(ir, nR, 21.0) >= grc_stony((ir + 0.5) * kR, ny)) return 0.0;
    rr = vec3(grc_cell(ir, nR, 22.0), grc_cell(ir, nR, 23.0), grc_cell(ir, nR, 24.0));
    float R = mix(0.45, 1.35, rr.x);
    c = (ir + 0.5 + (1.0 - 2.0 * R / kR) * (vec2(rr.y, rr.z) - 0.5)) * kR;
    a = 6.2832 * grc_cell(ir, nR, 25.0);
    H = mix(0.06, 0.15, grc_cell(ir, nR, 26.0)) * (0.6 + 0.3 * R);
    return R;
}

// THE HUMMOCKS (m over the marched surface): three sizes, 2.2 m / 0.77 m / 0.27 m, the finer two gone once a pixel
// (fpx metres) cannot hold them; fpx = 0: all of them (the placement). Less on steep ground (ny).
float grc_hummock(vec2 p, float fpx, float ny) {
    float h = 0.034 * smoothstep(0.25, 0.95, grc_noise(p, 0.45, vec2(3.0)))
            + 0.024 * grc_noise(p, 1.3, vec2(17.0)) * (1.0 - smoothstep(0.10, 0.25, fpx))
            + 0.012 * grc_noise(p, 3.7, vec2(41.0)) * (1.0 - smoothstep(0.035, 0.09, fpx));
    return h * mix(0.6, 1.0, smoothstep(0.80, 0.95, ny)) * (1.0 - 0.75 * g_grc_kept);
}
// worn earth's share at p (its ragged edge in), from the patch's share `worn`
float grc_worn_at(vec2 p, float worn) { return worn > 0.01 ? worn * smoothstep(0.25, 0.65, grc_worn_fray(p) * 0.7 + 0.3 * worn) : 0.0; }
// RUTS: in about half the worn patches the two wheel tracks of a cart or a tractor, 1.5 m apart, gently bent
// (one here and there, 3.4 m apart at least) - 0..1 down a rut. The grass gives way in them (grc_bare), the terrain presses them in.
// Each piece of 36 m has a direction of its own and measures from ITS middle (2026-12-30): the direction turned slowly over the land and the
// place was measured from the map's - 4 km out a hair's turn is a dozen lanes, and all worn earth was scored with a groove every 7 cm.
float grc_rut(vec2 p) {
    float n = grc_cells(36.0), kC = grc_cell_size(36.0);
    vec2  c = floor(p / kC), f = p / kC - c - 0.5, e = abs(f) * 2.0;
    float on = (1.0 - smoothstep(0.74, 0.96, max(e.x, e.y))) * step(grc_cell(c, n, 51.0), 0.75);
    if (on <= 0.0) return 0.0;
    float ra = 6.2832 * grc_cell(c, n, 52.0);
    float s = dot(f * kC, vec2(-sin(ra), cos(ra))) + 2.4 * grc_noise(p, 0.06, vec2(61.0));
    float k = floor(s / 3.4);
    if (grc_cell(c, n, 53.0 + k) > 0.42) return 0.0;      // (no cart came by here)
    float lane = abs(s / 3.4 - k - 0.5) * 3.4;
    return (1.0 - smoothstep(0.10, 0.30, abs(lane - 0.75))) * on;
}
// WHAT THE PLANTS STAND ON (2026-12-12, round 2): the coarse part of the terrain's relief at p - the hummocks, worn
// earth lying low (its mean level), dried mud's plates - so tuft_place.comp lifts a clump onto the ground the terrain
// draws (the turf follows the hummocks) instead of the marched surface under it. The fine relief (the scan's grain,
// clods, cracks, ruts) is the terrain's alone. fpx: as grc_hummock - the caller gives at least the terrain's own
// (a clump a little sunk is unseen, one floating is not).
float grc_ground_h(vec2 p, float ny, float fpx) {
    float hum = grc_hummock(p, fpx, ny);
    float dry = grc_dry(p, ny);
    float wv  = grc_worn_at(p, grc_worn(p) * (1.0 - dry));
    float h = mix(hum, 0.020 + 0.3 * hum, wv);
    return mix(h, 0.026, dry);
}

// HOW MUCH THE GRASS GIVES WAY at xz (0 = grows as before, 1 = none): on dried mud, on a mole hill, round a burrow,
// on and close round an outcrop; worn earth keeps a third of its clumps, raggedly. The placement drops that share of
// its candidates (a hashed share: tuft_place.comp); the terrain draws the bare features there.
// Only the clay silhouette survives past the near relief.
const float kClayReach = 205.0;
float grc_clay_fade(float d) { return 1.0 - smoothstep(145.0, kClayReach, d); }
float grc_bare(vec2 xz, float ny, float b) {
    float w = grc_worn(xz);
    if (w > 0.0) { float wv = grc_worn_at(xz, w); b = max(b, max(0.67 * wv, 0.95 * wv * grc_rut(xz))); }      // (and none down a rut)
    vec2 c; float R, H;
    int k = grc_heap(xz, 1.0, c, R, H);
    if (k > 0) b = max(b, 1.0 - smoothstep(k == 1 ? 1.6 : 1.8, k == 1 ? 2.1 : 2.5, length(xz - c) / R));
    vec3 rr; float a;
    R = grc_outcrop(xz, ny, c, rr, a, H);
    if (R > 0.0) b = max(b, 1.0 - smoothstep(1.0, 1.3, length(xz - c) / R));      // (the rock and its collar of earth)
    return b;
}
