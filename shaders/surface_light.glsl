// THE LIGHT ON A SURFACE - the formulas the raymarched ground (terrain_raymarch.frag, terrain_rm_main_*.glsl) and the
// deferred pass (deferred_lighting.frag, dl_vis.glsl) both use, written once (2026-12-20, "rground";
// docs/systems/rendering.md "One light for the ground and everything on it"). Include after scene_ubo.glsl.
//
// What is here is maths only: every input - the shadow, the visibility of the sky, the blocker's distance, the
// occlusion - is the caller's own (the ground traces its own rays; the deferred pass reads light_vis). The rule:
// a lighting formula that both passes need lives here, not as a "KEEP IN STEP" copy in each.
#ifndef VIBE_SURFACE_LIGHT_GLSL
#define VIBE_SURFACE_LIGHT_GLSL

#include "sky_light.glsl"

// ---- The sun ----
// The sun's light that reaches a surface facing it: `vis` 0..1 is everything that takes it (the shadow, the cloud
// shadow, the far horizon, the leaves' tint is the caller's).
vec3 sl_sun(float vis) { return scene.sun_color.rgb * (scene.sun_color.a * vis); }

// Two shadows that block independently (0 lit .. 1 shadowed): the union, as transmittances.
float sl_shadow_union(float a, float b) { return 1.0 - (1.0 - a) * (1.0 - b); }

// The sun's PCSS cone radius for a blocker `blocker` metres off (the angle, in the units of `softness`): the contact
// hardening of a near blocker (the 'shadow softness curve' rt_params2.w), eased to 1.5 x the softness from 12 to 30 m
// (a far blocker's penumbra already widens with its distance at a constant angle). The ground's rays
// (terrain_rm_sun.glsl) and the objects' (dl_vis.glsl) take the same.
float sl_sun_penumbra(float softness, float blocker) {
    float power = mix(1.0, 3.0, clamp(scene.rt_params2.w, 0.0, 1.0));
    float scale = 0.6 * pow(max(blocker * 0.1, 0.0), power);
    return softness * clamp(scale, 0.25, mix(6.0, 1.5, smoothstep(12.0, 30.0, blocker)));
}

// THE GROUND'S SUN COSINE (the ground, terrain_rm_main_ground.glsl part 3, and asphalt on a mesh, deferred_lighting.frag):
// the fine relief's normal `n_fine` fades toward the landscape's own `n_macro` as the sun gets low and with distance
// `dist` (a bump smaller than a texel turned from a low sun is no wall), a 0.12 wrap gives the sub-texel relief a soft
// terminator, and the landscape turned from the sun is in its own shade. Then the 'terrain shading contrast' power.
float sl_ground_cos(vec3 n_fine, vec3 n_macro, vec3 L, float dist) {
    float w_fine = smoothstep(0.08, 0.45, L.y) * (1.0 - smoothstep(40.0, 160.0, dist));
    vec3  n_sun  = normalize(mix(n_macro, n_fine, w_fine));
    const float kSunWrap = 0.12;
    float dif = clamp((dot(n_sun, L) + kSunWrap) / (1.0 + kSunWrap), 0.0, 1.0) * smoothstep(-0.03, 0.05, dot(n_macro, L));
    float contrast = max(0.25, scene.terrain_extra.x);
    if      (contrast == 1.0) { /* linear */ }
    else if (contrast == 2.0) { dif = dif * dif; }
    else if (contrast == 3.0) { dif = dif * dif * dif; }
    else if (contrast == 0.5) { dif = sqrt(dif); }
    else if (contrast == 4.0) { float n2 = dif * dif; dif = n2 * n2; }
    else                      { dif = pow(dif, contrast); }
    return dif;
}

