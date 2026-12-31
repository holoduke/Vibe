#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_ray_query : require
#extension GL_EXT_control_flow_attributes : require   // ([[dont_unroll]])
#define RM_ONE_COPY [[dont_unroll]]   // (a loop that keeps one copy of a big function: terrain_raymarch.frag)
#extension GL_ARB_conservative_depth : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
// (VIBE_VEG_ONLY: every pixel of this build is a plant or its rock, bark or card, drawn by veg.vert)
#if defined(VIBE_VEG_MESH) && !defined(VIBE_VEG_ONLY)
#define VIBE_VEG_ONLY 1
#endif
#include "depth_conv.glsl"
#include "wheel_blur.glsl"

// Conservative depth KEPT despite shell-mapping silhouette.
//
// cube.vert now extrudes SPOM wall faces outward by kShellThickness
// (4 cm) along their per-face normals; the raster face is therefore
// at the OUTER edge of the brick shell band. The SSDM block below
// either:
//   * Discards (gl_FragDepth = 1.0, the far plane -- ALWAYS > raster)
//     when the parallax-march brick top doesn't reach this fragment
//     -- this is the silhouette path, sky shows past the brush.
//   * Writes the parallax-hit surface depth, which lies AT or INSIDE
//     the raster face (the march walks inward from the raster peak),
//     so the depth is ALWAYS >= gl_FragCoord.z.
// Both branches honour `depth_greater`, so the driver can keep early-Z
// on cube.frag enabled -- the single biggest GPU win found by the last
// perf review (cube.frag was running on every fragment that the depth
// pre-pass should have culled). The user opted in to shell-mapping
// silhouette but we don't have to pay 0.5-1 ms of early-Z loss for it.
// Mesh bins and distant cards use hardware depth. Only relief cards export depth.
#if defined(VIBE_VEG_MESH) || defined(VIBE_VEG_FLAT_CARD)
layout(early_fragment_tests) in;
#define CUBE_SET_DEPTH(value)
#else
#define CUBE_SET_DEPTH(value) gl_FragDepth = (value)
#ifdef VIBE_REVZ
layout(depth_less) out float gl_FragDepth;         // (it only ever moves away from the eye; reversed depth: depth_conv.glsl)
#else
layout(depth_greater) out float gl_FragDepth;
#endif
#endif

layout(location = 0) in vec3 vNormal;
// flat — see cube.vert for the rationale (these are push-constant values
// that must not perspective-interpolate; the vTexParams.x precision drift
// was silently enabling texture sampling when textures were "off").
layout(location = 1) flat in vec3 vColor;
layout(location = 2) in vec3 vWorldPos;
layout(location = 3) flat in vec4 vEmissive;
layout(location = 4) in vec2 vUv;
#ifdef VIBE_VEG_CARD
// Material 5 in veg.vert uses this tuple even with the LOD debug tint.
// Make the material known here so other mesh finishes can be eliminated.
const vec4 vTexParams = vec4(-1.0, -1.0, 1.0, 0.0);
#elif defined(VIBE_VEG_ONLY)
// veg.vert writes one of three tuples: none, bark (16) or rock (7). Saying so here lets every other mesh finish
// (roads, people, cabins, ships, paint) drop out of this build: compile time (2026-12-25).
layout(location = 5) flat in vec4 vTexParamsIn;
#define vTexParams (vTexParamsIn.x > 12.0 ? vec4(16.0, 16.0, 0.55, 0.0) : vTexParamsIn.x > 3.0 ? vec4(7.0, 7.0, 0.22, 0.0) : vec4(-1.0, -1.0, 1.0, 0.0))
#elif defined(VIBE_SKIN_ONLY)
// The skinned bodies (cube_skin.vert) are people (player_body.cpp: atlas 19, marker -8, .w within +-0.5) and sharks (sharks.cpp).
layout(location = 5) flat in vec4 vTexParamsIn;
#define vTexParams (vTexParamsIn.x > 0.0 ? vec4(19.0, -8.0, vTexParamsIn.z, min(vTexParamsIn.w, 0.0)) : vec4(-1.0, -17.0, vTexParamsIn.z, -1.0))
#else
layout(location = 5) flat in vec4 vTexParams;  // x: albedo idx, y: normal idx,
                                               // z: uv scale,
                                               // w: 0 = world-space triplanar
                                               //    1 = object-space triplanar
#endif
layout(location = 6) in vec3 vObjectPos;
layout(location = 7) in vec3 vObjectNormal;
layout(location = 8) in vec4 vPrevClip;  // prev_view_proj × prev_model × local_pos
// Pre-extrusion shell base. For SPOM wall brushes cube.vert pushes the
// rasterised vertex out by kShellThickness along the per-face normal;
// vShellBase carries the original (un-extruded) world position. The
// SSDM block uses dot(vWorldPos - vShellBase, geometric_normal) to read
// the shell thickness at this fragment (constant under uniform
// extrusion -- gives us a "how much shell band exists here" scalar so
// the parallax-march hit can be classified brick vs sky). For non-
// extruded fragments (floors, terrain, non-SPOM brushes, dyn props)
// vShellBase == vWorldPos, the dot product is 0, and the shell test is
// a no-op.
layout(location = 9) in vec3 vShellBase;
#if defined(VIBE_OBJECT_ONLY) || defined(VIBE_SKIN_ONLY) || defined(VIBE_TERRAIN_ONLY) || defined(VIBE_PART_BATCH)
const vec4 vVegInfo = vec4(0.0);      // (only veg.vert says otherwise)
#else
layout(location = 10) flat in vec4 vVegInfo;
#endif
layout(location = 0) out vec4 outColor;
// Per-pixel screen-space motion vector — current_uv minus prev_uv. Dynamic
// surfaces get correct reprojection because cube.vert applied prev_model
// (DynRender::prev_world × scale for dyn boxes; current model for static
// brushes / camera-attached viewmodel / sub-pixel particles). Future SVGF
// pass reads motion_vec_image_ + uses this delta to walk into history.
layout(location = 1) out vec2 outMotion;
// G-buffer outputs (Phase 2 of the deferred-render migration).
//   GBuffer0 RGBA8        : albedo.rgb + material_id.a (id / 255)
//   GBuffer1 R10G10B10A2  : octahedral_normal.rg + roughness.b + metallic.a
// Cube.frag writes both alongside the existing forward output. Phase 3
// will introduce a separate lighting pass that reads these; Phase 4
// strips the forward lighting block here.
//
// Material IDs: 0 = stone/brick (default), 1 = wood, 2 = metal,
//               3 = terrain, 4 = grass, 5 = emissive/sky-debug.
// Coarse — refined per-material in Phase 5 when terrain gets its own
// slot in the lighting branch.
layout(location = 2) out vec4 outGBuffer0;
layout(location = 3) out vec4 outGBuffer1;

// Octahedral normal encoding (Meyer et al. 2010). Stable, branchless,
// fits a unit normal into vec2 of [0,1] with ~10-bit precision per
// component — enough for diffuse, no banding under our materials.
#include "octa_normal.glsl"

#include "scene_ubo.glsl"
#include "tower_sun.glsl"
#include "lighting_budget.glsl"
#include "tree_shadow.glsl"
#include "veg_leaf.glsl"
#include "rock_sdf.glsl"

// Half-rate shadow producer output, sampled when terrain_local_info.z
// is on. linear_sampler_ → bilinear interpolation across the 4 nearest
// half-res texels is the "bilateral" part of this minimum-viable upsample.
layout(set = 0, binding = 18) uniform sampler2D u_shadow_lr;

// SVGF temporal accumulator history (Session 2). Ping-pong pair: on
// frame F, cube.frag reads from binding (20 + ((F+1) & 1)) and writes
// to binding (20 + (F & 1)). Race-free under kFrameOverlap == 2 — F's
// write target was last touched by F-2, which is retired by the F-1
// fence the CPU waits on before recording F. .rgb = accumulated
// irradiance, .a = M-count [1..kSvgfMmax] for the EMA weight.
layout(set = 0, binding = 20, rgba16f) uniform image2D u_svgf_hist0;
layout(set = 0, binding = 21, rgba16f) uniform image2D u_svgf_hist1;

// Distance-based sample LOD. fragments within lod_near get full samples;
// fragments past lod_far drop to a single ray. Standard "RT becomes a luxury
// at distance" trick used in commercial engines.
int lod_samples(int requested, float dist) {
    float lod_t = clamp((dist - scene.rt_lod.x) /
                        max(0.001, scene.rt_lod.y - scene.rt_lod.x), 0.0, 1.0);
    int n = int(round(mix(float(requested), 1.0, lod_t)));
    return max(1, n);
}

layout(set = 0, binding = 1) uniform RayScene { uvec2 sceneDeviceAddress; };
#define topLevelAS accelerationStructureEXT(sceneDeviceAddress)

struct Material {
    vec4 color;
    vec4 emissive;
    vec4 tex;       // x: albedo idx, y: normal idx, z: uv scale, w: spare
};
layout(set = 0, binding = 2, std430) readonly buffer Materials {
    Material materials[];
};

// ---- Voxel building (Session B) ----
// Brick atlas + shape directory shared with voxel.frag. cube.frag's
// inline-RT shadow + GI rays DDA-march these to occlude / colour-bleed
// the procedural voxel tower. Layout MUST match voxel_world.h /
// voxel.frag exactly.
struct VoxBrick { uint occ[128]; uint pal[1024]; };
layout(set = 0, binding = 24, std430) readonly buffer VoxBrickAtlas {
    VoxBrick vox_bricks[];
};
// Flat global directory: all shapes' entries concatenated. cube.frag only
// tests the MAIN voxel shape (the static tower) for inline-RT shadows + GI,
// and its directory lives at offset 0, so this shader can read
// `vox_entries[dir_i]` directly without a per-shape base offset.
layout(set = 0, binding = 25, std430) readonly buffer VoxShapeDir {
    uint  vox_entries[];
};
const uint kVoxEmpty = 0xFFFFFFFFu;

// Bound texture arrays (must match kTextureCount on the C++ side).
const int kTextureCount = 98;     // +1 for kTexProcGrass (slot 12); 55, 56: the MetaHuman identities (vk_engine.h kTexMetaHuman); 57, 58, 59: the shopping centre (kTexMall: granite, atlas, brand atlas)
// Procedurally-baked terrain material slots (see bake_terrain_materials
// in world.cpp). Must match kTexRock/.. in vk_engine.h.
const int kMatRock  = 7;
const int kMatGrass = 8;
const int kMatDirt  = 9;
const int kMatSand  = 10;
const int kMatSnow  = 11;
const int kMatRoof  = 13;   // ambientCG RoofingTiles012A (castle roofs)
const int kMatRoad  = 14;   // ambientCG PavingStones131 (castle road)
layout(set = 0, binding = 3) uniform sampler2D u_albedo[kTextureCount];
layout(set = 0, binding = 4) uniform sampler2D u_normal[kTextureCount];
#define LEAF_ATLAS u_albedo[15]
#include "leaf_rt.glsl"
// Pre-baked heightmap sun-shadow texture (R8, 0 = lit, 255 = shadowed).
// Sampled here as a distance fallback for terrain self-shadow — the
// BLAS holds the full heightmap detail, so RT shadow rays from a low-
// LOD rasterised surface false-hit BLAS peaks the raster missed. The
// bake was traced against the heightmap directly so it matches the
// rasterised LOD surface at distance with no false hits.
layout(set = 0, binding = 6) uniform sampler2D u_terrain_shadow;
// Sun shadow map (single-cascade ortho, rendered each frame from the
// sun's POV with castle / dyn-props / terrain as casters). 1024² over
// ~120m world half = ~12cm per texel close to the camera. We sample
// this for terrain receivers within the shadow map's frustum — much
// sharper than the bake's 1m texels.
layout(set = 0, binding = 7) uniform sampler2DShadow u_sun_shadow_map;

// Brick (slot 1) parallax-occlusion displacement. Sampled by the SPOM
// path below for albedo_idx == 1 (castle walls). Other materials don't
// have a height map and skip the parallax march entirely.
// SPOM (parallax-occlusion) displacement map array. cube.frag picks the
// right entry per fragment via height_idx_for_albedo() below; non-SPOM
// materials skip the parallax march entirely. Order MUST match the
// spom_height_textures_ array on the host (vk_engine.h). Slot [4] is the
// stylized-grass1 height for the kTexGrass / grass-band terrain
// material -- sampled in cube.frag's is_terrain block for SPOM-style
// pixel displacement AND in terrain_tess.tese for vertex displacement.
layout(set = 0, binding = 12) uniform sampler2D u_height[6];

// Grass eligibility mask (RG8). Same binding as in grass_raymarch.frag /
// terrain_raymarch.frag / water.frag -- the descriptor set layout
// already publishes this slot. R = paint mask (0 = no grass, 1 = full),
// G = slope clamp. cube.frag samples it in the is_terrain block to
// approximate grass-cast shadow on the ground by walking a few short
// steps along the sun's XZ direction and accumulating mask coverage.
layout(set = 0, binding = 13) uniform sampler2D u_grass_mask;
// Absolute terrain heightmap (R32F, same as terrain.vert binding 17).
layout(set = 0, binding = 17) uniform sampler2D u_heightmap_full;

// Terrain aux bake (AAA Phases 4/5): R = curvature (0.5 flat, <0.5
// concave gully, >0.5 convex ridge), G = sky visibility (horizon AO).
// 1024² over the 2048 m world, baked at load from the heightmap.
layout(set = 0, binding = 26) uniform sampler2D u_terrain_aux;

// ReSTIR GI reservoirs must match the layout in render/restir.cpp
// (std430, 48 bytes per pixel). Index by pix.y * render_w + pix.x.
struct Reservoir {
    vec3  sample_dir;   // surface normal N of the writing pixel
    vec3  radiance;     // temporally-accumulated GI radiance
    float W;
    float w_sum;
    uint  M;            // sample count (0 = invalid / never written)
    uint  pad;          // session 5: floatBitsToUint(cam_dist) of the
                        //   writing surface — used for depth-aware
                        //   disocclusion (reject reprojected/neighbour
                        //   samples whose surface is at a different
                        //   distance, i.e. a different object).
};
// Bindings 15/16 alias the SAME physical buffer, which holds THREE
// per-pixel reservoir regions (a ring). cube.frag selects the region
// by frame parity (see kResRingBase below): write region frame%3,
// read region (frame+2)%3. This makes prev/cur a genuine ping-pong
// with NO descriptor swap and is race-free under kFrameOverlap==2
// (see the restir.cpp file header for the proof). Both declarations
// omit readonly/writeonly so the compiler can't assume non-aliasing.
layout(set = 0, binding = 15, std430) buffer ReservoirPrev {
    Reservoir r[];
} u_reservoir_prev;
layout(set = 0, binding = 16, std430) buffer ReservoirCur {
    Reservoir r[];
} u_reservoir_cur;

// Map an albedo texture index to a SPOM material slot (or -1 for "no
// parallax"). Keep in sync with vk_engine.h's spom_height_textures_
// allocation order.
int height_idx_for_albedo(int a) {
    if (a == 1) return 0;   // Bricks078         — castle outer walls
    if (a == 4) return 1;   // PaintedBricks001  — keep walls
    if (a == 8) return 4;   // stylized-grass1 (kTexGrass / grass band).
                            // Used by the in-terrain SPOM pixel-displacement
                            // path inside the is_terrain block, NOT by the
                            // outer SPOM brush path (terrain bypasses that
                            // path via the is_terrain gate -- terrain uses
                            // its own splat-aware march, see below).
    // Floor tiles (courtyard): their slabs are 0.5 m thin, so parallax on
    // the SIDE faces showed depth past the slab - the brush path only
    // allows these on up-facing faces (see spom_path).
    if (a == 5) return 2;   // Tiles130
    if (a == 6) return 3;   // Tiles074
    return -1;
}

// Push constants — match cube.vert's PC layout exactly. Fragment shader
// only reads `model` (for the brush's world center + per-axis size used
// by the SPOM silhouette test); the rest are unused here but the layout
// must mirror the vertex shader because both stages share the range.
#ifdef VIBE_PART_BATCH
// cube_batch.frag / cube_gbuf_batch.frag: the batched mesh parts (part_batch.glsl) - `pc` is the part's record.
#define PART_BATCH_IN_PLACE 1
#include "part_batch.glsl"
layout(location = 11) flat in uint vPartInst;
#else
#define PC_MVP pc.mvp
layout(push_constant) uniform PC {
    mat4 mvp;
    mat4 model;
    mat4 prev_mvp;
    vec4 color;
    vec4 emissive;
    vec4 tex_params;
    // Already inside the shared push range (other shaders use it);
    // cube.frag just hadn't declared it. For terrain colour draws:
    //   .x = sand ripple scale, .y = grass line scale.
    vec4 grass_params;
} pc;
#endif

