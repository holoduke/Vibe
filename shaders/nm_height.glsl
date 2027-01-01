#ifndef NM_HEIGHT_GLSL
#define NM_HEIGHT_GLSL
// THE HEIGHT OF A NORMAL-MAPPED SURFACE (2026-12-05; C++ vk_engine/nheight.h - the rule is there).
//
// The surfaces made at start-up keep their height in a grey texture of their own (BC4) beside the normal
// map (BC5), no longer in the normal map's alpha (four channels kept RGBA8). u_nheight[slot] is that
// texture, or a white texel for a slot whose height (if any) is still the alpha. The height is the smaller
// of the two: a split slot's normal map has alpha 1, an unsplit slot's height texel is 1 - so every slot
// reads right without the shader knowing which is which.
//
// Every read of a height out of u_normal[...].a that can meet one of those slots goes through these.
// (99 = cube.frag kTextureCount - keep the same.)
layout(set = 0, binding = 74) uniform sampler2D u_nheight[99];

float nm_height(int slot, float alpha, vec2 uv) { return min(alpha, texture(u_nheight[slot], uv).r); }
float nm_height_lod(int slot, float alpha, vec2 uv, float lod) { return min(alpha, textureLod(u_nheight[slot], uv, lod).r); }
float nm_height_grad(int slot, float alpha, vec2 uv, vec2 dx, vec2 dy) { return min(alpha, textureGrad(u_nheight[slot], uv, dx, dy).r); }

// THE GROUND'S PHOTO-SCANNED SETS (2027-01-01; C++ load_terrain_pbr_overrides: the slots of its list) ALWAYS keep their height here and
// never in the alpha: a height alone is one read of this small texture (half a byte a texel - the marches through the cobbles and the
// soil), and the normal's two channels are not touched for it. Every reader of a ground slot's height takes one of these.
float nm_ground_h(int slot, vec2 uv, float lod) { return textureLod(u_nheight[slot], uv, lod).r; }
float nm_ground_h_grad(int slot, vec2 uv, vec2 dx, vec2 dy) { return textureGrad(u_nheight[slot], uv, dx, dy).r; }
// The normal (x and y as stored; blue is not: nm_full) and the height together. A caller that leaves out the one pays for the other only.
#define nm_ground(slot, uv, lod) vec4(textureLod(u_normal[slot], uv, lod).xyz, nm_ground_h(slot, uv, lod))
#define nm_ground_grad(slot, uv, dx, dy) vec4(textureGrad(u_normal[slot], uv, dx, dy).xyz, nm_ground_h_grad(slot, uv, dx, dy))

#endif
