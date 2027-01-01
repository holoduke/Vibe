// water_surf.glsl - the surf on the sea's beaches (2026-11-27; after the reference game's surf,
// survey notes outside the repo: dev/cd-shaders/survey/SURF.md - its cycle, its four staggered
// fronts and their mask along the coast, the coast distance as the fronts' road; the shoaling,
// breaking, swash and backwash below are ours, the reference does those with its shallow-water
// solver). A front comes in from the surf zone's outer edge, slows as the water gets shallow,
// rises and steepens (shoaling), breaks where the depth is under 1.28 x its height and runs on as
// a bore of white water; at the shoreline it throws a thin sheet of foamy water up the beach
// (the swash), which stops and drains back (the backwash), leaving the sand dark and glossy.
// One function, su_at, for every user: the hit (terrain_raymarch.frag: the sea's search and the
// swash over the sand), the sea's grid (water_grid.vert), the water's shading
// (terrain_rm_main_water.glsl: normal, foam), the wet sand (shore_wet.glsl sw_terrain_band).
// CPU twin (height only): engine/surf_wave.h surf::eta (water_fx.cpp surf_eta) - keep the constants and the clock in step.
// Needs scene_ubo.glsl (tile_noise2, tile_h21). Off with VIBE_NO_SURF=1 (water_wet bit 16384).
#ifndef VIBE_WATER_SURF_GLSL
#define VIBE_WATER_SURF_GLSL

struct SuAt {
    float eta;    // the water's surface over the sea's level (m); the place is under water where eta > z0
    float foam;   // the foam LEFT BEHIND 0..1 (an amount: thick just behind a front, lace and streaks a few metres on)
    float roll;   // 0..1: the white water itself - the breaking crest's line, the bore's tumbling face, the swash's leading edge
    float edge;   // how high up the beach the swash's edge stands now (m over the sea's level; 0 = none)
    float peak;   // the high-water mark of this swash (m): the sand below it is soaked
    float film;   // 0..1: sand the backwash has just left (a film of water draining away over ~4 s)
    float crest;  // 0..1: the back and top of a rising wave (thin water the light comes through: lighter)
    float behind; // metres behind the strongest breaking front, for rolling froth
    float face;   // 0..1: its steep front face, just before it breaks (darker)
};

const float kSuIn    = 11.0;    // s: a front's run from the surf zone's outer edge to the shoreline
const float kSuSwash = 9.0;     // s: the swash's run-up and backwash, to the end of the 20 s cycle
const float kSuUp    = 0.42;    // the share of it the run-up takes
// HOW FAR UP THE SAND a wave of height hv runs (m along the beach; 2026-12-24, the owner at the beach bar: "the water is traveling too
// quickly over the beach part"). It was 6 + 10 hv in 2.4 s: 21 m for a metre and a half of surf, thrown up at 17 m/s. A real sheet leaves the
// shoreline at 3 - 5 m/s, slows all the way up, stands a moment and slides back. CPU twin: surf_wave.h run().
float su_run(float hv) { return 2.5 + 3.6 * hv; }
// (the four fronts of the reference's 20 s cycle all run at every place, 5 s apart - two or three
//  crests in the surf zone at once; the reference's 44 m noise says which of them is the big one here)

