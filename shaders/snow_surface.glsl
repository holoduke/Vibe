// snow_surface.glsl - WHAT LYING SNOW LOOKS LIKE, one source for summer's old snow, the cone's drifts and winter.
//   snow_relief  the surface the wind leaves: drifts, the ridges it cuts, ripples, crumbs and grain
//   snow_edge    where a soft amount of snow (0..1) really ends: hollows keep it, ribs lose it, with a clear rim
//   snow_tone    its colour: clean and wind-packed snow, old snow with dust
//   snow_glint   single crystals in the sun (per frame, close by)
// `px` is a pixel's (or a baked texel's) width in metres. Every scale fades out before it is smaller than that, so
// nothing shimmers. The first three run in the baked ground (terrain_rm_bake.glsl), once per texel.
#ifndef VIBE_SNOW_SURFACE_GLSL
#define VIBE_SNOW_SURFACE_GLSL
const vec3 kSnowFresh = vec3(0.775, 0.800, 0.835);
const vec3 kSnowPacked = vec3(0.665, 0.705, 0.765);
const vec3 kSnowOld = vec3(0.660, 0.682, 0.715);      // summer's snow, and what lies on stones and meshes
const vec3 kSnowDust = vec3(0.430, 0.405, 0.370);

float snow_fade(float px, float cell) { return 1.0 - smoothstep(0.30, 0.85, px / cell); }
#include "corner_hash.glsl"
// tile_noise2_rot with its slope in the world: (value 0..1, d/dx, d/dz)
vec3 snow_nd(vec2 wp, vec3 abc, vec2 k, vec2 off) {
    vec2 n = max(round(kTile * k / abc.z), vec2(1.0)), s = n / kTile;
    vec2 p = vec2(abc.x * wp.x + abc.y * wp.y, -abc.y * wp.x + abc.x * wp.y) * s + off;
    vec2 i = floor(p), f = p - i;
    vec2 u = f * f * (3.0 - 2.0 * f), du = 6.0 * f * (1.0 - f);
    vec2 i0 = i - n * floor(i / n + 0.5), i1 = (i + 1.0) - n * floor((i + 1.0) / n + 0.5);
    vec4 h4 = ch_h21(i0, i1, 19.19);
    float a = h4.x, b = h4.y, c = h4.z, d = h4.w;
    float e = a - b - c + d;
    vec2 g = du * vec2(b - a + e * u.y, c - a + e * u.x) * s;
    return vec3(a + (b - a) * u.x + (c - a) * u.y + e * u.x * u.y, abc.x * g.x - abc.y * g.y, abc.y * g.x + abc.x * g.y);
}
// xy = the slope (dh/dx, dh/dz), z = the height of the parts under a metre (m, 0 .. 0.05), w = how wind-packed (0..1).
// The wind blows along (3,4)/5. `up` = the landscape normal's y: a steep slope sheds what the wind builds.
vec4 snow_relief(vec2 p, float px, float up) {
    const vec3 W = vec3(3.0, 4.0, 5.0);
    float flat_k = mix(0.45, 1.0, smoothstep(0.66, 0.90, up));
    vec3 d = snow_nd(p, W, vec2(1.0 / 9.0, 1.0 / 5.5), vec2(3.0, 11.0));
    vec2 g = d.yz * (0.48 * snow_fade(px, 5.5) * (0.4 + 0.6 * flat_k));
    float pack = smoothstep(0.38, 0.72, d.x), h = 0.0;
    float f = snow_fade(px, 0.60);
    if (f > 0.0) {
        // ridges along the wind, cut into the packed crests; two sizes so that no row repeats
        float amp = 0.058 * f * pack * flat_k;
        vec3 a = snow_nd(p + d.yz * 1.5, W, vec2(0.42, 1.65), vec2(7.0, 5.0));
        vec3 b = snow_nd(p, vec3(4.0, 3.0, 5.0), vec2(0.95, 3.1), vec2(1.0, 23.0));
        float ra = 1.0 - abs(2.0 * a.x - 1.0), rb = 1.0 - abs(2.0 * b.x - 1.0);
        g += a.yz * (-4.0 * sign(a.x - 0.5) * ra * amp) + b.yz * (-1.6 * sign(b.x - 0.5) * rb * amp);
        h += amp * (ra * ra + 0.4 * rb * rb);
    }
    f = snow_fade(px, 0.15);
    if (f > 0.0) {      // ripples across the wind where the snow is loose
        vec3 a = snow_nd(p + d.yz * 2.0, W, vec2(6.4, 1.3), vec2(13.0, 2.0));
        float amp = 0.0115 * f * (1.0 - 0.75 * pack) * flat_k;
        g += a.yz * amp; h += a.x * amp;
    }
    f = snow_fade(px, 0.045);
    if (f > 0.0) {      // crumbs
        vec3 a = snow_nd(p, vec3(7.0, 24.0, 25.0), vec2(22.0), vec2(5.0, 9.0));
        g += a.yz * (0.0042 * f); h += a.x * 0.0042 * f;
    }
    f = snow_fade(px, 0.014);
    if (f > 0.0) g += snow_nd(p, vec3(5.0, 12.0, 13.0), vec2(71.0), vec2(2.0, 31.0)).yz * (0.0015 * f);
    return vec4(g, h, pack);
}
// `fill`: + in a hollow, - on a rib (about -1 .. 1).
float snow_edge(float m, vec2 p, float px, float fill) {
    if (m < 0.004) return 0.0;
    if (m > 0.996 && fill >= 0.0) return 1.0;
    float n = 0.46 * tile_noise2_rot(p, vec3(3.0, 4.0, 5.0), vec2(1.0 / 26.0, 1.0 / 15.0), vec2(19.0))
            + 0.32 * mix(0.5, tile_noise2_rot(p, vec3(7.0, 24.0, 25.0), vec2(1.0 / 5.0), vec2(4.0)), snow_fade(px, 5.0))
            + 0.22 * mix(0.5, tile_noise2_rot(p, vec3(5.0, 12.0, 13.0), vec2(1.0 / 1.1), vec2(8.0)), snow_fade(px, 1.1));
    n = clamp((n - 0.5) * 1.55 + 0.5, 0.0, 1.0);
    float w = mix(0.07, 0.30, smoothstep(0.3, 5.0, px));
    m = clamp(m + 0.38 * fill * smoothstep(0.0, 0.25, m), 0.0, 1.0);
    return smoothstep(n - w, n + w, mix(-w, 1.0 + w, m));
}
// The slope of a snow layer's edge (dh/dx, dh/dz) where its amount m runs from 1 to 0: about 35 cm thick, and never thinner
// than a pixel or two, so that a drift far up a mountain still has a lit side and a shaded one. Derivatives: a flat call.
vec2 snow_lip(float m, vec2 p, float px) {
    vec2 a = dFdx(p), b = dFdy(p);
    float det = a.x * b.y - a.y * b.x;
    if (abs(det) < 1e-12 || m > 0.995) return vec2(0.0);
    vec2 d = vec2(dFdx(m), dFdy(m));
    vec2 g = vec2(d.x * b.y - d.y * a.y, d.y * a.x - d.x * b.x) / det;      // (dm/dx, dm/dz)
    g *= max(0.35, 1.3 * px);
    float l = length(g);
    return g * (min(l, 1.25) / max(l, 1e-4));
}
vec3 snow_tone(float fresh, float pack, float dust) {
    vec3 c = mix(kSnowOld, mix(kSnowFresh, kSnowPacked, 0.75 * pack), fresh);
    c *= mix(1.0, 0.94 + 0.09 * (1.0 - pack), 1.0 - fresh);
    return mix(c, kSnowDust, dust);
}
// Less sky reaches the floor between the ridges: a little darker and bluer there. `h` = snow_relief's height.
vec3 snow_hollow(float h, float px) {
    return mix(vec3(1.0), mix(vec3(0.86, 0.90, 0.96), vec3(1.04), smoothstep(0.0, 0.045, h)), snow_fade(px, 0.60));
}
// How much of a finished ground colour is snow: bright and not yellow (the baked pictures carry no share of their own).
float snow_of(vec3 albedo) {
    return smoothstep(0.42, 0.58, min(albedo.r, albedo.g)) * smoothstep(-0.015, 0.015, albedo.b - albedo.r);
}
// Crystals that mirror the sun into the eye: one facet per cell, cells a little over a pixel wide, few of them bright. x sun radiance.
float snow_glint(vec3 p, vec3 n, vec3 v, vec3 l, float px) {
    float lv = log2(max(px * 1.4 / 0.0015, 1.0)), l0 = floor(lv), sum = 0.0;
    vec3 H = normalize(v + l);
    for (int k = 0; k < 2; ++k) {
        float cell = 0.0015 * exp2(l0 + float(k));
        vec2 q = p.xz / cell, i = mod(floor(q), 4096.0), f = fract(q) - 0.5;
        float r1 = tile_h21(i + 17.0), r2 = tile_h21(i.yx + 71.0);
        float ang = 6.2832 * r1, tilt = 0.75 * sqrt(r2);
        vec3 facet = normalize(n + vec3(cos(ang), 0.0, sin(ang)) * tilt);
        float s = smoothstep(0.9955, 0.9995, dot(facet, H)) * (1.0 - smoothstep(0.10, 0.25, dot(f, f)));
        s *= smoothstep(0.70, 1.0, tile_h21(i + vec2(131.0, 7.0)));
        sum += s * (k == 0 ? 1.0 - (lv - l0) : lv - l0);
    }
    return sum;
}
#endif
