// terrain_rm_ground_relief.glsl - part of terrain_raymarch.frag (included there after the shading helpers; not a
// shader of its own). THE OPEN GROUND CLOSE UP (2026-12-12, agent "ground"; docs/ARCHITECTURE.md "The open ground close
// up: hummocks, cracks, holes, outcrops").
//
// The owner: "the ground terrain can we make it more detailed. Specially the green where there is no grass. More
// variation in height on a small level. Cracks, holes, rocks etc."
//
// Between the turf's clumps and where none grows the ground was the palette's green with the forest-floor scan as a
// tint and its stones as a few cm of displacement - an even, smooth sheet from standing height. The reference game's
// ground close up is material layers with their own height maps blended by height, displaced in screen space, plus
// placed stones. This adds, by formula (no texture, nothing to ship), what a field's ground has that the scan does not:
//   hummocks   the sward's small rises and dips, up to ~7 cm over 0.3 - 2.5 m, everywhere (round 2: the plants are lifted
//              onto them - ground_relief_cells.glsl grc_ground_h, tuft_place.comp's lift - so they no longer bury the
//              turf's roots and can be taller);
//   and BARE FEATURES, where the grass gives way (ground_relief_cells.glsl grc_bare - the placement, tuft_place.comp,
//   drops its clumps there, so these are real bare spots):
//   worn earth patches where the sward is broken and the soil shows, lying low (a third of the clumps stay), with the
//              silt scan's grain, clods, in some patches a cart's two ruts; pebbles and grit on it (the debris);
//   dry mud    level patches of clay dried into plates of every size (a coarse crack pattern split again by a fine
//              one), cracks from hairlines to 2.5 cm, each plate tilted its own way, its edge curled up;
//   mole hills domes of fresh dark earth 45 - 75 cm across, 8 - 14 cm high, clods on them, crumbs spilt round;
//   burrows    holes 12 - 24 cm across with the spoil banked round them (the hole is the marched surface; its rim and
//              the ground round it stand higher);
//   outcrops   (round 2) a boulder of the rock kit, a mesh (vk_engine/places/objects.cpp), half sunk; here only its
//              collar of earth and moss; the debris lays stones and grit round its foot.
// Round the eye (within 20 m) the mole hills, burrows' rims and worn earth are also marched as real shapes
// (gr_march_h, called from terrain_rm_heightfield.glsl rm_patch_hit) in the share the displacement leaves there.
// One height function (gr_height) gives the screen-space displacement's height (metres; it only ever RAISES the ground
// over the marched surface - the RT shadow's rule: the base BLAS stays under the drawn surface), and by three taps the
// lighting's normal. The colour (gr_colour): light and dark with the hummocks everywhere; the hue only on the bare
// features - where no clump stands, so grass_ground.glsl (the blades' colour at their foot) needs nothing new. Worked
// out where the ground's material is: in the baked ground texture (terrain_rm_bake.glsl - once per texel as the camera
// moves; the relief shadow rm_bake_relief_shadow reads the bake's height) and for the pixels worked out per frame.
// Within kGrReach only; every feature gone once it is smaller than about two texels / pixels.
// Switch: scene rm_perf.flags bit 4096 (VIBE_NO_GROUND_RELIEF=1 off; in the bake's key). The placement's side has its own
// (P_COL1.w ... see tuft_place.comp "THE OPEN GROUND'S BARE FEATURES").
#if !defined(VIBE_WATER) && !defined(VIBE_LITE)
#include "ground_relief_colour.glsl"
const float kGrReach = 40.0;            // the height and the normal (the displacement reaches 48 m)
const int   kGrEarth = 44;              // the bare earth's scan: dry silt with grit and grass bits (Ground083, the water bed's silt set - loaded already)
const float kGrEarthK = 0.9;            // its repeats a metre
const float kGrHumLight = 2.0;          // the hummocks' slope in the light, against their height (gr_slope)
#define GR_DEBUG ((scene.rm_perf.flags & 8192) != 0)     // VIBE_TEST_GROUND_RELIEF=1: the features in false colours (gr_colour)

