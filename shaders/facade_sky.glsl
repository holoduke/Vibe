// facade_sky.glsl - what a curtain wall mirrors where nothing stands before it (2026-12-29; facade_glass.glsl): the lighting pass from afar,
// the reflections' pass where a ray meets nothing. The sky-view picture with the clouds that are really there (car_paint.glsl car_coat_sky),
// the sun's own disc, and the land. P: the place on the glass, r: the mirrored ray. After car_paint.glsl and sky_light.glsl.
#ifndef VIBE_FACADE_SKY_GLSL
#define VIBE_FACADE_SKY_GLSL
#include "air_light.glsl"
vec3 fg_outside(vec3 P, vec3 r) {
    // (the land: its mean colour in this light, darker close under the tower than out at the horizon, where the haze lies on it)
    vec3  horizon = road_sky(normalize(vec3(r.x, 0.02, r.z))) * max(scene.atmo_params.w, 0.0);
    vec3  land = mix(scene.sky_ground.rgb * 0.75, horizon, 0.45 * exp(-max(-r.y, 0.0) * 9.0));
    vec3  up = vec3(r.x, max(r.y, 0.015), r.z);
    vec3  sky = car_coat_sky(P, normalize(up), land, sky_radiance(normalize(up)), 1.0);
    vec3  L = normalize(scene.sun_direction.xyz);
    float c = max(dot(r, L), 0.0);
    // (the disc in the panes that catch it, and the glare round it: a coated pane is never quite clean)
    sky += scene.sun_color.rgb * scene.sun_color.a * step(0.0, L.y) * (cloud_shadow(P) * (22.0 * smoothstep(0.99992, 0.99999, c) + 0.9 * pow(c, 900.0) + 0.10 * pow(c, 40.0)));
    vec3  o = mix(land, sky, smoothstep(-0.03, 0.03, r.y));
    return air_light_on() ? o + air_light(P, r, r.y < -0.001 ? min(1.0e5, max(P.y - scene.air_light[0].y, 0.0) / -r.y) : 1.0e5) : o;
}
// ANOTHER TOWER'S GLASS, SEEN IN A MIRROR (refl_trace.comp: a ray that met a curtain wall - rt.cpp marks it). It mirrors in its turn: the sky,
// by its angle, storey by storey; at night its windows are lit here and there. Without this a tower stood in the next one's glass as a black slab.
// n: the wall, tint: its glass's colour, glow: its windows' mean light at night, night 0..1.
vec3 fg_tower_seen(vec3 P, vec3 rd, vec3 n, vec3 tint, vec3 glow, float night) {
    if (dot(rd, n) > 0.0) n = -n;
    float F = 0.20 + 0.80 * pow(1.0 - clamp(dot(-rd, n), 0.0, 1.0), 5.0);
    vec2  c = vec2(dot(P.xz, normalize(vec2(-n.z, n.x) + vec2(1e-5))) / 4.6, P.y * 0.25);
    float pane = smoothstep(0.12, 0.26, fract(c.y));
    vec3  o = fg_outside(P, reflect(rd, n)) * tint * (F * mix(0.55, 1.0, pane));
    vec2  id = floor(c);
    float h = fract(sin(dot(id, vec2(127.1, 311.7))) * 43758.5453);
    return o + glow * (night * step(h, 0.34) / 0.34 * pane);
}
#endif
