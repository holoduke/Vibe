// The road from one sector to another (engine/sector_link.h): the way it finds, and that a line cut in two is one road.
#include <catch2/catch_test_macros.hpp>

#include "engine/sector_link.h"
#include "engine/sector_register.h"
#include "engine/sector_roads.h"

#include <cmath>

using namespace vibe;

namespace {
double longest_step(const std::vector<glm::dvec2>& v) { double d = 0.0; for (size_t i = 1; i < v.size(); ++i) d = std::max(d, glm::distance(v[i], v[i - 1])); return d; }
double length(const std::vector<glm::dvec2>& v) { double d = 0.0; for (size_t i = 1; i < v.size(); ++i) d += glm::distance(v[i], v[i - 1]); return d; }
}  // namespace

TEST_CASE("sector link: over level land it goes straight, out of the one road and into the other", "[link]") {
    sector_link::Ask q;
    q.a = { 0.0, 0.0 }; q.b = { 5000.0, 800.0 }; q.da = { 0.0, 1.0 }; q.db = { 0.0, -1.0 };
    q.height = [](double, double) { return 50.0; };
    std::vector<glm::dvec2> v; std::string err;
    REQUIRE(sector_link::find_way(q, v, &err));
    CHECK(glm::distance(v.front(), q.a) < 1e-6);
    CHECK(glm::distance(v.back(), q.b) < 1e-6);
    CHECK(longest_step(v) < 80.0);
    CHECK(length(v) < 1.10 * glm::distance(q.a, q.b));
    CHECK(glm::dot(glm::normalize(v[1] - v[0]), q.da) > 0.9);
    CHECK(glm::dot(glm::normalize(v[v.size() - 2] - v.back()), q.db) > 0.9);
}

TEST_CASE("sector link: round water, through the gap in a ridge, and no way where there is none", "[link]") {
    sector_link::Ask q;
    q.a = { -2000.0, 0.0 }; q.b = { 2000.0, 0.0 }; q.da = { 1.0, 0.0 }; q.db = { -1.0, 0.0 };
    q.water = 1.0;
    std::vector<glm::dvec2> v; std::string err;
    // a lake of 600 m in the way
    q.height = [](double x, double z) { return x * x + z * z < 600.0 * 600.0 ? -5.0 : 20.0; };
    REQUIRE(sector_link::find_way(q, v, &err));
    for (const glm::dvec2& p : v) CHECK(glm::length(p) > 600.0);
    CHECK(length(v) < 5200.0);
    // a ridge 200 m high with a pass at z = 700
    q.height = [](double x, double z) { const double pass = 1.0 - std::exp(-(z - 700.0) * (z - 700.0) / (2.0 * 150.0 * 150.0)); return 20.0 + 200.0 * pass * std::exp(-x * x / (2.0 * 200.0 * 200.0)); };
    REQUIRE(sector_link::find_way(q, v, &err));
    double top = 0.0; for (const glm::dvec2& p : v) top = std::max(top, q.height(p.x, p.y));
    CHECK(top < 60.0);
    // an arm of the sea from side to side
    q.height = [](double x, double) { return std::abs(x) < 300.0 ? -5.0 : 20.0; };
    CHECK_FALSE(sector_link::find_way(q, v, &err));
    CHECK_FALSE(err.empty());
}

