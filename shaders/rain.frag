#version 460
#extension GL_GOOGLE_include_directive : require
// RAIN ON THE GPU (2026-12-13): the streaks, crowns and rings of rain.vert, premultiplied alpha.
// A drop covers little of what is behind it and sends on the light round it: the colour is the
// light rain.vert worked out x the coverage; the alpha (what it hides) is a quarter of that.
// Soft against the scene's depth, none under a roof (the shelter map).

layout(push_constant) uniform PC {
    mat4 mvp;
    mat4 model;
    mat4 prev_mvp;
    vec4 color;
    vec4 emissive;
    vec4 tex_params;
    vec4 grass_params;
} pc;

#include "depth_conv.glsl"
#include "scene_ubo.glsl"
#define WX_SHELTER_MAP
#include "weather_surface.glsl"
layout(set = 0, binding = 29) uniform sampler2D u_scene_depth;

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vLight;
layout(location = 2) in vec4 vInfo;
layout(location = 0) out vec4 outColor;

void main() {
    int kind = int(vInfo.z + 0.5);
    float a;
    if (kind == 0) {
        // a streak: soft across; along it faint at the tail, brightest toward the head, the head itself soft (no
        // square end: the drop is round and the shutter opens and closes gradually)
        float al = vInfo.w;
        a = vInfo.x * exp(-vInfo.y * vInfo.y * 3.5) * 0.8 * smoothstep(0.0, 0.7, al) * (1.0 - smoothstep(0.85, 1.0, al));
    } else if (kind == 1) {
        // a crown: a fan of droplets, thicker at its foot
        float up = vInfo.w * 0.5 + 0.5;
        a = vInfo.x * exp(-vInfo.y * vInfo.y * 2.5) * (1.0 - up * 0.7) * 0.9;
    } else {
        // a ring: a thin bright circle spreading out to the quad's edge
        float r = length(vec2(vInfo.y, vInfo.w));
        a = vInfo.x * exp(-pow((r - 0.8) / 0.13, 2.0)) * 0.7;
    }
    if (a < 0.002) discard;
    // under a roof: no rain
    if (wx_cover(vWorld).x > 0.5) discard;
    // soft where it meets the scene (no hard line where a streak goes into the ground or a wall)
    vec2 suv = gl_FragCoord.xy * scene.viewport.zw;
    float zb = texelFetch(u_scene_depth, ivec2(gl_FragCoord.xy), 0).r;
    if (dz_std(zb) < 0.9999) {
        vec4 wp = pc.prev_mvp * vec4(suv * 2.0 - 1.0, zb, 1.0);
        float sd = distance(wp.xyz / wp.w, scene.camera_pos.xyz);
        float d = distance(vWorld, scene.camera_pos.xyz);
        a *= clamp((sd - d) / (kind == 0 ? 0.35 : 0.04) + (kind == 0 ? 0.0 : 1.0), 0.0, 1.0);
    }
    a = clamp(a, 0.0, 1.0);
    outColor = vec4(vLight * a, a * 0.25);
}
