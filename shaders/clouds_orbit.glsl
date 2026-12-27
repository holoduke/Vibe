// The clouds from high up and from orbit (clouds.comp; the weather: planet_weather.glsl). Between the storms of the map
// (hundreds of km) and the single tower (a few) lie the patterns one sees from space: streaks along a front, clusters, cells of
// broken low cloud, open lanes. They come from the shape noise read as a volume at places of the globe, each scale turned its
// own way, so that no tile of it shows, and drawn out along the bands of the map.
const vec2 kLocalSky = vec2(25000., 80000.);     // m along the ground: up to here the sky the weather makes at the eye, from there on the planet's
const float kOrbitWhite = .80;                   // the white of a thick bank in full sun, against the land's

vec4 planet_at(vec3 G) {
    vec2 n = vec2(textureSize(planet_map, 0));
    return textureLod(planet_map, clamp(pw_map_uv(G), .5 / n, 1. - .5 / n), 0.);
}
// One scale of it: `km` the size of a tile. About -0.5 .. 0.5 round 0.
float orbit_noise(vec3 G, float km, int k) {
    const mat3 A = mat3(.36, .48, -.80, -.80, .60, .0, .48, .64, .60), B = mat3(.60, .0, .80, .64, .60, -.48, -.48, .80, .36);
    vec3 q = G * (kPlanetKm / km);
    q = k == 0 ? A * q : k == 1 ? B * q : k == 2 ? A * (B * q) : k == 3 ? B * (B * q) : k == 4 ? A * (A * q) : B * (A * q);
    return textureLod(u_shape, fract(q + float(k) * vec3(.37, .11, .73)), 0.).r - .36;
}
// The same without a repeat (2026-12-27). From orbit one sees dozens of tiles of the small scales side by side, and they made a
// weave. `place`: any slow pattern, some units from one end to the other - each whole step of it reads another part of the
// tile, with a soft seam between, so what lies next to each other never comes from the same place twice.
float orbit_loose(vec3 G, float km, int k, float place) {
    const vec3 way = vec3(.8191725, .6710436, .5497005);
    float step_ = floor(place), seam = smoothstep(.3, .7, place - step_);
    float v = 0.;
    if (seam < 1.) v = orbit_noise(G + fract(way * step_) * (km / kPlanetKm), km, k);
    if (seam > 0.) v = mix(v, orbit_noise(G + fract(way * (step_ + 1.)) * (km / kPlanetKm), km, k), seam);
    return v;
}
// The way the bands of the map run at G (about a unit vector along the ground); where the map has none, along the wind.
vec3 orbit_flow(vec3 G, vec3 e, vec3 n, float here) {
    const float s = .006;
    vec2 g = vec2(planet_at(normalize(G + e * s)).x - here, planet_at(normalize(G + n * s)).x - here);
    float k = length(g);
    // (goes over into the wind's way: with a jump to it where the map is flat, the edge of a closed bank was a staircase of the
    //  map's texels, 15 km a step)
    float clear_ = smoothstep(.004, .05, k);
    return e * (1. - clear_) + (e * -g.y + n * g.x) * (clear_ / max(k, 1e-5));
}
// The map at G with its outlines drawn out by some tens of kilometres this way and that: a storm has no smooth edge.
vec4 planet_frayed(vec3 G, vec3 e, vec3 n) {
    float a = .024 * orbit_noise(G, 340., 4) + .010 * orbit_noise(G, 120., 3), b = .024 * orbit_noise(G, 340., 3) + .010 * orbit_noise(G, 120., 5);
    return planet_at(normalize(G + e * a + n * b));
}
// The larger patterns (tiles of 900 to 130 km), the same for the drawn picture and for the towers one flies among.
float orbit_broad(vec3 G, vec3 flow) {
    float a = 0.;
    for (int i = -1; i <= 1; ++i) a += orbit_noise(G + flow * (float(i) * .010), 900., 0) + .8 * orbit_noise(G + flow * (float(i) * .004), 340., 1);
    return a / 3. + .62 * orbit_loose(G, 130., 2, 3. * a);
}
// How high the cloud stands (0 its edge, 1 a closed bank) for a coverage and the patterns there. Two readers, which must agree:
// the picture from space (orbit_height) and the window the towers grow by.
// (as much of the ground as the towers of the march cover at that coverage: a fifth to a third up to 0.7, closed near 0.95)
float orbit_stand(float cov, float patterns) {
    float open_ = clamp((cov - pw.pole.w) / (.97 - pw.pole.w), 0., 1.);
    float full = .28 * smoothstep(.04, .62, open_) + .80 * smoothstep(.60, .97, open_);
    return full * 1.30 - .15 + patterns * (.66 + .80 * smoothstep(.0, .5, open_) * (1. - .35 * full));
}
// The coverage that makes the towers stand so (0.68 and up is a deck).
float stand_cover(float stand) { return clamp(.42 + .80 * stand, 0., .97); }

