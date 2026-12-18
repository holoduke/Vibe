#ifndef VIBE_GBUFFER_MATERIAL_GLSL
#define VIBE_GBUFFER_MATERIAL_GLSL
#include "wheel_blur.glsl"

// A pixel the deferred pass lights with rays (the others are sky, self-lit, or lit already by their own pass).
// Materials: 1 solid, 2 wood / leaf cards, 3 the mesh ground, 4 skin; 9 hair, 10 an eye, 11 cloth,
// 12 / 13 car paint, 14 a road sign's face, 15 brushed metal, 16 asphalt on a mesh.
// 17 is the mouth interior, 18 covers plain head parts, 19 is a rolling wheel.
const int kSolidFirst = 1, kSolidLast = 4;
const int kDetailFirst = 9, kDetailLast = kRollingWheel;
bool lv_lit_material(int m) {
    return (m >= kSolidFirst && m <= kSolidLast) || (m >= kDetailFirst && m <= kDetailLast);
}
#ifndef __cplusplus
// Unsigned subtraction sends values below a range past its upper bound.
bool lv_any_lit_material(uvec4 m) {
    return any(lessThanEqual(m - uint(kSolidFirst), uvec4(kSolidLast - kSolidFirst))) ||
           any(lessThanEqual(m - uint(kDetailFirst), uvec4(kDetailLast - kDetailFirst)));
}
#endif

// Brushed steel stores a class in the top two bits and a tangent angle
// in the low eight. Reconstruction needs the same effective roughness
// as lighting, independent of the brush direction.
vec2 bm_widths(int code) {
    return (code >> 8) == 0 ? vec2(0.12, 0.26) : vec2(0.12, 0.40);
}
float bm_roughness(vec2 widths) { return sqrt(widths.x * widths.y); }

#endif
