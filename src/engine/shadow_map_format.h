#pragma once
// The depth format of the shadow maps that are drawn from a light: the sun's map with its cache of
// still casters (sun_shadow.cpp) and the small casters' five layers (clutter_shadow.cpp).
//
// They were 32-bit float: 64 + 64 + 80 MB at the default sizes (4096 x 4096 twice, 5 x 2048 x 2048).
// 16-bit halves that. Whether 16 bits are enough is a matter of numbers, not of taste: a map's depth
// is stored in steps of range / 65535, a caster's depth lands at most half a step off, and the
// pipelines' constant depth bias adds a fixed number of steps on top. Every reader subtracts its own
// bias before the compare; while that bias is larger than what 16 bits can be off, no surface shadows
// itself (acne) and no shadow comes loose from its caster by more than the reader's bias already
// allowed (peter-panning). `d16_error_m` is that worst case and tests/test_shadow_map_format.cpp
// holds each map's range and its readers' smallest bias against it. The sun's and the small casters'
// ranges are the constants below, so changing one is caught; the readers' biases live in the shaders
// and the test has COPIES of them as numbers - a shader that lowers its bias is NOT caught: change the
// test's number with it and run it.
//
// VIBE_SHADOW_D32=1: 32-bit float as before (to compare pictures).
// Header-only besides the Vulkan format enum; no engine state.

#include <vulkan/vulkan.h>

#include <cstdlib>

namespace vibe::shadowfmt {

// The sun map's depth range along the sun's axis, metres: this far behind the window's centre toward
// the sun and this far in front of it (sun_shadow.cpp uses these for the projection).
constexpr float kSunDepthBack = 600.0f, kSunDepthFront = 400.0f;
// The small casters' maps (layers 0 and 1): +- this far along the sun's axis (clutter_shadow.cpp).
constexpr float kClutterDepth = 60.0f;

// How far a depth read back from a 16-bit map can be from the caster's true depth, in metres, for a
// map whose depth is linear over `range_m` and drawn with a constant depth bias of `bias_steps`
// (vkCmdSetDepthBias's unit is one step of the format): half a step of rounding plus the bias.
constexpr float d16_error_m(float range_m, float bias_steps) {
    return range_m / 65535.0f * (0.5f + bias_steps);
}

// The same for a perspective map with near plane `n` and far plane `f` at distance `w` from the
// light (depth = f / (f - n) * (1 - n / w), so one step of depth is w^2 * (f - n) / (f * n) metres).
constexpr float d16_error_persp_m(float n, float f, float w, float bias_steps) {
    return w * w * (f - n) / (f * n) / 65535.0f * (0.5f + bias_steps);
}

inline bool want_d32() {
    static const bool b = std::getenv("VIBE_SHADOW_D32") != nullptr;      // VIBE_SHADOW_D32=1: the sun's and the small casters' shadow maps as 32-bit float, as before 2026-12-20 (to compare with the 16-bit maps)
    return b;
}
inline VkFormat format() { return want_d32() ? VK_FORMAT_D32_SFLOAT : VK_FORMAT_D16_UNORM; }

}  // namespace vibe::shadowfmt