void planet_bake(ivec2 px) {
    px.y += int(pc.light_col.x);
    ivec2 n = imageSize(out_planet);
    if (px.y >= n.y) return;
    imageStore(out_planet, px, planet_sky(pw_map_way((vec2(px) + .5) / vec2(n))));
}
vec3 eye_to_planet(vec3 v) { return v + 2. * cross(pw.eye.xyz, cross(pw.eye.xyz, v) + pw.eye.w * v); }
void window_bake(ivec2 px) {
    vec2 m = pw_window_metres((vec2(px) + .5) / vec2(imageSize(out_window)));
    float d = max(length(m), .01), a = min(d / kPlanetR, 3.1);
    vec3 G = eye_to_planet(vec3(m.x / d * sin(a), cos(a), m.y / d * sin(a)));
    vec3 e = normalize(cross(pw.pole.xyz, G) + vec3(1e-6)), n = cross(G, e);
    vec4 s = planet_frayed(G, e, n);
    float broad = orbit_broad(G, orbit_flow(G, e, n, s.x));
    s = pw_with_site(G, s);
    // (near enough for the grid to hold it: the finer patterns of the picture, so that the towers stand where it shows cloud)
    float f62 = orbit_loose(G, 62., 3, 9. * broad);
    float fine = (.56 * f62 + .44 * orbit_loose(G, 23., 4, 9. * broad + 7. * f62) * (1. - smoothstep(60000., 160000., d))) * (1. - smoothstep(200000., 500000., d));
    // (short of closed where it does not rain: a closed one is a flat slab from the air)
    imageStore(out_window, px, vec4(min(stand_cover(orbit_stand(s.x, broad + .8 * fine)), mix(.90 + .40 * fine, 1., smoothstep(.12, .42, s.y))), s.y, s.z, clamp(.8 * broad, -.5, .5)));
}