// ---- The sky ----
// How much of an object's sun shadow also hides the SKY from a ground surface: only a NEAR blocker's (a crown a few metres
// over the ground covers the sky, a crag 50 m up the slope does not). Facing the sun (`facing` = N.L of the surface
// without its grain) it counts to 10 - 40 m, turned away 3 - 10 m (a face turned away cannot see the part of the sky the
// blocker stands in). 1 = all of the shadow takes sky, 0 = none.
float sl_shadow_sky_k(float blocker_t, float facing) {
    float f_sun = smoothstep(-0.05, 0.15, facing);
    return 1.0 - smoothstep(mix(3.0, 10.0, f_sun), mix(10.0, 40.0, f_sun), blocker_t);
}
// The share of the sky open to a ground surface: the near shadow's cover `hidden` (0..1, takes up to 70 %) and what its
// bounce rays found open `ray_open` (0..1; 1 where no rays are traced), the smaller of the two.
float sl_ground_sky_open(float hidden, float ray_open) {
    return min(mix(1.0, 0.30, hidden), mix(0.25, 1.0, ray_open));
}
// The same where the bounce rays were traced (`traced` 0..1): what they saw counts. One stone on an open slope blocks the sun
// but hardly any sky; only the 70 % of a canopy made its shadow a black hole. In a wood the rays meet leaves: as above.
float sl_ground_sky_open(float hidden, float ray_open, float traced) {
    float rays = mix(0.25, 1.0, ray_open);
    return mix(min(mix(1.0, 0.30, hidden), rays), rays, traced * smoothstep(0.55, 0.85, ray_open));
}
// The sky's light on a ground surface (before its albedo): the sky `sky_e` (sky_irradiance of the normal, or the
// caller's tint of it) for the share `open` it sees, and - weighted by `leaves`, how much of what hides the rest is
// foliage - the light leaves pass down for the hidden share (sky_light.glsl canopy_light), both under the occlusion
// `ao`. (The ground counts every near blocker as leaves, 1: its sun rays do not say what they met; the mesh road 0: what
// stands over asphalt is mostly a roof, a car or a wall - green light under the service station's canopy would be wrong.) The land's own bounce (land_light) is the caller's: the
// ground adds it here, the mesh road through its bounce term.
vec3 sl_ground_sky(vec3 sky_e, float ao, float open, float leaves) {
    return sky_e * (ao * open) + canopy_light(1.0 - open) * (ao * leaves);
}

// ---- The finish of the ground's colour ----
// 'AO final strength' (terrain_rt_extra.z): the shaped occlusion on the whole pixel, the sun's light included.
float sl_ao_final(float ao_shaped) { return mix(1.0 - clamp(scene.terrain_rt_extra.z, 0.0, 1.0), 1.0, ao_shaped); }
// 'contrast (raymarch terrain)' (grass_rm_params2.w): a power curve on luminance `lum` about the brightness of average
// ground under this sun and sky; gentler below the pivot. On asphalt (`pave`) the light is measured as asphalt's
// (albedo 0.15): white paint (`alb_l` its albedo's luminance) gets the factor the road beside it gets.
// Returns the factor for the colour (1 at the slider's default).
float sl_ground_contrast_k(float lum, float alb_l, float pave) {
    float rm_con = scene.grass_rm_params2.w;
    if (abs(rm_con - 1.0) <= 0.005) return 1.0;
    float piv = 0.12 * dot(scene.sun_color.rgb * scene.sun_color.a * 0.45 + scene.sky_color.rgb * 0.35, vec3(0.2126, 0.7152, 0.0722));
    float rel = max(lum, 1e-5) / max(piv, 1e-4);
    if (pave > 0.001) rel *= mix(1.0, 0.15 / max(alb_l, 0.15), pave);
    return clamp(pow(rel, (rm_con - 1.0) * (rel < 1.0 ? 0.3 : 1.0)), 0.15, 4.0);
}

// ---- Wet ground: the film of water ----
// Soaked soil, stone and asphalt are darker (water fills the pores); standing water darker still over its bed.
float sl_wet_soak_k(float soak)  { return mix(1.0, 0.68, soak); }
float sl_puddle_k(float puddle)  { return mix(1.0, 0.55, puddle); }
// Water's Fresnel (F0 0.02) at the cosine `nv` between the view and the water's normal.
float sl_wet_fresnel(float nv) { float om = 1.0 - clamp(nv, 0.0, 1.0); float om2 = om * om; return 0.02 + 0.98 * om2 * om2 * om; }
// What the water mirrors of the sky `sky` in the direction `r`: dimmed by the sun's own visibility `sun_vis` as `r`
// nears the sun (a ridge that hides the sun hides its glow too), grey under the cloud cover.
vec3 sl_wet_sky(vec3 sky, vec3 r, vec3 L, float sun_vis) {
    sky *= mix(1.0, sun_vis, 0.9 * smoothstep(0.70, 0.97, dot(r, L)));
    return mix(sky, vec3(dot(sky, vec3(0.2126, 0.7152, 0.0722))), scene.crater_info.y);
}
// The sun's glint in the water: `lobe` the mirror lobe toward the sun (pow(r.L, 128) in a puddle), `amount` the water's
// share (the puddle, 0.12 of the film).
vec3 sl_wet_glint(float lobe, float sun_vis, float amount) { return sl_sun(lobe * sun_vis * amount * 1.5); }

#endif
