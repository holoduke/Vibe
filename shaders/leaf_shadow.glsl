// Receiver-space blends shared by terrain, the visibility pass and inline lighting.
#ifndef VIBE_LEAF_SHADOW_GLSL
#define VIBE_LEAF_SHADOW_GLSL
#ifdef __cplusplus
namespace vibe::veglod {
#define LS_FN inline
#else
#define LS_FN
#endif

LS_FN float leaf_ramp(float d, float start, float end_m) {
    if (d <= start) return 0.f;
    if (d >= end_m) return 1.f;
    float t = (d - start) / (end_m - start);
    return t * t * (3.f - 2.f * t);
}

LS_FN float leaf_sun_weight(int mode, float d) {
    if (mode == 1) return leaf_ramp(d, 52.f, 88.f);
    if (mode == 3) return leaf_ramp(d, 90.f, 140.f);
    return mode == 2 ? 1.f : 0.f;
}

LS_FN float leaf_probe_weight(int mode, float d) {
    if (mode == 3) return leaf_ramp(d, 26.f, 46.f);
    return mode == 0 ? 0.f : 1.f;
}

// An open ray may have crossed several cutouts. The solid approximation
// would block it once, so apply the blend once to the whole ray.
LS_FN float leaf_visibility(bool crossed, float weight) {
    return crossed ? 1.f - weight : 1.f;
}

// The first two samples survive the first budget cut. Every receiver
// keeps its first sample, including the single-ray reconstruction path.
LS_FN float sun_sample_weight(int index, float two, float one) {
    return index == 0 ? 1.f : (index == 1 ? 1.f - one : 1.f - two);
}

LS_FN float sun_sample_total(int count, float two, float one) {
    float tail = count > 2 ? float(count - 2) * (1.f - two) : 0.f;
    return 1.f + (count > 1 ? 1.f - one : 0.f) + tail;
}

#undef LS_FN
#ifdef __cplusplus
}
#endif
#endif
