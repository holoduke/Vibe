#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"
// Pebbles off the wheels, OVER THE DUST (vk_engine/vehicles/pebbles.cpp pebbles_draw_fx; the FX pass, after the smoke
// volume and the particles). The stones in the air were written into the G-buffer like every stone, and then the wheel's
// own dust - drawn after, over everything - hid the whole spray. So they are drawn once more here: tested against the
// scene's depth (a stone behind the car stays behind it), not against the dust, lit there and then - the sun through
// the froxel fog's visibility (shadows of the car, trees, clouds), the sky, the lamps - premultiplied into the lit
// picture as the particles are. Darker than the dust, lighter than a shadow: it reads against both.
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

float pb_hash(vec3 p) { return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453); }
float pb_noise(vec3 p) {
    vec3 i = floor(p), f = fract(p), u = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(pb_hash(i), pb_hash(i + vec3(1, 0, 0)), u.x), mix(pb_hash(i + vec3(0, 1, 0)), pb_hash(i + vec3(1, 1, 0)), u.x), u.y),
               mix(mix(pb_hash(i + vec3(0, 0, 1)), pb_hash(i + vec3(1, 0, 1)), u.x), mix(pb_hash(i + vec3(0, 1, 1)), pb_hash(i + vec3(1, 1, 1)), u.x), u.y), u.z);
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(scene.camera_pos.xyz - vWorld);
    float g = pb_noise(vObj * 5.0 + vSeed) * 0.65 + pb_noise(vObj * 13.0 + vSeed * 1.7) * 0.35;
    // (x 1.5: lit here they came out nearly black against the track - the first pictures)
    vec3 col = vColor * (0.74 + 0.52 * g) * mix(1.0, 0.62, scene_wet()) * 1.5;
    float vis; vec3 local;
    fxf_light(vWorld, -V, vis, local);
    vec3 L = normalize(scene.sun_direction.xyz);
    vec3 sun = scene.sun_color.rgb * scene.sun_color.a;
    // (the sky from above more than below; never black on its dark side)
    vec3 lit = col * (sun * vis * max(dot(N, L), 0.0) + scene.sky_color.rgb * (0.30 + 0.20 * N.y) + local + 0.01);
    const float a = 0.94;
    outColor = vec4(fxf_fog(lit * a, a, distance(scene.camera_pos.xyz, vWorld)), a);
}
