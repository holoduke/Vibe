// THE PEOPLE OF A PLACE FROM OUTSIDE (npc/npc_village.cpp): people who live behind doors, and a world carried to other
// coordinates while it goes on.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "npc/npc.h"

#include <chrono>
#include <cmath>
#include <string>
#include <vector>

using namespace vibe;
using namespace vibe::npc;

namespace {
// A square of 40 m with a door in the middle of each side, benches, a corner to talk and a miller at work.
const char* kSite = R"(
node n0 -20 0 -20
node n1 20 0 -20
node n2 20 0 20
node n3 -20 0 20
node d0 0 0 -24
node d1 24 0 0
node d2 0 0 24
node d3 -24 0 0
node mid 0 0 0
node be 6.7 0 1.2
node bw -6 0 1.2
link mid be
link mid bw
link n0 d0
link d0 n1
link n1 d1
link d1 n2
link n2 d2
link d2 n3
link n3 d3
link d3 n0
link mid d0
link mid d1
link mid d2
link mid d3
spot porch0 0 0 -27 3.1416
spot porch1 27 0 0 -1.5708
spot porch2 0 0 27 0
spot porch3 -27 0 0 1.5708
seat bench 6 0.45 2 0
seat bench 7.5 0.45 2 0
seat bench -6 0.45 2 0
spot group -3 0 -6 0
spot group -2 0 -6 0
spot group -2.5 0 -5 0
spot terrace 12 0 12 0 20 1 20
spot terrace -12 0 12 0 -20 1 20
spot tech 15 0 -10 0 15 1 -12
villagers 8
)";
Road ring(float r) {
    Road o; o.length = 2.0f * 3.14159265f * r;
    o.at = [r](float s, glm::vec3& p, glm::vec2& d) { const float a = s / r; p = glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r); d = glm::vec2(-std::sin(a), std::cos(a)); return true; };
    return o;
}
void begin(World& w, bool cars) {
    w.configure_town({}, {}, kMaxAgents);
    w.set_hikers(false);
    w.set_ground([](float, float) { return 0.0f; }, [](float, float) { return true; });
    if (cars) w.set_road(ring(180.0f));
    REQUIRE(w.add_site_text(kSite, glm::vec3(0.0f)));
    w.populate(77u, cars ? 6 : 0);
}
int seen(const World& w) { int n = 0; for (const View& v : w.state()) n += v.kind == Kind::Person && !v.hidden; return n; }
}  // namespace

TEST_CASE("A place's villagers live behind its doors and come out by day", "[npc][village]") {
    World w; begin(w, false);
    CHECK(w.agent_count() < 40);                                // (its own people, nobody of home's)
    int people = 0; for (const View& v : w.state()) people += v.kind == Kind::Person;
    CHECK(people >= 8);
    CHECK(seen(w) == 0);                                        // (nobody near: asleep)
    int most[2] = { 0, 0 };
    for (const float hour : { 11.0f, 2.0f }) {
        World v; begin(v, false);
        for (int i = 0; i < 1800; ++i) {
            v.set_time_of_day(hour + float(i) * 0.1f / 3600.0f); v.set_eyes({ glm::vec3(0, 1.7f, 45) }); v.update(0.1f);
            if (i > 20) most[hour < 6.0f] = std::max(most[hour < 6.0f], seen(v));
        }
        REQUIRE(v.sane());
        for (const View& q : v.state()) if (q.kind == Kind::Person && !q.hidden) CHECK(glm::length(glm::vec2(q.pos.x, q.pos.z)) < 45.0f);
    }
    CHECK(most[0] >= 4);
    CHECK(most[1] < most[0]);                                   // (at night most of them are in bed)
}

