// water_course.glsl - water above the sea: the streams (CPU twin: src/engine/water_course.cpp -
// keep the two in step). Their points come from the scene block (scene_ubo.glsl stream_*):
// x, z, the water surface, the channel's half width (negative: a STEP ends at this point); the
// courses one after the other, each its own range of points and boxes (stream_crange; the lines
// themselves: levels/city/world/home.streams).
// Along a segment the surface runs evenly, or - for a step - lies level (the pool) and drops at
// the lower end, its lip wandering up and down the stream across the width (wc_n1 of the
// distance across). Included by terrain_rm_noise_road.glsl (after scene_ubo.glsl) and cube.frag.

struct WcAt {
    bool  on;       // within the carve's reach (40 m)
    float dist;     // m from the centre line
    float surf;     // the water surface here
    float hw;       // the channel's half width
    float depth;    // its depth under the surface
    float slope;    // the surface's fall per metre downstream
    float f;        // 0 at the spring .. 1 at the mouth (by points)
    vec2  dir;      // the way it flows
    float lat;      // m across from the centre line (left of the flow > 0)
    float seg;      // segment + how far along it
    float relief;   // how much wave displacement remains across the join with a fall
    float foot;     // 0..1: in the boiling pool at a step's foot
    float drop;     // the height of the step this segment ends in (0: a run)
    float sslope;   // the run's slope smoothed across the points (for shading: no line where a pool meets a sheet)
    float seam;     // how far (in the reach key) the next segment's region begins: two reaches of the course side by side (a bend doubling back)
    float surf1, surf2;     // ... this segment's own surface and that one's, before they are blended (the bank between them: wc_stream_carve)
    // THE PATTERNS' FRAME, smooth across the joints (2026-11-28, the owner's crease across the pool from the fall's
    // foot - VIBE_RM_SKIP=134217728 showed it on a segment boundary): `seg` x 8 and `lat` belong to the segment that
    // holds the point and jumped where that changed - the carried streaks and ripples were cut along a line. Here,
    // within a few metres of each joint, the two segments' frames (each line carried on past the joint) and their
    // directions are blended: fx metres down (8 a segment, as before), fy metres across, fdir the way it flows.
    float fx, fy;
    vec2  fdir;
    float reach;    // how far from the line its course shapes the ground (40 m; a river more)
    float bend;     // a RIVER's bend here, -1 .. 1 (> 0: it turns toward +lat); a brook: 0
    float ramp;     // a river's valley level: smooth over the falls, never under surf (water_course.h At.ramp)
    float sseg;     // a river's seg, blended where segments' regions meet (water_course.h At.sseg)
    float open;     // 0 on the line where another reach's valley meets this one's, 1 from 25 m off it
    bool  big;      // a river (water_course.h Run::big)
    float bank;     // a brook's half width at the bed on this side (the banks wander), blended where segments meet as surf is
    float key;      // m past the reach the water can have (< 0: within it): the measure the segments are chosen by
    ivec2 rng;      // the points of the course this is on: first, last (its mouth: stream_pts[rng.y])
    float tight, broad;     // a river's narrow passage / gravel flat, 0 .. 1 (water_course.h At.tight, At.broad)
    float pool;       // 1 where it is pools and ledges (water_course.h At::pool)
};

// The course holding point k: its first and last point (water_course.cpp run_of).
ivec2 wc_range(int k) {
    int nc = int(scene.stream_info.w + 0.5);
    for (int c = 0; c < nc; ++c) {
        ivec2 r = ivec2(scene.stream_crange[c].xy + 0.5);
        if (k >= r.x && k <= r.y) return r;
    }
    return ivec2(0, max(int(scene.stream_info.x + 0.5) - 1, 0));
}

// 1D value noise from an integer hash (water_course.cpp n1: the same bits).
float wc_h1(int i) {
    uint v = uint(i) * 0x9E3779B1u;
    v ^= v >> 15; v *= 0x85EBCA6Bu; v ^= v >> 13;
    return float(v >> 8) * (1.0 / 16777216.0);
}
float wc_n1(float x) {
    float fl = floor(x), f = x - fl;
    int i = int(fl);
    float u = f * f * (3.0 - 2.0 * f);
    uvec2 v = uvec2(uint(i), uint(i + 1)) * 0x9E3779B1u;      // (wc_h1 of both ends)
    v ^= v >> 15; v *= 0x85EBCA6Bu; v ^= v >> 13;
    vec2 h = vec2(v >> 8) * (1.0 / 16777216.0);
    return mix(h.x, h.y, u);
}

// The same over a plane (water_course.cpp n2).
float wc_n2(vec2 p) {
    vec2 fl = floor(p), f = p - fl;
    f = f * f * (3.0 - 2.0 * f);
    int i = int(fl.x) + 4099 * int(fl.y);
    uvec4 v = uvec4(uint(i), uint(i + 1), uint(i + 4099), uint(i + 4100)) * 0x9E3779B1u;
    v ^= v >> 15; v *= 0x85EBCA6Bu; v ^= v >> 13;
    vec4 h = vec4(v >> 8) * (1.0 / 16777216.0);
    vec2 r = mix(h.xz, h.yw, f.x);
    return mix(r.x, r.y, f.y);
}

// wc_n1 of four places at once.
vec4 wc_n4(vec4 x) {
    vec4 fl = floor(x), f = x - fl, u = f * f * (3.0 - 2.0 * f);
    uvec4 v = uvec4(ivec4(fl)) * 0x9E3779B1u, w = v + 0x9E3779B1u;      // (the next whole number's: one step of the factor on)
    v ^= v >> 15; v *= 0x85EBCA6Bu; v ^= v >> 13;
    w ^= w >> 15; w *= 0x85EBCA6Bu; w ^= w >> 13;
    return mix(vec4(v >> 8) * (1.0 / 16777216.0), vec4(w >> 8) * (1.0 / 16777216.0), u);
}

// The channel's depth at point k (water_course.cpp depth_pt): deep in pools and runs, a thin
// sheet (0.22 m) where the water runs down steep ground.
float wc_seg_slope(int j, ivec2 R) {
    if (j < R.x || j >= R.y) return 0.0;
    if (scene.stream_pts[j + 1].w < 0.0) return 0.0;
    return (scene.stream_pts[j].z - scene.stream_pts[j + 1].z) / max(distance(scene.stream_pts[j].xy, scene.stream_pts[j + 1].xy), 1e-3);
}
// The course at segment k, u along it: its slope (the steepest of it and its neighbours, along it) and its depth (water_course.cpp
// seg_slope, depth_pt). Both go by the same two slopes, the steeper at either end - worked out once.
vec2 wc_slope_depth(int k, float u, ivec2 R, vec2 dl) {
    float s0 = wc_seg_slope(k, R);
    vec2 s = max(vec2(s0), vec2(wc_seg_slope(k - 1, R), wc_seg_slope(k + 1, R)));
    vec2 d = mix(mix(vec2(dl.x), vec2(dl.y), (vec2(k, k + 1) - float(R.x)) / float(max(R.y - R.x, 1))), vec2(min(0.38, dl.x)), smoothstep(vec2(0.06), vec2(0.12), s));
    return vec2(mix(s.x, s.y, u), mix(d.x, d.y, u));
}

