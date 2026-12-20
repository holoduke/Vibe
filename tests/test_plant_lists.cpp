#include "engine/plant_lists.h"
#include "../shaders/plant_lists.glsl"

#include <catch2/catch_test_macros.hpp>

// The small plants' packed lists (engine/plant_lists.h): the room a list starts with and how it grows.

using namespace vibe::plant_lists;

TEST_CASE("plant lists: a list starts with a share of its worst case, in whole granules, never more", "[plants][plant_lists]") {
    CHECK(start_room(0, 0.25f) == 0u);                      // (no plant and no GPU-placed room: no room)
    CHECK(start_room(100, 0.25f) == 100u);                  // (a granule would be more than the worst case)
    CHECK(start_room(4000, 0.25f) == 1024u);                // (at least one granule)
    CHECK(start_room(150000, 0.25f) == 37888u);             // (37500 rounded up to whole granules)
    CHECK(start_room(150000, 1.0f) == 150000u);
    CHECK(start_room(150000, 2.0f) == 150000u);
    CHECK(start_room(10000, 0.0f) == 1024u);
}

TEST_CASE("plant lists: a list that missed records grows to hold them and more, up to its worst case", "[plants][plant_lists]") {
    CHECK(grown_room(1024, 0, 100000) == 1024u);            // (nothing missed: as it is)
    const uint32_t r = grown_room(10240, 5000, 100000);
    CHECK(r >= 10240u + 5000u);                             // (what it needed fits)
    CHECK(r % kGranule == 0u);
    CHECK(grown_room(10240, 1, 100000) >= 15360u);          // (at least half as much again: few steps)
    CHECK(grown_room(90000, 50000, 100000) == 100000u);     // (never past the worst case)
    CHECK(grown_room(100000, 7, 100000) == 100000u);
    // repeated growth reaches any demand in a few steps
    uint32_t room = start_room(150000, 0.05f);
    int steps = 0;
    while (room < 150000u && steps < 20) { room = grown_room(room, 1, 150000); ++steps; }
    CHECK(room == 150000u);
    CHECK(steps <= 10);
}

TEST_CASE("plant lists: the command buffer's layout", "[plants][plant_lists]") {
    STATIC_CHECK(PL_CAP0 == PL_DRAWS * 5);                  // (the rooms right after the indirect commands)
    STATIC_CHECK(PL_MISS0 == PL_CAP0 + PL_DRAWS);
    STATIC_CHECK(PL_WORDS == PL_MISS0 + PL_DRAWS);
}
