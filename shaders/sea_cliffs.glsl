// sea_cliffs.glsl - THE SEA CLIFFS (2026-12-13): the land itself is the cliff along the coast south-east of home - its
// ground ships as height tiles (assets/regions, written by `vibe_placeauthor sea_cliffs` from src/engine/sea_cliffs.h) -
// and here are where they are (scl_zone) and their sandstone colour (scl_colour: the terrain's steep face there, the cliff walls and stacks in the sea cliff's look).
// CPU twin: src/engine/sea_cliffs.h - KEEP IN STEP (the line, the height, the zone).
#ifndef SEA_CLIFFS_GLSL
#define SEA_CLIFFS_GLSL
const float kSclWater = 20.9, kSclZ0 = -2400.0;
const vec4  kSclBox = vec4(1200.0, -2420.0, 1760.0, -1380.0);
const vec3  kSclCoveZ = vec3(-2140.0, -1905.0, -1715.0);
// THE LINE: the natural waterline at z - a fifth-degree fit (within 5 m) of the formula's waterline read every 50 m
// (a table was tried first: the terrain shader then ran out of the compiler's ids) - and its slope dx/dz.
float scl_line_x(float z) {
    float t = clamp((z + 1900.0) / 500.0, -1.0, 1.0);
    return 1662.5879 + t * (1.8818 + t * (-123.2877 + t * (113.8191 + t * (62.5410 + t * -129.5553))));
}
float scl_line_m(float z) {
    float t = clamp((z + 1900.0) / 500.0, -1.0, 1.0);
    return (1.8818 + t * (2.0 * -123.2877 + t * (3.0 * 113.8191 + t * (4.0 * 62.5410 + t * 5.0 * -129.5553)))) / 500.0;
}
float scl_cove(float z) {
    vec3 d = (vec3(z) - kSclCoveZ) / 17.0;
    vec3 e = exp(-d * d);
    return max(e.x, max(e.y, e.z));
}
float scl_along_w(float z) { return smoothstep(kSclZ0, kSclZ0 + 100.0, z) * (1.0 - smoothstep(-1500.0, -1400.0, z)); }
float scl_height(float z) {
    float n = 0.6 * sin(z * 0.0123 + 0.4) + 0.4 * sin(z * 0.0291 + 2.7);
    float h = clamp(37.0 + 15.0 * n, 20.0, 56.0);
    return h * (1.0 - 0.5 * scl_cove(z)) * scl_along_w(z);
}
float scl_off(float z) {
    float n = 0.5 * sin(z * 0.0371 + 1.3) + 0.3 * sin(z * 0.0893 + 4.1) + 0.2 * sin(z * 0.191 + 2.2);
    float b = pow(max(sin(z * 0.0700 + 0.5), 0.0), 3.0);
    return 6.0 * n + 6.0 * b - 16.0 * scl_cove(z);
}
float scl_inland(vec2 p) {
    float m = scl_line_m(p.y);
    return (scl_line_x(p.y) + scl_off(p.y) - p.x) / sqrt(1.0 + m * m);
}
float scl_zone(vec2 p) {
    if (p.x < kSclBox.x - 200.0 || p.x > kSclBox.z + 300.0 || p.y < kSclBox.y - 100.0 || p.y > kSclBox.w + 100.0) return 0.0;
    float u = scl_inland(p);
    return smoothstep(0.0, 0.3, scl_along_w(p.y)) * (1.0 - smoothstep(250.0, 330.0, u)) * smoothstep(-420.0, -300.0, u);
}
// (GPU only from here)
float scl_h11(float n) { return fract(sin(n * 127.1 + 311.7) * 43758.5453); }
// The palette: warm buff, ochre, rust-red, pale pink-buff (no grey-white: round 2), picked by t 0..1.
vec3 scl_pal(float t) {
    return t < 0.30 ? vec3(0.80, 0.61, 0.40) : t < 0.55 ? vec3(0.79, 0.52, 0.28) : t < 0.76 ? vec3(0.68, 0.38, 0.23) : vec3(0.84, 0.66, 0.46);
}
// THE SANDSTONE'S COLOUR at world point wp (albedo, the scale of sand_key_colour). Round 2 (2026-12-13, "less even and
// stripy"): the beds are of uneven thickness (0.6 - 2.5 m) and dip gently along the coast, they swell and pinch out
// (each bed's base line wanders by its own noise), each bed's colour drifts along it between two tones, cross-bedding
// inside a bed (laminae at 15 - 25 degrees, each bed leaning its own way, cut off at the bed's top), an iron band at
// the foot of some beds; broad red and pale packages of ~8 m; dark streaks from the rim; the foot dark and wet, an
// algae band at the tide line. `face`: 0..1 how much the surface stands up (streaks and wet foot only there).
vec3 scl_colour(vec3 wp, float face) {
    float along = wp.x * 0.6 + wp.z * 0.8;
    float hgt = wp.y - kSclWater;
    // the bedding coordinate: a dip along the coast, slow undulation, and thickness varying with height
    float bl = hgt + 0.012 * along + 1.1 * sin(along * 0.013) + 0.45 * sin(along * 0.031 + 1.7);
    float bc = bl / 1.35 + 0.32 * sin(bl * 0.61 + 0.8) + 0.18 * sin(bl * 1.37 + 2.1);
    float bi0 = floor(bc);
    // pinch and swell: the boundary below each bed moves up and down along it by its own noise
    float pin = 0.35 * sin(along * (0.021 + 0.013 * scl_h11(bi0 + 3.0)) + 6.2832 * scl_h11(bi0 + 5.0));
    bc += pin * smoothstep(0.0, 0.5, fract(bc)) * (1.0 - smoothstep(0.5, 1.0, fract(bc)));
    float bi = floor(bc), bf = bc - bi;
    // the bed's colour, drifting along it between two tones
    float drift = 0.5 + 0.5 * sin(along * (0.017 + 0.02 * scl_h11(bi + 11.0)) + 6.2832 * scl_h11(bi + 13.0));
    vec3 c = mix(scl_pal(scl_h11(bi)), scl_pal(scl_h11(bi + 71.0)), smoothstep(0.25, 0.75, drift) * 0.7);
    // broad packages
    float broad = 0.5 + 0.5 * sin(bl * 0.75 + 0.6 * sin(along * 0.013));
    c = mix(c, c * vec3(0.95, 0.82, 0.74), 0.35 * broad);
    // cross-bedding: laminae inclined within the bed, each bed leaning its own way, cut at its top
    float lean = (scl_h11(bi + 23.0) < 0.5 ? -1.0 : 1.0) * mix(0.27, 0.47, scl_h11(bi + 29.0));
    float lam = fract(bf * 7.0 + along * lean * 0.9 / 1.35);
    c *= mix(0.88, 1.06, smoothstep(0.1, 0.5, lam) * (1.0 - smoothstep(0.6, 0.95, lam)));
    c *= mix(1.0, 0.93, 1.0 - smoothstep(0.0, 0.05, 1.0 - bf));                    // (a parting under each bed's top)
    c = mix(c, vec3(0.44, 0.23, 0.12), step(0.66, scl_h11(bi + 37.0)) * (1.0 - smoothstep(0.0, 0.06, bf)) * 0.75);
    float st = 0.5 + 0.5 * sin(along * 0.37 + 2.0 * sin(along * 0.11)) * sin(along * 0.093 + 1.7);
    c *= mix(1.0, 0.74, face * smoothstep(0.62, 0.9, st) * smoothstep(-2.0, 10.0, hgt));
    c *= mix(1.0, mix(0.52, 1.0, smoothstep(0.5, 3.5, hgt)), face);
    float alg = (1.0 - smoothstep(0.8, 2.2, hgt + 0.6 * sin(along * 0.9))) * smoothstep(-1.5, -0.3, hgt);
    c = mix(c, vec3(0.10, 0.12, 0.06), alg * 0.75 * face);
    return c * 0.66;
}
#endif
