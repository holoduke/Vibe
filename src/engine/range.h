#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

// THE LONG RANGE behind the volcano (2026-12-22): 130 km of mountains parallel to the coast, baked by tools/range.
// The CPU twin of shaders/range.glsl - KEEP IN STEP. Home coordinates (m).
namespace vibe::range {
inline constexpr int   width = 4096, depth = 512;      // samples along (south) and across (west)
inline constexpr float cell = 32.0f, east = -5600.0f, north = -65536.0f;
const std::vector<uint16_t>& field();                  // 1/64 m; empty when the file is missing (no range then, on either side)
float lookup(double hx, double hz);
// Its height over the plain at a place (0 outside it).
inline float height(double hx, double hz) {
    if (!(hx < double(east) - 48.0) || hx <= double(east) - double(depth) * cell + 48.0 || hz <= double(north) + 48.0 || hz >= -double(north) - 48.0) return 0.0f;
    return lookup(hx, hz);
}
// How much of the landscape formula's relief stands on it (0 the plain's, 1 a mountain's).
inline float relief(float h) { const float t = std::clamp((h - 40.0f) / 220.0f, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
// The height the climate sees at ground height y: woods to about 450 m, then turf and rock, snow on the summits alone.
inline float climate(float y, double hx, double hz) {
    const float R = height(hx, hz);
    if (R <= 0.0f) return y;
    return std::max(std::min(y, 48.0f), y - std::min(R, 430.0f + 0.62f * (R - 430.0f)) - 45.0f * relief(R));
}
} // namespace vibe::range
