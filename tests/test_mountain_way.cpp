// A road over the mountains (engine/mountain_way.h): the way it finds, how steep and how tight it is; and a road's tunnel (engine/sector_tunnel.h).
#include <catch2/catch_test_macros.hpp>

#include "engine/mountain_way.h"
#include "engine/sector_roads.h"
#include "engine/sector_tunnel.h"

#include <cmath>
#include <sstream>

using namespace vibe;
namespace mw = vibe::mountain_way;
namespace sr = vibe::sector_roads;

namespace {
double steepest(const mw::Way& w) { double d = 0.0; for (size_t i = 1; i < w.p.size(); ++i) d = std::max(d, std::abs(w.y[i] - w.y[i - 1]) / std::max(glm::distance(w.p[i], w.p[i - 1]), 1e-6)); return d; }
// A level road of 400 m going north (+z), its tunnel from 100 to 300.
sr::Line bored_line() {
    sr::Line l; l.name = "t"; l.half = 3.25f; l.worn = true;
    for (float z = 0.0f; z <= 400.01f; z += 2.5f) { l.p.push_back({ 0.0f, 10.0f, z }); l.w.push_back(3.25f); }
    l.bores.push_back({ 100.0f, 300.0f, true, true });
    return l;
}
}  // namespace

TEST_CASE("mountain way: up a slope steeper than a road it climbs in bends a car can take", "[link][mountain]") {
    mw::Ask q;
    // level, then 260 m up over 900 m (29 in 100), level again
    q.height = [](double x, double) { return 20.0 + 260.0 * glm::clamp((x - 400.0) / 900.0, 0.0, 1.0); };
    q.a = { 0.0, 0.0 }; q.b = { 1700.0, 0.0 }; q.da = { 1.0, 0.0 }; q.db = { -1.0, 0.0 }; q.ya = 20.0; q.yb = 280.0;
    mw::Way w; std::string err;
    REQUIRE(mw::find(q, w, &err));
    CHECK(glm::distance(w.p.front(), q.a) < 0.5); CHECK(glm::distance(w.p.back(), q.b) < 0.5);
    CHECK(std::abs(w.y.front() - q.ya) < 0.05); CHECK(std::abs(w.y.back() - q.yb) < 0.05);
    CHECK(w.metres > 260.0 / mw::kSteep);                          // (it cannot be shorter and climb that)
    CHECK(steepest(w) < mw::kSteep + 0.01);
    double tight = 1e9; for (const double r : mw::radii(w.p, 3)) tight = std::min(tight, r);
    CHECK(tight > mw::kTightest - 2.5);      // (the bare arc of 15 m, evened out)
    CHECK(w.cut < 2.0 * mw::kDeepest); CHECK(w.fill < 2.0 * mw::kDeepest);
}

TEST_CASE("mountain way: a wall in the way is gone through, and not dug through", "[link][mountain]") {
    mw::Ask q;
    // a ridge 300 m high and some 700 m thick, without an end to go round
    q.height = [](double x, double) { return 20.0 + 300.0 * std::exp(-(x - 2000.0) * (x - 2000.0) / (2.0 * 170.0 * 170.0)); };
    q.a = { 0.0, 0.0 }; q.b = { 4000.0, 0.0 }; q.da = { 1.0, 0.0 }; q.db = { -1.0, 0.0 }; q.ya = 20.0; q.yb = 20.0;
    mw::Way w; std::string err;
    REQUIRE(mw::find(q, w, &err));
    REQUIRE(w.tunnels.size() == 1);
    CHECK(w.tunnels[0].y - w.tunnels[0].x < mw::kLongest + 100.0);
    CHECK(w.tunnels[0].y - w.tunnels[0].x > 300.0);
    CHECK(w.mouths > 60.0);      // (straight at it and straight in)
    double s = 0.0, open = 0.0;
    for (size_t i = 1; i < w.p.size(); ++i) {
        s += glm::distance(w.p[i], w.p[i - 1]);
        if (s < w.tunnels[0].x - 5.0 || s > w.tunnels[0].y + 5.0) open = std::max(open, q.height(w.p[i].x, w.p[i].y) - w.y[i]);
    }
    CHECK(open < mw::kCover + 4.0);
}

TEST_CASE("tunnel: a line with one is written and read, cut in its open parts and its bored one", "[link][tunnel]") {
    const sr::Line l = bored_line();
    std::vector<sr::Line> v; std::string err;
    REQUIRE(sr::parse_ways(sr::ways_text({ l }, 7), v, nullptr, &err));
    REQUIRE(v.size() == 1); REQUIRE(v[0].bores.size() == 1);
    CHECK(std::abs(v[0].bores[0].a - 100.0f) < 0.02f); CHECK(v[0].bores[0].mouth_b);
    CHECK_FALSE(sr::parse_ways("ways 1\nbore 1 5 1 1\n", v, nullptr, &err));      // (of no road)

    const std::vector<sr::Line> open = sr::open_parts(l), in = sr::bored_parts(l);
    REQUIRE(open.size() == 2); REQUIRE(in.size() == 1);
    CHECK(std::abs(open[0].length() - 100.0f) < 0.1f); CHECK(std::abs(open[1].length() - 100.0f) < 0.1f); CHECK(std::abs(in[0].length() - 200.0f) < 0.1f);
    CHECK(std::abs(open[1].s0 - 300.0f) < 0.1f);

    const std::vector<sr::Mouth> m = sr::mouths(l);
    REQUIRE(m.size() == 2);
    CHECK(std::abs(m[0].at.z - 100.0f) < 0.1f); CHECK(m[0].in.y > 0.99f); CHECK(m[1].in.y < -0.99f);
}

