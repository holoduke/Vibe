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
