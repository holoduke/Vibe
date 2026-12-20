#ifndef VIBE_CHARACTER_BLUR_GLSL
#define VIBE_CHARACTER_BLUR_GLSL

// Skin, hair, eyes, clothing, mouth and plain accessories (people_gbuf.glsl).
// Use the original motion for reprojection. Exclude these surfaces only
// from the post-upscale shutter and the velocity it spreads to other tiles.
const uint kCharacterMaterials = (1u << 4) | (1u << 9) | (1u << 10) |
                                 (1u << 11) | (1u << 17) | (1u << 18);
bool blur_person(int id) {
    return (kCharacterMaterials & (1u << min(uint(id), 31u))) != 0u;
}

// A single covered texel can tint the bilinear source at a silhouette.
bool blur_touches_person(int a, int b, int c, int d) {
    return blur_person(a) || blur_person(b) || blur_person(c) || blur_person(d);
}
#ifndef __cplusplus
bool blur_touches_person(vec4 ids) {
    ivec4 m = ivec4(ids * 255.0 + 0.5);
    return blur_touches_person(m.x, m.y, m.z, m.w);
}
#endif
#endif
