// terrain_geo_disp.glsl - THE ROCKY GROUND'S RELIEF AS GEOMETRY ROUND THE EYE (2026-12-12, agent "ground", round 4 of "the
// open ground close up"; docs/ARCHITECTURE.md). The owner: "rocky ground needs REAL relief like the cobblestones".
//
// The baked ground texture (terrain_rm_bake.glsl) keeps, per texel and level, the height the screen-space displacement
// raises the ground by (u_bake_a.a x kGndSsdmMax) - for rock and scree the layers' own scans laid on the slope's plane
// (gnd_scan_relief), the same texels its colour and normal come from. Within kGeoReach of the eye, on rocky ground (the
// bake's own coarse normal: steeper than ~37 degrees), rm_patch_height (terrain_rm_heightfield.glsl) adds that height x
// kGeoAmp to the ground: the patch mesh's vertices stand on it - where the quadtree splits steep nodes to 3 - 12 cm apart
// (terrain_patches.cpp fine_ok) - and the hit pass puts every pixel on it. So the ledges, cracks and stones are real:
// they hide what lies behind them, the march's own shadows and the baked relief shadow see them, and the baked normal is
// the very scan they are made of. Only upward (the RT shadow's rule: the base BLAS lies under the drawn surface). Where
// it does the relief the screen-space displacement and round 3's rock march step back (rm_geo_share). World-anchored
// (the bake is addressed by world position), so nothing swims as the eye moves.
// Not on faces the bake has no texels for (steeper than ~53 degrees: its use flag): there the displacement as before.
// Needs u_bake_a / u_bake_n / u_bake_m, kBake*, g_bake_t0 / g_bake_lmin / g_bake_top (terrain_rm_bake.glsl in the
// terrain's passes; terrain_patch.vert declares its own). Scene rm_perf.x bit 32768 (off by default; VIBE_GROUND_GEO=1 on).
#ifndef TERRAIN_GEO_DISP_GLSL
#define TERRAIN_GEO_DISP_GLSL
#define GND_GEO ((int(scene.rm_perf.x) & 32768) != 0)
const float kGeoReach = 16.0;          // m from the eye; fading out over its last 6 m
const float kGeoAmp   = 1.4;           // x the displacement's height: rock and scree up to ~15 cm (1.6 stretched the scan down the risers more)
float g_geo_lmin = 0.0;                // the finest bake level the caller can hold (a vertex spacing: terrain_patch.vert)
float g_geo_share = 0.0;               // the ground pass: this pixel's rm_geo_share (terrain_rm_main_ground.glsl; the relief shadow's scale)

// How much of the relief is geometry here (0..1): the rock mask x the fade - 0 where there is none.
float rm_geo_share(vec2 wp, float t) {
    if (!GND_GEO || g_bake_t0 <= 0.0 || t > kGeoReach) return 0.0;
    float lf = max(log2(max(t / g_bake_t0, 1.0)), g_bake_lmin);
    float lc = min(lf + 3.0, g_bake_top), l0 = floor(lc);
    float span0 = float(kBakeSize) * kBakeTexel0 * exp2(l0);
    vec3 u0 = vec3(wp / span0, l0);
    if (textureLod(u_bake_m, vec3(wp / (float(kBakeSize) * kBakeTexel0 * exp2(floor(lf))), floor(lf)), 0.0).a < 0.995) return 0.0;
    vec2 n = textureLod(u_bake_n, u0, 0.0).rg * 2.0 - 1.0;
    float ny = sqrt(max(1.0 - dot(n, n), 0.0));
    float rockw = 1.0 - smoothstep(0.5, 0.8, ny);
    return smoothstep(0.08, 0.35, rockw) * (1.0 - smoothstep(kGeoReach - 6.0, kGeoReach, t));
}
// The relief as geometry at wp (m, >= 0), t from the eye. Read at no finer a level than g_geo_lmin (a coarse mesh gets
// the relief's average, not single texels: no lumps), nothing coarser than level 4 (texels of 12 cm: no stones left).
float rm_geo_disp(vec2 wp, float t) {
    float k = rm_geo_share(wp, t);
    if (k <= 0.0) return 0.0;
    float lf = max(max(log2(max(t / g_bake_t0, 1.0)), g_bake_lmin), g_geo_lmin);
    if (lf > 4.0) return 0.0;
    float l0 = floor(lf), f = lf - l0;
    float span0 = float(kBakeSize) * kBakeTexel0 * exp2(l0);
    float h = textureLod(u_bake_a, vec3(wp / span0, l0), 0.0).a;
    if (f > 0.02 && l0 < g_bake_top - 0.5) h = mix(h, textureLod(u_bake_a, vec3(wp / (span0 * 2.0), l0 + 1.0), 0.0).a, f);
    return h * kGndSsdmMax * kGeoAmp * k * (1.0 - smoothstep(3.0, 4.0, lf));
}
#endif
