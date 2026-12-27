// Dry country and deserts (engine/climate.h, shaders/climate.glsl): home is left alone, the green gives way step by step, the
// dunes are dunes, and the two travel spots lie where they should.
#include "engine/climate.h"
#include "engine/globe.h"
#include "engine/site_store.h"
#include "engine/terrain.h"
#include "engine/wild_trees.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

using namespace vibe;

namespace {
constexpr float kWl = 20.9f;
struct InChart {                      // (the engine's chart for as long as a test needs it)
    globe::Chart was = globe::current();
    explicit InChart(const globe::Chart& c) { globe::set_current(c); }
    ~InChart() { globe::set_current(was); }
};
// A chart whose content lies round (0, kNearOffZ), as the engine has it there.
globe::Chart chart_at(double east_km, double south_km) { return globe::near_chart(globe::Chart{}, east_km * 1000.0, south_km * 1000.0); }
}

TEST_CASE("climate: nothing of it within 150 km of home", "[climate]") {
    const globe::Chart home;
    for (double r = 0.0; r < 149000.0; r += 7300.0)
        for (int b = 0; b < 24; ++b) {
            const glm::dvec3 G = globe::to_planet(home, r * std::cos(b * 0.2618), r * std::sin(b * 0.2618));
            const climate::Here c = climate::at(G, 0.3f);
            REQUIRE(c.dry == 0.0f);
            REQUIRE(c.kinds.z == 0.0f);
            REQUIRE(climate::ground(57.0f, c, G, kWl) == 57.0f);
        }
}

TEST_CASE("climate: the shaders' map of the dunes is the real one", "[climate]") {
    for (const glm::dvec2 at : { glm::dvec2(745.4, -1552.6), glm::dvec2(2222.4, -1700.4), glm::dvec2(-900.0, 2600.0) }) {
        const globe::Chart c = chart_at(at.x, at.y);
        const climate::DuneMap m = climate::dune_map_of(c);
        double near_ = 0.0, far_ = 0.0;
        for (int b = 0; b < 16; ++b)
            for (double r : { 0.0, 60.0, 900.0, 2000.0, 6000.0 }) {
                const glm::dvec2 l(r * std::cos(b * 0.3927), r * std::sin(b * 0.3927));
                const glm::dvec2 q = m.q0 + m.jx * l.x + m.jz * l.y + m.h0 * (l.x * l.x) + m.h1 * (l.x * l.y) + m.h2 * (l.y * l.y);
                glm::dvec2 d = climate::dune_map(globe::to_planet(c, m.wp0.x + l.x, m.wp0.y + l.y)) - q;
                d -= 25600.0 * glm::floor(d / 25600.0 + 0.5);
                (r > 2000.0 ? far_ : near_) = std::max(r > 2000.0 ? far_ : near_, glm::length(d));
            }
        INFO("off by " << near_ << " m within 2 km, " << far_ << " m at 6 km");
        CHECK(near_ < 0.005);
        CHECK(far_ < 0.10);
    }
}

TEST_CASE("climate: dunes have long backs and slip faces that sand can lie at", "[climate]") {
    climate::Here c;
    c.dry = 1.0f; c.sand = 1.0f; c.kinds = glm::vec3(1.0f, 0.0f, 1.0f);
    const globe::Chart at = chart_at(745.4, -1552.6);
    auto h = [&](double x, double z) { return climate::dunes(c, globe::to_planet(at, x, 12288.0 + z)); };
    float top = 0.0f, steep = 0.0f;
    int over = 0, n = 0;
    for (double z = -3000.0; z < 3000.0; z += 137.0)
        for (double x = -3000.0; x < 3000.0; x += 11.0) {
            const float a = h(x, z), s = std::hypot(h(x + 1.0, z) - a, h(x, z + 1.0) - a);
            top = std::max(top, a); steep = std::max(steep, s); over += s > 0.75f; ++n;
        }
    INFO("highest " << top << " m, steepest " << glm::degrees(std::atan(steep)) << " degrees, " << over << " of " << n << " over 37 degrees");
    CHECK((top > 25.0f && top < 80.0f));
    CHECK(over < n / 200);
}