bool  su_on()  { return SW_ON(16384); }
// The open sea's wind (environment.cpp sea_wind: a breeze at least).
float su_wind() { return max(scene.water_wind.z, scene.water_sun.z); }
// The height of the waves that reach the surf zone (m): 0.6 of a fully developed sea's
// Hs = 0.21 U^2 / g, x 1.85 for the swell that comes in from further out (2026-12-22: the breakers were lines, not waves; 12-23: x 1.4 was a
// knee-high ripple once a set's factors had been over it): 0.6 .. 2.6 m, 1.53 m in a sea breeze of 7.9 m/s.
float su_h0(float W) { return clamp(0.0245 * W * W, 0.60, 2.6); }
// The surf zone's width (m, out from the shoreline along the distance to the coast).
float su_reach(float W) { return 20.0 + 2.0 * W; }
// EACH WAVE ITS OWN CREST, AND SETS (2026-12-08, agent "water"; the owner at the beach bar: "sometimes waves connect
// suddenly over a wide area. also the sides have a hard border"). A front was one crest along the whole coast, the same
// height everywhere (but for the four fronts' 0.6 - 1 pick), so it rose out of the sea and broke along all its length in
// the same moment, and it ended where the shelf ended. Now each wave - n its cycle, j its front - has
//  - its place in a SET: one wave every 5 s (m = 4 n - j), in groups of seven: three or four big ones, then smaller ones
//    (the swell's groups);
//  - its own CREST along the coast: a value noise of ~90 m cells with an offset of its own, cut at a level its set picks -
//    a set's waves are long crests with few gaps, a lull's short pieces; where a crest ends the wave tapers to 30%
//    over 20 - 40 m, irregularly, instead of stopping;
//  - its own outer edge: the front rises out of the sea 0.8 - 1.2 x the zone's width out, not on one line.
// Along a crest the height now varies, so it breaks first where it is highest (in deeper water: hb = H / 0.78) and the
// break runs along it toward its ends as it comes in - it PEELS, as a wave does on a real beach.
// x: the wave's height factor here (0.165 .. 1.15), y: its outer edge's factor. CPU twin: engine/surf_wave.h wave().
vec2 su_wave(float n, int j, vec2 xz) {
    // Later fronts have smaller phase offsets. This increases by one at
    // each arrival, including the wrap from front zero to front three.
    float m = 4.0 * n - float(j);
    float setk = clamp(0.5 + 0.5 * cos(6.2831853 * m / 7.0) + 0.35 * (tile_h21(vec2(m, 3.0)) - 0.5), 0.0, 1.0);
    vec2  off = vec2(tile_h21(vec2(m, 31.0)), tile_h21(vec2(m, 43.0))) * 97.0;
    float lo = mix(0.58, 0.15, setk);
    float env = smoothstep(lo, lo + 0.30, tile_noise2(xz, 0.011, off));
    return vec2(mix(0.55, 1.15, setk) * mix(0.30, 1.0, env), 0.8 + 0.4 * tile_noise2(xz, 0.017, off.yx + 5.3));
}
// The deep water's limit for the fronts (below) wanders along the coast: x 0.7 .. 1.3 (no straight end where a shelf sinks away).
float su_deep_k(vec2 xz) { return 0.7 + 0.6 * tile_noise2(xz, 0.035, vec2(11.3, 4.1)); }

// THE PLACE'S NUMBERS, once a pixel (2026-12-08): which of the four fronts is the big one here (the reference's 44 m noise,
// drifting with the wind), the phase's jitter (the fronts come in at an angle, not ruled), the deep water's limit, and per
// front j the wave now running (its cycle n by the water's clock scene.water_params.w - every su_at caller passes that same
// clock): its height factor (the pick x its own size x su_wave), the one before it (its swash's soaked mark), its outer edge.
// Worked out here and not in su_at, which the hit's search calls many times a pixel at the same place.
// lobe: how far this strip of beach lets the swash run (2026-12-22: the sheet's edge was a contour line of the sand; a real one
// comes up in lobes some metres wide - beach cusps - with a finer scallop on them). CPU twin: surf_wave.h lobe().
struct SuPl { float pick; float jit; float dk; float lobe; vec4 hv; vec4 hp; vec4 rw; };
// `mark` false: without the wave before (hp), which only the soaked mark on the sand asks for (SuAt peak and film: shore_wet.glsl).
SuPl su_place(vec2 xz, const bool mark) {
    SuPl p;
    p.pick = tile_noise2(xz, 0.0225, scene.water_swell.yz * 0.03);
    // Broad slant plus local arrival differences along an otherwise
    // straight shelf. Both are anchored to the bed, independent of the eye.
    p.jit  = (tile_noise2(xz, 0.021, vec2(3.7)) - 0.5) * 0.25
           + (tile_noise2(xz, 0.082, vec2(6.7, 2.4)) - 0.5) * 0.038
           + (tile_noise2(xz, 0.36, vec2(2.9, 8.3)) - 0.5) * 0.011;      // (the front itself is ragged, by a few tenths of a metre)
    p.lobe = 0.70 + 0.44 * tile_noise2(xz, 0.13, vec2(8.1, 2.7)) + 0.16 * tile_noise2(xz, 0.52, vec2(1.7, 6.9));
    p.dk   = su_deep_k(xz);
    for (int j = 0; j < 4; ++j) {
        float c = (float(j) + 0.5) * 0.25;
        // (every front runs everywhere; the one the noise picks here at full height, the others at 0.6 -
        //  so the crests rise and fall along the coast and no front ends in a cut)
        float msk = 0.6 + 0.4 * (1.0 - smoothstep(0.03, 0.25, abs(p.pick - c)));
        float n = floor(0.05 * scene.water_params.w + p.jit + c);
        vec2  wv = su_wave(n, j, xz);
        p.hv[j] = msk * (0.75 + 0.5 * tile_h21(vec2(n, float(j) + 17.0))) * wv.x;
        p.hp[j] = mark ? msk * (0.75 + 0.5 * tile_h21(vec2(n - 1.0, float(j) + 17.0))) * su_wave(n - 1.0, j, xz).x : 0.0;
        p.rw[j] = wv.y;
    }
    return p;
}

