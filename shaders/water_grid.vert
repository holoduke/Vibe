#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#include "depth_conv.glsl"

// The open sea as a CAMERA-PROJECTED GRID (vk_engine/water/water_grid.cpp; after the reference game's
// sea: a grid laid out on the screen, each vertex's view ray dropped onto the sea plane, then
// displaced by the waves). Depth only, into a depth picture of its own (reversed depth, near plane
// kNear, no far plane - the patch terrain's technique, terrain_patch.vert); the terrain's
// full-screen pass reads the sea's hit from it instead of searching along the ray
// (terrain_raymarch.frag, the sea's hit).
//
// No vertex buffer: the grid is cut into tiles (water_grid_layout.glsl), a draw command each - water_grid_cull.comp gives the
// hidden ones no instance -, all drawn with one tile's index list. The instance is the tile, the vertex its place in it; what the
// waves do to it was worked out by water_grid_points.comp.
layout(push_constant) uniform PC {
    mat4 mvp;            // [0] the grid (cols, rows, border cells), [1].zw the points' address
    mat4 model;          // the grid's projection x the view's rotation (camera-relative)
    mat4 prev_mvp;
    vec4 color;
    vec4 emissive;
    vec4 tex_params;
    vec4 grass_params;
} pc;

#include "scene_ubo.glsl"
#define WG_WITH_POINTS
#include "water_grid_layout.glsl"

void main() {
    ivec2 cells = ivec2(pc.mvp[0].xy + 0.5);
    vec3 cam = scene.camera_pos.xyz;
    float wl = scene.water_params.y - (SW_ON(8192) ? 1.0 : 0.0);      // (the open sea stands 1 m under the datum: water_level.glsl)
    float t;
    vec2 xz = wg_plane(cam, scene_ray(wg_ndc(vec2(wg_point(gl_InstanceIndex, gl_VertexIndex, cells)), vec2(cells), pc.mvp[0].zw)), wl, t);
    uvec2 q = WgPoints(floatBitsToUint(pc.mvp[1].zw)).at[gl_InstanceIndex * WG_POINTS + gl_VertexIndex];
    vec2 aside = unpackHalf2x16(q.x);
    gl_Position = pc.model * vec4(xz.x - cam.x + aside.x, wl - cam.y + uintBitsToFloat(q.y), xz.y - cam.z + aside.y, 1.0);
}