// How high the cloud stands over G: 0 its edge, 1 a closed bank, above that its towers. `foot`: metres a pixel; patterns finer
// than that are left out. `flow`: the finer ones are drawn out along the bands too, most where the bands are clear.
float orbit_height(vec3 G, vec3 flow, float cov, float sheet, float broad, float foot) {
    float fine = 0.;
    const float km[4] = float[4](62., 23., 8.5, 3.1);
    const float amp[4] = float[4](.56, .44, .34, .26);
    float place = 9. * broad;
    for (int i = 0; i < 4; ++i) {
        float w = 1. - smoothstep(.04, .20, foot / (km[i] * 1000.));
        if (w <= 0.) break;
        float v = i > 1 ? orbit_loose(G, km[i], 3 + (i & 1), place)
                        : .5 * (orbit_loose(G + flow * (km[i] * 3.2e-5), km[i], 3 + (i & 1), place) + orbit_loose(G - flow * (km[i] * 3.2e-5), km[i], 3 + (i & 1), place));
        fine += w * amp[i] * v;
        place += 7. * v;
    }
    // closed cells: a sheet of low cloud breaks up in a net of dark lanes
    if (sheet > .05 && foot < 9000.) fine += sheet * .42 * (textureLod(u_detail, fract(G * (kPlanetKm / 210.)), 0.).r - .5) * (1. - smoothstep(3000., 9000., foot));
    return orbit_stand(cov, broad + fine);
}
// The picture: colour (times its opacity) and opacity; `shade`: how much of the ground's light the clouds beside it take.
// `open_`: 1 where the weather leaves the sky open, 0 where it closes it.
vec4 orbit_clouds(vec3 G, float foot, float incidence, vec3 sunP, float solar, vec3 sun_l, vec3 amb, out float shade, out float open_) {
    shade = 0.;
    vec3 e = normalize(cross(pw.pole.xyz, G) + vec3(1e-6)), n = cross(G, e);
    float f = foot / sqrt(max(incidence, .05));
    vec4 raw = planet_frayed(G, e, n);
    vec3 flow = orbit_flow(G, e, n, raw.x);
    vec4 s = pw_with_site(G, raw);
    open_ = 1. - smoothstep(.50, .72, s.x);
    float broad = orbit_broad(G, flow);
    float h = orbit_height(G, flow, s.x, s.z, broad, f);
    // The bands a wind draws: long ones, and threads in them. The veils are made of them, and a storm's closed banks have them
    // as thicker and thinner arms.
    float band = 0., thread = 0., arms = smoothstep(.55, 1.05, h);
    if (s.w > .02 || arms > 0.) {
        for (int i = -2; i <= 2; ++i) band += .2 * orbit_noise(G + flow * (float(i) * .006), 260., 4);
        for (int i = -1; i <= 1; ++i) thread += orbit_loose(G + flow * (float(i) * .0022), 44., 5, 9. * broad);
        h += arms * (1.9 * band + .24 * thread - .12);
    }
    // Toward the sun: what stands higher there shades this cloud, and a cloud over there shades the ground here.
    vec3 toSun = sunP - G * dot(sunP, G);
    float low = length(toSun);
    toSun /= max(low, 1e-3);
    float reach = clamp(low / max(solar, .10), .25, 4.);           // (how long the shadows are)
    float relief = 0.;
    if (solar > -.08) {
        float step_ = max(2200., 1.5 * f);
        float h1 = orbit_height(normalize(G + toSun * (step_ / kPlanetR)), flow, s.x, s.z, broad, f);
        vec3 g2 = normalize(G + toSun * (5. * step_ / kPlanetR));
        float h2 = orbit_height(g2, flow, s.x, s.z, orbit_broad(g2, flow), f);
        relief = ((h - h1) * 1.5 + (h - h2) * .55) * (.55 + .45 * min(reach, 2.));
        shade = smoothstep(.05, .8, max(h1, .9 * h2)) * min(reach, 1.6) * .30 * smoothstep(.0, .12, solar);
    }
    // The high ice cloud: long pale veils over the storms and along the strong winds.
    float veil = 0.;
    if (s.w > .02) {
        veil = s.w * smoothstep(-.16, .30, band + .4 * broad + .22 * thread) * .50;
    }
    // Thin at its edge, where the sea shows through, closed only where it stands thick.
    float x = max(h, 0.);
    float a = (1. - exp(-(1.1 * x + 5.2 * x * x))) * .97;
    float lit = smoothstep(-.05, .05, solar);
    // The light: a thick bank throws back more of it than a thin sheet; its towers catch the sun and shade their own far side.
    float bright = clamp((.52 + .34 * smoothstep(.1, 1.5, h)) * (1. + clamp(relief, -.62, .45)) * (1. + arms * (.75 * band + .16 * thread)), .16, 1.0);
    vec3 col = (sun_l * (.045 + .092 * max(solar, 0.)) * lit * bright + amb * (.30 + .22 * bright)) * kOrbitWhite;
    vec3 ice = (sun_l * (.036 + .055 * max(solar, 0.)) * lit + amb * .36) * kOrbitWhite;
    vec4 c = vec4(col * a, a);
    return vec4(mix(c.rgb, ice, veil * (1. - .6 * a)), 1. - (1. - a) * (1. - veil));
}
