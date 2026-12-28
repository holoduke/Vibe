// How somebody walks (npc/walk_ways.h): the person's own way, always the same; what the hands and the phone may do with it.
#include <catch2/catch_test_macros.hpp>

#include "npc/npc.h"
#include "npc/walk_ways.h"

#include <set>
#include <string>

using namespace vibe::npc;

TEST_CASE("walk ways: a person's own and always the same; every way is somebody's", "[npc][walk_ways]") {
    std::set<std::string> seen;
    for (uint32_t who = 0; who < 400; ++who)
        for (int slot = 0; slot < 8; ++slot)
            for (int k = 0; k < 8; ++k) {
                const auto a = walkways::way_of(who, slot, k & 1, k & 2, k & 4), b = walkways::way_of(who, slot, k & 1, k & 2, k & 4);
                CHECK(a.clip == b.clip);
                if (slot == 0 || slot >= 6) { CHECK(a.clip == nullptr); continue; }
                REQUIRE(a.clip != nullptr);
                REQUIRE(a.old != nullptr);
                CHECK((a.phone != walkways::NoPhone) == (slot == 4));      // (the phone is drawn by the slot's people only)
                if (a.phone != walkways::NoPhone) { CHECK(a.sided); CHECK((a.free & 2) == 0); }
                if (k & 4) CHECK(std::string(a.clip) != "kimodo_walk_pockets");
                seen.insert(a.clip);
            }
    CHECK(seen.size() == 10);
}

TEST_CASE("walk ways: each clip is made near the pace its people go at", "[npc][walk_ways]") {
    // (metres a second as asked of tools/anim/kimodo_walks.py; 1.35: npc_types.h kWalk. Played over 1.35 or under 0.72 times as fast a walk looks hurried or under water)
    const auto made = [](std::string c) { return c == "kimodo_walk_brisk" ? 1.55f : c == "kimodo_walk_light" ? 1.25f : c == "kimodo_walk_wide" ? 1.10f : c == "kimodo_walk_behind" || c == "kimodo_walk_text" ? 0.95f
                                               : c == "kimodo_walk_tired" ? 0.90f : c == "kimodo_walk_phone" ? 1.15f : c == "kimodo_walk_pocket" ? 1.25f : 1.20f; };
    for (uint32_t who = 0; who < 200; ++who)
        for (int slot = 1; slot <= 5; ++slot)
            for (int k = 0; k < 8; ++k) {
                const auto w = walkways::way_of(who, slot, k & 1, k & 2, k & 4);
                const float rate = 1.35f * kPace[slot] / made(w.clip);
                CAPTURE(w.clip); CAPTURE(slot);
                CHECK(rate > 0.72f); CHECK(rate < 1.35f);
            }
}
