// A stand of trees baked into the final block of the two impostor
// atlases. World-space addressing keeps the same groups below the
// camera and on the hills. Each border repeats through mip level 5.
vec2 canopy_uv(vec2 q, vec2 atlas) {
    return 1.0 - (vec2(736.0) - 704.0 * fract(q / 352.0)) / atlas;
}

vec3 distant_canopy(vec3 base, vec3 ground, vec3 pos, vec3 view, float t, float forest, float farRange) {
    // At low quality keep the smooth forest colour. Ease individual
    // crowns back into that colour once even a group is below a pixel.
    float extent = min(18000.0, farRange * 4.7);
    float amount = smoothstep(980.0, 2650.0, t) * (1.0 - smoothstep(.62*extent, extent, t));
    amount *= smoothstep(800.0,1800.0,farRange);
    if (amount < .001 || forest < .02) return base;
    vec2 atlas = vec2(textureSize(u_normal[15],0));
    if (min(atlas.x,atlas.y) < 768.0) return base;

    float mpp = max(t * 1.68 * scene.viewport.w, .5);
    float lod = clamp(log2(mpp * 1.65), 0.0, 5.0);
    // Keep tree groups off a regular grid, and project their tops a
    // short distance forward along the sight line on oblique slopes.
    vec2 q = pos.xz + 32.0 * (vec2(tile_noise2(pos.xz,.0028,vec2(3.0)),
                                  tile_noise2(pos.xz,.0039,vec2(67.0))) - .5);
    vec2 uv = canopy_uv(q - view.xz * (9.0 / max(.45,-view.y)),atlas);
    vec4 leaf = textureLod(u_normal[15],uv,lod);
    vec4 aux = textureLod(u_normal[18],uv,lod);
    vec3 sun = scene.sun_direction.xyz;
    vec2 shadowUv = canopy_uv(q + sun.xz * (8.0 / max(.38,sun.y)),atlas);
    float shadow = textureLod(u_normal[18],shadowUv,min(5.0,lod+.5)).b;
    float light = smoothstep(.01,.3,sun.y);
    float face = dot(aux.rg * 2.0 - leaf.a, sun.xz);
    float winter = scene.season.w * aux.a;
    float cover = smoothstep(.09,.70,leaf.a) * (1.0 - .78*winter);
    float occlusion = smoothstep(.02,.39,shadow)*light;
    vec3 crown = mix(base,leaf.rgb/max(leaf.a,.24),.60);
    crown *= clamp(.66 + 1.15*aux.b + .68*face*light,.4,1.65);
    vec3 floorCol = mix(ground,base,.58) * (1.0 - .58*occlusion);
    return mix(base,mix(floorCol,crown,cover),amount);
}
