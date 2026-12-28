// ---- The planet, seen from high up -----------------------------------
// Below about a kilometre nothing here is used (the sky is exactly what it
// was). Above it, a view ray that leaves the local landscape and meets the
// planet's sphere is shaded as the planet's surface: land, sea, snow and
// cloudless day / night, under the same physical atmosphere (the sky-view
// LUT already holds the light scattered in on the way down; the
// transmittance LUT gives how much of the surface comes through).
// This is the far field only - the landscape you walk on is still the
// 2 km tile; see docs/ARCHITECTURE.md "Leaving the planet".
// (the climate's own hash of whole numbers: the regions seen from here are the ones the ground is made by)
#include "climate.glsl"
float pl_hash(vec3 c) { return cl_hash(ivec3(c)); }
#include "planet_detail.glsl"
#include "snow_line.glsl"
#define PR_MAP(uv, lod) textureLod(u_relief, uv, lod)
#include "planet_relief.glsl"

// Value and analytic gradient from the same eight corners. Derivatives
// follow the planet instead of the camera or the current map chart.
vec4 pl_noise_gradient(vec3 p) {
    vec3 i = floor(p), f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);
    vec4 a = vec4(pl_hash(i), pl_hash(i + vec3(1,0,0)), pl_hash(i + vec3(0,1,0)), pl_hash(i + vec3(1,1,0)));
    vec4 b = vec4(pl_hash(i + vec3(0,0,1)), pl_hash(i + vec3(1,0,1)), pl_hash(i + vec3(0,1,1)), pl_hash(i + 1.0));
    vec4 c = mix(a,b,u.z);
    vec2 y = mix(c.xz,c.yw,u.x);
    vec4 dz = b - a;
    vec2 z = mix(dz.xz,dz.yw,u.x);
    vec3 g = vec3(mix(c.y-c.x,c.w-c.z,u.y), y.y-y.x, mix(z.x,z.y,u.y));
    return vec4(mix(y.x,y.y,u.y), g * (6.0*f*(1.0-f)));
}
float pl_noise(vec3 p) { return pl_noise_gradient(p).x; }