TEST_CASE("A place with nightlife has people about at night, and they are out already when somebody comes", "[npc][village]") {
    // who is seen at an hour, just after the player came near and after a while; with and without `nightlife`
    const auto count = [](const char* more, float hour, int steps, int& on_steps) {
        World w; w.configure_town({}, {}, kMaxAgents); w.set_hikers(false);
        w.set_ground([](float, float) { return 0.0f; }, [](float, float) { return true; });
        REQUIRE(w.add_site_text(std::string(kSite) + "villagers 24\n" + more, glm::vec3(0.0f)));
        w.populate(77u, 0);
        for (int i = 0; i < steps; ++i) { w.set_time_of_day(hour); w.set_eyes({ glm::vec3(0, 1.7f, 45) }); w.update(0.1f); }
        REQUIRE(w.sane());
        on_steps = 0;
        for (const View& v : w.state()) if (v.kind == Kind::Person && !v.hidden)
            for (const glm::vec3 d : { glm::vec3(0, 0, -27), glm::vec3(27, 0, 0), glm::vec3(0, 0, 27), glm::vec3(-27, 0, 0) }) on_steps += glm::distance(v.pos, d) < 1.5f;
        return seen(w);
    };
    int at_door = 0, dummy = 0;
    const int day = count("", 13.0f, 3, at_door);
    CHECK(day >= 10);
    CHECK(at_door * 2 < day);                                   // (not all of them on their doorsteps)
    const int still = count("", 23.5f, 900, dummy), lively = count("nightlife 0.6\n", 23.5f, 900, dummy);
    INFO("at half past eleven at night: " << still << " about, with nightlife " << lively);
    CHECK(lively >= still + 5);
    CHECK(count("nightlife 0.6\n", 9.0f, 900, dummy) < count("", 9.0f, 900, dummy));      // (and by day those sleep)
}

TEST_CASE("A world goes on where it was when its ground gets other coordinates", "[npc][village]") {
    World w; begin(w, true);
    const glm::vec3 eye(0, 1.7f, 45);
    glm::vec3 off(0.0f);
    const auto run = [&](int steps) { for (int i = 0; i < steps; ++i) { w.set_time_of_day(11.0f); w.set_eyes({ eye + off }); w.update(0.1f); } };
    run(400);
    for (const glm::vec3 d : { glm::vec3(-81920.0f, 0.0f, 40960.0f), glm::vec3(163840.0f, 0.0f, -8192.0f) }) {
        const std::vector<View> before = w.state();
        std::vector<View> shown; w.views(shown);
        REQUIRE(w.shift(d)); off += d;
        const std::vector<View>& after = w.state();
        REQUIRE(after.size() == before.size());
        for (size_t i = 0; i < after.size(); ++i) { CHECK(glm::distance(after[i].pos, before[i].pos + d) < 0.02f); CHECK(after[i].hidden == before[i].hidden); }
        std::vector<View> moved; w.views(moved);
        REQUIRE(moved.size() == shown.size());
        for (size_t i = 0; i < moved.size(); ++i) CHECK(glm::distance(moved[i].pos, shown[i].pos + d) < 0.05f);
        // ... and in the next seconds nobody jumps, everybody stays about the place, and the cars stay on their road
        std::vector<View> last = w.state();
        float jump = 0.0f, far_ = 0.0f, off_road = 0.0f; int driving = 0;
        for (int i = 0; i < 300; ++i) {
            run(1);
            for (size_t k = 0; k < w.state().size(); ++k) {
                const View& a = last[k]; const View& b = w.state()[k];
                if (a.hidden || b.hidden) continue;
                const float step = glm::distance(a.pos, b.pos), r = glm::length(glm::vec2(b.pos.x - off.x, b.pos.z - off.z));
                if (b.kind == Kind::Person) { if (step > 1.2f) UNSCOPED_INFO("person " << k << " " << step << " m at step " << i << ": pose " << int(a.pose) << " -> " << int(b.pose) << ", act " << int(a.act) << " -> " << int(b.act) << ", speed " << a.speed << " -> " << b.speed << ", " << a.pos.x - off.x << " " << a.pos.z - off.z << " -> " << b.pos.x - off.x << " " << b.pos.z - off.z); jump = std::max(jump, step); far_ = std::max(far_, r); }
                else { off_road = std::max(off_road, std::abs(r - 180.0f)); driving += b.speed > 3.0f; }
            }
            last = w.state();
        }
        CHECK(jump < 1.2f); CHECK(far_ < 200.0f); CHECK(off_road < 9.0f); CHECK(driving > 300);
        REQUIRE(w.sane());
    }
}