// What the relief needs to know about the place - worked out once per pixel (slow fields), not per tap.
struct GrSite {
    float dry;      // the dried-mud patches' share
    float worn;     // the worn-earth patches' share
    float ny;       // the ground's normal's y
    float fpx;      // metres per pixel (or per baked texel) - what is finer fades
    float mk;       // the near march's share (gr_march_begin)
};
// The height's parts at one point (the colour reads them at the pixel itself).
struct GrPt {
    float h;        // metres over the marched surface
    float hum;      // the hummocks' own height (light and dark)
    float worn;     // 1 on worn earth (its ragged edge in)
    float rut;      // 1 down a rut in it
    float crack;    // 1 in a crack
    float plate;    // 1 on a mud plate
    float heap;     // 1 on a mole hill's loose earth
    float hole;     // 1 down a burrow
    float rim;      // the spoil round it
    float rock;     // 1 in an outcrop's collar of earth (the rock is a mesh: objects.cpp)
    float rk_id;    // the outcrop's own random number (a mud plate's, on the mud)
};

GrSite gr_site(vec3 pos, vec3 nor, float t) {
    GrSite S;
    S.ny    = nor.y;
    S.dry   = grc_dry(pos.xz, nor.y);
    S.worn  = grc_worn(pos.xz) * (1.0 - S.dry);
    S.fpx   = t * 2.0 * scene.viewport.w;
    S.mk    = 1.0;
    return S;
}

// One crack pattern: F1 / F2 of jittered cells of about `cell` metres at q (metres). e = metres to the nearest edge
// (about), off = the plate's middle less q (m), id = the plate's random number.
void gr_vor(vec2 q, float cell, float s, out float e, out vec2 off, out float id) {
    float kC = grc_cell_size(cell), nC = grc_cells(cell);
    vec2 u = q / kC, iu = floor(u), fu = u - iu;
    float d1 = 8.0, d2 = 8.0; vec2 o1 = vec2(0.0), g1 = vec2(0.0);
    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
        vec2 g = vec2(float(i), float(j));
        vec2 o = g + vec2(grc_cell(iu + g, nC, s), grc_cell(iu + g, nC, s + 1.0)) - fu;
        float d = dot(o, o);
        if (d < d1) { d2 = d1; d1 = d; o1 = o; g1 = g; } else if (d < d2) d2 = d;
    }
    e = (sqrt(d2) - sqrt(d1)) * 0.5 * kC;
    off = o1 * kC;
    id = grc_cell(iu + g1, nC, s + 2.0);
}

