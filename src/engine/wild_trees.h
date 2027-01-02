#pragma once
// WILD TREES (2026-12-24, the owner: "more variation of trees. not tropical. we are in the north ... also in size.
// and much more trees in general. also smaller trees, bushes"). Two rules, shared by the home tile's planting
// (world_props.cpp) and the streamed cells (nature/veg_stream.cpp), so a wood is one wood across the border:
//
//   1. in_wood():  which of the closed woods' trees is one of the newer species. It never moves a tree.
//   2. tree_at() / bush_at():  a second, sparser grid of plants of its own: copses and lone trees in the open land,
//      young trees and shade bushes under the woods, dwarf trees up the hills where the woods have ended.
//
// The models are made by wild::spec (world_props.cpp build_veg_archetypes), in the order of Kind, after all others.
// Everything goes by HOME coordinates and integer lattices: the same plants from every chart and on every machine.
// Tests: tests/test_wild_trees.cpp `[wildtrees]`.
#include "engine/forest_stand.h"

#include <cstdint>

namespace vibe::wild {

enum Kind : int {
    // trees with needles or evergreen leaves (species 0) ...
    SilverFir, SpireSpruce, ScotsPine, StormPine, YoungSpruce, YoungFir, YoungPine, JuniperTree, HollyTree,
    // ... broadleaf trees (species 1) ...
    Beech, Alder, Aspen, YoungAspen, Rowan, Hawthorn, MountainBirch,
    // ... and bushes (species 2)
    DwarfPine, JuniperMat, Gorse, HawthornBush, HollyBush, RowanShoot, BeechShoot, KindCount
};
constexpr int kFirstBroad = Beech, kFirstBush = DwarfPine;
inline int species(int k) { return k < kFirstBroad ? 0 : k < kFirstBush ? 1 : 2; }
// Its name in a place's files (garden.h: `plant dwarf_pine ...`).
inline const char* name(int k) {
    static constexpr const char* n[KindCount] = { "silver_fir", "spire_spruce", "scots_pine", "storm_pine", "young_spruce", "young_fir", "young_pine", "juniper_tree", "holly_tree",
        "beech", "alder", "aspen", "young_aspen", "rowan", "hawthorn", "mountain_birch", "dwarf_pine", "juniper", "gorse", "hawthorn_bush", "holly_bush", "rowan_shoot", "beech_shoot" };
    return k >= 0 && k < KindCount ? n[k] : "";
}

// Cells of the foliage atlas' third sheet (tools/foliage/make_leaf_atlas3.py).
enum Leaf { ShrubLeaf = 7, RowanLeaf = 8, FirLeaf, BeechLeaf, JuniperLeaf, AspenLeaf, GorseLeaf, HawthornLeaf, HollyLeaf, LeafEnd };

// How each is grown (eztree.h TreeHabit): height (m), leaf cell, habit, age, crown width, foliage density, lean, roots.
struct Spec { float height; int leaf, habit; float age, crown, density, lean, roots; float girth = 1.0f, crook = 1.0f, fork = 0.0f; };      // (the last three: eztree.h TreeHabit)
inline Spec spec(int k) {
    switch (k) {
        case SilverFir:     return { 30.0f, FirLeaf,       3, 0.52f, 0.78f, 1.15f, 0.02f, 0.45f, 1.25f, 0.6f };
        case SpireSpruce:   return { 21.0f, stand::Spruce, 3, 0.34f, 0.47f, 1.12f, 0.03f, 0.35f };
        case ScotsPine:     return { 24.0f, stand::Pine,   4, 0.66f, 0.90f, 0.95f, 0.10f, 0.50f, 1.20f, 1.2f };
        case StormPine:     return {  6.8f, stand::Pine,   4, 0.90f, 1.45f, 0.75f, 0.34f, 0.80f, 1.45f, 1.9f };
        case YoungSpruce:   return {  3.4f, stand::Spruce, 3, 0.00f, 1.15f, 0.72f, 0.02f, 0.00f };
        case YoungFir:      return {  5.2f, FirLeaf,       3, 0.02f, 1.10f, 0.80f, 0.02f, 0.00f };
        case YoungPine:     return {  4.2f, stand::Pine,   4, 0.10f, 1.25f, 0.75f, 0.05f, 0.00f };
        case JuniperTree:   return {  3.6f, JuniperLeaf,   3, 0.00f, 0.62f, 0.85f, 0.04f, 0.00f };
        case HollyTree:     return {  5.6f, HollyLeaf,     1, 0.12f, 0.82f, 0.90f, 0.05f, 0.20f };
        case Beech:         return { 27.0f, BeechLeaf,     1, 0.66f, 1.00f, 1.05f, 0.04f, 0.95f, 1.15f, 0.8f };
        case Alder:         return { 15.0f, BeechLeaf,     1, 0.22f, 0.78f, 1.00f, 0.08f, 0.50f, 1.10f, 1.1f, 0.09f };
        case Aspen:         return { 20.5f, AspenLeaf,     2, 0.48f, 0.80f, 0.98f, 0.05f, 0.35f, 1.10f, 0.8f };
        case YoungAspen:    return {  5.4f, AspenLeaf,     2, 0.05f, 0.95f, 0.70f, 0.08f, 0.00f };
        case Rowan:         return {  7.2f, RowanLeaf,     1, 0.15f, 0.98f, 0.85f, 0.10f, 0.25f };
        case Hawthorn:      return {  4.8f, HawthornLeaf,  1, 0.70f, 1.15f, 0.80f, 0.24f, 0.45f, 1.30f, 1.8f };
        case MountainBirch: return {  5.2f, stand::Birch,  1, 0.48f, 1.05f, 0.75f, 0.22f, 0.35f, 1.00f, 1.6f, 0.08f };
        // (bushes: habit 0, the shrub algorithm; `crown` = how far its stems lean out, in degrees / 60)
        case DwarfPine:     return {  1.70f, stand::Pine,   0, 0.0f, 1.18f, 1.0f, 0.0f, 0.0f };
        case JuniperMat:    return {  0.95f, JuniperLeaf,   0, 0.0f, 1.28f, 1.0f, 0.0f, 0.0f };
        case Gorse:         return {  1.45f, GorseLeaf,     0, 0.0f, 0.85f, 1.0f, 0.0f, 0.0f };
        case HawthornBush:  return {  2.50f, HawthornLeaf,  0, 0.0f, 0.80f, 1.0f, 0.0f, 0.0f };
        case HollyBush:     return {  1.60f, HollyLeaf,     0, 0.0f, 0.75f, 1.0f, 0.0f, 0.0f };
        case RowanShoot:    return {  2.20f, RowanLeaf,     0, 0.0f, 0.55f, 1.0f, 0.0f, 0.0f };
        default:            return {  1.50f, ShrubLeaf,     0, 0.0f, 0.70f, 1.0f, 0.0f, 0.0f };      // BeechShoot
    }
}

// The model of each kind (-1: not made).
struct Models {
    int model[KindCount];
    Models() { for (int& m : model) m = -1; }
};

inline int one_of(const int* list, int n, float roll) { return list[std::min(int(roll * float(n)), n - 1)]; }
template <int N> int one_of(const int (&list)[N], float roll) { return one_of(list, N, roll); }

// 1. A tree of the closed woods at (x, z): its newer kind, or -1 for the one it has. Patches of ~100 m belong
// mostly to one species, as a wood does; about half of the trees keep the older kinds.
inline int in_wood(float x, float z, bool conifer, float above_water, float cover) {
    if (cover <= 0.08f) return -1;
    const float mix = stand::lattice(int(std::floor(x * 2.0f)) ^ 0x2C41, int(std::floor(z * 2.0f)) ^ 0x7B3);
    if (mix > 0.52f) return -1;
    const float n = 0.7f * stand::vnoise(x / 105.0f + 3.3f, z / 105.0f - 88.7f) + 0.3f * stand::vnoise(x / 31.0f - 9.1f, z / 31.0f + 61.0f)
                  + 0.35f * (mix / 0.52f - 0.5f);
    if (conifer) return n < 0.40f ? SilverFir : n < 0.60f ? SpireSpruce : ScotsPine;
    if (above_water < 7.0f + 5.0f * n) return Alder;
    return n < 0.44f ? Beech : n < 0.64f ? Aspen : Rowan;
}

// 2. The second grid. One try per kTreeCell / kBushCell metres in a 128 m cell of the home coordinates.
constexpr float kCell = 128.0f;
constexpr int   kTreeGrid = 22, kBushGrid = 27;
struct Try { float lx, lz, pick, which, size, rot, phase, rank; };      // (lx, lz: metres in the cell)
inline Try try_at(int cx, int cz, int i, int j, bool bush) {
    const int n = bush ? kBushGrid : kTreeGrid;
    uint32_t h = uint32_t(cx) * 0x9E3779B1u ^ (uint32_t(cz) + 0x7F4A7C15u) * 0x85EBCA77u ^ (uint32_t(j * n + i) + (bush ? 0x5A17u : 0x31C9u)) * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15; h |= 1u;
    auto u = [&h]() { h ^= h << 13; h ^= h >> 17; h ^= h << 5; return float(h >> 8) / 16777216.0f; };
    const float s = kCell / float(n);
    Try t;
    t.lx = (float(i) + 0.10f + 0.80f * u()) * s; t.lz = (float(j) + 0.10f + 0.80f * u()) * s;
    t.pick = u(); t.which = u(); t.size = u(); t.rot = u(); t.phase = u(); t.rank = u();
    return t;
}

struct Site {
    float x, z;             // home coordinates
    float alt;              // above the local water (m)
    float ny;               // the ground normal's y
    float cover;            // the closed woods here, 0..1
    float sunny;            // -1..1, + = faces south
    float allowed = 1.0f;   // 0 on a place that wants no woods .. 1
    float dry = 0.0f;       // engine/climate.h: 0 green country .. .7 the desert's edge .. 1
    float wadi = 0.0f;      // the floor of a dry river
    float sand = 0.0f;      // loose sand
    float lie = 0.0f;       // the lie of the land: +1 in a hollow .. -1 on a crest (land_lie.h; `alt` then is the height it grows as if at)
};
struct Plant { int kind = -1; float scale = 1.0f; };

// Where the last trees stand: 92 - 122 m over the water, ragged.
inline float tree_line(float x, float z) {
    return 92.0f + 22.0f * stand::vnoise(x / 170.0f + 5.7f, z / 170.0f + 31.0f) + 8.0f * stand::vnoise(x / 23.0f, z / 23.0f - 17.0f);
}
// Copses of the open land: 0 between them, 1 inside one. Whole stretches of ~1 km have few, so there are still views.
// They gather in the hollows and up the gullies, where the soil is, and leave the crests (2027-01-02: before, a noise alone said where).
inline float copse(float x, float z, float lie = 0.0f) {
    const float n = 0.16f * lie + 0.66f * stand::vnoise(x / 120.0f - 44.0f, z / 120.0f + 12.6f) + 0.34f * stand::vnoise(x / 34.0f + 71.0f, z / 34.0f - 3.0f);
    const float rich = stand::vnoise(x / 950.0f + 8.8f, z / 950.0f - 6.1f);
    return stand::smoothstep(0.63f - 0.18f * rich, 0.75f - 0.18f * rich, n);
}
// DRY COUNTRY (climate.glsl): the copses go first, then the lone trees stand further and further apart - broad, bent crowns -
// and in the desert there are only those on the floors of the dry rivers. Bushes hold out longer.
inline float dry_trees(float green, const Site& s) {
    const float few = 0.030f * (1.0f - stand::smoothstep(0.44f, 0.72f, s.dry)) + 0.0006f;
    return (stand::smoothstep(0.26f, 0.48f, s.dry) * (few - green) + green) * (1.0f - s.wadi) * (1.0f - s.sand) + 0.050f * s.wadi * (1.0f - s.sand);
}
inline float dry_bushes(float green, float thicket, const Site& s) {
    const float few = (0.030f + 0.11f * stand::smoothstep(0.52f, 0.80f, thicket)) * (1.0f - 0.90f * stand::smoothstep(0.55f, 0.80f, s.dry));
    return (stand::smoothstep(0.26f, 0.50f, s.dry) * (few - green) + green) * (1.0f - s.wadi) * (1.0f - 0.985f * s.sand) + 0.20f * s.wadi * (1.0f - s.sand);
}
constexpr float kMaxTree = 0.62f, kMaxBush = 0.48f;          // no density is over these: a pick beyond needs no question

inline Plant tree_at(const Site& s, const Try& t, float density) {
    Plant out;
    if (t.pick >= kMaxTree * density || s.alt < 2.5f || s.ny < 0.68f || s.allowed <= 0.0f) return out;
    const float line = tree_line(s.x, s.z);
    if (s.alt >= line) return out;
    const float wood = stand::smoothstep(0.03f, 0.35f, s.cover), grove = copse(s.x, s.z, s.lie);
    const float hollow = std::max(s.lie, 0.0f), crest = std::max(-s.lie, 0.0f);
    const float hill = stand::smoothstep(38.0f, 58.0f, s.alt);          // the woods have ended: dwarf trees, thinning upward
    const float open = 0.040f * (1.0f + 0.5f * hollow - 0.6f * crest) + 0.55f * grove;
    const float high = (0.120f * (1.0f + 1.1f * hollow - 0.75f * crest) + 0.44f * grove) * (1.0f - 0.80f * stand::smoothstep(0.55f, 1.0f, s.alt / line));
    float d = std::min((1.0f - wood) * (open + (high - open) * hill) + wood * 0.24f, kMaxTree);
    if (s.dry > 0.26f) d = dry_trees(d, s);
    d *= stand::smoothstep(2.5f, 6.0f, s.alt) * stand::smoothstep(0.68f, 0.80f, s.ny) * s.allowed;
    if (t.pick >= d * density) return out;
    // Neighbours are mostly alike: the pick leans on a noise of ~50 m.
    const float roll = std::clamp(0.62f * (1.7f * stand::vnoise(s.x / 48.0f + 27.0f, s.z / 48.0f + 90.0f) - 0.35f) + 0.38f * t.which, 0.0f, 0.999f);
    if (stand::smoothstep(0.28f, 0.50f, s.dry) > t.which) {
        static constexpr int steppe[] = { StormPine, Hawthorn, StormPine, JuniperTree, StormPine, Hawthorn };
        out.kind = one_of(steppe, roll);
    } else if (wood > 0.5f) {
        static constexpr int under[] = { YoungSpruce, YoungFir, HollyTree, Rowan, YoungAspen, YoungSpruce, Hawthorn, YoungPine };
        out.kind = one_of(under, roll);
    } else if (crest > 0.35f + 0.4f * t.which) {                        // (thin soil, wind: what holds on there)
        static constexpr int bare[] = { StormPine, JuniperTree, YoungPine, StormPine, Hawthorn, MountainBirch };
        out.kind = one_of(bare, roll);
    } else if (hill > t.which) {
        static constexpr int up[] = { StormPine, MountainBirch, YoungSpruce, SpireSpruce, MountainBirch, JuniperTree, Rowan, YoungPine };
        static constexpr int gully[] = { MountainBirch, Rowan, SpireSpruce, YoungSpruce, MountainBirch, Aspen, Alder, YoungFir };
        out.kind = hollow > 0.3f ? one_of(gully, roll) : one_of(up, roll);
    } else if (s.alt < 8.0f || hollow > 0.55f + 0.4f * t.which) {
        static constexpr int wet[] = { Alder, YoungAspen, Aspen, Alder, MountainBirch, Hawthorn };
        out.kind = one_of(wet, roll);
    } else if (s.sunny > 0.10f) {
        static constexpr int dry[] = { ScotsPine, Hawthorn, JuniperTree, Rowan, YoungPine, Aspen, MountainBirch, Hawthorn };
        out.kind = one_of(dry, roll);
    } else {
        static constexpr int fresh[] = { Beech, Rowan, YoungSpruce, Aspen, SpireSpruce, MountainBirch, YoungAspen, YoungFir, SilverFir, Hawthorn };
        out.kind = one_of(fresh, roll);
    }
    // Many small, few large; a copse is highest in its middle; near the last trees everything is stunted.
    out.scale = (0.55f + 0.75f * t.size * (0.55f + 0.45f * t.size)) * (0.82f + 0.24f * grove) * (1.0f + 0.16f * s.lie) * (1.0f - 0.38f * stand::smoothstep(0.45f, 1.0f, s.alt / line));
    return out;
}

inline Plant bush_at(const Site& s, const Try& t, float density) {
    Plant out;
    if (t.pick >= kMaxBush * density || s.alt < 1.8f || s.ny < 0.62f || s.allowed <= 0.0f) return out;
    const float line = tree_line(s.x, s.z) + 16.0f;                     // (bushes climb past the last trees)
    if (s.alt >= line) return out;
    const float wood = stand::smoothstep(0.03f, 0.35f, s.cover), grove = copse(s.x, s.z, s.lie);
    const float thicket = stand::vnoise(s.x / 19.0f + 40.0f, s.z / 19.0f - 77.0f) + 0.10f * s.lie;
    const float hill = stand::smoothstep(38.0f, 58.0f, s.alt);
    const float open = 0.045f + 0.42f * stand::smoothstep(0.58f, 0.82f, thicket + 0.22f * grove);
    const float high = 0.070f + 0.40f * stand::smoothstep(0.46f, 0.78f, thicket);
    float d = (1.0f - wood) * (open + (high - open) * hill) + wood * (0.05f + 0.26f * stand::smoothstep(0.45f, 0.80f, thicket));
    if (s.dry > 0.26f) d = dry_bushes(d, thicket, s);
    d *= stand::smoothstep(1.8f, 4.5f, s.alt) * stand::smoothstep(0.62f, 0.74f, s.ny) * (1.0f - stand::smoothstep(line - 24.0f, line, s.alt)) * s.allowed;
    if (t.pick >= d * density) return out;
    const float roll = std::clamp(0.70f * (1.7f * stand::vnoise(s.x / 23.0f - 11.0f, s.z / 23.0f + 52.0f) - 0.35f) + 0.30f * t.which, 0.0f, 0.999f);
    if (stand::smoothstep(0.28f, 0.50f, s.dry) > t.which) {
        static constexpr int steppe[] = { JuniperMat, Gorse, HawthornBush, JuniperMat, Gorse };
        out.kind = one_of(steppe, roll);
    } else if (wood > 0.5f) {
        static constexpr int shade[] = { HollyBush, BeechShoot, RowanShoot, HollyBush, BeechShoot, HawthornBush };
        out.kind = one_of(shade, roll);
    } else if (hill > t.which || -s.lie > 0.35f + 0.5f * t.which) {
        static constexpr int up[] = { DwarfPine, JuniperMat, DwarfPine, RowanShoot, JuniperMat, Gorse };
        out.kind = one_of(up, roll);
    } else {
        static constexpr int low[] = { HawthornBush, Gorse, RowanShoot, JuniperMat, Gorse, BeechShoot, HawthornBush };
        out.kind = one_of(low, s.sunny > 0.10f ? 0.75f * roll : roll);
    }
    out.scale = 0.55f + 0.95f * t.size * t.size + 0.20f * thicket;
    return out;
}

}  // namespace vibe::wild