#include "cube_surface_helpers.glsl"   // Texturing helpers: triplanar sampling, terrain / mesh parallax (tpom_*, pom_*), grass blade shadow, army paint, roughness table
#include "road_mesh.glsl"     // asphalt on a mesh: the ground's road surface, in world space (material 16)
#define GRAVEL_FRAGMENT
#include "northbank_gravel.glsl"
#include "road_paving.glsl"   // the castle road's paving colour: the stone bridge's deck (cube_main_surfaces.glsl), as the ground's road
#include "cube_noise_rays.glsl"   // Noise + random, ray-query helpers (any_hit*), sky sampling, voxel tower DDA
#include "cube_wall_relief.glsl"   // Castle wall box relief (br_*): solidity margin, exit, open-air probe, silhouette clip
#include "volcanic_rock.glsl"
#include "rock_form.glsl"   // Rock formations (rf_*): the landscape's rock scan on a mesh, its colour; used in cube_main_surfaces.glsl
#include "water_course.glsl"   // the stream's surface (wc_stream_surface): a rock standing in water is wet below its waterline
#include "shore_wet.glsl"     // materials at the water (sw_*): the wet band, growth and tint on every mesh at the water - before the G-buffer write
#include "shore_tidal.glsl"   // the tidal zone on rock at the sea (sw_tidal: wrack, green weed, barnacles, lichen, rock pools)
#include "ground_fx.glsl"      // the ground's object effects block (scene binding 60: ground_fx.cpp)
#include "ground_paste.glsl"   // meshes pasted into the ground at their contact line (gp_*): used after cube_main_surfaces.glsl
#include "crater_cut.glsl"     // a bomb's crater through paving that is a mesh (2026-12-04): the same pixels as cube_depth.frag drops
#include "rock_breaker.glsl"   // the rock kit's bake, the breaker pattern, the colour strip by altitude (rk_*): the rock branch of cube_main_surfaces.glsl
#include "interior_window.glsl"   // the room behind a window, by arithmetic (the tower's panes)
#define FG_SURFACE
#include "sky_light.glsl"
#include "facade_glass.glsl"      // a curtain wall: mullions, spandrels and panes on one quad (texture index -92 .. -95)
#include "media_wall.glsl"        // a wall of light: what moves on it, drawn by the wall itself (texture index -96 .. -99)
#include "people.glsl"         // skinned characters: regions, the look block, skin / hair materials (people_surface; the skinned branch of cube_main_surfaces.glsl)
#include "shark_skin.glsl"     // the shark's skin (normal index -17; vk_engine/sharks.cpp)
#include "car_plate.glsl"
#include "car_rain.glsl"
#include "metal_finish.glsl"   // brushed steel, a vessel's jacket and paint (texture index -21 .. -25), the launch apron's soot
#include "gse_kit.glsl"         // the launch site's instruments and fittings: their atlas (binding 68), painted steel, fasteners (texture index -26 .. -29)
#include "thatch_finish.glsl"   // a straw roof: stalks, cut ends, the eave's hanging stalks (texture index -30 .. -32)
#include "skin_finish.glsl"     // the story lizard's skin, its eye, its field stone (texture index -34 .. -36)
#include "cabin_finish.glsl"       // the old cabin: weathered boards, wood indoors, rusted sheet, forged iron, its printed sheet, cloth, enamel (texture index -80 .. -86)
#include "timber_finish.glsl"      // weathered timber: the pier, the harbour's jetties (texture index -77)
#include "forecourt_finish.glsl"   // the service station's painted steel, moulded plastic, cloth, concrete (texture index -73 .. -76)
#include "wreck_finish.glsl"       // the scrapyard's old paint, rusted sheet and oily concrete (texture index -40 .. -43)
#include "ship_paint.glsl"
#include "bridge_finish.glsl"   // the interchange's cast concrete and galvanised steel (texture index -71, -72)
#include "tunnel_finish.glsl"   // a road tunnel's enamelled panels and its cast vault (texture index -88, -89)
#include "tunnel_stone.glsl"    // its portal's weathered granite (-91)
#include "nuke_finish.glsl"     // the power station's world-space weathering on its concrete / cladding (texture slots 63, 64)
#include "naval_finish.glsl"    // the cargo ship's paint, deck and antifouling (texture slots 80 .. 83)
// (set by the surface branches for the paste below: the material's own height 0..1 where it
//  knows one (-1: taken from the colour), a rock (its ground line, metres))
float g_gp_h = -1.0;
bool  g_gp_self_rock = false;
float g_gp_rock_above = 1e9;
float g_gp_share = 0.0;          // the ground's share at the pixel (its roughness)
float g_rf_rough = 1.0;          // a rock formation's detail roughness close by (x the surface's)
// These are the exact push constants of draw_vegetation. Exposing them
// here lets the compiler remove non-vegetation material paths.
#if defined(VIBE_VEG_MESH) || defined(VIBE_VEG_CARD)
#define DRAW_GRASS vec4(1.0, 1.0, 1.0, -1.0)
#elif defined(VIBE_SKIN_ONLY)
#define DRAW_GRASS vec4(pc.grass_params.xyz, 0.0)      // (.w: 0 or a face's shapes, never a mesh's -1)
#else
#define DRAW_GRASS pc.grass_params
#endif
// Plants and skinned bodies carry none of the kits' materials - walls with relief, rock formations, banks, windows with a room behind
// them. The compiler does not see that from the few values their markers can have, and kept a third of a plant's shader for it.
#if defined(VIBE_VEG_ONLY) || defined(VIBE_SKIN_ONLY)
#define KIT_BUILD false
#else
#define KIT_BUILD true
#endif
// A plant of the GPU's (vegetation.cpp says 1; a mesh's own .x is its relief, -1 .. 0: castle_mesh.cpp mesh_part_consts).
#if defined(VIBE_OBJECT_ONLY) || defined(VIBE_SKIN_ONLY) || defined(VIBE_TERRAIN_ONLY)
#define GPU_PLANT false
#else
#define GPU_PLANT (DRAW_GRASS.x > 0.5)
#endif
vec2 rook_finish(float id) {
    if (id == 1.0) return vec2(.37,0);
    if (id == 2.0) return vec2(.30,.73);
    if (id == 3.0) return vec2(.26,.82);
    if (id == 5.0) return vec2(.29,.77);
    return vec2(.48,0);
}

// The generated tube carries a circle and longitudinal distance in the
// rest pose. Differentiate the circle, not atan across its wrap. The tangent
// follows the moving wood and the normal map stays in the same frame.
vec3 veg_bark_surface(vec3 ring, vec3 dx, vec3 dy, vec3 px, vec3 py, inout vec3 n) {
    vec2 around = vec2(-ring.y,ring.x) * (0.15915494 / max(dot(ring.xy,ring.xy),0.01));
    vec2 uv = vec2(atan(ring.y,ring.x)*0.15915494, ring.z);
    vec2 gx = vec2(dot(around,dx.xy), dx.z);
    vec2 gy = vec2(dot(around,dy.xy), dy.z);
    vec3 wood = textureGrad(u_albedo[16],uv,gx,gy).rgb;
    vec3 bump = nm_unpack(textureGrad(u_normal[16],uv,gx,gy).rgb);
    vec3 t = (px*gy.y - py*gx.y) * sign(gx.x*gy.y - gx.y*gy.x);
    t -= n * dot(t,n);
    t *= inversesqrt(max(dot(t,t),1e-25));
    // Increasing azimuth goes from local +X toward +Z, while V goes up.
    vec3 b = cross(t,n);
    n = normalize(n * max(0.35,bump.z) + 0.78*(t*bump.x + b*bump.y));
    return wood;
}

// The foot of a tree and its roots: near the stem the stem's own mapping (ring), out along the roots - `along` 0 .. 1 - one that
// runs with them: across the root by its place round the tree and its height, along it by the distance from the stem.
vec3 veg_root_bark(vec3 ring, vec3 dx, vec3 dy, vec3 p, vec3 px, vec3 py, float along, inout vec3 n) {
    vec3 n0 = n, n1 = n;
    vec3 stem = along < 0.999 ? veg_bark_surface(ring, dx, dy, px, py, n0) : vec3(0.0);
    if (along <= 0.001) { n = n0; return stem; }
    float d = max(length(p.xz), 0.05);
    vec2 o = p.xz / d, a = vec2(-o.y, o.x);
    vec3 lx = dFdx(p), ly = dFdy(p);
    // (across: a whole number of repeats round the tree, twice as many at every doubling of the distance, the two blended. With the
    //  angle times the distance the bark sheared the more the further round the tree it lay - roots like combed hair)
    float oct = max(log2(3.456 * d), 0.0), n_in = exp2(floor(oct)), to_out = smoothstep(0.6, 1.0, fract(oct));
    float th = atan(o.y, o.x) * 0.15915494;
    vec2 uv = vec2(th * n_in + p.y * 0.55, d * 0.55), uv2 = vec2(th * 2.0 * n_in + p.y * 0.55, d * 0.55);
    vec2 gx = vec2(dot(lx.xz, a) * n_in * 0.15915494 / d + lx.y * 0.55, dot(lx.xz, o) * 0.55);
    vec2 gy = vec2(dot(ly.xz, a) * n_in * 0.15915494 / d + ly.y * 0.55, dot(ly.xz, o) * 0.55);
    vec3 wood = textureGrad(u_albedo[16], uv, gx, gy).rgb;
    vec3 bump = nm_unpack(textureGrad(u_normal[16], uv, gx, gy).rgb);
    if (to_out > 0.0) {
        wood = mix(wood, textureGrad(u_albedo[16], uv2, gx, gy).rgb, to_out);
        bump = mix(bump, nm_unpack(textureGrad(u_normal[16], uv2, gx, gy).rgb), to_out);
    }
    vec3 t = (px * gy.y - py * gx.y) * sign(gx.x * gy.y - gx.y * gy.x);
    t -= n * dot(t, n);
    t *= inversesqrt(max(dot(t, t), 1e-25));
    vec3 b = cross(t, n);
    n1 = normalize(n * max(0.35, bump.z) + 0.78 * (t * bump.x + b * bump.y));
    n = normalize(mix(n0, n1, along));
    return mix(stem, wood, along);
}

// Keep leaf cuticles dielectric. As the photograph minifies, individual
// reflections broaden until the entire spray shades like the far card.
float veg_leaf_finish(bool baked, vec2 dx, vec2 dy) {
    if (baked) return 0.902;
    float original = min(length(vWorldPos - scene.camera_pos.xyz) * 0.005 + 0.45, 0.99);
    if (!GPU_PLANT || pc.model[2].w <= 0.5 || vVegInfo.w < -0.5 || g_card_tex.a < 0.0)
        return original;
    vec2 span = abs(dx) + abs(dy);
    float broadening = smoothstep(0.006,0.12,max(span.x,span.y));
    float blade = smoothstep(0.33,0.95,g_card_tex.a);
    bool needles = veg_needle_cell(mod(vObjectNormal.z, 16.0));
    float wax = mix(0.64, needles ? 0.46 : 0.35, blade);
    return mix(wax, max(0.82,original), broadening);
}

// The same rest-height gradient on a mesh and on its baked replacement.
// Ease the baked-in occlusion a little in dark sprays (the lighting pass
// also traces the crown). The exposed new growth is warmer than the core.
vec3 veg_crown_colour(vec3 rgb, float height, float sky) {
    float exposure = smoothstep(0.35, 1.0, height + 0.14 * sky);
    float dark = 1.0 - smoothstep(0.035, 0.25, dot(rgb, vec3(0.25,0.65,0.10)));
    vec3 gain = mix(vec3(1.02,1.05,1.13), vec3(1.23,1.16,1.01), exposure);
    return rgb * gain * (1.0 + 0.15 * dark);
}

// Relief from the filtered photograph. Alpha rounds the leaf rim. Inside
// the rim, lighter veins stand proud of the blade. Offset *in the cell*
// and reuse the coverage gradients so a neighbouring species cannot bleed in.
float veg_card_height(vec3 uvk, vec2 dx, vec2 dy) {
    vec4 t = veg_card_sample(u_albedo[15], uvk, dx, dy);
    return t.a * (0.18 + dot(t.rgb, vec3(0.25,0.65,0.10)));
}
vec3 veg_card_relief(vec3 n, vec3 uvk, vec2 dx, vec2 dy, vec3 px, vec3 py, float width) {
    float det = dx.x*dy.y - dx.y*dy.x;
    float fade = 1.0 - smoothstep(0.003,0.013,width);
    if (fade <= 0.0 || abs(det) < 1e-12) return n;
    vec3 u = vec3(max(0.002, width*0.55),0.0,0.0);
    vec3 v = u.yxz;
    float du = veg_card_height(uvk+u,dx,dy) - veg_card_height(uvk-u,dx,dy);
    float dv = veg_card_height(uvk+v,dx,dy) - veg_card_height(uvk-v,dx,dy);
    vec3 tangent = px*dy.y - py*dx.y, bitangent = py*dx.x - px*dy.x;
    tangent *= inversesqrt(max(dot(tangent,tangent),1e-28));
    bitangent *= inversesqrt(max(dot(bitangent,bitangent),1e-28));
    vec3 bump = (du*tangent + dv*bitangent) * sign(det);
    bump -= n*dot(bump,n);
    return normalize(n - bump * (fade * inversesqrt(0.36 + 3.0*dot(bump,bump))));
}

