// THROUGH TRAFFIC (npc/through.h): the road made of what pieces are there, and the cars on it.
#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <catch2/catch_approx.hpp>

#include "engine/sector_roads.h"
#include "npc/npc.h"
#include "npc/through.h"
#include "npc/vehicle_space.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <vector>

using namespace vibe;
using namespace vibe::npc;

namespace {
glm::vec2 flat(glm::vec3 p) { return { p.x, p.z }; }
std::vector<glm::vec3> line(glm::vec2 a, glm::vec2 b, float wave = 0.0f) {      // (a point every 2.5 m; `wave`: it winds that far to either side, straight at its ends)
    std::vector<glm::vec3> v;
    const float L = glm::distance(a, b); const glm::vec2 d = (b - a) / L, r(-d.y, d.x);
    const int n = int(L / 2.5f);
    for (int i = 0; i <= n; ++i) {
        const float u = L * float(i) / float(n), in = std::clamp(std::min(u, L - u) / 200.0f - 0.5f, 0.0f, 1.0f);
        const glm::vec2 q = a + d * u + r * (wave * in * in * std::sin(u * 0.012f));
        v.push_back({ q.x, 0.01f * q.x, q.y });
    }
    return v;
}
constexpr float kRing = 800.0f;
Road ring() {
    Road o; o.length = 2.0f * 3.14159265f * kRing;
    o.at = [](float s, glm::vec3& p, glm::vec2& d) { const float a = s / kRing; p = glm::vec3(std::cos(a) * kRing, 0.0f, std::sin(a) * kRing); p.y = 0.01f * p.x; d = glm::vec2(-std::sin(a), std::cos(a)); return true; };
    return o;
}
float off_ring(glm::vec3 p) { return std::abs(glm::length(flat(p)) - kRing); }
// A ring road, a road out of it, the link's two pieces, and a village's lane with a turning place at each end.
std::vector<RoadPiece> pieces() {
    std::vector<RoadPiece> v;
    v.push_back({ line({ 2600, 0 }, { 5200, 0 }, 60.0f), false, true });
    v.push_back({ line({ 1000, 0 }, { 800, 0 }), false, false });                // (the city's own: from the link to the ring)
    v.push_back({ line({ 2600, 0 }, { 1002, 0 }, 40.0f), false, true });         // (laid the other way round)
    v.push_back({ line({ 5198, 0 }, { 5900, 0 }), true, false });
    v.push_back({ line({ 9000, 900 }, { 9000, 1900 }), false, true });           // (another road, elsewhere)
    return v;
}
}  // namespace

TEST_CASE("The road between two places is one line, whatever pieces it came in", "[npc][through]") {
    const ThroughRoad r = through_road(pieces(), { 3000, 0, 20 }, 900.0f, off_ring);
    REQUIRE(r.p.size() > 100);
    INFO("from " << r.p.front().x << " " << r.p.front().z << " (" << int(r.first) << ") to " << r.p.back().x << " " << r.p.back().z << " (" << int(r.last) << ")");
    CHECK(((r.first == ThroughRoad::Joins && r.last == ThroughRoad::Turns) || (r.last == ThroughRoad::Joins && r.first == ThroughRoad::Turns)));
    CHECK(r.length() == Catch::Approx(5400.0f).margin(140.0f));
    float worst = 0.0f;
    for (size_t i = 1; i < r.p.size(); ++i) worst = std::max(worst, glm::distance(flat(r.p[i]), flat(r.p[i - 1])));
    CHECK(worst < 9.0f);
    // the lane: on the right of who drives it, both ways
    for (const int way : { 1, -1 }) for (float u = 60.0f; u < r.length() - 60.0f; u += 37.0f) {
        glm::vec2 d; const glm::vec3 m = r.at(u, d), l = r.lane(u, way);
        d *= float(way);
        CHECK(glm::dot(flat(l) - flat(m), glm::vec2(-d.y, d.x)) == Catch::Approx(1.9f).margin(0.02f));
    }
    float u = 0.0f, off = 0.0f;
    REQUIRE(r.find({ 3000, 0, 20 }, u, off));
    CHECK(off < 85.0f);
    // round the turning place and back: no corner in it, and nowhere off the asphalt
    const int way = r.last == ThroughRoad::Turns ? 1 : -1;
    const std::vector<glm::vec3> a = r.ahead(r.stop(way) - 120.0f * float(way), way, 320.0f);
    REQUIRE(a.size() > 40);
    glm::vec2 cd; const glm::vec3 C = r.at(r.stop(way), cd);
    for (size_t i = 2; i < a.size(); ++i) {
        const glm::vec2 p = flat(a[i - 1]) - flat(a[i - 2]), q = flat(a[i]) - flat(a[i - 1]);
        CHECK(glm::length(q) < 6.0f);
        CHECK(glm::dot(glm::normalize(p), glm::normalize(q)) > 0.75f);
        const float to_c = glm::distance(flat(a[i]), flat(C));
        if (to_c > sector_roads::kTurnR + 14.0f) { float x = 0.0f, o = 0.0f; r.find(a[i], x, o); CHECK(o < 2.2f); }
        else CHECK(to_c < 25.0f);
    }
    CHECK(glm::distance(flat(a.back()), flat(C)) > 140.0f);
    // nobody near: none; and a piece alone goes on beyond what is there
    CHECK(through_road(pieces(), { 3000, 0, 4000 }, 900.0f, off_ring).p.empty());
    const ThroughRoad alone = through_road(pieces(), { 9000, 0, 1000 }, 900.0f, off_ring);
    CHECK(alone.first == ThroughRoad::Open); CHECK(alone.last == ThroughRoad::Open);
}

