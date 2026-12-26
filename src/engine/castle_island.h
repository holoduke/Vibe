#pragma once
// THE CASTLE'S ISLAND (2026-12-26; the owner: "the base of the castle is too square"). The land's own rule lifts a SQUARE pad for the
// castle (terrain.cpp rm_terrain, the shaders' plateauWeight), and that square was the shore. This puts an island round it: an
// irregular outline (three slow lobes and a faster one, so no two sides are alike), level with the castle's floor inside, a few
// decimetres of rise and fall on the strip outside the walls, and a bank that runs into the lake - short and steep on one side, a long
// shallow tongue on another. It is laid on the STORED heights after the baseline is taken (places/world.cpp), so the shader, the
// physics, the grass and the bakes all have it as a difference, like the castle road's cut: no shader knows of it.
#include <algorithm>
#include <cmath>

namespace vibe::castle_island {

constexpr float kTop = 22.0f;          // the castle's floor (HeightmapParams::plateau_height)
constexpr float kReach = 52.0f;        // beyond this from the castle's middle the land is as it was
constexpr float kInside = 10.5f;       // the courtyard: its ground lies under the floor (world.cpp kSinkR)

struct Edge { float top, bank; };      // from the middle to where the bank begins; how wide the bank is

inline Edge edge(float x, float z) {
    const float r = std::max(std::hypot(x, z), 1e-3f), c = x / r, s = z / r;
    const float c2 = c * c - s * s, s2 = 2.0f * s * c, c3 = c2 * c - s2 * s, s3 = s2 * c + c2 * s, c5 = c3 * c2 - s3 * s2, s5 = s3 * c2 + c3 * s2;
    Edge e;
    e.top = 21.5f + 1.5f * (0.8f * c2 + 0.6f * s2) + 1.3f * (0.3f * c3 - 0.95f * s3) + 0.6f * (0.6f * c5 + 0.8f * s5);
    e.bank = 9.0f + 3.0f * (0.6f * c3 + 0.8f * s3) + 1.6f * (0.9f * c2 - 0.4f * s2);
    return e;
}

// The ground there: h the land's own height.
inline float ground(float h, float x, float z) {
    const float r = std::hypot(x, z);
    if (r > kReach || std::max(std::abs(x), std::abs(z)) < kInside) return h;
    const Edge e = edge(x, z);
    const float u = std::clamp((r - e.top) / e.bank, 0.0f, 1.0f), k = u * u * (3.0f - 2.0f * u);
    // (hummocks: nothing at the walls' feet, whole at the bank)
    const float w = std::clamp((r - 17.0f) / 9.0f, 0.0f, 1.0f);
    const float n = std::sin(x * 0.61f + 1.3f * std::sin(z * 0.27f)) * std::sin(z * 0.53f + 1.1f * std::sin(x * 0.31f)) + 0.5f * std::sin(x * 1.37f + z * 0.9f) * std::sin(z * 1.21f - x * 0.6f);
    const float top = kTop - w * (0.28f - 0.17f * n);
    return std::max(h, top + (h - top) * k);
}

}  // namespace vibe::castle_island
