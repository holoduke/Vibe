// WHICH CRASH IS HEARD (engine/crash_bank.h): severity by speed, no early repeats, every file named and there.
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <set>
#include "engine/crash_bank.h"
using namespace vibe::crash_bank;

TEST_CASE("crash sounds: harder is heavier", "[crash_bank]") {
    CHECK(severity(4.5f, 0.99f) == Light);
    CHECK(severity(11.0f, 0.0f) == Mid);
    CHECK(severity(11.0f, 1.0f) == Mid);
    CHECK(severity(25.0f, 0.0f) == Heavy);
    CHECK(severity(kMid, 0.0f) == Light);
    CHECK(severity(kMid, 1.0f) == Mid);
}
TEST_CASE("crash sounds: none comes back early, all are heard", "[crash_bank]") {
    Bank b; uint32_t r = 2463534242u;
    for (int k = 0; k < Kinds; ++k) {
        std::set<int> all; std::vector<int> seq;
        for (int i = 0; i < 400; ++i) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; seq.push_back(b.pick(Kind(k), r)); all.insert(seq.back()); }
        CHECK(int(all.size()) == kCount[k]);
        CHECK(*all.begin() == kFirst[k]);
        const int keep = std::min(4, kCount[k] / 2);
        for (size_t i = 0; i < seq.size(); ++i) for (int j = 1; j <= keep && size_t(j) <= i; ++j) REQUIRE(seq[i] != seq[i - size_t(j)]);
    }
}
TEST_CASE("crash sounds: every file is named once", "[crash_bank]") {
    std::set<std::string> f; for (int i = 0; i < kFiles; ++i) f.insert(file(i));
    CHECK(int(f.size()) == kFiles);
    CHECK(file(0) == "assets/sounds/crash/light_1.ogg"); CHECK(file(23) == "assets/sounds/crash/heavy_8.ogg"); CHECK(file(33) == "assets/sounds/crash/scrape_4.ogg");
    if (std::filesystem::exists("assets/sounds/crash")) for (const auto& p : f) CHECK(std::filesystem::exists(p));
}
