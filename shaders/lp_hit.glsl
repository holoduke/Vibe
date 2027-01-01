// WHAT A RAY OF THE LIGHTING MET: the rays (dl_rays.glsl) with the hit's colour, normal and own light. One text for the
// lighting pass's bounce rays (deferred_lighting.frag) and the reflections' (refl_trace.comp, which defines
// VIBE_HIT_SURFACES before the include: what a mirror sees, hit_surface.glsl).
// Before the include: `scene` (scene_ubo.glsl), `topLevelAS`, `u_depth`.
#ifndef LP_HIT_GLSL
#define LP_HIT_GLSL
layout(set = 0, binding = 19) uniform sampler2D u_leaf_atlas;
#define LP_TEX_COUNT 99
layout(set = 0, binding = 27) uniform sampler2D u_lp_albedo[LP_TEX_COUNT];
// ---- True colour at a bounce / reflection hit (scene.lp_flags bit 8; light_port.cpp) ----
// The TLAS instances' materials table (rt.cpp: three vec4 a slot, the slot is the instance's
// custom index; the merged static castle carries a sentinel and its brush is primitive / 12),
// and the albedo textures, read at their smallest mip for a texture's mean colour.
struct LpMaterial { vec4 color; vec4 emissive; vec4 tex; };
layout(set = 0, binding = 25, std430) readonly buffer LpMaterials { LpMaterial lp_mats[]; };
#define VIBE_FOREST_SURFACES
#define LEAF_ATLAS u_leaf_atlas
#include "dl_rays.glsl"      // the leaf cards' cut-out, any_hit / closest_hit, pcg3d / rand, kVogel
vec3 lp_hit_albedo(vec3 guess) {
    if ((scene.lp_flags.x & 8) == 0 || g_rq_inst < 0 || g_rq_inst == scene.lp_flags.z) return guess;   // (the ground: the guess - its colour is the terrain shader's)
    int idx = (g_rq_inst == 0xFFFFFF) ? g_rq_prim / 12 : g_rq_inst;
    LpMaterial m = lp_mats[idx];
    if (forest_hit.w>=0.0) {
        vec3 rgb = forest_hit.rgb;
        float seasonSeed=forest_grove_seed>=-1.0 ? forest_grove_seed : m.emissive.w;
        if (forest_hit.w>0.5 && seasonSeed>=0.0) rgb = season_leaf(rgb,seasonSeed);
        return clamp(rgb,vec3(0.0),vec3(0.95));
    }
    vec3 c = m.color.rgb;
    int ti = int(m.tex.x + 0.5);
    if (m.tex.x >= 0.0 && ti < LP_TEX_COUNT) c *= textureLod(u_lp_albedo[nonuniformEXT(ti)], vec2(0.5), 14.0).rgb;
    return clamp(c, vec3(0.0), vec3(0.95));
}
#ifdef VIBE_HIT_SURFACES
#include "hit_surface.glsl"
// (a mirror's hit, `path` metres of sight away: the real picture there; anything else keeps the mean)
bool lp_mirror_albedo(vec3 rd, float path, out vec3 rgb) {
    rgb = vec3(0.0);
    if ((scene.lp_flags.x & 8) == 0 || g_rq_inst < 0 || g_rq_inst == 0xFFFFFF || g_rq_inst == scene.lp_flags.z || forest_hit.w >= 0.0) return false;
    LpMaterial m = lp_mats[g_rq_inst];
    return hit_surface(m.color.rgb, m.tex.x >= 0.0 ? int(m.tex.x + 0.5) : -1, rd, path, rgb);
}
#endif
vec3 lp_hit_normal(vec3 dir) {
    return ((scene.lp_flags.x & 8) != 0 && g_rq_ng_ok) ? g_rq_ng : -dir;
}
// The hit is the GROUND (its colour is the terrain shader's, not in the table): the bounce takes the land's mean
// colour - the same the land's flat bounce is made with (engine/sky_light.h ground_bounce). It was one of two
// guesses: a stone grey of albedo 0.5 for any ground above the castle's moat - a meadow threw as much light as a
// white wall, and grey. (Only with the ground's surface in the ray structure - mesh terrain: scene.lp_flags.z is -1
// with the default raymarched ground, which no ray hits; the guesses for low hits stay then.)
const vec3 kLandAlbedo = vec3(0.20, 0.23, 0.14);
bool lp_hit_ground() { return (scene.lp_flags.x & 8) != 0 && g_rq_inst == scene.lp_flags.z; }
// A self-lit hit (the table's colour.a: rt.cpp's full_emissive - a sign, a lamp's lens, a lit window band):
// its light as cube.frag draws it, colour x its texture's mean + emissive, unlit. False: a lit surface.
bool lp_hit_glow(out vec3 rad) {
    rad = vec3(0.0);
    if ((scene.lp_flags.x & 8) == 0 || g_rq_inst < 0 || g_rq_inst == scene.lp_flags.z) return false;
    LpMaterial m = lp_mats[(g_rq_inst == 0xFFFFFF) ? g_rq_prim / 12 : g_rq_inst];
    if (m.color.a < 0.5) return false;
    vec3 c = m.color.rgb;
    int ti = int(m.tex.x + 0.5);
    if (m.tex.x >= 0.0 && ti < LP_TEX_COUNT) c *= textureLod(u_lp_albedo[nonuniformEXT(ti)], vec2(0.5), 14.0).rgb;
    rad = c + m.emissive.rgb;
    return true;
}
#endif
