// The signature tune's rules (engine/jingle.h): "start" once a session, nothing in a scripted or test run, one set
// drawn for the whole session, "back again" after "busted" and never on top of it, every shipped set whole.
#include "engine/jingle.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <filesystem>
#include <set>

namespace jg = vibe::jingle;
using Catch::Approx;

TEST_CASE("jingle: start plays once a session", "[jingle]") {
    jg::Session s;
    s.open(true, 3, 12345);
    REQUIRE(s.on);
    REQUIRE(s.set >= 0);
    REQUIRE(s.set < 3);
    CHECK(s.start());
    CHECK_FALSE(s.start());              // (a level loaded again, a restart from the menu: not again)
    for (int i = 0; i < 100; ++i) s.tick(0.1f);
    CHECK_FALSE(s.start());
}

TEST_CASE("jingle: nothing in a scripted run, a test run, or when switched off", "[jingle]") {
    CHECK(jg::enabled(true, false, false));
    CHECK_FALSE(jg::enabled(false, false, false));      // --frames / --screenshot / --autodemo
    CHECK_FALSE(jg::enabled(true, true, false));        // a VIBE_TEST_* variable
    CHECK_FALSE(jg::enabled(true, false, true));        // VIBE_NO_JINGLE
    const char* plain[] = { "PATH=x", "VIBE_HOT=1", "VIBE_LOG_NPC=1", nullptr };
    const char* test[]  = { "PATH=x", "VIBE_TEST_HIDE=1", nullptr };
    const char* story[] = { "VIBE_TEST_STORY=intro", nullptr };
    CHECK_FALSE(jg::test_env(plain));
    CHECK(jg::test_env(test));
    CHECK(jg::test_env(story));
    CHECK_FALSE(jg::test_env(nullptr));

    jg::Session s;
    s.open(false, 3, 1);
    CHECK_FALSE(s.start());
    CHECK_FALSE(s.busted(3.0f));
    s.again(0.0f);
    CHECK_FALSE(s.tick(1.0f));
    CHECK(s.world_duck() == 1.0f);
    jg::Session none;                    // (switched on, but no set on disk)
    none.open(true, 0, 1);
    CHECK_FALSE(none.start());
}

TEST_CASE("jingle: the set is drawn by the seed, every set can come up, and it stays for the session", "[jingle]") {
    std::set<int> seen;
    for (uint64_t seed = 1000; seed < 1200; ++seed) {
        const int k = jg::pick(4, seed * 10000019ULL);
        REQUIRE(k >= 0);
        REQUIRE(k < 4);
        seen.insert(k);
    }
    CHECK(seen.size() == 4);
    CHECK(jg::pick(0, 5) == -1);
    jg::Session s;
    s.open(true, 4, 987654321);
    const int set = s.set;
    s.start(); s.busted(3.0f);
    for (int i = 0; i < 200; ++i) s.tick(0.05f);
    CHECK(s.set == set);
    CHECK(jg::path(1, jg::Kind::Busted) == "assets/sounds/jingle/set_2/busted.ogg");
}

TEST_CASE("jingle: busted ducks the world 6 dB and back again follows it, once", "[jingle]") {
    jg::Session s;
    s.open(true, 1, 7);
    REQUIRE(s.busted(3.2f));
    int agains = 0; float low = 1.0f, t_again = -1.0f;
    for (int i = 0; i < 200; ++i) {
        const float t = float(i + 1) * 0.05f;
        if (s.tick(0.05f)) { ++agains; t_again = t; }
        low = std::min(low, s.world_duck());
        if (t > 0.3f && t < 3.4f) CHECK(s.world_duck() == Approx(jg::kDuck));
    }
    CHECK(low == Approx(jg::kDuck));
    CHECK(s.world_duck() == 1.0f);
    CHECK(agains == 1);
    CHECK(t_again >= jg::kBustedS);      // (not on top of "busted")

    // a death and a restart in the same moment: one "again"
    jg::Session d;
    d.open(true, 1, 7);
    d.again(1.0f);
    int n = 0;
    for (int i = 0; i < 40; ++i) { if (i == 30) d.again(0.0f); if (d.tick(0.05f)) ++n; }
    CHECK(n == 1);
    // ... and a later one plays again
    for (int i = 0; i < 200; ++i) d.tick(0.05f);
    d.again(0.0f);
    CHECK(d.tick(0.05f));
}

TEST_CASE("jingle: every set in the tree has its three files", "[jingle]") {
    namespace fs = std::filesystem;
    const fs::path root = fs::path(VIBE_SOURCE_DIR) / "assets" / "sounds" / "jingle";
    int dirs = 0;
    for (const auto& e : fs::directory_iterator(root)) {
        if (!e.is_directory()) continue;
        ++dirs;
        for (const char* f : { "start.ogg", "busted.ogg", "again.ogg" }) {
            INFO(e.path().string() << " / " << f);
            CHECK(fs::is_regular_file(e.path() / f));
            CHECK(fs::file_size(e.path() / f) > 4096);
        }
    }
    CHECK(dirs >= 1);
    CHECK(dirs <= jg::kMaxSets);
    CHECK(jg::count_sets(root.generic_string()) == dirs);      // (numbered from 1 with no gap: the game finds them all)
}
