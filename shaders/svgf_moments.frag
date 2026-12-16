#version 460
#include "finite.glsl"

// Exponential moving averages of luminance and squared luminance.
// This pass writes only binding 3. No colour attachment is needed.
layout(set=0, binding=0) uniform sampler2D u_scene_color;
layout(set=0, binding=1) uniform sampler2D u_motion;
layout(set=0, binding=2) uniform sampler2D u_prev_moments;
layout(set=0, binding=3, rg32f) uniform writeonly image2D u_cur_moments;
layout(push_constant) uniform Moments { vec4 params; } mom;

void main() {
    ivec2 ip = ivec2(gl_FragCoord.xy);
    vec3 rgb = finite_clamp(texelFetch(u_scene_color, ip, 0).rgb, 16.0);
    float luma = dot(rgb, vec3(0.299, 0.587, 0.114));
    vec2 result = vec2(luma, luma * luma);
    if (mom.params.y > 0.5) {
        vec2 uv = gl_FragCoord.xy / vec2(textureSize(u_scene_color, 0));
        // Motion excludes projection jitter. The moments texture is on
        // the jittered grid, so restore the UV delta removed by cube.frag.
        vec2 prev_uv = uv - texelFetch(u_motion, ip, 0).rg - mom.params.zw;
        if (all(greaterThanEqual(prev_uv, vec2(0))) && all(lessThanEqual(prev_uv, vec2(1)))) {
            vec2 old = textureLod(u_prev_moments, prev_uv, 0.0).rg;
            if (!non_finite(old.x) && !non_finite(old.y)) {
                float gate = 4.0 * sqrt(max(0.0, old.y - old.x * old.x)) + 0.05;
                float reject = smoothstep(0.75 * gate, gate, abs(luma - old.x));
                result = mix(old, result, mix(mom.params.x, 1.0, reject));
            }
        }
    }
    imageStore(u_cur_moments, ip, vec4(result, 0.0, 0.0));
}
