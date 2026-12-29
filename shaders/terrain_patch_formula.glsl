// The height formula of the patch terrain as its two users include it: terrain_patch.vert (the indexed patches) and
// terrain_patch_heights.comp (the heights kept for the mesh patches). The includer defines VIBE_PATCH_VS first.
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
