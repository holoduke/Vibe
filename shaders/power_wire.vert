#version 460
// Expand the centreline at display resolution, after temporal reconstruction.
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 tangent;
layout(location = 2) in vec2 wire;       // signed radius in metres, fade

layout(push_constant) uniform PC {
    mat4 mvp;       // unjittered projection and view rotation
    mat4 model;     // [3].xyz eye in world coordinates
    mat4 prev_mvp;
    vec4 color;     // linear tint, focal length in display pixels
    vec4 emissive;
    vec4 tex_params; // NDC per output pixel, offset to jittered depth UV
    vec4 grass_params;
} pc;

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec2 vCross;
layout(location = 2) out float vFade;

void main() {
    vec4 p = pc.mvp * vec4(position - pc.model[3].xyz, 1.0);
    vec4 t = pc.mvp * vec4(tangent, 0.0);
    vec2 pixel = pc.tex_params.xy;
    // Differentiate the perspective divide along the wire. Adjacent spans of
    // the strip share this normal, so they meet without gaps at the bends.
    vec2 d = (t.xy * p.w - p.xy * t.w) / pixel;
    vec2 n = vec2(-d.y, d.x) * inversesqrt(max(dot(d,d), 1e-12));
    // Keep the offset in clip space until after clipping. A chord passing
    // through the eye plane still gets the right width at its visible end.
    float radius = abs(wire.x) * pc.color.w;
    float across = sign(wire.x) * max(p.w, radius + .5 * p.w);
    p.xy += n * across * pixel;
    gl_Position = p;
    vWorld = position;
    vCross = vec2(across, radius);
    vFade = wire.y;
}
