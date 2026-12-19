#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"
#include "scene_ubo.glsl"
// Post processing samples full depth in SHADER_READ_ONLY_OPTIMAL.
layout(set = 0, binding = 80) uniform sampler2D u_scene_depth;
#include "fx_fog.glsl"

layout(push_constant) uniform PC {
    mat4 mvp;       // unjittered projection and view rotation
    mat4 model;     // [3].xyz eye in world coordinates
    mat4 prev_mvp;
    vec4 color;     // linear tint, focal length in display pixels
    vec4 emissive;
    vec4 tex_params; // NDC per output pixel, offset to jittered depth UV
    vec4 grass_params;
} pc;

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec2 vCross;
layout(location = 2) in float vFade;
layout(location = 0) out vec4 outColor;

void main() {
    // At less than one pixel, distribute the line between neighbouring
    // samples. The raster footprint stays one pixel wide at half maximum.
    vec2 pixels = vCross * gl_FragCoord.w;
    float d = abs(pixels.x), r = max(0.0, pixels.y);
    float a = r >= .5 ? clamp(r + .5 - d, 0.0, 1.0)
                      : max(.13, pow(2.0*r, .60)) * max(0.0, 1.0-d);
    a = vFade < 0.0 ? float(d < r) : a * vFade;
    if (a < .001) discard;

    // The full-resolution centreline never jitters. Only the lookup into the
    // scene depth follows the jitter. Interpolate visibility, never raw depth
    // between a nearby obstacle and the sky.
    vec2 uv = gl_FragCoord.xy * (.5 * pc.tex_params.xy);
    vec2 duv = uv + pc.tex_params.zw;
    vec2 size = vec2(textureSize(u_scene_depth, 0));
    duv = clamp(duv, .5 / size, 1.0 - .5 / size);
    vec4 z = dz_std(textureGather(u_scene_depth, duv, 0));
    vec4 visible = step(vec4(dz_std(gl_FragCoord.z)), z);
    vec2 f = fract(duv * size - .5);
    vec4 weights = vec4((1.-f.x)*f.y, f.x*f.y, f.x*(1.-f.y), (1.-f.x)*(1.-f.y));
    a *= dot(weights, visible);
    if (a < .001) discard;

    vec3 ray = vWorld - pc.model[3].xyz;
    float sunVis;
    vec3 local;
    fxf_light(vWorld, normalize(ray), sunVis, local);
    float edge = min(1.0, d / max(r,.5));
    vec3 light = scene.sun_color.rgb * (scene.sun_color.a * .42 * sunVis)
               + scene.sky_color.rgb * .22 + local * .5 + .012;
    vec3 lit = pc.color.rgb * (1.0 - .38 * edge * edge) * light;
    float background = max(max(z.x,z.y), max(z.z,z.w));
    outColor = vec4(fxf_fog_at(lit*a, a, length(ray), uv, background), a);
}
