// The walking trails (engine/trails.h): the shipped network is whole, runs where home.trails says, and a broken file is no trails.
#include <catch2/catch_test_macros.hpp>
#include "engine/trails.h"
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
using namespace vibe;

TEST_CASE("trails: the shipped network reads back and passes its points", "[trails]") {
    std::ifstream f(trails::kFile, std::ios::binary);
    REQUIRE(f);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    trails::Net n;
    REQUIRE(n.load(b));
    std::ifstream t("assets/world/home.trails");
    REQUIRE(t);
    int points = 0;
    for (std::string l; std::getline(t, l);) {
        std::istringstream is(l.substr(0, l.find('#')));
        std::string k; float x = 0, z = 0;
        if (!(is >> k) || k != "at") continue;
        REQUIRE(bool(is >> x >> z));
        INFO(l);
        CHECK(n.within(x, z, 3.9f));
        CHECK(n.within(x + 11.0f, z, 15.0f));        // (a boulder that reaches it from the next cell)
        ++points;
    }
    CHECK(points > 10);
    CHECK_FALSE(n.within(0.0f, 0.0f, 20.0f));           // (not through the castle)
    CHECK_FALSE(n.within(1e7f, -1e7f, 5.0f));
    b.resize(b.size() - 4);
    CHECK_FALSE(n.load(b));
    CHECK_FALSE(n.within(-2562.0f, 978.0f, 5.0f));
}
