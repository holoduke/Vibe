// FOREST STANDS (engine/forest_stand.h): which kind of tree stands where - the same answer every time,
// stands instead of an even mix, conifers on shaded and high ground, broadleaves on sunny banks and by
// the water, and no shift of the world's overall mix against the old rule (height alone).
#include "engine/forest_stand.h"

#include <catch2/catch_test_macros.hpp>
#include <cmath>

namespace st = vibe::stand;

namespace {
const float kWater = 20.9f;
// The mean share over a square of ground of `size` m, `n` x `n` samples.
float mean_share(float x0, float z0, float size, float h, float sunny, int n = 64) {
    double s = 0.0;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i)
            s += st::pine_share(x0 + size * float(i) / float(n), z0 + size * float(j) / float(n), h, kWater, sunny);
    return float(s / double(n * n));
}
}  // namespace

TEST_CASE("shrub thickets favour water, canopy gaps and sheltered ground", "[forest]") {
    int wet=0, shoots=0, neighbours=0, distant=0;
    int seen[st::ShrubCount]{};
    for (int i=0;i<5000;++i) {
        const float x=i*1.76f-4220.f, z=i*-.638f;
        const float roll=st::lattice(i,23);
        const st::Patch closed{0.f,.45f,1.f}, young{.8f,.45f,1.f};
        auto shrub=[&](st::Patch p,float h,float dx,float u) {
            return st::shrub_index(p,x+dx,z,h,u,st::ShrubCount);
        };
        const int dry=shrub(closed,30.f,0,roll);
        REQUIRE(dry>=0);
        REQUIRE(dry<st::ShrubCount);
        ++seen[dry];
        wet += shrub(closed,3.f,0,roll)==st::Osier;
        shoots += shrub(young,30.f,0,roll)==st::BirchShoot;
        const float other=st::lattice(i,18);
        neighbours += shrub(closed,30.f,2.f,other)==dry;
        distant += shrub(closed,30.f,150.f,other)==dry;
        REQUIRE(shrub({},3.f,0,roll)==int(roll*st::ShrubCount));
        REQUIRE(st::shrub_index(young,x,z,3.f,roll,3)==int(roll*3));
    }
    for (int count:seen) CHECK(count>200);
    CHECK(wet>3*seen[st::Osier]);
    CHECK(shoots>3*seen[st::BirchShoot]);
    CHECK(neighbours>distant*1.2f);
}

TEST_CASE("forest gaps have young trees and a taller shrub layer without moving trunks", "[forest]") {
    const auto meadow = st::patch(30.f, -55.f, 0.f);
    REQUIRE(meadow.tree_scale(.5f) == 1.f);
    REQUIRE(meadow.bush_scale() == 1.f);
    int young = 0, closed = 0, adjacent = 0, count = 0;
    for (int j = -70; j < 70; ++j) {
        for (int i = -70; i < 70; ++i) {
            const float x = 7.f*i, z = 7.f*j;
            const auto p = st::patch(x, z, .9f);
            ++count;
            REQUIRE(p.tree_scale(0.f) >= .43f);
            REQUIRE(p.tree_scale(1.f) <= 1.f); // The far-cell rank bound still holds.
            REQUIRE(p.bush_scale() >= .67f);
            REQUIRE(p.bush_scale() <= 1.21f);
            if (p.regrowth > .7f) {
                ++young;
                adjacent += st::patch(x+5.f, z, .9f).regrowth > .7f;
                REQUIRE(p.tree_scale(.5f) < .7f);
                REQUIRE(p.bush_scale() > .87f);
            }
            if (p.regrowth == 0.f) ++closed;
        }
    }
    REQUIRE(young > count / 12);
    REQUIRE(young < count / 3);
    REQUIRE(adjacent > young * .60f);
    REQUIRE(closed > count / 2);
}