TEST_CASE("A place's world is made and stepped in next to no time", "[npc][village]") {
    using clock = std::chrono::steady_clock;
    const auto t0 = clock::now();
    World w; begin(w, true);
    const double made = std::chrono::duration<double, std::milli>(clock::now() - t0).count();
    double worst = 0.0, sum = 0.0;
    for (int i = 0; i < 600; ++i) {
        w.set_time_of_day(11.0f); w.set_eyes({ glm::vec3(0, 1.7f, 45) });
        const auto t = clock::now(); w.update(0.1f);
        const double ms = std::chrono::duration<double, std::milli>(clock::now() - t).count();
        sum += ms; if (i) worst = std::max(worst, ms);
    }
    INFO("made in " << made << " ms, a step " << sum / 600.0 << " ms, the slowest " << worst);
    CHECK(made < 400.0);
    CHECK(sum / 600.0 < 1.0);
}

TEST_CASE("A site read turned is the same site, turned", "[npc][village]") {
    World a, b;
    for (World* w : { &a, &b }) { w->configure_town({}, {}, kMaxAgents); w->set_hikers(false); }
    const glm::vec3 at(5000.0f, 60.0f, -3000.0f);
    const float turn = 0.7f;
    REQUIRE(a.add_site_text(kSite, glm::vec3(0.0f))); REQUIRE(b.add_site_text(kSite, at, turn));
    a.populate(5u, 0); b.populate(5u, 0);
    a.set_time_of_day(11.0f); b.set_time_of_day(11.0f);
    a.set_eyes({ glm::vec3(0, 1.7f, 45) }); b.set_eyes({ at + glm::vec3(-std::sin(turn) * 45.0f, 1.7f, std::cos(turn) * 45.0f) });
    a.update(0.1f); b.update(0.1f);
    REQUIRE(a.state().size() == b.state().size());
    int there = 0;
    for (size_t i = 0; i < a.state().size(); ++i) {
        const View &p = a.state()[i], &q = b.state()[i];
        if (p.hidden || q.hidden) continue;
        ++there;
        const glm::vec3 want = at + glm::vec3(std::cos(turn) * p.pos.x - std::sin(turn) * p.pos.z, p.pos.y, std::sin(turn) * p.pos.x + std::cos(turn) * p.pos.z);
        CHECK(glm::distance(want, q.pos) < 0.35f);
    }
    CHECK(there >= 3);
}

TEST_CASE("Cars keep to a small place's own road: its limit, one way, nobody turns round", "[npc][village]") {
    World w;
    w.configure_town({}, {}, kMaxAgents); w.set_hikers(false);
    Road r = ring(120.0f); r.limit = 8.0f; r.one_way = true;
    w.set_road(r);
    REQUIRE(w.add_site_text(kSite, glm::vec3(0.0f)));
    w.populate(3u, 5);
    float fastest = 0.0f; double way = 0.0; std::vector<View> last = w.state();
    for (int i = 0; i < 2400; ++i) {
        w.set_time_of_day(11.0f); w.set_eyes({ glm::vec3(110, 1.7f, 0) }); w.update(0.1f);
        for (size_t k = 0; k < w.state().size(); ++k) {
            const View &a = last[k], &b = w.state()[k];
            if (b.kind != Kind::Car || a.hidden || b.hidden) continue;
            fastest = std::max(fastest, b.speed);
            const float cross = a.pos.x * b.pos.z - a.pos.z * b.pos.x;      // (> 0: along the course)
            CHECK(cross > -2.0f);
            way += double(glm::distance(a.pos, b.pos));
        }
        last = w.state();
    }
    CHECK(fastest < 9.0f);
    CHECK(way > 5 * 240.0 * 4.0);                               // (they get on)
    REQUIRE(w.sane());
}

