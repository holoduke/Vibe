#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"
// Fallback for non-deferred rendering and moving props when the GPU store is disabled.
// Match the same local coordinates and material response as the tiled pass.
#include "decal_looks.glsl"
#include "bullet_mark.glsl"

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vTint;
layout(location = 2) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PC {
    mat4 mvp;
    mat4 model;
    mat4 inv_vp;
    vec4 color;
    vec4 emissive;
    vec4 tex_params;
    vec4 grass_params;
} pc;

#include "scene_ubo.glsl"

layout(set = 0, binding = 29) uniform sampler2D u_scene_depth;

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    float z_buf = texelFetch(u_scene_depth, px, 0).r;
    if (dz_std(z_buf) >= 0.9999999) discard;
    vec2 suv = gl_FragCoord.xy * scene.viewport.zw;
    vec4 wp4 = pc.inv_vp * vec4(suv * 2.0 - 1.0, z_buf, 1.0);
    vec3 P = wp4.xyz / wp4.w;

    vec3  C = pc.color.xyz;
    float R = pc.color.w;
    vec3  N = pc.emissive.xyz;
    vec3  X = pc.tex_params.xyz;
    vec3  Z = cross(N, X);
    float seed = pc.tex_params.w;
    int mat = int(pc.grass_params.x+.5);
    float life = pc.emissive.w;

    vec3  d = P - C;
    float h = dot(d, N);
    if (abs(h) > pc.grass_params.y) discard;
    float along = dot(d,X) - h * pc.grass_params.w / pc.grass_params.y;
    vec2  q = vec2(along/pc.grass_params.z, dot(d,Z)/R);
    float r = length(q);
    if (r >= 1.0) discard;

    // Surface normal from the depth-reconstructed position: fade the
    // projection out on faces turned away from the decal axis (stops the
    // mark smearing down the side of a corner it wraps around).
    vec3 sn = cross(dFdx(P), dFdy(P));
    float snl = length(sn);
    float facing = 1.0;
    if (snl > 1e-12) {
        sn /= snl;
        if (dot(sn, scene.camera_pos.xyz - P) < 0.0) sn = -sn;
        facing = smoothstep(0.15, 0.55, dot(sn, N));
    }
    // Soft falloff toward the projection depth limit.
    facing *= 1.0 - smoothstep(0.6, 1.0, abs(h) / pc.grass_params.y);
    if (facing <= 0.002) discard;

    GdLook mark;
    if (mat >= bmFirst) {
        vec3 eye = scene.camera_pos.xyz - P;
        float shift;
        mark = bullet_surface(mat-bmFirst,q,seed,life*facing,vec3(.2),N,
                              X*pc.grass_params.z,N,Z*R,normalize(eye),
                              R*.5*scene.viewport.y/max(length(eye),.1),shift);
    } else {
        mark = gd_look(mat, true, vec3(q.x,h/pc.grass_params.y,q.y),d,X,N,Z,life*facing,seed,1.,vec3(.2),N,.8,.3);
    }
    if (mark.a < .002) discard;
    vec3 light = scene.sky_color.rgb*.35 + scene.sun_color.rgb*scene.sun_color.a*.25;
    outColor = vec4(mark.col*light*mark.a,mark.a);
}
