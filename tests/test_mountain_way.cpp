// A road over the mountains (engine/mountain_way.h): the way it finds, how steep and how tight it is; and a road's tunnel (engine/sector_tunnel.h).
#include <catch2/catch_test_macros.hpp>

#include "engine/mountain_way.h"
#include "engine/sector_bridge.h"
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

// (2026-12-29, the owner: "the road is making bends which are too much for a road like this. Avoid that. Only at steep mountains.")
TEST_CASE("mountain way: through rolling land it runs in long bends, not round every hill", "[link][mountain]") {
    mw::Ask q;
    q.height = [](double x, double z) { return 60.0 + 9.0 * std::sin(x / 85.0 + 0.4) * std::cos(z / 95.0) + 5.0 * std::sin(z / 60.0); };
    q.a = { 0.0, 0.0 }; q.b = { 5000.0, 1400.0 }; q.da = { 1.0, 0.0 }; q.db = { -1.0, 0.0 }; q.ya = q.height(0.0, 0.0); q.yb = q.height(5000.0, 1400.0);
    mw::Way w; std::string err;
    REQUIRE(mw::find(q, w, &err));
    const std::vector<double> R = mw::radii(w.p, 3);
    double s = 0.0, turned = 0.0, tight = 1e9;
    for (size_t i = 1; i < w.p.size(); ++i) { const double d = glm::distance(w.p[i], w.p[i - 1]); s += d; if (s > 200.0 && s < w.metres - 200.0) { tight = std::min(tight, R[i]); turned += d / R[i]; } }
    CHECK(tight > 110.0);
    CHECK(turned / (w.metres / 1000.0) < 0.9);      // (radians a kilometre)
    CHECK(w.metres < 1.06 * glm::distance(q.a, q.b));
    CHECK(w.cut < 14.0); CHECK(w.fill < 14.0);
    CHECK(w.bridges.empty()); CHECK(w.tunnels.empty());
}

TEST_CASE("mountain way: over a river goes a bridge, from bank to bank and high enough", "[link][mountain]") {
    mw::Ask q; const auto off = [](double x, double z) { return std::abs(x - 2000.0 - 60.0 * std::sin(z / 300.0)); };
    q.height = [&](double x, double z) { const double d = off(x, z); return d < 22.0 ? 47.0 : d < 40.0 ? 47.0 + (d - 22.0) * 0.4 : 54.2 + 4.0 * std::sin(x / 130.0); };
    q.river = [&](double x, double z) { return off(x, z) < 27.0 ? 49.0 : -1e9; };
    q.a = { 0.0, 0.0 }; q.b = { 4000.0, 900.0 }; q.da = { 1.0, 0.0 }; q.db = { -1.0, 0.0 }; q.ya = q.height(0.0, 0.0); q.yb = q.height(4000.0, 900.0);
    mw::Way w; std::string err;
    REQUIRE(mw::find(q, w, &err));
    REQUIRE(w.bridges.size() == 1); REQUIRE(w.waters.size() == 1);
    CHECK(w.waters[0] == 49.0); CHECK(w.bridges[0].y - w.bridges[0].x < mw::kBridgeLongest + 20.0);
    double s = 0.0;
    for (size_t i = 1; i < w.p.size(); ++i) {
        s += glm::distance(w.p[i], w.p[i - 1]);
        const bool on = s > w.bridges[0].x && s < w.bridges[0].y;
        if (q.river(w.p[i].x, w.p[i].y) > -1e8) { CAPTURE(s); CHECK(on); CHECK(w.y[i] > 49.0 + 5.2); }
    }
    CHECK(steepest(w) < mw::kSteep + 0.01);
}

