// ---- The planet, seen from high up -----------------------------------
// Below about a kilometre nothing here is used (the sky is exactly what it
// was). Above it, a view ray that leaves the local landscape and meets the
// planet's sphere is shaded as the planet's surface: land, sea, snow and
// cloudless day / night, under the same physical atmosphere (the sky-view
// LUT already holds the light scattered in on the way down; the
// transmittance LUT gives how much of the surface comes through).
// This is the far field only - the landscape you walk on is still the
// 2 km tile; see docs/ARCHITECTURE.md "Leaving the planet".
float pl_hash(vec3 p) { p = fract(p * 0.3183099 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float pl_noise(vec3 x) {
    vec3 i = floor(x), f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(pl_hash(i), pl_hash(i + vec3(1, 0, 0)), f.x), mix(pl_hash(i + vec3(0, 1, 0)), pl_hash(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(pl_hash(i + vec3(0, 0, 1)), pl_hash(i + vec3(1, 0, 1)), f.x), mix(pl_hash(i + vec3(0, 1, 1)), pl_hash(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}
float pl_fbm(vec3 p) {
    float a = 0.5, s = 0.0;
    for (int i = 0; i < 6; ++i) { s += a * pl_noise(p); p = p * 2.03 + 11.7; a *= 0.5; }
    return s;
}
// The landscape's own height formula (terrain_rm_heightfield.glsl terrainM,
// without the castle plateau and the editor's sculpting), with as many
// octaves as the view from up here resolves. This is what makes the ground
// seen from an aircraft the same country as the one walked on: the same
// mountains, the same lakes.
float pl_h21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 19.19);
    return fract((p3.x + p3.y) * p3.z);
}
vec3 pl_noised(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f), du = 6.0 * f * (1.0 - f);
    float a = pl_h21(i), b = pl_h21(i + vec2(1.0, 0.0)), c = pl_h21(i + vec2(0.0, 1.0)), d = pl_h21(i + vec2(1.0, 1.0));
    return vec3(a + (b - a) * u.x + (c - a) * u.y + (a - b - c + d) * u.x * u.y,
                du * (vec2(b - a, c - a) + (a - b - c + d) * u.yx));
}
// The shape of the world: shaders/world_map.glsl, the same text the raymarched landscape uses.
#define WM_NOISE(p) pl_noised(p).x
#define WM_CELL(i) u_exposure.gcell[i].xyz
#define WM_FRAC(i) u_exposure.gfrac[i].xyz
#define WM_NO_LEVEL_GROUND      // (no scene constants here: the planet from space shows the formula's ground)
#define WM_RIVER u_exposure.river
#include "world_map.glsl"
float g_pl_dd = 0.0;      // (the FBM's slope term, for the octaves left out)
float pl_shape2(vec2 wp, float octf) {
    vec2 p = wp * 0.003;
    float a = 0.0, b = 1.0;
    vec2 d = vec2(0.0);
    for (int i = 0; i < 6; ++i) {
        float w = clamp(octf - float(i), 0.0, 1.0);
        if (w <= 0.0) break;
        vec3 n = pl_noised(p);
        d += n.yz * w;
        a += w * b * n.x / (1.0 + dot(d, d));
        b *= 0.5;
        p = mat2(0.8, -0.6, 0.6, 0.8) * p * 2.0;
    }
    // The octaves too fine to see from here still lift the ground: add what
    // they add on average, or the height layers (snow line, lakes) would
    // shift with distance.
    float rest = 0.0, bb = 1.0;
    for (int i = 0; i < 6; ++i) { rest += bb * (1.0 - clamp(octf - float(i), 0.0, 1.0)); bb *= 0.5; }
    a += rest * 0.42 / (1.0 + dot(d, d));
    return a;
}
// Ground height at a point of the planet: `hp` its home coordinates (m), `Nf` the point (unit,
// planet frame), `D` its offset (m, planet frame) from the camera's ground point.
float pl_terrain(vec2 hp, vec3 Nf, vec3 D, float octf) {
    float dh = length(hp);
    float wT = smoothstep(wm_blend0, wm_blend1, dh);
    float a = wT < 1.0 ? pl_shape2(hp, octf) : 0.0;
    if (wT > 0.0) {
        float a3 = wm_shape3(D, min(octf, 6.0));
        float rest = 0.0, bb = 1.0;
        for (int i = 0; i < 6; ++i) { rest += bb * (1.0 - clamp(octf - float(i), 0.0, 1.0)); bb *= 0.5; }
        a3 += rest * 0.42 * 0.6;
        a = mix(a, a3, wT);
    }
    return dh < 100000.0 ? wm_height(a, hp, u_exposure.planet.z) : wm_height_globe(a, hp, Nf, u_exposure.planet.z);
}
vec4 atmo_aerial(vec2 uv, float d_km);
// ---- One weather map for every view of the clouds ---------------------
// The volumetric clouds (clouds.comp) grow where a 2D weather field says
// so. This is that same field (same hash, same cells, same wind drift), so
// the clouds painted on the land from high up and on the planet from space
// stand where the real ones are found on the way down.
float wm_hash(vec2 i) {
    uvec3 q = uvec3(ivec3(vec3(i, 7.0))) * uvec3(1597334673u, 3812015801u, 2798796415u);
    q = (q.x ^ q.y ^ q.z) * uvec3(1597334673u, 3812015801u, 2798796415u);
    return float(q.x) * (1.0 / 4294967295.0);
}
float wm_value(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(wm_hash(i), wm_hash(i + vec2(1, 0)), f.x), mix(wm_hash(i + vec2(0, 1)), wm_hash(i + vec2(1, 1)), f.x), f.y);
}
// How much cloud there is over world point `wxz` (m), 0..1, seen from above; `foot`: metres under a pixel.
float weather_cloud(vec2 wxz, float foot) {
    float size = max(u_exposure.misc.z, 0.2), cov = clamp(u_exposure.misc.y, 0.0, 1.0);
    vec2 wp = (wxz + vec2(1.0, 0.35) * u_exposure.misc.w) / (6500.0 * size);
    float wn = wm_value(wp) * 0.7 + wm_value(wp * 2.17 + 13.0) * 0.3;
    float map_cov = smoothstep(0.2, 0.8, clamp(smoothstep(0.2, 0.8, wn) + (cov - 0.5) * 1.5, 0.0, 1.0));
    if (map_cov <= 0.01) return 0.0;
    // The cloud shapes inside a weather cell (the volumetric ones come from a 3D noise): broken into
    // clumps while the view resolves them, their average beyond.
    float lump = wm_value(wp * 6.3 + 3.1) * 0.6 + wm_value(wp * 14.7 + 9.0) * 0.4;
    float res = 1.0 - smoothstep(0.15, 0.6, foot / (6500.0 * size / 6.3));
    float shape = mix(0.55, smoothstep(0.62 - 0.45 * map_cov, 0.80 - 0.30 * map_cov, lump), res);
    float deck = smoothstep(0.68, 0.92, cov);                 // bad weather: a closed sheet
    return clamp(max(map_cov * shape, deck * (0.70 + 0.28 * mix(0.5, lump, res))), 0.0, 1.0);   // (a deck has thicker and thinner parts)
}
// 0 while the volumetric clouds are what is drawn, 1 once they have faded (atmosphere.cpp: 4 - 14 km above their top).
float weather_paint_w() {
    float alt_m = (pc.atmo.z - 6360.0) * 1000.0;
    return smoothstep(u_exposure.misc.x + 4000.0, u_exposure.misc.x + 14000.0, alt_m);
}

// Returns the planet's contribution in rgb and how much it replaces the sky's below-horizon colour in a.
vec4 planet_surface(vec3 dir, vec3 sun) {
    const float Rg = 6360.0;                                   // km
    float r = pc.atmo.z;                                       // camera distance from the planet centre (km)
    float alt = r - Rg;
    float k = smoothstep(0.10, 0.22, alt);
    if (k <= 0.0 || dir.y >= 0.0) return vec4(0.0);
    // Ray from (0, r, 0) against the sphere.
    float b = r * dir.y;
    float disc = b * b - (r - Rg) * (r + Rg);                 // (not r*r - Rg*Rg: that loses the altitude in rounding low down)
    if (disc < 0.0) return vec4(0.0);
    float t = -b - sqrt(disc);
    if (t <= 0.0) return vec4(0.0);
    vec3 P = vec3(0.0, r, 0.0) + dir * t;                      // on the sphere, km, in the camera's frame (up = y)
    vec3 N = P / Rg;
    // The same point in the planet's own frame: the camera has travelled
    // over the map, which is that far round the sphere. Home (the map's
    // origin) is the planet's top; `m` is the place on the flat map (km).
    // (the frame at the camera's ground point, from the engine: the planet is a real sphere and
    // the camera may be anywhere on it)
    mat3 gF = mat3(u_exposure.gf0.xyz, u_exposure.gf1.xyz, u_exposure.gf2.xyz);
    vec3 Nf = normalize(gF * N);
    float sth = length(Nf.xz);
    float th = (Nf.y > 0.0) ? asin(min(sth, 1.0)) : 3.14159265 - asin(min(sth, 1.0));
    vec2 m = Rg * Nf.xz * (sth > 1e-5 ? th / sth : 1.0);
    vec3 Pf = Nf * Rg;
    // The map: continents from noise on the sphere; the place we stand on is land.
    float wm_v = wm_continent_globe(m, Nf);                      // the world map: > 0 land, < 0 sea
    float land = smoothstep(-0.012, 0.012, wm_v);
    land = mix(1.0, land, smoothstep(1.45, 1.9, length(m)));     // (home itself is the landscape, lakes and all)
    float high = wm_ranges_globe(m, Nf) * smoothstep(2.6, 6.0, length(m));    // the world map's high ranges (home's own mountains: the landscape)
    float lat = abs(Nf.z);                                     // a pole along z: ice caps
    float detail = pl_fbm(Nf * 60.0);
    vec3 forest = mix(vec3(0.045, 0.085, 0.030), vec3(0.090, 0.110, 0.045), detail);
    vec3 dry    = vec3(0.21, 0.17, 0.10);
    vec3 rock   = vec3(0.16, 0.15, 0.14);
    // Country-sized and field-sized variation (visible from an aircraft's height).
    float region = pl_fbm(Pf * 0.045 + 3.0), field = pl_fbm(Pf * 0.55 + 9.0);
    forest *= 0.70 + 0.75 * field;
    vec3 col = mix(forest, dry * (0.75 + 0.5 * field), smoothstep(0.42, 0.70, 0.5 * pl_noise(Nf * 9.0 + 3.0) + 0.5 * region) * (1.0 - high));
    col = mix(col, rock, high * 0.8);
    float snow = max(high * high * 0.55 * smoothstep(0.40, 0.80, detail + 0.3 * high), smoothstep(0.80, 0.90, lat + 0.08 * detail));   // on the ranges; and the polar caps
    col = mix(col, vec3(0.80, 0.83, 0.88), snow);
    vec3 sea = mix(vec3(0.010, 0.035, 0.075), vec3(0.030, 0.105, 0.120), smoothstep(-0.07, 0.0, wm_v));   // deep; shallows along the coast
    // The middle distance: the country around home, from the landscape's own
    // heights (out to some 50 km, and only while the view resolves them).
    vec3 nl = N;                                               // the ground's normal for the sunlight
    float md = length(m);
    float foot = t * 1.2 / max(dot(N, -dir), 0.08);            // metres of ground under one pixel
    float octf = clamp(log2(333.0 / max(2.0 * foot, 1e-3)) + 1.0, 0.0, 6.0);
    // (the home country reaches far: from the heights where its edge would be in view the
    // raymarched landscape must not end in a different-looking planet)
    float w_home = 1.0 - smoothstep(350.0, 900.0, md);
    // (anywhere on the planet: the land's own heights wherever the view resolves them)
    float w_mid = smoothstep(0.3, 2.0, octf);
    vec3 tXc = vec3(1.0, 0.0, 0.0), tZc = vec3(0.0, 0.0, 1.0);    // the map's east and south at the point, in the view's frame
    if (w_mid > 0.0) {
        vec2 wp = m * 1000.0;
        float e = max(foot, 3.0);
        vec3 tXp = abs(Nf.x) < 0.95 ? normalize(vec3(1.0, 0.0, 0.0) - Nf * Nf.x) : normalize(vec3(0.0, 0.0, 1.0) - Nf * Nf.z);
        vec3 tZp = cross(tXp, Nf);
        tXc = tXp * gF; tZc = tZp * gF;
        vec3 Dp = gF * ((P - vec3(0.0, Rg, 0.0)) * 1000.0);
        float h0 = pl_terrain(wp, Nf, Dp, octf);
        float hx = pl_terrain(wp + vec2(e, 0.0), Nf, Dp + tXp * e, octf), hz = pl_terrain(wp + vec2(0.0, e), Nf, Dp + tZp * e, octf);
        vec3 tn = normalize(vec3(h0 - hx, e, h0 - hz));
        // Away from home the country varies by region: lowlands (greener, more water) and highlands (more snow).
        // (Nothing within 120 km of home: that is where the raymarched landscape is seen and cross-fades into this -
        // with other heights here the two did not line up, and hollows and snow hopped as the fade band moved.)
        float wl = u_exposure.planet.z, gsnow = u_exposure.planet.w;
        float patchn = pl_noise(vec3(wp * 0.004, 1.3)), fine = pl_noise(vec3(wp * 0.05, 4.1));
        // The landscape's own height layers: sand, grass (wooded), dirt, rock, snow.
        vec4 ha = u_exposure.hl0, hb = u_exposure.hl1;
        float hn = h0 + (fine - 0.5) * 5.0;                                                 // ragged borders
        vec3 g = mix(vec3(0.030, 0.055, 0.026), vec3(0.070, 0.092, 0.040), patchn) * (0.75 + 0.5 * fine);
        vec3 rockc = vec3(0.17, 0.16, 0.145) * (0.8 + 0.4 * fine);
        vec3 mc = mix(vec3(0.30, 0.26, 0.18), g, smoothstep(ha.x, ha.y, hn));
        mc = mix(mc, mix(g, vec3(0.16, 0.125, 0.085), 0.30), smoothstep(ha.z, ha.w, hn));    // (the dirt band is wooded too)
        mc = mix(mc, rockc, max(smoothstep(hb.x, hb.y, hn), smoothstep(0.16, 0.40, 1.0 - tn.y)));
        mc = mix(mc, vec3(0.80, 0.83, 0.88), smoothstep(hb.z, hb.w, hn) * smoothstep(0.45, 0.75, tn.y));
        mc = mix(vec3(0.30, 0.26, 0.18), mc, smoothstep(wl + 0.4, wl + 2.5, h0));          // the sand at the water's edge
        mc = mix(mc, vec3(0.80, 0.83, 0.88), gsnow * smoothstep(0.55, 0.85, tn.y));         // snow lying on it
        float wet = 1.0 - smoothstep(wl - 0.3, wl + 0.3, h0);
        vec3 lake = mix(vec3(0.012, 0.045, 0.060), vec3(0.62, 0.70, 0.76), smoothstep(0.5, 0.9, gsnow));   // frozen in winter
        mc = mix(mc, lake, wet);
        col = mix(col, mc, w_mid);
        sea = mix(sea, lake, w_mid);
        land = mix(land, 1.0 - wet * (1.0 - smoothstep(0.5, 0.9, gsnow)), w_mid);
        nl = normalize(N + (tXc * tn.x + tZc * tn.z) * (w_mid * (1.0 - wet)));
    }
    // Where the view no longer resolves those heights (shallow, far): the same country's average look, not the generic map.
    {
        float w_avg = w_home * (1.0 - smoothstep(0.3, 2.0, octf));
        // how much of it lies above the snow line: most of home, little of the low country beyond
        float snow_share = mix(smoothstep(160.0, 40.0, u_exposure.hl1.z) * mix(1.0, 0.18, smoothstep(1.5, 4.0, md)), 1.0, u_exposure.planet.w);
        // (the land's own colours from above, with the share of snow it has - not a flat grey: from
        // orbit the home country stood out as a pale block against the rest of the continent)
        vec3 avg = mix(col, vec3(0.80, 0.83, 0.88), snow_share * 0.92);
        col = mix(col, avg, w_avg);               // (the land's colour; where there is sea is the sea map's to say)
    }
    col = mix(sea, col, land);
    // The sites (engine/globe.h Site), so that they can be told from high up and from orbit.
    // Seawatch is an island the map above does not have - the landscape formula raises it only
    // near by (terrain.cpp site_ground): drawn here as it looks from the air, a meadow top, a
    // ring of woods on its slopes, a beach. And both sites show their lanterns at night.
    float site_glow = 0.0;
    {
        float lamp_km = max(0.35, 0.003 * foot);                 // (never under about three pixels wide)
        vec3 sg = vec3(u_exposure.misc2.z, u_exposure.misc2.w, u_exposure.sun_land.w);
        if (dot(sg, sg) > 0.5) {
            float dk = Rg * length(Nf - sg);                     // km from its centre
            if (dk < 6.0) {
                vec3 isle = mix(vec3(0.085, 0.135, 0.045), vec3(0.040, 0.075, 0.028), smoothstep(0.30, 0.36, dk));
                isle = mix(isle, vec3(0.30, 0.26, 0.18), smoothstep(1.12, 1.22, dk));
                col = mix(col, isle, 1.0 - smoothstep(1.24, 1.32, dk));
                col = mix(col, vec3(0.030, 0.105, 0.120), (1.0 - smoothstep(1.32, 1.9, dk)) * smoothstep(1.24, 1.32, dk) * 0.7);   // the shallows round it
                site_glow = exp(-dk * dk / (lamp_km * lamp_km));
            }
        }
        site_glow = max(site_glow, exp(-dot(m, m) / (lamp_km * lamp_km)));       // home: the castle and its road
    }
    // Weather systems: broad swirls of cloud over it.
    float cl = smoothstep(0.56, 0.76, pl_fbm(Nf * 7.0 + vec3(0.0, 0.0, 0.31 * pl_fbm(Nf * 3.0))) * 0.65 + pl_fbm(Nf * 38.0 + 5.0) * 0.35);
    // (...while the local layer is what you see: from 25 km up, where the raymarched land and its
    // clouds hand over to this far field, the painted weather lies over home as well)
    cl *= 1.0 - 0.9 * exp(-dot(m, m) / (350.0 * 350.0));
    {
        // Over the home country: the same clouds as the ones found on the way down (where the
        // ray passes the layer, about half its top's height above the ground).
        float lay_km = 0.0005 * u_exposure.misc.x;
        vec2 mc_km = m - dir.xz * (lay_km / max(dot(N, -dir), 0.08));
        float home_cl = weather_cloud(mc_km * 1000.0, foot) * weather_paint_w();
        cl = max(cl, home_cl * (1.0 - smoothstep(250.0, 700.0, md)));
    }           // fair weather over home (the local cloud layer is drawn separately)
    col = mix(col, vec3(0.86), cl * 0.8);
    nl = normalize(mix(nl, N, cl * 0.8));
    // Sunlight on the ground, through the atmosphere above that spot.
    float ndl = dot(N, sun);
    vec3 t_sun = textureLod(u_atmo_trans, trans_uv(Rg + 0.02, clamp(ndl, -0.15, 1.0)), 0.0).rgb;
    // The land is lit exactly as the raymarched landscape is (terrain_raymarch.frag), at every
    // altitude: the same sunlight (scene.sun_color), the same sky fill (scene.sky_color x 0.75 x
    // (0.5 + 0.5 up)), and the share the far ground keeps without its occlusion terms (0.74).
    // Around the planet the sun's light changes with the local sun height, RELATIVE to home
    // (that light already has home's atmosphere in it); so does the sky fill.
    vec3 t_home = textureLod(u_atmo_trans, trans_uv(Rg + 0.02, clamp(sun.y, -0.15, 1.0)), 0.0).rgb;
    vec3 t_rel = clamp(t_sun / max(t_home, vec3(2e-3)), 0.0, 1.6);
    float day_rel = clamp(smoothstep(-0.15, 0.10, ndl) / max(smoothstep(-0.15, 0.10, sun.y), 0.06), 0.0, 1.0);
    vec3 lit = col * (u_exposure.sun_land.rgb * t_rel * max(dot(nl, sun), 0.0) +
                      pc.sky_color.rgb * (0.75 * (0.5 + 0.5 * dot(nl, N)) * day_rel)) * 0.74;
    // (the sites' lanterns: lit where it is night at that spot, hidden by cloud)
    // (pc.sun_dir is the moon at night: go by how much light there is)
    lit += vec3(1.0, 0.62, 0.28) * (site_glow * (1.0 - smoothstep(0.05, 0.6, dot(atmo_sun_illum(), vec3(0.2126, 0.7152, 0.0722)))) * (1.0 - cl) * 0.9);
    // Sea glint.
    vec3 hv = normalize(sun - dir);
    lit += (1.0 - land) * (1.0 - cl) * t_sun * pow(max(dot(N, hv), 0.0), 220.0) * 0.05 * atmo_sun_illum();
    // What of it reaches the eye: T(eye -> ground) = T(ground -> space, back along the ray) / T(eye -> space, the same way).
    vec3 t_g = textureLod(u_atmo_trans, trans_uv(Rg + 0.02, max(dot(N, -dir), 0.02)), 0.0).rgb;
    vec3 t_c = textureLod(u_atmo_trans, trans_uv(r, max(-dir.y, 0.02)), 0.0).rgb;
    vec3 T = clamp(t_g / max(t_c, vec3(1e-4)), 0.0, 1.0);
    // (comes in with distance: the raymarched landscape in front of this has none of it, and the two must join)
    T = mix(vec3(1.0), T, smoothstep(60.0, 350.0, t));
    // (the light lost on the way is mostly scattered back in as the blue veil, not gone: without
    // that share the snow country was beige from orbit)
    T = mix(T, vec3(dot(T, vec3(0.2126, 0.7152, 0.0722))), 0.85);
    // The same haze the real landscape below gets (the aerial-perspective volume, to its far end).
    // (as the raymarched landscape in front of it gets it: the volume over the first 1.5 km, then the
    // slow ground haze of terrain_raymarch.frag rm_haze_dist, toward the colour of fully hazed air)
    vec2 uvh = gl_FragCoord.xy * pc.viewport.zw;
    vec4 ap = mix(vec4(0.0, 0.0, 0.0, 1.0), atmo_aerial(uvh, min(t, 1.2)), aerial_obj_w());     // (one haze near the ground: aerial_obj_w)
    // (the haze colour of terrain_raymarch.frag: grey by day, dark at night)
    // (pc.sun_dir is the moon at night: go by how much light there is)
    // (2026-11-23: the sky just over the horizon that way, as ground_haze.glsl has it now -
    //  it was a fixed grey, lighter than the sky at night)
    vec3 hazed;
    {
        vec3 hs = normalize(pc.sun_dir.xyz);
        float haz = 0.0;
        if (dot(dir.xz, dir.xz) > 1e-8 && dot(hs.xz, hs.xz) > 1e-8)
            haz = acos(clamp(dot(normalize(dir.xz), normalize(hs.xz)), -1.0, 1.0));
        haz = max(haz, 0.70);            // (as ground_haze.glsl: not the glow round the sun)
        hazed = textureLod(u_atmo_sky, skyview_uv(0.03, haz), 0.0).rgb * atmo_sun_illum();
    }
    float tm = t * 1000.0 * min(1.0, 2.5 / max(alt, 0.001));         // the part of the ray in the hazy air near the ground
    vec3 ext = exp(-((tm > 1500.0) ? 1500.0 + (tm - 1500.0) * 0.004 : tm) * vec3(0.00019, 0.000213, 0.000247));      // (ground_haze.glsl kGroundHazeClear: keep in step; clear weather - compose has not the weather's haze_k)
    ext = mix(ext, vec3(1.0), smoothstep(20.0, 80.0, alt));          // from space: the veil in atmo_sky is the air
    vec3 seen = lit * T * ap.a + ap.rgb * atmo_sun_illum();
    return vec4(seen * ext + hazed * (1.0 - ext), k);
}