// Sample in planet kilometres. Each disappearing octave tends to its
// mean colour and a flat normal, so the land stays the same brightness.
vec4 pl_bands(vec3 p, float footprint, int octaves) {
    vec4 h = vec4(.5,0,0,0);
    float amplitude = .54, slope = .55;
    for (int i = 0; i < octaves; ++i) {
        float w = planet_resolve(footprint,1.0);
        if (w <= 0.) break;
        vec4 n = pl_noise_gradient(p);
        h.x += (n.x - .5) * (amplitude * w);
        h.yzw += n.yzw * (slope * w);
        p = p * 2.03 + 11.7;
        footprint *= 2.03;
        amplitude *= .5;
        slope *= .86;
    }
    return h;
}
// The value alone, every octave turned: for what is cut to patches (octaves on one lattice made squares of them).
float pl_patches(vec3 p, float footprint, int octaves) {
    const mat3 turn = mat3(.36,.48,-.80, -.80,.60,.0, .48,.64,.60);
    float h = .5, amplitude = .54;
    for (int i = 0; i < octaves; ++i) {
        float w = planet_resolve(footprint,1.0);
        if (w <= 0.) break;
        h += (pl_noise(p) - .5) * (amplitude * w);
        p = turn * p * 2.03 + 11.7;
        footprint *= 2.03;
        amplitude *= .5;
    }
    return h;
}
// The landscape's own height formula (terrain_rm_heightfield.glsl terrainM,
// without the castle plateau and the editor's sculpting), with as many
// octaves as the view from up here resolves. This is what makes the ground
// seen from an aircraft the same country as the one walked on: the same
// mountains, the same lakes.
float pl_h21(vec2 p) {
    precise vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    precise vec3 q3 = p3.yzx + 19.19;
    precise float d3 = p3.x * q3.x + p3.y * q3.y + p3.z * q3.z;
    p3 += d3;
    precise float h3 = (p3.x + p3.y) * p3.z;
    return h3 - floor(h3);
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
float g_pl_land = 0.0;          // land / sea at the pixel: worked out once, not for each of the three heights of its normal
#define WM_LAND_THERE g_pl_land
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
// The long range and Mount Bruna, which the world formula does not have (engine/home_mountains.h). `m`: home coordinates (km).
// -> height (m), summer snow 0..1, slope to the east and to the south
vec4 home_mountains(vec2 m, float foot) {
    vec2 uv = vec2(m.y + 65.536, m.x + 23.552) / vec2(131.072, 24.576);
    if (any(lessThan(uv,vec2(.002))) || any(greaterThan(uv,vec2(.998)))) return vec4(0.);
    vec4 p = textureLod(u_mountains, uv, max(log2(foot/64.),0.));
    return vec4(p.x*1300., p.y, (p.wz-.5)*4.);
}
vec4 atmo_aerial(vec2 uv, float d_km);
// Local lighting includes weather and a substitute light after sunset.
// In orbit, every visible point has its own sunrise and sunset.
float planet_orbit(float alt_km) { return smoothstep(18.,80.,alt_km); }
vec3 planet_illum() { return u_exposure.daylight.rgb * u_exposure.daylight.w; }

float pl_glint(vec3 dir, vec3 sun, vec3 N) {
    vec3 h = sun - dir;
    float spec = max(dot(N,h) * inversesqrt(max(1e-8,dot(h,h))),0.);
    return .024*pow(spec,88.) + .085*pow(spec,560.);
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
    float md = length(m);
    float foot = planet_footprint(t*1000., u_exposure.misc.y, dot(N,-dir));
    vec2 detail = vec2(planet_resolve(foot,38000.),planet_resolve(foot,1750.));
    float wm_v = wm_continent_globe(m, Nf, detail);             // > 0 land, < 0 sea
    float pixel_km = foot * .001;
    float shore = .012 + .027 * smoothstep(.5,12.,pixel_km);
    float land = smoothstep(-shore,shore,wm_v);
    land = mix(1.0, land, smoothstep(1.45, 1.9, md));
    float octf = clamp(log2(333.0 / max(2.0 * foot, 1e-3)) + 1.0, 0.0, 6.0);
    float w_mid = smoothstep(0.3, 2.0, octf);

    // Climate, highland relief and local cover each have their own scale.
    // Once individual peaks are smaller than a pixel, keep their regional
    // colour and ridges instead of lighting a single summit per pixel.
    float lat = abs(Nf.z);
    float climate = pl_bands(Pf / 850. + 5.2, pixel_km / 850., 5).x;
    float zone = clamp(.5 + 1.5*(pl_noise(Pf/2600. + 6.7) - .5), 0., 1.);
    vec4 relief = pl_bands(Pf / 105. + 3., pixel_km / 105., 5);
    float field = pl_patches(Pf / 5.6 + 9., pixel_km / 5.6, 6);
    if (foot < 150.) field += .6*(pl_patches(Pf / .47 + 1.7, pixel_km / .47, 3) - .5);
    // (home: meadow and wood by halves all over, as it is walked and flown over; the regions begin beyond it)
    float home = 1. - smoothstep(40.,260.,md);
    zone = mix(zone, .49, 1. - smoothstep(200.,1100.,md));
    vec2 region = mix(vec2(climate,relief.x), vec2(.52,.53), .8*home);
    const mat3 turn = mat3(.8,0.,.6, 0.,1.,0., -.6,0.,.8);
    vec4 folds = pl_bands((turn * Pf) / 17. + 13.2, pixel_km / 17., 4);
    float highland = smoothstep(.39,.75,relief.x*.67 + climate*.33);
    // The land: valleys, ranges and what grows on them (planet_relief.glsl). Not its rivers near home, where the walked
    // country has its own.
    PrGround ground = pr_ground(Pf, Nf, 9.*pl_noise(Pf/620. + 4.4) + 2.5*pl_noise(Pf/240. + 8.1), highland, pixel_km);
    float own = smoothstep(60.,140.,md);
    ground.river *= own; ground.vale *= .1 + .9*own;
    ground.height = mix(ground.height, .40, .85*home);                // (nor its valleys: a green one lay across the woods and was gone on the way down)
    // (the ground's rule for the dry country, climate.glsl cl_here: its tongues and its patches of sand, as far as they are seen)
    float tongue = pl_bands(Pf / 7.3 + 23.1, pixel_km / 7.3, 4).x;
    float dry = clamp(cl_dry(vec3(zone, region), lat, wm_v) + .16 * (tongue - .5), 0., 1.);
    dry = min(dry, mix(.50, 1., smoothstep(150., 450., md)));
    vec3 kinds = vec3(0.);
    if (dry > .66) kinds = cl_kinds(dry, cl_sand(pl_bands(Pf / 390. + 17.3, pixel_km / 390., 3).x, region.y, pl_bands(Pf / 17. + 31.7, pixel_km / 17., 3).x), wm_v);
    vec3 col = pr_colour(ground, dry, kinds, region.x, region.y, field, lat, u_exposure.planet.w);
    vec3 forest = col;
    // Deeper water absorbs red first. Keep broad changes in water colour
    // at orbital distances and let the existing coastline define the shelf.
    float shelf = smoothstep(-.097,-.003,wm_v + .038*(relief.x-.5));
    float shoal = smoothstep(-.033,.002,wm_v + .006*(field-.5) + .018*(folds.x-.5) + .016*(relief.x-.5));
    vec3 deep = mix(vec3(.005,.018,.046),vec3(.009,.046,.090),smoothstep(.19,.81,climate + .33*(relief.x-.5)));
    // (turquoise is for warm seas over sand: here and there, and hardly where it is cold)
    float reef = smoothstep(.38,.66,.55*zone + .45*relief.x) * (1.-smoothstep(.45,.70,lat));
    vec3 sea = mix(deep, vec3(.009,.062,.098), shelf*.70);
    sea = mix(sea, mix(vec3(.016,.082,.090),vec3(.040,.190,.178),reef), shoal*mix(.55,.80,reef));
    sea = mix(sea,vec3(.66,.77,.84), smoothstep(.85, .96, lat + .12*(climate-.5) + .06*(relief.x-.5)));
    // (the terrain's own normal joins it as its height samples become visible)
    vec3 nl = normalize(N - (ground.slope * gF) * (.95 * land * (1.-.55*w_mid)));
    vec3 tXc = vec3(1.0, 0.0, 0.0), tZc = vec3(0.0, 0.0, 1.0);    // the map's east and south at the point, in the view's frame
    if (w_mid > 0.0) {
        vec2 wp = m * 1000.0;
        float e = max(foot, 3.0);
        vec3 tXp = abs(Nf.x) < 0.95 ? normalize(vec3(1.0, 0.0, 0.0) - Nf * Nf.x) : normalize(vec3(0.0, 0.0, 1.0) - Nf * Nf.z);
        vec3 tZp = cross(tXp, Nf);
        tXc = tXp * gF; tZc = tZp * gF;
        vec3 Dp = gF * ((P - vec3(0.0, Rg, 0.0)) * 1000.0);
        g_pl_land = wm_v;
        float h0 = pl_terrain(wp, Nf, Dp, octf);
        float hx = pl_terrain(wp + vec2(e, 0.0), Nf, Dp + tXp * e, octf), hz = pl_terrain(wp + vec2(0.0, e), Nf, Dp + tZp * e, octf);
        vec3 tn = normalize(vec3(h0 - hx, e, h0 - hz));
        float wl = u_exposure.planet.z, gsnow = u_exposure.planet.w;
        float patchn = .5, fine = .5;
        if (foot < 130.) patchn += (pl_noise(vec3(wp*.005,1.3))-.5) * planet_resolve(foot,200.);
        if (foot < 16.25) fine += (pl_noise(vec3(wp*.04,4.1))-.5) * planet_resolve(foot,25.);
        // The landscape's own height layers: sand, grass (wooded), dirt, rock, snow.
        vec4 ha = u_exposure.hl0, hb = u_exposure.hl1;
        float hn = h0 + (fine - 0.5) * 5.0;                                                 // ragged borders
        vec3 g = mix(vec3(0.030, 0.055, 0.026), vec3(0.070, 0.092, 0.040), patchn) * (0.75 + 0.5 * fine);
        g = mix(g, forest, .27 + .50*smoothstep(12.,145.,foot));
        vec3 rockc = vec3(0.17, 0.16, 0.145) * (0.8 + 0.4 * fine);
        vec3 mc = mix(vec3(0.30, 0.26, 0.18), g, smoothstep(ha.x, ha.y, hn));
        mc = mix(mc, mix(g, vec3(0.16, 0.125, 0.085), 0.30), smoothstep(ha.z, ha.w, hn));    // (the dirt band is wooded too)
        mc = mix(mc, rockc, max(smoothstep(hb.x, hb.y, hn), smoothstep(0.16, 0.40, 1.0 - tn.y)));
        // The summer line and slope mask are shared with the walkable
        // ground. Each noise band tends to .5 when no longer resolved.
        float summit = snow_summer(h0, fine * patchn, tn.z) * smoothstep(.3,.7,tn.y);
        mc = mix(mc, vec3(0.80, 0.83, 0.88), summit);
        mc = mix(mc, forest, smoothstep(.26, .50, dry));                                    // dry country has its own colours
        mc = mix(vec3(0.30, 0.26, 0.18), mc, smoothstep(wl + 0.4, wl + 2.5, h0));          // the sand at the water's edge
        mc = mix(mc, vec3(0.80, 0.83, 0.88), gsnow * smoothstep(0.55, 0.85, tn.y));         // snow lying on it
        float wet = (1.0 - smoothstep(wl - 0.3, wl + 0.3, h0)) * (1.0 - kinds.z);           // (no lakes in a desert: cl_ground)
        vec3 lake = mix(vec3(0.012, 0.045, 0.060), vec3(0.62, 0.70, 0.76), smoothstep(0.5, 0.9, gsnow));   // frozen in winter
        mc = mix(mc, lake, wet);
        // Inland water follows the seasonal lake colour. In the ocean the
        // actual depth of the seabed separates shallows from deep water.
        float inland = smoothstep(-.001,.007,wm_v);        // (a lake by the coast is a lake: turquoise from 40 km up, it turned dark on the way down)
        float bank = smoothstep(wl-16.,wl-.2,h0);
        vec3 coast = mix(sea,vec3(.039,.178,.152),bank*.68);
        // (from high up the regions, not the ground's own layers: hills of 300 m, sand, grass and rock by height, were one net
        //  from coast to coast)
        col = mix(col, mc, w_mid * (1. - .78*smoothstep(22.,95.,foot)));
        sea = mix(sea, mix(coast, lake, inland), w_mid);
        land = mix(land, 1.0 - wet * (1.0 - smoothstep(0.5, 0.9, gsnow)), w_mid);
        nl = normalize(nl + (tXc * tn.x + tZc * tn.z) * (w_mid * (1.0 - wet)));
    }
    // Home's mountains: woods to 450 m, turf and rock over them, snow on the summits.
    vec4 mount = home_mountains(m, foot);
    if (mount.x > 1.) {
        float steep = length(mount.zw), up = smoothstep(20.,340.,mount.x);
        vec3 side = mix(vec3(.034,.062,.028), vec3(.078,.090,.046), smoothstep(300.,470.,mount.x + 160.*(field-.5)));
        side = mix(side, vec3(.086,.088,.084), smoothstep(330.,600.,mount.x + 260.*(steep-.35) + 120.*(field-.5)));
        if (distance(m,vec2(-3.065,2.984)) < 3.8) { side = vec3(.074,.078,.072); up = smoothstep(20.,110.,mount.x); }      // Mount Bruna: bare lava rock
        side = mix(side, vec3(.80,.83,.88), max(mount.y, .9*u_exposure.planet.w));
        col = mix(col, side, up);
        nl = normalize(nl - (vec3(mount.z,0.,mount.w) * gF) * mix(1.1,2.2,smoothstep(100.,900.,foot)));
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
        site_glow = max(site_glow, exp(-dot(m, m) / (lamp_km * lamp_km)) * ((lfx.far_cards.x | lfx.far_cards.y) == 0u ? 1. : .3));       // home: the castle and its road (the city has lights of its own: far_sectors_land)
    }
    // The places far away, the register's and the planet's own villages: their roofs on the land, their lights at night.
    vec2 far_places = far_sectors_land(Nf, foot, u_exposure.planet.w, col);
    nl = normalize(mix(nl, N, far_places.y));
    // The cloud pass composites the same moving volume over terrain and
    // this surface. Keep the land, glints and lamps underneath it.
    float orbit = planet_orbit(alt);
    vec3 solar = u_exposure.solar.xyz;
    float elevation = dot(N,solar);
    float fill = .75 * (.5 + .5 * dot(nl,N));
    float water = (1.-land) * (.60+.8*field);
    // The clouds' shadows, as on the land near by (scene_ubo.glsl cloud_shadow). From high up, and beyond 64 km, the cloud
    // pass lays them under the clouds itself.
    float open_ = 1.;
    float dark = lfx.cloud_shade.z * (1. - smoothstep(150.,400.,alt));
    if (dark > .001) {
        const float kNear = 16384.;
        vec2 dc = abs(P.xz) * (1000. / kNear), g = lfx.cloud_shade.xy + P.xz * 1000.;
        float edge = max(dc.x,dc.y), wide = smoothstep(.39,.49,edge), out_ = smoothstep(.39,.49,edge/8.);
        if (out_ < 1.) open_ = 1. - dark * (1.-out_) * (1. - clamp(mix(textureLod(u_cloud_shade,fract(g/kNear),0.).r, textureLod(u_cloud_shade,fract(g/(kNear*8.)),0.).g, wide),0.,1.));
    }
    vec3 lit = vec3(0.);
    if (orbit < 1.) {
        // Match the nearby raymarched landscape during the handover.
        float ndl = dot(N,sun);
        vec3 ts = textureLod(u_atmo_trans,trans_uv(Rg+.02,max(ndl,-.15)),0.).rgb;
        vec3 local = textureLod(u_atmo_trans,trans_uv(Rg+.02,max(sun.y,-.15)),0.).rgb;
        vec3 relative = clamp(ts / max(local,vec3(2e-3)),0.,1.6);
        float day = min(smoothstep(-.15,.10,ndl) / max(smoothstep(-.15,.10,sun.y),.06),1.);
        lit = col * (u_exposure.sun_land.rgb * relative * (open_ * max(dot(nl,sun),0.)) +
                     pc.sky_color.rgb * (fill*day)) * .74;
        lit += open_ * water * ts * pl_glint(dir,sun,N) * smoothstep(-.02,.08,ndl) * atmo_sun_illum();
    }
    if (orbit > 0.) {
        // Attenuate once at the surface. Clip the light at the tangent
        // even on steep slopes and on a reflective ocean.
        vec3 ts = textureLod(u_atmo_trans,trans_uv(Rg+.02,max(elevation,0.)),0.).rgb;
        ts *= smoothstep(-.005,.014,elevation);
        float sky = smoothstep(-.105,.22,elevation);
        vec3 ambient = u_exposure.skylight.rgb * mix(vec3(.050,.105,.205),vec3(1.),sky);
        vec3 radiance = col * (u_exposure.daylight.rgb * ts * (1.16*open_*max(dot(nl,solar),0.)) +
                               ambient * fill) * .74;
        radiance += open_ * water * ts * pl_glint(dir,solar,N) * smoothstep(0.,.08,elevation) * planet_illum();
        lit = mix(lit,radiance,orbit);
    }
    lit += vec3(1.,.62,.28) * ((site_glow * .9 + min(far_places.x,1.5) * .7) * (1.-smoothstep(-.12,.02,elevation)));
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
    // (under a cloud deck: the old slow growth, and the haze toward grey - ground_haze.glsl, keep in step; compose has
    //  not the scene's overcast, so it goes by the cloud cover: 0.30 is the clear weather's most, 0.97 a closed deck)
    float ovc = pc.atmo.x > 1.5 ? smoothstep(0.30, 0.95, (pc.atmo.x - 2.0) / 0.4) : 0.0;
    hazed = mix(hazed, vec3(dot(hazed, vec3(0.2126, 0.7152, 0.0722))) * vec3(0.92, 0.96, 1.04), 0.85 * ovc);
    vec3 ext = exp(-((tm > 1500.0) ? 1500.0 + (tm - 1500.0) * mix(0.3, 0.004, ovc) : tm) * vec3(0.00019, 0.000213, 0.000247));      // (ground_haze.glsl kGroundHazeClear: keep in step; clear weather - compose has not the weather's haze_k)
    ext = mix(ext, vec3(1.0), smoothstep(20.0, 80.0, alt));          // from space: the veil in atmo_sky is the air
    vec3 seen = mix(lit * T * ap.a + ap.rgb * atmo_sun_illum(), lit * T, orbit);
    return vec4(seen * ext + hazed * (1.0 - ext), k);
}
