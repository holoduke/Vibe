#version 460
// lsd_capture.frag - the colour of a placed object seen from above, as the far ground will
// carry it (ground_lsd.glsl): the material's mean colour (its texture's smallest mip x its tint),
// the rock formations' tone (rock_form.glsl rf_colour, its mean), a plain tint where there is
// no texture. Colour only: the far ground lights it with its own normal. Out: sqrt(colour), 1.
layout(location = 0) in vec3 vN;
layout(location = 1) in vec3 vW;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PC {
    mat4 mvp;
    mat4 model;
    mat4 prev_mvp;
    vec4 color;
    vec4 emissive;
    vec4 tex_params;
    vec4 grass_params;
} pc;

const int kTextureCount = 99;     // (cube.frag kTextureCount)
layout(set = 0, binding = 3) uniform sampler2D u_albedo[kTextureCount];

#include "sea_cliffs.glsl"      // (scl_colour)

void main() {
    int ai = int(pc.tex_params.x + 0.5 * sign(pc.tex_params.x));
    int ni = int(pc.tex_params.y + 0.5 * sign(pc.tex_params.y));
    vec3 c = pc.color.rgb;
    // (what faces the sky is seen most from above: a slanting face a little darker, as a mean of its shade)
    float up = clamp(normalize(vN).y, 0.0, 1.0);
    if (ni == -9)       c = vec3(0.122, 0.116, 0.107) * pc.color.rgb;        // rock formation (the mean of rf_colour's dark basalt)
    // THE SEA CLIFFS: their own colour, by the function that draws them and the ground between them (0.74: that ground's
    // factor, terrain_rm_shading_helpers.glsl). A number of its own stood here, the white chalk they were until they
    // became black basalt: from 500 m on the ground between the walls went pure white (2026-12-28).
    else if (ni == -10) c = 0.74 * scl_colour(vW, 1.0 - smoothstep(0.66, 0.84, up)) * pc.color.rgb;
    else if (ni == -11 || ni == -12) c = vec3(0.80, 0.66, 0.50) * pc.color.rgb;   // white sandstone (sandstone_region.glsl kSandMeanColour)
    else if (ai >= 0 && ai < kTextureCount) c = textureLod(u_albedo[ai], vec2(0.5), 14.0).rgb * pc.color.rgb;
    c *= mix(0.75, 1.0, up);
    outColor = vec4(sqrt(clamp(c, vec3(0.0), vec3(1.0))), 1.0);
}
