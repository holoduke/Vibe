// One 32-bit word per visible slot, shared by both cullers and veg.vert.
// The culler discards hide == 32 before emitting. All other inputs are [0,1].
#ifdef __cplusplus
#pragma once
namespace vibe::veglod {
using uint = unsigned;
#define VEG_DRAW_FN inline
#else
#define VEG_DRAW_FN
#endif

VEG_DRAW_FN uint veg_draw_pack(float detail, float blend, uint hide, float stand) {
    return uint(detail * 1023.f) | (uint(blend * 511.f + .5f) << 10u)
         | (hide << 19u) | (uint(stand * 255.f + .5f) << 24u);
}
VEG_DRAW_FN float veg_draw_detail(uint v) { return float(v & 1023u) / 1023.f; }
VEG_DRAW_FN float veg_draw_blend(uint v)  { return float((v >> 10u) & 511u) / 511.f; }
VEG_DRAW_FN float veg_draw_hide(uint v)   { return float((v >> 19u) & 31u); }
VEG_DRAW_FN float veg_draw_stand(uint v)  { return float(v >> 24u) / 255.f; }
// Two levels blending: the share each shows, f = the finer one's weight. Together over 1 all the way: a crown never thins out half way.
VEG_DRAW_FN float veg_share(float finer, float f) { float s = 1.7f * (finer > 0.5f ? f : 1.0f - f); return s < 1.0f ? s : 1.0f; }

#undef VEG_DRAW_FN
#ifdef __cplusplus
}
#endif