TEST_CASE("climate: from green land to desert step by step", "[climate]") {
    const globe::Chart at = chart_at(2222.4, -1700.4);
    float last = 1.01f;
    int last_trees = 1 << 30;
    for (float dry : { 0.10f, 0.35f, 0.50f, 0.62f, 0.74f }) {
        climate::Here c;
        c.dry = dry;
        float grass = 0.0f, lo = 1.0f, hi = 0.0f;
        for (int i = 0; i < 4000; ++i) {
            const float x = float(i % 80) * 3.7f, z = 12288.0f + float(i / 80) * 4.1f;
            const float g = climate::cover(c, globe::to_planet(at, x, z), x, z).grass;
            grass += g / 4000.0f; lo = std::min(lo, g); hi = std::max(hi, g);
        }
        int trees = 0;
        for (int cz = 0; cz < 12; ++cz) for (int cx = 0; cx < 12; ++cx)
            for (int j = 0; j < wild::kTreeGrid; ++j) for (int i = 0; i < wild::kTreeGrid; ++i) {
                const auto t = wild::try_at(cx, cz, i, j, false);
                wild::Site s{ float(cx) * wild::kCell + t.lx, float(cz) * wild::kCell + t.lz, 20.f, .98f, 0.f, 0.f };
                s.dry = dry;
                trees += wild::tree_at(s, t, 1.0f).kind >= 0;
            }
        INFO("dry " << dry << ": grass " << grass << " (" << lo << " .. " << hi << "), trees " << trees);
        CHECK(grass <= last); CHECK(trees < last_trees);
        if (dry == 0.10f) CHECK(grass > 0.999f);
        if (dry == 0.50f) { CHECK((grass > 0.35f && grass < 0.90f)); CHECK(hi - lo > 0.4f); CHECK(trees > 20); }      // (in patches, single trees)
        if (dry == 0.74f) CHECK(grass < 0.15f);
        last = grass; last_trees = trees;
    }
}

TEST_CASE("climate: the travel spots are what their names say", "[climate]") {
    SiteHeader dunes, edge;
    REQUIRE(SiteStore::parse_index_line("dunes  745.418 -1552.553 0 0 0 0 Red Dunes", dunes));
    REQUIRE(SiteStore::parse_index_line("steppe 2222.442 -1700.425 0 0 0 0 Desert's Edge", edge));
    SiteHeader bad;
    CHECK_FALSE(SiteStore::parse_index_line("x 1 1 0 300 0 0 X", bad));
    for (const SiteHeader* s : { &dunes, &edge }) {
        InChart in(globe::near_chart(globe::Chart{}, s->east_m, s->south_m));
        const glm::dvec2 p = globe::to_chart(globe::current(), globe::to_planet(globe::Chart{}, s->east_m, s->south_m));
        float sand = 0.0f, rock = 0.0f, dry = 0.0f, lo = 1e9f, hi = -1e9f, woods = 0.0f;
        for (int j = -6; j <= 6; ++j) for (int i = -6; i <= 6; ++i) {
            const float x = float(p.x) + 700.0f * float(i), z = float(p.y) + 700.0f * float(j);
            const climate::Here c = climate::here(x, z);
            const float h = world_ground_height(x, z, kWl, 12);
            sand = std::max(sand, c.kinds.x); rock = std::max(rock, c.kinds.y); dry += c.dry / 169.0f;
            lo = std::min(lo, h); hi = std::max(hi, h);
            woods = std::max(woods, world_forest(x, z, h, 0.98f, kWl));
        }
        INFO(s->name << ": dry " << dry << ", sand " << sand << ", rock " << rock << ", ground " << lo << " .. " << hi << " m, woods " << woods);
        CHECK(lo > kWl); CHECK(hi < 199.0f);                    // (the ray march's ceiling: 200 m)
        if (s == &dunes) { CHECK(sand > 0.95f); CHECK(rock > 0.8f); CHECK(woods == 0.0f); }
        else             { CHECK((dry > 0.45f && dry < 0.72f)); }
    }
}
