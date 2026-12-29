#version 460
#extension GL_GOOGLE_include_directive : require
// A block of a place far away (far_sectors.vert): lit by the sun and the sky, seen through the same air as the land it stands on, its
// windows' light at night. Blended into the lit picture (premultiplied, its share of a sky pixel taken from the sky behind it).
// WHAT STANDS BEFORE IT: beyond 3.9 km the land has one depth for all of it (0.999989, dz_cap), so there the march's own record says how
// far the ground of the pixel is.
#include "depth_conv.glsl"
#include "scene_ubo.glsl"
layout(set = 0, binding = 80) uniform sampler2D u_scene_depth;      // (in the layout it has outside the effects pass: this is drawn before that)
layout(set = 0, binding = 30) uniform sampler2D u_skyview;
layout(set = 0, binding = 64, rgba32f) uniform readonly image2D u_hits;
#include "ground_haze.glsl"
#include "sky_light.glsl"

layout(location = 0) in vec3 vWorld;
layout(location = 1) flat in vec3 vNormal;
layout(location = 2) flat in vec3 vColor;
layout(location = 3) flat in vec2 vCover;
layout(location = 4) in vec3 vRooms;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PC {
    mat4  mvp;
    vec4  origin;
    vec4  axes;
    vec4  grid;
    vec4  eye;
    uvec4 cells;
    vec4  light;         // zw the part of the hit record this frame fills, over the picture's size
    vec4  far;
} pc;

// THE LIT ROOMS OF A TOWER, taken together in clusters of 1, 2, 4 .. that stay about two pixels wide: as fg_clusters in facade_glass.glsl
// does it for the real model, so that nothing changes where this one takes over. 1 on average; bound to the wall, so nothing flickers.
float fs_hash(vec2 p) { vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float fs_rooms(vec2 on, float px) {
    const float lit = 0.34;
    vec2  id = on / vec2(5.4, 4.0);
    float l = clamp(log2(max(px / 4.0 * 2.2, 1.0)), 0.0, 6.0), l0 = floor(l);
    float a = fs_hash(floor(id / exp2(l0)) + 200.0 + 3.1 * l0), b = fs_hash(floor(id / exp2(l0 + 1.0)) + 200.0 + 3.1 * (l0 + 1.0));
    return mix(1.0, mix(step(a, lit) / lit, step(b, lit) / lit, l - l0), 1.0 / (1.0 + 0.35 * l));
}

void main() {
    vec3  to = vWorld - pc.eye.xyz;
    float d = length(to);
    vec3  rd = to / d;
    float raw = texelFetch(u_scene_depth, ivec2(gl_FragCoord.xy), 0).r, zs = dz_std(raw);
    if (zs < 0.9999999) {
        if (abs(zs - 0.999989) < 4e-7) {
            vec2  hit = imageLoad(u_hits, ivec2(gl_FragCoord.xy * pc.light.zw)).xy;
            // (a record below nought is water shaded already: as far as its level lies along the ray)
            float land = hit.y < 0.0 ? (pc.eye.y - scene.water_params.y) / max(-rd.y, 1e-4) : hit.x;
            if (land > 1.0 && d > land * 1.012 + 25.0) discard;
        } else {
#ifdef VIBE_REVZ
            if (gl_FragCoord.z < raw) discard;
#else
            if (gl_FragCoord.z > raw) discard;
#endif
        }
    }
    vec3 L = normalize(scene.sun_direction.xyz);
    vec3 sun = scene.sun_color.rgb * scene.sun_color.a;
    // (a small one is paler than its roofs: its walls, yards and lanes, which are in the same pixel)
    vec3 own = mix(mix(vColor, vec3(0.46, 0.42, 0.36), 0.5), vColor, smoothstep(0.7, 1.0, vCover.x));
    vec3 lit = own * (sun * max(dot(vNormal, L), 0.0) + sky_irradiance(vNormal) + sun * 0.06 * (0.6 - 0.4 * vNormal.y));
    lit = ground_haze(lit, d, rd, L);
    // (its light is added, not laid over: a lamp in a pixel does not make the rest of it dark)
    vec3 lamps = vec3(1.0, 0.62, 0.28);
    if (vRooms.z > 0.0) lamps = mix(lamps, vec3(1.0, 0.86, 0.66) * fs_rooms(vRooms.xy, d * pc.grid.w), vRooms.z);
    vec3 glow = vCover.y > 0.0005 ? ground_haze(lamps * (vCover.y * 1.6), d, rd, L) - ground_haze(vec3(0.0), d, rd, L) : vec3(0.0);
    outColor = vec4(lit * vCover.x + max(glow, vec3(0.0)), vCover.x);
}
