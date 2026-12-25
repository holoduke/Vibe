// The ground's baseline kept only where it differs from the heights of now (engine/terrain_baseline.h).
#include <catch2/catch_test_macros.hpp>
#include <array>
#include "engine/terrain_baseline.h"

using vibe::TerrainBaseline;

TEST_CASE("terrain baseline: the same numbers as a whole map, before and after edits", "[terrain][memory]") {
    const int w = 129;      // (not a whole number of tiles)
    std::vector<float> base(size_t(w) * w), now;
    for (size_t i = 0; i < base.size(); ++i) base[i] = float(i % 97) * 0.37f;
    now = base;
    now[size_t(40) * w + 50] += 3.0f;
    now[size_t(128) * w + 128] -= 1.0f;
    TerrainBaseline b;
    CHECK_FALSE(b.fits(now));
    b.take(base, now, w);
    REQUIRE(b.fits(now));
    CHECK(b.bytes() < base.size() * sizeof(float) / 4);
    // a crater over the corner of four tiles, one of them kept already; and one that reaches past the edge
    for (const auto& r : { std::array<int, 4>{ 60, 30, 70, 40 }, std::array<int, 4>{ -5, 120, 6, 140 } }) {
        b.before_edit(now, r[0], r[1], r[2], r[3]);
        for (int z = std::max(r[1], 0); z <= std::min(r[3], w - 1); ++z)
            for (int x = std::max(r[0], 0); x <= std::min(r[2], w - 1); ++x) now[size_t(z) * w + x] -= 2.5f;
    }
    bool same = true;
    for (size_t i = 0; i < base.size(); ++i) same = same && b.at(i, now[i]) == base[i];
    CHECK(same);
    b.take(base, std::vector<float>(3), w);
    CHECK_FALSE(b.fits(now));
}
