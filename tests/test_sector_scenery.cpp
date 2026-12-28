// What stands round a tunnel's portal (engine/sector_scenery.h): on a slope with a road out of it, nothing of it on the road, in the opening or in
// the air, and every line of it is one the game reads.
#include <catch2/catch_test_macros.hpp>

#include "engine/garden.h"
#include "engine/sector_scenery.h"
#include "engine/wild_trees.h"

#include <cmath>
#include <cstdio>
#include <sstream>

using namespace vibe;

TEST_CASE("sector scenery: rocks and bushes round a portal stand on the land, off the road", "[scenery][link]") {
    // a mountain that goes up toward -z at 35 degrees, a road out of it along +z, a wall of 8 m where it goes in
    const auto land = [](double x, double z) { return z < -1.3 ? 208.0 + 0.7 * -z + 0.4 * std::sin(x * 0.3) : 200.0 + (std::abs(x) > 5.0 ? (std::abs(x) - 5.0) * (x < 0 ? 0.6 : -0.6) : 0.0); };
    sector_scenery::Site site{ land, [](double x, double z) { return z > -1.0 ? float(std::abs(x) - 4.0) : float(std::hypot(std::max(std::abs(x) - 4.0, 0.0), z + 1.0)); } };
    sector_scenery::Scene s;
    sector_scenery::portal(site, { 0.0, 200.0, 0.0 }, { 0.0, 1.0 }, 4.0f, 1, s);
    CHECK(s.rocks.size() > 60); CHECK(s.rocks.size() < 400);
    CHECK(s.plants.size() > 60); CHECK(s.plants.size() < 400);
    int above = 0;
    for (const auto& r : s.rocks) {
        const float w = sector_scenery::footprint(r.piece) * r.size;
        REQUIRE(w > 0.0f);
        CHECK(site.road(r.p.x, r.p.z) > 0.8f * w);
        CHECK(r.p.y <= land(r.p.x, r.p.z) + 0.01);
        CHECK(r.p.y > land(r.p.x, r.p.z) - 1.6 * double(w) - 0.6);
        above += r.p.z < -2.0 ? 1 : 0;
    }
    CHECK(above > 8);
    for (const auto& p : s.plants) { CHECK(site.road(p.p.x, p.p.z) > 1.0f); CHECK(std::abs(p.p.y - land(p.p.x, p.p.z)) < 0.5); }
    // the same again: made twice, the same files
    sector_scenery::Scene t; sector_scenery::portal(site, { 0.0, 200.0, 0.0 }, { 0.0, 1.0 }, 4.0f, 1, t);
    const auto own = [](const glm::dvec3& p) { return p - glm::dvec3(0.0, 200.0, 0.0); };
    const std::string text = sector_scenery::lines(s, own);
    CHECK(text == sector_scenery::lines(t, own));
    // as the game reads them
    std::istringstream in(text); std::string l; size_t rocks = 0; std::vector<garden::Spot> spots;
    while (std::getline(in, l)) {
        char n[24]; float v[6];
        if (std::sscanf(l.c_str(), "rock %23s %f %f %f %f %f %f", n, v, v + 1, v + 2, v + 3, v + 4, v + 5) == 7) ++rocks;
        else REQUIRE(garden::parse_line(l.c_str(), glm::vec3(0.0f), spots));
    }
    CHECK(rocks == s.rocks.size());
    REQUIRE(spots.size() == s.plants.size());
    for (const auto& q : spots) { CHECK(q.kind >= garden::kWild); CHECK(q.kind < garden::kWild + wild::KindCount); CHECK(!q.indoor); }
}
