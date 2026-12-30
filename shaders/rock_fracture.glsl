// BROKEN ROCK (2026-12-23; the owner: "improve quality and looks of rocks, specially the cliff rocks on various mountains").
// A cliff is a stack of blocks: beds of rock cut by joints, every block's face broken off at an angle of its own, dark cracks
// between them, the edges worn pale. The sculpted meshes carry the large form and the scan the grain; between the two - a hand
// to a few metres - the rock looked melted. This is that middle size, found from the place in the world alone and turned to the
// region's bedding (rock_structure.glsl), so a formation and the cliff behind it break along the same lines.
// Shared by the rock meshes (cube_main_surfaces.glsl) and the ground's steep faces (terrain_rm_main_ground.glsl).
#ifndef ROCK_FRACTURE_GLSL
#define ROCK_FRACTURE_GLSL
vec3 rk_h33(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.xxy + p.yxx) * p.zyx);
}
// One size of blocks. q: the place in beds and joints (y across the beds), in metres; size: a block (m); n: the face's normal in
// the same axes; fp: metres a pixel. tilt: what to take from the normal, in those axes. Returns x tone (-1..1), y crack, z edge.
vec3 rk_blocks(vec3 q, vec3 size, vec3 n, float fp, out vec3 tilt) {
    vec3 p = q / size;
    float bed = floor(p.y), hb = fract(sin(bed * 12.9898) * 43758.547);
    p.xz += vec2(hb * 7.31, hb * 3.17);                          // (the joints of one bed are not the next one's)
    p.x += 0.22 * sin(p.z * 1.9 + hb * 6.0);  p.z += 0.22 * sin(p.x * 1.7 + hb * 9.0);
    vec3 c = floor(p), f = p - c, r = rk_h33(c + 71.0);
    vec3 lo = f * size, hi = (1.0 - f) * size;
    vec3 face = 1.0 - smoothstep(0.55, 0.92, abs(n));            // (a parting that lies in the face itself is no line on it)
    vec3 d = mix(vec3(9.0), min(lo, hi), step(0.08, face));
    float e = min(d.x, min(d.y, d.z));
    float w = 0.018 * size.y + 0.7 * fp;
    float open = 0.35 + 0.65 * r.y;                              // (some joints gape, some are only a line)
    float crack = (1.0 - smoothstep(0.25 * w, 1.6 * w, e)) * open * clamp(0.030 * size.y / max(fp, 1e-4), 0.0, 1.0);
    float rim = smoothstep(1.2 * w, 2.4 * w, e) * (1.0 - smoothstep(0.05 * size.y, 0.17 * size.y, e));
    // Where a parting lies in the face itself no crack hides the change from one block to the next: their tones and tilts meet at
    // nothing there, not in a hard edge (2026-12-29: square patches with sharp borders over the quarry's walls).
    vec3  meet = mix(smoothstep(vec3(0.0), 0.38 * size, min(lo, hi)), vec3(1.0), smoothstep(0.08, 0.30, face));
    float own = meet.x * meet.y * meet.z;
    tilt = (r - 0.5) * vec3(0.62, 0.46, 0.62) * own;
    // (rounded over at its edges, toward the crack)
    float bev = 1.0 - smoothstep(0.0, 0.11 * size.y, e);
    vec3 way = vec3(d.x <= e ? (lo.x < hi.x ? 1.0 : -1.0) : 0.0, d.y <= e ? (lo.y < hi.y ? 1.0 : -1.0) : 0.0, d.z <= e ? (lo.z < hi.z ? 1.0 : -1.0) : 0.0);
    tilt += way * (0.55 * bev * open);
    return vec3((2.0 * r.x - 1.0) * own, crack, rim);
}
// wp, Ng: the place and the face; the beds are the rock's (rs_unfold); fp: metres a pixel. grad: subtract from the shading normal.
// Returns what the colour is multiplied by.
vec3 rk_fracture(vec3 wp, vec3 Ng, float fp, out vec3 grad) {
    grad = vec3(0.0);
    float big = 1.0 - smoothstep(0.10, 0.45, fp), small = 1.0 - smoothstep(0.018, 0.07, fp);
    if (big <= 0.0) return vec3(1.0);
    const vec3 sx = vec3(-0.9497, 0.0, 0.3132), sz = vec3(-0.3132, 0.0, -0.9497);       // (the two ways its joints run; the third is up, across the beds)
    vec3 q = vec3(dot(wp, sx), rs_unfold(wp).y, dot(wp, sz)), n = vec3(dot(Ng, sx), Ng.y, dot(Ng, sz));
    float wander = rk_vn(q.xz * 0.33) + 0.35 * rk_vn(q.xz * 1.3 + 5.0);
    q.y += 0.85 * wander; q.x += 0.35 * rk_vn(q.yz * 0.7 + 3.0);
    vec3 t; vec3 b = rk_blocks(q, vec3(2.7, 1.25, 2.3), n, fp, t);
    vec3 tone = vec3(1.0 + 0.13 * b.x * big) * (1.0 - 0.62 * b.y * big) * (1.0 + 0.17 * b.z * big);
    vec3 g = t * big;
    if (small > 0.0) {
        vec3 t2; vec3 b2 = rk_blocks(q + vec3(11.0, 5.0, 7.0), vec3(0.62, 0.30, 0.55), n, fp, t2);
        // (only parts of the rock are broken small; the rest stands in clean faces)
        float k = small * smoothstep(0.42, 0.68, rk_vn(q.xy * 0.42 + 9.0) * 0.6 + rk_vn(q.zy * 0.55 + 21.0) * 0.4);
        tone *= (1.0 + 0.08 * b2.x * k) * (1.0 - 0.45 * b2.y * k) * (1.0 + 0.10 * b2.z * k);
        g += 0.8 * t2 * k;
    }
    g = sx * g.x + vec3(0.0, g.y, 0.0) + sz * g.z;
    grad = (g - Ng * dot(g, Ng)) * smoothstep(0.02, 0.30, 1.0 - Ng.y);      // (what lies flat is under soil)
    // WATER down the face: dark streaks under where it gathers, rust with some of them; long and upright, thin
    float up = 1.0 - clamp(abs(Ng.y), 0.0, 1.0);
    float along = abs(Ng.x) > abs(Ng.z) ? wp.z : wp.x;
    float s1 = rk_vn(vec2(along * 1.15, wp.y * 0.085 + 4.0)), s2 = rk_vn(vec2(along * 3.7 + 13.0, wp.y * 0.16)), s3 = rk_vn(wp.xz * 0.045 + wp.y * 0.03);
    float wet = smoothstep(0.58, 0.84, s1 * 0.68 + s2 * 0.32 + 0.30 * (s3 - 0.5)) * up;
    tone *= mix(vec3(1.0), vec3(0.54, 0.52, 0.52), wet * 0.85);
    float rust = smoothstep(0.66, 0.88, rk_vn(vec2(along * 0.8 + 40.0, wp.y * 0.11)) * 0.7 + s2 * 0.3) * up;
    tone *= mix(vec3(1.0), vec3(1.10, 0.86, 0.62), rust * 0.65);
    // freshly broken faces, paler and cooler
    tone *= mix(vec3(1.0), vec3(1.20, 1.21, 1.23), smoothstep(0.62, 0.80, s3 * 0.55 + 0.45 * (0.5 + 0.5 * b.x)) * (1.0 - wet) * big);
    return tone;
}
#endif
