// THE SKY'S LIGHT ON A SURFACE - one source for every lit shader (2026-12-20, "rsky";
// docs/systems/rendering.md "One sky light"). Include after scene_ubo.glsl.
//
// scene.sky_sh: nine coefficients made on the CPU each time the sun or the weather moves
// (src/engine/sky_light.h) from the atmosphere model the visible sky is drawn with.
// Units: what a white matte surface shows (the sun's term is albedo x N.L x sun_color x intensity,
// this is albedo x sky_irradiance(N) x how much of the sky the surface sees).
// THE RULE: a shader adds the sky's light as  albedo * sky_light(N, vis)  - weight 1, one
// visibility `vis` (0..1: the share of the sky the place sees - its occlusion rays, the canopy
// over it) - and never multiplies scene.sky_color by a number of its own.
#ifndef VIBE_SKY_LIGHT_GLSL
#define VIBE_SKY_LIGHT_GLSL

// The sky alone on a surface facing N (the upper hemisphere; what is under the horizon is the land: land_light).
vec3 sky_irradiance(vec3 n) {
    return max(scene.sky_sh[0].rgb + scene.sky_sh[1].rgb * n.y + scene.sky_sh[2].rgb * n.z + scene.sky_sh[3].rgb * n.x +
               scene.sky_sh[4].rgb * (n.x * n.y) + scene.sky_sh[5].rgb * (n.y * n.z) +
               scene.sky_sh[6].rgb * (3.0 * n.z * n.z - 1.0) + scene.sky_sh[7].rgb * (n.x * n.z) +
               scene.sky_sh[8].rgb * (n.x * n.x - n.y * n.y), vec3(0.0));
}
// The sky's light on level ground (scene.sky_sh[0].a .. [2].a carry it ready: no evaluation).
vec3 sky_up() { return vec3(scene.sky_sh[0].a, scene.sky_sh[1].a, scene.sky_sh[2].a); }
// The sky's brightness in ONE direction, in the same units (for a bounce ray that ends in the sky: the mean of
// this over a surface's cosine-weighted rays is sky_irradiance of its normal). The bands taken back out of the
// cosine lobe: x 1, 3/2, 4.
vec3 sky_radiance(vec3 d) {
    return max(scene.sky_sh[0].rgb + 1.5 * (scene.sky_sh[1].rgb * d.y + scene.sky_sh[2].rgb * d.z + scene.sky_sh[3].rgb * d.x) +
               4.0 * (scene.sky_sh[4].rgb * (d.x * d.y) + scene.sky_sh[5].rgb * (d.y * d.z) +
                      scene.sky_sh[6].rgb * (3.0 * d.z * d.z - 1.0) + scene.sky_sh[7].rgb * (d.x * d.z) +
                      scene.sky_sh[8].rgb * (d.x * d.x - d.y * d.y)), vec3(0.0));
}
// The sky's light on a surface that sees the share `vis` of it.
vec3 sky_light(vec3 n, float vis) { return sky_irradiance(n) * vis; }
// The open land's bounce on a face turned down or sideways (scene.sky_ground: the land's mean colour lit by the
// sun and the sky). For surfaces that trace no bounce ray of their own.
vec3 land_light(vec3 n) { return scene.sky_ground.rgb * (0.5 - 0.5 * n.y); }
// The light under leaves: `hidden` = the share of the sky that foliage hides from the place (0..1). Leaves are no
// wall - they pass and scatter the sun's and the sky's light down, green (engine/sky_light.h canopy_fill).
vec3 canopy_light(float hidden) { return scene.sky_canopy.rgb * hidden; }

#endif
