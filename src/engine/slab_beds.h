#pragma once
// HOW THICK A LEVEL SLAB OF ROCK IS (the bare rock in the turf: world_props.cpp; the shelves by the streams: rock_formations.cpp).
// Pure numbers - tests/test_rock_rule.cpp holds them to the rule.
//
// 2026-12-14, the owner: "the horizontal slabs of rock near river are too thin. make thicker variants. or less
// deep and same thickness. but more as one piece. it's a bit weird now." The bare rock is laid smaller and less squashed since
// (pavement_size / pavement_squash); since 2026-12-31 it is a photo-scanned block (engine/cliff_assets.h kScattered), not plates laid on each other.
namespace slabrock {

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
