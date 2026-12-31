// shore_wet.glsl - materials at the water, after the reference game's deferred wetness pass (its
// formulas; the code is ours; vk_engine/water_wet.cpp fills the switches, scene.water_wet):
// the wet band above a waterline, wet albedo and roughness, growth under water, the bed's tint by
// depth. ONE set of functions for the ground (terrain_raymarch.frag), the meshes (cube.frag) and
// the scattered stones (scatter.frag). Needs scene_ubo.glsl (tile_noise2). With SW_TERRAIN
// defined (the terrain shader, after water_solver.glsl) also the ground's own waterline:
// sw_terrain_band (the solver's surface, the stream, the sea's swash).

const vec3 kSwLum = vec3(0.2126, 0.7152, 0.0722);
float g_sw_mat_h = 0.3;      // (the terrain: its material's height 0..1 at the pixel, for the puddles in the hollows)

// The band: 1 at and under the waterline wl, falling linearly to 0 at wl + W; its top is ragged
// by a 100 m noise (where it is near 1 the full band shows, where it is small the band shrinks to
// nothing; the edge itself is sharp): w' = saturate((sqrt(w) - 1 + n) 1.25 / n).
float sw_band(float y, float wl, float W, vec2 xz) {
    float w = 1.0 - clamp((y - wl) / max(W, 1e-3), 0.0, 1.0);
    if (w <= 0.0) return 0.0;
    if (w >= 1.0) return 1.0;
    float n = tile_noise2(xz, 0.01, vec2(17.0, 5.0));
    return clamp((sqrt(w) - 1.0 + n) * 1.25 / max(0.001, n), 0.0, 1.0);
}
// The wet value from a band / puddle / dampness: m = saturate(max(...) - 0.1) / 0.9.
float sw_wet_m(float v) { return clamp(v - 0.1, 0.0, 1.0) / 0.9; }
// Wet albedo: a -> lerp(a, a saturate(0.5 - 0.5 luma), m) (soil of luma 0.25 goes to 37 %).
vec3 sw_wet_albedo(vec3 a, float m) {
    return mix(a, a * clamp(0.5 - 0.5 * dot(a, kSwLum), 0.0, 1.0), m);
}
// Wet roughness: r -> lerp(r, (1 - v) r, m) - a mirror at the waterline and in a puddle.
float sw_wet_rough(float r, float v, float m) { return mix(r, (1.0 - clamp(v, 0.0, 1.0)) * r, m); }

// Growth under water ("weed"): on up-facing submerged ground, deeper than 0.35 m below the line,
// in the material's hollows (h: its height 0..1), clumpy and nearly binary.
//   M = saturate(rate (10 - 20 h) depthK n1 n2 N.y^3), kept where M >= 0.75 (0.75..1 -> 0..1 here).
float sw_growth(vec2 xz, float h, float ny, float below) {
    if (!SW_ON(8) || below < 0.35 || ny < 0.2) return 0.0;
    float dk = clamp((below - 0.35) / 0.5, 0.0, 1.0);
    float n1 = max(tile_noise2(xz, 0.13 * 1.6, vec2(3.0)), tile_noise2(xz, 0.13 * 1.6, vec2(41.0, 9.0)));
    float n2 = max(tile_noise2(xz, 0.37 * 1.6, vec2(7.0)), tile_noise2(xz, 0.37 * 1.6, vec2(13.0, 29.0)));
    float M = clamp(scene.water_wet.y * (10.0 - 20.0 * clamp(h, 0.0, 1.0)) * dk * n1 * n2 * ny * ny * ny, 0.0, 1.0);
    return smoothstep(0.75, 0.85, M);
}
// The growth's material at xz: colour, and its own height 0..1 (lumps of weed), in code - two
// scales against tiling, as the reference's 8 m and 3.15 m reads of its texture set.
vec3 sw_growth_col(vec2 xz, out float gh) {
    float a = tile_noise2(xz, 6.0, vec2(5.0)), b = tile_noise2(xz, 17.0, vec2(2.0)), c = tile_noise2(xz, 0.9, vec2(8.0));
    gh = clamp(0.55 * a + 0.45 * b, 0.0, 1.0);
    vec3 dark = vec3(0.030, 0.042, 0.016), olive = vec3(0.070, 0.078, 0.028), rust = vec3(0.075, 0.058, 0.026);
    return mix(mix(dark, olive, smoothstep(0.25, 0.8, gh)), rust, 0.45 * smoothstep(0.55, 0.85, c)) * mix(0.8, 1.15, b);
}
// The bed's tint by depth d under the waterline (the reference's two ramps): the albedo is pulled
// toward the water's own albedo raised to a depth power, the lost brightness given back (hue
// shift; the water's extinction does the darkening). Returns the albedo; rough_k = how far the
// roughness goes to its fixed value.
vec3 sw_bed_tint(vec3 a, float d, vec3 water_alb, out float rough_k) {
    rough_k = 0.0;
    if (!SW_ON(16) || d <= 0.0) return a;
    float t = smoothstep(0.0, 1.0, d / 0.5);
    float e = smoothstep(0.0, 1.0, (d - 0.3) / 3.7);
    vec3  a2 = a * pow(clamp(water_alb, vec3(0.02), vec3(1.0)), vec3(e));
    float k = 1.0 + (dot(a, kSwLum) / max(dot(a2, kSwLum), 1e-4) - 1.0) * 1.0;
    rough_k = t;
    return mix(a, k * a2, t);
}

