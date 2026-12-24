// Leaf-card cut-out for inline ray queries. Include after defining
// LEAF_ATLAS (a sampler2D holding the 4x4 leaf atlas).
//
// The vegetation BLAS keeps its leaf cards in a NON-OPAQUE geometry (two
// triangles per card, corners in a fixed order), so the card uv follows
// from the triangle's parity and the barycentrics; the instance's SBT
// record offset carries the atlas cell + kLeafRayTag.
// Every other geometry is flagged opaque and never reaches the loop body.
#ifndef VIBE_LEAF_RT_GLSL
#define VIBE_LEAF_RT_GLSL
#include "ray_tags.glsl"
// All passes use the same triangle parity, atlas inset and coverage.
// Deferred rays can additionally use the existing distant solid-card mode.
vec4 leaf_photo_uv(uint cell, vec2 uv, float lod) {
    vec2 tile = vec2(((cell >> 2u) & 1u) * 2u + (cell & 1u), ((cell >> 1u) & 1u) + (cell >> 3u) * 2u);
    vec2 inset = vec2(0.006);
    // Keep both trilinear footprints inside this species' atlas tile.
    if (lod>1.5) inset = max(inset, exp2(ceil(lod)-1.0)*vec2(4,4)/vec2(textureSize(LEAF_ATLAS,0)));
    uv = clamp(uv, inset, 1.0-inset);
    return textureLod(LEAF_ATLAS, (tile + vec2(uv.x, 1.0 - uv.y)) * vec2(0.25), lod);
}
vec4 leaf_photo(uint cell, uint prim, vec2 b, float lod) {
    vec2 uv = ((prim & 1) == 0) ? vec2(b.x + b.y, b.y)
                                 : vec2(b.x, b.x + b.y);
    return leaf_photo_uv(cell, uv, lod);
}
vec4 leaf_card_sample(rayQueryEXT rq) {
    uint tag = rayQueryGetIntersectionInstanceShaderBindingTableRecordOffsetEXT(rq, false);
    if (tag < kLeafRayTag) return vec4(0.0, 0.0, 0.0, 1.0);
    if (tag >= 100u) return vec4(0.0); // bare winter tree
#ifdef VIBE_ADAPTIVE_LEAF_RAYS
    if (((scene.rt_flags.x >> 2) & 3) == 3 && adaptive_leaves() &&
        rayQueryGetIntersectionTEXT(rq, false) > 115.0) return vec4(0.0, 0.0, 0.0, 1.0);
#endif
    return leaf_photo((tag-kLeafRayTag)&15u,rayQueryGetIntersectionPrimitiveIndexEXT(rq,false),
                      rayQueryGetIntersectionBarycentricsEXT(rq,false),1.5);
}
bool leaf_card_hit(rayQueryEXT rq) {
    return leaf_card_sample(rq).a > 0.33;
}
#ifdef VIBE_LEAF_TINT
bool leaf_tint_candidate(rayQueryEXT rq) {
    vec4 s = leaf_card_sample(rq);
    if (s.a <= 0.33) return false;
    float m = max(max(s.r, s.g), s.b);
    if (m < 1e-3) return true;
    g_rq_T *= s.rgb * (0.25 / m);
    // Two intervening leaves transmit at most 6.25 percent.
    return max(max(g_rq_T.r, g_rq_T.g), g_rq_T.b) < 0.07;
}
#endif
// Drives a query to completion, alpha-testing leaf cards (use in place of
// `while (rayQueryProceedEXT(rq)) {}` for queries WITHOUT gl_RayFlagsOpaqueEXT).
#define RQ_PROCEED_LEAVES(rq) \
    while (rayQueryProceedEXT(rq)) { \
        if (rayQueryGetIntersectionTypeEXT(rq, false) == gl_RayQueryCandidateIntersectionTriangleEXT && \
            leaf_card_hit(rq)) rayQueryConfirmIntersectionEXT(rq); \
    }
#endif