// How high a wave of height hv runs up a beach of slope b (m): 1.1 x its height, but on a flat beach no further than su_run metres up
// the sand. A bank steeper than sand can lie is no beach: it throws the wave back, and only its foot is washed (2027-01-01: the sheet
// climbed a harbour's bank two metres up, a white wall along the water). CPU twin: engine/surf_wave.h run_up.
float su_run_up(float hv, float b) { return min(1.1 * hv, b * su_run(hv)) * mix(1.0, 0.20, smoothstep(0.35, 0.85, b)); }
// The highest the swash's sheet can reach at this moment (m over the sea), on a beach no steeper than b: su_at's `ze` over its four
// fronts (keep in step). For whoever wants to know that a place is dry before asking for the bed's height.
float su_sheet_top(float b, float t, SuPl pl, float W) {
    float H0 = su_h0(W), top = 0.0;
    for (int j = 0; j < 4; ++j) {
        float tau = 20.0 * fract(0.05 * t + pl.jit + (float(j) + 0.5) * 0.25);
        if (tau < kSuIn) continue;
        float v = (tau - kSuIn) / kSuSwash, hv = H0 * pl.hv[j];
        float a = v < kSuUp ? 1.0 - v / kSuUp : (v - kSuUp) / (1.0 - kSuUp);
        top = max(top, min(1.1 * hv, b * su_run(hv)) * pl.lobe * (1.0 - a * a));
    }
    return top;
}

