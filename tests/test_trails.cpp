// The walking trails (engine/trails.h): the shipped network is whole, runs where home.trails says, and a broken file is no trails.
#include <catch2/catch_test_macros.hpp>
#include "engine/trails.h"
#include "engine/resource.h"
#include "engine/camps.h"
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
using namespace vibe;

TEST_CASE("trails: the shipped network reads back and passes its points", "[trails]") {
    std::ifstream f(vibe::res::where(vibe::trails::kFile), std::ios::binary);
    REQUIRE(f);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    trails::Net n;
    REQUIRE(n.load(b));
    std::ifstream t("levels/city/world/home.trails");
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
    std::ifstream found("levels/city/world/home.trails.found");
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
    std::ifstream f(vibe::res::where(vibe::trails::kFile), std::ios::binary);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    trails::Net n;
    REQUIRE(n.load(b));
    std::set<std::string> models;
    std::ifstream m("levels/city/trails/things.mesh");
    REQUIRE(m);
    for (std::string l; std::getline(m, l);) {
        const size_t dot = l.find('.');
        if (l.rfind("mesh ", 0) == 0 && dot != std::string::npos) models.insert(l.substr(5, dot - 5));
    }
    std::ifstream t("levels/city/world/home.trailthings");
    REQUIRE(t);
    std::map<std::string, int> count;
    for (std::string l; std::getline(t, l);) {
        std::istringstream is(l);
        std::string k; float x = 0, z = 0, yaw = 0, s = 0, dy = 0;
        if (!(is >> k >> x >> z >> yaw >> s >> dy)) continue;
        INFO(l);
        if (k == "over" || k == "seat" || k == "camp") continue;                                      // (the walkers' floor over a brook, no model: its own test below)
        CHECK(models.count(k) == 1);
        const std::string what = k.substr(0, k.find('_'));
        ++count[what];
        if (what == "camp") { CHECK(n.within(x, z, 8.0f)); continue; }      // (on its own trodden ground; its own test below)
        if (what == "deck" || what == "rail" || what == "ford") { CHECK(n.within(x, z, 1.0f)); CHECK(dy > 10.0f); continue; }      // (over a brook, at a height of their own)
        if (what == "root") CHECK(std::abs(dy) < 0.4f);
        if (what == "log" || what == "sill" || what == "root") CHECK(n.within(x, z, what == "root" ? 0.7f : 0.3f));      // across the tread (a root comes in from its tree)
        else CHECK_FALSE(n.within(x, z, 0.85f));                       // beside it, never in the way
        CHECK(n.within(x, z, 6.0f));
        CHECK((s > 0.5f && s < 2.0f));
    }
    CHECK(count["log"] > 100);
    CHECK(count["sill"] > 100);
    CHECK(count["root"] > 300);
    CHECK(count["deck"] >= 10);
    CHECK(count["rail"] == count["deck"]);
    CHECK(count["ford"] >= 6);
    CHECK(count["bench"] >= 5);
    CHECK(count["pole"] == count["arms"]);
    CHECK(count["pole"] >= 5);
    CHECK(count["cairn"] > 10);
}

TEST_CASE("the trails as lines are the net's own, unbroken", "[trails]") {
    std::ifstream f(vibe::res::where(vibe::trails::kFile), std::ios::binary);
    REQUIRE(f);
    const std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), {});
    vibe::trails::Net n;
    REQUIRE(n.load(b));
    const auto l = vibe::trails::lines(n);
    size_t walks = 0;                                   // (the rest: short cuts from leg to leg of a steep turn, which no hiker is sent along)
    for (const auto& t : l) walks += t.size() > 30;
    CHECK(walks >= 8);
    CHECK(walks < 35);
    CHECK(l.size() < 80);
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

TEST_CASE("trails: where one goes over a brook there is a floor from bank to bank", "[trails]") {
    std::ifstream f("levels/city/world/home.trailthings", std::ios::binary);
    REQUIRE(f);
    const std::string text((std::istreambuf_iterator<char>(f)), {});
    const auto all = trails::overs(text);
    REQUIRE(all.size() >= 2);
    for (const auto& o : all) {
        const float L = std::hypot(o.bx - o.ax, o.bz - o.az);
        CHECK(L > 3.0f);
        CHECK(L < 14.0f);
        for (float u : { 0.02f, 0.5f, 0.98f }) {
            float y = 0.0f;
            CHECK(trails::over_at(all, o.ax + (o.bx - o.ax) * u, o.az + (o.bz - o.az) * u, y));
            CHECK(y == o.y);
        }
        float y = 0.0f;
        CHECK_FALSE(trails::over_at(all, o.ax - (o.bx - o.ax) * 0.1f, o.az - (o.bz - o.az) * 0.1f, y));
        const float s = (o.half + 0.1f) / L;
        CHECK_FALSE(trails::over_at(all, 0.5f * (o.ax + o.bx) - (o.bz - o.az) * s, 0.5f * (o.az + o.bz) + (o.bx - o.ax) * s, y));
    }
    CHECK(trails::overs("log_1 1 2 3 4 5\nover 1 2\n").empty());
}

TEST_CASE("trails: a camp has its fire, its seats and dry level ground a little off the way", "[trails][camps]") {
    std::ifstream f("levels/city/world/home.trailthings", std::ios::binary);
    REQUIRE(f);
    const auto all = vibe::camps::read(std::string((std::istreambuf_iterator<char>(f)), {}));
    CHECK(all.size() >= 3);
    for (const auto& c : all) {
        CAPTURE(c.x, c.z);
        REQUIRE(c.seats.size() == 6);
        for (const auto& s : c.seats) {
            const float dx = c.x - s.x, dz = c.z - s.z, d = std::hypot(dx, dz);
            CHECK(d > 1.7f); CHECK(d < 2.3f);                                             // (near enough to be warm, not in it)
            CHECK((dx * std::sin(s.yaw) - dz * std::cos(s.yaw)) / d > 0.9f);             // he looks at the fire
        }
        for (const auto& o : all) if (&o != &c) CHECK(std::hypot(o.x - c.x, o.z - c.z) > 900.0f);
    }
}
