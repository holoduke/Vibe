// The sky in a direction from the sky-view picture: the lighting pass and the reflections' pass.
layout(set = 0, binding = 24) uniform sampler2D u_skyview;       // the sky-view LUT (ground_haze.glsl: what the haze fades into)
// The sky in a direction, as the ground's shader reads it (terrain_raymarch.frag sample_sky_atmosphere - KEEP IN
// STEP): for asphalt on a mesh, which is lit as the ground's road (the wet road's mirror, the bounce of an open road).
vec3 road_sky(vec3 d) {
    if (scene.atmo_params.x > 0.5) {
        vec3  s = normalize(scene.sun_direction.xyz);
        float e = asin(clamp(d.y, -1.0, 1.0)) / 1.5707963;
        float az = (dot(d.xz, d.xz) > 1e-8 && dot(s.xz, s.xz) > 1e-8) ? acos(clamp(dot(normalize(d.xz), normalize(s.xz)), -1.0, 1.0)) : 0.0;
        return textureLod(u_skyview, vec2(az / 3.14159265, 0.5 + 0.5 * sign(e) * sqrt(abs(e))), 0.0).rgb * scene.sun_color.rgb * (scene.sun_color.a * scene.atmo_params.y);
    }
    return mix(scene.sky_color.rgb * 0.55 + scene.sun_color.rgb * 0.10, scene.sky_color.rgb, sqrt(clamp(d.y, 0.0, 1.0)));
}
