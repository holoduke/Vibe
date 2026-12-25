// The car kinds' geometry on the card (engine/vehicle_stream_rule.h).
#include <catch2/catch_test_macros.hpp>

#include "engine/vehicle_stream_rule.h"

using namespace vibe::vehicle_stream;

TEST_CASE("a car kind is fetched before its first car shows, and kept while one is near", "[vehicle_stream]") {
    const auto sq = [](float m) { return m * m; };
    CHECK((kLoad - kDraw) / 45.0f >= 4.0f);      // (seconds to fetch it in, at 160 km/h)
    CHECK(kFar > kLoad);
    CHECK(kLoad > kDraw);       // (fetched before it is drawn, not in the frame it is)
    CHECK(fetch(false, true, sq(450.0f), 1.0f));
    CHECK_FALSE(fetch(true, true, sq(450.0f), 1.0f));
    CHECK_FALSE(fetch(false, true, sq(500.0f), 1.0f));
    CHECK_FALSE(fetch(false, false, 0.0f, 1.0f));      // the metal behind a piece: only when it shows
    CHECK_FALSE(give_back(true, true, sq(550.0f), 1.0f, 1000.0));
    CHECK_FALSE(give_back(true, true, sq(5000.0f), 1.0f, 19.0));
    CHECK(give_back(true, true, sq(5000.0f), 1.0f, 21.0));
    CHECK(give_back(true, false, 0.0f, 1.0f, 21.0));
    CHECK_FALSE(give_back(false, true, 1e30f, 1.0f, 1000.0));
}

TEST_CASE("no distance both fetches a car kind and gives it back", "[vehicle_stream]") {
    for (float d = 0.0f; d < 3000.0f; d += 7.0f)
        for (float zoom : { 0.7f, 1.0f, 8.0f }) {
            CHECK_FALSE((fetch(false, true, d * d, zoom) && give_back(true, true, d * d, zoom, 1e6)));
            CHECK((!drawn(d * d, zoom) || fetch(false, true, d * d, zoom)));      // (whatever is drawn was asked for)
            CHECK((!whole_now(d * d, zoom) || whole(false, d * d, zoom)));
        }
}

TEST_CASE("a scope shows cars farther off", "[vehicle_stream]") {
    CHECK_FALSE(drawn(1500.0f * 1500.0f, 1.0f));
    CHECK(drawn(1500.0f * 1500.0f, 8.0f));
}

TEST_CASE("the whole car is there well before its detail shows, and a scope brings it nearer", "[vehicle_stream]") {
    const auto sq = [](float m) { return m * m; };
    CHECK(whole(false, sq(130.0f), 1.0f));
    CHECK_FALSE(whole(false, sq(170.0f), 1.0f));
    CHECK(whole(true, sq(170.0f), 1.0f));            // (between the two distances: as it is)
    CHECK_FALSE(whole(true, sq(200.0f), 1.0f));
    CHECK(whole(false, sq(500.0f), 4.0f));
    CHECK_FALSE(whole(false, sq(170.0f), 0.5f) );    // (a wide view changes nothing)
    CHECK(kFarErr / kWholeIn * 1000.0f < 0.33f);     // (a third of a pixel where 1 rad is a thousand pixels)
}

TEST_CASE("a car is drawn from its parts or as its miniature, never neither", "[vehicle_stream]") {
    for (float d = 0.0f; d < 2500.0f; d += 3.0f)
        for (float zoom : { 0.7f, 1.0f, 2.0f }) {
            CHECK((mini(false, d * d, zoom) || drawn(d * d, zoom)));
            CHECK((!mini(true, d * d, zoom) ? drawn(d * d, zoom) : mini_shown(d * d, zoom)));
        }
    CHECK(mini(true, 290.0f * 290.0f, 1.0f));             // (between the two distances: as it is)
    CHECK_FALSE(mini(false, 290.0f * 290.0f, 1.0f));
}