TEST_CASE("forest species follow water and exposure with a mix of neighbouring trees", "[forest]") {
    st::Palette palette;
    for (int cell = 0; cell < st::LeafCount; ++cell) palette.add(cell, 100 + cell);
    palette.add(st::Birch, 202);
    int willows = 0, dry = 0, sunny = 0, shaded = 0, sprouts = 0, left = 0, right = 0;
    for (int i = -2000; i < 2000; ++i) {
        const float x = i * 7.5f, z = i * -3.25f;
        const auto p = st::patch(x, z, 1.f);
        auto pick = [&](bool pine, float h, float aspect, float which) {
            return palette.choose(-1, pine, p, x, z, h, aspect, which);
        };
        willows += pick(false, 3.f, 0.f, .2f) == 100 + st::Willow;
        dry += pick(false, 40.f, 0.f, .2f) == 100 + st::Willow;
        sunny += pick(true, 40.f, .4f, .8f) == 100 + st::Larch;
        shaded += pick(true, 40.f, -.4f, .8f) == 100 + st::Larch;
        if (p.regrowth > .4f) {
            ++sprouts;
            left += pick(false, 40.f, 0.f, .2f) == 100 + st::Birch;
            right += pick(false, 40.f, 0.f, .8f) == 202;
        }
    }
    REQUIRE(willows > 800);
    REQUIRE(willows < 2000);
    REQUIRE(dry == 0);
    REQUIRE(sunny > shaded * 3);
    REQUIRE(left > sprouts * .6f);
    REQUIRE(left == right);
    st::Palette missing;
    const auto p = st::patch(85.f, -31.f, 1.f);
    REQUIRE(missing.choose(17, false, p, 85.f, -31.f, 3.f, 0.f, .8f) == 17);
    REQUIRE(palette.choose(17, false, {}, 85.f, -31.f, 3.f, 0.f, .8f) == 17);
}

TEST_CASE("growth preserves painted trees, snags and streamed chart coordinates", "[forest]") {
    st::Palette palette;
    palette.add(st::Birch, 5);
    palette.add(st::Willow, 6);
    const st::Snags snags{7,8};
    int dead = 0, shorter = 0;
    for (int i = -500; i < 500; ++i) {
        const float origin = 128.f * i;
        const float x = origin + 12.25f, z = 124.5f;
        const auto grow = [&](float wx, float cover) {
            return st::grow(palette, snags, 6, false, wx, z, cover, 33.f, .2f, .4f, .5f, 1.1f);
        };
        const auto painted = grow(x, 0.f);
        REQUIRE(painted.model == 6);
        REQUIRE(painted.scale == 1.1f);
        const auto a = grow(x, .8f);
        const auto b = grow(origin + (x - origin), .8f);
        REQUIRE(a.model == b.model);
        REQUIRE(a.scale == b.scale);
        const int snag = snags.choose(6, x, z, .8f);
        if (snag != 6) {
            ++dead;
            REQUIRE(a.model == snag);
            REQUIRE(a.scale == 1.1f);
        } else {
            REQUIRE(a.model == 5);
            shorter += a.scale < .8f;
        }
    }
    REQUIRE(dead > 10);
    REQUIRE(shorter > 50);
}

TEST_CASE("standing dead trees stay at their world positions and cluster in pockets", "[forest]") {
    const st::Snags snags{3,4};
    const st::Snags missing{};
    int bare = 0, broken = 0, count = 0, pairs = 0;
    for (int j = -160; j < 160; ++j) {
        for (int i = -160; i < 160; ++i) {
            const float x = 5.f*i + .25f, z = 5.f*j + .75f;
            const int model = snags.choose(2, x, z, 1.f);
            ++count;
            bare += model == 3;
            broken += model == 4;
            if (model == 2) continue;
            pairs += snags.choose(2, x + 5.f, z, 1.f) != 2;
            REQUIRE(snags.choose(2, x, z, 1.f) == model);
            REQUIRE(snags.choose(2, x, z, 0.f) == 2);
            REQUIRE(missing.choose(2, x, z, 1.f) == 2);
            REQUIRE(st::snag_share(x,z,.25f) < st::snag_share(x,z,.75f));
        }
    }
    const float share = float(bare+broken)/count;
    REQUIRE(share > .045f);
    REQUIRE(share < .08f);
    REQUIRE(broken > bare/3);
    REQUIRE(broken < bare);
    // Losses are more likely close to another dead tree than at a random spot.
    REQUIRE(float(pairs)/(bare+broken) > share*1.15f);
}