#ifdef SW_TERRAIN
// THE RIVER'S EDGE FROM AFAR (2026-12-25, the owner: "in further distance its a very hard border. in reality we have closeup
// foliage, low water level at sides. far away we miss something"). Close by a bank is gravel, mud, reeds and scrub; the strip of
// the ground's material stops at 400 m, the reeds at 300, the water's bed at 260 - 520: from there turf met deep water in a
// line. These two carry the MEAN of what stands there on into the distance, from values the caller already has (no search of
// the course and no height is asked again: docs/systems/loading-and-streaming.md "One copy of the height formula per search").
// The water: over the shallow margin it is paler, sandy and lets the bed through. `depth` m, `riv` the share of river water.
void sw_far_shallows(inout vec3 alb, inout vec3 ext, float depth, float riv, float t) {
    float k = riv * smoothstep(110.0, 320.0, t) * (1.0 - smoothstep(0.20, 3.8, depth));
    alb = mix(alb, vec3(0.225, 0.215, 0.125), 0.90 * k);
    ext *= 1.0 + 2.5 * k;
}
// What STANDS in the margin from afar: reed beds in ragged patches, 3 - 13 m out from the bank, between them sand and gravel under
// a hand of water. Drawn over the water's own colour (its mirror too: at a flat angle the tint above is under the sky's
// reflection and the edge stayed one clean line). By the way in from the bank, not by the depth: a river's bed falls to a metre
// within 3 - 6 m, a pixel from afar. `in_m` that way (m); rgb the albedo, a the cover. The real reeds and pads end at 260 - 340 m.
vec4 sw_far_fringe(vec2 xz, float in_m, float t) {
    float k = smoothstep(110.0, 280.0, t);
    if (k <= 0.0 || in_m > 15.0) return vec4(0.0);
    float n0 = tile_noise2(xz, 0.024, vec2(41.0, 5.0)), n1 = tile_noise2(xz, 0.13, vec2(9.0, 31.0)), n2 = tile_noise2(xz, 0.61, vec2(2.0, 13.0));
    float bed  = smoothstep(0.32, 0.54, 0.72 * n0 + 0.28 * n1);
    float reach = bed * (3.0 + 10.0 * n1);                                     // how far this patch wades out
    float reed = bed * (1.0 - smoothstep(0.70, 1.0, in_m / max(reach, 0.05) + 0.40 * (n2 - 0.5)));
    float sand = (1.0 - smoothstep(0.8, 4.0, in_m + 2.4 * (n1 - 0.5))) * (1.0 - reed);
    vec3  green = mix(vec3(0.050, 0.078, 0.020), vec3(0.150, 0.150, 0.062), clamp(0.6 * n2 + 0.5 * n1 - 0.1, 0.0, 1.0));      // (leaves, last year's straw)
    float ar = 0.90 * reed, as = 0.62 * sand;
    return vec4((green * ar + vec3(0.190, 0.165, 0.120) * as) / max(ar + as, 1e-3), min(ar + as, 0.92) * k);
}
// The sea's swash on the beach (m above the water level): the surf's four fronts on its 20 s
// cycle (terrain_rm_main_water.glsl, the same mask and phase) run up the beach after they reach
// the coast and fall back; 0.12 m in still air to ~0.6 m in a gale.
float sw_swash(vec2 xz, float t) {
    float m = -noise2(xz * 0.0225 + scene.water_swell.yz * 0.03);
    float jit = (noise2(xz * 0.021 + 3.7) - 0.5) * 0.25;
    float lvl = 0.0;
    for (int j = 0; j < 4; ++j) {
        float c = (float(j) + 0.5) * 0.25;
        float msk = min(2.0 * clamp(1.0 - 8.0 * abs(m + c), 0.0, 1.0), 1.0);
        if (msk <= 0.0) continue;
        float fs = 1.0 - 2.0 * fract(0.05 * t + jit + c);          // the front's place: 1 .. -1 (up the beach)
        if (fs >= 0.0) continue;
        float u = -fs;                                              // 0 at the coast .. 1 at the cycle's end
        float run = u < 0.22 ? u / 0.22 : 1.0 - (u - 0.22) / 0.78;   // up fast, back slowly
        lvl = max(lvl, msk * run * run * (3.0 - 2.0 * run));
    }
    return (0.12 + 0.48 * clamp(scene.water_wind.z / 20.0, 0.0, 1.0)) * lvl;
}
// All terrain consumers sample at the final hit (including the road correction).
// Share the course projection, but keep the gravel margin wider than the water.
struct SwBank {
    float level;
    float stream;
    float gravel;
    float slope;
    float island;      // 1: inside a river's channel - what stands out of the water there is a gravel island (water_course.glsl wc_river_bar)
};
SwBank sw_bank(vec3 p, bool strip, bool wet) {
    SwBank b = SwBank(scene.water_params.y, -1e9, -1e9, 0.0, 0.0);
    if (scene.water_params.x < 0.5) return b;
    if ((SW_ON(8192) && p.y < b.level + 2.5) || (!rm_far_chart() && brunaLakeZone(p.xz)))
        b.level = wl_at(p.xz);
    if (!(strip || wet) || scene.stream_info.x < 1.5 || (hydro_mask(p.xz) & 1u) == 0u) return b;
    WcAt a = wc_stream_at(p.xz);
    if (a.on) {
        float over = a.dist - wc_wet_reach(a);
        float st = a.surf - max(over, 0.0);
        if (a.big && over < 14.0 && a.pool < 0.5) b.gravel = a.surf;      // (a river: its bar runs out wide and flat)
        if (over < 1.5) b.stream = st;
        if (!a.big && over < 6.0) b.gravel = st;
        b.slope = a.sslope + (a.drop > 0.05 ? 0.35 : 0.0);
        float out_k = a.dist / max(a.hw, 0.1);
        if (a.big) { b.slope = max(b.slope, 0.14); b.island = (1.0 - a.pool) * (1.0 - smoothstep(mix(0.74, 1.04, a.broad), mix(0.90, 1.22, a.broad), out_k)); }      // (gravel and cobbles, not silt)
        else { b.slope = max(b.slope, 0.14 * a.broad); b.island = a.broad * (1.0 - smoothstep(0.9, 1.3, out_k)); }      // (a gravel flat: bare stones all over)
    }
    return b;
}

