// Outdoor tree and shrub transitions. Keep the existing 9-bit mesh/card cutoff.
// For the coarser mesh only, bits 21..27 of the visible ID describe how
// much of its wood to give to the previous level. Leaves ignore the split.
#ifdef __cplusplus
#pragma once
namespace vibe::veglod {
using uint = unsigned;
#define WOOD_FN inline
#else
#define WOOD_FN
#endif

const uint wood_id_limit=1u<<21u;
const uint wood_levels=6u;

// Bucket 1 only replaces a tree's root collar. Shrubs first change
// their underlying branch mesh at bucket 2. Negative phases mark pots.
WOOD_FN bool wood_transition(uint lod,float species,float phase) {
    return phase>=-.5f && species<2.5f &&
           ((lod==1u && species<1.5f) || lod==2u || lod==4u || lod==6u);
}

WOOD_FN float wood_ramp(float t) {
    if (t<=0.f) return 0.f;
    if (t>=1.f) return 1.f;
    return t*t*(3.f-2.f*t);
}

// Start on the coarse side so no half-grown leaves are taken from a
// mesh whose generator has already omitted them. Both ends have zero slope.
WOOD_FN uint wood_share(uint lod,float detail,float rootPixels) {
    float f;
    if (lod==1u) {
        // Either detail or root size can have triggered the cheaper collar.
        float a=wood_ramp((rootPixels-13.f)/3.f);
        float b=wood_ramp((detail-.61f)/.09f);
        f=a<b?a:b;
    } else {
        float edge=lod==2u?.50f:(lod==4u?.22f:(lod==6u?.09f:0.f));
        if (edge==0.f || detail>edge) return 0u;
        f=wood_ramp((detail/edge-.88f)/.12f);
    }
    return uint(f*127.f+.5f);
}

WOOD_FN uint wood_cut(uint share,uint mesh) {
    return (share*mesh+63u)/127u;
}

// A negative value encodes the interval [cut, mesh) in an exact float.
// The matching fine draw already uses [0, cut) via the ordinary fade.
WOOD_FN float wood_interval(uint cut,uint mesh) {
    return -float((mesh<<9u)|cut);
}
WOOD_FN bool wood_outside(float interval,float noise) {
    uint bits=uint(-interval);
    return noise<float(bits&511u)/511.f || noise>=float(bits>>9u)/511.f;
}

#undef WOOD_FN
#ifdef __cplusplus
}
#endif
