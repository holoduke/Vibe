#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"
// Depth-prepass fragment for GPU vegetation: same LOD-fade dither and
// impostor silhouette cut as cube.frag so the prepass depth matches the
// colour pass exactly (LESS_OR_EQUAL).
layout(location = 0) in vec3 vNormal;
layout(location = 2) in vec3 vWorldPos;
layout(location = 4) in vec2 vUv;
layout(location = 6) in vec3 vObjectPos;
layout(location = 7) in vec3 vObjectNormal;
layout(location = 10) flat in vec4 vVegInfo;
#include "scene_ubo.glsl"
#include "veg_leaf.glsl"
layout(set = 0, binding = 3) uniform sampler2D u_albedo[19];
layout(set = 0, binding = 4) uniform sampler2D u_normal[19];      // 15 / 18: the baked tree impostors (colour + coverage, normal + leaf mark)
// REVERSED DEPTH (depth_conv.glsl): the colour pass (cube.frag) writes gl_FragDepth = gl_FragCoord.z and is drawn
// against this pass's depth (EQUAL for the trees). The rasteriser's own depth and gl_FragCoord.z agree to the
// last bit only by the luck of a coarse buffer; now that the buffer is fine, this pass writes it the same way.
#if defined(VIBE_REVZ) && !defined(VIBE_VEG_MESH)
layout(depth_less) out float gl_FragDepth;
#endif
void main() {
    // Capture derivatives before any lanes drop out of the LOD blend.
    vec2 card_dx = dFdx(vObjectNormal.xy), card_dy = dFdy(vObjectNormal.xy);
#if defined(VIBE_REVZ) && !defined(VIBE_VEG_MESH)
    gl_FragDepth = gl_FragCoord.z;
#endif
    if (veg_fade_cut(vVegInfo, gl_FragCoord.xy, float(uint(scene.rt_flags.w) & 7u))) discard;      // (veg_leaf.glsl: two levels blending, a plant fading in or out)
    // (Rocks are plain meshes: they take part in the depth pre-pass.)
    if (vVegInfo.z < -0.5) return;
    if (vVegInfo.z > 0.5) {
        discard;       // (the far cards have their own pre-pass shader: veg_imp_depth.frag)
    } else {
        int vm = int(vUv.y + 0.5);
        vec4 cell; vec2 crown_noise;
        if ((vm == 2 || vm == 3) && veg_leaf_cut(vObjectPos, vWorldPos, vNormal, scene.camera_pos.xyz, cell)) discard;
        if (vm == 7 && veg_card_sample(u_albedo[15], vObjectNormal, card_dx, card_dy).a < 0.33) discard;
        if (vm == 7 && vVegInfo.w > -0.5 && veg_crown_void(vObjectPos, false, crown_noise)) discard;      // (not in a garden plant: cube.frag)
    }
}
