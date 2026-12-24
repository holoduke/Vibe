// How people sit, talk and listen on a chair (npc/seat_life.h).
#include <catch2/catch_test_macros.hpp>
#include <set>
#include <string>
#include "npc/seat_life.h"
using namespace vibe::npc;

TEST_CASE("somebody who sits alone rests in a few ways, each for a while", "[npc][seatlife]") {
    int crossed = 0, all = 0;
    for (uint32_t who = 1; who < 120; ++who) {
        std::set<std::string> rests, legs;
        std::string was; double since = 0.0; bool counted = false;
        for (double t = 0.0; t < 400.0; t += 0.25) {
            const auto s = seatlife::sitting(who, t, {}, false, false);
            REQUIRE(s.legs);
            const std::string rest = s.over ? s.over : s.legs;
            rests.insert(rest); legs.insert(s.legs);
            crossed += std::string(s.legs) != seatlife::kFlat; ++all;
            if (rest != was) { if (counted) CHECK(t - since > 15.5); counted = !was.empty(); was = rest; since = t; }
            CHECK(t - since < 32.5);
        }
        CHECK(rests.size() == 3);
        CHECK(legs.size() <= 2);      // (one way of crossing them)
    }
    CHECK(crossed > all * 0.4); CHECK(crossed < all * 0.7);
}

TEST_CASE("at a table and in uniform both feet stay on the floor", "[npc][seatlife]") {
    for (uint32_t who = 1; who < 60; ++who)
        for (double t = 0.0; t < 200.0; t += 1.0) {
            CHECK(seatlife::sitting(who, t, facelife::chat(who, who + 3, t, 0.8f), true, false).legs == seatlife::kFlat);
            CHECK(seatlife::sitting(who, t, {}, false, true).legs == seatlife::kFlat);
        }
}

TEST_CASE("of two on chairs one talks and the other listens", "[npc][seatlife]") {
    int talks = 0, laughs = 0;
    for (uint32_t a = 3; a < 60; a += 7) {
        bool laughed = false; float at = 0.0f;
        for (double t = 0.0; t < 600.0; t += 0.1) {
            const auto x = facelife::chat(a, a + 5, t, 0.72f), y = facelife::chat(a + 5, a, t, 0.72f);
            if (!x.on) { laughed = false; continue; }
            const auto p = seatlife::sitting(a, t, x, false, false), q = seatlife::sitting(a + 5, t, y, false, false);
            const auto speaks = [](const seatlife::Seat& s) { return s.over && std::string(s.over).find("_talk_") != std::string::npos; };
            CHECK_FALSE((speaks(p) && speaks(q)));
            talks += speaks(p) || speaks(q);
            const bool now = p.at >= 0.0f;
            if (now) {
                ++laughs; CHECK(p.at <= standlife::kLaughFor);
                if (laughed) CHECK(p.at > at); else CHECK(p.at < 0.11f);      // (from its start, and it runs on)
                at = p.at;
            }
            laughed = now;
        }
    }
    CHECK(talks > 1000); CHECK(laughs > 0);
}
