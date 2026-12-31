// THE GROUND'S COLOUR UNDER A CLUMP OF GRASS (2026-12-11, the owner: "from 40 m we see the ground's colour green or
// brownish - can the grass follow that colour, a more brownish / dead grass on those spots").
//
// grass_ground_colour(p, cam_d, alt_dry): the albedo getMaterial (terrain_rm_shading_helpers.glsl) gives the flat,
// grass-grown ground at p seen from cam_d - its dry-earth / green-ground mix (the slow noise nz), the red sand's patches
// and stain, the grass tint over it by the lawn's mask (grassEligibility) with its close / far colours, the meadow's
// patches (meadow_tint), the grass by altitude (grass_alt_tint), the shore's tint and the saturation. The baked ground
// is getMaterial too, so near and far ground both are this colour. Left out: the rock on steep ground, the beach and the
// sandstone country (no turf grows there), the scan's detail tint and the light pass's darkening under cover (brightness
// only - the blades keep their own brightness: scatter.frag takes only the HUE).
// KEEP IN STEP with getMaterial (it cannot call this: the water build of terrain_raymarch.frag is at SPIR-V's id limit).
// scatter.vert works it out once per clump (flat) for scatter.frag; needs u_grass_mask and scene_ubo.glsl.

float gg_eligibility(vec2 xz, float y) {      // = terrain_rm_shading_helpers.glsl grassEligibility
    if (y >= 75.0 || (scene.water_params.x > 0.5 && y <= scene.water_params.y + 0.22)) return 0.0;
    vec2 uv = xz / 2048.0 + vec2(0.5);
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) return 0.0;
    vec2 mg = textureLod(u_grass_mask, uv, 0.0).rg;
    float slope_n_min = scene.grass_extra.z;
    float slope_max = sqrt(max(1e-4, 1.0 / max(slope_n_min * slope_n_min, 1e-4) - 1.0));
    float slope_w = 1.0 - smoothstep(slope_max * 0.7, slope_max * 1.2, mg.g * 2.0);
    float alt_w = 1.0 - smoothstep(55.0, 75.0, y);
    float underwater = (scene.water_params.x > 0.5) ? smoothstep(scene.water_params.y + 0.22, scene.water_params.y + 0.50, y) : 1.0;
    return mg.r * slope_w * alt_w * underwater;
}

#include "shore_turf.glsl"
// (`dry`: climate_read.glsl rm_dry there)
vec3 grass_ground_colour(vec3 p, float cam_d, float alt_dry, float dry) {
    float local = tile_noise2(p.xz, 0.04, vec2(0.0));
    float broad = tile_noise2(p.xz, 0.005, vec2(0.0));
    float nz = local * broad;
    float gmix = clamp(mix(nz, 1.0, scene.rm_ground_dry.w) + (nz - 0.25) * 0.5, 0.0, 1.0);
    vec3 col = grass_alt_tint(mix(scene.rm_ground_dry.rgb, scene.rm_ground_green.rgb, gmix), alt_dry);
    float gvale = green_valley(p.xz), low_h = p.y - kValleyLow * gvale;
    col = valley_green(upland_soil(col, smoothstep(42.0, 78.0, low_h), upland_exposure(low_h, broad, local)), p.xz, gvale);
    if (dry > 0.0) col = dry_grass(col, dry, dry_patches(p.xz));
    if (p.y < scene.water_params.y + kShoreTurfTop && scene.water_params.x > 0.5 && (scene.globe_info.x > 0.5 || max(abs(p.x), abs(p.z)) > 1024.0))
        col = mix(col, vec3(0.330, 0.270, 0.140) * mix(0.85, 1.12, local), 0.80 * (1.0 - shore_turf(p.xz, p.y - scene.water_params.y)));      // (dry as straw toward the sand)
    float grass_amt = gg_eligibility(p.xz, p.y);
    float red_amt = scene.rm_ground_green.w * (1.0 - smoothstep(0.36, 0.56, dry));
    if (red_amt > 1e-3 && p.y < 80.0) {
        float rs = 1.0 / max(scene.rm_red_sand.w, 0.2);
        float rn = tile_noise2(p.xz, 0.018 * rs, vec2(41.0)) * 0.6 + tile_noise2(p.xz, 0.071 * rs, vec2(7.0)) * 0.28 + tile_noise2(p.xz, 0.31 * rs, vec2(0.0)) * 0.12;
        float patchm = smoothstep(0.66 - 0.16 * red_amt, 0.80 - 0.14 * red_amt, rn);
        float alt_w = 1.0 - smoothstep(55.0, 80.0, p.y);
        float red_w = patchm * alt_w * (1.0 - 0.65 * grass_amt) * min(1.0, red_amt * 1.4) * 0.85;
        col = mix(col, scene.rm_red_sand.rgb, red_w);
        col = mix(col, col * mix(vec3(1.0), scene.rm_red_sand.rgb / max(dot(scene.rm_red_sand.rgb, vec3(0.333)), 1e-3), 0.35),
                  smoothstep(0.45, 0.65, rn) * (1.0 - grass_amt) * alt_w * red_amt * 0.35);
    }
    float tint = grass_amt * clamp(scene.grass_color_ground.w, 0.0, 1.0);
    if (tint > 0.0) {
        float tint_far = max(50.0, scene.grass_color_ground_far.w);
        vec3 base = mix(scene.grass_color_ground.rgb, scene.grass_color_ground_far.rgb, smoothstep(0.0, tint_far, cam_d));
        vec3 top = meadow_tint(mix(base, base * 0.7, nz), p.xz, p.y, 1.0);
        col = mix(col, grass_alt_tint(top, alt_dry), tint);
    }
    float ts = scene.terrain_shore_color.a;
    if (ts > 1e-3 && grass_amt > 0.001)
        col = mix(col, scene.terrain_shore_color.rgb,
                  (1.0 - smoothstep(0.0, max(0.05, scene.terrain_shore_params.x), max(0.0, p.y - scene.water_params.y))) * ts * grass_amt);
    float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
    return max(mix(vec3(lum), col, scene.rm_rock.w), vec3(0.0));
}

#include "ground_cover.glsl"