namespace {
struct Trip {
    World w; VehicleSpace space;
    std::map<int, glm::vec3> was;
    int  came = 0, joined = 0, touched = 0, near_ = 0; float nearest_new = 1e9f, worst_off = 0.0f, worst_step = 0.0f; double v_sum = 0.0; int v_n = 0; int most = 0;
    std::shared_ptr<const ThroughRoad> road;
    explicit Trip(int cars = 8) {
        w.configure_town({}, {}, kMaxAgents);
        w.set_hikers(false);
        w.set_space(&space);
        w.set_ground([](float x, float) { return 0.01f * x; }, [](float, float) { return true; });
        w.set_road(ring());
        w.set_through_cars(6);
        w.populate(91u, cars);
        road = std::make_shared<const ThroughRoad>(through_road(pieces(), { 3000, 0, 20 }, 900.0f, off_ring));
        w.set_through(road);
    }
    void run(float seconds, const std::function<glm::vec3(float)>& eye) {
        for (float t = 0.0f; t < seconds; t += kStep) {
            const glm::vec3 e = eye(t);
            w.set_eyes({ e });
            w.update(kStep);
            most = std::max(most, w.through_count());
            std::vector<const View*> on;
            std::map<int, glm::vec3> now;
            for (const View& v : w.state()) if (v.kind == Kind::Car && !v.hidden && v.pos.y > -1000.0f) {
                float u = 0.0f, off = 0.0f;
                if (!road->find(v.pos, u, off) || off > 14.0f || glm::length(flat(v.pos)) < kRing + 9.0f) { now[int(v.id)] = v.pos; if (!was.count(int(v.id)) && t > 0.5f) { ++came; nearest_new = std::min(nearest_new, glm::distance(e, v.pos)); } continue; }
                now[int(v.id)] = v.pos;
                on.push_back(&v);
                const auto o = was.find(int(v.id));
                if (o == was.end() || glm::distance(o->second, v.pos) > 60.0f) { ++came; if (glm::distance(e, v.pos) < 349.0f) std::printf("[through] new car %d at %.1f s at %.1f %.1f, %.0f m from him; was %d\n", int(v.id), double(t), double(v.pos.x), double(v.pos.z), double(glm::distance(e, v.pos)), int(o != was.end())); nearest_new = std::min(nearest_new, glm::distance(e, v.pos)); }
                else {
                    const float st = glm::distance(o->second, v.pos);
                    if (glm::distance(e, v.pos) > 900.0f) continue;      // (so far off they are stepped now and then)
                    if (st > 3.5f) std::printf("[through] car %d at %.1f s from %.1f %.1f to %.1f %.1f v %.1f\n", int(v.id), double(t), double(o->second.x), double(o->second.z), double(v.pos.x), double(v.pos.z), double(v.speed));
                    worst_step = std::max(worst_step, st);
                    glm::vec2 d; const glm::vec3 m = road->at(u, d);
                    const glm::vec2 f(std::sin(v.yaw), -std::cos(v.yaw)); if (glm::dot(f, d) < 0.0f) d = -d;
                    const float x = glm::dot(flat(v.pos) - flat(m), glm::vec2(-d.y, d.x));
                    if (glm::distance(v.pos, road->at(road->stop(1), d)) > 40.0f && glm::distance(v.pos, road->at(road->stop(-1), d)) > 40.0f) worst_off = std::max(worst_off, std::abs(x - 1.9f));
                    v_sum += double(v.speed); ++v_n;
                }
                if (glm::distance(e, v.pos) < 60.0f) ++near_;
            }
            for (const auto& [id, p] : was) if (now.count(id) && glm::length(flat(p)) >= kRing + 9.0f && glm::length(flat(now[id])) < kRing + 9.0f) ++joined;
            for (size_t i = 0; i < on.size(); ++i) for (size_t k = i + 1; k < on.size(); ++k) if (glm::distance(on[i]->pos, on[k]->pos) < 3.0f) ++touched;
            was = std::move(now);
        }
    }
};
}  // namespace