#include "wild_fur.glsl"
void main() {
    vec3 world_dx = dFdx(vWorldPos), world_dy = dFdy(vWorldPos);
    float imp_px = max(length(world_dx), length(world_dy));
    // Capture derivatives before any lanes drop out of the LOD blend.
    vec3 plant_dx = dFdx(vObjectNormal), plant_dy = dFdy(vObjectNormal);
    vec2 card_dx = plant_dx.xy, card_dy = plant_dy.xy;
    gp_dx = dFdx(vWorldPos.xz) * 0.45;
    gp_dy = dFdy(vWorldPos.xz) * 0.45;
#ifdef VIBE_PART_BATCH
    part_batch_load(vPartInst);
    if (part_lod_dither_drop(vPartInst, gl_FragCoord.xy)) discard;      // (a level cross-fade: part_batch.glsl)
#endif
#ifndef VIBE_TERRAIN_ONLY
    if (vTexParams.w < 1.5 && DRAW_GRASS.x < 0.5 && scene.crater_info.x > 0.5 && crater_cut(vWorldPos, abs(normalize(cross(dFdx(vWorldPos), dFdy(vWorldPos))).y))) discard;      // (crater_cut.glsl)
#endif
    // Default depth = rasterized depth; SPOM silhouette path may bump
    // to 1.0 below. The depth_greater qualifier on the gl_FragDepth
    // declaration keeps early-Z enabled regardless.
    CUBE_SET_DEPTH(gl_FragCoord.z);
    // Screen-space motion vector — current_uv в€’ prev_uv. prev_uv comes from
    // perspective-divided prev_clip (smooth-interpolated by the rasterizer).
    // Behind-camera prev pixels (prev_clip.w ≤ 0) have no valid prev_uv —
    // fall back to zero motion; the future SVGF pass treats sentinel as
    // "no history available" and rebuilds variance from current-frame
    // neighborhood instead of reprojecting.
    {
        vec2 current_uv = gl_FragCoord.xy * scene.viewport.zw;
        if (vPrevClip.w > 0.0) {
            vec2 prev_ndc = vPrevClip.xy / vPrevClip.w;
            vec2 prev_uv = prev_ndc * vec2(0.5, 0.5) + vec2(0.5);
            // Subtract jitter delta packed into restir_params.zw —
            // produces unjittered geometric motion that FSR3 expects.
            outMotion = (current_uv - prev_uv) - scene.restir_params.zw;
        } else {
            outMotion = vec2(0.0);
        }
    }

    // (Glass - material -3 - is not drawn here: glass.frag, after the lighting.)
    // ---- Vegetation: LOD cross-fade dither + procedural impostors ----
    // vVegInfo.x = fade f, .y = 1 for the finer LOD of a fading pair,
    // .z = impostor kind (1 pine, 2 broadleaf). Screen-door dither with a
    // stable per-pixel noise: the coarse LOD keeps pixels n >= f, the fine
    // one n < f, so together they cover every pixel exactly once.
    bool fade_cut = vVegInfo.z > 0.5 ? veg_imp_cut(vVegInfo, vWorldPos, vObjectPos, vObjectNormal.y * vShellBase.x)
                                       || veg_fade_cut(vec4(0.0, vVegInfo.yzw), gl_FragCoord.xy, float(uint(scene.rt_flags.w) & 7u))
                                     : veg_fade_cut(vVegInfo, gl_FragCoord.xy, float(uint(scene.rt_flags.w) & 7u));
    if (fade_cut && vVegInfo.z <= 0.5) discard;
    // terrain.vert and the batched cube.vert supply zero vegetation
    // tags. Specialize these pipelines so they carry no rock relief or
    // tree impostor reconstruction. Cards have their own draw bucket.
#if defined(VIBE_TERRAIN_ONLY) || defined(VIBE_PART_BATCH) || defined(VIBE_VEG_CARD)
    const bool veg_rock = false;
#else
    bool veg_rock = vVegInfo.z < -0.5 && DRAW_GRASS.w < -0.5 && GPU_PLANT;
#endif
    // ---- Rock (GPU vegetation, material 4) ------------------------------
    // The mesh IS the rock (world_props.cpp: chiselled boulders at up to 20k
    // triangles, flat-shaded slab beds). What is added here is only the
    // relief no mesh LOD carries - cracks, pitting, grain, the grikes of a
    // limestone pavement - as a small height field over the surface: its
    // gradient bends the mesh normal, its cavity term darkens the cracks.
    // No ray march, no discard, no depth write: silhouette, depth, ray-
    // traced shadow and collider are this one mesh from every angle.
    if (veg_rock) {
        float r_variant = -vVegInfo.z - 1.0;
        float rs = vObjectNormal.x, rysq = vObjectNormal.y, rrot = vObjectNormal.z;
        float rc = cos(rrot), rsn = sin(rrot);
        vec3  rscl = vec3(rs, rs * rysq, rs);
        float seed = 3.7 + 6.1 * r_variant;
        // Sculpted in Blender and baked (tools/rocks): normal, occlusion and
        // curvature come from its texture instead of the procedural detail.
        bool  baked = r_variant > 99.5;
        if (baked) r_variant -= 100.0;
        bool  slab = !baked && abs(mod(r_variant, 3.0) - 1.0) < 0.5;
        // Detail follows the pixel footprint (object units per pixel).
        float cam_d = distance(vWorldPos, scene.camera_pos.xyz);
        float fp = cam_d * 2.0 * scene.viewport.w / max(rs, 0.05);
        vec3 po = vObjectPos;
        vec3 wposr = vWorldPos;
        // Mesh normal, world -> object (inverse-transpose of rotate * scale).
        vec3 Ng = normalize(vNormal);
        // (a rock is tilted about its own x by vVegInfo.w - its beds dip with the region's bedding:
        //  world_props.cpp, veg.vert; undone here into its own axes, done again for the normal below)
        float rtl = vVegInfo.w, rtc = cos(rtl), rts = sin(rtl);
        vec3 ngy = vec3(rc * Ng.x + rsn * Ng.z, Ng.y, -rsn * Ng.x + rc * Ng.z);
        vec3 ngo = normalize(vec3(ngy.x, rtc * ngy.y + rts * ngy.z, -rts * ngy.y + rtc * ngy.z) * rscl);
        float cav = 0.0;
        float grike = slab ? smoothstep(0.75, 0.95, ngo.y) * (1.0 - smoothstep(0.02, 0.10, fp)) : 0.0;
        vec3 no = ngo;
        float bk_ao = 1.0, bk_curv = 0.5;
        if (baked) {
            vec2 buv = vec2(vUv.x, (vUv.y - 4.0) / 0.45);
            vec4 bk = texture(u_normal[19], buv);
            vec2 of = bk.rg * 2.0 - 1.0;
            vec3 on = vec3(of.x, of.y, 1.0 - abs(of.x) - abs(of.y));
            float ot = max(-on.z, 0.0);
            on.x += on.x >= 0.0 ? -ot : ot;
            on.y += on.y >= 0.0 ? -ot : ot;
            no = normalize(on);
            bk_ao = bk.b; bk_curv = bk.a;
            // BLACK BLOTCHES ON A BOULDER SEEN FROM 1 - 3 m (2026-12-03, the owner: "some have artifacts when we
            // are close by"). The bake's occlusion is 0 in every crack its short rays could not leave, and the
            // atlas between the charts is (0.33, 0.33, AO 0, curvature 0): both came out as cavity 1 - albedo
            // x 0.62, then dirt, with the atlas's own normal - near black on a shaded face, in blocks the size
            // of a bake texel (1 - 2 cm), ragged where the bilinear filter met the empty atlas. A crack out of
            // doors is dark, not black: the occlusion has a floor, and a texel with neither occlusion nor
            // curvature (nothing baked there) falls back to the mesh's normal and plain rock.
            {
                float bk_ok = smoothstep(0.03, 0.16, bk.b + bk.a);
                no = normalize(mix(ngo, no, bk_ok));
                bk_ao = mix(0.75, mix(0.42, 1.0, bk.b), bk_ok);
                bk_curv = mix(0.5, bk.a, bk_ok);
            }
            // (where the region's rock is massive it has no beds: the sculpt's banding is mostly taken
            //  out - rock_structure.glsl)
            no = normalize(mix(no, ngo, 0.6 * rs_massive(wposr.xz)));
            cav = clamp((1.0 - bk_ao) * 1.5 + max(0.5 - bk_curv, 0.0) * 1.2, 0.0, 1.0);
        } else if (grike > 0.01) no = rock_grike_normal(po, ngo, seed, grike, max(fp * 0.7, 0.0025), cav);
        vec3 nl = no / rscl;
        nl = vec3(nl.x, rtc * nl.y - rts * nl.z, rts * nl.y + rtc * nl.z);
        vec3 Nr = normalize(vec3(rc * nl.x - rsn * nl.z, nl.y, rsn * nl.x + rc * nl.z));
        // (2026-12-03, black blots on a boulder's shaded face from 1 - 3 m: in a crack the sculpt's baked normal points
        //  along the crack's wall - up to a right angle off the mesh's face, and past it. The light that reaches a
        //  shaded face is traced FROM the mesh along that normal (occlusion, bounce): into the stone, so nothing came
        //  back and the texel was black. The shading normal is kept within ~70 degrees of the mesh's.)
        { float rnd = dot(Nr, Ng); if (rnd < 0.34) Nr = normalize(Nr + Ng * (0.34 - rnd) * 1.4); }
        // Relief and colour from the same photographed rock, laid on as on the cliffs (rock_form.glsl), weighed by the MESH
        // normal (weights from the detail normal flickered per pixel). A boulder of some metres is broken along joints too.
        vec3  scan_b;
        RfMat scan = rf_material_b(wposr, Ng, dFdx(vWorldPos), dFdy(vWorldPos), cam_d, scan_b);
        Nr = normalize(Nr + scan_b * 0.85);
        cav = max(cav, 0.7 * smoothstep(0.46, 0.18, scan.h));
        vec3  brk = vec3(1.0);
        float brk_k = 0.7 * smoothstep(1.6, 3.5, rs);
        if (brk_k > 0.0) {
            vec3 bg;
            brk = mix(brk, rk_fracture(wposr, Ng, cam_d * 2.0 * scene.viewport.w, bg), brk_k);
            Nr = normalize(Nr - bg * brk_k);
        }
        // Albedo: around a
        // natural grey with large patches of warmer / cooler stone, darker
        // cracks, pale worn edges and moss on sheltered tops.
        vec3 tex = scan.alb * brk * (1.0 - 0.6 * (baked ? 0.0 : cav * grike));
        float tl = dot(tex, vec3(0.333));
        vec3 alb = mix(vec3(tl), tex, 0.85) * vec3(1.10, 1.06, 1.0);
        alb = mix(alb, vec3(0.30, 0.29, 0.27), 0.25);                          // tame the texture contrast
        float big = rk_fbm(po * 0.9 + seed, 2);
        alb *= mix(0.82, 1.10, big) * mix(vec3(1.04, 1.0, 0.94), vec3(0.95, 0.98, 1.03), rk_vnoise(po * 0.55 - seed));
        alb *= 1.0 - 0.38 * clamp(cav, 0.0, 1.0);
        if (baked) {
            // Worn edges are paler (the weathered skin is chipped off there),
            // crevices hold dirt, the shaded underside stays damp and dark.
            // (weaker and broken by a noise: worn lines, not ruled white stripes along every bed)
            float edge = smoothstep(0.60, 0.85, bk_curv) * smoothstep(0.3, 0.7, rk_vnoise(po * 2.1 + seed));
            alb = mix(alb, alb * 1.22 + vec3(0.015), edge * 0.4);
            float dirt = smoothstep(0.75, 0.35, bk_ao) * smoothstep(0.35, 0.65, rk_vnoise(po * 3.3 + seed));
            alb = mix(alb, vec3(0.085, 0.072, 0.052), dirt * 0.55);
            alb *= mix(0.80, 1.0, smoothstep(-0.5, 0.3, no.y));
            // Lichen: pale grey-green and ochre blotches on the lit faces.
            float lic = smoothstep(0.60, 0.78, rk_fbm(po * 5.2 + seed * 2.0, 3)) * smoothstep(0.1, 0.6, no.y) * (1.0 - edge);
            alb = mix(alb, mix(vec3(0.36, 0.38, 0.30), vec3(0.42, 0.34, 0.16), step(0.5, rk_vnoise(po * 1.7 - seed))), lic * 0.45);
        }
        GpGround ground = gp_ground(wposr, 1e9);
        float band = clamp(rs * rysq * 0.19, 0.055, 0.32);
        float lift = gp_rock_relief(cam_d, 1.0, band);
        float near_k = 1.0 - smoothstep(18.0, 52.0, cam_d);
        vec3 col, n;
        float h, land = 1.0, bare = 0.0;
        vec4 fallback = vec4(0.0);
        bool have_soil = false;
        if (ground.above < 1.70 * band + lift && cam_d < kClayReach) {
            have_soil = gp_bake(wposr, gp_stone_dist(cam_d, 0.25, smoothstep(-0.05, 0.15, (ground.above - lift) / band) * (1.0 - smoothstep(0.6, 0.9, no.y))),
                                near_k > 0.0, true, col, h, n, land);
            if (have_soil) bare = grass_ground_dead(col) * grc_clay_fade(cam_d);
            else {
                fallback = stone_fallback(wposr, ground, -1.0, cam_d, land);
                bare = fallback.a;
            }
        }
        float moss = smoothstep(0.55, 0.9, Nr.y) * smoothstep(0.45, 0.75, rk_fbm(po * 2.6 - seed, 3)) * 0.55;
        moss *= 1.0 - bare * (1.0 - smoothstep(band, 1.70 * band, ground.above - lift));
        alb = mix(alb, vec3(0.10, 0.17, 0.05), moss);
        alb *= mix(vec3(1.),vec3(.69,.50,.44),brunaBare(wposr));
        // (snow on what faces up only: none along the beds' edges. 2026-12-28: the STONE has to face up, not only its carving - white
        //  patches down an upright side, on ground without snow, looked like chrome; from when on and how white: as scatter.frag's stones)
        float snr = smoothstep(0.5, 1.0, brunaSnow(wposr,Nr.z)) * smoothstep(0.45, 0.75, Ng.y) * smoothstep(0.42, 0.62, Nr.y + 0.12 * (tnoise(wposr.xz * 2.3) - 0.5))
                  * (wposr.y > kSnowLowest ? stream_snow_clear(wposr.xz) : 1.0);
        alb = mix(alb, vec3(0.660, 0.682, 0.715), clamp(snr, 0.0, 1.0));
        brunaRockDrift(wposr,Nr,alb);
        // Loose boulders have a shallower contact than formations. Limit terrain
        // material reads to their feet and keep the exposed tops of flat slabs.
        float soil_share = 0.0;
        if (ground.above < 1.70 * band + lift) {
            float relief = clamp(bk_curv - 0.40 * cav, 0.0, 1.0);
            float patches = rk_vnoise(wposr * 3.1) - 0.5;
            float t = (ground.above - lift) / (band * gp_rock_scale(wposr, near_k, patches, relief));
            float side = 1.0 - smoothstep(0.6, 0.9, no.y);
            float cover = 1.0 - smoothstep(0.06, 1.0, t);
            if (cover > 0.0) {
                vec3 soil = textureGrad(u_albedo[9], wposr.xz * 0.45, gp_dx, gp_dy).rgb * vec3(0.95, 0.85, 0.68);
                vec3 up = vec3(0.0, 1.0, 0.0);
                if (have_soil) {
                    soil = mix(soil, col, max(near_k, bare));
                    up = normalize(mix(up, n, near_k));
                    cover = mix(cover, gp_height_blend(relief, h, cover), 0.32 * near_k);
                } else soil = stone_coat(soil, fallback);
                soil_share = cover * mix(0.15, 1.0, side);
                alb = mix(alb, soil, soil_share * mix(0.70, 1.0, near_k));
                alb *= mix(1.0, 0.80, (1.0 - smoothstep(0.0, 0.42, t)) * side);
                Nr = normalize(mix(Nr, up, soil_share * mix(0.60, 1.0, near_k)));
            }
        }
        gp_distant_rock(alb, Nr, wposr, cam_d, ground.above);
        g_veg_solid = true;
        outGBuffer0 = vec4(clamp(alb, vec3(0.0), vec3(1.0)), 1.0 / 255.0);
        outGBuffer1 = vec4(octa_encode(Nr), mix(mix(0.9, 0.7, moss), 0.92, soil_share), gbuf_flags(true, 0.0));
        // Deferred path: the lighting pass shades it. Forward fallback: sun + sky.
        vec3 Lr = normalize(scene.sun_direction.xyz);
        outColor = vec4(alb * (scene.sun_color.rgb * scene.sun_color.a * max(dot(Nr, Lr), 0.0) +
                               scene.sky_color.rgb * 0.35 * (0.5 + 0.5 * Nr.y)), 1.0);
        return;
    }
#if defined(VIBE_VEG_MESH) || defined(VIBE_TERRAIN_ONLY) || defined(VIBE_PART_BATCH)
    const bool veg_imp = false;
#elif defined(VIBE_VEG_CARD)
    const bool veg_imp = true;
#else
    bool veg_imp = vVegInfo.z > 0.5;
#endif
    vec4 imp_col = vec4(0.0), imp_nrm = vec4(0.0);
    vec3 imp_surf = vWorldPos;
    vec3 imp_slope = vec3(0.0);
#ifdef VIBE_TERRAIN_ONLY
    const bool leaf_mesh = false;
#else
    bool leaf_mesh = DRAW_GRASS.w < -0.5 && GPU_PLANT;
#endif
    vec4 leaf_cell = vec4(0.0, 0.0, 0.0, -1.0);
    if (veg_imp) {
        // The baked card of this tree (veg_impostor.cpp; veg_leaf.glsl veg_imp_sample): its
        // silhouette, colour, normal and depth from the baked views round the direction to
        // the camera. (The same cut and the same depth as the pre-pass, veg_imp_depth.frag.)
        vec3 ic, inr; float ilf;
        bool covered = !fade_cut &&
            veg_imp_sample(u_normal[15], u_normal[18], vWorldPos, scene.camera_pos.xyz, vObjectPos,
                           vShellBase, vObjectNormal, imp_px, vVegInfo.z, true, ic, inr, ilf, imp_surf);
        if (covered) covered = !veg_imp_bare(imp_surf, ilf, vVegInfo.z, scene.season.w);
        // Derivatives after discard pulled normals from holes in the
        // dither. Test both neighbours before using a reconstructed slope.
        vec4 surface = covered ? vec4(imp_surf, 1.0) : vec4(0.0);
        vec4 dx = dFdxFine(surface), dy = dFdyFine(surface);
        if (!covered) discard;
        imp_slope = dx.w == 0.0 && dy.w == 0.0 ? cross(dy.xyz, dx.xyz) : inr;
        imp_col = vec4(ic, 1.0); imp_nrm = vec4(inr, ilf);
        CUBE_SET_DEPTH(veg_card_depth(PC_MVP, imp_surf, gl_FragCoord.z, vVegInfo.w));
#if !defined(VIBE_PART_BATCH) && !defined(VIBE_VEG_MESH) && !defined(VIBE_VEG_FLAT_CARD)
        // The card is pushed toward the eye for conservative depth. Use
        // motion at the baked depth along this pixel's ray. Projecting
        // the off-axis atlas sample directly would move a stationary view.
        if (vVegInfo.w > 0.0 && vPrevClip.w > 0.0) {
            float baked_w = (PC_MVP * vec4(imp_surf, 1.0)).w;
            float scale = max(1.0, baked_w * gl_FragCoord.w);
            vec4 eye_prev = pc.prev_mvp * vec4(scene.camera_pos.xyz, 1.0);
            vec4 prev = vPrevClip + (1.0 / scale - 1.0) * vVegInfo.w * eye_prev;
            if (prev.w > 0.0)
                outMotion = gl_FragCoord.xy * scene.viewport.zw - (0.5 * prev.xy / prev.w + 0.5) - scene.restir_params.zw;
        }
#endif
    } else if (leaf_mesh) {
        // GPU vegetation canopy / bush: leafy cut-out silhouette (veg_leaf.glsl).
        int vm = int(vUv.y + 0.5);
        if ((vm == 2 || vm == 3) && veg_leaf_cut(vObjectPos, vWorldPos, vNormal, scene.camera_pos.xyz, leaf_cell)) discard;
        if (vm == 7) {
            g_card_tex = veg_card_sample(u_albedo[15], vObjectNormal, card_dx, card_dy);
            if (g_card_tex.a < 0.33) discard;      // (the same cut as the depth pre-pass, veg_depth.frag: a pixel that one keeps and the other drops has depth but no surface - a bright speck)
        }
    }
    vec3 N = normalize(vNormal);
    if (veg_imp) {
        // The card's normal. The game has no baked normal: it takes the slope of the baked
        // depth, turns it toward the eye where it is seen edge-on (k = (N.-V)^(1/8),
        // N1 = k (V + N) - V) and leans it 10 - 20 % up. Ours: the same, then half way to the
        // baked normal - the crown's smooth normal the mesh is lit with, so the card and the
        // mesh it takes over from are shaded alike.
        vec3 Vd = normalize(vWorldPos - scene.camera_pos.xyz);            // from the eye
        vec3 Ng = imp_slope;
        Ng = dot(Ng, Ng) > 1e-12 ? normalize(Ng) : -Vd;
        if (dot(Ng, Vd) > 0.0) Ng = -Ng;
        float kk = pow(clamp(dot(Ng, -Vd), 0.0, 1.0), 0.125);
        vec3 N1 = kk * (Vd + Ng) - Vd;
        N1 = normalize(mix(normalize(N1), imp_nrm.xyz, 0.5));
        N = normalize(mix(N1, vec3(0.0, 1.0, 0.0), max(0.0, -Vd.y) * 0.1 + 0.1));
    }

#if !defined(VIBE_VEG_CARD) && !defined(VIBE_VEG_MESH)
    // A CURTAIN WALL (facade_glass.glsl; .a 4: .r how much it is night, .g which glass, .b the seed of its rooms): what comes through the glass;
    // the lighting pass adds what it mirrors (gbuffer1.a 1 on a self-lit pixel marks it).
    if (KIT_BUILD && vEmissive.a > 3.5 && vEmissive.a < 4.5) {
        FgPixel g = facade_glass(vWorldPos, N, vUv, vEmissive.r, int(vEmissive.g + 0.5), vEmissive.b, vColor);
        if (scene.terrain_disp_params.w <= 0.5) g.light += iw_environment(reflect(normalize(vWorldPos - scene.camera_pos.xyz), g.n)) * g.mirror;      // (no lighting pass in this frame)
        outColor = vec4(g.light, 1.0);
        outGBuffer0 = vec4(clamp(g.tint, vec3(0.02), vec3(1.0)), 5.0 / 255.0);
        outGBuffer1 = vec4(octa_encode(g.n), g.mirror, 1.0);
        return;
    }
#endif
#if !defined(VIBE_VEG_CARD) && !defined(VIBE_VEG_MESH)
    // A pane of the home tower (.a 3, .r how much it is night): the room behind it; the lighting pass adds what it mirrors, as above, without rays.
    if (KIT_BUILD && vEmissive.a > 2.5 && vEmissive.a < 3.5 && scene.terrain_disp_params.w > 0.5) {
        vec3 n, through = interior_pane(vWorldPos, normalize(vNormal), vUv, vEmissive.r, n);
        outColor = vec4(through, 1.0);
        outGBuffer0 = vec4(kIwCoatTint, 5.0 / 255.0);
        outGBuffer1 = vec4(octa_encode(n), kIwMirrorOnly + kIwCoat, 1.0);
        return;
    }
#endif
    if (vEmissive.a > 0.5) {
        vec3 e = vColor + vEmissive.rgb;
        // (.a 3: a pane whose room is drawn here - interior_window.glsl; .r is how much it is night)
#if !defined(VIBE_VEG_CARD) && !defined(VIBE_VEG_MESH)
        if (KIT_BUILD && vEmissive.a > 4.5) e = media_wall(vWorldPos, normalize(vNormal), vUv, vEmissive.r, int(vEmissive.g + 0.5), vColor);
        else if (KIT_BUILD && vEmissive.a > 2.5) e = interior_window(vWorldPos, normalize(vNormal), vUv, vEmissive.r);
#endif
        // Self-lit textured mesh (stained glass): the texture is the light.
        if (DRAW_GRASS.w < -0.5 && vTexParams.x > -0.5 && vTexParams.x < float(kTextureCount) - 0.5) {
            vec2 tuv = vUv * vTexParams.z;
            // (a poster on the slot-36 sheet, 4096 x 6144 since 2026-11-28: v 2..3 the station's, in its
            //  top 4096 rows; v 3..4 the airfield's award posters, in the 2048 under them)
            if (int(vTexParams.x + 0.5) == 36 && vUv.y > 1.5)
                tuv = vec2(vUv.x, vUv.y < 3.0 ? (vUv.y - 2.0) * (4096.0 / 6144.0) : (4096.0 + (vUv.y - 3.0) * 2048.0) / 6144.0);
            e = texture(u_albedo[int(vTexParams.x + 0.5)], tuv).rgb * vColor + vEmissive.rgb;
        }
        // (The atlas is 4096 x 4096: the displays' pictures are its top 1152 rows; under them the
        //  service station's posters, which are sampled as they are by the line above - their
        //  uv is the cell itself with v + 2 to tell them from a display. tools/gasstation/make_poster_atlas.ps1.)
        // A display (slot 36: 8 pictures in a 4 x 2 atlas; uv = its number + 0..1 across, 0..1
        // down): each shows one of them and changes to another every quarter of a minute -
        // not all at the same moment.
        if (DRAW_GRASS.w < -0.5 && int(vTexParams.x + 0.5) == 36 && vUv.y < 1.5) {
            float id = floor(vUv.x - 1e-4);
            vec2  f  = clamp(vec2(vUv.x - id, vUv.y), 0.004, 0.996);
            float turn = floor((scene.water_params.w + id * 3.7) / 16.0);
            float cell = mod(id * 3.0 + floor(cs_hash(vec2(id, turn)) * 8.0), 8.0);
            const vec2 kCells = vec2(4.0, 2.0 * 6144.0 / 1152.0);       // (two rows in the top 1152 of 6144)
            vec2  cuv = (vec2(mod(cell, 4.0), floor(cell / 4.0)) + f) / kCells;
            e = textureGrad(u_albedo[36], cuv, dFdx(vUv) / kCells, dFdy(vUv) / kCells).rgb * vColor;
        }
        outColor = vec4(e, 1.0);
        // Also fill gbuffer with the lit emissive value tagged mat 5 so the
        // deferred shader's mat≥5 pass-through reads scene_color (which
        // has the HDR emissive) instead of treating this as a hole and
        // mis-shading the brush behind. Without this, emissive brushes
        // (lamp strips, neon trim) render as scattered single-pixel black
        // dots in the deferred path because alpha=0 in the cleared gbuffer
        // round-trips to material_id=0 with non-zero noise, slipping past
        // the albedo guard.
        outGBuffer0 = vec4(clamp(e, vec3(0.006), vec3(1.0)), 5.0 / 255.0);      // (never quite black: the lighting pass knows a pixel with no colour at all as the ground's, which has its haze already - black patches on a screen behind lit air)
        outGBuffer1 = vec4(octa_encode(N), 0.5, 0.0);
        return;
    }

    // Hoist the two scalar derivatives the shader uses repeatedly:
    //   * cam_dist appears 13× in branches; with the conditional code
    //     in between, the compiler often fails to CSE it.
    //   * L (sun direction unit vector) appears 4×.
    // Computing once at the top costs nothing extra on the fast paths
    // (early-out emissive returns above this line) and saves ~12 sqrt
    // and 3 inversesqrt per pixel on the heavy lit-surface path.
    float cam_dist = distance(vWorldPos, scene.camera_pos.xyz);
    vec3  L        = normalize(scene.sun_direction.xyz);
    // shading_pos = the effective surface position lighting sees.
    // For most fragments it equals vWorldPos. The SPOM path below
    // overrides it with the parallax-displaced point so RT shadow,
    // AO, and muzzle-flash rays trace from the actual brick crevice
    // instead of the flat geometric cube face — gives real
    // self-shadowing inside SPOM bricks at almost no cost.
    vec3 shading_pos = vWorldPos;

#ifdef VIBE_TERRAIN_ONLY
    const bool is_terrain_pre = true;    // cube_gbuf_terrain variant (mesh terrain pipeline)
#elif defined(VIBE_VEG_ONLY) || defined(VIBE_VEG_CARD) || defined(VIBE_OBJECT_ONLY) || defined(VIBE_SKIN_ONLY)
    const bool is_terrain_pre = false;
#else
    bool is_terrain_pre = vTexParams.w > 1.5;
#endif
    // Static castle mesh (round towers, roofs, arch): DRAW_GRASS.w = -1.
    // Vertex-UV texturing; skips every axis-aligned-box-only path.
    bool is_mesh_draw = !is_terrain_pre && DRAW_GRASS.w < -0.5;
    // Untextured world-prop mesh = foliage (canopies, needles, bushes):
    // flagged in gbuffer1.a so deferred lighting offsets its shadow / AO /
    // GI ray origins (the RT copy of a tree is static + lower detail while
    // the raster one sways - rays self-hit the canopy -> crawling patches).
    bool is_foliage_px = is_mesh_draw && DRAW_GRASS.z > 0.5 &&
                         (vTexParams.x < 0.0 || GPU_PLANT);   // .x = GPU veg draw
    {   // GPU vegetation bark (0) and rocks (4) are not leaves.
        int vm_f = int(vUv.y + 0.5);
        g_veg_solid = !veg_imp && is_foliage_px && GPU_PLANT && (vm_f == 0 || vm_f == 4) && vVegInfo.z < 0.5;
    }

    // ---- Terrain debug visualisation (set in pause-menu Graphics) ----
    // Bypasses everything except a basic Lambert / normal preview so we
    // can isolate which downstream effect (RT shadow, AO, GI, slope
    // blend, cavity, fog, triplanar) is producing visible artifacts.
    if (is_terrain_pre) {
        int dbg = int(scene.grass_extra2.w + 0.5);
        if (dbg == 1) {
            // Pure Lambert with constant grey albedo. No RT, no AO,
            // no slope blend, no fog. If the artifact persists here
            // it's a geometry/normal problem; if it disappears the
            // bug is in one of the disabled effects.
            vec3 L = normalize(scene.sun_direction.xyz);
            float ndl = max(dot(N, L), 0.0);
            vec3 lit = vec3(0.55) * (0.25 + 0.75 * ndl);
            outColor = vec4(lit, 1.0);
            return;
        } else if (dbg == 2) {
            // Per-vertex normal as RGB. Adjacent triangles with
            // mismatched corner normals will show as visible colour
            // jumps — direct view into the LOD/Gouraud issue.
            outColor = vec4(N * 0.5 + 0.5, 1.0);
            return;
        } else if (dbg == 3) {
            // Geometric face normal (cross of world-pos derivatives,
            // sign-guarded for Vulkan y-down). Each large LOD triangle
            // is a uniform colour — confirms what flat-shaded geometry
            // looks like at distance.
            vec3 fn = cross(dFdx(vWorldPos), dFdy(vWorldPos));
            if (fn.y < 0.0) fn = -fn;
            outColor = vec4(normalize(fn) * 0.5 + 0.5, 1.0);
            return;
        } else if (dbg >= 4) {
            // Incremental debug modes: each higher number adds one
            // feature on top of "Lambert + hybrid RT/bake shadow",
            // so the user can pinpoint which feature reintroduces
            // distant-terrain artifacts.
            //   4  = base Lambert + hybrid shadow.
            //   5  = + height-band layer albedo (sand/grass/dirt/rock/snow).
            //   6  = + slope-rock blend (faded by distance).
            //   7  = + cavity AO from screen-space N derivatives (faded).
            //   8  = + triplanar texture detail (faded at distance).
            //   9  = + RTAO (faded at distance).
            //   10 = + GI bounce (faded at distance).
            vec3 L = normalize(scene.sun_direction.xyz);
            float ndl = max(dot(N, L), 0.0);
            float dist_to_cam = cam_dist;   // P5: use hoisted distance

            // PURE BAKE with PCF — 5-tap kernel and no threshold so
            // shadow edges blend smoothly across triangles instead of
            // snapping at the 0.5 step boundary (which looked like
            // adjacent triangles flipping fully-lit / fully-shadowed).
            ivec2 sz = textureSize(u_terrain_shadow, 0);
            const float side_b = 2048.0; // terrain world extent (supersample-invariant)
            vec2 uv_b = (vWorldPos.xz / side_b) + vec2(0.5);
            float sh = 0.0;
            if (all(greaterThanEqual(uv_b, vec2(0.0))) &&
                all(lessThanEqual(uv_b, vec2(1.0)))) {
                vec2 texel = 1.0 / vec2(sz);
                float s = texture(u_terrain_shadow, uv_b).r;
                s += texture(u_terrain_shadow, uv_b + texel * vec2( 1.0,  0.0)).r;
                s += texture(u_terrain_shadow, uv_b + texel * vec2(-1.0,  0.0)).r;
                s += texture(u_terrain_shadow, uv_b + texel * vec2( 0.0,  1.0)).r;
                s += texture(u_terrain_shadow, uv_b + texel * vec2( 0.0, -1.0)).r;
                sh = s * 0.2;
            }

            // Albedo: grey at base, layer-blend from mode 5.
            vec3 base_col = vec3(0.55);
            if (dbg >= 5) {
                const vec3 sand   = vec3(0.78, 0.71, 0.50);
                const vec3 grass  = vec3(0.31, 0.45, 0.18);
                const vec3 dirt   = vec3(0.42, 0.30, 0.18);
                const vec3 rock   = vec3(0.40, 0.38, 0.36);
                const vec3 snow   = vec3(0.95, 0.95, 0.97);
                float h = vWorldPos.y;
                float t_sand = smoothstep(scene.terrain_h_low.x,  scene.terrain_h_low.y,  h);
                float t_dirt = smoothstep(scene.terrain_h_low.z,  scene.terrain_h_low.w,  h);
                float t_rock = smoothstep(scene.terrain_h_high.x, scene.terrain_h_high.y, h);
                float t_snow = smoothstep(scene.terrain_h_high.z, scene.terrain_h_high.w, h);
                base_col = mix(sand, grass, t_sand);
                base_col = mix(base_col, dirt, t_dirt);
                base_col = mix(base_col, rock, t_rock);
                base_col = mix(base_col, snow, t_snow);
            }
            // Slope-rock blend at mode 6+.
            if (dbg >= 6) {
                float slope = 1.0 - clamp(N.y, 0.0, 1.0);
                float steep = smoothstep(0.45, 0.75, slope);
                float steep_w = 1.0 - smoothstep(80.0, 200.0, dist_to_cam);
                base_col = mix(base_col, vec3(0.40, 0.38, 0.36), steep * steep_w);
            }
            // Cavity AO at mode 7+.
            if (dbg >= 7) {
                float curvature = -dot(dFdx(N), dFdx(vWorldPos)) -
                                  dot(dFdy(N), dFdy(vWorldPos));
                float cav_w  = 1.0 - smoothstep(80.0, 200.0, dist_to_cam);
                float cavity = clamp(0.5 - curvature * 0.4, 0.45, 1.0);
                base_col *= mix(1.0, cavity, cav_w);
            }
            // Triplanar texture detail at mode 8+.
            if (dbg >= 8) {
                vec3 detail = triplanar_sample(u_albedo[0], vWorldPos * 0.0625, N);
                float det_w = 1.0 - smoothstep(80.0, 200.0, dist_to_cam);
                base_col = mix(base_col, base_col * detail, det_w);
            }
            // AO at mode 9+ (single short ray, faded at distance).
            float ao_dbg = 1.0;
            if (dbg >= 9 && scene.rt_flags2.w > 0) {
                vec3 origin_ao = vWorldPos + N * 0.01;
                vec3 ao_dir = normalize(N + vec3(0.3, 0.0, 0.0));
                if (any_hit(origin_ao, ao_dir, 1.0)) ao_dbg = 0.7;
                float ao_far_t = smoothstep(80.0, 200.0, dist_to_cam);
                ao_dbg = mix(ao_dbg, 1.0, ao_far_t);
            }
            // GI at mode 10+ (single bounce, faded).
            vec3 gi_dbg = vec3(0.0);
            if (dbg >= 10) {
                vec3 origin_gi = vWorldPos + N * 0.01;
                vec3 gi_dir = normalize(N + vec3(0.0, 0.0, 0.5));
                if (!any_hit(origin_gi, gi_dir, 50.0)) {
                    gi_dbg = scene.sky_color.rgb * 0.2;
                }
                float gi_far_t = smoothstep(80.0, 200.0, dist_to_cam);
                gi_dbg = mix(gi_dbg, vec3(0.0), gi_far_t);
            }

            vec3 lit = base_col * (0.25 + 0.75 * ndl * (1.0 - sh)) * ao_dbg + gi_dbg;
            outColor = vec4(lit, 1.0);
            return;
        }
    }

    // (L = sun direction unit vector hoisted at top of main — used for
    // n_dot_l, shadow rays, GI bounces and slope material blends.)

    // --- Albedo + bump mapping (triplanar projection) ---
    // Choose object-space (texture glued to the model) for dynamic objects,
    // world-space (texture aligned to the world grid) for static brushes.
    int   albedo_idx_raw = int(vTexParams.x);
    int   normal_idx_raw = int(vTexParams.y);
    float scale          = max(0.001, vTexParams.z);
    // tex_params.w convention:
    //   0 = world-space triplanar (default — castle brushes)
    //   1 = object-space triplanar (dynamic crates so the texture
    //       rotates with the body)
    //   2 = terrain shading: sand→grass→dirt→rock→snow blended by
    //       world height + slope, with optional triplanar Ground054
    //       detail multiplied on top.
#ifdef VIBE_TERRAIN_ONLY
    const bool is_terrain = true;
#elif defined(VIBE_VEG_ONLY) || defined(VIBE_VEG_CARD) || defined(VIBE_OBJECT_ONLY) || defined(VIBE_SKIN_ONLY)
    const bool is_terrain = false;
#else
    bool  is_terrain     = vTexParams.w > 1.5;
#endif
    bool  obj_space      = !is_terrain && vTexParams.w > 0.5;
    // Terrain uses world-space triplanar like the static brushes — the
    // mesh model is identity so vObjectPos == vWorldPos already, but we
    // pick world-space explicitly so the height read uses true world Y.
    vec3  sample_pos     = (obj_space ? vObjectPos : vWorldPos) * scale;
    vec3  proj_n         = obj_space ? normalize(vObjectNormal) : N;
    float mesh_pom_shade = 1.0;   // cavity + self-shadow, applied to albedo below
    // Surface curvature 1/R (|dN| / |dP|) for relief silhouette clipping on
    // curved meshes (round towers). Taken here, in uniform control flow.
    const float mesh_curv = length(fwidth(N)) / max(length(fwidth(vWorldPos)), 1e-5);
    bool wood_uv = g_veg_solid && albedo_idx_raw == 16 && vUv.x > 1.5 && pc.model[2].w > 0.5;
    // ---- Parallax occlusion for triplanar MESH surfaces ----
    // The brush SPOM path below needs brush face data and excludes mesh
    // draws. Steep-parallax march in the dominant triplanar plane; the
    // shifted sample_pos then drives albedo AND normal sampling.
    if (!wood_uv && is_mesh_draw && DRAW_GRASS.z > 0.5 && albedo_idx_raw >= 0 &&
        scene.spom_params.x > 0.01) {
        int   hix   = height_idx_for_albedo(albedo_idx_raw);
        float fadeP = 1.0 - smoothstep(26.0, 50.0, distance(vWorldPos, scene.camera_pos.xyz));
        if (hix >= 0 && fadeP > 0.06) {
            vec3 an = abs(N);
            vec3 Tp, Bp, Fp;
            if (an.x >= an.y && an.x >= an.z)  { Tp = vec3(0, 0, 1); Bp = vec3(0, 1, 0); Fp = vec3(sign(N.x), 0, 0); }
            else if (an.y >= an.z)              { Tp = vec3(1, 0, 0); Bp = vec3(0, 0, 1); Fp = vec3(0, sign(N.y), 0); }
            else                                { Tp = vec3(1, 0, 0); Bp = vec3(0, 1, 0); Fp = vec3(0, 0, sign(N.z)); }
            vec3 Vw = normalize(scene.camera_pos.xyz - vWorldPos);
            vec3 Vt = vec3(dot(Vw, Tp), dot(Vw, Bp), dot(Vw, Fp));
            if (Vt.z > 0.12) {
                // uv = (dot(p,T), dot(p,B)) == triplanar_sample's wp.zy / wp.xz / wp.xy
                vec2  uv0 = vec2(dot(sample_pos, Tp), dot(sample_pos, Bp));
                vec2  gdx = dFdx(uv0), gdy = dFdy(uv0);
                // Relief depth in METRES like the brush box relief (stones ~4 cm
                // of relief per 1/scale m of tile), converted to uv units.
                float hs  = clamp(0.05 / max(scale, 0.01), 0.06, 0.3) * scale *
                            scene.spom_params.x * fadeP;
                vec2  uv  = pom_march(hix, uv0, Vt, hs, gdx, gdy);
                {   // silhouette clip (see pom_silhouette_clip)
                    float dm = (1.0 - textureGrad(u_height[hix], uv, gdx, gdy).r) * hs / max(scale, 1e-4);
                    if (pom_silhouette_clip(dm, dot(Vw, N), mesh_curv)) discard;
                }
                sample_pos += Tp * (uv.x - uv0.x) + Bp * (uv.y - uv0.y);
                vec3 Lt = vec3(dot(L, Tp), dot(L, Bp), dot(L, Fp));
                mesh_pom_shade = mix(1.0, pom_shade(hix, uv, Lt, hs, gdx, gdy, 0.0), fadeP);
            }
        }
    }
    bool  use_albedo     = albedo_idx_raw >= 0 && albedo_idx_raw < kTextureCount;
    bool  use_normal     = normal_idx_raw >= 0 && normal_idx_raw < kTextureCount &&
                           !obj_space && !is_terrain;
    // Texture sampling lives in branches gated on use_albedo / use_normal.
    // Sampler-array indexing on Vulkan requires a known-valid index; clamp
    // before indexing to keep the access well-defined regardless of any
    // hoisting the optimiser might do.
    // Deferred road tops get both colour and normal from road_mesh_surface.
    // Avoid sampling the ordinary mesh layers only to overwrite both below.
#ifdef VIBE_GBUFFER_ONLY
    const bool deferred_surface = true;
#else
    bool deferred_surface = scene.terrain_disp_params.w > 0.5;
#endif
    bool road_mesh = deferred_surface && is_mesh_draw && normal_idx_raw != -8 && (albedo_idx_raw == 32 || albedo_idx_raw == 38)
                  && vTexParams.w > -1.5 && vEmissive.a < 0.5 && SW_ON(524288)
                  && (gl_FrontFacing ? 1.0 : -1.0) * normalize(vNormal).y > 0.7;
    vec3 albedo = vColor;
#ifdef VIBE_VEG_ONLY
    road_mesh = false;
#else
#ifndef VIBE_SKIN_ONLY
    if (int(vTexParams.y - 0.5) == -7) albedo = army_paint(vObjectPos, normalize(vObjectNormal), albedo);
    else if (normal_idx_raw == -20 && albedo_idx_raw == -19) albedo = registrationPlate(vUv, uint(vTexParams.z));
    else if (int(vTexParams.y - 0.5) == -9) albedo = jet_livery(vObjectPos, normalize(vObjectNormal), albedo);      // (the aircraft's paint: cube_surface_helpers.glsl)
#endif
#ifndef VIBE_OBJECT_ONLY
    if (int(vTexParams.y - 0.5) == -17) {
        if (vTexParams.z > 1.5) {
            albedo = mega_skin(vUv, albedo, vShellBase); N = mega_normal(N, vUv, vShellBase, vWorldPos);
            albedo = mega_in_water(albedo, scene.water_params.y - vWorldPos.y);
        }
        else albedo = shark_skin(vUv, albedo);
    }
#endif
#endif
    // Baked sky visibility for terrain pixels (set in the is_terrain
    // block, multiplied into the ambient terms downstream — Phase 5).
    float terrain_sky_vis = 1.0;
    // Splat-height + specular weight carried to the lighting section:
    // micro-shadowing (crevices lose grazing sun first) and a glancing
    // specular on rock/snow.
    float terrain_micro_h = 0.6;
    float terrain_pom_vis = 1.0;   // relief self-shadow (sun visibility)
    float terrain_grass_occ = 1.0; // soil under grass / flowers is dark (plants looked as if they floated on bright ground)
    float terrain_spec_w  = 0.0;
    if (is_terrain) {
#include "cube_main_terrain.glsl"   // main(): mesh-terrain surface (splat layers, road, terrain parallax + self-shadow)
    } else if (wood_uv) {
        if (vUv.x > 2.5) albedo = vColor * veg_root_bark(vObjectNormal, plant_dx, plant_dy, vObjectPos, world_dx, world_dy, clamp(vUv.x - 3.0, 0.0, 1.0), N);
        else albedo = vColor * veg_bark_surface(vObjectNormal, plant_dx, plant_dy, world_dx, world_dy, N);
#ifndef VIBE_VEG_ONLY
    } else if (albedo_idx_raw == -67) {
        // Rook: use part-local coordinates so the finish follows the hinge.
        vec3 p = vObjectPos;
        int finish = int(vTexParams.z);
        float px = max(length(fwidth(p)), 0.00001);
        float fine = 1.0 - smoothstep(.00045,.0022,px);
        if (finish == 1) {
            float t = length(vec2(p.x*1.14, p.y+.073*p.z-.031+.003*sin(p.z*28.0)));
            float ring = 1740.0*t+2.6*sin(203.0*t+p.z*10.0)+.8*sin(43.0*p.z);
            albedo *= 1.0+(.19*sin(ring)+.11*sin(ring*2.7)+.05*sin(ring*7.3))*fine;
            albedo *= 1.0+.12*sin(210.0*t+p.z*8.0);
            if ((p.z<-.21 && p.z>-.401) || (p.z>-.015 && p.z<.041)) {
                vec2 crosscut = sin(vec2(p.y+p.z,p.y-p.z)*2300.0);
                albedo *= .82+.13*fine*min(crosscut.x,crosscut.y);
            }
        } else if (finish == 2) {
            float band = sin(1480.*p.z+sin(680.*p.x+95.*p.z)+sin(1900.*p.y));
            albedo *= 1.+fine*(.08*band+.035*sin(band*4.+p.z*400.));
        } else if (finish == 4) {
            albedo *= 1.0+.095*fine*sin(72.0*atan(p.x,p.y));
        }
    } else if (albedo_idx_raw == -66) {
        albedo = vObjectNormal;
        if (vUv.y > 1.5) wild_coat(int(vUv.y + 0.5), vObjectPos, vWorldPos, vUv.x, albedo, N);
        else if (vUv.x > 0.7) {
            vec3 p = vObjectPos;
            // Undercoat runs towards the rump and down the legs. Filter
            // strand contrast away once a fibre falls below a pixel.
            float detail = 1.0 - smoothstep(0.00055, 0.0028, length(fwidth(p)));
            vec3 grain = vec3(p.x, p.y + p.z * 0.42, p.z);
            if (p.y < 0.156) grain = p.xzy;
            if (p.z < -0.20 && p.y > 0.24)
                grain = vec3(abs(p.x) - (p.y - 0.30) * 0.26, p.z - abs(p.x) * 0.38, p.y);
            float fibres = rk_vnoise(grain * vec3(910.0, 770.0, 168.0));
            float tufts = rk_vnoise(grain * vec3(250.0, 302.0, 68.0));
            albedo *= 1.0 + detail * ((fibres - 0.5) * 0.79 + (tufts - 0.5) * 0.36);
        }
#endif
    } else if (!road_mesh) {
#include "cube_main_surfaces.glsl"   // main(): non-terrain surfaces (wall box relief march, castle meshes / towers, props)
    }

    // Tree bark: real bark reflects little light (albedo about 0.15 - 0.25);
    // the texture alone left trunks pale, glowing in the shade under their
    // own crown next to the dark forest floor. Deeper in the furrows.
    bool tree_bark = g_veg_solid && int(vUv.y + 0.5) == 0;
    float bark_roughness = 0.55;
    if (tree_bark) {
        float lum = dot(albedo, vec3(0.2126, 0.7152, 0.0722));
        float ridges = smoothstep(0.055, 0.32, lum);
        float detail = 1.0 - smoothstep(18.0, 80.0, cam_dist);
        float base = mix(0.42, 0.66, smoothstep(0.08, 0.40, lum));
        // Expose the warm grain on raised bark and keep the fissures matte. Rain modifies this finish below.
        albedo *= mix(vec3(base), vec3(1.07, 1.02, 0.97) * mix(0.61, 1.03, ridges), detail);
        // Dark crevices already carry the bark photo's occlusion. Preserve
        // the raised grain in shade, including under the first branches.
        albedo += detail * (1.0 - ridges) * vec3(0.025, 0.020, 0.015);
        bark_roughness = mix(0.55, mix(0.93, 0.78, ridges), detail);
    }
    // Where a trunk or a boulder meets the ground: no clean cut-out line.
    // The foot is stained with soil thrown up by rain, moss creeps up from
    // the ground (on boulders over the tops near the ground), and the last
    // hand-width sits in its own contact shade. Height = above the terrain
    // under this very pixel, so it follows slopes.
    // (with the paste on - ground_paste.glsl, below - the soil and the shade are its; the moss stays here)
    bool gp_on = gfx.paste.x > 0.5;
    // (what either kind of surface below wants of the paste: worked out there, laid once after both)
    bool  gp_go = false, gp_self = false;
    float gp_mh = 0.0, gp_shade = 0.55, gp_z = gp_zone(cam_dist);
    GpGround gg = GpGround(1e9, vec2(0.0), 0);
    if (g_veg_solid) {
        float above;
        if (!gp_on) above = vWorldPos.y - textureLod(u_heightmap_full, vWorldPos.xz / 2048.0 + 0.5, 0.0).r;
        if (gp_on) {
            gg = gp_ground(vWorldPos, 1e9);
            if (gg.above < max(1.5, gp_reach(gp_z))) {
                gp_go = true;
                gp_self = int(vUv.y + 0.5) == 4;
                gp_mh = clamp(dot(albedo, vec3(0.2126, 0.7152, 0.0722)) * 3.0, 0.0, 1.0);
            }
        } else
        if (above < 1.8) {
            bool  rock = int(vUv.y + 0.5) == 4;
            float n1 = tnoise(vWorldPos.xz * 3.1 + vWorldPos.y * 2.3);
            float n2 = tnoise(vWorldPos.xz * 0.7 + 9.0);
            float n3 = tnoise(vWorldPos.xz * 1.9 + vWorldPos.y * 1.3 + 4.0);
            float soil_w = 1.0 - smoothstep(0.02, rock ? 0.30 : 0.40, above - 0.14 * n1 + 0.07);
            vec3  soil = mix(vec3(0.085, 0.070, 0.050), vec3(0.060, 0.082, 0.036), smoothstep(0.35, 0.70, n2));
            // With terrain sampling disabled, use plain soil on rock.
            if (rock) soil = gr_loam();
            albedo = mix(albedo, soil, soil_w * 0.72);
            float moss_w = (1.0 - smoothstep(0.10, rock ? 0.95 : 1.50, above)) * smoothstep(0.42, 0.74, n3) *
                           (rock ? smoothstep(0.15, 0.80, N.y) : 0.65);
            if (!rock) albedo = mix(albedo, vec3(0.070, 0.105, 0.038) * mix(0.8, 1.25, n1), moss_w * 0.62);
            albedo *= mix(0.55, 1.0, smoothstep(0.0, 0.20, above));
            // Ease the shading normal toward the ground's at the very foot.
            N = normalize(mix(N, vec3(0.0, 1.0, 0.0), 0.35 * (1.0 - smoothstep(0.0, 0.25, above))));
        }
    }
    // THE PASTE into the ground at the contact line (ground_paste.glsl) for every other surface
    // that may stand on the ground: the castle's walls and towers, the chapel, the sites' and
    // the station's buildings, bridges, the lane's walls, props, crates, the rock formations.
    // Left clean: the ground itself, leaves and far tree cards (vegetation has its own above),
    // people (normal index -8), the army vehicles' paint (-7), and every draw that says so with
    // tex_params.w = -1 (the cars, the weapon in the hand: castle_mesh.cpp / props.cpp). Of a
    // building (not rock) only what faces sideways: an up-facing face is a floor, a step, a
    // forecourt, and indoors (a roof within 4 m overhead - one ray, only near the ground) nothing.
    // Aircraft paint and ordinary rock formations share index -9. Only the
    // formation material in cube_main_surfaces.glsl sets g_gp_self_rock.
    int material = int(vTexParams.y - 0.5);
#ifndef VIBE_SKIN_ONLY      // (people are 8, the sharks' draws say -1)
    if (!is_terrain && !veg_imp && !g_veg_solid && cam_dist < 1600.0 && !is_foliage_px && vTexParams.w > -0.5 &&
        (g_gp_self_rock || (gp_on && material != -8 && material != -7 && material != -9))) {
        vec3 Ngp = normalize(vNormal);
        bool built = !g_gp_self_rock;
        // (a built wall: the ground IN FRONT of it. One that holds up a bank has the high side's ground right under its face - the map has a
        //  height a metre -, and its lowest half metre counted as buried: grass colour drawn out down the concrete, black in the shade; 2026-12-29)
        if (!built || Ngp.y < 0.7) gg = gp_ground(vWorldPos, g_gp_rock_above);
        if (built && gg.source != 0 && gg.above < gp_reach(gp_z)) {
            vec3  o = 0.8 * vec3(Ngp.x, 0.0, Ngp.z);
            float a1 = gp_ground(vWorldPos + o, 0.0).above, a2 = gp_ground(vWorldPos + 2.0 * o, 0.0).above;
            gg.above = max(gg.above, max(a1, a2) - 0.22);      // (land that only slopes away: as it was)
        }
        if (gg.above < gp_reach(gp_z)) {
            bool indoor = false;
            if (built) {
                rayQueryEXT rq;
                rayQueryInitializeEXT(rq, topLevelAS, gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsOpaqueEXT, 0x02u,
                                      vWorldPos + Ngp * 0.06, 0.0, vec3(0.0, 1.0, 0.0), 4.0);
                while (rayQueryProceedEXT(rq)) {}
                indoor = rayQueryGetIntersectionTypeEXT(rq, true) == gl_RayQueryCommittedIntersectionTriangleEXT;
                // (a roof alone is not a room: under a bridge's deck the abutment's face looks out over
                //  open ground. Indoors there is a wall in front within 8 m as well.)
                if (indoor) {
                    rayQueryEXT ro;
                    rayQueryInitializeEXT(ro, topLevelAS, gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsOpaqueEXT, 0x02u,
                                          vWorldPos + Ngp * 0.06 + vec3(0.0, 0.5, 0.0), 0.0, normalize(vec3(Ngp.x, 0.0, Ngp.z) + vec3(0.0, 1e-4, 0.0)), 8.0);
                    while (rayQueryProceedEXT(ro)) {}
                    indoor = rayQueryGetIntersectionTypeEXT(ro, true) == gl_RayQueryCommittedIntersectionTriangleEXT;
                }
            }
            if (!indoor) {
                float mh = g_gp_h;
                if (mh < 0.0) {
                    // (no height of its own: the colour against the texture's mean - the joints and
                    //  hollows are darker than the faces of the stones)
                    vec3 ref = use_albedo ? textureLod(u_albedo[clamp(albedo_idx_raw, 0, kTextureCount - 1)], vec2(0.5), 12.0).rgb * vColor : vColor;
                    mh = clamp(0.5 * dot(albedo, vec3(0.333)) / max(dot(ref, vec3(0.333)), 1e-3), 0.0, 1.0);
                }
                gp_go = true;
                gp_self = g_gp_self_rock;
                gp_mh = mh;
                gp_shade = built ? 0.78 : 0.62;
            }
        }
    }
#endif
    if (gp_go) {
        float fine = tnoise(vWorldPos.xz * 3.1 + vWorldPos.y * 2.3);
        float bare;
        g_gp_share = max(g_gp_share, gp_paste(albedo, N, vWorldPos, fine, gp_mh, cam_dist, gp_z, gg, gp_self, gp_shade, bare));
        if (g_veg_solid) {      // (the moss of a trunk's or a boulder's foot, over what the paste left)
            float n3 = tnoise(vWorldPos.xz * 1.9 + vWorldPos.y * 1.3 + 4.0);
            float moss_w = (1.0 - smoothstep(0.10, gp_self ? 0.95 : 1.50, gg.above)) * smoothstep(0.42, 0.74, n3) *
                           (gp_self ? smoothstep(0.15, 0.80, N.y) : 0.65);
            albedo = mix(albedo, vec3(0.070, 0.105, 0.038) * mix(0.8, 1.25, fine), moss_w * 0.62 * (1.0 - g_gp_share) * (1.0 - bare));
        }
    }
    if (!is_terrain && !veg_imp && !g_veg_solid && cam_dist < 1600.0 && !is_foliage_px && vTexParams.w > -0.5) {
        if (g_gp_self_rock) gp_distant_rock(albedo, N, vWorldPos, cam_dist, gg.above);
    }
    // WINTER: THE SNOW RUNS UP THE FOOT OF A STONE. It lies up to 0.4 m deep and the stones stand in it: one that only just looks
    // out was a hard-edged shell with a dark rim, its steep sides being too steep to hold any snow. Within a hand or two over the
    // snow the surface is the drift's - turned up here, so the lighting pass (snow_cover) lays its snow and its light on it.
#ifndef VIBE_SUMMER
    if (scene_snow() > 0.02 && cam_dist < 220.0 && (g_gp_self_rock || (g_veg_solid && int(vUv.y + 0.5) == 4))) {
        GpGround gs = gp_ground(vWorldPos, 1e9);
        if (gs.above < 1.0) {
            float deep = scene_snow() * gp_snow_depth(vWorldPos.xz);
            float over = gs.above - deep;
            float reach = (0.30 + 0.34 * tnoise(vWorldPos.xz * 2.1 + 3.0)) * smoothstep(0.02, 0.5, scene_snow());
            // (up a steep side a hand at most: the snow's pattern is seen from straight above, and half a metre of it there was drawn
            //  out into upright stripes; 2026-12-30)
            reach *= mix(0.28, 1.0, smoothstep(0.35, 0.75, N.y));
            float k = 1.0 - smoothstep(0.25 * reach, reach, over + 0.05 * (tnoise(vWorldPos.xz * 9.0 + vWorldPos.y * 5.0) - 0.5));
            // (one ragged edge close by: half turned, the snow's own pattern from above decided, in upright stripes)
            float rag = tnoise(vec2(vWorldPos.x + vWorldPos.z, vWorldPos.y * 1.7) * 7.0) + 0.5 * tnoise(vec2(vWorldPos.x - vWorldPos.z, vWorldPos.y * 1.7) * 19.0);
            k = mix(k, smoothstep(0.42, 0.58, k + 0.30 * (rag - 0.75)), 1.0 - smoothstep(25.0, 60.0, cam_dist));
            N = normalize(mix(N, normalize(gp_slope(gs) + vec3(0.0, 0.35, 0.0)), k * (1.0 - smoothstep(160.0, 220.0, cam_dist))));
        }
    }
#endif
    // GPU-veg rocks: snow caps on up-facing surfaces above THE SUMMER SNOW LINE (snow_line.glsl).
    if (is_mesh_draw && GPU_PLANT && use_albedo) {
        float sn = brunaSnow(vWorldPos,N.z) *
                   smoothstep(0.35, 0.75, N.y);
        sn *= 0.75 + 0.25 * tnoise(vWorldPos.xz * 1.7);
        albedo = mix(albedo, vec3(0.88, 0.9, 0.95), clamp(sn, 0.0, 1.0));
        brunaRockDrift(vWorldPos,N,albedo);
    }
    // Untextured world props (foliage): procedural leaf-cluster variation
    // - large-scale hue drift between plants + fine clumpy light/dark
    // breakup, and a darker interior (approximated by the normal facing
    // down / sideways) so canopies don't read as flat-coloured blobs.
    // The far card: its baked colour (already with the crown's shading in it), this tree's
    // hue, the season.
    if (veg_imp) {
        albedo = imp_col.rgb * vColor;
        // (The bake holds the shade a whole crown has from far off. Where the card takes over from the mesh the mesh is lighter - measured on the
        //  same trees: firs 1.5 times, leaf trees 1.2 - and the change showed as a tree going dark. Eased in from there with the distance.)
        albedo *= mix(vVegInfo.z < 1.5 ? 1.5 : 1.2, 1.0, smoothstep(0.02, 0.08, imp_px / max(2.0 * vObjectNormal.y * vShellBase.x, 1e-3)));
        if (fract(vVegInfo.z) > 0.0) {
            // The coverage-weighted leaf fraction also distinguishes a
            // bare branch from a translucent spray in the lighting pass.
            g_veg_solid = imp_nrm.a < 0.5;
            float height = (imp_surf.y - vObjectPos.y) / max(2.0*vObjectNormal.z*vShellBase.x*vShellBase.y, 0.01);
            albedo = mix(albedo, veg_crown_colour(albedo, height, imp_nrm.y), imp_nrm.a);
        }
        if (imp_nrm.a > 0.5 && vEmissive.a > 0.01 && vEmissive.a < 0.5) albedo = season_leaf(albedo, (vEmissive.a - 0.05) / 0.40);
    }
    if (is_mesh_draw && DRAW_GRASS.z > 0.5 && !use_albedo && !veg_imp) {
        bool  card = GPU_PLANT && g_card_tex.a >= 0.0;      // (a leaf card: vShellBase carries what is the same all over its spray - veg.vert)
        float big  = card ? vShellBase.z : tnoise(vWorldPos.xz * 0.07 + vec2(3.1, 7.7));
        vec3 hue = mix(vec3(0.85, 1.05, 0.80), vec3(1.15, 0.95, 1.10), big);
        if (g_card_tex.a >= 0.0) {
            albedo = g_card_tex.rgb * vColor * hue;
        } else {
            float fine = tnoise(vWorldPos.xz * 2.6 + vWorldPos.y * 1.9) * 0.6 +
                         tnoise(vWorldPos.xz * 7.3 - vWorldPos.y * 5.1) * 0.4;
            albedo *= hue;
            albedo *= 0.65 + 0.7 * fine;
            albedo *= mix(0.55, 1.0, clamp(N.y * 0.5 + 0.6, 0.0, 1.0));
        }
        bool season_px = GPU_PLANT && vEmissive.a > 0.01 && vEmissive.a < 0.5;
        if (season_px) albedo = season_leaf(albedo, (vEmissive.a - 0.05) / 0.40);
        // Leaf-scale facets (GPU vegetation, near): every ~8 cm cell is one
        // "leaf" with its own tilt and tone, so a canopy catches the sun
        // as a mass of leaves rather than as one smooth surface.
        // Depth inside the crown. A real canopy is a mass of leaf clumps
        // with dark gaps between and under them; lit evenly it reads as one
        // green blob. Three scales of 3-D structure in the tree's own space
        // (so it does not swim as the tree sways): boughs (~1.6 m), leaf
        // clumps (~0.5 m), sprays (~0.17 m) - the gaps go dark and cooler,
        // undersides and the side away from the sun darker still.
        float crown = 1.0;
        vec3  crown_tint = vec3(1.0);
        if (GPU_PLANT && !g_veg_solid && vVegInfo.w > -0.5) {      // (not a garden plant: no crown, its leaves are its shape - garden_world.cpp)
            float cd = distance(vWorldPos, scene.camera_pos.xyz);
            float n1 = card ? vShellBase.x : veg_void_noise(vObjectPos * 0.62 + 11.0);
            float n2 = card ? vShellBase.y : veg_void_noise(vObjectPos * 2.0 + 3.0);
            float n3 = !card && cd < 90.0 ? mix(veg_void_noise(vObjectPos * 5.9), 0.5, smoothstep(75.0, 90.0, cd)) : 0.5;
            float gaps = smoothstep(0.30, 0.62, n1 * 0.50 + n2 * 0.35 + n3 * 0.15);
            float under = clamp(N.y * 0.5 + 0.55, 0.0, 1.0);
            float sunny = clamp(dot(N, normalize(scene.sun_direction.xyz)) * 0.5 + 0.6, 0.0, 1.0);
            // Photo, crown depth and ambient occlusion already shade the
            // interior. Keep some scattered skylight between the sprays.
            // (2026-12-30: 0.36, 0.68 and 0.82 before, and the photo down to 0.55, its rim to 0.58: multiplied, a crown's shaded clumps came to a
            //  fortieth of its lit ones - flat black patches with a hard edge. In a real crown it is a fifth or so.)
            float scatter = 1.0 - smoothstep(45.0, 130.0, cd);
            crown = mix(0.56 + 0.08 * scatter, 1.12, gaps) * mix(0.76 + 0.07 * scatter, 1.0, under) * mix(0.86, 1.0, sunny);
            // Shaded foliage is bluer and less saturated; sunlit tips yellower.
            crown_tint = mix(vec3(0.72, 0.88, 1.05), vec3(1.06, 1.02, 0.86), gaps * sunny);
        }
        if (g_card_tex.a >= 0.0) {
            // The darker parts of the leaf photo are the gaps between leaves:
            // push them down so single leaves stand out.
            float cl = dot(g_card_tex.rgb, vec3(0.3, 0.6, 0.1));
            float lit_leaf = smoothstep(0.10, 0.45, cl);
            albedo *= mix(0.74, 1.12, lit_leaf);
            // Give the photographed sprays relief under moving light. Reuse
            // the filtered photo and card footprint, and fade to the broad
            // crown normal as detail falls below a few pixels.
            if (vVegInfo.w >= -0.5) {
                vec2 span = abs(card_dx) + abs(card_dy);
                float resolved = 1.0 - smoothstep(0.04, 0.20, max(span.x, span.y));
                if (pc.model[2].w > 0.5)
                    N = veg_card_relief(N, vObjectNormal, card_dx, card_dy, world_dx, world_dy, max(span.x, span.y));
                float curl = (lit_leaf - 0.5) * 0.32 + (fract(vObjectNormal.y) - 0.5) * 0.16;
                N = normalize(N + vec3(0.0, resolved * curl, 0.0));
                // Soften the green cast on sunlit growth without bleaching
                // autumn colours or changing the distant baked silhouette.
                float green = max(0.0, albedo.g - albedo.b) * smoothstep(0.0, 0.04, albedo.g - albedo.r);
                albedo += vec3(0.065, -0.095, 0.18) * green * resolved;
            }
            // Where the card is thinly covered (needle tips, the fringe of a spray) less of it is
            // leaf: darker there, so the twig's own structure shows inside its outline.
            albedo *= mix(0.82, 1.05, smoothstep(0.33, 0.95, g_card_tex.a));
            albedo *= crown * crown_tint;
        } else if (GPU_PLANT) {
            albedo *= crown * crown_tint;
            float lk = 1.0 - smoothstep(70.0, 150.0, distance(vWorldPos, scene.camera_pos.xyz));
            if (lk > 0.01 && vVegInfo.w > -0.5) {      // (a garden plant's blades are leaves already)
                vec3 lh = leaf_cell.xyz;
                float ld = leaf_cell.w;
                if (ld < 0.0) ld = veg_leaf_cell(vObjectPos, lh);
                N = normalize(N + (lh - 0.5) * (0.9 * lk));
                albedo *= mix(1.0, 0.70 + 0.60 * lh.x, lk);
                // Leaf rim slightly darker / yellower than its midrib side.
                albedo *= mix(vec3(1.0), mix(vec3(1.0), vec3(0.80, 0.84, 0.62), smoothstep(0.35, 1.0, ld)), lk);
            }
        }
        if (GPU_PLANT && pc.model[2].w > 0.5 && !g_veg_solid && vVegInfo.w > -0.5)
            albedo = veg_crown_colour(albedo, vUv.x, N.y);
    }

    // Corner softening for axis-aligned brushes. Cube meshes have one
    // flat normal per face, so 90° outside corners (e.g. tower-to-
    // wall, gate-block-to-wall) read as a hard vertical seam — Lambert
    // n·L jumps abruptly across the edge. Bend the shading normal
    // toward the AVERAGE of (this face, the perpendicular face whose
    // edge we're close to) inside the last `kCornerWidth` of the
    // brush extent. Costs ~10 ALU per fragment; gives a smooth
    // ~25 m m-scale wrap around outside corners.
    // (Not for walls with relief: their corners are really worn round where
    // they are open, and this would also bend the light at the hidden edges
    // where two blocks join flush - a line up the wall in low sun.)
    if (!is_terrain && !obj_space && !is_mesh_draw && !g_br_relief) {
        vec3 face_size_w = vec3(length(pc.model[0].xyz),
                                length(pc.model[1].xyz),
                                length(pc.model[2].xyz));
        vec3 brush_center = vec3(pc.model[3].x, pc.model[3].y, pc.model[3].z);
        vec3 rel = vWorldPos - brush_center;
        // Normalised position along each axis: -1 (one face) .. +1 (other).
        vec3 norm_pos = rel / max(face_size_w * 0.5, vec3(1e-3));
        vec3 absN = abs(N);
        int dom = (absN.x >= absN.y)
                    ? (absN.x >= absN.z ? 0 : 2)
                    : (absN.y >= absN.z ? 1 : 2);

        const float kCornerWidth = 0.18;
        vec3 corner_target = N;
        float best_t = 0.0;
        // Walk the two non-dominant axes; each is a candidate "edge"
        // we might be approaching. Strongest contributor wins.
        for (int a = 0; a < 3; ++a) {
            if (a == dom) continue;
            float p      = norm_pos[a];
            float edge_t = clamp((abs(p) - (1.0 - kCornerWidth)) / kCornerWidth,
                                  0.0, 1.0);
            if (edge_t > best_t) {
                best_t = edge_t;
                vec3 nbr = vec3(0.0);
                nbr[a] = sign(p);
                corner_target = normalize(N + nbr);
            }
        }
        // 0.5 is "full lerp at the edge". Higher = rounder, lower =
        // sharper. 0.5 reads as a believable subtle bevel without
        // making corners look like a sphere.
        N = normalize(mix(N, corner_target, best_t * 0.5));
    }

    float up = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    // Split ambient into a sky-derived component (fades when the surface
    // is enclosed — sky_factor below) and a constant ground/reflected
    // component that exists indoors too (a real room has a floor that
    // reflects light, not a black void). Combining them later avoids
    // the "AO * sky_factor" double-darkening that crushed interior
    // edges to black.
    vec3 ambient_ground = scene.ambient.rgb * scene.rt_params.z;
    // Warm-bias the ambient sky tint by mixing 12 % sun colour. The
    // raw sky tint here is the saturated Rayleigh blue used for the
    // sky dome (0.55, 0.72, 0.95), which is correct for the sky
    // itself but reads as steel-blue on pure-shadow surfaces (keep
    // walls, deep brush interiors) that get no sun direct. Real
    // shadow surfaces pick up bounce light off warm nearby geometry
    // and tonally drift toward neutral; the sky dome stays untouched
    // since this only affects the ambient term computed downstream.
    vec3 sky_tint       = mix(scene.sky_color.rgb, scene.sun_color.rgb, 0.12);
    vec3 ambient_sky    = sky_tint * 0.45 * scene.rt_params.z;
    // Phase 5: baked horizon AO — valley floors see less sky dome, so
    // their ambient drops. 0.45 floor keeps deep gorges readable.
    if (is_terrain) {
        float sv = mix(0.08, 1.0, terrain_sky_vis * terrain_sky_vis * (3.0 - 2.0 * terrain_sky_vis));   // matches deferred (was 0.45 floor: gullies far too bright)
        ambient_sky *= sv;
    }

    // Direct lighting uses pure Lambert (max(0, N·L)). The "wrap" lift
    // for back-of-mountain pixels is applied LATER as a sky-tinted
    // ambient bounce — applying it to direct here would produce the
    // "back-face fully lit while front-face shadow-rayed" artifact:
    // back faces have n_dot_l_raw = 0 so no shadow ray fires, but the
    // wrap pushes their effective n_dot_l above zero and the missing
    // shadow term means full sun colour leaks through. Front-facing
    // pixels resolved correctly via the shadow ray. Adjacent pixels
    // looking radically different is what the user reported.
    float n_dot_l_raw = max(dot(N, L), 0.0);
    float n_dot_l = n_dot_l_raw;
    // Terrain shading contrast: pow on n_dot_l. exp=1 → standard
    // Lambert; exp>1 sharpens the lit→shadow transition by darkening
    // grazing slopes faster. Brushes/dyn-props keep linear Lambert.
    if (is_terrain_pre) {
        float contrast = max(0.25, scene.terrain_extra.x);
        // Fast paths for the common slider values:
        //   contrast == 1 → no-op (default; most users)
        //   contrast == 2 → just n_dot_l²
        // Anything else falls through to the (slower) pow().
        // Common slider stops get cheap dedicated paths (avoids the
        // exp+log of pow). Anything not covered falls through to pow.
        if (contrast > 1.99 && contrast < 2.01) {
            n_dot_l = n_dot_l * n_dot_l;
        } else if (contrast < 1.01) {
            // identity — skip pow entirely
        } else if (contrast > 2.99 && contrast < 3.01) {
            // P11: x³ via two muls
            n_dot_l = n_dot_l * n_dot_l * n_dot_l;
        } else if (contrast > 1.49 && contrast < 1.51) {
            // P11: x^1.5 = x·sqrt(x), one mul + one sqrt vs full pow
            n_dot_l = n_dot_l * sqrt(n_dot_l);
        } else if (contrast > 3.99 && contrast < 4.01) {
            // P11: x⁴ via two squarings
            float n2 = n_dot_l * n_dot_l;
            n_dot_l = n2 * n2;
        } else {
            n_dot_l = pow(n_dot_l, contrast);
        }
    }

    // Per-pixel seed WITH the frame counter — TAA accumulates over ~8
    // frames, so animating the noise lets temporal averaging resolve the
    // residual dither into a clean signal. We tried a frame-stable seed
    // earlier (less moment-to-moment shimmer) but it left a fixed dither
    // pattern visible on flat surfaces; with TAA on (default) the temporal
    // average wins. We mod the frame counter by a small power-of-two so
    // the cycle is short and TAA always reaches steady state quickly.
    uvec3 seed_base = uvec3(uint(gl_FragCoord.x),
                            uint(gl_FragCoord.y),
                            uint(scene.rt_flags.w) & 7u);
    // FRAME-STABLE seed for shadows + AO. Those signals have NO
    // temporal accumulator (unlike GI, which EMA-accumulates via the
    // history images and NEEDS the cycling seed above to converge), so
    // per-frame seed variation made penumbras and contact darkening
    // visibly flicker. A static per-pixel pattern turns that into a
    // stationary dither the higher tap counts hide.
    uvec3 seed_stable = uvec3(uint(gl_FragCoord.x),
                              uint(gl_FragCoord.y), 0u);

    // (cam_dist already hoisted at the top of main — single source of
    // truth for distance-from-camera across LOD, terrain blending, AO
    // distance fade, GI sampling, etc.)

    // ---- Deferred fast path ----
    // When the deferred lighting pass owns material 1 (opaque world /
    // viewmodel) and 3 (mesh terrain) pixels it re-shades them from the
    // G-buffer and DISCARDS this shader's lit colour. Everything below
    // (PCSS shadow, path-traced GI, AO, muzzle light, fog) was ~200+ ray
    // queries per pixel of pure waste. Write the G-buffer and leave.
    // Emissive (mat 5) still needs the forward colour, so it falls through.
    // VIBE_GBUFFER_ONLY (cube_gbuf.frag.spv) takes this path
    // unconditionally so the compiler strips every ray query, the GI
    // loops and the SSBO/image side-effect stores below.
#ifdef VIBE_GBUFFER_ONLY
    if (true) {
#else
    if (scene.terrain_disp_params.w > 0.5 && vEmissive.a <= 0.5) {
#endif
        // Rain on the courtyard paving: the stone darkens as it gets wet and
        // pools of water gather in patches - flat, dark mirrors.
        // Concrete (the launch pad's apron, slot 24): what makes one slab differ from the
        // next - its own tone, stains, dark patches, a crack here and there - from the place
        // in the world, so nothing repeats across the apron (the texture carries only the
        // fine grain and the joints).
        if (is_mesh_draw && albedo_idx_raw == 24) {
            // Project vertical slabs onto the wall so stains run down the
            // face instead of stretching a single ground texel up its height.
            vec3 face = abs(vNormal);
            bool horizontal = face.y >= max(face.x, face.z);
            vec2 wp2 = horizontal ? vWorldPos.xz :
                vec2(face.x > face.z ? vWorldPos.z : vWorldPos.x, vWorldPos.y);
            vec2 slab = floor((wp2 - vec2(0.0, 2.0)) / 4.0);
            float tone = cs_hash(slab + 3.7);
            float big = cs_noise(wp2 * 0.045) * 0.6 + cs_noise(wp2 * 0.17 + 9.1) * 0.4;
            float blot = cs_noise(wp2 * 0.55 + 21.0) * 0.6 + cs_noise(wp2 * 1.7) * 0.4;
            float m = 1.0 + (tone - 0.5) * 0.13;
            m *= mix(0.80, 1.10, smoothstep(0.22, 0.78, big));
            m *= 1.0 - 0.16 * smoothstep(0.60, 0.86, blot);
            // cracks: the zero line of a slow noise, only where another says the slab is tired
            float cn = cs_noise(wp2 * 0.31 + 13.7) * 0.7 + cs_noise(wp2 * 1.3 + 2.0) * 0.3;
            float tired = smoothstep(0.66, 0.80, cs_noise(wp2 * 0.06 + 40.0));
            float crack = (1.0 - smoothstep(0.0, 0.0035, abs(cn - 0.5))) * tired;
            m *= 1.0 - 0.4 * crack;
            albedo *= m * mix(vec3(1.0, 0.99, 0.96), vec3(1.0), big);
            if (horizontal) albedo = mf_pad_marks(albedo, vWorldPos);      // (soot round the launch mount, tyre marks: metal_finish.glsl)
        }
        // ASPHALT ON A MESH (road_mesh.glsl, 2026-12-04): an apron, a mouth, a car park, a forecourt, a deck - the
        // ground's own road surface at this place in the world, so the paving is one across the line where a mesh
        // meets the road the ground draws. Up-facing faces of the two asphalt sets (32, 38); material 16.
        float road_gloss = 0.0;
#ifndef VIBE_VEG_ONLY
        if (road_mesh) {
            vec3 ng = normalize(vNormal);
            // (the places' roads: tile 3.0; and the interchange's ramps - road_wear.h kRamp -, whose asphalt is the other set's)
            vec2 ruv = vUv * 3.0;
            if (albedo_idx_raw != 38 && !(ruv.x >= RW_UV && ruv.x < RW_UV + 4096.0 && abs(ruv.y - 7.0 * RW_FLAG) < 0.5 * RW_FLAG)) ruv = vec2(0.0);
            albedo = road_mesh_surface(vWorldPos, gl_FrontFacing ? ng : -ng, ruv, N, road_gloss);
            // (in a tunnel - its tint alone is over 1.9, sector_roads_land.h -: never rained on nor bleached, paler with dust, and polished by the tyres)
            // (paler over its first ten metres, not at once: all of it from the portal on made a dark band a metre wide of the portal's own shadow
            //  before it, right across the road; 2026-12-28)
            if (vColor.r > 1.9) {
                float deep = tunnel_depth(vWorldPos), pt = dot(albedo, vec3(0.333));
                albedo = mix(albedo * mix(vec3(0.85, 0.85, 0.87), vColor.rgb, deep), albedo, smoothstep(0.18, 0.32, pt)); road_gloss = min(road_gloss + 0.16 * deep, 0.62);
            }
#ifndef VIBE_SUMMER
            else if (scene_snow() > 0.01) road_plough(ruv, scene_snow(), albedo);
#endif
        }
        // Hotel car park. The two triangles of the slab carry local metre
        // coordinates offset by 512 asphalt tiles (tools/tower/parking.py).
        // Differentiate before wrapping, so each bay uses the same mip.
        if (is_mesh_draw && albedo_idx_raw == 38 && vUv.x >= 512.0 && vUv.x < 548.0) {
            vec2 p = (vUv - vec2(512.0, 0.0)) * 3.0;
            vec2 dx = dFdx(p) / 16.0, dy = dFdy(p) / 16.0;
            bool gate = p.x >= 96.1 && abs(p.y) < 5.2;
            vec2 uv = gate ? p - vec2(90.0, -9.0)
                           : mod(p - vec2(13.5, 64.0) + vec2(7.75, 1.25), vec2(15.5, 2.5)) + vec2(.25, .75);
            float paint = 1.0 - textureGrad(u_albedo[38], uv / 16.0, dx, dy).a;
            if (!gate && (abs(p.y) > 64.06 || p.x < 8.4 || p.x > 96.1)) paint = 0.0;
            // Keep the aggregate, surface normals and wet road response.
            albedo = mix(albedo, vec3(.68, .68, .64) + .38 * albedo, paint);
        }
        // (brushed steel, a vessel's jacket and paint - texture index -21 .. -25: metal_finish.glsl)
        if (is_mesh_draw && mf_any(albedo_idx_raw) && g_people_mat <= 0) mf_surface(albedo_idx_raw, vWorldPos, vUv, N, albedo);
        if (is_mesh_draw && kit_any(albedo_idx_raw) && g_people_mat <= 0) kit_surface(albedo_idx_raw, vWorldPos, vUv, N, albedo);     // (gse_kit.glsl)
        if (is_mesh_draw && th_any(albedo_idx_raw) && g_people_mat <= 0) th_surface(albedo_idx_raw, vWorldPos, vUv, N, albedo);       // (thatch_finish.glsl)
        if (is_mesh_draw && sk_any(albedo_idx_raw) && g_people_mat <= 0) sk_surface(albedo_idx_raw, vWorldPos, vUv, N, albedo);       // (skin_finish.glsl)
        if (is_mesh_draw && nk_any(albedo_idx_raw)) nk_surface(albedo_idx_raw, vWorldPos, N, albedo);                                   // (nuke_finish.glsl)
        if (is_mesh_draw && ns_any(albedo_idx_raw)) ns_surface(albedo_idx_raw, vUv, N, albedo);                                                  // (naval_finish.glsl)
#endif
        // The story sheet uses the wind channel with five extra phase cycles.
        bool sheet_fabric = is_mesh_draw && DRAW_GRASS.y > 0.5 && albedo_idx_raw == -1 && vUv.y > 20.0;
        if (sheet_fabric) {
            float yarn = sin(620.0*vWorldPos.x + 113.0*vWorldPos.z) * sin(592.0*vWorldPos.z);
            albedo *= 0.94 + 0.06*yarn*(1.0-smoothstep(1.0,3.8,length(vWorldPos-scene.camera_pos.xyz)));
        }
        float rain_pool = 0.0, rain_wet = 0.0;
        if (!is_terrain_pre && !is_mesh_draw && albedo_idx_raw == 5 && N.y > 0.85 && max(scene_wet(), scene.weather.z) > 0.02) {
            rain_wet = scene_wet();
            float pn = br_noise(vec3(vWorldPos.xz * 0.42, 3.0)) * 0.65 + br_noise(vec3(vWorldPos.xz * 1.5, 9.0)) * 0.35;
            float pl = scene.weather.z;              // (the puddles' own level: weather_surface.glsl)
            float thr = 0.66 - 0.30 * pl;
            rain_pool = smoothstep(thr, thr + 0.05, pn) * smoothstep(0.2, 0.6, pl);
            albedo *= mix(1.0, 0.72, rain_wet) * mix(1.0, 0.50, rain_pool);
            N = normalize(mix(N, vec3(0.0, 1.0, 0.0), rain_pool));
        }
        // (material 2 = leaves of trees and bushes: lit as the reference game lights its foliage -
        // deferred_lighting.frag; their roughness the game's too: glossier close by, matt with
        // distance; a far card 0.9)
        bool cd_leaf = is_foliage_px && !g_veg_solid;
        // THE TIDAL ZONE (shore_tidal.glsl, 2026-12-01): rock, piers, walls at the open sea - wrack, green
#ifndef VIBE_VEG_ONLY
        g_mf_far = max(abs(vWorldPos.x), abs(vWorldPos.z)) > 8000.0;      // (metal_finish.glsl mf_hash: the noise of a place far from home)
        if (is_mesh_draw && ff_any(albedo_idx_raw) && g_people_mat <= 0) ff_surface(albedo_idx_raw, vTexParams.w < -1.2 && vTexParams.w > -1.5 ? vec3(vUv, 0.37) : vWorldPos, N, albedo);      // (forecourt_finish.glsl; a boat's by its own metres: by the world's the grain crawled over it)
        if (is_mesh_draw && wr_any(albedo_idx_raw) && g_people_mat <= 0) wr_surface(albedo_idx_raw, vWorldPos, vUv, N, albedo);      // (wreck_finish.glsl)
        if (is_mesh_draw && albedo_idx_raw == -78) ship_paint(vUv, N, albedo);
        if (is_mesh_draw && tf_any(albedo_idx_raw) && g_people_mat <= 0) tf_surface(vWorldPos, vUv, N, albedo);      // (timber_finish.glsl)
        if (is_mesh_draw && cb_any(albedo_idx_raw) && g_people_mat <= 0) cb_surface(albedo_idx_raw, vWorldPos, vUv, N, albedo);      // (cabin_finish.glsl)
        if (is_mesh_draw && bf_any(albedo_idx_raw) && g_people_mat <= 0) bf_surface(albedo_idx_raw, vWorldPos, vUv, N, albedo);      // (bridge_finish.glsl)
        if (is_mesh_draw && tn_any(albedo_idx_raw) && g_people_mat <= 0) tn_surface(albedo_idx_raw, vWorldPos, vUv, N, albedo);      // (tunnel_finish.glsl)
        if (is_mesh_draw && albedo_idx_raw == -91 && g_people_mat <= 0) ts_surface(vWorldPos, vUv, N, albedo);      // (tunnel_stone.glsl)
#endif
        // weed, barnacles, lichen by height over the sea's mean level, rock pools in the splash zone. Not
        // people, not cars (tex_params.w <= -2). BEFORE the water's own rules below, so what lies under
        // the surface gets the tint by depth like the rest (laid on after it, the bright bands under
        // the water stood out against it through the water's cut-out). Its roughness goes in below.
        float sw_tk = 0.0, sw_tr = 0.6;
        // Keep the orange rock lichen off maintained concrete above the splash zone
        // (Gannet's quay). The wet band and the submerged masonry still weather.
        bool clean_quay = vTexParams.w < -0.5 && albedo_idx_raw == 24 && vWorldPos.y > sw_sea_level_mean() + 2.0;
        // A boat that is used stays clean (tex_params.w -1.25, CastleMeshGpu::afloat); painted steel, metal, glass, plastic and
        // sawn timber carry the wear of their own finish, not the shore rocks' lichen and weed.
        bool afloat = vTexParams.w < -1.2 && vTexParams.w > -1.5;
        bool made = is_mesh_draw && ((albedo_idx_raw <= -1 && albedo_idx_raw >= -3) || (ff_any(albedo_idx_raw) && albedo_idx_raw != -76) || tf_any(albedo_idx_raw) || albedo_idx_raw == -78);
        // Loose sand cannot hold rock pools, barnacles or lichen. Keep the wet band below.
        bool sand_bank = is_mesh_draw && int(vTexParams.y - 0.5) == -14;
        if (!is_terrain_pre && !cd_leaf && g_people_mat <= 0 && vTexParams.w > -1.2 && !clean_quay && !sand_bank && !made && SW_ON(131072)) {
            vec3 ta = sw_tidal(albedo, N, sw_tr, vWorldPos, g_gp_h >= 0.0 ? g_gp_h : 0.5, sw_tk);
            if (sw_tk > 0.0) albedo = ta;
        }
        // AT THE WATER, every mesh (rocks, piers, walls, boulders, ...) the same as the ground
        // (shore_wet.glsl, the reference's rule): the wet band over W above the waterline (the
        // water level or the stream's surface), forced wet below it, growth on the up-facing
        // submerged faces, the tint by depth. (The mesh terrain has its own water plane.)
        // At the open sea the line is the sea's own level (1 m under the datum, plus the tide -
        // water_level.glsl; with the shore's detail on: it was the datum, so sea rocks were wet and
        // tinted a metre above the water).
        float sw_v = 0.0, sw_m = 0.0, sw_g = 0.0;
        // (not a shark: a hide does not soak up water like rock - its white belly came out dark and the bed's green)
        if (!is_terrain_pre && !cd_leaf && normal_idx_raw != -17 && scene.water_params.x > 0.5 && SW_ON(1)) {
            float st = wc_stream_surface(vWorldPos.xz);
            float wl0 = scene.water_params.y;
            if (SW_ON(131072) && SW_ON(8192)) wl0 = mix(wl0, wl0 - 1.0 + scene.water_sw2.z, sw_sea_k_cheap(vWorldPos.xz));
            float wl = max(wl0, st);
            float W  = st > wl0 ? scene.water_wet.w : scene.water_wet.z;
            if (vWorldPos.y < wl + W && !afloat) {
                sw_v = sw_band(vWorldPos.y, wl, W, vWorldPos.xz);
                sw_m = sw_wet_m(sw_v);
                albedo = sw_wet_albedo(albedo, sw_m);
                float below = wl - vWorldPos.y;
                if (below > 0.0) {
                    sw_g = g_people_mat > 0 ? 0.0 : sw_growth(vWorldPos.xz, g_gp_h >= 0.0 ? g_gp_h : 0.5, N.y, below);      // (nothing grows on what lives: people, sharks)
                    if (sw_g > 0.0) {
                        float gh;
                        albedo = mix(albedo, sw_growth_col(vWorldPos.xz, gh), sw_g);
                        N = normalize(mix(N, vec3(0.0, 1.0, 0.0), 0.3 * sw_g));
                    }
                    float rk;
                    albedo = sw_bed_tint(albedo, below, clamp(scene.water_color.rgb * 2.5, vec3(0.01), vec3(0.9)), rk);
                }
            }
        }
        // A DAMAGED CAR (vk_engine/car_damage.cpp; its parts are drawn with tex_params.w -2): how
        // scratched it is here comes as the length of the vertex normal (1 clean .. 2 to the
        // primer). Scratches run level along the panels in fine streaks; where they are deep the
        // paint is gone to grey primer and bright bare metal, matt.
        float car_scr = 0.0, car_steel = 0.0;
        if (vTexParams.w < -1.5 && vEmissive.a < 0.5) {
            float amount = clamp(length(vNormal) - 1.0, 0.0, 1.0);
            if (amount > 0.01) {
                vec3 op = vObjectPos;
                // Broad paint transfer breaks up into chips, primer and
                // narrow scores. Keep the pattern attached to the sheet.
                float detail = 1.0 - smoothstep(7.0, 24.0, length(vWorldPos - scene.camera_pos.xyz));
                float blotch = ap_noise(op * 8.0 + 3.7);
                float rake = op.y + 0.047*op.x - 0.016*op.z + 0.014*blotch;
                // (what is finer than a few pixels goes to its mean: a small panel gone over whole was TV snow from 5 m)
                float fine = 1.0 - smoothstep(0.0008, 0.0022, imp_px), middling = 1.0 - smoothstep(0.0025, 0.0070, imp_px);
                float streak = mix(0.5, ap_noise(vec3(op.x * 4.0, rake * 103.0, op.z * 3.2)), middling);
                float chip = 0.5;
                if (detail > 0.0) {
                    chip = mix(0.5, ap_noise(op * 83.0), detail * middling);
                    streak = mix(streak, ap_noise(vec3(op.x*11.0,rake*283.0,op.z*7.0)), 0.34*detail*fine);
                }
                float wear = 0.62*amount + 0.55*streak + 0.32*blotch + 0.19*chip;
                car_scr = smoothstep(0.83,1.10,wear)*smoothstep(0.04,0.34,amount);
                car_steel = smoothstep(1.13,1.34,wear)*smoothstep(0.45,0.92,amount);
                vec3 primer = vec3(0.135,0.13,0.122)*(0.65+0.7*chip);
                vec3 steel = vec3(0.46,0.48,0.50)*(0.60+0.7*streak);
                albedo = mix(albedo,mix(primer,steel,car_steel),car_scr);
            }
        }
        // Nearby painted panels carry their own film, even after leaving
        // the rain. Do not scatter beads across exposed metal and primer.
        if (is_mesh_draw && imp_px < .014 && car_scr < .6 && g_people_mat <= 0 && vEmissive.a < .5 &&
            (albedo_idx_raw == -6 || albedo_idx_raw == -13 || albedo_idx_raw == -14 || albedo_idx_raw == -15)) {
            float film = car_wet_at(vWorldPos);
            if (film > .02 && N.y > -.2)
                car_beads(vObjectPos, vObjectNormal, mat3(pc.model), film * (1.0 - smoothstep(.1,.6,car_scr)), imp_px, N, albedo);
        }
        int fast_mat = is_terrain_pre ? 3 : (cd_leaf ? 2 : 1);
        if (is_mesh_draw && DRAW_GRASS.y < -0.5 && fast_mat == 1) fast_mat = kRollingWheel;
        outColor    = vec4(albedo, 1.0);
        outGBuffer0 = vec4(clamp(albedo * terrain_grass_occ, vec3(0.0), vec3(1.0)),
                           float(fast_mat) / 255.0);
        vec2 rmf = surface_rough_metal(albedo_idx_raw, is_foliage_px, is_mesh_draw);
        if (tree_bark) rmf.x = bark_roughness;
        if (albedo_idx_raw == -66) rmf = vec2(vUv.x, 0.0);
        if (albedo_idx_raw == -67) rmf = rook_finish(vTexParams.z);
        if (g_kit_rm.x >= 0.0) rmf = g_kit_rm;              // (the equipment kit's own roughness and metal: gse_kit.glsl)
        rmf = mix(rmf, vec2(mix(0.65,0.32,car_steel),0.92*car_steel),car_scr);
        rmf.x = mix(mix(rmf.x, rmf.x * 0.55, rain_wet), 0.04, rain_pool);
        rmf.x = clamp(rmf.x * g_rf_rough, 0.05, 1.0);
        rmf.x = mix(rmf.x, 0.92, g_gp_share);          // (the ground pasted on: soil's roughness)
        rmf.x = mix(sw_wet_rough(rmf.x, sw_v, sw_m), 0.6, sw_g);     // (the wet band: a mirror at the waterline; the weed matt)
        if (sw_tk > 0.0) rmf.x = mix(rmf.x, sw_tr, sw_tk);          // (the tidal zone: wet wrack glossy, barnacles matt, a rock pool a mirror)
        if (sheet_fabric) rmf = vec2(0.96, 0.0);
        if (cd_leaf) rmf.x = veg_leaf_finish(veg_imp, card_dx, card_dy);
        if (albedo_idx_raw == -8) rmf.x = 0.02;      // (a silvered mirror keeps its own value under the clamp above: the lighting pass knows it by that)
        if (g_people_mat > 0) {             // (a person: skin 4, hair 9 - people.glsl; lit by deferred_lighting.frag their own way)
            outGBuffer0.a = float(g_people_mat) / 255.0;
            rmf = vec2(clamp(g_people_rough, 0.04, 1.0), 0.0);
        }
        // (a road sign's retroreflective face: material 14 - highway_furniture.cpp; deferred_lighting.frag "retro")
        if (is_mesh_draw && albedo_idx_raw == -19 && g_people_mat <= 0 && vEmissive.a < 0.5) outGBuffer0.a = 14.0 / 255.0;
        // CAR PAINT (2026-12-01; jeep.cpp THE PAINT'S FINISH): a clear coat over the paint - material 12 over solid
        // paint, 13 over metallic flakes (deferred_lighting.frag lights the two layers). gbuffer1.b carries the coat's
        // roughness in its top 5 bits (code / 31: 0.06 polished, 0.13 enamel, 0.24 dusty, scratched or burnt
        // through to 0.6 - its strength falls with it) and the sun's glint off the flakes here in the low 5 (0..1).
        // Read as a plain roughness by the other passes it is about the coat's. Matte paint (-14) stays material 1.
        if (is_mesh_draw && (albedo_idx_raw == -6 || albedo_idx_raw == -13 || albedo_idx_raw == -15) && g_people_mat <= 0 && vEmissive.a < 0.5 && car_scr<0.92) {
            // Metallic and vivid solid finishes are polished. Neutral fleet
            // enamel has a softer reflection. Select from the draw colour
            // so all panels keep the same gloss through shadow and damage.
            float chroma = max(max(vColor.r,vColor.g),vColor.b) - min(min(vColor.r,vColor.g),vColor.b);
            // A race livery uses the normal slot to request a polished
            // coat across graphics, even on white and black pigment.
            float cc_r = albedo_idx_raw == -15 ? .24 : (albedo_idx_raw == -13 || normal_idx_raw == -13) ? .06
                       : mix(.13,.06,smoothstep(.04,.44,chroma));
            cc_r = mix(cc_r, 0.6, smoothstep(0.15, 0.6, car_scr));          // (a scratch takes the coat off)
            float glint = 0.0;
            // Unresolved flakes are represented by the broad metallic
            // lobe. Fade individual glints as pixels span multiple cells.
            float footprint = imp_px * 520.0;
            if (albedo_idx_raw == -13 && footprint < 2.5) {
                vec3  fp = vObjectPos * 520.0;
                vec3  fc = floor(fp);
                vec4  fh = fract(sin(vec4(dot(fc, vec3(127.1, 311.7, 74.7)), dot(fc, vec3(269.5, 183.3, 246.1)),
                                          dot(fc, vec3(113.5, 271.9, 124.6)), dot(fc, vec3(41.3, 97.1, 199.7)))) * 43758.5453);
                // Rotate the flake tilt with the panel as well as its position.
                vec3 tilt = mat3(pc.model) * (fh.xyz - 0.5);
                vec3 Nf = normalize(N + tilt * 0.45);
                vec3 halfDir = normalize(scene.sun_direction.xyz) + normalize(scene.camera_pos.xyz - vWorldPos);
                vec3 Hs = halfDir * inversesqrt(max(dot(halfDir,halfDir),1e-8));
                float resolved = 1.0 - smoothstep(.65, 2.5, footprint);
                glint = pow(clamp(dot(Nf, Hs),0.0,1.0),700.0) * step(.35,fh.w) * resolved * resolved;
            }
            int cc_code = clamp(int(cc_r * 31.0 + 0.5), 1, 31);
            int fl_code = clamp(int(glint * 31.0 + 0.5), 0, 31);
            outGBuffer0.a = (albedo_idx_raw == -13 ? 13.0 : 12.0) / 255.0;
            rmf.x = float(cc_code * 32 + fl_code) / 1023.0;
        }
        outGBuffer1 = vec4(octa_encode(N), is_terrain_pre ? terrain_pom_vis : rmf.x, gbuf_flags(is_foliage_px || g_th_leaf, rmf.y));      // (g_th_leaf: a thatch fringe's stalk, lit as a leaf)
        // (BRUSHED METAL: material 15, the brush's direction in .b - metal_finish.glsl)
        if (is_mesh_draw && mf_brushed(albedo_idx_raw) && g_people_mat <= 0 && vEmissive.a < 0.5 && dot(g_mf_T, g_mf_T) > 0.5) {
            outGBuffer0.a = 15.0 / 255.0;
            outGBuffer1 = mf_gbuf1(outGBuffer1.xy, outGBuffer1.a);
        }
        if (g_people_mat > 0) outGBuffer1 = people_gbuf1(N, outGBuffer1);     // (hair's direction / the eye's occlusion in .b: people_gbuf.glsl)
        // (ASPHALT ON A MESH: material 16, the gloss as a roughness in .b. The part's own roughness is NOT mixed in:
        //  it made the mesh three times as glossy as the ground's road - the shade beside a join twice as bright)
        if (road_mesh) {
            float gl = road_gloss;
            outGBuffer0.a = 16.0 / 255.0;
            outGBuffer1 = vec4(octa_encode(N), g_road_ploughed ? road_ploughed_rough(road_gloss_to_rough(gl)) : road_plot_rough(road_gloss_to_rough(gl), g_road_plot), gbuf_flags(false, 0.0));      // (the lowest bit: a plot's asphalt - road_mesh.glsl)
        }
        return;
    }

#include "cube_main_forward_lighting.glsl"   // main(): forward lighting path (RT sun shadow, AO, GI, final colour) - skipped when deferred lighting owns the frame
    bool cd_leaf2 = is_foliage_px && !g_veg_solid;
    int mat_id = is_terrain_pre ? 3 : (cd_leaf2 ? 2 : 1);
    if (is_mesh_draw && DRAW_GRASS.y < -0.5 && mat_id == 1) mat_id = kRollingWheel;
    if (vEmissive.a > 0.5) mat_id = 5;     // emissive — handled above too
    if (g_people_mat > 0 && mat_id == 1) mat_id = g_people_mat;
    if (is_mesh_draw && mat_id == 1 && albedo_idx_raw == -19) mat_id = 14;     // a road sign's retroreflective face (highway_furniture.cpp; deferred_lighting.frag "retro")
    outGBuffer0 = vec4(clamp(albedo * terrain_grass_occ, vec3(0.0), vec3(1.0)),
                       float(mat_id) / 255.0);
    vec2 rmf = surface_rough_metal(albedo_idx_raw, is_foliage_px, is_mesh_draw);
    if (tree_bark) rmf.x = bark_roughness;
    if (albedo_idx_raw == -66) rmf = vec2(vUv.x, 0.0);
    if (albedo_idx_raw == -67) rmf = rook_finish(vTexParams.z);
    if (cd_leaf2) rmf.x = veg_leaf_finish(veg_imp, card_dx, card_dy);
    if (g_people_mat > 0) rmf = vec2(clamp(g_people_rough, 0.04, 1.0), 0.0);
    outGBuffer1 = vec4(octa_encode(N), is_terrain_pre ? terrain_pom_vis : rmf.x, gbuf_flags(is_foliage_px, rmf.y));
    if (g_people_mat > 0) outGBuffer1 = people_gbuf1(N, outGBuffer1);
}