// The boiling pool at a step's foot along segment k at u (the first metres after a step; it fades out
// before its segment ends: the next segment has none, and on a short one the churn, foam and cloud
// stopped in a straight line - the owner's hard border below the fall). water_course.cpp seg_foot.
float wc_seg_foot(int k, float u, ivec2 R) {
    if (k <= R.x || scene.stream_pts[k].w >= 0.0) return 0.0;
    vec4 P0 = scene.stream_pts[k];
    float L = distance(P0.xy, scene.stream_pts[k + 1].xy);
    return exp(-u * L / 4.0) * smoothstep(0.0, 1.2, u * L) * min((scene.stream_pts[k - 1].z - P0.z) / 1.2, 1.0) * (1.0 - smoothstep(max(L - 2.5, 0.5), L, u * L));
}

// A step's face along segment k (L long, dropping `drop`) for the point `lat` across it (hw: the half
// width at the lip): where the face begins (a, m along) and how long it is (fl). (2026-11-28, the
// owner: "the waterfalls are often a very straight line where they go down - make them bend nicely".
// The lip was a line straight across the width, wandering 0.9 m; now as a real fall's: set back in
// the middle (a horseshoe - the lip wears back fastest where most water goes over), wandering at two
// sizes, and the water arcs out further in some tongues than in others (fl varies across). Kept
// inside the segment: a + fl <= L, or the surface would jump at its end. water_course.cpp fall_lip.)
// A RIVER's (hw over 7 m): slantwise across, wandering by metres, part plunge and part chute - water_course.cpp fall_lip, where
// the reasons are; its noises go by the segment's place in its own course (kj).
// sag: how far the water has sunk where it goes over - the notches in its edge (water_course.cpp lip_dip).
void wc_fall_lip(int k, float lat, float hw, float drop, float L, out float a, out float fl, out float sag) {
    bool big = hw > 7.0;
    float kj = big ? float(k - wc_range(k).x) : float(k);
    vec4 n = wc_n4(big ? vec4(lat * 0.13 + kj * 9.1, lat * 0.9 + kj * 5.3, lat * 0.15 + kj * 3.17, lat * 0.55 + kj * 7.1)
                       : vec4(lat * 0.85 + kj * 2.3, lat * 1.4 + kj * 5.3, lat * 0.6 + kj * 3.17, lat * 1.9 + kj * 7.1));
    if (big) {
        float x = clamp(lat / hw, -1.0, 1.0);
        float chute = smoothstep(0.46, 0.70, n.x);
        fl = mix(clamp(0.30 * drop, 0.6, 1.2) * mix(0.75, 1.3, n.y), min(0.34 * L, 1.0 + 2.2 * drop), chute);
        float diag = 2.0 * wc_n1(kj * 3.77 + 0.5) - 1.0;
        a = L * (0.46 + 0.20 * diag * x - 0.10 * (1.0 - x * x) + 0.26 * (n.z - 0.5)) + 2.2 * (n.w - 0.5);
        a = clamp(a, 0.5, max(L - fl - 1.0, 0.5));
        sag = drop > 1.2 ? min(0.16 * drop, 0.6) * smoothstep(0.25, 0.75, wc_n1(lat * 0.36 + kj * 2.3)) : 0.0;
        return;
    }
    sag = drop > 1.2 ? min(0.16 * drop, 0.45) * smoothstep(0.25, 0.75, n.x) : 0.0;
    fl = min(drop > 1.2 ? clamp(0.35 * drop, 0.6, 1.3) : clamp(drop * 0.5, 0.4, 2.0), 0.6 * L);
    fl *= mix(0.75, 1.3, n.y);
    fl = min(fl, 0.6 * L);
    float shift = 1.3 * (n.z - 0.5) * 2.0 + 0.45 * (n.w - 0.5) * 2.0;
    float x = clamp(lat / max(hw, 0.5), -1.0, 1.0);
    float hs = min(0.25 * L, 0.5 + 0.3 * drop) * (1.0 - x * x);
    a = clamp(L - fl - 0.9 + shift - hs, 0.5, max(L - fl - 0.02, 0.5));
}
void wc_fall_lip(int k, float lat, float hw, float drop, float L, out float a, out float fl) { float sag; wc_fall_lip(k, lat, hw, drop, L, a, fl, sag); }
// The face's shape, 0..1 down it at t (and its slope per unit t): a real fall (over 1.2 m) leaves its
// lip level and plunges, easing a little into the pool (1.6 t^2 - 0.6 t^3: it no longer meets the pool
// at its steepest, a hard crease); a small step is the S of a cascade.
float wc_fall_shape(float drop, float t, out float dshape) {
    if (drop > 1.2) { dshape = 3.2 * t - 1.8 * t * t; return t * t * (1.6 - 0.6 * t); }
    dshape = 6.0 * t * (1.0 - t);
    return t * t * (3.0 - 2.0 * t);
}

// A river's chute: a stair of ledges (water_course.cpp cascade, chute_of: the reasons are there - keep in step).
// At three places `t` down it at once: two of its three noises are the same for all.
vec3 wc_cascade(float drop, vec3 t, float lat, float kj) {
    float n = clamp(floor(drop / 1.5 + 0.5) + 1.0, 2.0, 5.0);
    vec4 b = wc_n4(vec4(lat * 0.63 + 1.7 * t + kj * 6.1, lat * 0.42 + kj * 4.7));
    vec3 v = t * n + 3.4 * b.w + 1.1 * wc_n1(lat * 1.25 + kj * 2.9), r = v - floor(v);
    vec3 k = smoothstep(0.0, 0.22, t) * (1.0 - smoothstep(0.78, 1.0, t)) * 0.50 * smoothstep(2.0, 3.4, drop) * smoothstep(0.30, 0.62, b.xyz);
    return t + k * (r * r * r * (r * (6.0 * r - 15.0) + 10.0) - r) / n;
}
// The face's shape with it: hw the half width at the fall, fl its length; the slope per unit t in ds.
float wc_face_shape(int k, float hw, float drop, float fl, float t, float lat, out float ds) {
    float y = wc_fall_shape(drop, t, ds);
    float ck = hw > 7.0 && drop > 1.2 ? smoothstep(1.8, 3.2, fl) : 0.0;
    if (ck <= 0.0) return y;
    float kj = float(k - wc_range(k).x), t0 = max(t - 0.01, 0.0), t1 = min(t + 0.01, 1.0);
    vec3 c = wc_cascade(drop, vec3(t, t0, t1), lat, kj);
    if (t > 0.0 && t < 1.0) ds = mix(ds, max((c.z - c.y) / (t1 - t0), 0.5), ck);
    return mix(y, c.x, ck);
}