TEST_CASE("bridge: a line with one is written and read, stood on, and nobody's ceiling", "[link][bridge]") {
    sr::Line l; l.name = "t"; l.half = 3.25f; l.worn = true;
    for (float z = 0.0f; z <= 200.01f; z += 2.5f) { l.p.push_back({ 0.0f, 10.0f, z }); l.w.push_back(3.25f); }
    l.bridges.push_back({ 70.0f, 130.0f, 3.5f });
    std::vector<sr::Line> v; std::string err;
    REQUIRE(sr::parse_ways(sr::ways_text({ l }, 7), v, nullptr, &err));
    REQUIRE(v[0].bridges.size() == 1); CHECK(std::abs(v[0].bridges[0].water - 3.5f) < 0.01f);
    // no ground is made for it
    const std::vector<sr::Line> g = sr::ground_parts(l);
    REQUIRE(g.size() == 2); CHECK(std::abs(g[0].length() - 70.0f) < 0.1f); CHECK(std::abs(g[1].length() - 70.0f) < 0.1f);
    CHECK(sr::bridged(l, 100.0f)); CHECK_FALSE(sr::bridged(l, 60.0f));
    // its deck, its walkway, and beside it nothing
    sr::Field f; f.add(l, 8.0f); float h = 0.0f;
    REQUIRE(f.floor(0.0f, 100.0f, h)); CHECK(std::abs(h - 10.0f) < 0.15f);
    REQUIRE(f.floor(3.25f + 0.5f, 100.0f, h)); CHECK(h > 10.1f); CHECK(h < 10.3f);
    CHECK_FALSE(f.floor(3.25f + 1.6f, 100.0f, h));
    sr::bridge_who().store(4.0f); CHECK_FALSE(f.floor(0.0f, 100.0f, h)); CHECK(f.floor(0.0f, 30.0f, h)); sr::bridge_who().store(1e9f);      // (in the river under it; beside the river)
    // a wall on both sides, and room for a boat
    std::vector<glm::vec3> tri; sr::triangles(l, {}, tri);
    int left = 0, right = 0; bool clear = true;
    for (size_t i = 0; i + 2 < tri.size(); i += 3) {
        const glm::vec3 c = (tri[i] + tri[i + 1] + tri[i + 2]) / 3.0f, n = glm::cross(tri[i + 1] - tri[i], tri[i + 2] - tri[i]); if (glm::length(n) < 1e-6f) continue;
        const glm::vec3 u = glm::normalize(n);
        if (c.z > 72.0f && c.z < 128.0f && c.y > 10.4f && c.y < 11.2f) { if (c.x > 3.9f && u.x < -0.9f) ++right; if (c.x < -3.9f && u.x > 0.9f) ++left; }
        for (int k = 0; k < 3; ++k) if (std::abs(tri[i + size_t(k)].z - 100.0f) < 5.0f && tri[i + size_t(k)].y > -0.4f && tri[i + size_t(k)].y < 6.5f) clear = false;
    }
    CHECK(left >= 8); CHECK(right >= 8); CHECK(clear);
    const std::string mesh = sr::mesh_text({ l });
    for (const char* part : { "s.b_stone", "s.b_dressed", "s.b_walk", "l2.b_stone" }) { CAPTURE(part); CHECK(mesh.find(part) != std::string::npos); }
    CHECK(mesh.find("nan") == std::string::npos); CHECK(mesh.find("inf") == std::string::npos);
}

