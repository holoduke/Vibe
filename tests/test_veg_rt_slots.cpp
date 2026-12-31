#include "engine/veg_rt_slots.h"
#include "engine/wild_trees.h"

#include <catch2/catch_test_macros.hpp>

#include <vector>

// The traced trees keep their slots (engine/veg_rt_slots.h): a pick changes only what came in or left.

using namespace vibe::vegrt;

namespace {
uint32_t entry(uint32_t index, uint32_t shrink = 0, uint32_t level = 1) { return index | (shrink << 24) | (level << 30); }
}  // namespace

TEST_CASE("traced trees: a tree keeps its slot while it is in the set, whatever the pick's order", "[tlas]") {
    std::vector<uint64_t> at(100);
    for (size_t i = 0; i < at.size(); ++i) at[i] = 1000 + i;
    auto id = [&](uint32_t i) { return at[i]; };
    Slots S;
    auto c = S.merge({ entry(5), entry(7), entry(9) }, id, 16, 100);
    REQUIRE(c.entered == 3);
    REQUIRE(S.list.size() == 3);
    const uint32_t s5 = S.slot_of[5], s7 = S.slot_of[7], s9 = S.slot_of[9];
    // the same set in another order: nothing changes
    c = S.merge({ entry(9), entry(5), entry(7) }, id, 16, 100);
    REQUIRE(c.entered + c.left + c.reshaped == 0);
    REQUIRE((S.slot_of[5] == s5 && S.slot_of[7] == s7 && S.slot_of[9] == s9));
    // one leaves, one comes: the new one takes the freed slot, the others stay where they are
    c = S.merge({ entry(9), entry(11), entry(5) }, id, 16, 100);
    REQUIRE((c.entered == 1 && c.left == 1 && c.reshaped == 0));
    REQUIRE((S.slot_of[5] == s5 && S.slot_of[9] == s9 && S.slot_of[11] == s7 && S.slot_of[7] == kNone));
    // another shape of the same tree is the same slot
    c = S.merge({ entry(9, 10, 2), entry(11), entry(5) }, id, 16, 100);
    REQUIRE((c.entered == 0 && c.left == 0 && c.reshaped == 1));
    REQUIRE(S.list[s9] == entry(9, 10, 2));
}

TEST_CASE("traced trees: an index given to another tree is a tree that left and one that came", "[tlas]") {
    std::vector<uint64_t> at = { 11, 12, 13, 14 };
    auto id = [&](uint32_t i) { return at[i]; };
    Slots S;
    S.merge({ entry(0), entry(1), entry(2) }, id, 8, 4);
    at[1] = 99;                 // (a wood cell changed: index 1 is another tree now)
    const auto c = S.merge({ entry(0), entry(1), entry(2) }, id, 8, 4);
    REQUIRE((c.entered == 1 && c.left == 1));
    REQUIRE(S.who[S.slot_of[1]] == 99);
    // a different number of instances: everything starts again
    S.merge({ entry(0) }, id, 8, 3);
    REQUIRE(S.list.size() == 1);
}

