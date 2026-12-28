// CLIMATE AND DESERT (2026-12-27): how dry the country is at a place of the planet, and what a desert's ground is shaped like.
// ONE TEXT for the shaders and the game (no swizzles, `f` on the numbers, whole-number hashes): the land from space
// (planet_relief.glsl), the drawn ground (terrain_rm_noise_road.glsl) and the ground that is walked and driven on
// (src/engine/climate.cpp) read the same functions, so a desert seen from orbit is a desert to land in, dune for dune.
//   cl_fields   the slow patterns: regions of 2600, 850 and 105 km. Home and 200 km round it are held in the middle.
//   cl_dry      0 rain forest .. 1 desert, from them, the latitude and the distance from the sea
//   cl_sand     what kind of desert: 0 rock and gravel .. 1 sand seas
//   cl_ground   the height of the ground there: mesas in the rock, dunes on the sand
// Docs: docs/systems/terrain.md, "Deserts".
#ifndef CLIMATE_GLSL
#define CLIMATE_GLSL
#ifdef __cplusplus
#define CL_FN inline
#else
#define CL_FN
#endif

CL_FN float cl_hash(ivec3 c) {      // (world_map.glsl wm_hash3)
    uint h = (uint(c.x) * 0x8da6b343u) ^ (uint(c.y) * 0xd8163841u) ^ (uint(c.z) * 0xcb1ab31fu);
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return float(h & 0xFFFFFFu) * (1.f / 16777216.f);
}
// The four corners of a cell on one floor of the lattice, in one go: x (x0, y0), y (x1, y0), z (x0, y1), w (x1, y1) - cl_hash of each.
CL_FN vec4 cl_hash4(int x0, int x1, int y0, int y1, int z) {
    uint a = uint(x0) * 0x8da6b343u, b = uint(x1) * 0x8da6b343u, c = (uint(y0) * 0xd8163841u) ^ (uint(z) * 0xcb1ab31fu), d = (uint(y1) * 0xd8163841u) ^ (uint(z) * 0xcb1ab31fu);
    uvec4 h = uvec4(a ^ c, b ^ c, a ^ d, b ^ d);
    h ^= h >> 13u; h *= 0x5bd1e995u; h ^= h >> 15u;
    return vec4(h & 0xFFFFFFu) * (1.f / 16777216.f);
}
CL_FN float cl_noise(vec3 p) {
    vec3 fl = floor(p), f = p - fl, u = f * f * (3.f - 2.f * f);
    ivec3 i = ivec3(fl);
    vec4 a = cl_hash4(i.x, i.x + 1, i.y, i.y + 1, i.z), b = cl_hash4(i.x, i.x + 1, i.y, i.y + 1, i.z + 1);
    return mix(mix(mix(a.x, a.y, u.x), mix(a.z, a.w, u.x), u.y), mix(mix(b.x, b.y, u.x), mix(b.z, b.w, u.x), u.y), u.z);
}
CL_FN float cl_bands(vec3 p, int octaves) {      // (compose_planet.glsl pl_bands with every octave resolved)
    float h = .5f, amplitude = .54f;
    for (int i = 0; i < octaves; ++i) { h += (cl_noise(p) - .5f) * amplitude; p = p * 2.03f + 11.7f; amplitude *= .5f; }
    return h;
}
// `k`: the place in km (planet frame). -> zone, climate, relief, about .5 each. `home_km`: how far home is.
CL_FN vec3 cl_home(vec3 f, float home_km) {
    float home = .8f * (1.f - smoothstep(40.f, 260.f, home_km));
    return vec3(mix(f.x, .49f, 1.f - smoothstep(200.f, 1100.f, home_km)), mix(f.y, .52f, home), mix(f.z, .53f, home));
}
CL_FN vec3 cl_fields(vec3 k, float home_km) {
    float zone = clamp(.5f + 1.5f * (cl_noise(k / 2600.f + 6.7f) - .5f), 0.f, 1.f);
    return cl_home(vec3(zone, cl_bands(k / 850.f + 5.2f, 5), cl_bands(k / 105.f + 3.f, 5)), home_km);
}
// Belts by the latitude as on a turning planet with weather: wet at the equator (home), dry at 17 - 30 degrees, green again,
// cold woods, ice; bent and broken by the fields. `sea`: how far inland (world_map's continent value).
CL_FN float cl_dry(vec3 f, float lat, float sea) {
    float d = (lat - .40f) / .15f, belt = exp(-d * d);
    float dry = .24f + .50f * belt + 1.15f * (f.x - .5f) + .62f * (f.y - .5f) + .16f * (f.z - .5f);
    return clamp(dry + .16f * smoothstep(.05f, .30f, sea) - .10f * (1.f - smoothstep(.0f, .08f, sea)) - .55f * smoothstep(.55f, .72f, lat), 0.f, 1.f);
}
// Sand gathers in the wide basins, the rock stands bare between them: whole seas and tablelands, 200 - 400 km across, with
// smaller ones along their edges. `wide`, `patches`: cl_bands at 390 and 17 km (cl_sand_at).
CL_FN float cl_sand(float wide, float relief, float patches) { return clamp(.5f + 2.6f * (wide - .5f) + 1.1f * (relief - .5f) + .8f * (patches - .5f), 0.f, 1.f); }
CL_FN float cl_sand_at(vec3 k, float relief) { return cl_sand(cl_bands(k / 390.f + 17.3f, 3), relief, cl_bands(k / 17.f + 31.7f, 3)); }
// How far the ground is desert: x a sea of sand, y rock country, z bare ground of any kind.
CL_FN vec3 cl_kinds(float dry, float sand, float sea) {
    float d = smoothstep(.68f, .82f, dry) * smoothstep(.010f, .045f, sea);
    return vec3(d * smoothstep(.50f, .64f, sand), d * (1.f - smoothstep(.36f, .52f, sand)), d);
}

