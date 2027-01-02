#version 460
#extension GL_GOOGLE_include_directive : require
// THE PEOPLE'S OWN PROGRAMS (2027-01-02; player_body.cpp "WHOSE PROGRAM"). A person was drawn by cube.frag's skinned build: 870 KB of it, with the
// kits' materials the compiler could not see out of it, a depth it wrote itself, and wounds, soot, stumps, race gear and the sharks. A card
// sets the registers aside for the longest way through a program whichever way a pixel goes, so everybody paid for all of that: two
// thirds of what drawing a crowd cost. Here is what a whole, living person needs and no more, in two builds:
//   people.frag      near: every pore and thread (people.glsl), pixel for pixel what cube.frag's branch gives
//   people_far.frag  PEOPLE_FAR, with cube_skin.vert's VIBE_SKIN_FAR: small on the screen - the same pictures, dyes, uniforms and hair,
//                    without what is finer than a pixel there: pores, freckles, the iris behind its cornea
// Who is wounded, burnt, in race gear or not of the cast is drawn by cube_gbuf_skin as before. VIBE_ONE_PEOPLE_PROGRAM=1: everybody (to compare).
#include "depth_conv.glsl"

layout(location = 0) in vec3 vNormal;
layout(location = 2) in vec3 vWorldPos;
layout(location = 4) in vec2 vUv;
layout(location = 5) flat in vec4 vTexParams;      // (.z: his first palette row)
#ifdef PEOPLE_FAR
layout(location = 6) in vec2 vGrown;
#define vObjectPos vec3(0.0, vGrown)               // (people_mh_surface: how much of the skin his haircut and his beard cover)
const vec3 vObjectNormal = vec3(0.0, 1.0, 0.0);    // (no open mouth)
#else
layout(location = 6) in vec3 vObjectPos;
layout(location = 7) in vec3 vObjectNormal;
#endif
layout(location = 8) in vec4 vPrevClip;
layout(location = 9) in vec3 vShellBase;           // (the place on him at rest)

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outMotion;
layout(location = 2) out vec4 outGBuffer0;
layout(location = 3) out vec4 outGBuffer1;

#include "octa_normal.glsl"
#include "scene_ubo.glsl"
const int kTextureCount = 99;      // (as cube.frag)
layout(set = 0, binding = 3) uniform sampler2D u_albedo[kTextureCount];
layout(set = 0, binding = 4) uniform sampler2D u_normal[kTextureCount];

#define PEOPLE_LIVING 1
#include "people.glsl"

void main() {
    const int region = int(floor(vUv.x * 0.25));
    if (!gl_FrontFacing && region != 18 && region != 19 && region != 26 && region != 28) discard;      // (only a garment has an inside)
    vec3 N = normalize(vNormal), pTu, pTv, pgu, pgv;
    vec2 pdu1, pdu2;
    const vec2 uv = vec2(vUv.x - 4.0 * float(region), vUv.y);
    people_uv_frame(uv, N, pTu, pTv, pgu, pgv, pdu1, pdu2);
    g_people_rest = vShellBase;
    vec3 col = people_mh_surface(region, uv, int(vTexParams.z + 0.5), N, pgu, pgv, pTu, pTv, pdu1, pdu2, vec3(0.0));
    people_white_cloth(col);
    if (g_people_mat == 1) g_people_mat = kPeoplePlain;
    outMotion = vPrevClip.w > 0.0 ? gl_FragCoord.xy * scene.viewport.zw - (0.5 * vPrevClip.xy / vPrevClip.w + 0.5) - scene.restir_params.zw : vec2(0.0);
    outColor = vec4(col, 1.0);
    outGBuffer0 = vec4(clamp(col, 0.0, 1.0), float(g_people_mat) / 255.0);
    outGBuffer1 = people_gbuf1(N, vec4(octa_encode(N), clamp(g_people_rough, 0.04, 1.0), 0.0));
}
