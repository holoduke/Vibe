// terrain_geo_disp.glsl - THE ROCKY GROUND'S RELIEF AS GEOMETRY ROUND THE EYE (2026-12-12, agent "ground", rounds 4 and 5
// of "the open ground close up"; docs/ARCHITECTURE.md). The owner: "rocky ground needs REAL relief like the cobblestones".
// OFF by default (scene rm_perf.x bit 32768: VIBE_GROUND_GEO=1 on) - see the docs for why and how it compares.
//
// rm_patch_height (terrain_rm_heightfield.glsl) adds rm_geo_disp to the ground within kGeoReach of the eye on rocky
// ground: the patch mesh's vertices stand on it (terrain_patches.cpp splits steep nodes to 3 - 12 cm apart) and the hit
// pass puts every pixel on it - one height function for both, so no seam. Only upward (the RT shadow's rule: the base
// BLAS lies under the drawn surface). World-anchored, so nothing swims as the eye moves. Two sources:
//   * moderate rocky slopes, where the baked ground texture has texels (terrain_rm_bake.glsl): its displacement height
//     (u_bake_a.a - the rock / scree scans laid on the slope's plane, the same texels its colour and normal come from);
//   * faces the bake has none for (steeper than ~53 degrees: its use flag): the rock layer's own height map (slot 45),
//     laid on the slope's plane exactly as the ground pass lays its colour (rm_slope_proj, the same scale and shift as
//     terrain_rm_main_ground.glsl "GROUND LAYERS"), read at the displaced point (one fixed-point step), raised by 1 / ny
//     so that it stands kGeoFaceAmp out of the face.
// SHAPE (round 5 - round 4's read single texels and made needles): never finer than 3 cm texels (or the caller's vertex
// spacing / pixel), and a soft minimum with the same height four times coarser + kGeoSlack: what stands out of its
// surroundings narrower than that is rounded off, wider stones and ledges keep their height.
// Needs u_bake_a / u_bake_n / u_bake_m, kBake*, g_bake_t0 / g_bake_lmin / g_bake_top (terrain_rm_bake.glsl in the
// terrain's passes; terrain_patch.vert declares its own), u_normal[], meshNormal.
#ifndef TERRAIN_GEO_DISP_GLSL
#define TERRAIN_GEO_DISP_GLSL
#include "road_at.glsl"      // (rm_at, rm_slope_proj: the rock layer laid as the ground pass lays it)
#define GND_GEO ((int(scene.rm_perf.x) & 32768) != 0)
const float kGeoReach   = 16.0;        // m from the eye; fading out over its last 6 m
const float kGeoAmp     = 1.0;         // x the baked displacement's height (round 4: 1.4 - needles)
const float kGeoSlack   = 0.30;        // (of the height's 0..1) how far a point may stand over the 4x coarser height before it is rounded off
const float kGeoFaceAmp = 0.10;        // m out of a steep face at the rock's highest
const int   kGeoRock    = 45;          // the rock layer (terrain_rm_main_ground.glsl kGlRock)
float g_geo_fp    = 0.0;               // the caller's finest footprint (m): the patch vertex shader's vertex spacing x 2
float g_geo_share = 0.0;               // the ground pass: this pixel's rm_geo_share (the relief shadow's scale)
// (g_geo_skip: terrain_rm_heightfield.glsl, which uses it before this file is included)

float rm_geo_fade(float t) { return 1.0 - smoothstep(kGeoReach - 6.0, kGeoReach, t); }
float rm_geo_smin(float a, float b, float k) { float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0); return mix(b, a, h) - k * h * (1.0 - h); }

