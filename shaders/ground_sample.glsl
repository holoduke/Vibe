// Ground under a mesh. Shared by large formations, vegetation and scattered stones.
#ifndef GROUND_SAMPLE_GLSL
#define GROUND_SAMPLE_GLSL
#include "ground_cover.glsl"

layout(set = 0, binding = 46) uniform sampler2DArray u_gp_bake_a;    // (terrain_rm_bake.glsl u_bake_a / _n / _m)
layout(set = 0, binding = 47) uniform sampler2DArray u_gp_bake_n;
layout(set = 0, binding = 48) uniform sampler2DArray u_gp_bake_m;

// The baked ground's material at the ground point under `wp`, `dist` from the eye (the level
// goes by the distance, as terrain_rm_bake.glsl rm_bake_fetch). False: not readable there.
bool gp_bake(vec3 wp, float dist, bool detail, bool rock, out vec3 alb, out float h, out vec3 n, out float land) {
    land = 1.0;
    alb = vec3(0.0); h = 0.5; n = vec3(0.0, 1.0, 0.0);
    float t0 = gfx.paste.y;
    if (t0 <= 0.0) return false;
    float lf = max(log2(max(dist / t0, 1.0)), gfx.paste.z);
    // Rocks stay in view beyond the near cache. Use only layers that
    // actually exist, including when the optional far cache is disabled.
    // (the last two layers are the ground before the feet: terrain_rm_bake.glsl kBakeFine)
    float top = rock ? float(textureSize(u_gp_bake_m, 0).z - 3) : 6.0;
    if (!rock && lf > top) return false;
    lf = min(lf, top);
    float l0 = floor(lf), f = lf - l0;
#ifdef VIBE_METAL
    float span0 = 1024.0 * 0.0075 * exp2(l0);              // (kBakeSize x kBakeTexel0, terrain_rm_bake.glsl)
#else
    float span0 = 2048.0 * 0.0075 * exp2(l0);              // (kBakeSize x kBakeTexel0, terrain_rm_bake.glsl)
#endif
    // The textures repeat. Fade to the coarser tile before the fine one wraps.
    float edge = max(abs(wp.x - scene.camera_pos.x), abs(wp.z - scene.camera_pos.z)) / span0;
    if (edge > 0.94 || (edge > 0.47 && l0 >= top)) return false;
    if (l0 < top) f = max(f, smoothstep(0.43, 0.47, edge));
    vec3 u0 = vec3(wp.xz / span0, l0);
    vec3 u1 = vec3(u0.xy * 0.5, l0 + 1.0);
    if (f >= 1.0) { u0 = u1; f = 0.0; }
    bool dual = f > 0.02;
    // The red channel is the asphalt share. Keep paving and paint off roadside rocks.
    vec3 surface = textureLod(u_gp_bake_m, u0, 0.0).rga;
    if (dual) surface = mix(surface, textureLod(u_gp_bake_m, u1, 0.0).rga, f);
    if (rock && surface.x > 0.02) { land = 0.0; return false; }
    // At a partially invalid texel, keep the known sand fraction out of the fallback.
    land = 1.0 - surface.y * surface.z;
    if (surface.z < 0.995) return false;
    vec4 a = textureLod(u_gp_bake_a, u0, 0.0);
    if (dual) a = mix(a, textureLod(u_gp_bake_a, u1, 0.0), f);
    alb = a.rgb * a.rgb;
    h = a.a;
    if (detail) {
        vec2 nn = textureLod(u_gp_bake_n, u0, 0.0).rg;
        if (dual) nn = mix(nn, textureLod(u_gp_bake_n, u1, 0.0).rg, f);
        nn = nn * 2.0 - 1.0;
        n = normalize(vec3(nn.x, sqrt(max(1.0 - dot(nn, nn), 0.04)), nn.y));
    }
    return true;
}
// The ground lies flat, a stone's side stands up: read straight below, one patch of soil is drawn out into stripes all the way down.
// Only at the foot (over 0) is it the ground's own detail; higher up (over 1) its mean over the stone's size (m). For gp_bake's dist.
float gp_stone_dist(float dist, float size, float over) { return max(dist, gfx.paste.y * 80.0 * size * over); }
// Only its height (0 .. 1: the share of kGndSsdmMax the ground is raised by), at the level gp_bake begins with. < 0: not readable there.
float gp_height(vec3 wp, float dist) {
    float t0 = gfx.paste.y;
    if (t0 <= 0.0) return -1.0;
#ifdef VIBE_METAL
    float l = floor(max(log2(max(dist / t0, 1.0)), gfx.paste.z)), span = 1024.0 * 0.0075 * exp2(l);
#else
    float l = floor(max(log2(max(dist / t0, 1.0)), gfx.paste.z)), span = 2048.0 * 0.0075 * exp2(l);
#endif
    if (l > 6.0 || max(abs(wp.x - scene.camera_pos.x), abs(wp.z - scene.camera_pos.z)) > 0.43 * span) return -1.0;
    return textureLod(u_gp_bake_a, vec3(wp.xz / span, l), 0.0).a;
}

#endif
