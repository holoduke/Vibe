// Car bodywork, deferred pass. The clear resin and the pigment beneath
// share the incoming light. Only the top layer samples a reflection ray.
float car_coat_fresnel(float f0, float cosine) {
    float x = 1.0 - clamp(cosine, 0.0, 1.0);
    return f0 + (1.0 - f0) * x*x*x*x*x;
}

void car_base_layer(vec3 pigment, float NoV, bool flakes, float polish,
                    inout vec3 f0, inout vec3 diffuse) {
    // At oblique angles light travels farther through the tinted binder.
    // Keep the hue of neutral colours and the value of a saturated red.
    float peak = max(max(pigment.r, pigment.g), max(pigment.b, .015));
    vec3 dye = pigment / peak;
    float edge = 1.0 - sqrt(NoV);
    if (flakes) {
        vec3 base = pigment * mix(vec3(1.0), dye, .68 * edge) * (1.12 - .55 * edge);
        float metal = mix(.30, .45, polish);
        f0 = mix(vec3(mix(.04, .013, polish)), base, metal);
        diffuse = base * (1.0 - metal);
    } else {
        // A broad white highlight under a second, clear one made colour
        // coats look chalky. Most light from this layer is scattered back
        // through pigment, with only a weak, tinted specular return.
        diffuse *= mix(vec3(1.0), mix(vec3(1.0), dye, .22 + .36 * edge)
                       * (.92 - .17 * edge), polish);
        f0 = mix(f0, .009 + .013 * dye, polish);
    }
}

// Distant radiance for a sky miss or for settings without reflection rays.
// Project the reflection to the lower cloud layer and sample the existing
// sunlight transmittance field there. It gives the position and extent of
// the clouds without a second march. Fade out at the horizon, on rough
// coats and as the sun sets. Local geometry still wins on an actual hit.
vec3 car_coat_sky(vec3 pos, vec3 ray, vec3 ground, vec3 sky, float polish) {
    float horizon = mix(.24, .047, polish);
    float above = smoothstep(-horizon, horizon, ray.y);
    if (above <= 0.0) return ground;
    float daylight = smoothstep(.015, .18, scene.sun_direction.y);
    if (scene.atmo_params.x > .5 && daylight > 0.0) {
        vec3 clear = road_sky(ray) * max(scene.atmo_params.w, 0.0);
        float height = scene.cloud_a.z + .22 * scene.cloud_a.w - pos.y;
        float coverage = polish * smoothstep(.12, .48, ray.y);
        if (coverage > .001 && height > 0.0 && scene.crater_info.z > .001) {
            vec3 cloud = pos + ray * (height / max(.12, ray.y));
            float dense = 1.0 - cloud_shadow(cloud);
            vec3 scatter = scene.sky_color.rgb * .55 + scene.sun_color.rgb * (.30 * scene.sun_color.a);
            clear = mix(clear, scatter, coverage * smoothstep(.02, .72, dense));
        }
        sky = mix(sky, clear, daylight);
    }
    return mix(ground, sky, above);
}