// The height at p (metres, >= 0) and its parts. full = false: what the march round the eye needs (gr_march_h) -
// no scan, no crack pattern.
float gr_height_k(vec2 p, GrSite S, out GrPt P, bool full) {
    P.h = 0.0; P.hum = 0.0; P.worn = 0.0; P.rut = 0.0; P.crack = 0.0; P.plate = 0.0; P.heap = 0.0; P.hole = 0.0; P.rim = 0.0; P.rock = 0.0; P.rk_id = 0.0;
    float f = S.fpx;
    // HUMMOCKS (ground_relief_cells.glsl grc_hummock: the plants are lifted onto them - tuft_place.comp)
    float hum = grc_hummock(p, f, S.ny);
    float h = hum;
    P.hum = hum;
    // WORN EARTH: it lies low (at grc_ground_h's level: what stands on it stands there), with relief of its own - the
    // silt scan's height (crumbs, small stones), clods a hand across and smaller, and in about half the patches the
    // two ruts of a cart or a tractor along a slow direction; the sod's edge stands proud round it
    float wv = grc_worn_at(p, S.worn);
    P.worn = wv;
    if (wv > 0.01) {
        float eh = 0.5;
        if (full) {
            float lodE = log2(max(f * kGrEarthK * 1024.0, 1.0));
            RmAt  A = rm_at(p * kGrEarthK + vec2(0.31, 0.77), lodE);
            eh = rm_at_normal(kGrEarth, A, lodE).a;
        }
        float nearf = 1.0 - smoothstep(0.03, 0.08, f);
        float clod = (0.024 * smoothstep(0.52, 0.86, grc_noise(p, 6.5, vec2(37.0))) + 0.012 * smoothstep(0.60, 0.90, grc_noise(p, 17.0, vec2(3.0)))) * nearf;
        float rut = grc_rut(p) * (1.0 - smoothstep(0.15, 0.35, f));      // (ground_relief_cells.glsl: the grass gives way in them)
        float we = 0.010 + 0.3 * hum + 0.020 * eh + clod - 0.030 * rut;   // (mean ~ grc_ground_h's 0.020 + 0.3 hum)
        h = mix(h, max(we, 0.002), wv);
        h += 0.030 * 4.0 * wv * (1.0 - wv) * (1.0 - smoothstep(0.08, 0.2, f));
        P.rut = rut * wv;
    }
    // DRY MUD: clay dried into plates of every size - a coarse crack pattern, its larger plates split again by a finer
    // one; cracks of every width (wider where they meet, hairlines on the small plates); each plate tilted its own way
    // and its edges curled up. Further off the patch's pale tone only.
    P.plate = S.dry;
    if (S.dry > 0.01 && f < 0.03) {
        vec2 pw = p + (vec2(grc_noise(p, 2.6, vec2(1.0)), grc_noise(p, 2.6, vec2(8.0))) - 0.5) * 0.12;     // (the cracks wander)
        float e1, id1; vec2 o1;
        gr_vor(pw, 0.42, 1.0, e1, o1, id1);
        float e = e1, id = id1, sub = 0.0;
        vec2  off = o1;
        if (id1 > 0.35) {                                                // (this plate is split again)
            float e2, id2; vec2 o2;
            gr_vor(pw + 7.3, 0.17, 5.0, e2, o2, id2);
            if (e2 < e) { e = e2; sub = 1.0; }
            off = o2; id = id2;
        }
        float cw = mix(0.010 + 0.016 * smoothstep(0.35, 0.85, grc_noise(p, 1.1, vec2(9.0))), 0.003 + 0.004 * id, sub);
        float cr = 1.0 - smoothstep(cw * 0.55, cw + 0.65 * f, e);
        float fade = S.dry * (1.0 - smoothstep(0.012, 0.03, f));
        float ta = 6.2832 * id;
        float plate = 0.028 + 0.010 * id + 0.03 * dot(-off, vec2(cos(ta), sin(ta))) * id            // (each its own tilt)
                    + 0.016 * pow(1.0 - smoothstep(0.0, mix(0.06, 0.03, sub), e), 2.0);              // (its edge curled up)
        h = mix(h, mix(max(plate, 0.004), 0.001, cr), fade);
        P.crack = cr * fade; P.rk_id = id;
        P.hum *= 1.0 - fade;
    }
    // MOLE HILLS and BURROWS (the earth's colour as far as the colour reaches; the shape while it is a few pixels)
    {
        vec2 c; float R, H;
        int k = grc_heap(p, 1.0, c, R, H);
        float d = length(p - c);
        if (k == 1) {
            // a dome of loose earth, steep sided (u^1.5), lumpy: clods on it and crumbs spilt round its foot
            float u = clamp(1.0 - d * d / (R * R), 0.0, 1.0);
            u = sqrt(u) * u;                                                // (a round top, steep sides: u^1.5)
            float nearf = 1.0 - smoothstep(0.02, 0.06, f);
            float lumps = (0.022 * smoothstep(0.45, 0.85, grc_noise(p, 9.0, vec2(5.0))) + 0.010 * grc_noise(p, 26.0, vec2(11.0))) * nearf;
            float spill = 0.012 * smoothstep(1.45, 1.0, d / R) * (1.0 - u) * smoothstep(0.4, 0.8, grc_noise(p, 7.0, vec2(23.0)));
            h = max(h, (H * u + lumps * sqrt(u) + spill) * (1.0 - smoothstep(0.10, 0.20, f)));
            P.heap = smoothstep(R * 1.25, R * 0.85, d);
            P.hum *= 1.0 - P.heap;
        } else if (k == 2) {
            float near = 1.0 - smoothstep(0.03, 0.06, f);
            float rim = 0.035 * exp(-(d - 1.5 * R) * (d - 1.5 * R) / (0.36 * R * R));
            float inside = smoothstep(R * 1.05, R * 0.75, d);
            h = mix(max(h, rim * near + 0.6 * h), h * (1.0 - near), inside);
            P.hole = inside * smoothstep(R * 1.05, R * 0.35, d) * mix(0.5, 1.0, near);
            P.rim = smoothstep(0.004, 0.02, rim) * (1.0 - inside);
        }
    }
    // OUTCROPS: the rock is a mesh of the rock kit (objects.cpp); here the collar of earth and moss it sits in - the soil
    // pushed up a little round its foot and the grass's gap (grc_bare) - so the mesh's own paste meets earth, not turf
    if (full && f < 0.40) {
        vec2 c; vec3 rr; float a, H;
        float R = grc_outcrop(p, S.ny, c, rr, a, H);
        if (R > 0.0) {
            float d = length(p - c) / R;
            // Only bank up the turf. Preserve dry plates, their cracks and worn ruts
            // right to the stone, even where a single outcrop straddles the boundary.
            float turf = stone_turf(P.plate, P.worn);
            float col = (1.0 - smoothstep(1.0, 1.35, d)) * turf;
            h = max(h, 0.022 * col * (0.6 + 0.4 * grc_noise(p, 5.0, vec2(19.0))));
            P.rock = col; // P.rk_id is the clay plate's shade, including under this collar.
            P.hum *= 1.0 - col;
        }
    }
    P.h = h;
    return h;
}
float gr_height(vec2 p, GrSite S, out GrPt P) { return gr_height_k(p, S, P, true); }

