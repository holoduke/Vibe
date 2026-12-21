// A distance fade clips both levels to the same part of the noise range.
// Split what remains between them, including during an arrival or exit.
#ifdef __cplusplus
#pragma once
namespace vibe::rock_lod {
#define PART_FN inline
#else
#define PART_FN
#endif

PART_FN bool part_coverage_drop(float noise, float fade, float hide, bool old_level) {
    float coverage = 1.0f - hide;
    if (noise >= coverage) return true;
    if (fade == 0.0f) return false;
    if (fade < 0.0f) return noise < -fade * coverage;
    return old_level ? noise < fade * coverage : noise >= fade * coverage;
}

#undef PART_FN
#ifdef __cplusplus
}
#endif
