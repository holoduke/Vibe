// THE STONY STREAM BANKS (engine/river_bank.h, the C++ twin of shaders/river_bank.glsl): the band of bare stone along a
// stream - wider for a wider stream and on the inside of a bend, a seam on a steep outer cut bank, none far out or high up,
// little on slow muddy reaches.
#include "engine/river_bank.h"

#include <catch2/catch_test_macros.hpp>

using namespace vibe::rbank;

TEST_CASE("river bank: band width by stream size and bend side", "[river_bank]") {
    CHECK(width(2.0f, 0.0f, 1.0f) > width(0.6f, 0.0f, 1.0f));
    CHECK(width(1.0f, 1.0f, 1.0f) > 1.5f * width(1.0f, 0.0f, 1.0f));      // the gravel bar
    CHECK(width(1.0f, -1.0f, 0.6f) < 0.35f);                              // a steep outer cut bank: a seam
    CHECK(width(1.0f, 0.0f, 1.0f) >= 0.5f);
    CHECK(width(3.0f, 1.0f, 1.0f) <= 3.0f);
    CHECK(flood(1.0f, 1.0f) > flood(1.0f, 0.0f));
}

TEST_CASE("river bank: where the stones are and where the grass may grow", "[river_bank]") {
    const float fast = 1.4f;
    CHECK(stony(0.3f, 0.2f, 1.0f, 0.0f, fast, 1.0f, 0.5f) > 0.9f);        // at the waterline
    CHECK(stony(-0.2f, -0.1f, 1.0f, 0.0f, fast, 1.0f, 0.5f) > 0.5f);      // a few out in the water
    CHECK(stony(-2.0f, -0.6f, 1.0f, 0.0f, fast, 1.0f, 0.5f) == 0.0f);     // not across the bed
    CHECK(stony(3.0f, 0.5f, 1.0f, 0.0f, fast, 1.0f, 0.5f) == 0.0f);       // the grass starts above the band
    CHECK(stony(0.5f, 2.0f, 1.0f, 0.0f, fast, 1.0f, 0.5f) == 0.0f);       // over the flood line
    CHECK(stony(1.5f, 0.4f, 1.0f, 1.0f, fast, 1.0f, 0.5f) > 0.5f);        // the inside of a bend reaches further
    CHECK(stony(1.8f, 0.4f, 1.0f, -1.0f, fast, 1.0f, 0.5f) == 0.0f);      // the outside does not
    CHECK(stony(0.3f, 0.2f, 1.0f, -1.0f, 0.75f, 1.0f, 0.5f) < 0.35f);     // slow water on the outside: mud, reeds
    CHECK(stony(9.0f, 0.2f, 1.0f, 0.0f, fast, 1.0f, 0.5f) == 0.0f);
}

TEST_CASE("river bank: the ragged edge moves the band's end", "[river_bank]") {
    CHECK(stony(1.2f, 0.3f, 1.0f, 0.0f, 1.4f, 1.0f, 1.0f) > stony(1.2f, 0.3f, 1.0f, 0.0f, 1.4f, 1.0f, 0.0f));
    CHECK(speed_of(0.0f) < 0.76f);
    CHECK(speed_of(0.1f) > 1.0f);
}