// What the ground of a place is told: x how dry, y how much of a sand desert. `lat` 0..1. Nothing within 150 km of home.
CL_FN vec2 cl_here(vec3 k, float lat, float home_km, float sea) {
    float out_ = smoothstep(150.f, 450.f, home_km);
    if (out_ <= 0.f || sea <= 0.f) return vec2(0.f);
    vec3 f = cl_fields(k, home_km);
    // (the border between two kinds of country runs in tongues and islands, down to a few hundred metres)
    float dry = clamp(cl_dry(f, lat, sea) + .16f * (cl_bands(k / 7.3f + 23.1f, 4) - .5f), 0.f, 1.f) * out_;
    return vec2(dry, dry > .60f ? cl_sand_at(k, f.z) : 0.f);
}

// ---- The dunes ----
// Laid out on a map that keeps angles (metres east along the dry belt, metres north: engine/climate.cpp dune_map), a square of
// kDuneTile that repeats - its size, the lie of the megadunes and the sand's own edge do not, so no two squares look alike.
const float kDuneTile = 25600.f;
CL_FN int cl_wrap(int i, int n) { return (i + 64 * n) % n; }      // (whole numbers: a division rounded down by one ulp left a cut in the dunes)
// n cells a square -> x the value, yz its slope along the map (a metre)
CL_FN vec3 cl_noise2d(vec2 q, int n, int seed) {
    float k = float(n) / kDuneTile;
    vec2 p = q * k, fl = floor(p), f = p - fl, u = f * f * f * (f * (f * 6.f - 15.f) + 10.f), du = f * f * (1.f - f) * (1.f - f) * (30.f * k);      // (the slope is smooth too: no creases along the cells)
    int x0 = cl_wrap(int(fl.x), n), y0 = cl_wrap(int(fl.y), n), x1 = x0 + 1 == n ? 0 : x0 + 1, y1 = y0 + 1 == n ? 0 : y0 + 1;
    vec4 h = cl_hash4(x0, x1, y0, y1, seed);
    float a = h.x, b = h.y, c = h.z, d = h.w;
    float lo = mix(a, b, u.x), hi = mix(c, d, u.x);
    return vec3(mix(lo, hi, u.y), du.x * mix(b - a, d - c, u.y), du.y * (hi - lo));
}
CL_FN float cl_noise2(vec2 q, int n, int seed) { return cl_noise2d(q, n, seed).x; }
CL_FN float cl_smin(float a, float b, float k) { float h = max(k - abs(a - b), 0.f) / k; return min(a, b) - h * h * k * .25f; }
// `mx`, `my`: waves a square along the map; the phase and its slope.
CL_FN vec3 cl_phase(vec2 q, float mx, float my) { return vec3((mx * q.x + my * q.y) / kDuneTile, mx / kDuneTile, my / kDuneTile); }
// One train of dunes across the wind. `phase`: in waves, with its slope (how close the crests stand here: the slip face has the
// slope `fall` whichever way the dune bends); `high`: the crest's height there (m); `share` of the full height (a low stretch
// of a crest runs ahead of the rest: the horns of a barchan). -> x the height, y 1 on the slip face.
CL_FN vec2 cl_train(vec3 phase, float high, float share, float fall, float round_) {
    float s = phase.x - floor(phase.x), c = mix(.90f, .70f, share), x = min(s / c, 1.f);
    float len = 1.f / max(length(vec2(phase.y, phase.z)), 1e-5f);
    float up = high * x * x * (3.f - 2.f * x) * (1.f + .10f * (x - 1.f));
    // (a dune under a man's height has no slip face yet: its lee is a gentle fall. As steep as the big ones, the low ones were hard
    //  dark lines hundreds of metres long)
    float grown = smoothstep(.7f, 3.2f, high);
    fall *= mix(.36f, 1.f, grown); round_ += .22f * (1.f - grown) * min(high, 1.f);
    float lee = high - (s - c) * len * fall;
    return vec2(max(cl_smin(up, lee, round_), 0.f), smoothstep(c - 14.f / len, c, s) * smoothstep(-.5f, .5f, lee));
}
// The sand's height over the ground it lies on (m); `sea`: 0..1 how much of a sea of sand it is.
CL_FN float cl_dunes(vec2 q, float sea) {
    if (sea <= 0.f) return 0.f;
    float full = smoothstep(.25f, 1.f, sea), thin = mix(.62f, .16f, smoothstep(.0f, .8f, sea));
    // megadunes, 900 m from crest to crest, in two trains a little across each other: where their crests meet they join
    vec3 bend = cl_noise2d(q, 9, 11), turn_ = cl_noise2d(q, 23, 12), kink = cl_noise2d(q, 53, 21);
    float s1 = smoothstep(.28f, .66f, cl_noise2(q, 17, 13)), s2 = smoothstep(.40f, .78f, cl_noise2(q, 15, 22));
    vec2 b1 = cl_train(cl_phase(q, 27.f, 9.f) + 2.1f * bend + .62f * turn_ + .10f * kink, 38.f * full * mix(.12f, 1.f, s1), s1, .60f, 1.6f);
    vec2 b2 = cl_train(cl_phase(q, 25.f, -7.f) + 1.6f * bend - .70f * turn_ + .12f * kink, 33.f * full * s2, s2, .60f, 1.6f);
    float big = max(b1.x, b2.x), back = clamp(big / 26.f, 0.f, 1.f);
    // (their slip faces are clean: the sand comes over the crest and slides to its own slope)
    float clean = 1.f - mix(b1.y, b2.y, smoothstep(-2.f, 2.f, b2.x - b1.x)) * smoothstep(1.f, 5.f, big);
    // dunes, 150 m apart, riding on their backs and standing alone on the floor between them where the sand is thin
    vec3 w2 = cl_noise2d(q, 41, 14), w3 = cl_noise2d(q, 97, 15);
    float part = smoothstep(thin, thin + .36f, cl_noise2(q, 67, 16));
    float mid = 9.5f * mix(.50f, 1.f, back) * smoothstep(.0f, .45f, sea);
    // (a crest rises and sinks every hundred metres or two, and its low stretches run ahead: a row of crescents, not a ruled line)
    float arc = smoothstep(.30f, .66f, cl_noise2(q, 191, 24)), arc2 = smoothstep(.30f, .66f, cl_noise2(q, 173, 25));
    vec2 a = cl_train(cl_phase(q, 161.f, 57.f) + 1.25f * w2 + .50f * w3 + .8f * bend, mid * part * mix(.16f, 1.f, arc), part * mix(.35f, 1.f, arc), .60f, .55f);
    // others where those leave off, the wind a little round
    float some2 = smoothstep(.50f, .80f, cl_noise2(q, 59, 17)) * (1.f - smoothstep(.35f, .80f, part));
    vec2 b = cl_train(cl_phase(q, 139.f, -13.f) + 1.1f * cl_noise2d(q, 47, 18) + .45f * w3, .80f * mid * some2 * mix(.16f, 1.f, arc2), some2 * mix(.35f, 1.f, arc2), .60f, .55f);
    float dune = max(a.x, b.x) * clean;
    clean *= 1.f - mix(a.y, b.y, smoothstep(-.4f, .4f, b.x - a.x)) * smoothstep(.2f, 1.f, dune);
    // and the small ones of a few metres on the windward slopes
    float s3 = smoothstep(.38f, .72f, cl_noise2(q, 173, 20));
    float small = cl_train(cl_phase(q, 742.f, 214.f) + 2.1f * w3 + .7f * cl_noise2d(q, 311, 19), .62f * s3, s3, .55f, .12f).x * clean;
    return big + dune + small * smoothstep(.05f, .5f, sea) * (.35f + .65f * smoothstep(.4f, 3.f, big + dune));
}
// How far sand covers the ground: all of a sea of sand; at its edge the dunes alone, on gravel.
CL_FN float cl_cover(float dune, float sea) { return max(smoothstep(.10f, .75f, dune), smoothstep(.55f, .92f, sea)); }