// THE RELIEF AS REAL SHAPES ROUND THE EYE (2026-12-12, round 2): terrain_rm_heightfield.glsl rm_patch_hit marches the
// view ray against the loose stones within 20 m, in the share of the height the screen-space displacement leaves there
// (gnd_near_share: it moves only along the view ray close by, else its smear). Mole hills and burrows' rims join
// that march within 12 m, so a heap has an outline and hides what is behind it (worn earth's clods and ruts do not: below).
// gr_march_begin, ONCE a pixel (the hit p and the march's start q0): false when nothing of it can be met there - no mole
// hill or burrow in their cells, or the relief's own exclusions; gr_march_step, at each step: the height
// (m; no scan, no crack pattern, no outcrop - a mesh). (Measured: asked at every step it cost up to 0.6 ms at 640 x 360.)
// WHERE THE MOLE HILL OR THE BURROW IS (2026-12-29): middle and reach, for the march's fade round it. It ran over the heap's whole cell, 3.2 m
// wide, for a thing half a metre across: 1.2 of the hit pass's 3.7 ms on a meadow slope. At the reach's end it fades: the hummocks marched
// with it stop without an edge (they stopped at the cell's border before).
vec3 g_gr_heap = vec3(0.0);
float gr_heap_near(vec2 a, vec2 b, int k, vec2 c, float R) {      // -> its reach, 0: this ray does not come there
    float r = k == 1 ? 1.45 * R + 0.10 : 2.8 * R + 0.10;
    vec2  o = c - a, ab = b - a;
    o -= ab * clamp(dot(o, ab) / max(dot(ab, ab), 1e-6), 0.0, 1.0);
    return k != 0 && dot(o, o) < 2.56 * r * r ? r : 0.0;
}
bool gr_march_begin(vec3 p, vec3 q0, float ny, float t, out vec4 site) {      // (site = ny, worn, fpx, mk: no struct before this file)
    GrSite S;
    site = vec4(ny, 0.0, 0.0, 0.0);
    S.ny = ny; S.dry = 0.0; S.worn = 0.0; S.fpx = t * 2.0 * scene.viewport.w;
    S.mk = (1.0 - smoothstep(9.0, 12.0, t)) * smoothstep(0.55, 0.65, ny);
    // (2026-12-30: not under a wood's leaves nor on kept ground, where the colour shows none of it. It was marched there all the same:
    //  mud plates nobody saw, their edges as smeared steps through the needles and as a striped bar in the lawn by the shops)
    g_grc_kept = g_rm_tidy;
    S.mk *= (1.0 - wf_mask(g_mr_site)) * (1.0 - g_rm_tidy);
    if (!GND_RELIEF || S.mk <= 0.02) return false;
    vec2 c, c1; float R, H, R1, H1;
    // (only where a mole hill or a burrow is in reach: worn earth lies everywhere in a patch, and marched it cost +0.3 ms in
    //  terrain_hit at 640 x 360 across a patch - its clods and ruts keep the displacement and the normal)
    // Use the spare site channel for near clay. March the same plate edges as the colour pass.
    float clay = t < 5.0 ? grc_dry(p.xz, ny) * (1.0 - smoothstep(3.0, 5.0, t)) : 0.0;
    int k0 = grc_heap(p.xz, 1.0, c, R, H), k1 = grc_heap(q0.xz, 1.0, c1, R1, H1);
    float r0 = gr_heap_near(p.xz, q0.xz, k0, c, R), r1 = gr_heap_near(p.xz, q0.xz, k1, c1, R1);
    if (clay <= 0.01 && r0 + r1 <= 0.0) return false;
    g_gr_heap = clay > 0.01 ? vec3(0.0) : (r0 > 0.0 ? vec3(c, r0) : vec3(c1, r1));
    // (what gr_height_k can come to: hummocks 7 cm, a plate 6.6 with its tilt and curl, a burrow's rim 7.7, a mole hill's height, its lumps and the ground
    //  under it. A ray still higher asks nothing: the plates' two crack patterns at each of 22 steps were half this march's cost)
    g_gr_cap = max(0.08, max(H, H1) + 0.045);
    S.worn = 0.0;
    if (scene.water_params.x > 0.5 && p.y < scene.water_params.y + 2.6) return false;
    if (sand_ground(p.xz) > 0.05 || heath_open(p.xz) > 0.05) return false;
    if (rm_hw_in(p.xz) && rm_hw_ad(p.xz, rm_hw_dh(p.xz).x) < 10.0) return false;
    site = vec4(S.ny, clay, S.fpx, S.mk);
    return true;
}
float gr_march_step(vec2 q, vec4 site) {
    GrSite S; S.ny = site.x; S.worn = 0.0; S.fpx = site.z; S.mk = site.w; S.dry = site.y;
    GrPt P;
    return gr_height_k(q, S, P, false) * S.mk * (g_gr_heap.z > 0.0 ? 1.0 - smoothstep(1.0, 1.6, distance(q, g_gr_heap.xy) / g_gr_heap.z) : 1.0);
}

