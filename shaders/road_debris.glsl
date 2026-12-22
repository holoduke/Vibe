// Offset is measured in road width units, 5.5 at the edge of the surface.
// Kinds 18 and 19 are loose paper and tyre tread. Keep cans and rubber out
// of the travelled lanes. The same selection runs in tests/test_plant_lists.cpp.
#ifdef __cplusplus
inline
#endif
int road_pick(float offset, bool dirt, float trees, float autumn, float pocket,
              float roll, float material) {
    float edge = offset < 3.65f ? 0.f : offset < 5.45f ? (offset-3.65f)/1.8f : 1.f;
    float drift = (0.25f + 0.75f*pocket) * (0.55f + 0.45f*trees);
    float chance = (dirt ? .046f : .011f) + edge*(.12f+.78f*drift);
    if (roll >= chance) return -1;
    float leaves = .12f + trees*(.22f+.24f*autumn) + .13f*autumn;
    if (material < leaves) return 1;
    if (offset < 4.2f) return 6;
    if (dirt) return material > .82f ? 0 : 6;
    if (material > .965f) return 5;
    if (material > .875f) return 18;
    if (material > .813f) return 19;
    if (material > .745f && trees > .22f) return 0;
    return 6;
}

#ifdef __cplusplus
inline
#endif
int paving_pick(float edge, float pocket, float roll, float material) {
    if (roll >= .023f + (.055f+.32f*edge)*pocket) return -1;
    return material < .27f ? 5 : material < .68f ? 18 : 1;
}

#ifndef __cplusplus
// The same nearest-first strips as on_hard. Test a junction against the
// innermost lane of either road. Zero-width entries protect decks and tracks.
vec2 road_at(uint PB, vec2 xz, float h, float dist) {
    uint start = uint(P_PIX.z + .5) + 32u;
    vec4 H = par[start];
    uint first = start + uint(H.w);
    vec2 hit = vec2(100.0,0.0);
    for (uint i=0u; i<uint(H.y); ++i) {
        vec4 b = par[first + 2u*i + 1u];
        if (b.y > dist+.32) break;
        vec4 seg = par[first + 2u*i];
        vec2 ab = seg.zw-seg.xy, delta = xz-seg.xy;
        float t = clamp(dot(delta,ab)/max(dot(ab,ab),1e-6),0.,1.);
        float d = length(delta-t*ab);
        if (b.z == 0.) {
            if (d < b.x+.3) return vec2(0.);
            continue;
        }
        // Exclude the ground under overpasses and the banks beyond the bed.
        if (d > b.x || abs(b.w-h) > 1.4) continue;
        float offset = d/abs(b.z);
        if (offset < hit.x) hit = vec2(offset,b.z);
    }
    if (hit.y == 0.) return vec2(0.);
    for (uint i=0u; i<uint(H.x); ++i) {
        vec4 box = par[start+1u+i];
        if (all(greaterThan(xz,box.xy-.3)) && all(lessThan(xz,box.zw+.3))) return vec2(0.);
    }
    return hit;
}
#endif