TEST_CASE("sector link: it leaves a turning place on a bank at that place's own height", "[link][roads]") {
    // the land falls 1 in 3 away from a road that ends in a turning place
    const auto land = [](glm::vec2 q) { return q.y > 6.0f ? std::max(-0.33f * (q.y - 6.0f), -9.0f) : 0.0f; };
    sector_roads::Road a, b; std::vector<sector_roads::Line> u, v; std::vector<std::string> said; std::string err;
    a.name = "a"; a.via = { { -200.0f, 0.0f }, { -100.0f, 0.0f }, { 0.0f, 0.0f } }; a.cars = 1; a.turn = true;
    REQUIRE(sector_roads::build({ a }, land, u, said, &err));
    b.name = "b"; b.via = { { 0.0f, 0.0f }, { 0.0f, 60.0f }, { 0.0f, 160.0f }, { 0.0f, 300.0f } }; b.cars = 1;
    REQUIRE(sector_roads::build({ b }, land, v, said, &err, &u));
    sector_roads::Field f; f.add(u[0], 8.0f);
    const std::vector<glm::vec3>& p = v[0].p;
    float d = 0.0f, y = 0.0f;
    REQUIRE(f.near_edge(p[0].x, p[0].z, d, y));
    CHECK(d < 0.0f);
    CHECK(std::abs(p[0].y - y) < 0.05f);
    for (size_t i = 1; i < p.size(); ++i) CHECK(std::abs(p[i].y - p[i - 1].y) < 0.125f * glm::distance(glm::vec2(p[i].x, p[i].z), glm::vec2(p[i - 1].x, p[i - 1].z)));
}

TEST_CASE("sector link: a line cut in two is one road", "[link]") {
    sector_roads::Road r; r.name = "x"; r.width = 6.5f;
    for (int i = 0; i <= 12; ++i) r.via.push_back({ 60.0f * float(i), 90.0f * std::sin(0.6f * float(i)) });
    std::vector<sector_roads::Line> v; std::vector<std::string> said; std::string err;
    REQUIRE(sector_roads::build({ r }, [](glm::vec2 p) { return 20.0f + 0.01f * p.x; }, v, said, &err));
    const sector_roads::Line& L = v[0];
    const size_t cut = L.p.size() / 2;
    sector_roads::Line a = L, b = L;
    a.p.assign(L.p.begin(), L.p.begin() + ptrdiff_t(cut) + 1); a.w.assign(L.w.begin(), L.w.begin() + ptrdiff_t(cut) + 1); a.after = L.p[cut + 1];
    b.p.assign(L.p.begin() + ptrdiff_t(cut), L.p.end()); b.w.assign(L.w.begin() + ptrdiff_t(cut), L.w.end()); b.before = L.p[cut - 1];
    for (size_t i = 1; i <= cut; ++i) b.s0 += glm::distance(L.p[i], L.p[i - 1]);      // (the metres go on: its dents are where they were)
    // the triangles of the two are those of the whole
    std::vector<glm::vec3> whole, two;
    sector_roads::triangles(L, {}, whole); sector_roads::triangles(a, {}, two); sector_roads::triangles(b, {}, two);
    REQUIRE(whole.size() == two.size());
    float off = 0.0f; for (size_t i = 0; i < whole.size(); ++i) off = std::max(off, glm::distance(whole[i], two[i]));
    CHECK(off < 2e-3f);
    // ... and what the file keeps of a piece says where the next one goes on
    std::vector<sector_roads::Line> back;
    REQUIRE(sector_roads::parse_ways(sector_roads::ways_text({ b }, 0), back, nullptr, &err));
    REQUIRE(back.size() == 1);
    REQUIRE(back[0].before.has_value()); CHECK_FALSE(back[0].after.has_value());
    CHECK(glm::distance(*back[0].before, *b.before) < 0.02f);
}

TEST_CASE("sector link: the register names a road's pieces, and they settle no sector", "[link][register]") {
    namespace sr = sector_register;
    sr::Node n; std::string err;
    REQUIRE(sr::parse("vibe-sectors 1\nroad 2-9-254-255 a-b-1 2 a-b/1\n", "x/root.sectors", {}, n, &err));
    REQUIRE(n.problems.empty());
    REQUIRE(n.entries.size() == 1);
    CHECK(n.entries[0].what == sr::Entry::Road);
    CHECK(n.entries[0].package());
    CHECK(n.entries[0].version == 2);
    CHECK(n.entries[0].from == "x/a-b/1");
    sector::Id c; REQUIRE(sector::parse("2-9-254-255", c));
    CHECK(sr::of_sector(n.entries, c) == nullptr);
}
