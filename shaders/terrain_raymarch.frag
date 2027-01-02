#version 460
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
// ONE source for two passes:
//   * terrain_raymarch.frag.spv - procedural ray-marched terrain (default)
//   * water.frag.spv            - water surface, compiled with -DVIBE_WATER=1
//     (see CMakeLists.txt). The two used to be ~3100-line near-copies;
//     the pass-specific parts are the VIBE_WATER blocks below.
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_nonuniform_qualifier : require      // (rock_pictures.glsl)
#extension GL_EXT_ray_query : require
#extension GL_EXT_control_flow_attributes : require   // ([[dont_unroll]]: loops that keep one copy of a large function in the code)
// [forest 2026-12-05] The ground pass proper shares its sun-shadow rays across each 2 x 2 quad of pixels
// (rm_rt_sun_shadow, RM_QUAD_SHARE): not in the bake, cache, low-resolution, water or hit builds.
#if !defined(VIBE_WATER) && !defined(VIBE_BAKE) && !defined(VIBE_MARCH_ONLY) && !defined(VIBE_LITE) && !defined(VIBE_WATER_PASS) && !defined(VIBE_HIT)
#define RM_QUAD_SHARE 1
#extension GL_KHR_shader_subgroup_ballot : require
#extension GL_KHR_shader_subgroup_quad : require
#extension GL_EXT_demote_to_helper_invocation : require      // (main: a pixel that is not the ground's stays for its quad's derivatives and traces nothing)
#endif
#include "depth_conv.glsl"
#include "water_overlay.glsl"
#define RM_ONE_COPY [[dont_unroll]]

// Procedural FBM heightfield ray-marched terrain — selectable alternate
// to the chunked rasterised terrain. Implements the technique from
// MiniMax-AI/skills shader-dev terrain-rendering reference: 2D Value
// Noise with analytical derivatives, FBM with derivative-erosion
// suppression, adaptive-step heightfield ray march, soft shadows,
// height/slope material blend, atmospheric extinction.
//
// Runs as a fullscreen triangle AFTER the rasterised cubes / castle /
// dyn-props have written depth. gl_FragDepth at the ray hit lets the
// rasterised geometry occlude correctly. Misses (sky) discard so the
// compose pass's sky still shows through.

layout(location = 0) in vec2 vNDC;
layout(location = 1) in vec4 vWNear;
layout(location = 2) in vec4 vWFar;

// Preserve the small reversed-Z value all the way to the perspective
// divide. Going through 1 - depth first quantizes distant pier faces.
vec3 rm_relative_from_depth(float rawDepth) {
#ifdef VIBE_REVZ
    vec4 p = mix(vWFar, vWNear, rawDepth);
#else
    vec4 p = mix(vWNear, vWFar, rawDepth);
#endif
    return p.xyz / p.w;
}
#ifdef VIBE_WATER
// Perspective-correct world position of the water surface at this
// pixel, output by water.vert from the actual plane mesh vertices.
// Replaces the per-frame inv(view_proj) reconstruction below — that
// was the source of the "water orientation drifts with camera" wobble.
layout(location = 3) in vec3 vWPos;
#endif /* VIBE_WATER */

layout(location = 0) out vec4 outColor;
#ifdef VIBE_MARCH_ONLY
// The low-resolution build (main: VIBE_MARCH_ONLY) writes the sun-shadow terms of its hit
// here: x self-shadow, y object shadow (both 0 lit .. 1 shadowed), z distance of the hit,
// w 1 = valid.
layout(location = 1) out vec4 outShadeLo;
#define outMotion outShadeLo.xy
#else
layout(location = 1) out vec2 outMotion;
#endif
#ifndef VIBE_WATER
// G-buffer dual writes (deferred migration). Raymarched terrain
// pixels carry material_id 8 = pre-shaded pass-through.
#else /* VIBE_WATER */
// G-buffer dual writes — Phase 2/5 of the deferred-render migration.
// Water pixels get material_id 7 so the deferred lighting pass sees the
// already-shaded water colour and passes it through unmodified.
#endif /* VIBE_WATER */
layout(location = 2) out vec4 outGBuffer0;
layout(location = 3) out vec4 outGBuffer1;

// Same push-constant layout as cube.frag's PushConstants. We use
//   mvp           — view_proj for gl_FragDepth at the hit point
//   model         — inverse(view_proj) for world-ray reconstruction
//   color.xy      — plateau centre (world XZ)
//   color.z       — plateau half-extent (m)
//   color.w       — plateau height
//   emissive.x    — march step factor (0.4..0.8)
//   tex_params.x  — march step count
//   tex_params.y  — shadow ray steps
//   tex_params.z  — march FBM octaves
//   tex_params.w  — normal FBM octaves
//   grass_params.x — fog strength multiplier (0 = off)
//   grass_params.y — relaxation flag (>0.5 = use relaxation step)
//   grass_params.z — fog god-ray flag (>0.5 = self-shadowed fog)
// The remaining fields are unused by this shader.
layout(push_constant) uniform PC {
    mat4 mvp;
    mat4 model;
    mat4 prev_mvp;
    vec4 color;
    vec4 emissive;
    vec4 tex_params;
    vec4 grass_params;
} pc;

// Heightmap delta texture (R32F). Stores `current_height -
// procedural_baseline_height` per cell, so sculpt edits + plateau
// noise + disk-loaded overlays appear on top of the shader's GLSL
// FBM. Uploaded once at level load and re-uploaded after sculpt /
// noise edits. World XZ → UV maps via the gameplay-plateau push
// constants (pc.color.xy = origin, pc.color.z is plateau-extent
// — we don't have the heightmap origin/side here, so use the well-
// known engine layout: terrain centred at origin, side = 2048 m).
layout(set = 0, binding = 8) uniform sampler2D u_terrain_height;
// FULL baked terrain height (NOT the delta) — the exact array the
// CDLOD mesh + physics are built from. The water path samples this in
// mesh-terrain mode so its shore / showthrough / reflection /
// self-shadow follow the real rasterised mesh surface with zero
// procedural FBM evaluation. Same dim+1 / 2048 m layout as binding 8.
layout(set = 0, binding = 17) uniform sampler2D u_terrain_height_full;
// Grass eligibility mask. R8 1024² covering the same 2048 m square as
// u_terrain_height. CPU-baked once at level load (presence + slope from
// the same FBM the GLSL terrain uses, then sample_terrain_height for an
// accurate slope finite-difference). Both this shader and
// grass_raymarch.frag sample binding 13 — single source of truth for
// "is there grass here", and avoids the per-step 9-cell noised() storm
// in the grass map() loop.
layout(set = 0, binding = 13) uniform sampler2D u_grass_mask;
// Depth pre-pass copy (objects, vegetation, rocks, castle): pixels they
// cover never need the terrain marched behind them.
layout(set = 0, binding = 27) uniform sampler2D u_prepass_depth;
// The stop depth (binding 75; state/plants_first.h, frame.cpp "Pass 0.1"): the pre-pass depth AND the small plants
// drawn before the ground - stones, flowers, ferns, the grass. Read by the hit search only: the ground and the
// water are not shaded under a plant. (Binding 27 stays without them: contact shadows, things under the water.)
layout(set = 0, binding = 75) uniform sampler2D u_stop_depth;
// The low-resolution march (binding 34, R32F): for each block of pixels, how far a ray can
// go before the ground comes near (terrain_rm_heightfield.glsl raymarch_lo).
layout(set = 0, binding = 34) uniform sampler2D u_march_lo;
// ... and the sun-shadow terms at those blocks' hits (binding 35, RGBA16F; see outShadeLo).
layout(set = 0, binding = 35) uniform sampler2D u_shade_lo;
#if defined(VIBE_GROUND) || defined(VIBE_WATER_PASS) || defined(VIBE_HIT) || defined(VIBE_LITE_WATER)
// The surface's hit, handed from the hit pass (VIBE_HIT) to the ground pass (VIBE_GROUND) and the
// water pass (VIBE_WATER_PASS) - binding 64, RGBA32F, written for every pixel by the hit pass;
// vk_engine/terrain_water_pass.cpp. y = 0: no surface (sky, or an object in front); y = 3: the
// ground, x = its distance. The water pass consumes the other positive kinds.
#include "water_hit.glsl"
layout(set = 0, binding = 64, rgba32f) uniform image2D u_water_hit;
#endif
#ifdef VIBE_HIT
#define RM_NO_SURFACE { imageStore(u_water_hit, ivec2(gl_FragCoord.xy), vec4(0.0)); return; }
#else
#define RM_NO_SURFACE discard
#endif
#ifndef VIBE_WATER
// The patch renderer's depth picture (binding 11, the low-resolution terrain's depth target, which
// is free while the patches are drawn): terrain_rm_heightfield.glsl rm_patch_hit.
layout(set = 0, binding = 11) uniform sampler2D u_patch_depth;
#endif
// Fog wisp pattern (R8 256², REPEAT). One textureLod() replaces the
// 3-octave noise2() weighted sum the fog density + godray probe
// loops used to compute per-tap. UV maps q→texture as `q / 16.0` so
// the texture tiles every 16 q-units (≈800 m of world space).
layout(set = 0, binding = 14) uniform sampler2D u_fog_wisp;
#ifndef VIBE_WATER
// Small-object (flowers / ferns / clutter rocks) sun shadow map, D32.
layout(set = 0, binding = 28) uniform sampler2DArray u_clutter_shadow;   // layer 0 = 64 m, 1 = 16 m near
// Smooth 3x3 PCF on one layer of the small-caster shadow map: the edge
// taps are weighted by the sub-texel position (4x4 fetches), so the
// result changes continuously across a texel instead of in texel-sized
// steps - without it close shadows look like stacked blocks.
float clutterOcc(vec2 uv, int layer, float zref) {
    vec2 st = uv * vec2(textureSize(u_clutter_shadow, 0).xy) - 0.5;
    ivec2 b = ivec2(floor(st));
    vec2 fr = st - vec2(b);
    float occ = 0.0;
    for (int y = -1; y <= 2; ++y) {
        float wy = (y == -1) ? 1.0 - fr.y : (y == 2 ? fr.y : 1.0);
        for (int x = -1; x <= 2; ++x) {
            float wx = (x == -1) ? 1.0 - fr.x : (x == 2 ? fr.x : 1.0);
            float zc = texelFetch(u_clutter_shadow, ivec3(b + ivec2(x, y), layer), 0).r;
            occ += (zc < zref) ? wx * wy : 0.0;
        }
    }
    return occ / 9.0;
}
#endif /* ! VIBE_WATER */
#include "terrain_rm_height_tex.glsl"   // sampleHeightDelta, meshHeight, meshNormal (shared with terrain_patch.vert)