// The ground (after the material, before the wet band's darkening is lit): wet mud at the line, gravel over it, then the
// thickets' shade, by the height over the river's surface - ragged by two noises, a bank here and turf down to the water there.
vec3 sw_far_bank(vec3 a, vec3 p, float t, SwBank b) {
    if (t < 110.0 || b.gravel < -1e8) return a;
    float h = p.y - b.gravel;
    if (h < -0.8 || h > 7.0) return a;
    float k = smoothstep(110.0, 300.0, t);
    float n0 = tile_noise2(p.xz, 0.021, vec2(3.0, 11.0)), n1 = tile_noise2(p.xz, 0.11, vec2(23.0, 7.0));
    float ragged = h + 0.9 * (n1 - 0.5);
    float stone = (1.0 - smoothstep(0.9, 2.3, ragged)) * smoothstep(0.24, 0.42, n0 * 0.7 + n1 * 0.3);
    float mud   = 1.0 - smoothstep(0.15, 0.75, h + 0.35 * (n1 - 0.5));
    float bush  = smoothstep(0.36, 0.56, 1.0 - n0 + 0.45 * (n1 - 0.5)) * smoothstep(0.3, 0.9, h) * (1.0 - smoothstep(2.4, 6.4, ragged));
    vec3 c = mix(a, vec3(0.235, 0.205, 0.155) * mix(0.8, 1.15, n1), 0.85 * stone);
    c = mix(c, vec3(0.034, 0.056, 0.016) * mix(0.7, 1.4, n1), 0.82 * bush);
    c = mix(c, vec3(0.080, 0.066, 0.045), 0.8 * mud);
    return mix(a, c, k);
}

