// road_at.glsl - moved from terrain_rm_shading_helpers.glsl unchanged (2026-12-04): the ground's scans without
// their tile showing, for the ground and for a mesh's asphalt (cube.frag) alike. Needs noise2 (road_field.glsl),
// tile_h21 (scene_ubo.glsl), u_albedo[] / u_normal[].
#ifndef ROAD_AT_GLSL
#define ROAD_AT_GLSL
#include "normal_map.glsl"   // nm_full: a two-channel normal map's blue put back
// One of the photo-scanned ground sets at `uv`: normal + height (u_normal[idx]) and colour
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
    vec2 p = uv * 0.5 + (vec2(noise2(uv * 0.61 + 3.7), noise2(uv * 0.61 + 21.3)) - 0.5) * 0.30;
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
        vec4 s = textureLod(u_normal[idx], A.uv[i], lod);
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
// (rm_slope_proj / rm_slope_turn: here since 2026-12-12 from terrain_rm_shading_helpers.glsl, unchanged - the patch vertex
//  shader lays the rock's height on the same planes: terrain_geo_disp.glsl)
// A SLOPE'S OWN PROJECTION for the rock and scree scans (2026-12-09). A scan laid from above is stretched down a
// slope by 1 / n.y, one laid on the wall by 1 / sqrt(1 - n.y^2): at 45 degrees both are 1.4 times as long as wide
// and their blend is a smear of two. So between the ground plane and the wall there is a third plane, tilted 45
// degrees toward the slope's side (x or z, whichever the normal leans to more): the scan is stretched by a tenth at most
// where the slope faces along an axis, by about a sixth where it faces between two. uv0 = the plane the normal is nearest to, uv1 / w1 = the next one and its share where two meet
// (0: one sample). k0 / k1: how the scan's normal turns into the ground's frame (dT = x on the surface, dB = -z):
// xy' = (k.x * n.x + k.y * n.y, k.z * n.x + k.w * n.y). The top plane is the old one: level ground is untouched.
void rm_slope_proj(vec3 p, vec3 n, out vec2 uv0, out vec2 uv1, out float w1, out vec4 k0, out vec4 k1) {
    bool  ax = abs(n.x) > abs(n.z);
    float s  = ax ? (n.x < 0.0 ? -1.0 : 1.0) : (n.z < 0.0 ? -1.0 : 1.0);
    vec2  dg = ax ? vec2(p.z, (p.y - s * p.x) * 0.70711) : vec2(p.x, (p.y - s * p.z) * 0.70711);
    vec2  wl = ax ? p.zy : p.xy;
    vec4  kt = vec4(1.0, 0.0, 0.0, 1.0);
    vec4  ks = ax ? vec4(0.0, s, -1.0, 0.0) : vec4(1.0, 0.0, 0.0, -s);       // (the tilted plane and the wall turn alike)
    float a = smoothstep(0.86, 0.94, n.y);       // 1: the ground plane
    float b = smoothstep(0.32, 0.44, n.y);       // 0: the wall
    if (a > 0.5)      { uv0 = p.xz; k0 = kt; uv1 = dg; k1 = ks; w1 = 1.0 - a; }
    else if (b > 0.5) { uv0 = dg; k0 = ks; if (a > 0.0) { uv1 = p.xz; k1 = kt; w1 = a; } else { uv1 = wl; k1 = ks; w1 = 1.0 - b; } }
    else              { uv0 = wl; k0 = ks; uv1 = dg; k1 = ks; w1 = b; }
}
vec4 rm_slope_turn(vec4 n, vec4 k) {
    vec2 v = n.xy - 0.5;
    return vec4(vec2(k.x * v.x + k.y * v.y, k.z * v.x + k.w * v.y) + 0.5, n.zw);
}
#endif