// === The open sea's wave field ======================================
// (the sea's wave field - sea_map - is further down, after scene_ubo.glsl: it reads the scene buffer)

// raymarchMesh / raymarchReflectMesh / calcShadowMesh are defined
// after the Scene UBO block (they read scene.terrain_local_info.y for
// the air early-out) — see below, just after raymarchReflect().

// Sun shadow map (single-cascade ortho D32). Rendered each frame
// from the light's POV with castle, dyn-props and terrain chunks
// as casters. Sampled here for water-surface shadow occlusion.
layout(set = 0, binding = 7) uniform sampler2DShadow u_sun_shadow_map;

// TLAS — castle, dyn-props, terrain BLAS, etc. We fire shadow rays
// against it with cull-mask 0x02 so the terrain BLAS (instance
// mask 0x01) is excluded — terrain self-shadow is handled by
// calcShadow() against the FBM, and the rasterised terrain mesh sits
// below the BLAS detail anyway. With the mask, each ray only finds
// real dynamic-occluder hits (castle, boxes).
layout(set = 0, binding = 1) uniform RayScene { uvec2 sceneDeviceAddress; };
#define topLevelAS accelerationStructureEXT(sceneDeviceAddress)

// Materials buffer — same layout cube.frag reads. Path-traced GI on
// the raymarched terrain looks up the BRDF colour at each bounce hit
// from this buffer using the closest-hit's instance custom index
// (with the kStaticBlasSentinel branch for the merged static BLAS).
struct Material {
    vec4 color;
    vec4 emissive;
    vec4 tex;       // x: albedo idx, y: normal idx, z: uv scale, w: spare
};
layout(set = 0, binding = 2, std430) readonly buffer Materials {
    Material materials[];
};
// Sentinel matching kStaticBlasInstSentinel in src/engine/vk_engine/rt.cpp
// — the merged-static castle BLAS uses this in instanceCustomIndex; the
// shader recovers the per-brush material via primitive_id / 12.
const int kStaticBlasSentinel = 0xFFFFFF;
const int kCubeTrisPerBox     = 12;

bool leaf_card_hit(rayQueryEXT rq);   // defined after the texture arrays
// Leaf cards as solid cards for the rays traced while this is set (as in
// deferred_lighting.frag, settings 'foliage rays'): the search for a shadow's blocker and
// the single far shadow ray do not need the leaf texture asked at every card they cross.
bool g_rq_leaf_solid = false;
// [forest3 2026-12-06] This pixel is not the ground's (main, the ground build: demoted, it only keeps its quad's
// derivatives whole): it traces no ray. Before, such a pixel went on as the quad's helper and traced every ray set
// of the lighting from a place that is not on the ground - seen by nobody, paid in full.
bool g_rm_dead = false;
// This pixel is another build's (terrain_rm_main_ground.glsl): dropped, or - in a 2 x 2 quad that has one of ours - demoted.
#ifdef RM_QUAD_SHARE
#define RM_YIELD(mine_) { bool m_ = (mine_) && !g_rm_dead; \
    if (!(subgroupQuadBroadcast(m_, 0u) || subgroupQuadBroadcast(m_, 1u) || subgroupQuadBroadcast(m_, 2u) || subgroupQuadBroadcast(m_, 3u))) discard; \
    if (!m_) { g_rm_dead = true; demote; } }
#else
#define RM_YIELD(mine_) { if (!(mine_)) discard; }
#endif
// Leaf-coloured sun shadows (scene.lp_flags bit 4; as deferred_lighting.frag g_rq_leaf_tint):
// while set, a leaf lets 25 % of the light by in its own hue and g_rq_T keeps the product.
bool g_rq_leaf_tint = false;
vec3 g_rq_T = vec3(1.0);
bool leaf_tint_candidate(rayQueryEXT rq);   // defined after the texture arrays
// Mask 0x02 = "anything except the terrain BLAS instance".
bool any_hit_no_terrain(vec3 origin, vec3 dir, float t_max) {
    rayQueryEXT rq;
    rayQueryInitializeEXT(rq, topLevelAS,
                          gl_RayFlagsTerminateOnFirstHitEXT | (g_rq_leaf_solid ? gl_RayFlagsOpaqueEXT : 0u),
                          0x02, origin, 0.001, dir, t_max);
    while (rayQueryProceedEXT(rq)) {
        if (rayQueryGetIntersectionTypeEXT(rq, false) == gl_RayQueryCandidateIntersectionTriangleEXT &&
            (g_rq_leaf_tint ? leaf_tint_candidate(rq) : leaf_card_hit(rq))) rayQueryConfirmIntersectionEXT(rq);
    }
    return rayQueryGetIntersectionTypeEXT(rq, true) ==
           gl_RayQueryCommittedIntersectionTriangleEXT;
}

// Closest-hit variant for the PCSS blocker search — returns the hit
// distance so we can size the penumbra cone.
bool closest_hit_no_terrain(vec3 origin, vec3 dir, float t_max,
                            out float out_t, out float card_t) {
    card_t = t_max;
    rayQueryEXT rq;
    rayQueryInitializeEXT(rq, topLevelAS, g_rq_leaf_solid ? gl_RayFlagsOpaqueEXT : gl_RayFlagsNoneEXT,
                          0x02, origin, 0.001, dir, t_max);
    while (rayQueryProceedEXT(rq)) {
        if (rayQueryGetIntersectionTypeEXT(rq, false) == gl_RayQueryCandidateIntersectionTriangleEXT) {
            card_t = min(card_t, rayQueryGetIntersectionTEXT(rq, false));
            if (leaf_card_hit(rq)) rayQueryConfirmIntersectionEXT(rq);
        }
    }
    if (rayQueryGetIntersectionTypeEXT(rq, true) !=
        gl_RayQueryCommittedIntersectionTriangleEXT) {
        return false;
    }
    out_t = rayQueryGetIntersectionTEXT(rq, true);
    return true;
}

bool closest_hit_no_terrain(vec3 origin, vec3 dir, float t_max, out float out_t) {
    float unused;
    return closest_hit_no_terrain(origin, dir, t_max, out_t, unused);
}

// Closest-hit + material lookup (mask 0x10 — terrain BLAS skipped; was 0x02,
// the same set less the far small instances: rt.cpp kRtMaskGiRefl).
// Used by the path-traced GI loop to find castle / dyn-prop bounce
// hits and look up their albedo for the throughput tint, and by the
// water's reflection.
bool closest_hit_material_no_terrain(vec3 origin, vec3 dir, float t_max,
                                     out float out_t,
                                     out int out_inst,
                                     out int out_prim) {
    rayQueryEXT rq;
    rayQueryInitializeEXT(rq, topLevelAS, g_rq_leaf_solid ? gl_RayFlagsOpaqueEXT : gl_RayFlagsNoneEXT,
                          0x10, origin, 0.001, dir, t_max);
    while (rayQueryProceedEXT(rq)) {
        if (rayQueryGetIntersectionTypeEXT(rq, false) == gl_RayQueryCandidateIntersectionTriangleEXT &&
            leaf_card_hit(rq)) rayQueryConfirmIntersectionEXT(rq);
    }
    if (rayQueryGetIntersectionTypeEXT(rq, true) !=
        gl_RayQueryCommittedIntersectionTriangleEXT) {
        return false;
    }
    out_t   = rayQueryGetIntersectionTEXT(rq, true);
    out_inst = rayQueryGetIntersectionInstanceCustomIndexEXT(rq, true);
    out_prim = rayQueryGetIntersectionPrimitiveIndexEXT(rq, true);
    return true;
}

