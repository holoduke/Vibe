#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"
#define VIBE_PATCH_VS 1
#ifdef VIBE_PATCH_MESH
#extension GL_EXT_mesh_shader : require
#include "terrain_patch_tiles.glsl"
layout(local_size_x=64) in;
layout(triangles, max_vertices=49, max_primitives=72) out;
struct PatchData { vec4 pat; vec4 view; };
layout(set=1,binding=1,std430) readonly buffer Patches { PatchData patches[]; };
#else

// The patch terrain (vk_engine/terrain_patches.cpp; docs/ARCHITECTURE.md "Patch terrain"): the
// ground as ONE grid patch drawn many times. A patch is (N + 3)^2 vertices: N quads a side, and
// an outer ring that repeats the edge and hangs down from it as a skirt - the only thing that
// hides the seam between a patch and a coarser neighbour (no morphing, no stitching).
// Per instance: the patch's corner in the world, the spacing of its vertices (the level of
// detail: the CPU's quadtree picks it), and what is the same for all of them this frame.
// A vertex's height is the terrain formula itself - the very code the ray march tests against
// (terrain_rm_heightfield.glsl rm_patch_height), which is why the files below are included.
//
// Depth only: the patches are rasterised into a depth picture of their own (reversed depth, no
// far plane), which the terrain's full-screen pass reads in place of marching.

layout(location = 0) in vec4 inPatch;   // corner x, corner z, vertex spacing (m), depth range (m)
layout(location = 1) in vec4 inView;    // camera height, low, high, tile base vertex (zero for a full patch)

#endif
// Same block as terrain_raymarch.frag (the height formula reads the plateau, the octave count
// and the distances of its level of detail from it). `model` is, for this shader, the
// projection times the view's rotation: positions are worked out relative to the camera.
layout(push_constant) uniform PC {
    mat4 mvp;
    mat4 model;
    mat4 prev_mvp;
    vec4 color;
    vec4 emissive;
    vec4 tex_params;
    vec4 grass_params;
} pc;

layout(set = 0, binding = 8)  uniform sampler2D u_terrain_height;
layout(set = 0, binding = 17) uniform sampler2D u_terrain_height_full;
const int kRmTextureCount = 55;         // = terrain_raymarch.frag
layout(set = 0, binding = 3) uniform sampler2D u_albedo[kRmTextureCount];
layout(set = 0, binding = 4) uniform sampler2D u_normal[kRmTextureCount];

#include "terrain_rm_height_tex.glsl"
#include "scene_ubo.glsl"
#include "terrain_rm_noise_road.glsl"
#include "terrain_rm_pebbles.glsl"
#include "terrain_rm_heightfield.glsl"


const int kPatchN = 64;                 // quads a side (= TerrainPatchState::kN)

#ifndef VIBE_PATCH_MESH
invariant gl_Position;
#endif

void main() {
#ifdef VIBE_PATCH_MESH
    // 11 by 11 tiles of 6 by 6 quads cover the grid including its skirt.
    PatchData instanceData = patches[uint(pc.grass_params.x) + gl_WorkGroupID.y];
    bool visible = (uint(instanceData.view.w) & patch_meshlet_mask(gl_WorkGroupID.x)) != 0u;
    SetMeshOutputsEXT(visible ? 49u : 0u, visible ? 72u : 0u);
    if (!visible) return;
    uint lane = gl_LocalInvocationIndex;
    for (uint t = lane; t < 72u; t += 64u) {
        uint q = t / 2u, a = q + q / 6u;
        gl_PrimitiveTriangleIndicesEXT[t] = a + ((t & 1u) == 0u ? uvec3(0,7,1) : uvec3(1,7,8));
    }
    if (lane >= 49u) return;
    uint tile = gl_WorkGroupID.x;
    ivec2 ij = ivec2(tile % 11u, tile / 11u) * 6 + ivec2(lane % 7u, lane / 7u) - 1;
    vec4 inPatch = instanceData.pat, inView = instanceData.view;
#else
    const int row = kPatchN + 3;
    int vertex = gl_VertexIndex + int(inView.w);
    ivec2 ij = ivec2(vertex % row, vertex / row) - 1;
#endif
    g_far_chart = scene.globe_info.x > 0.5;
    foot_bounds_init();                 // (the snow amount and the footprints: both are in the height)
    ivec2 g  = clamp(ij, ivec2(0), ivec2(kPatchN));
    bool skirt = any(notEqual(ij, g));
    vec2 wxz = inPatch.xy + vec2(g) * inPatch.z;
    vec3 cam = scene.camera_pos.xyz;
    vec2 dxz = wxz - cam.xz;
    // Distance from the eye, for the formula's level of detail. From the camera's height above
    // its own ground, not this vertex's height: the same number for the vertices two patches
    // share, whatever their levels.
    float t = length(vec3(dxz, inView.x));
    float h = rm_patch_height(wxz, t, true);
    if (skirt) h -= 30.0 * clamp(t / 2048.0, 0.0, 1.0) + 0.05;
#ifdef VIBE_PATCH_MESH
    gl_MeshVerticesEXT[lane].gl_Position = pc.model * vec4(dxz.x, h - cam.y, dxz.y, 1.0);
#else
    gl_Position = pc.model * vec4(dxz.x, h - cam.y, dxz.y, 1.0);
#endif
}