// The wet band uses the higher of the authored top and the solver's surface
// less 0.1 W. At the sea, also include the swash and the dry line.
float sw_terrain_band(vec3 p, SwBank bank, out float line, out float swash_edge, out float wash_film) {
    line = -1e9; swash_edge = 0.0; wash_film = 0.0;
    if (!SW_ON(1) || scene.water_params.x < 0.5) return 0.0;
    float wl = bank.level, st = bank.stream;
    float top = max(wl, st);
    if (p.y > top + 1.5) return 0.0;
    float W = st > wl ? scene.water_wet.w : scene.water_wet.z;
    line = top + max(ws_dh(p.xz) - 0.1 * W, 0.0);
    if (st <= wl && SW_ON(2) && p.y < wl + 2.6) {
        float sk = wt_sea_k(p.xz);
        if (sk > 0.0) {
            W = mix(W, 0.30, sk);
            if (su_on()) {
                // THE SURF'S SWASH (water_surf.glsl su_at, as the water is drawn): the sand is soaked
                // up to this swash's high-water mark (it stays dark and glossy behind the backwash and
                // dries as the next front comes in), never below a dry line at 0.4 of the waves' height;
                // the foam line rides the sheet's edge, and a little foam is left at the mark.
                float Ws = su_wind();
                float tl = distance(p, scene.camera_pos.xyz);
#ifdef RM_H3_SHARED
                vec3  bed3 = (g_h3_have & 16) != 0 ? g_h3[4] : vec3(p.y);      // (terrain_rm_heightfield.glsl rm_h3_fetch)
#else
                vec3  bed3 = rm_bed3_corner(p.xz, 2.0, tl, true);
#endif
                float b0 = bed3.x;
                vec2  g = 0.5 * (bed3.yz - b0);
                SuAt  S  = su_at(b0 - wl, length(g), scene.water_params.w, su_place(p.xz, true), Ws);
                sk *= wt_surf_k(p.xz);      // (no surf, so no swash, on the river mouth's banks)
                // Sand retains water in pockets between waves. Keep the actual sheet edge
                // tied to the simulation and break up only the damp mark left by retreat.
                float pockets = tile_noise2(p.xz, 0.57, vec2(2.1, 5.3)) - 0.5;
                // Draining water reflects the sky for a few seconds. Damp
                // sand remains dark longer, even after the film has gone.
                float porous = sk * (1.0 - smoothstep(0.10, 0.28, length(g)));
                wash_film = S.film * porous *
                            smoothstep(0.0, 0.14, S.film + 0.16 * pockets);
                float dry = wl + (0.4 + 0.12 * pockets) * su_h0(Ws) * sk;
                line = max(line, max(wl + sk * max(S.edge, S.peak), dry));
                float z = b0 - wl;      // (over the bed the sheet is worked out from, so the foam line lies on its edge over bumps too)
                swash_edge = sk * max((1.0 - smoothstep(0.0, 0.03, abs(z - S.edge - 0.01))) * step(0.02, S.edge),
                                      S.film * smoothstep(-0.26, 0.30, pockets) *
                                      (1.0 - smoothstep(0.0, 0.032, abs(z - S.peak + pockets * 0.035))));
                // Moisture wicks into the sand ahead of the reflective film.
                float damp = beach_damp(p.y - line, W, pockets);
                return max(wash_film, mix(sw_band(p.y, line, W, p.xz), damp, porous));
            }
            float R =0.12 + 0.48 * clamp(max(scene.water_wind.z, scene.water_sun.z) / 20.0, 0.0, 1.0);      // (the open sea's wind: environment.cpp sea_wind)
            float sw = sw_swash(p.xz, scene.water_params.w) * sk;
            float dry = wl + 0.55 * R * sk;
            line = max(line, max(wl + sw, dry));
            swash_edge = sk * (1.0 - smoothstep(0.0, 0.03, abs(p.y - (wl + sw) - 0.01))) * step(0.02, sw);
        }
    }
    return sw_band(p.y, line, W, p.xz);
}
#endif