// Shadow-caster mask 0x01 — used FROM the GI bounce hit point on a
// castle / dyn-prop surface to test sun visibility. Includes the
// terrain BLAS (which IS marked 0x01) so a bounce hit deep in a
// valley is correctly shadowed by the surrounding terrain. NOT used
// for the primary terrain receiver shadow — that's the no-terrain
// mask above to avoid procedural-vs-BLAS LOD self-hits.
bool any_hit_shadow_caster(vec3 origin, vec3 dir, float t_max) {
    rayQueryEXT rq;
    rayQueryInitializeEXT(rq, topLevelAS,
                          gl_RayFlagsTerminateOnFirstHitEXT | (g_rq_leaf_solid ? gl_RayFlagsOpaqueEXT : 0u),
                          0x01, origin, 0.001, dir, t_max);
    while (rayQueryProceedEXT(rq)) {
        if (rayQueryGetIntersectionTypeEXT(rq, false) == gl_RayQueryCandidateIntersectionTriangleEXT &&
            leaf_card_hit(rq)) rayQueryConfirmIntersectionEXT(rq);
    }
    return rayQueryGetIntersectionTypeEXT(rq, true) ==
           gl_RayQueryCommittedIntersectionTriangleEXT;
}

// Build a cosine-weighted sample direction in the hemisphere around
// `n`. With this distribution the Lambertian estimator simplifies to
// `albedo * Li` per sample (the cos(θ) and BRDF/π factors cancel
// against the pdf), which matches cube.frag's GI formulation.
vec3 cos_hemi(float u1, float u2, vec3 n) {
    float r   = sqrt(u1);
    float phi = 6.28318530718 * u2;
    vec3  d   = vec3(r * cos(phi), sqrt(max(0.0, 1.0 - u1)), r * sin(phi));
    vec3 up_a = abs(n.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 t    = normalize(cross(up_a, n));
    vec3 b    = cross(n, t);
    return d.x * t + d.y * n + d.z * b;
}

// Sample-with-precomputed-basis variant. The tangent frame around `n`
// only depends on `n`, which is constant across an N-sample GI/AO
// loop — caller computes the basis once outside the loop and we
// avoid the cross+normalize+cross per sample.
vec3 cos_hemi_basis(float u1, float u2, vec3 n, vec3 t, vec3 b) {
    float r   = sqrt(u1);
    float phi = 6.28318530718 * u2;
    vec3  d   = vec3(r * cos(phi), sqrt(max(0.0, 1.0 - u1)), r * sin(phi));
    return d.x * t + d.y * n + d.z * b;
}

// Tiny xorshift32 hash — deterministic per-pixel jitter for the
// stratified shadow rays.
// Interleaved Gradient Noise — same dither pattern cube.frag uses
// for PCSS / RTAO. xorshift hashes (the previous rmRand) produce
// row-banding correlations that read as moving "lines in shadows"
// even with TAA. IGN is designed for stochastic rendering: low
// perceptual structure across pixels, well-distributed across the
// sample-index axis when you offset the input position.
float ignBase(vec2 p) {
    return fract(52.9829189 * fract(0.06711056 * p.x + 0.00583715 * p.y));
}
// PCG3D hash (Jarzynski & Olano 2020), same as deferred_lighting.frag.
// The previous IGN-based version put a sample's two coordinates on one
// 1D curve (diagonal hatching in penumbrae / AO) and lost float
// precision once the raw frame counter in seed.z grew large.
uvec3 rm_pcg3d(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return v;
}
float rmRand(uvec3 seed) {
    return float(rm_pcg3d(seed).x) * (1.0 / 4294967296.0);
}

// Scene UBO — same layout as cube.frag's binding 0. Only a handful of
// fields are read here (camera, sun, sky); the rest are unused.
layout(set = 0, binding = 32) uniform sampler2D u_cloud_shadow;   // sunlight through the cloud layer (clouds.comp)
#define CLOUD_SHADOW_MAP u_cloud_shadow
#include "scene_ubo.glsl"
#ifdef VIBE_HIT
#include "water_tiles.glsl"
#endif
#include "sky_light.glsl"       // the sky's light on a surface: ONE source for every lit shader
#include "surface_light.glsl"   // the formulas this ground and the deferred pass share: sun, shadow union, penumbra, sky, wet film
#include "tower_sun.glsl"
#include "tree_shadow.glsl"
#define WX_SHELTER_MAP                 // (scene binding 66: what is over the ground - weather_shelter.cpp)
#include "weather_surface.glsl"   // weather on surfaces over time: wetness, puddle level, streams (terrain_rm_main_gi.glsl)
#define VL_SET 0
#define VL_BINDING 65
#include "light_list.glsl"       // every local light near the player (lights.cpp): the ground's lamps (terrain_rm_main_gi.glsl)
#define FIRE_OCCLUDED any_hit_no_terrain
#include "fire_shadow.glsl"
#include "rain_light.glsl"       // the lamps mirrored in the wet ground (terrain_rm_main_gi.glsl), lit rain
#include "contact_shadow.glsl"   // (the ground's contact shadow against the pre-pass depth: terrain_rm_main_light.glsl)
// THE GROUND'S BOUNCE LIGHT FROM THE CACHE (2026-12-04; terrain_rm_main_gi.glsl): the world-space cache the objects'
// lighting pass keeps (radiance_cache.cpp; scene bindings 69..71 are its three buffers), with a salt of the
// ground's own - the ground's bounce light is not the objects' quantity. Only the ground pass proper: the
// first-start variant, the bake and the water passes trace as before or not at all.
#if defined(VIBE_GROUND) && !defined(VIBE_LITE) && !defined(VIBE_BAKE)
#define RM_GI_CACHE 1
#define IC_BIND_KEYS 69
#define IC_BIND_ACC  70
#define IC_BIND_RES  71
#define IC_SALT 4513u
#include "irradiance_cache.glsl"
#endif

#include "atmosphere.glsl"
#include "sun_horizon.glsl"

// After "Seascape" by Alexander Alekseev (TDM), shadertoy.com/view/Ms2SD1
// (CC BY-NC-SA 3.0): each octave is a sheet of sharp-crested waves made
// from |sin| and |cos| of a noise-bent coordinate, raised to a "choppy"
// power; two copies run against each other, and every octave is turned,
// 3.8x finer, 0.22x lower and a little less choppy than the last.
// Here it is evaluated on the water plane (metres) for the surface normal
// and the crest tint; an octave fades out where a pixel no longer resolves
// it (`foot`: metres per pixel there).
// The octave's coordinate comes in twice, for the same point: `uvn` for the noise lattice
// (with `cell0`, the lattice cell of the local origin) and `uvt` for the sines. Both are
// small numbers - see scene_ubo.glsl sea_a / sea_b: far from the world's origin the plain
// coordinate (up to 34 x the distance) left a float too few digits, and the surface cracked
// along the lattice.
float sea_hash(ivec2 c) {
    uvec2 q = uvec2(c & 4095);
    uint h = q.x * 1597334677u ^ q.y * 3812015801u;
    h *= 0x9E3779B1u; h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13;
    return float(h >> 8) * (1.0 / 16777216.0);
}
#include "corner_hash.glsl"
float sea_noise(vec2 x, ivec2 cell0) {
    vec2 fl = floor(x);
    vec2 f = x - fl;
    ivec2 c = ivec2(fl) + cell0;
    vec2 u = f * f * (3.0 - 2.0 * f);
    uvec2 X = uvec2(ivec2(c.x, c.x + 1) & 4095) * 1597334677u, Y = uvec2(ivec2(c.y, c.y + 1) & 4095) * 3812015801u;      // (sea_hash of the four corners)
    uvec4 h = (X.xyxy ^ Y.xxyy) * 0x9E3779B1u;
    h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13;
    return ch_mix(vec4(h >> 8) * (1.0 / 16777216.0), u);
}
float sea_octave(vec2 uvn, vec2 uvt, ivec2 cell0, float choppy) {
    vec2 uv = uvt + (sea_noise(uvn, cell0) * 2.0 - 1.0);
    vec2 wv  = 1.0 - abs(sin(uv));
    vec2 swv = abs(cos(uv));
    wv = mix(wv, swv, wv);
    return pow(1.0 - pow(wv.x * wv.y, 0.65), choppy);
}
// `p`: the point on the water, in metres FROM scene.sea_org.xy.
float sea_map(vec2 p, float tm, float foot) {
    float freq = 0.16, amp = 0.6, choppy = 4.0, wlen = 19.6, h = 0.0;
    vec2 uv = vec2(p.x * 0.75, p.y);
    for (int i = 0; i < 5; ++i) {
        float keep = 1.0 - smoothstep(0.25, 0.7, foot / wlen);
        if (keep <= 0.0) break;
        vec4  A = scene.sea_a[i];
        ivec2 N = ivec2(scene.sea_b[i].xy);
        vec2  lp = (uv + tm) * freq, lm = (uv - tm) * freq;
        float d = sea_octave(A.zw + lp, A.xy + lp, N, choppy) + sea_octave(A.zw + lm, A.xy + lm, N, choppy);
        h += d * amp * keep;
        uv = mat2(1.6, 1.2, -1.2, 1.6) * uv;
        freq *= 1.9; amp *= 0.22; wlen /= 3.8;
        choppy = mix(choppy, 1.0, 0.2);
    }
    return h;
}
layout(set = 0, binding = 31) uniform sampler2D u_sun_horizon;   // far-mountain sun shadow
// Atmosphere sky-view LUT (atmosphere.comp; GENERAL layout).
layout(set = 0, binding = 30) uniform sampler2D u_skyview;

// Material texture arrays (same set-0 slots as cube.frag): only the castle
// road cobbles are sampled here - the rest of this terrain is procedural.
const int kRmTextureCount = 99;   // = cube.frag kTextureCount
const int kRmMatRoad = 14;        // = cube.frag kMatRoad (PavingStones131)
const int kRmMatAsphalt = 32;     // the highway's asphalt (Asphalt031)
const int kRmMatGravel  = 33;     // its verge (Gravel040)
const int kRmMatVerge   = 94;     // ... and the soil beyond the gravel, with small stones and first tufts (grass_path_2)
layout(set = 0, binding = 3) uniform sampler2D u_albedo[kRmTextureCount];
layout(set = 0, binding = 4) uniform sampler2D u_normal[kRmTextureCount];
#define LEAF_ATLAS u_albedo[15]
#define VIBE_LEAF_TINT
#include "leaf_rt.glsl"
#undef VIBE_LEAF_TINT
// The hue of the sun the leaves let by, at this pixel (rm_rt_sun_shadow; luminance 1, white
// where no leaf was crossed).
vec3 g_rm_sun_tint = vec3(1.0);
// What Ray Reconstruction is told about this pixel (rr_guides.comp): the ground's colour without the light on it, and its normal. The light
// carries the rays' noise; told the lit colour, as it was until 2026-12-31, it took that noise for texture and kept it.
vec3 g_rr_albedo = vec3(-1.0), g_rr_normal = vec3(0.0, 1.0, 0.0);
#include "octa_normal.glsl"
// How far off the sun's blocker is, at this pixel (rm_rt_sun_shadow: the blocker search's mean
// distance, or -1 if unknown). The far ray computes its own sky loss.
// It says whether the shadow is a CANOPY that also covers the sky (terrain_rm_main_gi.glsl, the sky
// fill) or the shadow of something far off - a crag 50 m up the slope - that covers none of it.
float g_rm_block_t = -1.0;

#ifndef VIBE_WATER
// Slab-test ray vs AABB. Used to check sun occlusion through the voxel
// castle AABB (voxels aren't in the TLAS — see voxel_origin comment).
bool ray_aabb_hit(vec3 ro, vec3 rd, vec3 bmin, vec3 bmax) {
    vec3 inv = 1.0 / rd;
    vec3 a = (bmin - ro) * inv;
    vec3 b = (bmax - ro) * inv;
    vec3 lo = min(a, b);
    vec3 hi = max(a, b);
    float t0 = max(max(lo.x, lo.y), lo.z);
    float t1 = min(min(hi.x, hi.y), hi.z);
    return t1 > max(t0, 0.0);
}
#endif /* ! VIBE_WATER */
// Voxel brickmap atlas + shape directory. Shared with cube.frag at the
// same binding slots — both shaders live in the same descriptor set.
// Suffixed _w so glslang doesn't see a block-name conflict if both
// shaders ever end up linked into one compilation unit.
struct VoxBrickW { uint occ[128]; uint pal[1024]; };
layout(set = 0, binding = 24, std430) readonly buffer VoxBrickAtlas_w {
    VoxBrickW vox_bricks[];
};
layout(set = 0, binding = 25, std430) readonly buffer VoxShapeDir_w {
    uint vox_entries[];
};
const uint kVoxEmptyW = 0xFFFFFFFFu;

// Voxel brickmap DDA for water reflections. The voxel tower lives
// OUTSIDE the TLAS (it's a raster pipeline + per-pixel DDA), so the
// closest-hit ray queries on `topLevelAS` miss it entirely. This march
// gives the water reflection path a way to see the tower as a mirror
// reflection. Disabled gate (scene.voxel_origin.w < 0.5) so the whole
// feature is near-zero cost when no voxel shape is live.
bool water_vox_march(vec3 origin_w, vec3 dir_w, float t_max,
                     out float out_t, out uint out_pal) {
    out_t = t_max; out_pal = 0u;
    if (scene.voxel_origin.w < 0.5) return false;

    vec3 lo = origin_w - scene.voxel_origin.xyz;
    vec3 ld = dir_w;
    float vs = scene.voxel_dims.w;
    float bs = scene.voxel_grid.w;
    ivec3 brick_dim = ivec3(scene.voxel_grid.xyz + 0.5);
    ivec3 voxel_dim = brick_dim * 16;
    vec3  shape_max = scene.voxel_dims.xyz;

    vec3 invd = 1.0 / max(abs(ld), vec3(1e-20)) * sign(ld);
    vec3 a = (vec3(0.0) - lo) * invd;
    vec3 b = (shape_max - lo) * invd;
    vec3 lov = min(a, b);
    vec3 hiv = max(a, b);
    float t0 = max(max(lov.x, lov.y), lov.z);
    float t1 = min(min(hiv.x, hiv.y), hiv.z);
    if (t1 <= max(t0, 0.0)) return false;
    float t = max(t0, 0.0) + 1e-4;
    if (t >= t_max) return false;

    vec3  pe = lo + t * ld;
    ivec3 vc = clamp(ivec3(floor(pe / vs)), ivec3(0), voxel_dim - ivec3(1));
    ivec3 stp = ivec3(ld.x >= 0.0 ? 1 : -1,
                      ld.y >= 0.0 ? 1 : -1,
                      ld.z >= 0.0 ? 1 : -1);
    vec3 abs_inv = vec3(
        (abs(ld.x) > 1e-8) ? 1.0 / abs(ld.x) : 1e30,
        (abs(ld.y) > 1e-8) ? 1.0 / abs(ld.y) : 1e30,
        (abs(ld.z) > 1e-8) ? 1.0 / abs(ld.z) : 1e30);
    vec3 tDelta = vs * abs_inv;
    vec3 face = (vec3(vc) + max(vec3(stp), 0.0)) * vs;
    vec3 tMax = vec3(
        (ld.x != 0.0) ? (face.x - lo.x) / ld.x : 1e30,
        (ld.y != 0.0) ? (face.y - lo.y) / ld.y : 1e30,
        (ld.z != 0.0) ? (face.z - lo.z) / ld.z : 1e30);

    const int max_steps = 96;
    for (int i = 0; i < max_steps; ++i) {
        if (t > t_max) return false;
        if (any(lessThan(vc, ivec3(0))) ||
            any(greaterThanEqual(vc, voxel_dim))) return false;

        ivec3 bc = vc >> 4;
        int   dir_i = (bc.z * brick_dim.y + bc.y) * brick_dim.x + bc.x;
        uint  bp = vox_entries[dir_i];
        if (bp == kVoxEmptyW) {
            vec3 brickFace = (vec3(bc) + max(vec3(stp), 0.0)) * bs;
            vec3 bMax = vec3(
                (ld.x != 0.0) ? (brickFace.x - lo.x) / ld.x : 1e30,
                (ld.y != 0.0) ? (brickFace.y - lo.y) / ld.y : 1e30,
                (ld.z != 0.0) ? (brickFace.z - lo.z) / ld.z : 1e30);
            t = min(min(bMax.x, bMax.y), bMax.z) + 1e-4;
            vec3 pn = lo + t * ld;
            vc = ivec3(floor(pn / vs));
            face = (vec3(vc) + max(vec3(stp), 0.0)) * vs;
            tMax = vec3(
                (ld.x != 0.0) ? (face.x - lo.x) / ld.x : 1e30,
                (ld.y != 0.0) ? (face.y - lo.y) / ld.y : 1e30,
                (ld.z != 0.0) ? (face.z - lo.z) / ld.z : 1e30);
            continue;
        }
        ivec3 lv = vc & ivec3(15);
        int   li = (lv.z * 256) + (lv.y * 16) + lv.x;
        if ((vox_bricks[bp].occ[li >> 5] & (1u << (li & 31))) != 0u) {
            int word = li >> 2;
            int shift = (li & 3) * 8;
            out_pal = (vox_bricks[bp].pal[word] >> shift) & 0xFFu;
            out_t = t;
            return true;
        }
        if (tMax.x < tMax.y && tMax.x < tMax.z) {
            t = tMax.x; vc.x += stp.x; tMax.x += tDelta.x;
        } else if (tMax.y < tMax.z) {
            t = tMax.y; vc.y += stp.y; tMax.y += tDelta.y;
        } else {
            t = tMax.z; vc.z += stp.z; tMax.z += tDelta.z;
        }
    }
    return false;
}

// Standard exponential² distance fog. Returns 0..1 mix weight toward
// `distance_fog_color.rgb`. Caller does the actual mix so it can
// run AFTER all atmospheric / specular passes.
//   p_world: shaded point in world space
//   cam:     camera position
// The ground haze is tuned for the 1500 m seen from the ground. Beyond that
// (only reached from the air, looking down through thinner air) it grows slowly.
// And only the part of the ray inside the hazy air near the ground (2.5 km) counts:
// from high up most of the way down is through clear air.
// (ground_haze.glsl: shared with the lit geometry in deferred_lighting.frag)
#include "ground_haze.glsl"
float rm_haze_dist(float t) { return ground_haze_dist(t); }
// 0: the look of the land on the ground (occlusion terms, contrast curve). 1: its look from the air.
// By distance beyond the range of those terms - and by the camera's height, so that from the air
// the land right below is not a brighter, harder patch in the middle of the rest: the whole view
// goes from one look to the other between 250 and 1200 m up, and is one thing from there to space.
float rm_air_look(float t) {
    return max(smoothstep(1500.0, 3500.0, t), smoothstep(250.0, 1200.0, scene.camera_pos.y - scene.water_params.y));
}
float distanceFogAmount(vec3 p_world, vec3 cam) {
    float strength = scene.distance_fog_color.a;
    if (strength < 1e-3) return 0.0;
    float density   = clamp(scene.distance_fog_params.x, 0.0, 0.1);
    float start_d   = scene.distance_fog_params.y;
    float height_top = scene.distance_fog_params.z;
    float max_alpha  = scene.distance_fog_params.w;
    float d_cam = rm_haze_dist(length(p_world - cam));   // (from the air: less)
    float d_raw = max(0.0, d_cam - start_d);
    // Exp² falloff — natural-looking atmospheric fog. Cheaper than
    // Beer-Lambert with no visible difference at typical density.
    float dx = d_raw * density;
    float fog = 1.0 - exp(-dx * dx);
    if (height_top > 0.5) {
        // Optional height fog: thin out above height_top so mountain
        // peaks stay visible above the fog layer.
        float h_w = 1.0 - smoothstep(0.0, height_top, p_world.y);
        fog *= h_w;
    }
    return clamp(fog * strength, 0.0, max_alpha);
}

// Cheap directional sky model — horizon -> zenith ramp around the
// scene's sky colour, with a small sun-tinted lift near the horizon.
// Used as the "no-noise" reference for the GI softener and as the
// sample value for hemisphere rays that miss any occluder.
// Physical sky (sky-view LUT, scene binding 30) when sky_mode is on.
vec3 phys_sky(vec3 dir) {
    vec3 sun = normalize(scene.sun_direction.xyz);
    float elev = asin(clamp(dir.y, -1.0, 1.0));
    float az = 0.0;
    if (dot(dir.xz, dir.xz) > 1e-8 && dot(sun.xz, sun.xz) > 1e-8)
        az = acos(clamp(dot(normalize(dir.xz), normalize(sun.xz)), -1.0, 1.0));
    return textureLod(u_skyview, skyview_uv(elev, az), 0.0).rgb *
           scene.sun_color.rgb * scene.sun_color.a * scene.atmo_params.y;
}
vec3 sample_sky_atmosphere(vec3 dir) {
    if (scene.atmo_params.x > 0.5) return phys_sky(dir);
    float up = clamp(dir.y, 0.0, 1.0);
    vec3 horizon = scene.sky_color.rgb * 0.55 + scene.sun_color.rgb * 0.10;
    vec3 zenith  = scene.sky_color.rgb;
    return mix(horizon, zenith, sqrt(up));   // pow(up, 0.45) approx
}

// Sky sample WITH the sun halo — used for path-traced GI rays that
// miss into the open. A bounce ray that points near the sun should
// pick up the disk's intensity (that's a sun-direct contribution
// without firing a separate sun ray). The halo is bounded by the
// pow(8) cosine and the 0.08 multiplier so it doesn't spike on
// near-grazing samples; matches cube.frag's path-trace estimator.
vec3 sample_sky(vec3 dir) {
    if (scene.atmo_params.x > 0.5) return phys_sky(dir);
    vec3  L = normalize(scene.sun_direction.xyz);
    float up = clamp(dir.y, 0.0, 1.0);
    vec3 horizon = scene.sky_color.rgb * 0.55 + scene.sun_color.rgb * 0.10;
    vec3 zenith  = scene.sky_color.rgb;
    vec3 sky = mix(horizon, zenith, sqrt(up));   // pow(up, 0.45) approx
    // pow(x, 8) → 3 squarings instead of exp/log.
    float h1 = max(dot(dir, L), 0.0);
    float h2 = h1 * h1;
    float h4 = h2 * h2;
    float halo = h4 * h4;
    sky += scene.sun_color.rgb * scene.sun_color.a * 0.08 * halo;
    return sky;
}

#include "land_map.glsl"             // the land round about every 16 m, 8 km each way: heights, hollows and crests
#include "terrain_rm_noise_road.glsl"   // Noise, plateau weight, road distance
#include "road_paving.glsl"           // the castle road's paving colour (shared with the stone bridge's deck, cube.frag)
#include "terrain_rm_pebbles.glsl"   // Procedural pebbles, lake-bed stones, foam cells
#include "beach_profile.glsl"
#include "terrain_rm_heightfield.glsl"   // Terrain height (FBM + ground relief) and the ray march against it
#ifdef VIBE_WATER_PASS
#include "water_history.glsl"
#include "water_mirror.glsl"         // the water mirrors the last frame's picture
#endif
#include "dry_ground.glsl"           // the ground's colour from green land to desert
#include "snow_surface.glsl"         // lying snow: relief, edge, colour, glints
#include "terrain_rm_shading_helpers.glsl"   // Normal, terrain / grass shadows, road weights, ground material, reflection marches
#include "bruna_lake.glsl"
#include "noise_table.glsl"          // value noise from a table: the water's patterns
#include "bruna_lake_water.glsl"
#include "volcanic_ground.glsl"
#include "terrain_rm_ground_relief.glsl"   // the open ground close up: hummocks, worn earth, dry mud, mole hills, burrows, outcrops
#include "underwater.glsl"         // the light under water, the line where the surface cuts the lens
#include "terrain_rm_water.glsl"   // Water: flow, normals, foam pattern, ripples
#include "speedboat_hull.glsl"
#include "water_level.glsl"   // the water's level: the datum, the sea 1 m under it, the river falling between (wl_at)
#include "water_surf.glsl"    // the surf on the sea's beaches: fronts that shoal, break, run up the sand and drain back (su_at)
// The water's simulation (vk_engine/water_sim.cpp): the wind sea's FFT cascades, the ripple field.
layout(set = 0, binding = 87) uniform sampler2D u_sea_rocks;      // how far the nearest rock is, 0 .. 1 = 0 .. 8 m, over kSclRockMap (nature/sea_rocks.cpp)
layout(set = 0, binding = 51) uniform sampler2DArray u_ww_grad;
layout(set = 0, binding = 52) uniform sampler2DArray u_ww_disp;
layout(set = 0, binding = 53) uniform sampler2D u_ww_rip;
#define WW_GRAD u_ww_grad
#define WW_DISP u_ww_disp
#define WW_RIP u_ww_rip
#include "water_waves.glsl"   // the one set of wave functions every water body uses
// The local shallow-water solver round the camera (vk_engine/water_solver.cpp): its gradient, current and foam.
layout(set = 0, binding = 54) uniform sampler2D u_ws_r;
#define WS_TEX u_ws_r
#include "water_solver.glsl"
#include "ship_wake.glsl"
#include "water_relief.glsl"         // the stream's surface in relief: humps over stones, standing waves, pillows (wr_stream_surface)
#define SW_TERRAIN
#include "shore_wet.glsl"          // materials at the water: the wet band, wet albedo, growth, the bed's tint (water_wet.cpp)
#include "water_bed.glsl"          // the bed under the water from scanned sets (slots 43..46)
// The froxel fog volume's injected light (post_fx.cpp; as fx_fog.glsl reads it - last frame's,
// its view-projection pfx_trk.d.fog_vp): the light INSIDE clear water, terrain_rm_main_water.glsl.
layout(set = 0, binding = 57) uniform sampler3D u_wfx_inj0;
layout(set = 0, binding = 58) uniform sampler3D u_wfx_inj1;
// The sun's visibility at p (the fog's own shadow rays: trees, buildings, piers, the cloud shadow)
// and the local lights' light there (lamps, car beams; engine units). vis = 1, local = 0 where the
// volume has nothing.
float wfx_light(vec3 p, out vec3 local) {
    local = vec3(0.0);
    if (pfx_trk.d.fog2.w < 0.5) return 1.0;
    vec4 c = pfx_trk.d.fog_vp * vec4(p, 1.0);
    if (c.w < 1e-4) return 1.0;
    vec2 uv = clamp(c.xy / c.w * 0.5 + 0.5, vec2(0.0), vec2(1.0));
    float far_d = max(pfx_trk.d.fog1.w, 1.0);
    float dist = distance(p, pfx_trk.d.fog2.xyz);
    if (dist > far_d * 0.95) return 1.0;
    vec3 fc = vec3(uv, sqrt(clamp(dist / far_d, 0.0, 1.0)));
    vec4 v = (textureLod(u_wfx_inj0, fc, 0.0) + textureLod(u_wfx_inj1, fc, 0.0)) * 0.5;
    if (!(v.a > 1e-6)) return 1.0;
    vec3 X = v.rgb / v.a;
    float g = pfx_trk.d.fog0.w;
    float cs = dot(normalize(p - pfx_trk.d.fog2.xyz), normalize(scene.sun_direction.xyz));
    float ph = (1.0 - g * g) / (12.566371 * pow(max(1.0 + g * g - 2.0 * g * cs, 1e-4), 1.5));
    vec3 Sp = pfx_trk.d.fog0.rgb * ph;
    vec3 A = pfx_trk.d.fog1.rgb * (4.0 / 12.566371);
    const vec3 kL = vec3(0.2126, 0.7152, 0.0722);
    float vis = clamp(dot(X - A, kL) / max(dot(Sp, kL), 1e-6), 0.0, 1.0);
    local = max(X - A - Sp * vis, vec3(0.0)) * 4.0;
    return vis;
}
// The open sea's projected grid (water_grid.cpp; water_grid.vert): its depth picture - reversed,
// depth = kWgNear / distance along the view axis, 0 = no sea. The sea's hit along this pixel's ray
// (m), or -1. The picture is at the render size; this pass may run at a lower one, so the place is
// found by projecting the ray (pc.mvp: this frame's view-projection, as the grid's).
layout(set = 0, binding = 62) uniform sampler2D u_sea_grid;
const float kWgNear = 0.05;
float wg_hit(vec3 ro, vec3 rd) {
    vec4 c = pc.mvp * vec4(ro + rd, 1.0);
    if (c.w <= 1e-5) return -1.0;
    vec2 uv = c.xy / c.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return -1.0;
    ivec2 sz = textureSize(u_sea_grid, 0);
    float zg = texelFetch(u_sea_grid, clamp(ivec2(uv * vec2(sz)), ivec2(0), sz - 1), 0).r;
    if (zg <= 0.0) return -1.0;
    // BETWEEN the picture's texels (2026-12-01): the nearest texel alone gave every pixel that fell in it
    // one distance - a wave's face seen from the front, where the distance changes fast from texel to
    // texel, stood in flat patches with hard edges ("banding"). The stored value (near / distance) is
    // linear on the screen for a flat piece of surface, so the four texels round the place are blended -
    // where all four are sea and of about one distance (not across a crest's outline against far water).
    {
        vec2 f = uv * vec2(sz) - 0.5;
        ivec2 i0 = ivec2(floor(f));
        vec2 w = f - vec2(i0);
        float a = texelFetch(u_sea_grid, clamp(i0, ivec2(0), sz - 1), 0).r;
        float b = texelFetch(u_sea_grid, clamp(i0 + ivec2(1, 0), ivec2(0), sz - 1), 0).r;
        float c2 = texelFetch(u_sea_grid, clamp(i0 + ivec2(0, 1), ivec2(0), sz - 1), 0).r;
        float d = texelFetch(u_sea_grid, clamp(i0 + ivec2(1, 1), ivec2(0), sz - 1), 0).r;
        float lo = min(min(a, b), min(c2, d)), hi = max(max(a, b), max(c2, d));
        if (lo > 0.0 && hi < lo * 1.12) zg = mix(mix(a, b, w.x), mix(c2, d, w.x), w.y);
    }
    return (kWgNear / zg) / max(dot(vec3(pc.mvp[0][3], pc.mvp[1][3], pc.mvp[2][3]), rd), 1e-4);
}
// The foam's lift on the open sea (m, for the cascades' weight 1): up to water_grid.y where the
// two long cascades fold over (whitecaps), as water_grid.vert lifts the grid.
float wt_foam_lift(vec2 p, float foot) {
    if (scene.water_grid.y <= 0.0) return 0.0;
    float fold = 0.0;
    for (int i = 0; i < 2; ++i) {
        float L = scene.water_fft_L[i];
        float k = 1.0 - smoothstep(0.03, 0.12, foot / L);
        if (k > 0.001) fold += k * textureLod(u_ww_grad, vec3(p / L, float(i)), 0.0).z;
    }
    float f = clamp(fold, 0.0, 1.0);
    return scene.water_grid.y * f * f * (3.0 - 2.0 * f);      // (a rounded swelling, as water_grid.vert: the fourth power stood in points)
}
#include "terrain_rm_bake.glsl"   // The baked ground texture: its pictures and the read of them
#include "ground_sun_cache.glsl"  // the ground's cached sun visibility: still objects' shadows on far ground (ground_sun.cpp)
#include "ground_fx.glsl"         // the ground effects' block (ground_fx.cpp)
#include "terrain_canopy.glsl"
#include "ground_lsd.glsl"        // the far ground's colour of placed objects (terrain_rm_main_light.glsl)
#include "rock_breaker.glsl"      // the breaker pattern and the colour strip of steep rock, shared with the rock formations (terrain_rm_main_ground.glsl)
#include "mountain_face.glsl"     // a mountain's steep faces: the scanned walls' photographs on the slope itself
#include "terrain_rm_sun.glsl"

// The "first start" build of this shader (terrain_raymarch_lite.frag.spv). The full shader is so
// large that a graphics driver needs a minute or more to compile it the first time; the game
// does not wait for that. It starts on this build - the same ground, found by the same march,
// so everything standing on it is where it belongs - shaded in the simplest way (slope and
// height give the colour, sun and sky the light, flat water), and switches to the full shader
// the moment the driver has it ready (finish_terrain_raymarch_pipeline).
// (Also in the full build: the shading test's flat water. Not in the water-plane build, which must not write depth.)
#ifndef VIBE_WATER
void lite_out(vec3 p, vec3 col) {
    vec4 clip = pc.mvp * vec4(p, 1.0);
    gl_FragDepth = dz_cap(clip.z / max(clip.w, 1e-4), 0.999989);
    if (!FLAT_GROUND) col = mix(col, scene.distance_fog_color.rgb, distanceFogAmount(p, scene.camera_pos.xyz));
    outColor = vec4(col, 1.0);
    outGBuffer0 = vec4(clamp(col, vec3(0.0), vec3(1.0)), 8.0 / 255.0);
    outGBuffer1 = vec4(0.5, 0.5, 0.7, 0.0);
    vec4 prev_clip = pc.prev_mvp * vec4(p, 1.0);
    outMotion = (clip.w > 0.0 && prev_clip.w > 0.0)
        ? (clip.xy / clip.w - prev_clip.xy / prev_clip.w) * 0.5 - scene.restir_params.zw : vec2(0.0);
}
#endif

#ifdef VIBE_GROUND
#include "terrain_patch_grid.glsl"
#endif
#ifdef VIBE_LITE
#include "terrain_rm_lite.glsl"   // the first-start build: its own, small main()
#else
void main() {
    g_far_chart = scene.globe_info.x > 0.5;
    nf_setup();
    foot_bounds_init();      // footprints in the snow (winter)
#ifndef VIBE_WATER
    // Ray reconstruction: vWNear / vWFar (relative to the camera) were computed in the vert
    // shader (pc.model × ndc-near / ndc-far) and interpolated. Per
    // pixel we just need the homogeneous divide + subtract + normalize
    // — the matrix multiplies that used to dominate this stub are gone.
#else /* VIBE_WATER */
    // World position of the water surface at this pixel comes directly
    // from the rasterised plane's vertex interpolation (vWPos). The old
    // inv(view_proj) reconstruction (`pc.model * ndc...`) drifted by
    // µm-mm per frame as camera moved — the user saw this as the
    // shoreline orientation shifting with every camera move. Perspective-
    // correct interp of fixed vertex positions is bit-stable per camera
    // pose and matches the rasterised depth exactly. Ray dir & ray-t
    // are derived from (vWPos - camera) so reflection helpers below see
    // the same world geometry.
#endif /* VIBE_WATER */
#ifdef VIBE_BAKE
#include "terrain_rm_main_bake.glsl"
#else
    vec3 ro = scene.camera_pos.xyz;
#ifndef VIBE_WATER
    vec3 rd = normalize(vWFar.xyz / vWFar.w - vWNear.xyz / vWNear.w);
    ivec2 hit_pixel = ivec2(gl_FragCoord.xy);
#ifdef VIBE_REDUCED
    if (pc.emissive.x < 0.0) {
        hit_pixel = grid_sample();
        vec2 grid_ndc = (vec2(hit_pixel) + 0.5) * scene.viewport.zw * 2.0 - 1.0;
        vec4 ray = pc.model * vec4(grid_ndc, dz_buf(0.0), 1.0);
        rd = normalize(ray.xyz / ray.w);
    }
#endif
#else /* VIBE_WATER */
    vec3 _to_surf = vWPos - ro;
    vec3 rd = normalize(_to_surf);
#endif /* VIBE_WATER */

    // Water plane intersection FIRST — its `t` gives us a max distance
    // for the heightfield march: terrain past the water plane can't be
    // visible above water anyway (water is opaque-ish). Used as the
    // raymarch's t_max so far rays aren't wasted on terrain hidden
    // beneath water.
    bool water_on = scene.water_params.x > 0.5;
    float water_y = scene.water_params.y;
#ifndef VIBE_WATER
#if !defined(VIBE_WATER_PASS) && !defined(VIBE_GROUND)
    float t_water_plane = -1.0;
    if (water_on) t_water_plane = wl_plane(ro, rd, water_y);
    // THE EYE AT OR UNDER THE SURFACE (2026-12-25; underwater.glsl THE LENS). The level above is the still water's; round
    // the eye the waves' own height (water_swell.x) counts, and each pixel starts from its place on the lens: over the
    // surface it looks through the air and cannot meet the water going up, under it it cannot meet it going down.
    bool wt_lens_under = false, wt_lens_near = false; float wt_lens_h = 1.0;
#if !defined(VIBE_LITE) && !defined(VIBE_BAKE) && !defined(VIBE_MARCH_ONLY)
    if (water_on) {
        float lv = scene.water_params.y + scene.water_swell.x, up = ro.y - lv;
        wt_lens_near = abs(up) < 1.5 && scene.eye_water.y < 0.5;      // (not over a stream: that is found by its own search)
        wt_lens_h = uw_lens_height(up, ro.xz, rd, uw_unpack_slope(scene.water_body.w), scene.water_params.w);
        wt_lens_under = wt_lens_h < 0.0;
        if (wt_lens_near) {
            // (no still water ahead of this ray: wl_plane gives the datum then, and the sea lies a metre under that - between the still level and a crest the surface was
            //  looked for 0.75 m too high, and jumped into place the moment the eye sank under the still level, 2026-12-31)
            if (t_water_plane <= 0.0) water_y = scene.water_params.y + (!rm_far_chart() && brunaLakeZone(ro.xz) ? brunaLakeRise : scene.eye_water.x);
            if (wt_lens_under) {
                if (rd.y <= 0.0) t_water_plane = -1.0;
                else if (up > -1.0 || t_water_plane <= 0.0) t_water_plane = max(-up, 0.02) / max(rd.y, 1e-3);
            } else if (up < 0.0 && rd.y > 0.0) t_water_plane = -1.0;
            // (the eye itself is under already, this pixel's place on the lens is not: the water it looks down on begins there)
            else if (up <= 0.0 && rd.y < -1e-3) t_water_plane = kUwLens + max(wt_lens_h, 0.004) / -rd.y;
            else if (t_water_plane <= 0.0 && rd.y < -1e-3 && ro.y < water_y) t_water_plane = max(up, 0.02) / -rd.y;      // (a trough: the eye in the air under the still level)
        }
    }
#endif
    // From high up (flying out): the water plane is the local lake, not an ocean to
    // the horizon - beyond the landscape the planet itself is drawn (compose.frag).
    // (No further than the terrain march reaches: past that there is no shore to bound it,
    // and from above 1.5 km it was a pale disc of "sea" under the camera.)
    // (The cut comes in from the horizon: at 220 m it lies beyond it and closes in to the march's
    // range by 1200 m. It used to drop to that range the moment the camera passed 220 m - all
    // the sea between 23 km and the horizon turned into the far field's colour in one frame.)
    if (ro.y > 220.0 && t_water_plane > rm_far_limit(ro.y) * mix(3.0, 1.0, smoothstep(220.0, 1200.0, ro.y))) t_water_plane = -1.0;
#endif
#else /* VIBE_WATER */
    // Distance to the water plane is just |vWPos - camera|. Replaces the
    // analytic ray-vs-plane intersection (which was algebraically equal
    // but numerically drifted with inv_vp, same root cause as wpos drift).
    float t_water_plane = water_on ? length(_to_surf) : -1.0;
#endif /* VIBE_WATER */

    // Water-only mode: the mesh terrain path already rasterised the
    // ground (with depth) this frame, so we must NOT raymarch terrain
    // again — just produce the water surface. scene.terrain_local_info.x
    // is 1.0 when the engine runs this pass purely for water on top of
    // mesh terrain. t = -1 (no terrain hit) makes the resolve below
    // treat the water plane as the surface; non-water pixels discard,
    // letting the rasterised mesh show, and the water fragment's
    // gl_FragDepth (written at the water surface) is hardware depth-
    // tested against the mesh depth so hills correctly occlude water.
    // Skips the expensive terrain march entirely — only the water
    // plane + the existing full water shading (all styles, foam,
    // showthrough, reflection) run. Identical water to the FBM path.
#ifndef VIBE_WATER
    bool water_only = scene.terrain_local_info.x > 0.5;
#else /* VIBE_WATER */
    // This shader is ONLY ever bound by the rasterised water-plane
    // pipeline, so water-only is unconditional — the mesh terrain
    // already owns the ground this frame; we just shade water.
    bool water_only = true;
#endif /* VIBE_WATER */
#include "terrain_rm_main_march.glsl"
    // The FBM heightfield IS the mesh terrain (the CDLOD mesh is baked
    // from this exact noise), so the water's FBM-driven shore depth,
    // showthrough and reflection all agree with the rasterised ground.
    // We still run the real terrain march here so water shades ONLY
    // where it is genuinely the closest surface — identical cost and
    // behaviour to the proven-stable FBM path (no t=-1 overdraw TDR).
    // In water-only mode the FBM terrain itself is never SHADED (the
    // mesh owns the ground); terrain-hit pixels are discarded below so
    // the rasterised mesh shows through.
#include "terrain_rm_main_hit.glsl"

#ifndef VIBE_HIT
#include "terrain_rm_main_water.glsl"   // main(), continued: the water surface: waves, refraction, reflection, foam, the bed seen through it
#endif /* ! VIBE_HIT */
#endif /* ! VIBE_BAKE */
#if defined(VIBE_WATER_PASS) || defined(VIBE_HIT)
    discard;     // (a record without water cannot happen: the water's shading above returns)
#else

// The ground's material and its lighting are two files, each in two parts that are included
// in this order (RM_PART): the material's normal and heights (ground, 1), its colour (light, 2) -
// those two are skipped for a pixel that reads the baked ground texture, and are all the
// bake build runs -, then the sun's term (ground, 3) and the lighting (light, 4).
#define RM_PART 1
#include "terrain_rm_main_ground.glsl"   // main(), continued: the ground's material: road and path, the close-up detail, wetness
#undef RM_PART
#define RM_PART 2
#include "terrain_rm_main_light.glsl"   // main(), continued: the material's colour
#undef RM_PART
#ifdef VIBE_BAKE
    {
        // (steep goes by the LANDSCAPE's slope under the texel - a picture from above has too few texels
        //  down a wall -, not by the material's own normal: a pebble's or a clod's steep side made single
        //  texels unusable and left speckles and whole banks to the per-pixel path)
        // (the slope of the surface the patch mesh draws, over a metre or two texels)
        float land_ny = 2.0 * bake_le * inversesqrt(4.0 * bake_le * bake_le + dot(bake_sl, bake_sl));      // (terrain_rm_main_bake.glsl)
        // (round 6, 2026-12-12: the NEAR levels - texels under 10 cm - leave rocky ground steeper than ~44 degrees (texels stretched 1.4 x and more) to the per-pixel
        //  path, which lays the rock along the slope: a picture from above has 1 / ny too few texels down a slope, and its
        //  rock and scree were smeared and streaked down every rocky slope - the path debug view, VIBE_RM_SKIP=134217728,
        //  showed the streaks exactly where the bake was used. Further levels keep 53 degrees: their texels are small on the
        //  screen. VIBE_OLD_STEEP_DETAIL=1: 53 degrees everywhere.)
        float use_ny = ((scene.rm_perf.flags & 65536) == 0 && pc.model[0].z < 0.1) ? 0.72 : 0.6;
        bool use = land_ny > use_ny && !(water_on && pos.y < water_y + 0.05) && !(abs(pos.x) < 11.3 && abs(pos.z) < 11.3);
        // (VIBE_TEST_GROUND_VT=1, model[1].x: the far levels - texels of 0.96 m and more - tinted magenta)
        if (pc.model[1].x > 0.5 && pc.model[0].z > 0.9) mate = mix(mate, vec3(0.6, 0.0, 0.6), 0.6);
        mate *= 1.0 - 0.42 * g_wall_near;      // (grass and earth close under a wall: damp, and half the sky is rock - a bright rim of lawn ran along it)
        outColor = vec4(sqrt(clamp(mate, vec3(0.0), vec3(1.0))), clamp(g_gnd_ssdm_h / kGndSsdmMax, 0.0, 1.0));
        outMotion = nor.xz * 0.5 + 0.5;
        // (ground under the water: 0.5 - not for the ground pass, but the bed seen through the water
        //  reads it, so the bed under the shallows is the same material as the bank beside it)
        bool use_bed = !use && land_ny > 0.6 && water_on && pos.y < water_y + 0.05 && !(abs(pos.x) < 11.3 && abs(pos.z) < 11.3);
        // (2026-12-23: steeper than that, up to 60 degrees, the texel is good if it is read a level FINER, whose texels are half as
        //  long: terrain_rm_bake.glsl "A SLOPE IS READ A LEVEL FINER". 6 / 7: a step of the block compression's own.)
        bool use_fine = !use && land_ny > (pc.model[0].z < 0.1 ? 0.5 : 0.45) && (scene.rm_perf.flags & 65536) == 0 &&
                        !(water_on && pos.y < water_y + 0.05) && !(abs(pos.x) < 11.3 && abs(pos.z) < 11.3);
        // (2026-12-29: steeper still is good from far off - 5 / 7, terrain_rm_bake.glsl g_bake_face)
        bool use_far = !use && !use_fine && !(water_on && pos.y < water_y + 0.05) && !(abs(pos.x) < 11.3 && abs(pos.z) < 11.3);
        outGBuffer0 = vec4(hw_pave, sand_cov, hw_gloss, use ? 1.0 : (use_fine ? 6.0 / 7.0 : (use_far ? 5.0 / 7.0 : (use_bed ? 0.5 : 0.0))));
        outGBuffer1 = vec4(0.0);
    }
#else
#define RM_PART 3
#include "terrain_rm_main_ground.glsl"   // main(), continued: the sun on the surface
#undef RM_PART
#define RM_PART 4
#include "terrain_rm_main_light.glsl"   // main(), continued: direct light: the sun's shadows (terrain, objects, clutter), ambient occlusion, sky light
#undef RM_PART
#include "terrain_rm_main_gi.glsl"   // main(), continued: bounce light (path-traced GI), the lamps and other local lights, the final colour
#include "terrain_rm_main_fog.glsl"   // main(), continued: the ground fog (ray-marched) and the haze of distance
    // The castle floor brushes are 0.5 m thin slabs sitting ~5 cm above
    // plateau height. terrain_raymarch traces the FBM (which is mixed
    // to a flat plateau_height inside the plateau), and the marched hit
    // depth at a floor pixel is essentially equal to the floor brush's
    // rasterised depth — sub-pixel TAA jitter + float precision tips
    // the LESS_OR_EQUAL test one way or the other per frame, so the
    // raymarched ground colour bleeds through as "gray flicker on the
    // castle floor" when the camera moves. Discard inside the castle
    // footprint and let the cube floor brushes own those pixels. The
    // castle is centred at origin with half-extent cr = 11 m
    // (level.cpp); a small +0.05 margin matches the floor brush's
    // in_ext = cr*2 - 0.05 extent so the discard region exactly covers
    // the floor brush footprint.
    const float kCastleHalfExtent = 11.05;
    if (abs(pos.x) < kCastleHalfExtent && abs(pos.z) < kCastleHalfExtent) {
        discard;
    }

    // Write the hit-point depth so rasterised geometry that wrote
    // depth earlier in the same pass occludes the terrain correctly.
    // Cap below 0.9999 — the compose pass treats depth >= 0.99999 as
    // a sky pixel and paints `sample_sky(dir)`. For terrain hits past
    // ~800 m the projected depth crosses the threshold and compose
    // overwrites our colour with the skybox sampled below the horizon
    // (which is black for typical HDRIs). Result: distant raymarch
    // terrain renders as pure black. Capping keeps compose's sky-
    // detection from misfiring on far terrain hits.
#ifdef VIBE_WATER
    // Terrain branch is DEAD in water.frag (water_only is forced true →
    // discarded long before here). `clip` is still needed by the motion
    // block below, but we deliberately write NO gl_FragDepth anywhere in
    // this shader so it is not depth-replacing — the rasterised water
    // plane's hardware depth is used as-is (pixel-exact shoreline).
#endif /* VIBE_WATER */
    vec4 clip = pc.mvp * vec4(pos, 1.0);
#ifndef VIBE_WATER
    gl_FragDepth = dz_cap(clip.z / max(clip.w, 1e-4), 0.999989);
#endif /* ! VIBE_WATER */

    // Distance fog — final atmospheric mix, after all the other
    // shading, GI, water, volumetric fog and grass-shadow work.
    {
        float fa = distanceFogAmount(pos, scene.camera_pos.xyz);
        col = mix(col, scene.distance_fog_color.rgb, fa);
    }
#if !defined(VIBE_WATER)
    // (VIBE_RM_SKIP views of the material, unlit - to compare the baked ground texture with the per-pixel
    //  path, VIBE_TERRAIN_BAKE=0. Every bit is taken: 256 + 262144 = 262400 the albedo (x 2), + 8192 =
    //  270592 the normal, + 4096 = 266496 asphalt share, sand cover, gloss)
    if (RMDBG(256) && RMDBG(262144))
        col = RMDBG(4096) ? g_dbg_mat : RMDBG(8192) ? g_dbg_nor * 0.5 + 0.5 : g_dbg_mate * 2.0;
#endif
#ifdef VIBE_REDUCED
    if (pc.emissive.x < 0.0) {
        outColor = vec4(col, clamp(g_gnd_ssdm_h / kGndSsdmMax, 0.0, 1.0));
        outMotion = vec2(min(t, 65504.0), 0.0);
        return;
    }
#endif
    outColor = vec4(col, 1.0);
#ifndef VIBE_WATER
    outGBuffer0 = vec4(clamp(col, vec3(0.0), vec3(1.0)), 8.0 / 255.0);
    // (.b: 0.7 = the full-resolution ground, plus how far the material stands out of it - the
    //  screen-space displacement reads it there: shaders/ssdm_ground.frag)
    outGBuffer1 = vec4(0.5, 0.5, 0.7 + 0.3 * clamp(g_gnd_ssdm_h / kGndSsdmMax, 0.0, 1.0), 0.0);
    // (.a 1/3: colour and normal are the ground's own - the guides of rr_guides.comp; nothing else reads them of a lit material)
    if (g_rr_albedo.x >= 0.0) {
        outGBuffer0.rgb = clamp(g_rr_albedo, vec3(0.02), vec3(1.0));
        outGBuffer1.xy = octa_encode(g_rr_normal);
        outGBuffer1.a = 1.0 / 3.0;
    }
#else /* VIBE_WATER */
    // G-buffer pass-through. Water is already fully shaded; material_id 7
    // tells the deferred lighting pass to use albedo unmodified.
    outGBuffer0 = vec4(clamp(col, vec3(0.0), vec3(1.0)), 7.0 / 255.0);
    outGBuffer1 = vec4(0.5, 0.5, 0.2, 0.0);   // placeholder normal+rough
#endif /* VIBE_WATER */
    // Screen-space motion vector for TAA. World position is stationary
    // — only the camera moves — so prev_uv comes from prev_view_proj
    // applied to the same world hit point. Without this, TAA cannot
    // reproject and per-frame PCSS / fog jitter shows up as moving
    // square dither artefacts.
    {
        // clip-space derivation (resolution-independent) — see the
        // matching block in the water branch above.
        vec4 prev_clip = pc.prev_mvp * vec4(pos, 1.0);
        if (clip.w > 0.0 && prev_clip.w > 0.0) {
            vec2 cur_uv  = clip.xy      / clip.w      * 0.5 + 0.5;
            vec2 prev_uv = prev_clip.xy / prev_clip.w * 0.5 + 0.5;
            outMotion = (cur_uv - prev_uv) - scene.restir_params.zw;
        } else {
            outMotion = vec2(0.0);
        }
    }
#endif /* ! VIBE_BAKE */
#endif /* ! VIBE_WATER_PASS && ! VIBE_HIT */
}
#endif /* ! VIBE_LITE */
