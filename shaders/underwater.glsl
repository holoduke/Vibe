// underwater.glsl - the light under water and the line where the lens is cut by the surface (2026-12-25). Shared by
// compose.frag (the water between the eye and what it sees) and terrain_rm_main_water.glsl (the surface seen from below),
// so the mirror under the surface and the open water behind it have one colour. No bindings of its own.
#ifndef VIBE_UNDERWATER_GLSL
#define VIBE_UNDERWATER_GLSL

// THE LENS. The eye is a point, a lens is not: each pixel looks from its own place on a dome of this radius round the
// eye. Where that place is under the surface, the pixel sees the water from inside, else the air - so the surface
// crosses the picture as a line that moves with the waves instead of the whole picture switching at once.
const float kUwLens = 0.24;

// The surface's height over the still water round the eye: `swell` at the eye, `slope` its lean (x, z), small ripples on it.
float uw_lens_ripple(vec2 xz, float t) {
    return 0.0060 * sin(dot(xz, vec2(17.0, 6.0)) - 5.1 * t) + 0.0040 * sin(dot(xz, vec2(-9.0, 27.0)) - 6.6 * t)
         + 0.0022 * sin(dot(xz, vec2(46.0, -31.0)) + 9.3 * t);
}
// How high (m) the pixel's place on the lens stands over the surface. up: the eye over the surface at its own place.
float uw_lens_height(float up, vec2 eye_xz, vec3 dir, vec2 slope, float t) {
    vec2 o = dir.xz * kUwLens;
    return up + dir.y * kUwLens - dot(slope, o) - uw_lens_ripple(eye_xz + o, t);
}
// Two slopes in one float (each -1 .. 1 in 1/2000): scene.water_body.w, compose's lfx.sh_info.w. water_fx.cpp uw_pack_slope.
vec2 uw_unpack_slope(float p) {
    float hi = floor(p / 4096.0);
    return (vec2(hi, p - hi * 4096.0) - 2048.0) / 2000.0;
}

// THE WATER. Extinction a metre (clear coastal water: red goes first), and the light it scatters toward the eye.
vec3 uw_sigma(float turb) { return vec3(0.115, 0.050, 0.040) * turb; }
const vec3 kUwDown = vec3(0.55, 0.48, 0.48);        // the daylight's own loss on its way down, a share of the extinction
// The sun's way through the water (toward the sun), bent at the surface.
vec3 uw_sun_dir(vec3 sun) { return normalize(vec3(sun.x / 1.333, sqrt(max(1.0 - dot(sun.xz, sun.xz) / 1.777, 0.05)), sun.z / 1.333)); }
// The scattered light of a sight line `d` metres long that starts `depth` metres down along `dir`. sunl, sky: the
// sunlight and the sky over the surface. Exact for light that fades with depth: brighter looking up, dark blue downward.
vec3 uw_veil(vec3 dir, float d, float depth, vec3 sun, vec3 sunl, vec3 sky, float turb) {
    vec3  sig = uw_sigma(turb), kd = sig * kUwDown;
    float up = clamp(sun.y * 1.6, 0.0, 1.0);
    float c = max(dot(dir, uw_sun_dir(sun)), 0.0), c2 = c * c, c4 = c2 * c2;
    vec3  E = sunl * up * (0.20 + 0.10 * c2 + 0.30 * c4 * c4) + sky * 0.34;
    vec3  a = max(sig - kd * dir.y, sig * 0.2);
    // (the colour the water sends back: what it does not absorb)
    return vec3(0.090, 0.560, 0.640) * E * exp(-kd * max(depth, 0.0)) * sig * (1.0 - exp(-a * d)) / a;
}

// The pattern the waves' lenses throw (thin bright lines, 0 .. 1.5; after the tileable sine network in wide use).
float uw_lines(vec2 uv, float t, int steps, float power) {
    const float TAU = 6.28318530718;
    vec2  p = mod(uv * TAU, TAU) - 250.0, i = p;
    float c = 1.0;
    for (int n = 0; n < steps; ++n) {
        float tt = t * (1.0 - (3.5 / float(n + 1)));
        i = p + vec2(cos(tt - i.x) + sin(tt + i.y), sin(tt - i.y) + cos(tt + i.x));
        c += 1.0 / length(vec2(p.x / (sin(i.x + tt) / 0.005), p.y / (cos(i.y + tt) / 0.005)));
    }
    c = 1.17 - pow(c / float(steps), 1.4);
    return clamp(pow(abs(c), power), 0.0, 1.5);
}
#endif
