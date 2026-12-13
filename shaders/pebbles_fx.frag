#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"
// Pebbles off the wheels in the FX pass (vk_engine/vehicles/pebbles.cpp pebbles_draw_fx; after the smoke volume and the
// particles), two draws:
//  - OVER THE DUST. The stones in the air were written into the G-buffer like every stone, and then the wheel's own dust
//    - drawn after, over everything - hid the whole spray. So they are drawn once more here: tested against the scene's
//    depth (a stone behind the car stays behind it), not against the dust, lit there and then, premultiplied into the lit
//    picture as the particles are.
//  - THE SHADE under a stone that lies or rolls (emissive.z = 1; pebbles.vert presses the mesh flat on the ground): dark
//    in the middle, soft to nothing at the rim.
layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec3 vColor;
layout(location = 2) in vec3 vObj;
layout(location = 3) in vec4 vPrevClip;
layout(location = 4) flat in float vSeed;
layout(location = 5) in vec3 vWorld;
layout(location = 0) out vec4 outColor;
#include "scene_ubo.glsl"
layout(set = 0, binding = 29) uniform sampler2D u_scene_depth;
#include "fx_fog.glsl"

layout(push_constant) uniform PC {
    mat4 mvp;
    mat4 model;
    mat4 prev_mvp;
    vec4 color;
    vec4 emissive;       // z: 1 = the shade under a stone
    vec4 tex_params;
    vec4 grass_params;
} pc;

float pb_hash(vec3 p) { return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453); }
float pb_noise(vec3 p) {
    vec3 i = floor(p), f = fract(p), u = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(pb_hash(i), pb_hash(i + vec3(1, 0, 0)), u.x), mix(pb_hash(i + vec3(0, 1, 0)), pb_hash(i + vec3(1, 1, 0)), u.x), u.y),
               mix(mix(pb_hash(i + vec3(0, 0, 1)), pb_hash(i + vec3(1, 0, 1)), u.x), mix(pb_hash(i + vec3(0, 1, 1)), pb_hash(i + vec3(1, 1, 1)), u.x), u.y), u.z);
}

void main() {
    if (pc.emissive.z > 0.5) {
        // (the mesh is 1 m across: 0 in the middle, 1 at the rim)
        float r = length(vObj.xz) * 2.0;
        float a = 0.45 * (1.0 - smoothstep(0.25, 1.0, r));
        outColor = vec4(0.0, 0.0, 0.0, a);
        return;
    }
    vec3 N = normalize(vNormal);
    vec3 V = normalize(scene.camera_pos.xyz - vWorld);
    float g = pb_noise(vObj * 5.0 + vSeed) * 0.65 + pb_noise(vObj * 13.0 + vSeed * 1.7) * 0.35;
    vec3 col = vColor * (0.74 + 0.52 * g) * mix(1.0, 0.62, scene_wet());
    float vis; vec3 local;
    fxf_light(vWorld, -V, vis, local);
    vec3 L = normalize(scene.sun_direction.xyz);
    vec3 sun = scene.sun_color.rgb * scene.sun_color.a;
    // THE LIGHT (round 3). The fog volume's visibility is that of the AIR at the stone - inside the wheel's dust it says
    // "shadow", the sun's term went to nothing and what was left was the sky's blue: pale blue-grey shards on a brown
    // track. Now: the sun never under 45 % (dust is not a wall), wrapped a little round the stone; the ambient is the sky
    // with most of its colour taken out plus the sun's light thrown back by the ground under the stone; its underside
    // darker, as the deferred pass's stones are (pebbles.frag).
    float sunk = mix(0.45, 1.0, vis);
    float ndl = max(dot(N, L), 0.0) * 0.85 + 0.15 * (0.5 + 0.5 * dot(N, L));
    vec3 sky = mix(scene.sky_color.rgb, vec3(dot(scene.sky_color.rgb, vec3(0.2126, 0.7152, 0.0722))), 0.7);
    vec3 amb = sky * (0.26 + 0.16 * N.y) + sun * (0.10 * (0.5 - 0.5 * N.y) + 0.04);
    float under = 0.6 + 0.4 * smoothstep(-0.7, 0.3, N.y);
    vec3 lit = col * ((sun * sunk * ndl + amb) * under + local);
    const float a = 0.94;
    outColor = vec4(fxf_fog(lit * a, a, distance(scene.camera_pos.xyz, vWorld)), a);
}
