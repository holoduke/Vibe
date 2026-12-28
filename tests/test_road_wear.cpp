// A road that has been driven on: engine/road_wear.h, and what engine/sector_roads.cpp makes of it.
#include <catch2/catch_test_macros.hpp>

#include "engine/road_wear.h"
#include "engine/sector_roads.h"

#include <cmath>
#include <string>
#include <vector>

using namespace vibe;
namespace sr = sector_roads;

namespace {
sr::Line straight(float from, float to, float s0) {
    sr::Line l; l.name = "a"; l.half = 3.25f; l.worn = true; l.s0 = s0 + from;
    for (float z = from; z <= to + 0.01f; z += 2.5f) { l.p.push_back({ 0.0f, 10.0f, z }); l.w.push_back(3.25f); }
    return l;
}
}  // namespace

TEST_CASE("road wear: dents lie in the wheels' tracks, some every hundred metres, none deeper than said", "[wear]") {
    int n = 0; float most = 0.0f;
    for (int c = 0; c < 2000; ++c) for (const int k : { -1, 1 }) if (road_wear::Dent d; road_wear::dent_in(c, k, d)) {
        ++n; most = std::max(most, d.deep);
        CHECK(d.x * float(k) - d.rx > 0.0f); CHECK(std::abs(d.x) + d.rx < 3.15f);
        CHECK(d.s - d.rs > float(c) * road_wear::kCell); CHECK(d.s + d.rs < float(c + 1) * road_wear::kCell);
        CHECK(road_wear::dent_depth(d, d.s, d.x) == d.deep); CHECK(road_wear::dent_depth(d, d.s + d.rs, d.x) < 1e-5f);
    }
    const double per_100 = n / (2000.0 * double(road_wear::kCell) / 100.0);
    CHECK(per_100 > 4.0); CHECK(per_100 < 10.0); CHECK(most <= road_wear::kDentMost + 1e-6f);
}

TEST_CASE("road wear: a city road's potholes lie in the wheels' tracks, clear of the next stretch's, and are shallow bowls", "[wear]") {
    for (const bool one : { false, true }) {
        int n = 0; float most = 0.0f;
        for (int c = -1500; c < 1500; ++c) for (const int k : { -1, 1 }) if (road_wear::Dent d; road_wear::hole_in(c, k, one, d)) {
            ++n; most = std::max(most, d.deep);
            CHECK(d.x * float(k) - d.rx > 0.2f); CHECK(std::abs(d.x) + d.rx < (one ? 1.75f : 3.75f));
            CHECK(d.s - d.rs > float(c) * road_wear::kHoleCell); CHECK(d.s + d.rs < float(c + 1) * road_wear::kHoleCell);
            CHECK(d.deep > 0.02f); CHECK(4.0f * d.deep / d.rs < 0.40f);      // (nowhere a wall: its steepest is 0.77 of that)
        }
        CHECK(n > 6000 * 0.24); CHECK(n < 6000 * 0.32); CHECK(most <= road_wear::kHoleMost + 1e-6f);
    }
}

TEST_CASE("road wear: settled by a few cm without a step, as it was laid at its ends and where another road meets it", "[wear]") {
    sr::Line l = straight(0.0f, 1000.0f, 300.0f); l.calm.push_back(800.0f);
    const road_wear::Wear w = sr::wear_of(l);
    CHECK(w.height(300.0f, 1.0f) == 0.0f); CHECK(w.height(1300.0f, -3.0f) == 0.0f); CHECK(w.height(800.0f, 2.0f) == 0.0f);
    float up = 0.0f, down = 0.0f, step = 0.0f, was = 0.0f;
    for (float s = 300.0f; s < 1300.0f; s += 0.05f) {
        const float h = w.sag(s, 2.4f);
        up = std::max(up, h); down = std::min(down, h); step = std::max(step, std::abs(h - was)); was = h;
    }
    CHECK(up > 0.03f); CHECK(up <= road_wear::kSagUp); CHECK(down < -0.01f); CHECK(-down <= road_wear::kSagDown); CHECK(step < 0.0025f);
}