TEST_CASE("traced trees: the rim has hysteresis, holes are filled lowest first and cut off at the end", "[tlas]") {
    auto id = [](uint32_t i) { return uint64_t(i) + 1; };
    Slots S;
    // a tree nearly gone at the rim does not come in ...
    auto c = S.merge({ entry(1), entry(2, kEnterShrink) }, id, 8, 10);
    REQUIRE((c.entered == 1 && S.slot_of[2] == kNone));
    // ... but one that is in stays while the pick still has it
    S.merge({ entry(1), entry(2, kEnterShrink - 1) }, id, 8, 10);
    c = S.merge({ entry(1), entry(2, 61) }, id, 8, 10);
    REQUIRE((c.left == 0 && S.slot_of[2] != kNone));
    // holes: the first tree leaves, its slot is empty, the next one in takes it
    S.merge({ entry(2), entry(3), entry(4) }, id, 8, 10);
    REQUIRE(S.list.size() == 3);
    S.merge({ entry(3), entry(4) }, id, 8, 10);
    REQUIRE(S.list.size() == 3);
    REQUIRE(S.list[S.slot_of[3]] == entry(3));
    size_t holes = 0; for (uint32_t e : S.list) holes += e == kNone;
    REQUIRE(holes == 1);
    S.merge({ entry(3), entry(4), entry(5) }, id, 8, 10);
    holes = 0; for (uint32_t e : S.list) holes += e == kNone;
    REQUIRE((holes == 0 && S.list.size() == 3));
    // the last slots empty: cut off
    const uint32_t last = uint32_t(S.list.size()) - 1;
    std::vector<uint32_t> keep;
    for (uint32_t s = 0; s < last; ++s) keep.push_back(S.list[s]);
    S.merge(keep, id, 8, 10);
    REQUIRE(S.list.size() == 2);
    // never more than the cap
    std::vector<uint32_t> many;
    for (uint32_t i = 0; i < 10; ++i) many.push_back(entry(i));
    S.merge(many, id, 4, 10);
    REQUIRE(S.list.size() == 4);
}

TEST_CASE("A recycled tree only inherits its own level", "[tlas]") {
    struct Tree { float pos_scale[4], rot_arch_phase[4]; };
    Tree tree{{1,2,3,1}, {0,1,0,1}};
    Slots slots;
    auto id = [&](uint32_t) { return identity(tree); };
    REQUIRE(slots.previous_level(0, id(0)) == -1);
    slots.merge({entry(0, 0, 2)}, id, 1, 1);
    REQUIRE(slots.previous_level(0, id(0)) == 2);
    for (auto& field : tree.rot_arch_phase) {
        field += .25f;
        REQUIRE(slots.previous_level(0, id(0)) == -1);
        field -= .25f;
    }
    tree.rot_arch_phase[3] = 2;
    const auto change = slots.merge({entry(0, 0, 2)}, id, 1, 1);
    REQUIRE(change.entered == 1);
    REQUIRE(change.left == 1);
}

#include "engine/veg_rt_candidates.h"

TEST_CASE("Buffered vegetation picks match an ordered full scan", "[tlas]") {
    struct Point { float x, z, w; };
    std::vector<Point> trees{{940,0,1},{939.99f,0,1},{1035.99f,0,1},{1036,0,1},{0,0,0},{-1040,0,1},{800,0,1}};
    for (int i = 0; i < 30000; ++i)
        trees.push_back({float((i * 37) % 2301 - 1150), float((i * 53) % 2047 - 1023), float(i % 3)});
    Candidates cache;
    std::vector<std::pair<float, uint32_t>> picked, expected;
    auto scan = [&](float x, float z, bool dirty = false) {
        expected.clear();
        for (uint32_t i = 0; i < trees.size(); ++i) {
            const auto& p = trees[i];
            float dx = p.x - x, dz = p.z - z, d = dx * dx + dz * dz;
            if (p.w > 0 && d < 940.f * 940.f) expected.emplace_back(d, i);
        }
        const bool rebuilt = cache.collect(x, z, uint32_t(trees.size()), dirty,
            [&](uint32_t i) { return trees[i]; }, picked);
        REQUIRE((picked == expected));
        return rebuilt;
    };
    REQUIRE(scan(0,0));
    REQUIRE_FALSE(scan(96,0));
    REQUIRE_FALSE(scan(0,-96));
    REQUIRE(scan(97,0));
    REQUIRE(scan(-2000,-1000));
    REQUIRE(scan(0,0));
    StreamWrites writes;
    REQUIRE_FALSE(writes.affects_pick);
    writes.record(cache, trees[5].x, trees[5].z);
    trees[5].w = 0;
    REQUIRE_FALSE(writes.affects_pick);
    REQUIRE_FALSE(scan(-90,0,writes.affects_pick));
    writes.record(cache, trees[1].x, trees[1].z);
    REQUIRE(writes.affects_pick);
    trees[1] = {4000,0,1};
    writes.record(cache, trees[1].x, trees[1].z);
    REQUIRE(writes.affects_pick);
    REQUIRE_FALSE(cache.covers(trees[1].x, trees[1].z));
    REQUIRE(scan(0,0,writes.affects_pick));
    trees.push_back({4,0,1});
    REQUIRE(scan(0,0));
    for (int i = -20; i < 20; ++i) scan(float(i)*12.25f, float(i%5)*7.5f);
}

