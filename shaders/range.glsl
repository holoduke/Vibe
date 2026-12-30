// THE LONG RANGE (2026-12-22): a chain of mountains 130 km long behind the volcano, parallel to the coast. Its height over the
// plain is a picture baked by tools/range (levels/city/world/range.vgeo, 32 m a sample, 1/64 m); the landscape formula lies on it at
// full strength, which gives the crags. CPU twin: src/engine/range.h / range.cpp - KEEP IN STEP (test [range]).
// Needs scene_ubo.glsl. The terrain also takes the ray test (RANGE_RAY, after volcano.glsl); a mesh only the climate.
layout(set = 0, binding = 83) uniform sampler2D u_range;
const vec2  kRangeSize = vec2(4096.0, 512.0);          // along (south), across (west)
const float kRangeCell = 32.0;
const float kRangeEast = -5600.0;                      // home x of its east side; it runs west from there
const float kRangeNorth = -65536.0;                    // home z of its north end
// Home coordinates in two parts (a constant and a small one): exact to a millimetre in any chart. False: not near home.
bool range_at(vec2 wp, out vec2 P0, out vec2 P1) {
    vec2 A = vec2(0.0), B = wp;
    if (scene.globe_info.x > 0.5) {
        if (scene.ring_info.x < 0.5) return false;
        vec2 l = wp - scene.ring_info.yz;
        A = scene.ring_h0.xy; B = vec2(dot(scene.ring_j.xy, l), dot(scene.ring_j.zw, l));
    }
    P0 = vec2(A.y - kRangeNorth, kRangeEast - A.x); P1 = vec2(B.y, -B.x);
    vec2 q = P0 + P1;
    return all(greaterThan(q, vec2(48.0))) && all(lessThan(q, kRangeSize * kRangeCell - 48.0));
}
float range_read(vec2 rg) { return dot(rg, vec2(65280.0, 255.0)) / 64.0; }      // (two bytes: R the high one)
float rangeHeight(vec2 wp) {
    vec2 P0, P1;
    if (!range_at(wp, P0, P1)) return 0.0;
    vec2 i = floor((P0 + P1) / kRangeCell - 0.5);
    vec2 f = ((P0 - (i + 0.5) * kRangeCell) + P1) / kRangeCell;
    // a cubic B-spline: no facets, a slope without steps
    vec2 g = 1.0 - f;
    vec2 w0 = g * g * g / 6.0, w3 = f * f * f / 6.0;
    vec2 w1 = (4.0 - 6.0 * f * f + 3.0 * f * f * f) / 6.0, w2 = 1.0 - w0 - w1 - w3;
#if !defined(VIBE_WATER) && !defined(VIBE_WATER_PASS)
    // (exact, for slopes over 2 cm and the mesh's corners: the sampler's own blend moves in 1/256 of a texel = 9 cm steps.
    //  Four reads of 2 x 2 texels, each byte apart)
    float h = 0.0;
    for (int q = 0; q < 4; ++q) {
        vec2 at = (i + vec2(float(q & 1), float(q >> 1)) * 2.0) / kRangeSize;
        vec4 v = (textureGather(u_range, at, 0) * 65280.0 + textureGather(u_range, at, 1) * 255.0) / 64.0;
        vec2 wx = (q & 1) == 0 ? vec2(w0.x, w1.x) : vec2(w2.x, w3.x), wy = (q >> 1) == 0 ? vec2(w0.y, w1.y) : vec2(w2.y, w3.y);
        h += dot(v, vec4(wx.x * wy.y, wx.y * wy.y, wx.y * wy.x, wx.x * wy.x));
    }
#else
    vec2 s0 = w0 + w1, s1 = w2 + w3;
    vec2 a = (i - 0.5 + w1 / s0) / kRangeSize, c = (i + 1.5 + w3 / s1) / kRangeSize;
    float h = s0.y * (s0.x * range_read(textureLod(u_range, a, 0.0).rg) + s1.x * range_read(textureLod(u_range, vec2(c.x, a.y), 0.0).rg))
            + s1.y * (s0.x * range_read(textureLod(u_range, vec2(a.x, c.y), 0.0).rg) + s1.x * range_read(textureLod(u_range, c, 0.0).rg));
#endif
    return h;
}
// The height the climate sees at ground height y: woods to about 450 m, then turf and rock, snow on the summits alone
// (the lowland's rules, written for hills of 200 m, moved up the mountain). Twin: engine/range.h climate.
float rangeClimateY(float y, vec2 wp) {
    y = green_height(y, wp);      // (a place's own hill: scene_ubo.glsl)
    float R = rangeHeight(wp);
    if (R <= 0.0) return y;
    float low = min(y, 48.0);
    return max(low, y - min(R, 430.0 + 0.62 * (R - 430.0)) - 45.0 * smoothstep(40.0, 260.0, R));
}
#ifdef RANGE_RAY
// Can this ray meet the range within `reach`? (its box, up to the volcano's ceiling)
bool rangeRay(vec3 ro, vec3 rd, float reach, out float enter) {
    enter = 0.0;
    vec2 o = ro.xz, d = rd.xz;
    if (rm_far_chart()) {
        if (!rm_ring()) return false;
        o = rm_ring_hp(ro.xz); d = vec2(dot(scene.ring_j.xy, rd.xz), dot(scene.ring_j.zw, rd.xz));
    }
    vec3 lo = vec3(kRangeEast - kRangeSize.y * kRangeCell, -1000.0, kRangeNorth), hi = vec3(kRangeEast - 1000.0, brunaCeiling, -kRangeNorth);
    vec3 e = vec3(o.x, ro.y, o.y), v = vec3(d.x, rd.y, d.y);
    v = mix(v, vec3(1e-6), lessThan(abs(v), vec3(1e-6)));
    vec3 a = (lo - e) / v, b = (hi - e) / v, n = min(a, b), x = max(a, b);
    enter = max(max(n.x, n.z), max(n.y, 0.0));
    return enter < min(min(x.x, x.z), min(x.y, reach));
}
#endif