// How far along a step's segment k the point wp is (m), measured to the plane through its foot joint along
// the joint's bisector - not by the projection on the segment. (2026-11-28: where the course bends at the
// step, a point beside the pool, on the bend's outer side, projected onto the face's segment AHEAD of its
// lip; the seam's blend took half that lip-level water in, and with the lip's wander across the width the
// pool stood up in a row of glassy peaks in front of the sheet. Measured to the bisector, both segments
// agree on which side of the step a point lies, and the face line turns with the bend.) water_course.cpp
// fall_x, the same.
float wc_fall_x(int k, vec2 wp, float u, float L, ivec2 R) {
    if (k + 2 > R.y) return u * L;
    vec2 P1 = scene.stream_pts[k + 1].xy;
    vec2 da = normalize(P1 - scene.stream_pts[k].xy + vec2(1e-6, 0.0)), db = normalize(scene.stream_pts[k + 2].xy - P1 + vec2(1e-6, 0.0));
    vec2 bis = normalize(da + db + vec2(1e-5, 0.0));
    return clamp(L + dot(wp - P1, bis) / max(dot(bis, da), 0.5), 0.0, L);
}
// THE WATER DRAWS OUT SMOOTH AT A LIP (2026-12-22): over its last metre before a step, and on the step's face, the surface
// has no relief of its own - humps and waves there were stretched down the steep face into a row of spikes and teeth.
// It comes back over the first 0.9 m past the foot. x along the segment, a where the face begins, fl its length. water_course.cpp seg_surface, the same.
float wc_lip_calm(float x, float a, float fl) { return x < a ? smoothstep(0.05, 1.1, a - x) : smoothstep(0.0, 0.9, x - a - fl); }
// The surface along segment k at u for the point wp (the lip of a step wanders with wp's distance across)
// (a real fall drops nearly sheer: water_course.cpp). `slope`: the surface's there, `fall`: a step's drop, 0 where there is none.
float wc_seg_surf(int k, float u, vec2 wp, out float relief, out float slope, out float fall) {
    relief = 1.0; fall = 0.0;
    ivec2 R = wc_range(k);
    vec4 P0 = scene.stream_pts[k], P1 = scene.stream_pts[k + 1];
    float L = distance(P0.xy, P1.xy);
    vec2 dir = (P1.xy - P0.xy) / max(L, 1e-4);
    float lat = dot(wp - P0.xy, vec2(-dir.y, dir.x));
    float drop = P0.z - P1.z;
    if (P1.w < 0.0 && drop > 0.05) {
        float a, fl, sag, ds;
        wc_fall_lip(k, lat, abs(P1.w), drop, L, a, fl, sag);
        float x = wc_fall_x(k, wp, u, L, R), t = clamp((x - a) / fl, 0.0, 1.0);
        float fs = wc_face_shape(k, abs(P1.w), drop, fl, t, lat, ds);
        float y = P0.z - drop * fs;
        if (sag > 0.0) y -= sag * (1.0 - fs) * smoothstep(a - min(abs(P1.w) > 7.0 ? 2.5 : 1.5, a), a, x);
        if (drop > 1.2) ds *= 1.0 - smoothstep(0.0, abs(P1.w) > 7.0 ? 0.8 : 0.45, x - a - fl);      // (water_course.cpp seg_surface: the pool below a fall's face is level)
        slope = drop * ds / fl; fall = drop;
        relief = (1.0 - smoothstep(0.3, 0.8, slope)) * wc_lip_calm(x, a, fl);
        return y;
    }
    slope = drop / max(L, 1e-3);
    return P0.z - drop * u;
}
float wc_seg_surf(int k, float u, vec2 wp, out float relief) { float slope, fall; return wc_seg_surf(k, u, wp, relief, slope, fall); }

// The boil below a river's fall, from where its face lands on into the next segment (water_course.cpp river_foot).
float wc_river_foot(int k, float u, vec2 wp, ivec2 R) {
    float best = 0.0;
    vec2 A0 = scene.stream_pts[k].xy, ab = scene.stream_pts[k + 1].xy - A0;
    float L = max(length(ab), 1e-3), lat = dot(wp - A0, vec2(-ab.y, ab.x)) / L;
    for (int j = 0; j < 2; ++j) {
        int f = k - j;
        if (f < R.x || f >= R.y || scene.stream_pts[f + 1].w >= 0.0) continue;
        float drop = scene.stream_pts[f].z - scene.stream_pts[f + 1].z;
        if (drop <= 0.05) continue;
        float Lf = j == 0 ? L : distance(scene.stream_pts[f].xy, scene.stream_pts[f + 1].xy);
        float a, fl;
        wc_fall_lip(f, lat, abs(scene.stream_pts[f + 1].w), drop, Lf, a, fl);
        float d = (j == 0 ? wc_fall_x(f, wp, u, L, R) : Lf + u * L) - a - fl;
        float end = Lf - a - fl + (j == 0 ? 30.0 : L);
        best = max(best, exp(-max(d, 0.0) / 9.0) * smoothstep(0.0, 1.2, d) * min(drop / 1.6, 1.0) * (1.0 - smoothstep(end - 8.0, end, d)));
    }
    return best;
}
float wc_foot_at(int k, float u, vec2 wp, ivec2 R, bool big) { return big ? wc_river_foot(k, u, wp, R) : wc_seg_foot(k, u, R); }

// How hard a river turns at point k (water_course.cpp bend_pt).
float wc_bend_pt(int k, ivec2 R) {
    if (k <= R.x || k >= R.y) return 0.0;
    vec2 a = scene.stream_pts[k].xy - scene.stream_pts[k - 1].xy, b = scene.stream_pts[k + 1].xy - scene.stream_pts[k].xy;
    float la = max(length(a), 1e-3), lb = max(length(b), 1e-3);
    return clamp(120.0 * (a.x * b.y - a.y * b.x) / (la * lb) / (0.5 * (la + lb)), -1.0, 1.0);
}

