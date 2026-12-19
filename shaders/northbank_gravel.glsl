// The prepared gravel and its loose edge chips share the terrain's
// world-space tyre history. Other gravel (yards, paths) stays firm.
#include "track_read.glsl"

#include "northbank_bounds.glsl"

const float gravel_lift = 0.058;
float gravel_near(vec3 p) {
    return 1.0 - smoothstep(13.0, 25.0, distance(p, scene.camera_pos.xyz));
}
float gravel_height(vec2 soil) {
    // The top dressing sits ~7 cm above the ground. Keep a little
    // material over the subgrade even at the bottom of a deep skid.
    return min(gravel_lift, soil.y * 0.72) - min(0.046, track_soil_depth(soil.x) * 0.58);
}

#ifdef GRAVEL_FRAGMENT
// Project a world offset onto the curved bed's two UV axes.
vec2 gravel_uv(vec2 delta, vec3 dx, vec3 dy, vec2 ux, vec2 uy) {
    float det = dx.x * dy.z - dx.z * dy.x;
    if (abs(det) < 1e-12) return vec2(0.0);
    return ((dy.z * delta.x - dy.x * delta.y) * ux +
            (dx.x * delta.y - dx.z * delta.x) * uy) / det;
}

// Intersect the view ray with the loose layer, starting at its highest
// possible ridge. One linear refinement between the last two samples.
// The shell lets the depth export stay conservative on both sides of a rut.
vec2 gravel_trace(vec3 p, vec3 n, float shell, out vec3 offset, out vec2 slope) {
    vec3 eye = normalize(scene.camera_pos.xyz - p);
    float incidence = dot(eye, n);
    vec3 ray = -eye * (n.y / max(0.10, incidence));
    float fade = clamp(shell / gravel_lift, 0.0, 1.0);
    offset = ray * shell;
    vec2 soil = track_soil(p.xz + offset.xz);
    slope = vec2(0.0);
    if (fade > 0.0 && (soil.x > 0.001 || soil.y > 0.0001)) {
        float travel = 0.0;
        float gap = shell - fade * gravel_height(track_soil(p.xz));
        float step_m = (gravel_lift + 0.046) * fade / 8.0;
        for (int i = 0; i < 8; ++i) {
            float next = travel + step_m;
            float after = shell - next - fade * gravel_height(track_soil(p.xz + ray.xz * next));
            if (after <= 0.0) {
                travel += step_m * gap / max(gap - after, 1e-6);
                break;
            }
            travel = next;
            gap = after;
        }
        offset = ray * travel;
        vec2 q = p.xz + offset.xz;
        soil = track_soil(q);
        const vec2 e = vec2(kTrkFineTexel, 0.0);
        slope = (fade / (2.0 * e.x)) * vec2(
            gravel_height(track_soil(q - e.xy)) - gravel_height(track_soil(q + e.xy)),
            gravel_height(track_soil(q - e.yx)) - gravel_height(track_soil(q + e.yx)));
    }
    return vec2(track_soil_mark(soil.x), smoothstep(0.003, 0.065, soil.y));
}

// Rounded, irregular facets among the finer scanned grains. The nearest
// two centres give a narrow contact shadow where neighbouring stones meet.
vec3 gravel_grain(vec2 uv, out float tone) {
    vec2 cell = floor(uv), f = fract(uv);
    float best = 4.0, second = 4.0, seed = 0.0;
    vec2 centre = vec2(0.0);
    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
        vec2 k = vec2(i,j);
        vec3 h = fract((cell + k).xyx * vec3(0.1031, 0.1030, 0.0973));
        h += dot(h, h.yxz + 33.33);
        h = fract((h.xxy + h.yzz) * h.zyx);
        vec2 r = f - k - (0.13 + 0.74 * h.xy);
        float d = dot(r,r);
        if (d < best) { second = best; best = d; centre = r; seed = h.z; }
        else second = min(second, d);
    }
    float top = smoothstep(0.0, 0.12, second - best);
    tone = mix(0.55, 0.77 + 0.66 * seed, top);
    return vec3(centre * (0.8 + 0.5 * seed) * top, seed);
}
#endif