TEST_CASE("forest stands: the share is a share, and the same every time", "[forest]") {
    for (int i = 0; i < 2000; ++i) {
        const float x = -9000.0f + 9.7f * float(i), z = 4000.0f - 13.1f * float(i);
        const float h = 22.0f + float(i % 60), sunny = -1.0f + 0.002f * float(i % 1000);
        const float a = st::pine_share(x, z, h, kWater, sunny);
        REQUIRE(a >= 0.0f);
        REQUIRE(a <= 1.0f);
        REQUIRE(a == st::pine_share(x, z, h, kWater, sunny));
    }
    // (far round the planet: still a number, still steady - the lattice is hashed as integers)
    const float far = st::pine_share(1.7e6f, -2.3e6f, 40.0f, kWater, 0.0f);
    REQUIRE(far >= 0.0f);
    REQUIRE(far <= 1.0f);
}

TEST_CASE("forest stands: most ground belongs to one kind of tree", "[forest]") {
    // The old rule at 43 m gave every spot a share of 0.5: an even mix everywhere.
    int pure = 0, n = 0;
    for (int j = 0; j < 80; ++j)
        for (int i = 0; i < 80; ++i, ++n) {
            const float a = st::pine_share(-4000.0f + 100.0f * float(i), -4000.0f + 100.0f * float(j), 43.0f, kWater, 0.0f);
            if (a < 0.2f || a > 0.8f) ++pure;
        }
    REQUIRE(float(pure) / float(n) > 0.5f);
    // ... and a stand is a place: spots 15 m apart agree far more often than spots 2 km apart.
    double near_d = 0.0, far_d = 0.0;
    for (int i = 0; i < 4000; ++i) {
        const float x = -6000.0f + 3.1f * float(i), z = 2500.0f - 2.3f * float(i);
        const float a = st::pine_share(x, z, 43.0f, kWater, 0.0f);
        near_d += std::fabs(a - st::pine_share(x + 15.0f, z, 43.0f, kWater, 0.0f));
        far_d += std::fabs(a - st::pine_share(x + 2000.0f, z + 700.0f, 43.0f, kWater, 0.0f));
    }
    REQUIRE(near_d * 6.0 < far_d);
}

TEST_CASE("forest stands: conifers in the shade and high up, broadleaves in the sun and by the water", "[forest]") {
    const float flat = mean_share(-3000.0f, -3000.0f, 6000.0f, 43.0f, 0.0f);
    const float north = mean_share(-3000.0f, -3000.0f, 6000.0f, 43.0f, -0.35f);
    const float south = mean_share(-3000.0f, -3000.0f, 6000.0f, 43.0f, 0.35f);
    REQUIRE(north > flat + 0.1f);
    REQUIRE(south < flat - 0.1f);
    const float low = mean_share(-3000.0f, -3000.0f, 6000.0f, kWater + 3.0f, 0.0f);
    const float high = mean_share(-3000.0f, -3000.0f, 6000.0f, 62.0f, 0.0f);
    REQUIRE(low < 0.15f);
    REQUIRE(high > 0.85f);
    REQUIRE(low < flat);
    REQUIRE(flat < high);
}

TEST_CASE("forest stands: the world's overall mix stays where it was", "[forest]") {
    // On level ground, over a wide area, the share stays near the old rule's at the same height.
    for (float h : { 30.0f, 36.0f, 43.0f, 50.0f, 56.0f }) {
        const float now = mean_share(-8000.0f, -8000.0f, 16000.0f, h, 0.0f, 128);
        REQUIRE(std::fabs(now - st::pine_share_by_height(h)) < 0.12f);
    }
}
