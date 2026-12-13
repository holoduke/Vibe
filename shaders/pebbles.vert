#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"
// Pebbles off the wheels (vk_engine/vehicles/pebbles.cpp; engine/pebbles.h): small stone meshes (the stone carpet's
// shapes), one instance a stone - its place from an origin near the eye (so the numbers stay small), its width, its
// turn as a quaternion, where it was last frame (the motion vector and the streak), its colour.
// Three draws use it: the G-buffer (pebbles.frag) and, in the FX pass (pebbles_fx.frag), the shade on the ground under a
// stone that lies or rolls (emissive.z = 1: the mesh pressed flat) and the stones in the air once more over the dust.
layout(location = 0) in vec3 inPos;        // the stone, 1 m across, its middle the origin
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(location = 3) in vec4 iPosSize;     // = pebbles::Inst
layout(location = 4) in vec4 iQuat;
layout(location = 5) in vec4 iPrev;        // .w: its real width (the drawn one is never under a pixel or two); < 0 in an arch
layout(location = 6) in vec4 iColSeed;

#include "scene_ubo.glsl"

layout(push_constant) uniform PC {
    mat4 mvp;            // the view-projection
    mat4 model;
    mat4 prev_mvp;       // last frame's
    vec4 color;          // xyz the instances' origin (world)
    vec4 emissive;       // x: drawn this share of its distance nearer the eye (the FX pass: it must pass the depth already written); y: the streak, in frames of travel; z: 1 = the shade under it
    vec4 tex_params;
    vec4 grass_params;
} pc;

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec3 vColor;
layout(location = 2) out vec3 vObj;
layout(location = 3) out vec4 vPrevClip;
layout(location = 4) flat out float vSeed;
layout(location = 5) out vec3 vWorld;

vec3 qrot(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }

void main() {
    float size = iPosSize.w;
    vec3 l;
    if (pc.emissive.z > 0.5) {
        // THE SHADE: the mesh pressed flat, 1.9 widths across, on the ground under the stone (which stands 0.3 widths over
        // it: pebbles.cpp), half a centimetre up. Nothing under a stone in an arch.
        l = vec3(inPos.x * 1.9 * size, 0.005 - 0.3 * size + inPos.y * 0.002, inPos.z * 1.9 * size);
        if (iPrev.w < 0.0) l = vec3(0.0);
    } else {
        l = qrot(iQuat, inPos * size);
        // THE STREAK: a stone in the air is drawn stretched back along the way it came this frame - its trailing half
        // left behind by `emissive.y` frames of travel, 10 cm at most and never over three of its drawn widths; a big
        // stone (over 2.5 cm) by less: a clod is a clod, not a blade. One on the ground has not moved: none.
        vec3 trav = iPosSize.xyz - iPrev.xyz;
        float tl = length(trav);
        if (tl > 1e-4) {
            float back = min(min(tl * pc.emissive.y, 0.10), 3.0 * size) * clamp(0.025 / max(abs(iPrev.w), 1e-3), 0.3, 1.0);
            float t = clamp(-dot(l, trav / tl) / (0.5 * size) + 0.2, 0.0, 1.0);
            l -= (trav / tl) * (back * t);
        }
    }
    // (from the eye first - small numbers -, then the eye's own clip position: the sum without the world's big numbers
    //  per vertex, as cube.vert does for meshes whose vertices are world positions)
    precise vec3 from_eye = (pc.color.xyz - scene.camera_pos.xyz) + (iPosSize.xyz + l);
    from_eye *= 1.0 - pc.emissive.x;
    precise vec4 e_clip = pc.mvp * vec4(scene.camera_pos.xyz, 1.0);
    precise vec4 r_clip = pc.mvp * vec4(from_eye, 0.0);
    gl_Position = e_clip + r_clip;
    vPrevClip = pc.prev_mvp * vec4(pc.color.xyz, 1.0) + pc.prev_mvp * vec4(iPrev.xyz + l, 0.0);
    vNormal = qrot(iQuat, inNormal);
    vColor = iColSeed.rgb;
    vObj = inPos;
    vSeed = iColSeed.a;
    vWorld = pc.color.xyz + iPosSize.xyz + l;
}