#ifdef RM_ONE_COPY
#define WC_ONE_COPY RM_ONE_COPY
#else
#define WC_ONE_COPY
#endif
// WHERE THE WATER CAN STAND ROUND THE EYE (engine/stream_near.h, the twin - KEEP IN STEP): 0 = none in this cell of 8 m, else how
// high at most (wc_near_top) and the few segments that matter to a wet place there. Outside the cells: anything, anywhere.
const float kWcPastBrook = 4.0, kWcPastRiver = 14.0;
uint wc_near_cell(vec2 p) {
    vec2 c = (p - scene.stream_near.xy) * scene.stream_near.z;
    if (scene.stream_near.w < 0.5 || any(lessThan(c, vec2(0.0))) || any(greaterThanEqual(c, vec2(32.0)))) return 0xfffe0000u;
    int i = int(c.y) * 32 + int(c.x);
    return scene.stream_cells[i >> 2][i & 3];
}
float wc_near_top(uint cell) { return float(cell >> 17) / 32.0; }
// (wet: only a place the water can reach is asked for - past it the answer is "none")
WcAt wc_stream_at(vec2 wp, uint cell, bool wet) {
    WcAt r;
    r.reach = 40.0; r.bend = 0.0; r.ramp = 0.0; r.sseg = 0.0; r.open = 1.0; r.big = false;
    r.on = false; r.dist = 1e9; r.surf = 0.0; r.hw = 0.0; r.depth = 0.0; r.slope = 0.0; r.f = 0.0; r.dir = vec2(1.0, 0.0);
    r.lat = 0.0; r.relief = 1.0; r.seg = 0.0; r.foot = 0.0; r.drop = 0.0; r.sslope = 0.0; r.seam = 1e9; r.surf1 = 0.0; r.surf2 = 0.0; r.fx = 0.0; r.fy = 0.0; r.fdir = vec2(1.0, 0.0);
    r.rng = ivec2(0); r.key = 0.0; r.bank = 0.0; r.tight = 0.0; r.broad = 0.0; r.pool = 0.0;
    int n = int(scene.stream_info.x + 0.5);
    if (n < 2) return r;
    float best = 1e18, bu = 0.0, bkey = 1e18, near2 = 1e18;      // (near2: to the nearest segment, whichever holds wp)
    int bk = -1, bc = 0;
    float bkey2 = 1e18, bu2 = 0.0;      // (the runner-up: the surface is blended with it near the seam)
    int bk2 = -1;
    float bkey4 = 1e18;                 // (the fourth's key: the blend's width ends there)
    float bkey3 = 1e18, bu3 = 0.0;      // (and the third: where the runner-up is the next segment of the same reach, this may be the other reach across a bend)
    int bk3 = -1;
    float wkey = 1e18, wu = 0.0, okey = 1e18, ou = 0.0; int wk = -1, ok = -1;      // (the nearest of ANOTHER course: two valleys side by side, water_course.cpp at())
    // The segment that holds wp is the one wp lies DEEPEST inside the reach of (its distance less
    // an estimate of its reach: the half width, the depth's bank, the margin - water_course.cpp at,
    // keep in step), not merely the nearest: where two segments' nearest regions met (a bend, the
    // course doubling back) the nearest one's reach could end while the other's water stood there,
    // and the water was cut along the straight line between the regions (the owner's straight edge
    // by the rapid). VIBE_NO_STREAM_SEAM_FIX=1 (water_wet bit 256): the nearest, as before.
    bool reach_pick = (scene.water_wet.flags & 256) != 0;
    // (course by course, its own box first: away from every course a point costs one test a course)
    int nc = int(scene.stream_info.w + 0.5);
#ifndef WC_NO_REACH
    // The cell's own few segments first. A place past the water's reach may have nearer ones: then all of them after all.
    int lk = int((cell >> 3) & 1023u), ln = reach_pick ? int((cell >> 13) & 15u) : 0, lc = int(cell & 7u);
    if (ln > 0) {
        float dl0 = scene.stream_cdepth[lc].x, dl1 = scene.stream_cdepth[lc].y;
        int   cf = int(scene.stream_crange[lc].x + 0.5);
        float inv_n = 1.0 / float(max(int(scene.stream_crange[lc].y + 0.5) - cf, 1));
        for (int k = lk; k < lk + ln; ++k) {
            vec4  a = scene.stream_pts[k], b = scene.stream_pts[k + 1];
            vec2  ab = b.xy - a.xy;
            float u = clamp(dot(wp - a.xy, ab) / max(dot(ab, ab), 1e-6), 0.0, 1.0);
            vec2  dv = wp - (a.xy + ab * u);
            float d2 = dot(dv, dv);
            near2 = min(near2, d2);
            float key = sqrt(d2) - (mix(abs(a.w), abs(b.w), u) + 1.18 * mix(dl0, dl1, (float(k - cf) + u) * inv_n) + 0.35);
            if (key < bkey) { bkey4 = bkey3; bkey3 = bkey2; bk3 = bk2; bu3 = bu2; bkey2 = bkey; bk2 = bk; bu2 = bu; bkey = key; best = d2; bk = k; bu = u; bc = lc; }
            else if (key < bkey2) { bkey4 = bkey3; bkey3 = bkey2; bk3 = bk2; bu3 = bu2; bkey2 = key; bk2 = k; bu2 = u; }
            else if (key < bkey3) { bkey4 = bkey3; bkey3 = key; bk3 = k; bu3 = u; }
            else if (key < bkey4) bkey4 = key;
        }
        if (bkey > (scene.stream_cdepth[lc].z > 40.5 ? kWcPastRiver : kWcPastBrook)) {
            if (wet) return r;
            best = bkey = near2 = bkey2 = bkey3 = bkey4 = 1e18; bk = bk2 = bk3 = -1; ln = 0;
        } else nc = 0;
    }
#endif
    for (int c = 0; c < nc; ++c) {
      vec4 CB = scene.stream_course[c];
      if (wp.x < CB.x || wp.y < CB.y || wp.x > CB.z || wp.y > CB.w) continue;
      ivec4 CR = ivec4(scene.stream_crange[c] + 0.5);
      float dl0 = scene.stream_cdepth[c].x, dl1 = scene.stream_cdepth[c].y, inv_n = 1.0 / float(max(CR.y - CR.x, 1));
      float rkey = 1e18, ru = 0.0; int rk = -1;
      for (int j = 0; j < CR.w; ++j) {
        vec4 B = scene.stream_box[CR.z + j];
        if (wp.x < B.x || wp.y < B.y || wp.x > B.z || wp.y > B.w) continue;
        int k0 = CR.x + j * 8, k1 = min(k0 + 8, CR.y);
        for (int k = k0; k < k1; ++k) {
            vec2 a = scene.stream_pts[k].xy, ab = scene.stream_pts[k + 1].xy - a;
            float u = clamp(dot(wp - a, ab) / max(dot(ab, ab), 1e-6), 0.0, 1.0);
            vec2 dv = wp - (a + ab * u);
            float d2 = dot(dv, dv);
            near2 = min(near2, d2);
            float key = d2;
#ifndef WC_NO_REACH
            if (reach_pick) {
                float ra = mix(abs(scene.stream_pts[k].w), abs(scene.stream_pts[k + 1].w), u) + 1.18 * mix(dl0, dl1, (float(k - CR.x) + u) * inv_n) + 0.35;
                key = sqrt(d2) - ra;
            }
#endif
            if (key < rkey) { rkey = key; rk = k; ru = u; }
            if (key < bkey) { bkey4 = bkey3; bkey3 = bkey2; bk3 = bk2; bu3 = bu2; bkey2 = bkey; bk2 = bk; bu2 = bu; bkey = key; best = d2; bk = k; bu = u; bc = c; }
            else if (key < bkey2) { bkey4 = bkey3; bkey3 = bkey2; bk3 = bk2; bu3 = bu2; bkey2 = key; bk2 = k; bu2 = u; }
            else if (key < bkey3) { bkey4 = bkey3; bkey3 = key; bk3 = k; bu3 = u; }
            else if (key < bkey4) bkey4 = key;
        }
      }
      if (rkey < wkey) { okey = wkey; ok = wk; ou = wu; wkey = rkey; wk = rk; wu = ru; }
      else if (rkey < okey) { okey = rkey; ok = rk; ou = ru; }
    }
    if (bk < 0) return r;
    r.reach = scene.stream_cdepth[bc].z; r.big = r.reach > 40.5;
    if ((r.big ? best : near2) > r.reach * r.reach) return r;
#ifndef WC_NO_REACH
    if (reach_pick) r.key = bkey;
#endif
    float segM = scene.stream_cdepth[bc].w;      // (metres a segment, for the patterns' frame)
    ivec2 R = ivec2(scene.stream_crange[bc].xy + 0.5);
    vec2  DL = scene.stream_cdepth[bc].xy;
    r.rng = R;
    vec4 P0 = scene.stream_pts[bk], P1 = scene.stream_pts[bk + 1];
    float L = distance(P0.xy, P1.xy);
    r.dir = (P1.xy - P0.xy) / max(L, 1e-4);
    r.lat = dot(wp - P0.xy, vec2(-r.dir.y, r.dir.x));
    // THE SEAM (2026-11-27, the owner's straight water edge by the rapid - VIBE_DEBUG_STREAM_EDGE showed
    // it): where the region one segment holds meets another's, their surfaces differ (across a bend,
    // at a step), so the surface JUMPED along the straight line between them; the hit's search then
    // ended on the jump, took it for the water's edge and drew the ground. Within 1.2 m of the seam
    // (in the reach key) the two are blended, half and half on the seam itself: one continuous
    // surface. water_course.cpp at(), the same.
    // (2026-11-28: smoothstep, not linear - a linear weight left a kink in the surface's slope at the blend's two
    //  ends and the light showed it as a line across the pool, the owner's crease from the fall's foot)
    // (2026-12-22: and the third - on a winding stair three segments' regions meet beside each joint, and where the
    //  runner-up changed from one to the other the surface JUMPED by up to a third of a metre: the hit's search ended
    //  on the jump, a hole to the bed beside the step. Weights 1, w2, w3, each to nothing 1.2 m from its seam:
    //  the two change places where they are equal. water_course.cpp at(), the same.)
    // (2026-11-28, the owner: "still a visible seam where the white foam stops". The surface was
    //  blended across the seam, the foam's terms were not: the foot's churn and the slope's white
    //  water belonged to the one segment holding the point and stopped on the straight line between
    //  the regions. Now blended with the runner-up as the surface is. water_course.cpp at(), the same.)
    // (the blend's width ends where a FOURTH region begins: a segment has no weight left when it changes places with it)
    // (the foot fades out before its segment ends: the next segment has none, and on a short one the
    //  churn, foam and cloud stopped in a straight line - the owner's hard border below the fall)
    // (2026-12-28: one loop over the three, not three copies of the same sums - this function is pasted into every height)
    // (the bank likewise: by how far wp is PAST it, seen from each - water_course.cpp at(), the same)
    float wide = clamp(bkey4 - bkey, 1e-3, 1.2), wsum = 0.0;
    vec3 bank = vec3(0.0);    // (past the bank, depth, half width)
    vec3 sk = vec3(0.0);      // (each one's own surface)
    vec4 sum = vec4(0.0);     // (surface, relief, foot, slope of the course)
#ifndef WC_NO_REACH
    int nseg = reach_pick ? 3 : 1;
#else
    const int nseg = 1;
#endif
    WC_ONE_COPY for (int i = 0; i < nseg; ++i) {
        int k = i == 0 ? bk : i == 1 ? bk2 : bk3;
        float dk = i == 0 ? 0.0 : (i == 1 ? bkey2 : bkey3) - bkey, u = i == 0 ? bu : i == 1 ? bu2 : bu3;
        if (k < 0 || dk >= 1.6) break;      // (nearest first; 1.6: the bank between two reaches, below)
        float relief, slope, fall;
        sk[i] = wc_seg_surf(k, u, wp, relief, slope, fall);
        if (i == 0) { r.slope = slope; r.drop = fall; }
        float w = i == 0 ? 1.0 : dk < 1.2 ? 1.0 - smoothstep(0.0, wide, dk) : 0.0;
        if (w <= 0.0) continue;
        ivec2 Rk = i == 0 ? R : wc_range(k);
        vec2 sd = wc_slope_depth(k, u, Rk, DL);
        if (i == 0) r.depth = sd.y;
        sum += w * vec4(sk[i], relief, wc_foot_at(k, u, wp, Rk, r.big), sd.x);
        vec4 A = scene.stream_pts[k], B = scene.stream_pts[k + 1];
        vec2 q = wp - mix(A.xy, B.xy, u), ab = B.xy - A.xy;
        float hk = mix(abs(A.w), abs(B.w), u);
        if (i == 0) r.hw = hk;
        bank += w * vec3(length(q) - hk * (0.85 + 0.4 * wc_n1((float(k) + u) * 0.7 + (dot(q, vec2(-ab.y, ab.x)) >= 0.0 ? 37.0 : 0.0))),
                         Rk.x == R.x ? vec2(sd.y, hk) : vec2(r.depth, r.hw));
        wsum += w;
    }
    sum *= 1.0 / wsum;
    r.surf1 = sk.x; r.surf2 = sk.x;
    r.surf = sum.x; r.relief = sum.y; r.foot = sum.z; r.sslope = sum.w;
#ifndef WC_NO_REACH
    // (the bank between two reaches: only one that is not a neighbour - two segments meeting at a step
    //  differ by its drop too; the runner-up, or else the third)
    if (reach_pick) {
        int ko = bk2 >= 0 && abs(bk2 - bk) >= 3 ? bk2 : (bk3 >= 0 && abs(bk3 - bk) >= 3 ? bk3 : -1);      // (three segments apart along the course at least: an ordinary bend's inside touches the segment two on)
        float keyo = ko == bk2 ? bkey2 : bkey3;
        // (two valleys side by side: water_course.cpp at(), the same)
        if (ok >= 0 && r.big && okey - bkey < 25.0) {
            r.ramp = mix(scene.stream_pts[max(ok - 1, wc_range(ok).x)].z, scene.stream_pts[ok].z, ou);
            r.open = smoothstep(0.0, 25.0, okey - bkey);
        }
        if (ko >= 0 && keyo - bkey < 1.6) { r.seam = keyo - bkey; r.surf2 = ko == bk2 ? sk.y : sk.z; }
    }
#endif
    r.on = true;
    r.dist = sqrt(best);
    r.seg = float(bk) + min(bu, 0.9999);      // (never the next segment's number: outside a bend a point hangs on the joint itself, u = 1)
    r.f = (r.seg - float(R.x)) / float(max(R.y - R.x, 1));
    bank /= wsum;
    r.bank = r.dist - bank.x;
    if (!r.big) { r.depth = bank.y; if (scene.stream_shape[bc].x > 0.0) r.hw = bank.z; }
    // the patterns' frame (see the struct): the joint nearer the point, the segments a (before it) and b (after)
    {
        // (a river: blended over the segments whose regions meet here - water_course.cpp at(), the same)
        if (r.big) {
            float d5[5], u5[5], dm = 1e18;
            for (int i = 0; i < 5; ++i) {
                int k = bk - 2 + i;
                d5[i] = 1e18; u5[i] = 0.0;
                if (k < R.x || k >= R.y) continue;
                vec2 a = scene.stream_pts[k].xy, ab = scene.stream_pts[k + 1].xy - a;
                u5[i] = clamp(dot(wp - a, ab) / max(dot(ab, ab), 1e-6), 0.0, 1.0);
                d5[i] = distance(wp, a + ab * u5[i]);
                dm = min(dm, d5[i]);
            }
            float ws = 0.0, sg = 0.0, rp = 0.0, bd = 0.0, hw = 0.0;
            for (int i = 0; i < 5; ++i) {
                int k = bk - 2 + i;
                float w = 1.0 - smoothstep(0.0, 12.0, d5[i] - dm);
                if (w <= 0.0) continue;
                ws += w; sg += w * (float(k) + u5[i]);
                rp += w * mix(scene.stream_pts[max(k - 1, R.x)].z, scene.stream_pts[k].z, u5[i]);
                bd += w * mix(wc_bend_pt(k, R), wc_bend_pt(k + 1, R), u5[i]);
                hw += w * mix(abs(scene.stream_pts[k].w), abs(scene.stream_pts[k + 1].w), u5[i]);
            }
            float own = rp / ws;
            r.sseg = sg / ws; r.bend = r.open * bd / ws; r.ramp = mix(own, max(own, r.ramp), 1.0 - r.open);
            if (scene.stream_shape[bc].x > 0.0) {      // (water_course.cpp at(), the same)
                hw /= ws;
                r.dist = max(r.dist + (hw - r.hw) * (1.0 - smoothstep(r.reach - 20.0, r.reach - 1.0, r.dist)), 0.0);
                r.hw = hw;
            }
        }
        // Its shape follows its width (water_course.cpp shape_of, keep in step; a river's own width counts, blended as above).
        const vec4 SH = scene.stream_shape[bc];
        if (SH.x > 0.0) {
            const float x = r.hw / mix(SH.x, SH.y, r.big ? clamp((r.sseg - float(R.x)) / float(max(R.y - R.x, 1)), 0.0, 1.0) : r.f);
            r.tight = 1.0 - smoothstep(SH.z, 1.5 * SH.z, x);
            r.broad = smoothstep(SH.w, 1.16 * SH.w, x) * smoothstep(1.2, 3.4, r.surf - scene.stream_pts[R.y].z);
        }
        const vec2 PL = scene.stream_pools[bc].xy + float(R.x);
        if (r.big && PL.y > PL.x) {
            r.pool = smoothstep(PL.x, PL.x + 1.2, r.sseg) * (1.0 - smoothstep(PL.y - 1.2, PL.y, r.sseg));
            r.tight *= 1.0 - r.pool; r.broad *= 1.0 - r.pool;
        }
        r.fx = r.seg * segM; r.fy = r.lat; r.fdir = r.dir;
        const int ja = bu < 0.5 ? bk - 1 : bk;
        if (ja >= R.x && ja + 2 <= R.y) {
            const vec2 A0 = scene.stream_pts[ja].xy, J = scene.stream_pts[ja + 1].xy, B1 = scene.stream_pts[ja + 2].xy;
            const float La = max(distance(A0, J), 1e-3), Lb = max(distance(J, B1), 1e-3);
            const vec2 da = (J - A0) / La, db = (B1 - J) / Lb;
            const vec2 bis = normalize(da + db + vec2(1e-5, 0.0));
            const float R = min(4.0, 0.45 * min(La, Lb));
            const float w = smoothstep(-R, R, dot(wp - J, bis));
            const float xa = (float(ja) + dot(wp - A0, da) / La) * segM, xb = (float(ja + 1) + dot(wp - J, db) / Lb) * segM;      // (each line carried on past the joint)
            const float ya = dot(wp - A0, vec2(-da.y, da.x)), yb = dot(wp - J, vec2(-db.y, db.x));
            r.fx = mix(xa, xb, w); r.fy = mix(ya, yb, w);
            r.fdir = normalize(mix(da, db, w) + vec2(1e-5, 0.0));
        }
    }
    return r;
}

