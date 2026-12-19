// Project the same swept sphere used for foliage frustum culling. For one
// screen axis u = N / D, a world offset q changes u by exactly
// dot(n - u*d, q) / (D + dot(d, q)), where n and d are the spatial rows
// of N and D. Bound the numerator and the positive divisor separately.
// The terrain test also covers a vertical sweep of half a metre.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::foliage_occlusion {
using glm::vec2;
using glm::vec3;
using glm::min;
using glm::max;
#define FOLIAGE_FN inline
#else
#include "hiz_test.glsl"
#define FOLIAGE_FN
#endif

FOLIAGE_FN float foliage_nearest(vec3 d, float depth, float r, float lift) {
    return depth - r * length(d) + min(d.y * lift, 0.f);
}

FOLIAGE_FN vec2 foliage_interval(vec3 n, vec3 d, float u, float nearest, float r, float lift) {
    vec3 axis = n - u * d;
    float reach = r * length(axis);
    float rise = axis.y * lift;
    return vec2(u) + vec2(-reach + min(rise, 0.f), reach + max(rise, 0.f)) / nearest;
}

#undef FOLIAGE_FN
#ifdef __cplusplus
} // namespace vibe::foliage_occlusion
#else

bool foliage_hidden(sampler2DArray hiz, int mode, vec3 c, float r, mat4 prev_vp, vec4 pl[6], vec3 eye) {
    vec3 v = c - eye;
    if (dot(v, v) <= (r + 0.25) * (r + 0.25)) return false;
    vec3 dx = pl[0].xyz + pl[1].xyz;
    vec3 dy = pl[2].xyz + pl[3].xyz;
    vec2 depth = vec2(dot(dx, v), dot(dy, v));
    if (any(lessThanEqual(depth, vec2(1e-4)))) return false;
    vec2 uv = vec2(dot(pl[0].xyz, v), dot(pl[2].xyz, v)) / depth;

    if ((mode & HIZ_PREV) != 0) {
        vec4 clip = prev_vp * vec4(c, 1.0);
        mat4 rows = transpose(prev_vp);
        vec3 dw = rows[3].xyz;
        float w = foliage_nearest(dw, clip.w, r, 0.0);
        if (w > 1.0) {
            vec2 ndc = clip.xy / clip.w;
            vec2 x = foliage_interval(rows[0].xyz, dw, ndc.x, w, r, 0.0);
            vec2 y = foliage_interval(rows[1].xyz, dw, ndc.y, w, r, 0.0);
            vec2 motion = abs(uv - (ndc * 0.5 + 0.5)) * 1.5;
            vec2 lo = vec2(x.x, y.x) * 0.5 + 0.5 - motion;
            vec2 hi = vec2(x.y, y.y) * 0.5 + 0.5 + motion;
            // Never extrapolate history across a screen edge.
            if (all(greaterThanEqual(lo, vec2(0))) && all(lessThanEqual(hi, vec2(1)))) {
                vec2 kc = hiz_zterms(prev_vp);
                float zhi = hiz_std_at(kc, w / 1.003) - 1.2e-7;
                if (hiz_rect_all(hiz, 0, lo, hi, hiz_std_at(kc, 1.0), zhi, 0.5)) return true;
            }
        }
    }

    if ((mode & HIZ_TERR) == 0) return false;
    float nx = foliage_nearest(dx, depth.x, r, 0.5);
    float ny = foliage_nearest(dy, depth.y, r, 0.5);
    if (min(nx, ny) <= 1e-4) return false;
    float zhi = nx / length(dx) / 1.003 - 0.25;
    if (zhi < 1.0) return false;
    vec2 x = foliage_interval(pl[0].xyz, dx, uv.x, nx, r, 0.5);
    vec2 y = foliage_interval(pl[2].xyz, dy, uv.y, ny, r, 0.5);
    // This layer is rendered from the current view. At the edges only
    // the on-screen part needs to be covered. hiz_rect_all clamps it.
    return hiz_rect_all(hiz, 1, vec2(x.x, y.x), vec2(x.y, y.y), 1.0, zhi, 1.0);
}
#endif
