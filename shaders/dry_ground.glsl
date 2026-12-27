// THE GROUND'S COLOUR IN DRY COUNTRY (2026-12-27; climate.glsl). From green land to desert in steps that run into each other,
// each beginning in patches of its own before the last has ended:
//   dry .24 - .46   the grass turns olive, then yellow
//   dry .42 - .64   straw; between the tufts the earth shows
//   dry .56 - .74   bare earth with a tuft here and there
//   dry .68 - .82   desert: gravel, sand, rock (climate.glsl cl_kinds)
// Needs scene_ubo.glsl and climate_read.glsl.
#ifndef DRY_GROUND_GLSL
#define DRY_GROUND_GLSL
// The slow noise the steps' patches go by, about -.5 .. .5: 120 m, 23 m and 4 m across.
float dry_patches(vec2 xz) {
    return 0.55 * tile_noise2(xz, 0.0081, vec2(61.0)) + 0.30 * tile_noise2_rot(xz, vec3(12, -5, 13), vec2(0.043), vec2(23.0)) + 0.15 * tile_noise2(xz, 0.27, vec2(9.0)) - 0.5;
}
vec3 dry_earth(float n) { return mix(vec3(0.330, 0.236, 0.144), vec3(0.420, 0.302, 0.184), clamp(0.5 + 1.4 * n, 0.0, 1.0)); }
// Grass-grown ground: `col` its colour in green country.
vec3 dry_grass(vec3 col, float dry, float n) {
    float d = dry + 0.26 * n;
    if (d < 0.22) return col;
    float gl = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = mix(col, gl * vec3(1.46, 1.16, 0.46), smoothstep(0.22, 0.44, d));
    col = mix(col, vec3(0.312, 0.246, 0.122) * mix(0.82, 1.14, clamp(0.5 - n, 0.0, 1.0)), smoothstep(0.40, 0.58, d) * 0.92);
    return mix(col, dry_earth(n), smoothstep(0.54, 0.72, d) * 0.90);
}

// RED ROCK: level beds, each of its own colour, a pale one now and then; on standing faces the dark varnish hangs in streaks.
// `key`: sandstone_region.glsl sand_strata_key.
vec3 red_rock_colour(float key) {
    vec3 c = mix(vec3(0.430, 0.205, 0.108), vec3(0.335, 0.138, 0.076), smoothstep(0.02, 0.17, key));
    c = mix(c, vec3(0.470, 0.280, 0.160), smoothstep(0.20, 0.32, key));
    c = mix(c, vec3(0.560, 0.420, 0.285), smoothstep(0.36, 0.52, key));
    float v = clamp((key - 0.6) / 0.4, 0.0, 1.0);
    return mix(c, vec3(0.150, 0.082, 0.054), step(0.6, key) * (0.35 + 0.5 * v));
}
#ifdef SANDSTONE_REGION_GLSL      // (what only the ground itself needs; beach_profile.glsl before it)
// The grains, -.5 .. .5: 8 mm across, and 3 cm. (Metre and place in it apart: a float holds a millimetre out there.)
float sand_grain(vec2 xz, int n, int seed) {
    vec2 m = floor(xz), p = (xz - m) * float(n), fl = floor(p), f = p - fl, u = f * f * (3.0 - 2.0 * f);
    ivec2 i = ivec2(m) * n + ivec2(fl);
    return mix(mix(cl_hash(ivec3(i, seed)), cl_hash(ivec3(i + ivec2(1, 0), seed)), u.x), mix(cl_hash(ivec3(i + ivec2(0, 1), seed)), cl_hash(ivec3(i + ivec2(1, 1), seed)), u.x), u.y) - 0.5;
}
// THE WIND'S RIPPLES on a dune: 11 cm from crest to crest, two trains that part and join. Height (m) and both slopes.
vec3 dune_ripples(vec2 p, float bend, float fork) {
    p -= 16.0 * floor(p / 16.0);      // (whole waves in 16 m)
    const vec2 a = vec2(138.0, 51.0) * 0.39269908, b = vec2(120.0, 67.0) * 0.39269908;
    vec2 h = beach_crest(dot(p, a) + bend), k = beach_crest(dot(p, b) + 0.8 * bend);
    return 0.0036 * mix(vec3(h.x, h.y * a), vec3(k.x, k.y * b), fork);
}
vec3 dune_sand_colour(vec2 xz, float px) {
    float slow = tile_noise2(xz, 0.0011, vec2(71.0)), mid = tile_noise2(xz, 0.013, vec2(5.0)), fine = tile_noise2(xz, 0.9, vec2(17.0));
    return mix(vec3(0.530, 0.345, 0.180), vec3(0.585, 0.425, 0.250), clamp(0.15 + 0.9 * slow + 0.3 * (mid - 0.5), 0.0, 1.0)) * mix(0.95, 1.05, fine)
         * (1.0 + (px < 0.006 ? 0.34 * sand_grain(xz, 128, 81) * (1.0 - smoothstep(0.002, 0.006, px)) : 0.0) + (px < 0.02 ? 0.16 * sand_grain(xz, 32, 82) * (1.0 - smoothstep(0.007, 0.02, px)) : 0.0));
}
// The whole ground: `col` what the green country's rules made of it, `slope` the normal's y, `vr` rm_world_vr4 there, `px` metres
// a pixel covers.
vec3 dry_ground(vec3 col, vec3 pos, vec3 nor, float slope, vec4 vr, float px) {
    vec3 kinds = cl_kinds(vr.z, vr.w, vr.x);
    if (kinds.z <= 0.0) return col;
    vec2  q = rm_dune_q(pos.xz);
    float n = dry_patches(pos.xz), n2 = tile_noise2(pos.xz, 0.61, vec2(3.0)), flat_ = smoothstep(0.62, 0.84, slope);
    // gravel, polished dark where it has lain long; redder toward the rock; pale silt on the floors of the dry rivers
    vec3 gravel = mix(vec3(0.335, 0.232, 0.146), vec3(0.225, 0.146, 0.098), smoothstep(-0.10, 0.22, n)) * mix(0.90, 1.08, n2);
    gravel = mix(gravel, vec3(0.375, 0.190, 0.104) * mix(0.84, 1.12, clamp(0.5 + n, 0.0, 1.0)), 0.80 * kinds.y);
    if (kinds.x < 1.0) gravel = mix(gravel, vec3(0.440, 0.340, 0.226), 0.70 * cl_wadi(q) * (1.0 - kinds.x));
    vec3 rock = red_rock_colour(sand_strata_key(pos, nor, px));
    rock = mix(vec3(0.290, 0.200, 0.134) * mix(0.85, 1.1, n2), rock, max(kinds.y, 0.35));
    float edge = kinds.z * smoothstep(0.0, 0.5, kinds.z + 1.4 * n * (1.0 - kinds.z));      // (the desert's own edge in patches)
    col = mix(col, mix(rock, gravel, flat_), edge);
    float sand = dry_sand_here(pos.xz);
    return mix(col, dune_sand_colour(pos.xz, px), sand * smoothstep(0.50, 0.68, slope));
}
#endif
#endif