WcAt wc_stream_at(vec2 wp) { return wc_stream_at(wp, wc_near_cell(wp), false); }

// The last point (a course's mouth) nearest p within r m, -1 if none (the confluence's look: terrain_rm_main_water.glsl).
int wc_near_mouth(vec2 p, float r) {
    int nc = int(scene.stream_info.w + 0.5), best = -1;
    float bd = r * r;
    for (int c = 0; c < nc; ++c) {
        int m = int(scene.stream_crange[c].y + 0.5);
        vec2 e = p - scene.stream_pts[m].xy;
        if (dot(e, e) < bd) { bd = dot(e, e); best = m; }
    }
    return best;
}

// The channel's half width at the bed on this side (water_course.cpp bank_hw), and how far the
// water can reach (wet_reach: the bank's foot + the bank up to the surface + a margin).
float wc_bank_hw(WcAt A) {
    if (!A.big) return A.bank;
    float side = A.lat >= 0.0 ? 37.0 : 0.0;
    float q = A.sseg - float(A.rng.x), small = clamp(A.hw / 20.0, 0.35, 1.0);      // (a river's coves and points)
    return A.hw * (0.85 + 0.4 * wc_n1(q * 0.7 + side)) + small * (4.2 * (wc_n1(q * 3.1 + 2.0 * side + 5.0) - 0.5) + 1.6 * (wc_n1(q * 8.3 + side + 71.0) - 0.5));
}
float wc_wet_reach(WcAt A) { return wc_bank_hw(A) + 0.65 * A.depth / 0.55 + 0.35; }

