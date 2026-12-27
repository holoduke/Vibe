// trails.glsl - THE WALKING TRAILS (2026-12-24): where feet have worn a path and rain has washed it out. Everything is worked
// out beforehand (tools/trails/make_trails.py -> levels/city/world/home.trailnet; the words are listed there) and read here:
//   trail_at(xz, fp, slope)
//                      x bare earth 0..1, y the ground's height against the land (m, -0.36 .. 0.12), z stones washed clean,
//                      w silt; fp: the pixel's size on the ground (m). Zeros where no trail is within 4 m.
// Home coordinates. Read by the ground (terrain_rm_main_ground.glsl: baked once a texel, so a frame pays nothing) and by the
// plants (tuft_place.comp). The CPU's reader: src/engine/trails.h.
#ifndef TRAILS_GLSL
#define TRAILS_GLSL
layout(std430, set = 0, binding = 84) readonly buffer Trails { uint w[]; } u_tr;
vec4 trail_texel(int row, int c) {
    row = clamp(row, 0, int(u_tr.w[14]) - 1);
    if (c < 0 || c >= int(u_tr.w[11])) return vec4(0.0, 0.75, 0.0, 0.0);
    return unpackUnorm4x8(u_tr.w[u_tr.w[10] + uint(row) * u_tr.w[11] + uint(c)]);
}
vec4 trail_strip(float row, float d) {
    float c = d / uintBitsToFloat(u_tr.w[12]) + 0.5 * float(u_tr.w[11]) - 0.5;
    int r0 = int(floor(row)), c0 = int(floor(c));
    vec2 f = vec2(row - float(r0), c - float(c0));
    return mix(mix(trail_texel(r0, c0), trail_texel(r0, c0 + 1), f.y), mix(trail_texel(r0 + 1, c0), trail_texel(r0 + 1, c0 + 1), f.y), f.x);
}
float g_trail_d = 4.0;             // how far the last answer's trail is (m; 4: none)
vec2  g_trail_lie = vec2(0.0);     // ... what it lies in there: x a wood (0..1), y mud
vec2  g_trail_g = vec2(0.0);       // ... and the slope of its height there (chart x, z)
// slope: work that out too (constant at every call: the look-up is done once, whatever is asked)
vec4 trail_at(vec2 p, float fp, const bool slope) {
    g_trail_d = 4.0; g_trail_g = vec2(0.0); g_trail_lie = vec2(0.0);
    uint nx = u_tr.w[1];
    if (nx == 0u) return vec4(0.0);
    vec2 q = (p - uintBitsToFloat(uvec2(u_tr.w[4], u_tr.w[5]))) / uintBitsToFloat(u_tr.w[6]);
    if (q.x < 0.0 || q.y < 0.0 || q.x >= float(nx) || q.y >= float(u_tr.w[2])) return vec4(0.0);
    uint cw = u_tr.w[u_tr.w[7] + uint(q.y) * nx + uint(q.x)];
    uint n = cw & 255u, e = u_tr.w[8] + (cw >> 8);
    // the nearest stretch: distance, row, side; its way (where two trails meet the nearer one is asked: their ends are thin)
    vec3 a = vec3(4.0, 0.0, 1.0);
    vec2 way = vec2(1.0, 0.0);
    for (uint k = 0u; k < n; ++k) {
        uint s = u_tr.w[9] + 8u * u_tr.w[e + k];
        vec4 g = uintBitsToFloat(uvec4(u_tr.w[s], u_tr.w[s + 1u], u_tr.w[s + 2u], u_tr.w[s + 3u]));
        vec2 v = g.zw - g.xy, o = p - g.xy;
        float t = clamp(dot(o, v) / dot(v, v), 0.0, 1.0);
        float d = length(o - v * t);
        if (d >= a.x) continue;
        vec2 r = uintBitsToFloat(uvec2(u_tr.w[s + 4u], u_tr.w[s + 5u]));
        a = vec3(d, mix(r.x, r.y, t), v.x * o.y - v.y * o.x < 0.0 ? -1.0 : 1.0);
        way = v;
        vec4 lie = unpackUnorm4x8(u_tr.w[s + 7u]);
        g_trail_lie = vec2(mix(lie.x, lie.y, t), mix(lie.z, lie.w, t));
    }
    if (a.x >= 4.0) return vec4(0.0);
    g_trail_d = a.x;
    float d = a.x * a.z;
    // (from afar a pixel is wider than the tread: the mean over it)
    float w = fp > 0.30 ? 0.33 * min(fp, 6.0) : 0.0;
    vec4 r = vec4(0.0);
    const int m = 3;
    float lo = 0.0, hi = 0.0, e2 = max(w, 0.0625);
    for (int k = 0; k < m; ++k) {
        if (!slope && w == 0.0 && k != 1) continue;
        vec4 x = trail_strip(a.y, d + float(k - 1) * e2);
        if (k == 0) lo = x.y; else if (k == 2) hi = x.y;
        if (w > 0.0) r += x / 3.0; else if (k == 1) r = x;
    }
    if (slope) {
        float row = max(1.0, e2 / uintBitsToFloat(u_tr.w[13]));
        float along = (trail_strip(a.y + row, d).y - trail_strip(a.y - row, d).y) / (2.0 * row * uintBitsToFloat(u_tr.w[13]));
        way = normalize(way);
        g_trail_g = 0.48 * (way * along + vec2(-way.y, way.x) * ((hi - lo) / (2.0 * e2)));
    }
    r.y = r.y * 0.48 - 0.36;
    return r;
}
#endif
