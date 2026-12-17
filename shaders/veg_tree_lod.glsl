// Shared by the camera cull, vertex shader and sun projection. See engine/veg_lod.h.
// Leave one metre beyond the end of relief for centre evaluation differences.
const float kVegReliefEnd = 300.0;
const float kVegFlatDistance = kVegReliefEnd + 1.0;
float veg_reach_presence(float encoded, float d) {
    float rf = encoded - floor(encoded + 0.5);
    if (rf < 0.01) return 1.0;
    float reach = clamp((rf - 0.02) / 0.43, 0.0, 1.0) * 4096.0;
    return reach <= 0.0 ? 1.0 : 1.0 - smoothstep(reach * 0.86, reach, d);
}
float veg_tree_presence(float keep, float px, float d, float far_m) {
    if (d >= far_m) return 0.0;
    float e = smoothstep(0.86 * far_m, far_m, d);
    float thr = 0.72 + 0.58 * keep;
    return min(smoothstep(thr, 1.35 * thr, px), clamp((keep + 0.24 - 1.24 * e) / 0.24, 0.0, 1.0));
}
float veg_tree_growth(float d) { return 1.0 + 0.35 * smoothstep(1500.0, 3200.0, d); }
float veg_keep_number(vec4 ps, float phase) { return fract(phase * 7.3891 + ps.x * 0.37 + ps.z * 0.61); }