// Bedrock in a river's falls: the ground's height, -1e9 away from it (water_course.cpp river_rock - keep in step).
float wc_river_rock(vec2 wp, float seg, ivec2 R) {
    float g = -1e9;
    int k0 = int(seg);
    for (int k = max(k0 - 1, R.x); k <= min(k0 + 1, R.y - 1); ++k) {
        vec4 P0 = scene.stream_pts[k], P1 = scene.stream_pts[k + 1];
        float drop = P0.z - P1.z;
        if (P1.w >= 0.0 || drop < 0.9) continue;
        float L = max(distance(P0.xy, P1.xy), 1e-3), hw = -P1.w;
        vec2 d = (P1.xy - P0.xy) / L, e = wp - P0.xy;
        float al = dot(e, d), ac = dot(e, vec2(-d.y, d.x));
        int j = k - R.x;
        float diag = 2.0 * wc_n1(float(j) * 3.77 + 0.5) - 1.0;
        for (int i = 0; i < 4; ++i) {
            int s = 5000 + j * 32 + i * 8;
            if (wc_h1(s) < 0.22) continue;
            float x = ((float(i) + 0.5) * 0.5 - 1.0 + 0.30 * (wc_h1(s + 1) - 0.5)) * 0.95;
            float dl = ac - x * hw;
            if (abs(dl) > 0.33 * hw) continue;      // (past the widest there is)
            float rx = hw * (0.09 + 0.13 * wc_h1(s + 2)), ra = rx * (1.3 + 1.1 * wc_h1(s + 3));
            float da = al - L * (0.46 + 0.20 * diag * x - 0.10 * (1.0 - x * x)) - 6.0 * (wc_h1(s + 4) - 0.35);
            float q = length(vec2(da / ra, dl / rx)) / 0.62 + 0.30 * (wc_n1(da * 0.9 + float(i) * 7.0 + 300.0) + wc_n1(dl * 1.1 + float(i) * 5.0 + 340.0) - 1.0);
            if (q >= 1.2) continue;
            float top = P0.z + min(drop, 3.0) * (0.40 * wc_h1(s + 5) - 0.12) - 0.5, low = P1.z - 1.5;
            g = max(g, top - 0.35 * q - (top - low) * smoothstep(0.55, 1.2, q));
        }
    }
    return g;
}
// A gravel island: how high the ground stands over the water there (water_course.cpp river_bar - keep in step).
float wc_river_bar(WcAt A) {
    float s = A.sseg - float(A.rng.x);
    int cell = int(floor(s / 7.0)), id = 9000 + cell * 8;
    if (cell < 1 || wc_h1(id) < 0.42) return -1e9;
    float sc = float(cell) * 7.0 + 3.5 + 1.6 * (wc_h1(id + 1) - 0.5);
    float ds = (s - sc) / (0.9 + 0.5 * wc_h1(id + 2));
    if (abs(ds) > 1.6) return -1e9;
    int k0 = A.rng.x + int(sc) - 2, k1 = k0 + 5;
    if (k1 > A.rng.y - 4) return -1e9;
    for (int k = k0; k <= k1; ++k) if (scene.stream_pts[k].w < 19.0) return -1e9;
    float w = (4.2 + 3.2 * wc_h1(id + 3)) * (1.0 - 0.30 * ds);
    float dl = (A.fy - 0.75 * A.hw * (wc_h1(id + 4) - 0.5)) / w + 0.35 * (wc_n1(s * 2.7 + 500.0) - 0.5);
    float q = ds * ds + dl * dl + 0.30 * (wc_n1(s * 9.0 + 520.0) - 0.5);
    float top = 0.45 + 0.45 * wc_h1(id + 5);
    return top - (top + 1.3) * q - 3.0 * (A.broad + A.pool);
}
// A narrow passage's wall over the water, e metres out from its edge (water_course.cpp river_wall: what it is made of - keep in step).
float wc_river_wall(float q, float sd, float e) {
    vec4 n = wc_n4(vec4(q * 0.83 + sd + 300.0, q * 3.1 + sd + 320.0, q * 0.61 + sd + 340.0, q * 1.3 + sd + 360.0));
    float o = e - (0.8 + 5.0 * n.x + 2.2 * n.y), T = 7.0 + 8.0 * n.z, ledge = 1.5 + 5.0 * n.w, on = o - T / 2.3;
    return 0.16 * min(e, 6.0) + min(2.3 * max(o, 0.0), T) + 0.12 * clamp(on, 0.0, ledge) + 2.3 * max(on - ledge, 0.0);
}
// A gravel flat's bed over the water (water_course.cpp river_flat - keep in step).
float wc_river_flat(WcAt A, float q) {
    float m = clamp(A.hw / 30.0, 0.45, 1.0), y = A.fy / m;
    vec2 d = abs(y - vec2(0.60, 0.85) * (A.hw / m) * (2.0 * vec2(wc_n1(q * 0.47 + 600.0), wc_n1(q * 0.39 + 640.0)) - 1.0));
    float H = -0.53 + 1.15 * wc_n2(vec2(q * 1.7, y * 0.10 + 50.0)) + 0.30 * wc_n2(vec2(q * 5.1, y * 0.30 + 90.0));
    H = mix(min(H, -0.7), H, smoothstep(2.0, 6.0, d.y));
    return m * mix(-1.9, H, smoothstep(6.5, 14.0, d.x)) - 5.0 * (1.0 - A.broad);
}
// Pools and ledges (water_course.cpp river_pool, river_sill: the same).
float wc_river_pool(WcAt A, float q) {
    float y = A.fy, d0 = abs(y - 0.45 * A.hw * (2.0 * wc_n1(q * 0.55 + 700.0) - 1.0));
    float H = -0.98 + 1.30 * wc_n2(vec2(q * 1.15, y * 0.05 + 150.0)) + 0.40 * wc_n2(vec2(q * 3.7, y * 0.14 + 190.0)) + 0.38 * smoothstep(0.60, 1.0, abs(y) / A.hw);
    float land = 0.30 * smoothstep(0.0, 0.05, H) + 0.34 * smoothstep(0.17, 0.23, H) + 0.5 * max(H, 0.0), bed = max(4.0 * H - 0.30, -1.9);
    return mix(-1.9, mix(bed, land, smoothstep(-0.03, 0.02, H)), smoothstep(5.0, 11.0, d0)) - 5.0 * (1.0 - A.pool);
}
float wc_river_sill(WcAt A, vec2 wp) {
    int k = int(A.seg), j = k - A.rng.x;
    if (k >= A.rng.y || scene.stream_pts[k + 1].w >= 0.0) return -1e9;
    vec4 P0 = scene.stream_pts[k], P1 = scene.stream_pts[k + 1];
    float L = max(distance(P0.xy, P1.xy), 1e-3), hw = -P1.w, drop = P0.z - P1.z, a, fl;
    wc_fall_lip(k, A.lat, hw, drop, L, a, fl);
    float x = wc_fall_x(k, wp, A.seg - float(k), L, A.rng) - a;
    if (x < -16.0 || x > 13.0) return -1e9;
    float gw = 3.0 * wc_h1(7100 + j), kj = float(j);
    vec4 n = wc_n4(vec4(x * 0.45 + kj * 7.0 + 860.0, A.lat * 0.10 + kj * 3.3 + 800.0, A.lat * 0.47 + kj * 5.1 + 830.0, 0.0));
    float g = smoothstep(3.2 + gw, 7.4 + gw, abs(A.lat - 0.55 * hw * (2.0 * wc_h1(7000 + j) - 1.0)) + 2.4 * (n.x - 0.5));
    float top = 0.18 + 0.60 * n.y + 0.22 * n.z, back = max(-x - 1.5, 0.0), down = drop + top + 0.9;
    float rock = P0.z + top - 0.11 * back - 0.9 * smoothstep(4.0, 13.0, back) - 0.45 * down * smoothstep(0.0, 0.8, x) - 0.55 * down * smoothstep(fl + 0.7, fl + 1.9, x);
    float way = A.surf - 0.38 - 0.9 * smoothstep(1.5, 9.0, back) - 0.6 * smoothstep(fl, fl + 3.0, x);
    return mix(min(way, rock), rock, g) - 4.0 * smoothstep(11.0, 16.0, -x) - 3.0 * smoothstep(8.0, 13.0, x) - 5.0 * (1.0 - A.pool) - 0.10 * max(A.dist - 1.25 * hw, 0.0);
}
// A brook's gravel flat (water_course.cpp brook_flat - keep in step).
float wc_brook_flat(WcAt A) {
    float q = A.fx * 0.125, d = abs(A.fy - 0.55 * A.hw * (2.0 * wc_n1(q * 0.21 + 600.0) - 1.0));
    float H = -0.34 + 0.72 * wc_n2(vec2(q * 0.55, A.fy * 0.30 + 50.0)) + 0.18 * wc_n2(vec2(q * 1.7, A.fy * 0.9 + 90.0));
    return mix(-0.8 * A.depth, H, smoothstep(0.9, 2.3, d)) - 3.0 * (1.0 - A.broad);
}

