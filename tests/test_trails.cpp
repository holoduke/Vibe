// The walking trails (engine/trails.h): the shipped network is whole, runs where home.trails says, and a broken file is no trails.
#include <catch2/catch_test_macros.hpp>
#include "engine/trails.h"
#include <fstream>
#include <iterator>
#include <map>
#include <set>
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
    // the ones the world found by itself (find_trails.py): their points are stations of the search, the worn way rounds them off
    std::ifstream found("assets/world/home.trails.found");
    REQUIRE(found);
    int walks = 0;
    for (std::string l; std::getline(found, l);) {
        std::istringstream is(l.substr(0, l.find('#')));
        std::string k; float x = 0, z = 0;
        if (!(is >> k)) continue;
        if (k == "trail") ++walks;
        if (k != "at") continue;
        REQUIRE(bool(is >> x >> z));
        INFO(l);
        CHECK(n.within(x, z, 12.0f));
    }
    CHECK(walks >= 6);
    CHECK_FALSE(n.within(0.0f, 0.0f, 20.0f));           // (not through the castle)
    CHECK_FALSE(n.within(1e7f, -1e7f, 5.0f));
    b.resize(b.size() - 4);
    CHECK_FALSE(n.load(b));
    CHECK_FALSE(n.within(-2562.0f, 978.0f, 5.0f));
}

TEST_CASE("trails: what stands on them has a model and its place", "[trails]") {
    std::ifstream f(trails::kFile, std::ios::binary);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    trails::Net n;
    REQUIRE(n.load(b));
    std::set<std::string> models;
    std::ifstream m("assets/trails/things.mesh");
    REQUIRE(m);
    for (std::string l; std::getline(m, l);) {
        const size_t dot = l.find('.');
        if (l.rfind("mesh ", 0) == 0 && dot != std::string::npos) models.insert(l.substr(5, dot - 5));
    }
    std::ifstream t("assets/world/home.trailthings");
    REQUIRE(t);
    std::map<std::string, int> count;
    for (std::string l; std::getline(t, l);) {
        std::istringstream is(l);
        std::string k; float x = 0, z = 0, yaw = 0, s = 0, dy = 0;
        if (!(is >> k >> x >> z >> yaw >> s >> dy)) continue;
        INFO(l);
        CHECK(models.count(k) == 1);
        const std::string what = k.substr(0, k.find('_'));
        ++count[what];
        if (what == "log" || what == "sill") CHECK(n.within(x, z, 0.3f));              // across the tread
        else CHECK_FALSE(n.within(x, z, 0.85f));                       // beside it, never in the way
        CHECK(n.within(x, z, 6.0f));
        CHECK((s > 0.5f && s < 2.0f));
    }
    CHECK(count["log"] > 100);
    CHECK(count["sill"] > 100);
    CHECK(count["bench"] >= 5);
    CHECK(count["pole"] == count["arms"]);
    CHECK(count["pole"] >= 5);
    CHECK(count["cairn"] > 10);
}

TEST_CASE("the trails as lines are the net's own, unbroken", "[trails]") {
    std::ifstream f(vibe::trails::kFile, std::ios::binary);
    REQUIRE(f);
    const std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), {});
    vibe::trails::Net n;
    REQUIRE(n.load(b));
    const auto l = vibe::trails::lines(n);
    CHECK(l.size() >= 8);
    CHECK(l.size() < 30);
    double all = 0;
    for (const auto& t : l) {
        REQUIRE(t.size() >= 2);
        for (size_t i = 0; i < t.size(); ++i) {
            CHECK(n.within(t[i].first, t[i].second, 0.1f));
            if (i) { const double d = std::hypot(t[i].first - t[i - 1].first, t[i].second - t[i - 1].second); CHECK(d < 40.0); all += d; }
        }
    }
    std::printf("[trails] %zu lines, %.1f km\n", l.size(), all / 1000.0);
    CHECK(all > 8000.0);
}
