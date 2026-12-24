// How people stand, talk and listen (npc/stand_life.h).
#include <catch2/catch_test_macros.hpp>
#include <set>
#include <string>
#include "npc/stand_life.h"
using namespace vibe::npc;

TEST_CASE("somebody who waits changes his stance, and not into the same one", "[npc][standlife]") {
    std::set<std::string> all;
    for (uint32_t who = 1; who < 120; ++who) {
        std::set<std::string> own;
        const char* was = nullptr; double since = 0.0;
        for (double t = 0.0; t < 600.0; t += 0.25) {
            const auto s = standlife::waiting(who, t, false);
            if (s.clip) { own.insert(s.clip); all.insert(s.clip); }
            if (s.at >= 0.0f) CHECK(s.at <= standlife::kNeckFor);
            if (s.clip != was) { was = s.clip; since = t; }
            CHECK(t - since < 24.5 * 4.0);      // (never one stance for minutes)
        }
        CHECK(own.size() >= 3);
    }
    CHECK(all.size() == size_t(standlife::kWaits) + 1);
}

TEST_CASE("a uniform stands tidily", "[npc][standlife]") {
    for (uint32_t who = 1; who < 40; ++who)
        for (double t = 0.0; t < 200.0; t += 3.0) {
            const std::string c = standlife::waiting(who, t, true).clip;
            CHECK((c == standlife::kWait[3] || c == standlife::kWait[4] || c == standlife::kWait[0]));
        }
}

TEST_CASE("in a group everybody gets the word and a turn lasts", "[npc][standlife]") {
    const uint32_t ids[3] = { 41, 57, 58 };
    int spoke[3]{}, laughs = 0, turns = 0; uint32_t last = ~0u;
    for (double t = 0.0; t < 3000.0; t += 0.5) {
        const auto now = standlife::turn_of(41, t);
        CHECK(now.t >= 0.0f); CHECK(now.t < 11.0f);
        if (now.n == last) continue;
        last = now.n; ++turns; laughs += standlife::laughs(41, now.n);
        int best = 0;
        for (int i = 1; i < 3; ++i) if (standlife::bid(ids[i], now.n) > standlife::bid(ids[best], now.n)) best = i;
        ++spoke[best];
    }
    for (int s : spoke) CHECK(s > turns / 6);
    CHECK(laughs > turns / 20); CHECK(laughs < turns / 3);
}
