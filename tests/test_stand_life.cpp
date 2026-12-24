// How people stand, talk and listen (npc/stand_life.h).
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <set>
#include <string>
#include "npc/stand_life.h"
#include "npc/face_life.h"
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

TEST_CASE("a face rests most of the time, and an expression comes and goes", "[npc][faces]") {
    namespace fl = facelife;
    float some = 0.0f, n = 0.0f;
    for (uint32_t who = 1; who < 80; ++who) {
        const fl::Face r = fl::resting(who);
        CHECK(std::abs(r.smile) < 0.2f); CHECK(std::abs(r.furrow) < 0.1f); CHECK(r.jaw == 0.0f);
        float was = fl::moment(who, 0.0).k;
        for (double t = 0.0; t < 200.0; t += 1.0 / 30.0) {
            const auto m = fl::moment(who, t);
            CHECK(m.k <= 0.76f); CHECK(std::abs(m.k - was) < 0.12f);
            was = m.k; some += m.k > 0.15f; n += 1.0f;
        }
    }
    CHECK(some / n > 0.12f); CHECK(some / n < 0.5f);
}

TEST_CASE("two who chat agree about it: one speaks, the other listens, both laugh", "[npc][faces]") {
    namespace fl = facelife;
    int on = 0, all = 0, laughs = 0, changes = 0; bool was = false;
    for (uint32_t a = 3; a < 60; a += 7)
        for (double t = 0.0; t < 300.0; t += 0.1) {
            const auto x = fl::chat(a, a + 5, t, 0.7f), y = fl::chat(a + 5, a, t, 0.7f);
            CHECK(x.on == y.on); ++all;
            if (!x.on) continue;
            ++on; CHECK(x.mine != y.mine); CHECK(x.laugh == y.laugh); laughs += x.laugh; changes += x.mine != was; was = x.mine;
            const auto f = fl::chatting(a, a + 5, x, fl::resting(a));
            CHECK(f.jaw >= 0.0f); CHECK(f.jaw < 0.22f); if (!x.mine && !x.laugh) CHECK(f.jaw == 0.0f);
        }
    CHECK(on > all * 0.55); CHECK(on < all * 0.85); CHECK(laughs > 0); CHECK(changes > 20);
}