// The relief's slope (dh/dx, dh/dz) at the pixel, and its height and parts there.
vec2 gr_slope(vec3 pos, GrSite S, out GrPt P) {
    float e = clamp(S.fpx * 0.65, 0.0015, 0.05);
    GrPt Q, R;
    float h0 = 0.0, hx = 0.0, hz = 0.0;
    RM_ONE_COPY for (int i = 0; i < 3; ++i) {      // (one copy of the relief in the compiled shader; the pixel's own point last)
        float h = gr_height(pos.xz + (i == 0 ? vec2(e, 0.0) : i == 1 ? vec2(0.0, e) : vec2(0.0)), S, P);
        if (i == 0) { hx = h; Q = P; } else if (i == 1) { hz = h; R = P; } else h0 = h;
    }
    // (the hummocks' slope counts kGrHumLight times in the light: their height is held low for the grass's roots -
    //  the blades stand on the marched surface - but a sward's rises and dips must read under the sun)
    vec2 g = (vec2(hx - h0, hz - h0) + (kGrHumLight - 1.0) * vec2(Q.hum - P.hum, R.hum - P.hum)) / e;
    float gl = length(g);
    if (gl > 1.6) g *= 1.6 / gl;                                // (a crack's wall: steep, not a cliff in the light)
    return g;
}

