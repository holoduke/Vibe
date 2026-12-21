// One list grows from each end of a shared allocation. With only
// per-vertex attributes, firstInstance is a logical address used solely
// by veg.vert. Keep every live gl_InstanceIndex nonnegative (signed int).
#ifdef __cplusplus
#pragma once
namespace vibe::veglod {
using uint = unsigned;
#define VEG_SLOT_FN constexpr
#else
#define VEG_SLOT_FN
#endif

const uint veg_slot_limit=1u<<30u;
VEG_SLOT_FN uint veg_reverse_base(uint endExclusive) {
    return 0x80000000u-endExclusive;
}
VEG_SLOT_FN uint veg_physical_slot(uint logical) {
    uint reverse=0x7fffffffu-logical;
    return logical<reverse ? logical : reverse;
}

#undef VEG_SLOT_FN
#ifdef __cplusplus
}
#endif
