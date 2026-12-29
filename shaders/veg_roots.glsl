// veg_roots.glsl - a tree's roots laid on the ground as it is drawn (2026-12-12, agent "roots").
// The tree's mesh grows its roots on flat ground (src/engine/tree_roots.h); every root and flare
// vertex carries a weight w (0 near the trunk .. 1 out along the roots) in its material slot,
// v = 8 + 0.45 (0.02 + 0.98 w). Here such a vertex is lowered by the ground's drop from the trunk
// (dy = ground under it - ground under the trunk, when negative) and raised by w x dy where the ground
// rises: nothing stands in the air on the low side, the flare is buried by the slope on the high side
// and the roots come up to the surface further out. Then lowered by (1 - exposure) x 0.04 m x scale:
// exposure is the tree's own (its slope, the shore, the lawn, its number) - the same lines as
// tree_roots.h root_exposure / ground_offset: KEEP IN STEP.
// The ground: the home tile's height map, else the near-field bake round the camera (the two
// sources ground_paste.glsl gp_ground reads - keep in step); nowhere else (far away: unchanged).
// Needs before it: scene_ubo.glsl.
#ifndef VEG_ROOTS_GLSL
#define VEG_ROOTS_GLSL
#include "near_ground.glsl"

layout(set = 0, binding = 17) uniform sampler2D u_heightmap_full;
layout(set = 0, binding = 4)  uniform sampler2D u_normal[23];          // (slot 22: the near-field ground bake)
layout(set = 0, binding = 13) uniform sampler2D u_grass_mask;

// 0: no ground known here, 1: the home tile's map, 2: the near-field bake.
int vr_source(vec2 xz) {
    if (scene.globe_info.x < 0.5 && max(abs(xz.x), abs(xz.y)) < 1020.0) return 1;
    if (scene.globe_info.z < 0.5) return 0;
    vec3 nm = texelFetch(u_normal[22], ivec2(2, 0), 0).rgb * 255.0;
    if (abs(nm.r - 77.0) > 0.5 || abs(nm.g - 123.0) > 0.5 || abs(nm.b - 201.0) > 0.5) return 0;
    return 2;
}
vec2 vr_nf_origin() {
    vec3 na = texelFetch(u_normal[22], ivec2(0, 0), 0).rgb * 255.0, nb = texelFetch(u_normal[22], ivec2(1, 0), 0).rgb * 255.0;
#ifdef VIBE_METAL      // (a byte read back is not quite whole on Apple's GPUs: times 65536 the window lay tens of metres off)
    na = round(na); nb = round(nb);
#endif
    return (vec2(na.r * 65536.0 + na.g * 256.0 + na.b, nb.r * 65536.0 + nb.g * 256.0 + nb.b) - 8388608.0) * 64.0;
}
float vr_nf_texel(ivec2 i) {
    return near_ground_height(texelFetch(u_normal[22], i, 0).rgb);
}
// The ground's height at xz from `src`; `ok` false where that source has none.
float vr_ground(vec2 xz, int src, vec2 nf_org, out bool ok) {
    ok = false;
    if (src == 1) { ok = true; return textureLod(u_heightmap_full, xz / 2048.0 + 0.5, 0.0).r; }
    if (src == 2) {
        const float kNfSide = 1024.0;        // veg_stream.cpp kNfSide (ground_paste.glsl kGpNfSide) - keep in step
        vec2 l = xz - nf_org;
        if (any(lessThan(l, vec2(4.0))) || any(greaterThan(l, vec2(kNfSide - 5.0)))) return 0.0;
        // (bilinear on the decoded heights: the texture holds them as three bytes, filtering those is wrong at a carry)
        vec2 i0 = floor(l), f = l - i0;
        ivec2 i = ivec2(i0);
        float h00 = vr_nf_texel(i), h10 = vr_nf_texel(i + ivec2(1, 0)), h01 = vr_nf_texel(i + ivec2(0, 1)), h11 = vr_nf_texel(i + ivec2(1, 1));
        ok = true;
        return mix(mix(h00, h10, f.x), mix(h01, h11, f.x), f.y);
    }
    return 0.0;
}

// tree_roots.h root_exposure - keep in step.
float vr_exposure(float slope, float above_water, float lawn, float hash) {
    float e = 0.30 + 0.40 * hash + 1.30 * min(slope, 0.6);
    e += 0.35 * (1.0 - smoothstep(0.5, 4.0, above_water));
    e -= 0.25 * clamp(lawn, 0.0, 1.0);
    return clamp(e, 0.0, 1.0);
}

// Moves a root vertex (world position wp, normal N) of the tree standing at `base` (scale s,
// wind phase = its own number) onto the ground. w: the vertex's weight.
// lift: the drawn ground's mean rise over the height map round the foot (tree_roots.h encode_lift: the instance's
// rot_arch_phase.w = -(1 + cm)) - the roots stand on the ground as drawn, not on the height map under it.
void vr_follow_ground(inout vec3 wp, inout vec3 N, float w, vec3 base, float s, float phase, float lift) {
    // (what lies on the trunk's own wall stays with the trunk - tree_roots.h foot_hold, keep in step)
    float follow = 1.0 - (1.0 - w) * smoothstep(0.10, 0.80, (wp.y - base.y) / max(s, 0.01));
    wp.y += lift * follow;
    int src = vr_source(base.xz);
    if (src == 0) return;
    vec2 org = src == 2 ? vr_nf_origin() : vec2(0.0);
    bool ok0, ok1, okx0, okx1, okz0, okz1;
    float g0 = vr_ground(base.xz, src, org, ok0);
    float gv = vr_ground(wp.xz, src, org, ok1);
    if (!ok0 || !ok1) return;
    // the tree's slope, from the ground 2 m round its foot
    float gx = vr_ground(base.xz + vec2(2.0, 0.0), src, org, okx1) - vr_ground(base.xz - vec2(2.0, 0.0), src, org, okx0);
    float gz = vr_ground(base.xz + vec2(0.0, 2.0), src, org, okz1) - vr_ground(base.xz - vec2(0.0, 2.0), src, org, okz0);
    vec2 grad = (okx0 && okx1 && okz0 && okz1) ? vec2(gx, gz) * 0.25 : vec2(0.0);
    float lawn = src == 1 ? textureLod(u_grass_mask, base.xz / 2048.0 + 0.5, 0.0).r : 0.0;
    float hash = fract(phase * 0.7548777 + 0.31);
    float e = vr_exposure(length(grad), g0 - scene.water_params.y, lawn, hash);
    float dy = clamp(gv - g0, -8.0, 8.0);                         // (tree_roots.h kMaxDy - keep in step)
    float k = (dy < 0.0 ? 1.0 : w - 0.6 * (1.0 - w)) * follow;                // (tree_roots.h ground_offset: the high side buries the buttresses)
    wp.y += k * dy - (1.0 - e) * 0.04 * s * follow;
    // (the normal of a surface sheared by k x the ground's gradient)
    vec2 sh = k * grad;
    N = normalize(vec3(N.x - sh.x * N.y, N.y, N.z - sh.y * N.y));
}

#endif