// (2026-12-30, the owner: "the road must remain straight" over that hill: `straight`)
TEST_CASE("mountain way: dead straight up a hill to its top, and level there", "[link][mountain]") {
    mw::Ask q; q.a = { 100.0, 50.0 }; q.b = { 940.0, 680.0 }; const glm::dvec2 d = glm::normalize(q.b - q.a);
    q.height = [&](double x, double z) { const double t = glm::clamp(glm::dot(glm::dvec2(x, z) - q.a, d) / 1050.0, 0.0, 1.0); return 30.0 + 85.0 * t * t * (3.0 - 2.0 * t) + 0.6 * std::sin(0.11 * x) * std::cos(0.07 * z); };
    q.ya = q.height(q.a.x, q.a.y); q.yb = q.height(q.b.x, q.b.y);
    mw::Way w; std::string err; REQUIRE(mw::straight(q, w, &err));
    CHECK(std::abs(w.metres - 1050.0) < 0.01); CHECK(w.y.front() == q.ya); CHECK(w.y.back() == q.yb); CHECK(steepest(w) < mw::kSteepStraight + 0.002); CHECK(w.cut < 4.0); CHECK(w.fill < 4.0); CHECK(w.crest > 400.0);
    double aside = 0.0; for (const glm::dvec2& p : w.p) aside = std::max(aside, std::abs((p.x - q.a.x) * d.y - (p.y - q.a.y) * d.x));
    CHECK(aside < 1e-6);
    // ... and on down behind it: over the crest no step, no edge
    mw::Ask n = q; n.a = q.b; n.b = q.b + d * 900.0; n.ya = q.yb; n.height = [&](double x, double z) { const double t = glm::clamp(glm::dot(glm::dvec2(x, z) - q.b, d) / 900.0, 0.0, 1.0); return 115.0 - 80.0 * t * t * (3.0 - 2.0 * t); }; n.yb = 35.0;
    mw::Way on; REQUIRE(mw::straight(n, on, &err)); mw::append(w, on); w.y[size_t(std::lround(1050.0 / mw::kStep))] += 0.5;
    mw::ease(w, 1050.0); CHECK(steepest(w) < mw::kSteepStraight + 0.002);
    for (size_t i = 1; i + 1 < w.y.size(); ++i) REQUIRE(std::abs(w.y[i + 1] - 2.0 * w.y[i] + w.y[i - 1]) < 0.05);
    REQUIRE(mw::straight(q, w, &err));
    // not through a river, nor over somebody's land
    q.shut = [](double x, double) { return x > 400.0 && x < 500.0; }; CHECK_FALSE(mw::straight(q, w, &err)); q.shut = {};
    q.river = [](double x, double) { return x > 400.0 && x < 430.0 ? 20.0 : -1e9; }; CHECK_FALSE(mw::straight(q, w, &err));
}

// (2026-12-30: the road from home goes over the hill before Neo City, where the view is: `via`)
TEST_CASE("mountain way: two stretches put together are one way", "[link][mountain]") {
    mw::Ask q;
    q.height = [](double x, double z) { return 20.0 + 40.0 * std::exp(-((x - 900.0) * (x - 900.0) + (z - 300.0) * (z - 300.0)) / (2.0 * 260.0 * 260.0)); };
    const glm::dvec2 top{ 900.0, 300.0 }, along = glm::normalize(glm::dvec2(1.0, 0.2));
    q.a = { 0.0, 0.0 }; q.da = { 1.0, 0.0 }; q.ya = q.height(0.0, 0.0); q.b = top; q.db = -along; q.yb = 60.0;
    mw::Way w, on; std::string err; REQUIRE(mw::find(q, w, &err));
    q.a = top; q.da = along; q.ya = 60.0; q.b = { 2000.0, 100.0 }; q.db = { -1.0, 0.0 }; q.yb = q.height(2000.0, 100.0);
    REQUIRE(mw::find(q, on, &err));
    const size_t first = w.p.size(); const double metres = w.metres + on.metres;
    mw::append(w, on);
    CHECK(w.p.size() >= first + on.p.size() - 1); CHECK(w.p.size() <= first + on.p.size()); CHECK(w.y.size() == w.p.size());      // (the point they share: once, or twice a hand apart) CHECK(std::abs(w.metres - metres) < 1e-6);
    CHECK(glm::distance(w.p[first - 1], top) < 0.5); CHECK(steepest(w) < mw::kSteep + 0.01);
    // no step and no corner where they meet
    double tight = 1e9; const auto r = mw::radii(w.p, 3); for (size_t i = first - 8; i < first + 8; ++i) tight = std::min(tight, r[i]);
    CHECK(tight > 40.0); CHECK(std::abs(w.y[first] - w.y[first - 1]) < 0.5);
}