// ---- The rock ----
// Level beds: what the weather left are flat tops, cliffs and the slopes of rubble under them. `bed`: a bed's thickness (m).
CL_FN float cl_beds(float h, float bed) {
    float t = h / bed, i = floor(t), f = t - i;
    float top = .10f * smoothstep(.0f, .50f, f), cliff = .66f * smoothstep(.52f, .70f, f), foot = .24f * smoothstep(.66f, 1.f, f);
    return bed * (i + top + cliff + foot);
}
// Dry river beds: long winding lines, 1 on the floor .. 0 beside them. Water runs there once in years: what is green is there.
CL_FN float cl_wadi(vec2 q) {
    float n = .62f * cl_noise2(q, 7, 41) + .28f * cl_noise2(q, 19, 42) + .10f * cl_noise2(q, 61, 43);
    return 1.f - smoothstep(.0045f, .020f, abs(n - .5f));
}
// THE GROUND'S HEIGHT in dry country, from the height `h` the landscape has there (world_map.glsl wm_height_core); `kinds`:
// cl_kinds; `wl`: the water's level.
CL_FN float cl_ground(float h, vec3 kinds, vec2 q, float wl) {
    if (kinds.z <= 0.f) return h;
    float foot = wl + 6.f, over = h - foot;
    over = mix(over, .5f * (over + sqrt(over * over + 16.f)), kinds.z);      // (hollows stay dry: no lakes at the sea's level)
    float wadi = kinds.x < 1.f ? cl_wadi(q) * (1.f - kinds.x) : 0.f, high = over;
    if (kinds.y > 0.f) {
        // tablelands: broad, cut by the dry valleys, their beds standing out as steps
        float n = .56f * cl_noise2(q, 13, 35) + .30f * cl_noise2(q, 31, 36) + .14f * cl_noise2(q, 79, 37);
        float bed = mix(17.f, 27.f, cl_noise2(q, 13, 31)), worn = smoothstep(.20f, .55f, cl_noise2(q, 23, 32));
        float land = (.55f * over + 84.f * smoothstep(.36f, .66f, n)) * (1.f - .93f * wadi);
        high = mix(over, mix(land, cl_beds(land + 5.f * (cl_noise2(q, 61, 34) - .5f), bed), worn), kinds.y);
    }
    high = mix(high, .42f * over, kinds.x) * (1.f - .80f * wadi * (1.f - kinds.y));
    return foot + high + cl_dunes(q, kinds.x);
}
// The landscape's octaves on sand: the wind has none of the small ones.
CL_FN float cl_octaves(float octaves, float sea) { return sea <= 0.f ? octaves : min(octaves, mix(12.f, 4.f, smoothstep(.0f, .5f, sea))); }
#undef CL_FN
#endif
