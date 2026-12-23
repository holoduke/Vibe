#version 460
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
// The wild animals and the street cats into a shadow map (depth only): the skinning of cube.vert skin_cat, position only.
// color.xy: the address of this animal's joints. Drawn by people/wildlife.cpp from clutter_shadow.cpp.
layout(location = 0) in vec3 inPosition;
layout(location = 2) in vec2 inUv;
layout(push_constant) uniform PC { mat4 mvp; mat4 model; mat4 prev_mvp; uvec4 colorBits; } pc;
layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer Pose { mat4 joint[31]; };
void main() {
    Pose rig = Pose(pc.colorBits.xy);
    uint w = floatBitsToUint(inUv.y);
    vec4 a = rig.joint[w & 255u] * vec4(inPosition, 1.0), b = rig.joint[(w >> 8u) & 255u] * vec4(inPosition, 1.0);
    gl_Position = pc.mvp * mix(a, b, float((w >> 16u) & 255u) / 255.0);
}
