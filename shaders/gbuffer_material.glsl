#ifndef VIBE_GBUFFER_MATERIAL_GLSL
#define VIBE_GBUFFER_MATERIAL_GLSL

// A pixel the deferred pass lights with rays (the others are sky, self-lit, or lit already by their own pass).
// Materials: 1 solid, 2 wood / leaf cards, 3 the mesh ground, 4 skin; 9 hair, 10 an eye, 11 cloth,
// 12 / 13 car paint, 14 a road sign's face, 15 brushed metal, 16 asphalt on a mesh.
bool lv_lit_material(int m) { return (m >= 1 && m <= 4) || (m >= 9 && m <= 18); }      // (17: the mouth's inside, 18: a head's plain parts - people_gbuf.glsl)

// Brushed steel stores a class in the top two bits and a tangent angle
// in the low eight. Reconstruction needs the same effective roughness
// as lighting, independent of the brush direction.
vec2 bm_widths(int code) {
    return (code >> 8) == 0 ? vec2(0.12, 0.26) : vec2(0.12, 0.40);
}
float bm_roughness(vec2 widths) { return sqrt(widths.x * widths.y); }

#endif