TEST_CASE("winter selects branch-only shapes only for broadleaf card meshes") {
    CHECK_FALSE(bare(0.5f));
    CHECK(bare(0.50001f));
    CHECK(winter_shape(1, 0, 120, 240));
    CHECK(winter_shape(1, 0, 0, 240)); // no wood, masked slot
    CHECK_FALSE(winter_shape(1, 0, 240, 240));
    CHECK_FALSE(winter_shape(1, 0, 0xFFFFFFFFu, 240));
    for (int species : {0, 3})
        for (int cell = 0; cell < 16; ++cell) CHECK_FALSE(winter_shape(species, cell, 120, 240));
    // bushes: ordinary leaves fall, holly, gorse and juniper stay green
    using namespace vibe;
    for (int cell : {int(wild::ShrubLeaf), int(wild::RowanLeaf), int(wild::BeechLeaf), int(wild::HawthornLeaf)}) CHECK(winter_shape(2, cell, 120, 240));
    for (int cell : {int(wild::JuniperLeaf), int(wild::GorseLeaf), int(wild::HollyLeaf), int(stand::Pine)}) CHECK_FALSE(winter_shape(2, cell, 120, 240));
}

TEST_CASE("the winter branches' structures are there before the trees turn bare and not in summer", "[tlas]") {
    CHECK_FALSE(winter_bank_wanted(0.0f, false));       // summer: nothing held
    CHECK_FALSE(winter_bank_wanted(0.0f, true));        // ... and given back
    // asked for at every season weight that can show bare trees, and with room before it (the build is not waited for)
    for (float w = 0.0f; w <= 1.0f; w += 0.01f)
        if (bare(w)) { CHECK(winter_bank_wanted(w, false)); CHECK(winter_bank_wanted(w, true)); }
    CHECK(winter_bank_wanted(0.5f - 0.15f, false));
    // a season that hovers does not build and free it again and again
    CHECK(kWinterBankOut < kWinterBankIn);
    const float mid = 0.5f * (kWinterBankIn + kWinterBankOut);
    CHECK_FALSE(winter_bank_wanted(mid, false));
    CHECK(winter_bank_wanted(mid, true));
}

namespace {
#include "../shaders/snow_exposure.glsl"
}

TEST_CASE("mesh snow accepts continuous roofs and defers ambiguous spans to rays") {
    for (float base : {-32.f, 0.f, 32.f}) {
        CHECK(snow_exposure(base, base + 0.02f, base + 0.1f) == 0.f);
        CHECK(snow_exposure(base + 3.f, base + 3.08f, base) == 1.f);
        CHECK(snow_exposure(base, base + 3.f, base) < 0.f);
        CHECK(snow_exposure(base + 0.2f, base + 0.2f, base) < 0.f);
        CHECK(snow_exposure(base + 40.f, base + 40.f, base) < 0.f);
        CHECK(snow_exposure(-1000.f, base, base) < 0.f);
        CHECK(snow_exposure(-1000.f, -1000.f, base) < 0.f);
    }
}

TEST_CASE("stationary winter camera invalidates geometry and cached sun independently") {
    CHECK(season_key(0, 0, .5f) != season_key(0, 0, .5001f));
    CHECK(canopy_key(.5f, 3) != canopy_key(.5001f, 3));
    CHECK(canopy_key(0, 3) != canopy_key(1, 3));
    CHECK(canopy_key(1, 0) != canopy_key(1, 3));
    CHECK(adaptive_leaves(0));
    CHECK_FALSE(adaptive_leaves(.1f));
    CHECK_FALSE(adaptive_leaves(.9f));
    CHECK(adaptive_leaves(1));
}
