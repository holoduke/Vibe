#pragma once
// LAND THAT STAYS GREEN HOWEVER HIGH IT STANDS (2026-12-30; docs/systems/hosting-a-sector.md "Ground of your own"; place.pkg `climate <m> <y>`).
// What grows on the land and where its snow lies goes by height: turf over some 60 m, bare stone and old snow from 122 m on. A hill that a place heaps up
// for its view would get a white top beside green ones as high as it was. Within <m> of such a place the land has the climate of <y> m at most.
// The shaders' twin: scene_ubo.glsl green_height - KEEP IN STEP (tests/test_green_land.cpp).
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace vibe::green_land {

constexpr int   kMost = 2;             // places at once (scene.green_land)
constexpr float kLeft = .12f;          // of what is over <y> so much still counts: a high meadow is a little drier than a low one
struct Spot { float x = 0, z = 0, r = 0, y = 0; };      // home coordinates (r 0: none)

inline std::array<std::atomic<float>, 4 * kMost>& kept() { static std::array<std::atomic<float>, 4 * kMost> v{}; return v; }
inline void set(const std::array<Spot, kMost>& s) {
    for (size_t i = 0; i < size_t(kMost); ++i) { kept()[4 * i + 2] = 0.0f; kept()[4 * i] = s[i].x; kept()[4 * i + 1] = s[i].z; kept()[4 * i + 3] = s[i].y; kept()[4 * i + 2] = s[i].r; }
}
inline float one(float h, float d, float r, float y) {
    if (h <= y || d >= r) return h;
    float t = std::clamp((d / r - .75f) / .25f, 0.0f, 1.0f); t = t * t * (3.0f - 2.0f * t);
    return h - (1.0f - kLeft) * (1.0f - t) * (h - y);
}
// The height the climate sees at (x, z) (home coordinates), ground height h.
inline float height(float h, double x, double z) {
    for (size_t i = 0; i < size_t(kMost); ++i) if (const float r = kept()[4 * i + 2]; r > 0.0f && h > kept()[4 * i + 3])
        h = one(h, float(std::hypot(x - double(kept()[4 * i].load()), z - double(kept()[4 * i + 1].load()))), r, kept()[4 * i + 3]);
    return h;
}

}  // namespace vibe::green_land
