#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"
// Pebbles off the wheels, colour pass (vk_engine/vehicles/pebbles.cpp): writes what cube.frag writes for a plain stone -
// the G-buffer (albedo + material 0, normal + roughness), the motion, and a plain lit colour for the forward path. The
// deferred pass lights and shadows it like the rest of the world.
layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec3 vColor;
layout(location = 2) in vec3 vObj;
layout(location = 3) in vec4 vPrevClip;
layout(location = 4) flat in float vSeed;
layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outMotion;
layout(location = 2) out vec4 outGBuffer0;
layout(location = 3) out vec4 outGBuffer1;
#include "scene_ubo.glsl"

vec2 octa_encode(vec3 n) {                       // (cube.frag's)
    n /= (abs(n.x) + abs(n.y) + abs(n.z));
    vec2 e = (n.z >= 0.0) ? n.xy : ((1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0));
    return e * 0.5 + 0.5;
}
float pb_hash(vec3 p) { return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453); }
float pb_noise(vec3 p) {
    vec3 i = floor(p), f = fract(p), u = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(pb_hash(i), pb_hash(i + vec3(1, 0, 0)), u.x), mix(pb_hash(i + vec3(0, 1, 0)), pb_hash(i + vec3(1, 1, 0)), u.x), u.y),
               mix(mix(pb_hash(i + vec3(0, 0, 1)), pb_hash(i + vec3(1, 0, 1)), u.x), mix(pb_hash(i + vec3(0, 1, 1)), pb_hash(i + vec3(1, 1, 1)), u.x), u.y), u.z);
}

void main() {
    vec3 N = normalize(vNormal);
    {
        vec2 cur = gl_FragCoord.xy * scene.viewport.zw;
        outMotion = vPrevClip.w > 0.0 ? (cur - (vPrevClip.xy / vPrevClip.w * 0.5 + 0.5)) - scene.restir_params.zw : vec2(0.0);
    }
    // (the stone's own grain: patches of a lighter and a darker mineral, in its own frame so they turn with it)
    float g = pb_noise(vObj * 5.0 + vSeed) * 0.65 + pb_noise(vObj * 13.0 + vSeed * 1.7) * 0.35;
    // (its underside is darker: the ground takes the sky from it - with the shade drawn under it in the FX pass, what
    //  keeps a lying stone from floating)
    vec3 col = vColor * (0.74 + 0.52 * g) * (0.6 + 0.4 * smoothstep(-0.7, 0.3, N.y));
    // (wet ground: its stones are dark and a little glossy)
    float wet = scene_wet();
    col *= mix(1.0, 0.62, wet);
    float rough = mix(0.90, 0.55, wet);
    vec3 L = normalize(scene.sun_direction.xyz);
    outColor = vec4(col * (scene.sun_color.rgb * scene.sun_color.a * max(dot(N, L), 0.0) + scene.sky_color.rgb * 0.35 * (0.5 + 0.5 * N.y)), 1.0);
    outGBuffer0 = vec4(clamp(col, vec3(0.0), vec3(1.0)), 0.0);
    outGBuffer1 = vec4(octa_encode(N), rough, 0.0);
}