// The colour: what the relief shows over the ground's own colour `col`.
vec3 gr_colour(vec3 col, vec3 pos, GrSite S, GrPt P) {
    // light and dark with the hummocks (under the clumps too: brightness only)
    col *= mix(0.82, 1.08, smoothstep(0.004, 0.04, P.hum));
    // THE FLOOR BETWEEN THE CLUMPS: the matted-grass scan's light and dark (slot 8, the lawn's floor - the ground layers'
    // turf, terrain_rm_main_ground.glsl), brightness only, while a pixel resolves it. The wider world's turf colour was an
    // even, saturated green there - the owner's "green where there is no grass".
    float fl_w = 0.75 * (1.0 - smoothstep(0.04, 0.12, S.fpx)) * (1.0 - max(max(P.worn, P.plate), max(P.heap, P.rock)));
    if (fl_w > 0.01) {
        vec4 nT; vec3 aT;
        rm_det_sample(8, pos.xz * 0.42 + vec2(7.1, 4.4), log2(max(S.fpx * 0.42 * float(textureSize(u_albedo[8], 0).x), 1.0)), nT, aT);
        float lT = dot(aT / max(textureLod(u_albedo[8], vec2(0.5), 12.0).rgb, vec3(0.02)), vec3(0.299, 0.587, 0.114));
        col *= mix(1.0, pow(clamp(lT, 0.35, 2.0), 1.4), fl_w);
    }
    // (2026-12-13 review: only where a bare feature shows. The earth scan below - three projections' colour and normal,
    //  its mean, a noise - was read for every open-ground pixel within the colour's reach, and mixed in by 0 on nearly
    //  all of them. Every mix below has one of these as its weight, so the picture is the same.)
    if (max(max(max(P.worn, P.plate), max(P.heap, P.rim)), max(max(P.hole, P.rock), P.crack)) > 0.001) {
    // the bare features: the hue (no clump stands there - grc_bare). The earth: the silt scan's grain (its light and
    // dark and its specks round its own mean) in a brown loam's tone - the reference's way of a scan under the land's
    // colour; the tone a little toward the palette's dry earth, so the region's palette still says what soil it is.
    vec3 loam = gr_loam();
    vec4 nE; vec3 aE;
    float lodE = log2(max(S.fpx * kGrEarthK * float(textureSize(u_albedo[kGrEarth], 0).x), 1.0));
    lodE = max(0.0, lodE - 0.65 * P.plate);
    rm_det_sample(kGrEarth, pos.xz * kGrEarthK + vec2(0.31, 0.77), lodE, nE, aE);
    vec3 grain = clamp(aE / max(textureLod(u_albedo[kGrEarth], vec2(0.5), 12.0).rgb, vec3(0.02)), vec3(0.35), vec3(2.2));
    grain = mix(vec3(dot(grain, vec3(0.299, 0.587, 0.114))), grain, 0.45);          // (its hue only a little: the scan is olive)
    vec3 earth = loam * grain * mix(0.85, 1.12, tile_noise2(pos.xz, 0.7, vec2(7.0)));
    // worn patches: the loam through a broken sward, ragged (grc_worn_fray: the clumps thin by the same); darker and damp
    // down the ruts, a little paler on the clods' tops (round 2: it read pale and flat)
    col = mix(col, earth * mix(1.0, 0.62, P.rut), P.worn * kGrCover);
    // dried mud: pale grey-brown plates with the scan's grain, dark cracks
    if (P.plate > 0.001) {
        vec3 mud = kGrClay * mix(vec3(1.0), grain, 0.6) * mix(0.80, 1.10, P.rk_id) * mix(0.90, 1.06, tile_noise2(pos.xz, 4.0, vec2(23.0)));      // (each plate its own tone: dried at its own pace)
        col = mix(col, mud, P.plate * kGrCover);
        col = mix(col, earth * 0.22, P.crack);
    }
    // fresh earth on a mole hill (darker, damp, its crumbs catching the light) and round a burrow; the burrow's dark
    {   // (crumbly: dark earth in crumbs a centimetre or two, their tops lit - not the scan's straw)
        float cr = smoothstep(0.35, 0.75, grc_noise(pos.xz, 38.0, vec2(3.0))) * 0.6 + 0.4 * grc_noise(pos.xz, 11.0, vec2(9.0));
        col = mix(col, loam * mix(0.40, 0.95, cr) * vec3(0.95, 0.92, 0.88), max(P.heap, P.rim * 0.8));
    }
    col = mix(col, earth * 0.10, P.hole);
    // an outcrop's collar: earth with moss in it where the rock (a mesh) meets the ground
    if (P.rock > 0.001) {
        vec3 moss = vec3(0.060, 0.080, 0.030) * mix(0.8, 1.3, grc_noise(pos.xz, 6.0, vec2(51.0)));
        float turf = 1.0 - grass_ground_dead(col);
        col = mix(col, mix(earth * 0.8, moss, smoothstep(0.35, 0.65, grc_noise(pos.xz, 2.2, vec2(5.0)))), P.rock * 0.9 * turf);
    }
    }
    if (GR_DEBUG) {      // (VIBE_TEST_GROUND_RELIEF=1: worn yellow, mud blue, cracks dark blue, mole hills / burrows magenta, outcrops' collars red, ruts dark)
        col = mix(col, vec3(0.8, 0.7, 0.0), P.worn); col = mix(col, vec3(0.0, 0.3, 0.9), P.plate); col = mix(col, vec3(0.0, 0.0, 0.2), P.crack);
        col = mix(col, vec3(0.8, 0.0, 0.8), max(max(P.heap, P.hole), P.rim)); col = mix(col, vec3(0.9, 0.0, 0.0), P.rock); col = mix(col, vec3(0.2, 0.1, 0.0), P.rut);
    }
    return col;
}
// THE ROCK'S RELIEF ROUND THE EYE (2026-12-12, agent "ground", round 3 - the owner: "rocky places where there is no grass
// much more high detailed ... just like the cobblestone, so we see relief"). Where the ground is rock or scree (the ground
// layers' own rule: terrain_rm_main_ground.glsl "GROUND LAYERS" - rock by the slope, scree in patches in the band between
// turf and rock), the near march of rm_patch_hit (terrain_rm_heightfield.glsl, the cobbles' and loose stones' technique)
// follows the view ray down into the layer's own scanned height map, laid on the slope's plane as the layer is: its ledges,
// cracks and stones get outlines and hide what lies behind them within 9 m, in the share the screen-space displacement
// leaves there (the displacement does a gentler relief further off - gnd_scan_relief); the baked relief shadow shades it.
// rk_march_begin ONCE a pixel: whether and which layer (site.x 0 none, 1 rock, 2 scree), its share (y), its mip (z),
// which of the slope's two planes (w: 0 / 1); rk_march_step at each step: the height (m), one anti-tiled read.
// (A vec4 for the site: the struct types of this file come after terrain_rm_heightfield.glsl, which calls these.)
vec3 g_rk_base = vec3(0.0);
// THE WOOD'S FLOOR ROUND THE EYE (2026-12-30): the same march, down into the scan of its leaves (site.x 3) or needles (4), on its
// drifts. The drifts' height is taken once and carried along its slope.
vec2 g_rk_shift = vec2(0.0);
vec3 g_rk_drift = vec3(0.0);
bool rk_march_begin(vec3 p, vec3 n_pl, float t, out vec4 site) {
    site = vec4(0.0);
    g_rk_base = p;
    if (!GND_LAYERS || !GND_ROCK || t > 9.0) return false;
    {
        vec4  ws = g_mr_site;
        float m = wf_mask(ws);
        if (m > 0.05) {
            if (scene.water_params.x > 0.5 && p.y < scene.water_params.y + 0.3) return false;
            g_rk_shift = wf_shift(wf_copy(p.xz));
            g_rk_drift = litter_drift(p.xz);
            site = vec4(ws.y > 0.0 ? 4.0 : 3.0, m * (1.0 - smoothstep(6.5, 9.0, t)),
                        log2(max(t * 2.0 * scene.viewport.w * kWoodFloorK * float(textureSize(u_normal[kWoodFloor], 0).x), 1.0)), 0.0);
            return true;
        }
    }
    float rockw = 1.0 - smoothstep(0.5, 0.8, n_pl.y);
    if (rockw < 0.05) return false;
    if (scene.water_params.x > 0.5 && p.y < scene.water_params.y + 0.3) return false;
    if (rm_hw_in(p.xz) && rm_hw_ad(p.xz, rm_hw_dh(p.xz).x) < 9.0) return false;
    float sm = rm_scree(p, rockw);          // (the ground's own rule: the stones that stand up are the ones that are painted)
    bool scree = sm > 0.5;
    // (not on steep faces: marched there - 45 - 55 degrees - the relief's risers stretched the scan into streaks and steps,
    //  worse than the displacement alone; seen in the first two tries)
    float share = (scree ? sm : smoothstep(0.15, 0.6, rockw)) * smoothstep(0.58, 0.70, n_pl.y);
    if (share < 0.05) return false;
    vec2 u0, u1; float w1; vec4 k0, k1;
    rm_slope_proj(p, n_pl, u0, u1, w1, k0, k1);
    float sc = scree ? 0.62 : 0.36;
    int   ix = scree ? 43 : 45;
    float lod = log2(max(t * 2.0 * scene.viewport.w * sc * float(textureSize(u_normal[ix], 0).x), 1.0));
    site = vec4(scree ? 2.0 : 1.0, share * (1.0 - smoothstep(6.5, 9.0, t)), lod, w1 > 0.5 ? 1.0 : 0.0);
    return true;
}
float rk_march_step(vec3 q, vec3 n_pl, vec4 site) {
    if (site.x > 2.5) {
        float d = textureLod(u_normal[kWoodFloor + int(site.x > 3.5)], q.xz * kWoodFloorK + g_rk_shift, site.z + 1.0).a;
        float heap = clamp(g_rk_drift.x + dot(g_rk_drift.yz, q.xz - g_rk_base.xz), 0.0, 1.0);
        return ((site.x > 3.5 ? 0.007 : 0.011) * max(d - 0.20, 0.0) / 0.80 + kDriftH * heap) * site.y;
    }
    // (the scan is read where the step stands over the surface, not at the step: on a face's own plane the step's height
    //  slid the scan along the ray - a first try came out in blocks on the steep slope. q is put on the plane through the
    //  march's ground point, which rk_march_begin keeps in g_rk_base.)
    q -= n_pl * dot(q - g_rk_base, n_pl);
    vec2 u0, u1; float w1; vec4 k0, k1;
    rm_slope_proj(q, n_pl, u0, u1, w1, k0, k1);
    bool scree = site.x > 1.5;
    vec2 uv = (site.w > 0.5 ? u1 : u0) * (scree ? 0.62 : 0.36) + (scree ? vec2(2.9, 8.3) : vec2(5.3, 1.7));
    // (a mip coarser than the pixel: the scan's grain marched as it is came out as blocks and steps from pixel to
    //  pixel - the march follows the ledges and stones, the grain stays the light's; 6 cm from 0.3 of the scan's height)
    float lod = site.z + 1.0;
    RmAt A = rm_at(uv, lod);
    float det = rm_at_normal(scree ? 43 : 45, A, lod).a;
    return 0.06 * max(det - 0.30, 0.0) / 0.70 * site.y;      // (the cobbles' depth: 12 cm stretched the risers)
}
#endif
