#include "tree_atlas.glsl"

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
    vec2 resident = vec2(textureSize(u_normal[15],0));
    float auxWidth = float(textureSize(u_normal[18],0).x);
    if (min(resident.x, auxWidth) < .25 * kTreeAtlasWidth) return base;
    vec2 atlas = tree_atlas_size(resident);
    float colBase = tree_first_mip(resident.x);
    float auxBase = tree_first_mip(auxWidth);

    float pixel = scene.viewport.w;
#ifdef VIBE_REDUCED
    if (pc.emissive.x < 0.0) pixel /= max(abs(pc.grass_params.w), .25);
#endif
    float mpp = max(t * 1.68 * pixel, .5);
    float lod = clamp(log2(mpp * 1.65), 0.0, 5.0);
    // Keep tree groups off a regular grid, and project their tops a
    // short distance forward along the sight line on oblique slopes.
    vec2 q = pos.xz + 32.0 * (vec2(tile_noise2(pos.xz,.0028,vec2(3.0)),
                                  tile_noise2(pos.xz,.0039,vec2(67.0))) - .5);
    vec2 uv = canopy_uv(q - view.xz * (9.0 / max(.45,-view.y)),atlas);
    vec4 leaf = textureLod(u_normal[15],uv,max(lod-colBase,0.0));
    vec4 aux = textureLod(u_normal[18],uv,max(lod-auxBase,0.0));
    vec3 sun = scene.sun_direction.xyz;
    float light = smoothstep(.01,.3,sun.y);
    float bare = smoothstep(.10,.95,scene.season.w);
    float strength = clamp(scene.rt_params.w, 0.0, 1.0);
    float occlusion = 0.0;
    if (light > 0.0 && scene.rt_flags.x != 0 && strength > .001) {
        vec2 shadowUv = canopy_uv(q + sun.xz * (8.0 / max(.38,sun.y)),atlas);
        vec2 sh = textureLod(u_normal[18],shadowUv,max(min(5.0,lod+.5)-auxBase,0.0)).ba;
        float deciduous = clamp(sh.y / max(sh.x, .004), 0.0, 1.0);
        occlusion = smoothstep(.02,.39,sh.x) * light * strength * (1.0 - .66 * bare * deciduous);
    }
    float face = dot(aux.rg * 2.0 - leaf.a, sun.xz);
    float winter = bare * clamp(aux.a / max(aux.b,.004), 0.0, 1.0);
    float cover = smoothstep(.09,.70,leaf.a) * (1.0 - .78*winter);
    vec3 crown = mix(base,leaf.rgb/max(leaf.a,.24),.60);
    crown *= clamp(.66 + 1.15*aux.b + .68*face*light,.4,1.65);
    vec3 floorCol = mix(ground,base,.58) * (1.0 - .58*occlusion);
    return mix(base,mix(floorCol,crown,cover),amount);
}
