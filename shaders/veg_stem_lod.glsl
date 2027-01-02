// The vertex shader closes pine branches below 0.12 px and other stems
// below 0.24 px (0.06 in winter: nothing hides the end of a bare limb).
// Only filtered index lists can omit those triangles.
// The built meshes stay complete for close views and ray tracing.
// KEEP IN STEP with veg.vert, "A twig thinner than a pixel is not drawn".
// (2027-01-02: it said 0.45 for all but pines; veg.vert had gone to 0.24
//  with the thicker limbs, so a wood's thinner limbs went at a stroke.)
#ifdef __cplusplus
#pragma once
namespace vibe::veglod {
using uint = unsigned;
#define STEM_FN inline
#else
#define STEM_FN
#endif

// The widest diameter (px) that is surely closed. `winter` 0 .. 1: SceneUBO season.w.
STEM_FN float stem_closed_px(bool pine, float winter) {
    return pine ? 0.117f : 0.235f - 0.18f * winter;
}

STEM_FN float shrub_stem_radius(uint level) {
    return level == 8u ? 0.0267f : (level == 7u ? 0.0133f : 0.0f);
}

// veg.vert divides diameter by 2 * distance / render height. Leave a
// margin for rounding. A larger plant can still use the intermediate
// list, or the complete stem mesh with identical leaf fades.
STEM_FN uint shrub_stem_level(uint level, float distance_m, float scale, float height_px, float winter) {
    if (level < 7u) return level;
    if (height_px <= 0.0f) return 6u;
    float limit = stem_closed_px(false, winter) * distance_m;
    if (level == 8u && shrub_stem_radius(8u) * scale * height_px < limit) return 8u;
    return shrub_stem_radius(7u) * scale * height_px < limit ? 7u : 6u;
}

// Model-space radius in metres. Only the distances at which these lists
// become useful depend on tuning. The width test below decides safety.
STEM_FN float tree_stem_radius(uint level, bool pine) {
    float r = level == 3u ? 0.012f : (level == 5u ? 0.020f :
             (level == 7u ? 0.032f : (level == 8u ? 0.046f : 0.0f)));
    return pine ? r : r * 2.0f;
}

STEM_FN uint tree_stem_level(uint level, bool pine, float distance_m, float scale, float height_px, float winter) {
    if (level < 3u || level == 4u || level == 6u) return level;
    float limit = stem_closed_px(pine, winter) * distance_m;
    float pixels = scale * height_px;
    if (pixels > 0.0f) {
        if (tree_stem_radius(level, pine) * pixels < limit) return level;
        if (level == 8u && tree_stem_radius(7u, pine) * pixels < limit) return 7u;
    }
    // Same vertices, same detail fade. The parent includes all tubes.
    return level >= 7u ? 6u : level - 1u;
}

// Use the same width test for the main mesh and outgoing wood.
STEM_FN uint plant_stem_level(uint level,float species,float distance_m,float scale,float height_px,float winter) {
    return species>1.5f ? shrub_stem_level(level,distance_m,scale,height_px,winter)
                        : tree_stem_level(level,species<.5f,distance_m,scale,height_px,winter);
}

#undef STEM_FN
#ifdef __cplusplus
} // namespace vibe::veglod
#endif
