// The vertex shader closes pine branches below 0.12 px and other stems
// below 0.45 px. Only filtered index lists can omit those triangles.
// The built meshes stay complete for close views and ray tracing.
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

// Model-space radius in metres. Only the distances at which these lists
// become useful depend on tuning. The width test below decides safety.
STEM_FN float tree_stem_radius(uint level, bool pine) {
    float r = level == 3u ? 0.012f : (level == 5u ? 0.020f :
             (level == 7u ? 0.032f : (level == 8u ? 0.046f : 0.0f)));
    return pine ? r : r * 3.75f;
}

STEM_FN uint tree_stem_level(uint level, bool pine, float distance_m, float scale, float height_px) {
    if (level < 3u || level == 4u || level == 6u) return level;
    float limit = (pine ? 0.117f : 0.44f) * distance_m;
    float pixels = scale * height_px;
    if (pixels > 0.0f) {
        if (tree_stem_radius(level, pine) * pixels < limit) return level;
        if (level == 8u && tree_stem_radius(7u, pine) * pixels < limit) return 7u;
    }
    // Same vertices, same detail fade. The parent includes all tubes.
    return level >= 7u ? 6u : level - 1u;
}

// Use the same width test for the main mesh and outgoing wood.
STEM_FN uint plant_stem_level(uint level,float species,float distance_m,float scale,float height_px) {
    return species>1.5f ? shrub_stem_level(level,distance_m,scale,height_px)
                        : tree_stem_level(level,species<.5f,distance_m,scale,height_px);
}

#undef STEM_FN
#ifdef __cplusplus
} // namespace vibe::veglod
#endif