// Time since the receding edge crossed z, from the inverse of the
// parabolic backwash below. Called for the current and previous cycle.
float su_film(float z, float high, float age) {
    float passed = kSuSwash * (kSuUp + (1.0 - kSuUp) * sqrt(clamp(1.0 - z / max(high, 1e-3), 0.0, 1.0)));
    return (1.0 - smoothstep(0.0, 4.0, age - passed)) * smoothstep(0.0, 0.025, high - z);
}
// z0 is bed height over sea level (m), beta is the magnitude of its
// gradient. Use the same water clock t for su_place and su_at.
SuAt su_at(float z0, float beta, float t, SuPl pl, float W) {
    SuAt s;
    s.eta = 0.0; s.foam = 0.0; s.roll = 0.0; s.edge = 0.0; s.peak = 0.0; s.film = 0.0; s.crest = 0.0; s.face = 0.0; s.behind = 0.0;
    float H0 = su_h0(W), R = su_reach(W);
    float b = max(beta, 0.004);
    float D = -z0 / b;                 // the distance to the coast (m; < 0 up the beach)
    float h = max(-z0, 0.0);           // the depth
    if (D > 1.2 * R + 12.0) return s;
    // (2026-12-07: NO FRONTS IN DEEP WATER - a wave shoals and breaks where the water is a few of its heights deep. The surf zone
    //  is found by depth / slope, and where the bed bends - a beach's shelf, a steep coast - that put fronts over 10 - 50 m of water,
    //  in rings along the bend. Faded out from 3 H0 + 1 to 6 H0 + 2 m down. CPU twin: engine/surf_wave.h)
    // (2026-12-08: the limit wanders along the coast - su_deep_k)
    float kd = 1.0 - smoothstep((3.0 * H0 + 1.0) * pl.dk, (6.0 * H0 + 2.0) * pl.dk, h);
    if (kd <= 0.0) return s;
    for (int j = 0; j < 4; ++j) {
        float c = (float(j) + 0.5) * 0.25;
        float cyc = 0.05 * t + pl.jit + c;
        float n = floor(cyc);
        float tau = 20.0 * (cyc - n);
        // (each wave of a set its own height; 2026-12-08: and its own crest along the coast, su_wave)
        float hv = H0 * pl.hv[j];
        float ws = smoothstep(0.055, 0.30, hv);       // (a small wave - a crest's tapering end, a lull's - breaks with little white)
        float Rw = R * pl.rw[j];
        // its run-up (m, vertically): 1.1 x the wave's height, but on a flat beach no further than
        // su_run metres up the sand (friction and the sand drinking it stop it there)
        float Rv = su_run_up(hv, b) * pl.lobe;
        // A bore still has a trailing shoulder as the leading sheet runs up
        // the beach. Blend it out instead of dropping the whole wave at once.
        if (tau < kSuIn + 1.6) {
            // THE FRONT COMES IN: D_f = R (1 - u)^2 - its speed goes as sqrt(distance), i.e. as
            // sqrt(g h) on an even slope: it slows as the water gets shallow.
            float u = min(tau / kSuIn, 1.0);
            float Df = Rw * (1.0 - u) * (1.0 - u);
            float d = D - Df;                                      // metres behind the front (+ seaward)
            // (the swash before this one: its mark stays soaked and dries as this front comes in)
            float hp = H0 * pl.hp[j];
            float last = su_run_up(hp, b) * pl.lobe;
            s.peak = max(s.peak, last * (1.0 - u));
            // The last backwash can still be draining when its clock wraps.
            if (tau < 3.0 && z0 > -0.3 && z0 < last)
                s.film = max(s.film, su_film(z0, last, tau + 20.0 - kSuIn));
            if (h > 0.0 && d >= -6.0 && d <= 26.0) {
                float k_in = (1.0 - smoothstep(0.8 * Rw, Rw, Df)) *
                             (1.0 - smoothstep(kSuIn, kSuIn + 1.6, tau));               // (it rises out of the sea at the zone's edge)
                // shoaling (Green's law, from a depth of 3 x its height in)
                float Hs = hv * clamp(pow(3.0 * hv / max(h, 0.05), 0.25), 1.0, 1.5);
                float hb = Hs / 0.78;                                  // the depth it breaks at
                float bk = (1.0 - smoothstep(0.85 * hb, 1.15 * hb, h));        // 0: a rising wave, 1: broken (a bore of white water)
                float sp = smoothstep(0.45, 1.0, hb / max(h, 0.01));   // how near the break: its face steepens
                float wb = clamp(1.0 + 1.2 * h, 1.0, 5.0), wf = wb * mix(0.9, 0.16, sp);
                float yu = exp(-(d * d) / (d >= 0.0 ? wb * wb : wf * wf));
                float lt = clamp(0.8 + 1.5 * h, 0.8, 3.0);
                // A rounded lip and a short, steep windward face. The finite
                // rise spans several water-grid samples, even at grazing angles.
                float yb = smoothstep(-0.15, 0.32, d) * exp(-max(d - 0.22, 0.0) / lt);     // the bore: a step of white water, a tail behind
                // The turbulent bore carries water into the shallows even
                // where a gravity wave would be limited by the local depth.
                float head = min(0.24, 0.30 * hv) * smoothstep(0.0, 0.13, h);
                float Hc = mix(Hs, min(Hs, max(head, h * (0.55 + 0.23 * h / hb))), bk);
                s.eta = max(s.eta, k_in * Hc * mix(yu, yb, bk));
                float big = k_in * smoothstep(0.1, 0.5, Hc);
                s.crest = max(s.crest, big * (1.0 - bk) * (d >= 0.0 ? yu : 0.4 * yu));
                s.face  = max(s.face,  big * (1.0 - bk) * sp * (d < 0.0 ? yu : 0.0));
                // WHITE WATER (2026-12-03, sea round 3; it was one amount: a band of 1 held for 1.5 - 3 m behind the
                // front and a tail of 0.5 over 8 m - with four fronts in the zone a broad white belt, the bore one
                // plate). Two things now. The ROLL: the crest's thin line as it spills (0.7 m), and once broken the
                // tumbling face and top of the bore, 0.62 - 1.34 m. The FOAM it leaves: thick right behind the roll,
                // a third of that 3 m on, a trace at 8 m - an amount the shading turns into lace and streaks.
                float fw = 0.80 + 1.05 * min(h, 1.2);      // (12-23: a third deeper - the roll was a white line)
                float rl = smoothstep(0.7, 1.0, hb / max(h, 0.01)) * (1.0 - bk) * (1.0 - smoothstep(0.15, 0.55, abs(d)))
                         + bk * (1.0 - smoothstep(0.35 * fw, fw, d)) * smoothstep(-0.18, -0.05, d);      // (from the foot of its face: the face ahead of the white was a clear strip with dots along it)
                float f = bk * (d >= 0.0 ? smoothstep(0.0, 0.3, d) * (0.72 * exp(-d / 3.2) + 0.32 * exp(-d / 12.0)) * (1.0 - smoothstep(17.0, 26.0, d)) : 0.0);
                // (2026-12-22: its white thins with its height as the depth runs out - it was whole down to depth 0 and nothing on
                //  the sand beside it: a straight seam along the still sea's level. The sheet's own foam takes over there.)
                float shoal = smoothstep(0.0, 0.13, h);
                float roll = k_in * ws * min(rl, 1.0) * shoal;
                if (roll > s.roll) { s.roll = roll; s.behind = d; }
                s.foam = max(s.foam, k_in * ws * min(f, 1.0) * shoal);
            }
        }
        if (tau >= kSuIn) {
            // THE SWASH: the bore, reaching the shoreline, throws a sheet up the beach - up fast and
            // slowing (thrown up the slope), then back down faster and faster (the backwash).
            float v = (tau - kSuIn) / kSuSwash;                    // 0..1 the swash, > 1 calm
            float ze = 0.0;
            if (v < kSuUp)    { float a = 1.0 - v / kSuUp; ze = Rv * (1.0 - a * a); }
            else if (v < 1.0) { float a = (v - kSuUp) / (1.0 - kSuUp); ze = Rv * (1.0 - a * a); }
            s.edge = max(s.edge, ze);
            s.peak = max(s.peak, v < kSuUp ? ze : Rv);
            if (ze > 0.0 && z0 < ze && z0 > -0.5) {      // (from half a metre deep up to its edge)
                // the sheet: thicker toward the sea, a few cm at the edge, thinning as it drains
                float th = min(mix(0.28, 0.12, clamp((v - kSuUp) / (1.0 - kSuUp), 0.0, 1.0)) * (ze - max(z0, 0.0)), 0.18);
                // The leading hump spends its momentum as the sheet climbs.
                // Keep its nose at zero thickness and the backwash flat.
                float xe = (ze - z0) / b;
                float push = smoothstep(0.0, 0.035, v) * (1.0 - smoothstep(0.05, 0.46, v));
                th += min(0.16, 0.22 * hv) * push * smoothstep(0.0, 0.30, xe) * (1.0 - smoothstep(0.30, 1.45, xe));
                float y = z0 >= 0.0 ? z0 + th : th * clamp(1.0 + z0 / 0.5, 0.0, 1.0);
                s.eta = max(s.eta, y);                          // metres behind its edge
                // (2026-12-03, sea round 3: the sheet is thin water the sand shows through. A roll of foam at its
                //  edge widens as the sheet runs up and carries little on its return. Behind it foam that thins within
                //  metres - 0.36 at the roll, 0.15 three metres back - and thins again as the sheet drains: lace,
                //  then streaks, then wet sand. It was a 1 m roll and 0.55 over the whole sheet.)
                float rl = mix(1.0, 0.55, smoothstep(kSuUp - 0.12, kSuUp, v)) * (1.0 - smoothstep(kSuUp, 0.85, v)) * (1.0 - smoothstep(0.15, 0.38 + 0.49 * push, xe));
                float f = mix(0.36, 0.08, smoothstep(0.05, 0.8, v)) * (0.30 + 0.70 * exp(-xe / 2.5));
                float wsw = mix(0.4, 1.0, ws);
                float roll = wsw * rl * clamp(1.0 + z0 / 0.5, 0.0, 1.0);
                if (roll > s.roll) { s.roll = roll; s.behind = xe; }
                s.foam = max(s.foam, wsw * f * clamp(1.0 + z0 / 0.5, 0.0, 1.0));
            }
            // sand the backwash has just left: soaked, with a film draining away over ~4 s
            // (2026-12-22: down past the sea's level too - sand that stands a hair over its smoothed bed there is bare between
            //  two waves, and it was dull below that contour and wet above it: a straight line along the beach)
            if (v > kSuUp && (z0 >= ze || v >= 1.0) && z0 > -0.3 && z0 < Rv) {
                s.film = max(s.film, su_film(z0, Rv, tau - kSuIn));
            }
        }
    }
    s.eta *= kd; s.foam *= kd; s.roll *= kd; s.crest *= kd; s.face *= kd;
    return s;
}


#endif