TEST_CASE("A city's cars drive on several streets, each on its own", "[npc][village]") {
    // two rings beside each other, 700 m apart, and a third of another length: one course with nothing between them (Road::loops)
    const auto circle = [](glm::vec3 c, float R, int n) { std::vector<glm::vec3> p; for (int i = 0; i <= n; ++i) { const float a = 6.2831853f * float(i % n) / float(n); p.push_back(c + glm::vec3(R * std::cos(a), 0.0f, R * std::sin(a))); } return p; };
    const glm::vec3 mid[3] = { { 0, 0, 0 }, { 700, 20, 0 }, { 0, 0, -800 } }; const float R[3] = { 120.0f, 90.0f, 200.0f };
    const Road r = roads_along({ circle(mid[0], R[0], 180), circle(mid[1], R[1], 140), circle(mid[2], R[2], 300) }, 11.0f, false);
    REQUIRE(r.loops.size() == 3);
    // over an end it goes on at the same circuit's beginning, back over a beginning at its end; between two circuits there is no way
    for (const Road::Loop& l : r.loops) {
        CHECK(std::abs(r.wrap(l.from + l.length + 5.0f) - (l.from + 5.0f)) < 0.01f); CHECK(std::abs(r.wrap(l.from - 5.0f) - (l.from + l.length - 5.0f)) < 0.01f);
        CHECK(std::abs(r.between(l.from + 3.0f, l.from + l.length - 4.0f) - 7.0f) < 0.01f);
    }
    CHECK(r.between(r.loops[0].from + 1.0f, r.loops[1].from + 1.0f) > 1.0e5f);
    int looked = 0; for (float s = 0.0f; s < r.length; s = r.step(s, 10.0f)) { ++looked; glm::vec3 p; glm::vec2 d; REQUIRE(r.at(s, p, d)); }
    CHECK(looked < 290); CHECK(looked > 250);                       // (2,576 m of road: the nothing between them is not looked along)

    World w; w.configure_town({}, {}, kMaxAgents); w.set_hikers(false);
    w.set_road(r);
    REQUIRE(w.add_site_text(kSite, glm::vec3(0.0f)));
    w.populate(5u, 18);
    const auto on = [&](glm::vec3 p) { for (int k = 0; k < 3; ++k) if (std::abs(glm::length(glm::vec2(p.x - mid[k].x, p.z - mid[k].z)) - R[k]) < 8.0f) return k; return -1; };
    int cars[3] = {}, off = 0; std::vector<int> home; std::vector<double> way(w.state().size(), 0.0); std::vector<View> last = w.state();
    for (const View& v : w.state()) { home.push_back(v.kind == Kind::Car && !v.hidden ? on(v.pos) : -2); if (home.back() >= 0) ++cars[home.back()]; }
    CHECK(cars[0] >= 3); CHECK(cars[1] >= 2); CHECK(cars[2] >= 6);
    for (int i = 0; i < 1800; ++i) {
        w.set_time_of_day(11.0f); w.set_eyes({ glm::vec3(300, 1.7f, 0), glm::vec3(0, 1.7f, -500) }); w.update(0.1f);
        for (size_t k = 0; k < w.state().size(); ++k) if (home[k] >= 0 && !w.state()[k].hidden) {
            if (on(w.state()[k].pos) != home[k]) ++off;
            way[k] += double(glm::distance(last[k].pos, w.state()[k].pos));
        }
        last = w.state();
    }
    CHECK(off == 0);
    for (size_t k = 0; k < way.size(); ++k) if (home[k] >= 0) { CAPTURE(k, home[k]); CHECK(way[k] > 180.0 * 3.0); }
    REQUIRE(w.sane());
}
