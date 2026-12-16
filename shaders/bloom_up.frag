#version 460

// Bloom upsample, 9-tap "tent" filter, additively blended into the larger
// mip via a fragment-shader output and pipeline blend (additive).

layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 0) uniform sampler2D src;  // smaller mip

layout(push_constant) uniform PC {
    vec4 src_extent;
    vec4 dst_extent;
    vec4 params;       // x: filter_radius_in_src_texels (default 1.0)
} pc;

void main() {
    vec2 uv = gl_FragCoord.xy * pc.dst_extent.zw;
    float r = pc.params.x;
    if (r <= 1.0) {
        // The separable tent covers at most four source texels per axis.
        // Pair adjacent weights so four bilinear reads exactly reconstruct
        // all nine taps, including fractional phases on odd-sized mips.
        vec2 x = uv * pc.src_extent.xy - 0.5;
        vec2 f = fract(x);
        vec2 a = 0.25 * max(r - f, 0.0);
        vec2 d = 0.25 * max(r + f - 1.0, 0.0);
        vec2 right = f + a - d;
        vec2 base = floor(x) + 0.5;
        vec2 lo = (base - a / max(1.0 - right, 1e-6)) * pc.src_extent.zw;
        vec2 hi = (base + 1.0 + d / max(right, 1e-6)) * pc.src_extent.zw;
        vec3 top = mix(textureLod(src, lo, 0.0).rgb,
                       textureLod(src, vec2(hi.x, lo.y), 0.0).rgb, right.x);
        vec3 bottom = mix(textureLod(src, vec2(lo.x, hi.y), 0.0).rgb,
                          textureLod(src, hi, 0.0).rgb, right.x);
        outColor = vec4(mix(top, bottom, right.y), 1.0);
        return;
    }
    vec2 t = pc.src_extent.zw * r;

    // 3x3 tent kernel (1, 2, 1 / 2, 4, 2 / 1, 2, 1) / 16:
    vec3 sum = vec3(0.0);
    sum += texture(src, uv + t * vec2(-1,  1)).rgb * 1.0;
    sum += texture(src, uv + t * vec2( 0,  1)).rgb * 2.0;
    sum += texture(src, uv + t * vec2( 1,  1)).rgb * 1.0;
    sum += texture(src, uv + t * vec2(-1,  0)).rgb * 2.0;
    sum += texture(src, uv + t * vec2( 0,  0)).rgb * 4.0;
    sum += texture(src, uv + t * vec2( 1,  0)).rgb * 2.0;
    sum += texture(src, uv + t * vec2(-1, -1)).rgb * 1.0;
    sum += texture(src, uv + t * vec2( 0, -1)).rgb * 2.0;
    sum += texture(src, uv + t * vec2( 1, -1)).rgb * 1.0;
    outColor = vec4(sum * (1.0 / 16.0), 1.0);
}