// The bake's use flag (0..1) and its rock mask at wp: how much of the relief is the bake's here.
float rm_geo_share(vec2 wp, float t) {
    if (!GND_GEO || g_geo_skip || g_bake_t0 <= 0.0 || t > kGeoReach) return 0.0;
    float lf = max(log2(max(t / g_bake_t0, 1.0)), g_bake_lmin);
    float lu = floor(lf);
    float use = smoothstep(0.95, 0.995, textureLod(u_bake_m, vec3(wp / (float(kBakeSize) * kBakeTexel0 * exp2(lu)), lu), 0.0).a);
    if (use <= 0.0) return 0.0;
    float l0 = floor(min(lf + 3.0, g_bake_top));
    vec2 n = textureLod(u_bake_n, vec3(wp / (float(kBakeSize) * kBakeTexel0 * exp2(l0)), l0), 0.0).rg * 2.0 - 1.0;
    float ny = sqrt(max(1.0 - dot(n, n), 0.0));
    return use * smoothstep(0.08, 0.35, 1.0 - smoothstep(0.5, 0.8, ny)) * rm_geo_fade(t);
}
float rm_geo_bake_at(vec2 wp, float l) {
    float l0 = floor(l), f = l - l0;
    float span0 = float(kBakeSize) * kBakeTexel0 * exp2(l0);
    float h = textureLod(u_bake_a, vec3(wp / span0, l0), 0.0).a;
    if (f > 0.02 && l0 < g_bake_top - 0.5) h = mix(h, textureLod(u_bake_a, vec3(wp / (span0 * 2.0), l0 + 1.0), 0.0).a, f);
    return h;
}
// The rock layer's height (0..1) at p on the plane(s) n lays it on, mip lod.
float rm_geo_rock_at(vec3 p, vec3 n, float lod) {
    vec2 u0, u1; float w1; vec4 k0, k1;
    rm_slope_proj(p, n, u0, u1, w1, k0, k1);
    RmAt A = rm_at(u0 * 0.36 + vec2(5.3, 1.7), lod);
    float h = 0.0;
    for (int i = 0; i < A.n; ++i) h += textureLod(u_normal[kGeoRock], A.uv[i], lod).a * A.w[i];
    if (w1 > 0.02) {
        RmAt B = rm_at(u1 * 0.36 + vec2(5.3, 1.7), lod);
        float h1 = 0.0;
        for (int i = 0; i < B.n; ++i) h1 += textureLod(u_normal[kGeoRock], B.uv[i], lod).a * B.w[i];
        h = mix(h, h1, w1);
    }
    return h;
}
// The steep faces' share at wp (0..1; n_c: the landscape's normal there) - where the bake has nothing.
float rm_geo_face_share(vec2 wp, float t, out vec3 n_c) {
    n_c = vec3(0.0, 1.0, 0.0);
    if (!GND_GEO || g_geo_skip || t > kGeoReach) return 0.0;
    n_c = meshNormal(wp);
    float w = 1.0 - smoothstep(0.62, 0.80, n_c.y);
    return w > 0.0 ? w * rm_geo_fade(t) : 0.0;
}

// The bake's part at wp, kA its share there (rm_geo_share).
float rm_geo_disp_bake(vec2 wp, float t, float kA) {
    float d = 0.0;
    if (kA > 0.0) {
        float fp = max(g_geo_fp, t * 2.0 * scene.viewport.w);       // (m: never finer than the vertices or the pixels)
        float lf = max(max(max(log2(max(t / g_bake_t0, 1.0)), g_bake_lmin), log2(max(fp / kBakeTexel0, 1.0))), 2.0);
        if (lf < 4.5) {
            float hf = rm_geo_bake_at(wp, lf), hc = rm_geo_bake_at(wp, min(lf + 2.0, g_bake_top));
            float h = rm_geo_smin(hf, hc + kGeoSlack, 0.12);
            d = max(h, 0.0) * kGndSsdmMax * kGeoAmp * kA * (1.0 - smoothstep(4.0, 4.5, lf));
        }
    }
    return d;
}
// The relief as geometry at wp (m, >= 0), t from the eye, hb the ground's height there without it. The steep faces'
// part only where the geometry is placed (RM_GEO_HEIGHT: the patch vertices and the hit pass - the ground pass reads the
// point the hit pass found; in its big variants that part, inlined at every height call, ran the compiler out of ids).
float rm_geo_disp(vec2 wp, float t, float hb) {
    if (!GND_GEO || g_geo_skip || t > kGeoReach) return 0.0;
    float kA = rm_geo_share(wp, t);
    float d = rm_geo_disp_bake(wp, t, kA);
#ifdef RM_GEO_HEIGHT
    float fp = max(g_geo_fp, t * 2.0 * scene.viewport.w);
    vec3 n_c;
    float kB = rm_geo_face_share(wp, t, n_c) * (1.0 - smoothstep(0.0, 0.3, kA));
    if (kB > 0.01) {
        float ts = float(textureSize(u_normal[kGeoRock], 0).x);
        float lod = log2(max(fp * 0.36 * ts, 1.0)) + 1.0;
        float up = kGeoFaceAmp / max(n_c.y, 0.35);
        vec3 p = vec3(wp, hb);
        float h = 0.0;
        for (int it = 0; it < 2; ++it) {           // (at the displaced point: the ground pass lays the colour there)
            float hf = rm_geo_rock_at(p, n_c, lod);
            float hc = it == 1 ? rm_geo_rock_at(p, n_c, lod + 2.0) : hf;
            h = max(rm_geo_smin(hf, hc + kGeoSlack, 0.12) - 0.35, 0.0) / 0.65;
            p.y = hb + h * up * kB;
        }
        d += h * up * kB;
    }
#endif
    return d;
}
// The baked colour averaged over a few cm (a side's tone: terrain_rm_main_ground.glsl).
vec3 rm_geo_bake_tone(vec2 wp, float t) {
    float l = min(max(log2(max(t / g_bake_t0, 1.0)), g_bake_lmin) + 3.0, g_bake_top), l0 = floor(l);
    vec3 a = textureLod(u_bake_a, vec3(wp / (float(kBakeSize) * kBakeTexel0 * exp2(l0)), l0), 0.0).rgb;
    return a * a;
}
#endif