// A river's cross-section (water_course.cpp river_carve: the reasons are there - keep in step).
float wc_river_carve(WcAt A, float h, vec2 wp) {
    float W = wc_wet_reach(A) - 0.35;
    float inn = clamp(A.bend * (A.lat >= 0.0 ? 1.0 : -1.0), -1.0, 1.0) * smoothstep(0.0, 6.0, abs(A.lat));
    float ins = max(inn, 0.0), outs = max(-inn, 0.0);
    float x = min(A.dist / W, 1.0), e = max(A.dist - W, 0.0);
    float cap = A.surf - A.depth * (1.0 + 0.45 * A.tight) * (1.0 - pow(x, 2.6 - 1.4 * ins + 3.0 * outs + 2.0 * A.tight)), bowl = cap;
    float up = max(A.ramp - A.surf, 0.0) * smoothstep(2.0, 16.0, e), sd = A.lat >= 0.0 ? 211.0 : 97.0;
    float q = A.sseg - float(A.rng.x);
    float spur = 0.6 * wc_n1(q * 0.9 + sd) + 0.4 * wc_n1(q * 2.3 + sd + 40.0);
    float lip = (0.5 + 1.3 * outs - 0.42 * ins) * (0.65 + 0.7 * wc_n1(q * 4.1 + sd + 9.0));
    cap += lip * (1.0 - exp(-1.2 * e)) + 0.05 * e + 0.23 * max(e - 9.0 * ins, 0.0) + 0.22 * max(e - 14.0, 0.0) + A.open * (0.65 + 0.6 * spur) * max(e - 40.0 + 26.0 * spur, 0.0) + up;
    if (A.tight > 0.0) cap = mix(cap, bowl + wc_river_wall(q, sd, e) + up, A.tight);
    float r = min(cap, h), kr = clamp(2.0 * (r - A.surf), 0.0, 5.0 - 3.5 * A.tight);
    if (kr >= 1e-4) {
        float t = clamp(0.5 + 0.5 * (cap - h) / kr, 0.0, 1.0);
        r = mix(cap, h, t) - kr * t * (1.0 - t);
    }
    float k = smoothstep(1.2, 3.4, A.surf - scene.stream_pts[A.rng.y].z);
    r = max(r, min(cap, A.surf + up + 0.6 - 0.10 * max(e - 10.0, 0.0)) - 3.0 * (1.0 - k) - 20.0 * (1.0 - smoothstep(0.2, 1.2, A.surf - scene.stream_pts[A.rng.y].z)));
    if (A.dist < 1.3 * A.hw + 4.0) r = max(r, wc_river_rock(wp, A.seg, A.rng));
    if (A.dist < W) r = max(r, A.surf + wc_river_bar(A));
    if (A.broad > 0.0 && e < 9.0) r = max(r, A.surf + wc_river_flat(A, q) - 0.14 * e);
    if (A.pool > 0.0 && e < 16.0) r = max(r, max(A.surf + wc_river_pool(A, q) - 0.14 * e, wc_river_sill(A, wp)));
    return mix(r, h, smoothstep(A.reach - 25.0, A.reach, A.dist));
}

