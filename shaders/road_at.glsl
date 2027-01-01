// road_at.glsl - moved from terrain_rm_shading_helpers.glsl unchanged (2026-12-04): the ground's scans without
// their tile showing, for the ground and for a mesh's asphalt (cube.frag) alike. Needs noise2 (road_field.glsl),
// tile_h21 (scene_ubo.glsl), u_albedo[] / u_normal[].
#ifndef ROAD_AT_GLSL
#define ROAD_AT_GLSL
#include "scan_cell.glsl"
#include "nm_height.glsl"    // nm_ground: a ground scan's normal and its height (two textures)
#include "normal_map.glsl"   // nm_full: a two-channel normal map's blue put back
// One of the photo-scanned ground sets at `uv`: normal (u_normal[idx]), height (u_nheight[idx]) and colour
// (u_albedo[idx]).
// ---- Anti-tiling for the tiled ground scans (the reference game's remedy) ----
// A scan laid out as a plain repeat shows its tile as a grid. So the plane is cut into cells of
// two tiles, and every cell lays the scan its own way: turned by a quarter, a half or three
// quarters of a turn and shifted (a quarter turn keeps the texels square on the pixels, so the
// mip is the same). The cells' borders are bent by noise - no straight seams -, and within 9 % of
// a cell from a border the neighbouring cell's layout is sampled too and the two are blended
// (half and half on the border itself), so there is no seam to see: one sample over most of the
// ground, two near a border, three near a corner. Where a tile is smaller than a few pixels
// (lod 7 and up) the blend is left out: nothing of a seam is resolved there. A sampled normal is
// turned back by its cell's angle. The baked ground texture and the per-pixel path both come
// through here, so they cannot differ. (A cell's turn is hashed from its number modulo 32.)
struct RmAt { vec2 uv[3]; vec2 cs[3]; float w[3]; int n; };
void rm_at_cell(inout RmAt A, vec2 cell, vec2 uv, float w) {
    float h = tile_h21(cell - 32.0 * floor(cell / 32.0) + 0.37);
    float k = floor(h * 4.0);
    vec2 cs = k < 0.5 ? vec2(1.0, 0.0) : (k < 1.5 ? vec2(0.0, 1.0) : (k < 2.5 ? vec2(-1.0, 0.0) : vec2(0.0, -1.0)));
    A.cs[A.n] = cs;
    A.uv[A.n] = vec2(cs.x * uv.x - cs.y * uv.y, cs.y * uv.x + cs.x * uv.y) + vec2(fract(h * 7.13), fract(h * 13.7));
    A.w[A.n] = w;
    A.n++;
}
RmAt rm_at(vec2 uv, float lod) {
    RmAt A;
    A.n = 0;
    vec2 p = uv * 0.5;
    if (scanNeedsWarp(p, lod < 7.0))
        p += (vec2(noise2(uv * 0.61 + 3.7), noise2(uv * 0.61 + 21.3)) - 0.5) * 0.30;
    vec2 c = floor(p), f = p - c;
    vec2 wn = lod < 7.0 ? 0.5 * (1.0 - smoothstep(0.0, 0.09, min(f, 1.0 - f))) : vec2(0.0);
    rm_at_cell(A, c, uv, (1.0 - wn.x) * (1.0 - wn.y) + wn.x * wn.y);
    if (wn.x > 0.004) rm_at_cell(A, c + vec2(f.x < 0.5 ? -1.0 : 1.0, 0.0), uv, wn.x * (1.0 - wn.y));
    if (wn.y > 0.004) rm_at_cell(A, c + vec2(0.0, f.y < 0.5 ? -1.0 : 1.0), uv, wn.y * (1.0 - wn.x));
    return A;
}
vec4 rm_at_normal(int idx, RmAt A, float lod) {
    vec4 n = vec4(0.0);
    for (int i = 0; i < A.n; ++i) {
        vec4 s = nm_ground(idx, A.uv[i], lod);
        s.xyz = nm_full(s.xyz);
        vec2 v = s.xy - 0.5, cs = A.cs[i];
        n += vec4(vec2(cs.x * v.x + cs.y * v.y, cs.x * v.y - cs.y * v.x) + 0.5, s.zw) * A.w[i];
    }
    return n;
}
vec3 rm_at_albedo(int idx, RmAt A, float lod) {
    vec3 a = vec3(0.0);
    for (int i = 0; i < A.n; ++i) a += textureLod(u_albedo[idx], A.uv[i], lod).rgb * A.w[i];
    return a;
}
void rm_det_sample(int idx, vec2 uv, float lod, out vec4 n, out vec3 a) {
    RmAt A = rm_at(uv, lod);
    n = rm_at_normal(idx, A, lod);
    a = rm_at_albedo(idx, A, lod);
}
// A SLOPE'S OWN PROJECTION for the rock and scree scans (2026-12-09; the tilted planes without the height since 2026-12-29). A scan laid
// from above is stretched down a slope by 1 / n.y. So between the ground plane and the wall there are two more, for slopes round 45 and
// round 60 degrees, turned toward the slope's side (x, z, or half way between - below): the scan is drawn together down the slope
// by 1.41 and by 2, which leaves it a fifth too long or too short at most. They go by the place on the map alone: with the height in it
// (a true plane, as it was) every bump of a few centimetres pulled the stones about, and no stone of the scan was left whole.
// n: the LAND's slope over a metre (never a pixel's own normal: neighbouring pixels then lie on different planes - a mush).
// uv0 = the plane the normal is nearest to, uv1 / w1 = the next one and its share where two meet (0: one sample). k0 / k1: how the scan's
// normal turns into the ground's frame (dT = x on the surface, dB = -z): xy' = (k.x * n.x + k.y * n.y, k.z * n.x + k.w * n.y).
// THE DIAGONALS (2026-12-30): with x and z alone a slope that faces north-east was drawn together along one of them and not down itself:
// skewed, 1.6 times as long as wide at 45 degrees and 2.8 times at 60 - the ground at the feet looked dragged past. Four directions
// leave 1.3 and 1.8 at the worst. The axes on the map: u along the contour, v up the slope.
void rm_slope_axes(vec2 h, bool dia, out vec2 u, out vec2 v) {
    vec2 s = vec2(h.x < 0.0 ? -1.0 : 1.0, h.y < 0.0 ? -1.0 : 1.0);
    if (dia)                         { u = vec2(s.y, -s.x) * 0.70710678; v = s * -0.70710678; }
    else if (abs(h.x) > abs(h.y))    { u = vec2(0.0, 1.0); v = vec2(-s.x, 0.0); }
    else                             { u = vec2(1.0, 0.0); v = vec2(0.0, -s.y); }
}
void rm_slope_proj(vec3 p, vec3 n, out vec2 uv0, out vec2 uv1, out float w1, out vec4 k0, out vec4 k1) {
    float side = min(abs(n.x), abs(n.z)) / max(max(abs(n.x), abs(n.z)), 1e-4);       // (0: it faces along x or z, 1: along a diagonal; 0.414 half way)
    vec2  au, av;
    rm_slope_axes(n.xz, side > 0.41421, au, av);
    vec2  dg = vec2(dot(p.xz, au), dot(p.xz, av));
    vec2  wl = vec2(dg.x, p.y);
    vec4  kt = vec4(1.0, 0.0, 0.0, 1.0);
    vec4  ks = vec4(au.x, -av.x, -au.y, av.y);       // (the tilted planes and the wall turn alike)
    vec2  t1 = dg * vec2(1.0, 1.41421), t2 = dg * vec2(1.0, 2.0);
    float a = smoothstep(0.87, 0.93, n.y);       // 1: the ground plane
    float m = smoothstep(0.57, 0.63, n.y);       // 0: the steeper of the two between
    float b = smoothstep(0.32, 0.40, n.y);       // 0: the wall
    k0 = ks; k1 = ks;
    if (a > 0.5)      { uv0 = p.xz; k0 = kt; uv1 = t1; w1 = 1.0 - a; }
    else if (m > 0.5) { uv0 = t1; uv1 = t2; w1 = 1.0 - m; if (a > 0.0) { uv1 = p.xz; k1 = kt; w1 = a; } }
    else if (b > 0.5) { uv0 = t2; uv1 = wl; w1 = 1.0 - b; if (m > 0.0) { uv1 = t1; w1 = m; } }
    else              { uv0 = wl; uv1 = t2; w1 = b; }
    // (a slope that faces half way between two of the four: over from the one's plane to the other's, where nothing else is blended)
    float dgn = 0.5 - 6.0 * abs(side - 0.41421);
    if (dgn > w1 && a < 0.5 && b > 0.5) {
        rm_slope_axes(n.xz, side <= 0.41421, au, av);
        uv1 = vec2(dot(p.xz, au), dot(p.xz, av)) * vec2(1.0, m > 0.5 ? 1.41421 : 2.0);
        k1 = vec4(au.x, -av.x, -au.y, av.y);
        w1 = dgn;
    }
}
vec4 rm_slope_turn(vec4 n, vec4 k) {
    vec2 v = n.xy - 0.5;
    return vec4(vec2(k.x * v.x + k.y * v.y, k.z * v.x + k.w * v.y) + 0.5, n.zw);
}
#endif