TEST_CASE("tunnel: the mountain over it stays whole, and falls to the road before its mouth", "[link][tunnel]") {
    const sr::Line l = bored_line();
    sr::Field f; for (const sr::Line& o : sr::open_parts(l, sr::kPortalBack)) f.add(o, sr::kGroundReach);
    f.mouths = sr::mouths(l);
    const float land = 60.0f;      // (50 m over the road)
    CHECK(sr::ground_delta(f, 0.0f, 200.0f, land) == 0.0f);                             // over its middle
    CHECK(land + sr::ground_delta(f, 0.0f, 97.0f, land) < 10.0f);                       // on the road before the portal
    const float behind = land + sr::ground_delta(f, 0.0f, 101.5f, land);                // at the portal's wall: as high as it, and no higher
    CHECK(behind > 10.0f + sr::kTubeTop); CHECK(behind < 10.0f + sr::kPortalTop);
    float before = behind;
    for (float z = 102.0f; z < 160.0f; z += 1.0f) { const float h = land + sr::ground_delta(f, 0.0f, z, land); CHECK(h >= before - 0.01f); before = h; }
    // the ground never stands over a portal's wall, anywhere along it
    for (float x = -7.0f; x <= 7.0f; x += 1.0f) for (const float z : { 99.0f, 100.3f, 101.2f, 101.6f, 102.4f }) { CAPTURE(x, z); CHECK(20.0f + sr::ground_delta(f, x, z, 20.0f) < 10.0f + sr::kPortalTop); }
}

TEST_CASE("tunnel: who is in it stands on its road, who walks over the mountain on the mountain", "[link][tunnel]") {
    const sr::Line l = bored_line();
    sr::Tubes t; for (const sr::Line& b : sr::bored_parts(l)) t.f.add(b, 6.0f);
    CHECK(std::abs(t.ground(0.0f, 200.0f, 60.0f, 11.0f) - (10.0f - sr::kOver)) < 0.05f);
    CHECK(t.ground(0.0f, 200.0f, 60.0f, 61.0f) == 60.0f);
    for (const float h : { 10.2f, 11.0f, 11.9f, 14.0f }) for (const float z : { 97.0f, 99.0f, 100.5f }) { CAPTURE(h, z); CHECK(t.ground(0.0f, z, h, 11.0f) < 10.0f); }      // (at its mouth, however little of the mountain is there)
    CHECK(t.ground(20.0f, 200.0f, 60.0f, 11.0f) == 60.0f);
    CHECK(t.in({ 2.0f, 11.0f, 200.0f })); CHECK_FALSE(t.in({ 2.0f, 61.0f, 200.0f })); CHECK_FALSE(t.in({ 2.0f, 11.0f, 50.0f }));
    // the floor of the road field: the road, and its walkway a step higher
    sr::Field f; f.add(l, 8.0f); float h = 0.0f;
    REQUIRE(f.floor(0.0f, 200.0f, h)); CHECK(std::abs(h - 10.0f) < 0.15f);
    REQUIRE(f.floor(3.25f + 0.5f, 200.0f, h)); CHECK(h > 10.0f + 0.1f); CHECK(h < 10.0f + 0.25f);
}

TEST_CASE("tunnel: its model, its lamps and its walls", "[link][tunnel]") {
    const sr::Line l = bored_line();
    const std::string mesh = sr::mesh_text({ l }), col = sr::col_text({ l });
    for (const char* part : { "s.t_panel", "s.t_vault", "s.t_lamp", "s.t_stone", "l2.t_stone", "s.t_exit" }) { CAPTURE(part); CHECK(mesh.find(part) != std::string::npos); }
    int lamps = 0; std::istringstream in(col); for (std::string line; std::getline(in, line);) if (line.rfind("lightin ", 0) == 0) ++lamps;
    CHECK(lamps >= 44); CHECK(lamps <= 54);      // (one every 6 m, twice as many for 48 m behind each portal)
    CHECK(col.find("shelter ") != std::string::npos);
    std::vector<glm::vec3> tri; sr::triangles(l, {}, tri);
    REQUIRE(tri.size() % 3 == 0);
    // a wall on either side at a car's height and a roof over it, looking inwards
    int left = 0, right = 0, roof = 0;
    for (size_t i = 0; i + 2 < tri.size(); i += 3) {
        const glm::vec3 c = (tri[i] + tri[i + 1] + tri[i + 2]) / 3.0f, n = glm::cross(tri[i + 1] - tri[i], tri[i + 2] - tri[i]);
        if (c.z < 110.0f || c.z > 290.0f || c.y < 10.5f) continue;
        if (glm::length(n) < 1e-5f) continue;
        const glm::vec3 u = glm::normalize(n);
        if (c.x > 3.9f && u.x < -0.7f) ++right;
        if (c.x < -3.9f && u.x > 0.7f) ++left;
        if (c.y > 15.0f && u.y < -0.5f) ++roof;
    }
    CHECK(left >= 20); CHECK(right >= 20); CHECK(roof >= 20);
}
