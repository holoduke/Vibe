// Screen-space contact shadow toward the sun - the reference game's screen-space shadow pass,
// ported (docs/ARCHITECTURE.md "Lighting ports"). A short march over a depth picture of the
// frame from a surface point toward the sun: what lies just in front of the march (within a
// thickness) is a blocker. It catches what the ray-traced shadow cannot see: grass, flowers,
// pebbles, the screen-space-displaced relief, far trees drawn as cards, people outside the
// traced set. Needs scene_ubo.glsl (lp_vp, lp_params) before it.
//
// Six steps (the reference: 6, 10 on characters); length 0.2 .. 1.2 m by how much the surface
// faces up, growing with distance (3 % of it, so that whole trees stand on the ground far
// away); the receiver lifted by clamp(0.002 x distance, 5 mm, 0.5 m). Steps that leave the
// screen end the march with "lit" (no dark rim along the screen's edges). The view model has
// no depth in front of the world by less than a thickness and so never shadows it.
#ifndef VIBE_CONTACT_SHADOW_GLSL
#define VIBE_CONTACT_SHADOW_GLSL
#include "depth_conv.glsl"

// View depth (the clip w) of a depth-picture value.
float lp_view_depth(float z) { return scene.lp_params.x / (z + scene.lp_params.y); }

// How much of the sun the march finds blocked (0 = none, 1 = all). p: the receiver point,
// already lifted off its surface; L: toward the sun; len: the march's length (m);
// jit: 0 .. 1, a new value every frame (the temporal filter averages the steps' placement).
// hit_uv: where the blocker was found (for the caller to weigh by what it is).
float contact_shadow(sampler2D dep, vec3 p, vec3 L, float len, float jit, out vec2 hit_uv) {
    hit_uv = vec2(-1.0);
    vec4 c0 = scene.lp_vp * vec4(p, 1.0);
    vec4 c1 = scene.lp_vp * vec4(p + L * len, 1.0);
    const float kNear = 0.06;
    if (c0.w < kNear) return 0.0;
    if (c1.w < kNear) c1 = mix(c0, c1, (c0.w - kNear) / (c0.w - c1.w));
    const int kSteps = 6;
    // Thickness: the march's own change of depth over a step and a half, at least 2 cm plus
    // 0.4 % of the distance (the reference: half the depth slope over the steps, and a floor).
    float thick = max(abs(c1.w - c0.w) * (1.5 / float(kSteps)), 0.02 + 0.004 * c0.w);
    vec2 sz = vec2(textureSize(dep, 0));
    for (int i = 0; i < kSteps; ++i) {
        float t = (float(i) + jit) / float(kSteps);
        vec4 c = mix(c0, c1, t);
        vec2 uv = (c.xy / c.w) * 0.5 + 0.5;
        if (uv.x <= 0.0 || uv.y <= 0.0 || uv.x >= 1.0 || uv.y >= 1.0) break;
        // (the buffer's depth runs the other way since 2026-11-30: dz_std, depth_conv.glsl - without it
        //  every texel read as "sky" and the march never found a blocker)
        float zs = dz_std(texelFetch(dep, ivec2(uv * sz), 0).r);
        if (zs >= 0.9999999) continue;
        float ws = lp_view_depth(zs);
        float dz = c.w - ws;                          // > 0: the picture's surface is in front of the march
        if (dz > 0.002 + 0.0005 * c.w && dz < thick) {
            hit_uv = uv;
            // (a blocker near the march's far end fades: the shadow has no hard end)
            return clamp((1.0 - t) * 4.0, 0.0, 1.0);
        }
    }
    return 0.0;
}

// THE SUN BEHIND A PEBBLE (2026-12-28). The traced scene does not have the ground's small stones and the clutter's shadow picture has
// points wider than a pebble, so pebbles close by lay on the ground without a shadow of their own - what makes them read as pasted on.
// A fine march, 30 cm in ten steps that grow with the distance from the point (the shade is sharp at the stone and soft at its
// end). The steps stand still: no grain, nothing for the temporal filter to do. dist: from the eye (m), for the thickness.
float stone_sun(sampler2D dep, vec3 p, vec3 L, float dist, out vec2 hit_uv) {
    hit_uv = vec2(-1.0);
    vec4 c0 = scene.lp_vp * vec4(p, 1.0), c1 = scene.lp_vp * vec4(p + L * 0.30, 1.0);
    if (c0.w < 0.06 || c1.w < 0.06) return 0.0;
    vec2  sz = vec2(textureSize(dep, 0));
    float occ = 0.0;
    for (int i = 1; i <= 10; ++i) {
        float t = float(i) * 0.1; t *= mix(t, 1.0, 0.35);
        vec4  c = mix(c0, c1, t);
        vec2  uv = (c.xy / c.w) * 0.5 + 0.5;
        if (uv.x <= 0.0 || uv.y <= 0.0 || uv.x >= 1.0 || uv.y >= 1.0) break;
        float zs = dz_std(texelFetch(dep, ivec2(uv * sz), 0).r);
        if (zs >= 0.9999999) continue;
        float dz = c.w - lp_view_depth(zs), lo = 0.0015 + 0.0006 * c.w;
        // (how far the picture lies in front of the march: from just in front, soft, to 12 cm behind a stone's face)
        float o = smoothstep(lo, lo * 2.5, dz) * (1.0 - smoothstep(0.08, 0.14, dz)) * (1.0 - smoothstep(0.45, 1.0, t));
        if (o > occ) { occ = o; hit_uv = uv; }
    }
    return occ;
}

// THE SUN BEHIND A LEDGE OF A FINGER'S WIDTH (2026-12-30): a container's rail over its ribs, a beam's flange, a joint. The traced ray of a made
// thing starts 15 to 35 mm off its surface (dl_vis.glsl) and passes over all of that; what stands higher it sees itself, so this march ends
// (reach: m) where it has risen that far. Eight steps, close together at the surface, moved within a step by jit (per pixel and frame, as the sun's own rays): a soft edge where still steps made a staircase.
// What lies more than 4 cm behind the picture's surface counts as past it: the sun comes in behind a rail that stands off its sheet.
float ledge_sun(sampler2D dep, vec3 p, vec3 L, float reach, float jit, out vec2 hit_uv) {
    hit_uv = vec2(-1.0);
    vec4 c0 = scene.lp_vp * vec4(p, 1.0), c1 = scene.lp_vp * vec4(p + L * reach, 1.0);
    if (c0.w < 0.06 || c1.w < 0.06) return 0.0;
    vec2 sz = vec2(textureSize(dep, 0)); float occ = 0.0;
    for (int i = 0; i < 8; ++i) {
        float t = (float(i) + jit) * 0.125; t *= t;
        vec4  c = mix(c0, c1, t);
        vec2  uv = (c.xy / c.w) * 0.5 + 0.5;
        if (uv.x <= 0.0 || uv.y <= 0.0 || uv.x >= 1.0 || uv.y >= 1.0) break;
        float zs = dz_std(texelFetch(dep, ivec2(uv * sz), 0).r);
        if (zs >= 0.9999999) continue;
        float dz = c.w - lp_view_depth(zs);
        float lo = 0.0015 + 0.0006 * c.w, o = smoothstep(lo, lo * 3.0, dz) * (1.0 - smoothstep(0.015, 0.045, dz)) * (1.0 - smoothstep(0.45, 1.0, t));
        if (o > occ) { occ = o; hit_uv = uv; }
    }
    return occ;
}
#endif
