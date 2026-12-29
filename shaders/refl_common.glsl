// THE REFLECTIONS' RECORD (2026-12-26; render/refl_trace.cpp, docs/systems/rendering.md "Reflections in a pass of their own"):
// binding 49, one per pixel, only read where filter_tiles.glsl marks it as this frame's (kind 1). It has two forms:
//   ASKED  (deferred_lighting.frag)  x the normal (snorm 2 x 16), y roughness / open_k / kind (unorm 8), z, w.low k, w.high
//                                    the place's light (a brightness, >= 0)
//   TOLD   (refl_trace.comp, for refl_dn.comp)
//                                    x, y.low the light it mirrors, y.high roughness, z, w.low k, w.high -1, or -2: it shows somebody
// k: the reflection's weight in the picture (Fresnel x occlusion x shade x what haze, fog and water leave of it):
// lit += k x the light it mirrors. All numbers but the unorms are halves.
#ifndef REFL_COMMON_GLSL
#define REFL_COMMON_GLSL
const uint kRfPaint = 1u, kRfMirror = 2u, kRfBrushed = 4u, kRfGround = 8u, kRfPerson = 16u, kRfFacade = 32u;      // (kRfFacade: a curtain wall's glass, facade_glass.glsl)
// (what refl_dn.comp is to leave alone - a near mirror, whose rays are the same every frame, and people, who move - is told
//  with a roughness between a silvered mirror's 0.02 and a glossy surface's 0.06)
const float kRfSilver = 0.02, kRfNoFilter = 0.045;

uvec4 rf_ask(vec2 n_oct, float rough, float open_k, uint kind, vec3 k, float place) {
    return uvec4(packSnorm2x16(n_oct), packUnorm4x8(vec4(rough, open_k, float(kind) / 255.0, 0.0)),
                 packHalf2x16(k.rg), packHalf2x16(vec2(k.b, max(place, 0.0))));
}
bool  rf_told(uvec4 q) { return (q.w & 0x80000000u) != 0u; }
vec3  rf_k(uvec4 q) { return vec3(unpackHalf2x16(q.z), unpackHalf2x16(q.w).x); }
float rf_place(uvec4 q) { return unpackHalf2x16(q.w).y; }
float rf_ask_rough(uvec4 q) { return unpackUnorm4x8(q.y).x; }
float rf_ask_open(uvec4 q) { return unpackUnorm4x8(q.y).y; }
uint  rf_ask_kind(uvec4 q) { return (q.y >> 16) & 255u; }
float rf_filter_rough(float rough, uint kind) {
    if ((kind & kRfMirror) != 0u) return kRfSilver;
    return (kind & kRfPerson) != 0u || rough < 0.06 ? kRfNoFilter : rough;
}
uvec4 rf_tell(uvec4 asked, vec3 light, bool shows_person) {
    vec3 l = clamp(light, vec3(0.0), vec3(60000.0));
    return uvec4(packHalf2x16(l.rg), packHalf2x16(vec2(l.b, rf_filter_rough(rf_ask_rough(asked), rf_ask_kind(asked)))), asked.z,
                 packHalf2x16(vec2(unpackHalf2x16(asked.w).x, shows_person ? -2.0 : -1.0)));
}
vec3  rf_light(uvec4 q) { return vec3(unpackHalf2x16(q.x), unpackHalf2x16(q.y).x); }
float rf_told_rough(uvec4 q) { return unpackHalf2x16(q.y).y; }
bool  rf_shows_person(uvec4 q) { return unpackHalf2x16(q.w).y < -1.5; }

#ifdef RF_RAYS
// The pixels that send a ray, as a list. Its head: the compute dispatch (rows of 256 work groups of 64), then the count, which
// with the two ones after it is the size of the ray tracing pipeline's launch (refl_trace.cpp).
layout(set = 0, binding = 54, std430) RF_RAYS buffer ReflRays { uint rr_dx, rr_dy, rr_dz, rr_count, rr_one, rr_one2, rr_pad, rr_pad2; uint rr_px[]; };
const uint kRfRow = 256u;
#endif
#endif
