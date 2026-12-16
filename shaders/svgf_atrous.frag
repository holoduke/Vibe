#version 460
#include "depth_conv.glsl"
#include "finite.glsl"
#include "octa_normal.glsl"

// Filter RGB only. Scene alpha carries sky coverage and FX transmission
// into sky fill and both internal temporal paths.
layout(location=0) out vec4 outColor;
layout(set=0, binding=0) uniform sampler2D u_color;
layout(set=0, binding=1) uniform sampler2D u_depth;
layout(set=0, binding=2) uniform sampler2D u_moments;
layout(set=0, binding=3) uniform sampler2D u_normals;
layout(push_constant) uniform Atrous { vec4 params; } at; // stride, sigma L, sigma Z, normal power

const float kernel[3] = float[](6.0, 4.0, 1.0);
const vec3 luma = vec3(0.299, 0.587, 0.114);

void main() {
    ivec2 ip = ivec2(gl_FragCoord.xy);
    ivec2 size = textureSize(u_color, 0);
    int stride = int(at.params.x);
    vec4 center = texelFetch(u_color, ip, 0);
    center.rgb = finite_clamp(center.rgb, 65504.0);
    float z = dz_std(texelFetch(u_depth, ip, 0).r);
    if (z >= 0.9999) {
        outColor = center;
        return;
    }

    vec2 m = texelFetch(u_moments, ip, 0).rg;
    float sd = sqrt(max(0.0, m.y - m.x * m.x)) + 0.01;
    float inv_l = 1.0 / (at.params.y * sd + 1e-4);
    // Relative inverse depth keeps the filter from crossing distant
    // silhouettes, even where standard device depth is almost one.
    float inv_z = 1.0 / max(0.025 * at.params.z * (1.0 - z), 1e-6);
    bool normals = at.params.w > 0.0;
    vec3 n = normals ? octa_decode(texelFetch(u_normals, ip, 0).xy) : vec3(0.0);
    // Use temporal moments for the variance only. The current sample
    // must keep its full weight even above the moments pass's HDR cap.
    float center_luma = dot(center.rgb, luma);
    float weight = 36.0;
    vec3 sum = center.rgb * weight;
    for (int j = -2; j <= 2; ++j) {
        for (int i = -2; i <= 2; ++i) {
            if (i == 0 && j == 0) continue;
            ivec2 q = ip + ivec2(i, j) * stride;
            if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, size))) continue;
            float depth = dz_std(texelFetch(u_depth, q, 0).r);
            float dz = abs(depth - z) * inv_z;
            if (depth >= 0.9999999 || dz > 8.0) continue;
            vec3 c = finite_clamp(texelFetch(u_color, q, 0).rgb, 65504.0);
            float w = kernel[abs(i)] * kernel[abs(j)] * exp(-dz - abs(dot(c, luma) - center_luma) * inv_l);
            if (normals) {
                vec3 nq = octa_decode(texelFetch(u_normals, q, 0).xy);
                w *= pow(clamp(dot(n, nq), 0.0, 1.0), at.params.w);
            }
            sum += c * w;
            weight += w;
        }
    }
    outColor = vec4(sum / weight, center.a);
}