TEST_CASE("Cars drive the road between two places", "[npc][through]") {
    SECTION("past somebody who stands beside it") {
        Trip t;
        t.run(420.0f, [&](float) { float u = 0.0f, o = 0.0f; t.road->find({ 3400, 0, 0 }, u, o); glm::vec2 d; const glm::vec3 m = t.road->at(u, d); return m + glm::vec3(-d.y * 12.0f, 1.7f, d.x * 12.0f); });      // (`at` first: it fills in d)
        INFO("came " << t.came << " joined " << t.joined << " most " << t.most << " by him " << t.near_ << " nearest new " << t.nearest_new << " off lane " << t.worst_off << " v " << t.v_sum / std::max(t.v_n, 1));
        CHECK(t.came >= 8);
        CHECK(t.near_ > 60);                       // (they do come by)
        CHECK(t.nearest_new > 349.0f);             // (none appears before his eyes)
        CHECK(t.most <= 6);
        CHECK(t.worst_off < 0.9f);
        CHECK(t.worst_step < 3.5f);
        CHECK(t.touched == 0);
        CHECK(t.v_sum / std::max(t.v_n, 1) > 11.0);
    }
    SECTION("and past somebody who drives it, into the city and out of it") {
        Trip t;
        const float L = t.road->length(); const bool up = t.road->last == ThroughRoad::Turns;
        t.run(400.0f, [&](float s) { glm::vec2 d; const float u = std::min(20.0f * s, L - 300.0f); return t.road->at(up ? L - 200.0f - u : u + 200.0f, d) + glm::vec3(0.0f, 1.2f, 0.0f); });
        INFO("came " << t.came << " joined " << t.joined << " most " << t.most << " nearest new " << t.nearest_new << " off lane " << t.worst_off << " v " << t.v_sum / std::max(t.v_n, 1));
        CHECK(t.came >= 8);
        CHECK(t.joined >= 1);                      // (one that reached the ring road is in its traffic)
        CHECK(t.nearest_new > 349.0f);
        CHECK(t.touched == 0);
        CHECK(t.worst_off < 0.9f);
    }
    SECTION("nobody near the road: nobody on it, and the ring's traffic is what it was") {
        Trip a; World b; VehicleSpace s2;
        a.run(30.0f, [](float) { return glm::vec3(-800.0f, 0.0f, 0.0f); });
        CHECK(a.most == 0);
        b.configure_town({}, {}, kMaxAgents); b.set_hikers(false); b.set_space(&s2);
        b.set_ground([](float x, float) { return 0.01f * x; }, [](float, float) { return true; });
        b.set_road(ring()); b.populate(91u, 8);
        for (float t = 0.0f; t < 30.0f; t += kStep) { b.set_eyes({ { -800.0f, 0.0f, 0.0f } }); b.update(kStep); }
        for (size_t i = 0; i < b.state().size(); ++i) CHECK(glm::distance(a.w.state()[i].pos, b.state()[i].pos) < 1e-4f);
    }
}
