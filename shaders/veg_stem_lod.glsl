// The vertex shader closes a non-pine stem completely below 0.45 px.
// The last two shrub index lists omit only complete triangles below the
// specified radius. Both lists use the same vertices as bucket 6.
#ifdef __cplusplus
#pragma once
namespace vibe::veglod {
using uint = unsigned;
#define STEM_FN inline
#else
#define STEM_FN
#endif

STEM_FN float shrub_stem_radius(uint level) {
    return level == 8u ? 0.050f : (level == 7u ? 0.025f : 0.0f);
}

// veg.vert divides diameter by 2 * distance / render height. Leave a
// margin for rounding. A larger plant can still use the intermediate
// list, or the complete stem mesh with identical leaf fades.
STEM_FN uint shrub_stem_level(uint level, float distance_m, float scale, float height_px) {
    if (level < 7u) return level;
    if (height_px <= 0.0f) return 6u;
    float limit = 0.44f * distance_m;
    if (level == 8u && shrub_stem_radius(8u) * scale * height_px < limit) return 8u;
    return shrub_stem_radius(7u) * scale * height_px < limit ? 7u : 6u;
}

#undef STEM_FN
#ifdef __cplusplus
} // namespace vibe::veglod
#endif
