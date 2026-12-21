// Use a stable wind envelope for detail. Gusts change the instantaneous
// motion, never the level. Preserve the local 64 m wind field and footprints.
// Shared by the GPU culler and tests/test_veg_lod.cpp.
#ifdef __cplusplus
#pragma once
#include <algorithm>
namespace vibe::veg_motion {
using std::min;
using std::max;
#define MOTION_FN inline
#else
#define MOTION_FN
#endif

MOTION_FN float forest_ramp(float t) {
    t = min(max(t, 0.f), 1.f);
    return t*t*(3.f-2.f*t);
}

MOTION_FN float forest_motion(float metres, float height, float pixels, float strength, bool leaf) {
    float local = forest_ramp((metres - height - 64.f) / 16.f);
    // Estimate a spray's movement separately from the branch swing
    // (kVegBranchW * 0.2 * 2 in veg_wind.glsl). Keep large crowns alive.
    float amplitude = leaf ? min(.16f, .015f + .012f * height) : .024f * height;
    float shift = amplitude * min(1.f, 1.55f * strength) * pixels / max(metres - height, 1.f);
    float resolved = forest_ramp((shift - .42f) / .58f);
    return 1.f - local * (1.f - resolved);
}

#ifdef __cplusplus
} // namespace vibe::veg_motion
#endif
#undef MOTION_FN