// The channel cut into the ground height h (water_course.cpp carve): its banks wander in and out
// (each side its own way) and rise gently; the bed shallows toward them. The rounding where the
// bank meets the land is never deeper than half the meeting point's height above the water (a
// fixed 4 m one dug the ground under the surface: a slab of water with a cut edge).
// Past the water's reach a brook's side is shaped by every reach about as near, not by the one segment that holds the point:
// inside a bend that one changes from one place of the course to another, and the side had a crack straight up the slope
// (water_course.cpp blend_side, the same - why, and how wide). Returns the distance to the nearest point of the course.
float wc_blend_side(vec2 wp, inout WcAt A, inout float hw) {
    float dmin = A.dist, span = 1.2 + 0.3 * A.key, ws = 0.0, tight = 0.0;
    vec4 sum = vec4(0.0);
    int nc = int(scene.stream_info.w + 0.5);
    WC_ONE_COPY for (int c = 0; c < nc; ++c) {
        vec4 CB = scene.stream_course[c];
        if (wp.x < CB.x || wp.y < CB.y || wp.x > CB.z || wp.y > CB.w || scene.stream_cdepth[c].z > 40.5) continue;
        ivec4 CR = ivec4(scene.stream_crange[c] + 0.5);
        vec2 DL = scene.stream_cdepth[c].xy;
        WC_ONE_COPY for (int k = CR.x; k < CR.y; ++k) {
            if (((k - CR.x) & 7) == 0) {
                vec4 B = scene.stream_box[CR.z + ((k - CR.x) >> 3)];
                if (wp.x < B.x || wp.y < B.y || wp.x > B.z || wp.y > B.w) { k += 7; continue; }
            }
            vec4 P = scene.stream_pts[k], Q = scene.stream_pts[k + 1];
            vec2 ab = Q.xy - P.xy;
            float u = clamp(dot(wp - P.xy, ab) / max(dot(ab, ab), 1e-6), 0.0, 1.0);
            float d = distance(wp, P.xy + ab * u), hf = mix(abs(P.w), abs(Q.w), u);
            dmin = min(dmin, d);
            float w = 1.0 - smoothstep(0.0, span, d - (hf + 1.18 * mix(DL.x, DL.y, (float(k - CR.x) + u) / float(max(CR.y - CR.x, 1))) + 0.35) - A.key);
            if (w <= 0.0) continue;
            float q = (float(k) + u) * 0.7;
            float side = smoothstep(-2.5, 2.5, dot(wp - P.xy, vec2(-ab.y, ab.x)) / max(length(ab), 1e-4));
            sum += w * vec4(d, hf * (0.85 + 0.4 * mix(wc_n1(q), wc_n1(q + 37.0), side)), wc_slope_depth(k, u, CR.xy, DL).y, mix(P.z, Q.z, u));
            vec4 SH = scene.stream_shape[c];
            if (SH.x > 0.0) tight += w * (1.0 - smoothstep(SH.z, 1.5 * SH.z, hf / mix(SH.x, SH.y, (float(k - CR.x) + u) / float(max(CR.y - CR.x, 1)))));
            ws += w;
        }
    }
    if (ws > 0.0) {
        sum = mix(vec4(A.dist, hw, A.depth, A.surf), sum / ws, vec4(vec3(smoothstep(0.0, 0.6, A.key)), smoothstep(0.5, 6.0, A.key)));
        A.dist = sum.x; hw = sum.y; A.depth = sum.z; A.surf = sum.w;
        A.tight = mix(A.tight, tight / ws, smoothstep(0.0, 0.6, A.key));
    }
    return dmin;
}
float wc_stream_carve(float h, vec2 wp) {
    if (scene.stream_info.x < 1.5) return h;
    WcAt A = wc_stream_at(wp);
    if (!A.on) return h;
    if (A.big) return wc_river_carve(A, h, wp);
    float hw = wc_bank_hw(A), from = A.dist;
    if (A.key > 0.0) from = wc_blend_side(wp, A, hw);
    float e = max(A.dist - hw, 0.0);
    float bed = A.surf - A.depth * (1.0 - 0.35 * smoothstep(0.5, 1.0, A.dist / max(hw, 0.1)));
    float cap = bed + e * 0.55 + max(e - 2.5, 0.0) * 0.45 + 0.25 * max(e - 24.0, 0.0) * max(e - 24.0, 0.0);      // (the side climbs ever faster from 24 m out: water_course.cpp rim_rise)
    // (a narrow passage's steep sides, a flat's bars: water_course.cpp carve, the same)
    if (A.tight > 0.0) cap += A.tight * clamp(1.2 * (e - 0.5 - 1.6 * wc_n2(0.30 * wp)), 0.0, 4.5 + 2.0 * wc_n2(0.09 * wp + vec2(80.0, 0.0)));
    float kr = clamp(2.0 * (min(cap, h) - A.surf), 0.0, 4.0 - 2.6 * A.tight);
    float r = min(cap, h);
    if (kr >= 1e-4) {
        float t = clamp(0.5 + 0.5 * (cap - h) / kr, 0.0, 1.0);
        r = mix(cap, h, t) - kr * t * (1.0 - t);
    }
    // The bank that holds the water (water_course.cpp bank_lift - keep in step): where the land
    // beside the channel lies under the surface, the bank's profile is built up to 0.15 m over the
    // surface at the reach, falling 0.5 m a metre beyond it; not at the mouth.
    float k = smoothstep(0.2, 0.6, A.surf - scene.stream_pts[A.rng.y].z);
    if (k > 0.0) {
        float top = A.surf + 0.15 - 0.5 * max(A.dist - (hw + 0.65 * A.depth / 0.55 + 0.35) - 1.0, 0.0);
        r = max(r, min(cap, top) - (1.0 - k));
    }
    if (A.broad > 0.0 && e < 5.0) r = max(r, A.surf + wc_brook_flat(A) - 0.14 * e);
    // THE BANK BETWEEN TWO REACHES (2026-11-28): where the course doubles back and two reaches at
    // different levels lie side by side (more than 35 cm apart), a narrow bank stands between them
    // just over the higher water - the two surfaces met in a straight line with a sliver of water
    // standing between them. water_course.cpp carve, the same.
    if (A.seam < 1.6 && abs(A.surf1 - A.surf2) > 0.35)
        r = max(r, mix(r, max(A.surf1, A.surf2) + 0.2, (1.0 - smoothstep(0.7, 1.6, A.seam)) * smoothstep(0.35, 0.6, abs(A.surf1 - A.surf2))));
    // (the other segments' banks - water_course.cpp carve's others() - are on the CPU side only:
    //  the stream lies on the home tile, whose ground is the CPU's height grid; here they ran the
    //  terrain shader past SPIR-V's id limit)
    // (over the last 6 m of the 40 m reach the carve fades to the land: no wall where the land
    //  stands higher than the side - water_course.cpp reach_fade)
    return mix(r, h, smoothstep(34.0, 40.0, from));
}

// The stream's water surface at wp when wp lies within its wet reach, else -1e9
// (water_course.cpp stream_surface).
float wc_stream_surface(vec2 wp) {
    if (scene.stream_info.x < 1.5) return -1e9;
    uint cell = wc_near_cell(wp);
    if (cell == 0u) return -1e9;
    WcAt A = wc_stream_at(wp, cell, true);
    // (past the reach the surface sinks 1 m per metre for 1.5 m - water_course.cpp stream_surface:
    //  the water ends where it meets the ground through the 8 cm depth fade, not in a straight cut)
    if (!A.on) return -1e9;
    float over = A.dist - wc_wet_reach(A);
    return over < 1.5 ? A.surf - max(over, 0.0) : -1e9;
}