TEST_CASE("road wear: in a tunnel it lies nearly as it was laid, without a dent, also where the road is cut inside", "[wear][tunnel]") {
    sr::Line l = straight(0.0f, 1000.0f, 300.0f); l.bores.push_back({ 300.0f, 700.0f });
    sr::Line cut = straight(500.0f, 1000.0f, 300.0f); cut.before = glm::vec3(0.0f, 10.0f, 497.5f); cut.bores.push_back({ 0.0f, 200.0f, false, true, 200.0f, 0.0f });
    const road_wear::Wear w = sr::wear_of(l), c = sr::wear_of(cut);
    float in = 0.0f, out = 0.0f, apart = 0.0f;
    for (float s = 320.0f; s < 1280.0f; s += 0.05f) for (const float x : { -2.4f, 0.8f, 2.4f }) {
        const float h = std::abs(w.height(s, x)); float& most = s > 600.0f && s < 1000.0f ? in : out; most = std::max(most, h);
        if (s > 810.0f && s < 1270.0f) apart = std::max(apart, std::abs(w.height(s, x) - c.height(s, x)));
    }
    CHECK(in < 0.006f); CHECK(out > 0.03f); CHECK(apart < 1e-4f);
}

TEST_CASE("road wear: a road cut in two is one road", "[wear][link]") {
    const sr::Line whole = straight(0.0f, 1000.0f, 128.0f);
    sr::Line a = straight(0.0f, 500.0f, 128.0f), b = straight(500.0f, 1000.0f, 128.0f);
    a.after = glm::vec3(0.0f, 10.0f, 502.5f); b.before = glm::vec3(0.0f, 10.0f, 497.5f);
    sr::Field one, two; one.add(whole, 8.0f); two.add(a, 8.0f); two.add(b, 8.0f);
    float most = 0.0f;
    for (float z = 1.0f; z < 999.0f; z += 0.37f) for (const float x : { -2.4f, -0.8f, 0.3f, 2.3f }) {
        float h = 0.0f, k = 0.0f;
        REQUIRE(one.floor(x, z, h)); REQUIRE(two.floor(x, z, k)); most = std::max(most, std::abs(h - k));
    }
    CHECK(most < 0.002f);
}

TEST_CASE("road wear: feet, placed cars and wheels have one floor, and the dents are in it", "[wear]") {
    const sr::Line l = straight(0.0f, 400.0f, 77.0f);
    sr::Field f; f.add(l, 8.0f);
    std::vector<glm::vec3> t; sr::triangles(l, {}, t);
    CHECK(t.size() / 3 < 9000);
    float most = 0.0f, deepest = 0.0f; size_t n = 0;
    for (size_t i = 0; i + 2 < t.size(); i += 3) {      // (each triangle's middle)
        const glm::vec3 m = (t[i] + t[i + 1] + t[i + 2]) / 3.0f;
        if (std::abs(m.x) > 3.2f) continue;
        float h = 0.0f; REQUIRE(f.floor(m.x, m.z, h));
        most = std::max(most, std::abs(h - m.y)); deepest = std::max(deepest, 10.0f + sr::wear_of(l).sag(77.0f + m.z, m.x) + sr::kCrown * (1.0f - std::abs(m.x) / 3.25f) - m.y); ++n;
        CHECK(glm::cross(t[i + 1] - t[i], t[i + 2] - t[i]).y > 0.0f);
    }
    INFO("floor and triangles differ by " << most << " m at the most; the deepest dent " << deepest);
    CHECK(n > 500); CHECK(most < 0.012f); CHECK(deepest > 0.02f);
}

TEST_CASE("road wear: written for the game and read back; a road made without it is as new", "[wear][roads]") {
    std::vector<sr::Road> r; std::string err; std::vector<std::string> said; std::vector<sr::Line> v, w;
    REQUIRE(sr::parse("road a\n via 0 0  0 200  40 400\n width 6.5\nroad b\n via 4 200  80 200  160 220\n wear none\n", r, &err));
    REQUIRE(sr::build(r, [](glm::vec2) { return 0.0f; }, v, said, &err));
    CHECK(v[0].worn); CHECK_FALSE(v[1].worn); CHECK(v[0].calm.size() == 1);      // (b begins on it)
    REQUIRE(sr::parse_ways(sr::ways_text(v, 1), w, nullptr, &err));
    CHECK(w[0].worn); CHECK(std::abs(w[0].s0 - v[0].s0) < 0.01f); REQUIRE(w[0].calm.size() == 1); CHECK(std::abs(w[0].calm[0] - v[0].calm[0]) < 0.01f); CHECK_FALSE(w[1].worn);
    sr::Field f; f.add(v[1], 8.0f);
    float h = 0.0f, d = 0.0f, y = 0.0f; REQUIRE(f.floor(80.0f, 200.0f, h)); REQUIRE(f.near_edge(80.0f, 200.0f, d, y)); CHECK(h == y);
    CHECK_FALSE(sr::parse("road a\n via 0 0  0 200\n wear plenty\n", r, &err));
}
