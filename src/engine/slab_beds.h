#pragma once
// THE SLAB ROCK'S BEDS (the limestone pavements and the level slabs by the streams: world_props.cpp, mesh by
// world_props_meshes.inl build_slab_rock). Pure numbers - tests/test_rock_rule.cpp holds them to the rule.
//
// 2026-12-14, the owner: "the horizontal slabs of rock near river are too thin. make thicker variants. or less
// deep and same thickness. but more as one piece. it's a bit weird now." They were up to four plates 0.2 - 0.29
// (unit scale) thick on a 2.2 wide footprint, each shifted up to 0.45 sideways off the one under it, laid as wide
// as 16 m and squashed to a third: knife-thin black plates fanned out like a dropped stack. Now
//   * two or three beds, each 0.38 - 0.46 thick on a 2.0 - 0.95 wide footprint;
//   * every bed overlaps the one under it by a third of its thickness (one fused body, no gap or seam between),
//     shifted at most 0.1 - an upper bed stays inside the lower one (no overhanging lip, no floating edge);
//   * the lips are rounded off by a wider chamfer;
//   * and the bottom bed reaches below the piece's origin, so the sunk rock has no underside to show.
// The pavements are laid smaller and less squashed (pavement_size / pavement_squash): a bed is 0.35 - 1 m thick.
#include <glm/glm.hpp>

#include <vector>

namespace slabrock {

inline float h1(float x) { float p = glm::fract(x * 0.1031f); p *= p + 33.33f; p *= p + p; return glm::fract(p); }

struct Bed { float yc, th; glm::vec2 off; float ang[5], rad[5]; float r; };   // th: HALF the thickness (without the chamfer's 0.018)

constexpr float kOrigin = 0.35f;     // (the beds' y is measured from this height of the piece)
constexpr float kChamfer = 0.07f;    // (the rounded lip, unit scale; was 0.035)

inline std::vector<Bed> beds(float seed) {
    std::vector<Bed> out;
    for (int i = 0; i < 3; ++i) {
        const float fi = float(i);
        const float h = h1(seed + fi * 7.3f);
        if (i == 2 && h < 0.45f) break;
        Bed b;
        b.th = 0.17f + 0.04f * h1(seed + fi * 2.9f);
        b.yc = -0.30f + 0.24f * fi;
        b.r  = 1.0f - 0.26f * fi - 0.06f * h;
        b.off = (glm::vec2(h1(seed + fi * 3.1f), h1(seed + fi * 5.7f)) - 0.5f) * 0.05f * fi;
        for (int k = 0; k < 5; ++k) {
            b.ang[k] = h * 6.2832f + float(k) * 1.2566f + (h1(seed + fi + float(k) * 1.7f) - 0.5f) * 0.5f;
            b.rad[k] = b.r * (0.84f + 0.16f * h1(seed + fi * 4.1f + float(k)));
        }
        out.push_back(b);
    }
    return out;
}

// A pavement's scale (u: 0..1; was 3.5 - 8) and its vertical squash (u: 0..1; was 0.26 - 0.42).
inline float pavement_size(float u) { return 2.6f + 2.6f * u; }
inline float pavement_squash(float u) { return 0.5f + 0.2f * u; }

// THE WORN KIT'S BANK SHELF (tools/rocks/make_formations.py blockout_bank_shelf: three level slabs 0.55 thick at scale
// 1, stepping down to the water). Scaled down to a small stream rock (place_river_worn swaps a pile below a stream's
// step for it, at about half size) its slabs were 0.15 - 0.3 m plates stacked like dropped tiles. A shelf is only laid
// where its slabs come out at least kMinShelfSlab thick; a smaller one is a whaleback (one rounded piece) instead.
constexpr float kShelfSlab = 0.55f;          // (a shelf slab's thickness at scale 1)
constexpr float kMinShelfSlab = 0.45f;       // (m)
inline float shelf_min_scale() { return kMinShelfSlab / kShelfSlab; }
inline bool shelf_ok(float scale) { return kShelfSlab * scale >= kMinShelfSlab - 1e-4f; }

}  // namespace slabrock
