// The quarry's lorries at a hole in the road (npc/quarry.cpp): round it where there is a way, turned away where there is none.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

#include "npc/park_director.h"
#include "npc/quarry.h"
#include "npc/vehicle_space.h"

using namespace vibe;

namespace {
// A yard west of a straight road that runs north-south at x = 100; the drop 1000 m down it.
void hole_site(npc::Quarry& q, npc::VehicleSpace& space, bool bend = false) {
    npc::QuarrySite s;
    s.in = { glm::vec3(101.9f, 0.0f, 40.0f), glm::vec3(60.0f, 0.0f, 40.0f), glm::vec3(20.0f, 0.0f, 40.0f) };
    s.out = { glm::vec3(20.0f, 0.0f, 40.0f), glm::vec3(20.0f, 0.0f, 20.0f) };
    s.exit = { glm::vec3(20.0f, 0.0f, 20.0f), glm::vec3(60.0f, 0.0f, 20.0f), glm::vec3(98.1f, 0.0f, 30.0f) };
    s.yard = glm::vec4(0.0f, 0.0f, 60.0f, 60.0f);
    s.drops = { glm::vec3(100.0f, 0.0f, 1000.0f) };
    REQUIRE(q.set_site(s));
    std::vector<npc::RoadGraph::LineIn> lines(1);
    for (float z = -100.f; z <= 1200.f; z += 25.f) {
        const float dx = bend ? std::clamp(.5f * std::min(z - 550.f, 850.f - z), 0.f, 30.f) : 0.f;
        lines[0].pts.push_back({100.f + dx, 0.f, z});
    }
    lines[0].lane = 1.9f; lines[0].half_w = 5.5f;
    q.set_roads(lines);
    q.set_space(&space);
    q.populate(7, 1);
}
// (slide: the most it moved ACROSS the way it faces, m/s - 2026-12-04, "dump trucks are sliding sideways")
struct Seen { float nearest = 1e9f; bool beyond = false, home_again = false; float slide = 0.0f, slide_x = 0.0f, slide_z = 0.0f; };
Seen run(npc::Quarry& q, npc::VehicleSpace& space, glm::vec3 hole, float seconds, bool stop_at_turn) {
    Seen r;
    std::vector<npc::Quarry::Unit> u;
    bool turned = false, have = false;
    glm::vec3 last(0.0f); float last_yaw = 0.0f;
    for (float t = 0.0f; t < seconds; t += 0.1f) {
        q.update(0.1f);
        space.director().tick(0.1f, space);      // (the world's part: who may turn at a junction)
        q.units(u);
        if (u.empty()) break;
        const glm::vec3 p = u[0].pos;
        if (std::abs(p.y) > 1000.0f) { have = false; continue; }      // (out of the fleet a moment)
        if (have && glm::distance(p, last) < 3.0f) {
            // its REAR AXLE (1.8 m behind its middle: the wheels that do not steer) across the way it faces (the mean
            // of the step's two headings), while it drives forward on the road
            const float ym = last_yaw + 0.5f * std::remainder(u[0].yaw - last_yaw, 6.2831853f);
            const glm::vec2 ra(p.x - std::sin(u[0].yaw) * 1.8f, p.z + std::cos(u[0].yaw) * 1.8f), rb(last.x - std::sin(last_yaw) * 1.8f, last.z + std::cos(last_yaw) * 1.8f);
            const float across = std::abs((ra.x - rb.x) * std::cos(ym) + (ra.y - rb.y) * std::sin(ym)) / 0.1f;
            if (u[0].speed > 0.0f && across > r.slide) { r.slide = across; r.slide_x = p.x; r.slide_z = p.z; }
        }
        have = true; last = p; last_yaw = u[0].yaw;
        r.nearest = std::min(r.nearest, std::max(std::abs(p.x - hole.x), std::abs(p.z - hole.z)));
        if (p.z > hole.z + 60.0f) r.beyond = true;
        if (q.turned_away() > 0) turned = true;
        if (turned && p.x < 60.0f) { r.home_again = true; if (stop_at_turn) break; }
    }
    return r;
}
}  // namespace

TEST_CASE("live world restores a tipper mid-route including its load", "[live][quarry]") {
    npc::Quarry a,b;
    npc::VehicleSpace spaceA,spaceB;
    hole_site(a,spaceA);
    hole_site(b,spaceB);
    for (int i=0;i<220;++i) a.update(.1f);
    const auto saved=a.moving();
    REQUIRE(b.restore_moving(saved));
    CHECK(b.moving()==saved);
    for (int i=0;i<40;++i) b.update(.1f);
    CHECK(b.moving()!=saved);
}

TEST_CASE("A blocked tipper clears the road after five minutes even with a player watching", "[quarry][tow]") {
    npc::VehicleSpace space;
    npc::Quarry q;
    hole_site(q,space);
    space.set_eyes({{100,0,500}},{{0,0}});
    space.put(npc::vs_box(npc::vs_key(npc::VSys::Player,7),{100,0,500},0,5,20,0,npc::kVsPhysical));
    std::vector<npc::Quarry::Unit> units;
    int stopped=0;
    bool cleared=false, returned=false;
    for (int tick=0;tick<5500;++tick) {
        q.update(0.1f);
        q.units(units);
        if (units.empty() || units.front().pos.y < -1000) {
            REQUIRE(stopped>=2950);
            cleared=true;
            continue;
        }
        const auto& u=units.front();
        if (cleared && u.pos.z<70) { returned=true; break; }
        if (u.pos.z>400 && u.pos.z<500 && std::abs(u.speed)<0.2f) ++stopped;
    }
    CAPTURE(stopped);
    CHECK(stopped<=3020);
    CHECK(cleared);
    CHECK(returned);
}

TEST_CASE("A loaded tipper steers around a disabled car on a clear road", "[quarry][drivingai]") {
    npc::VehicleSpace space;
    npc::Quarry q;
    hole_site(q,space);
    const glm::vec3 wreck(98.1f,0.f,500.f);
    space.set_eyes({wreck},{glm::vec2(0)});
    space.put(npc::vs_box(npc::vs_key(npc::VSys::Commute,2),wreck,0.f,2.4f,1.f,0.f,npc::kVsParked));
    const auto r=run(q, space, wreck,220.f,false);
    INFO(q.describe());
    INFO("Max sideways rear axle speed at (" << r.slide_x << ", " << r.slide_z << ")");
    CHECK(r.beyond);
    CHECK(r.nearest>2.1f);
    CHECK(r.slide<.3f);
    CHECK(q.loads_out()>=1);
}

TEST_CASE("A tipper accounts for a driver coming around the next bend", "[quarry][drivingai]") {
    npc::VehicleSpace space;
    npc::Quarry q;
    hole_site(q,space,true);
    const glm::vec3 wreck(98.1f,0.f,500.f);
    space.set_eyes({wreck},{glm::vec2(0)});
    space.put(npc::vs_box(npc::vs_key(npc::VSys::Commute,2),wreck,0.f,2.4f,1.f,0.f,npc::kVsParked));
    space.put(npc::vs_box(npc::vs_key(npc::VSys::Traffic,4),{94.5f,0.f,500.f},0.f,2.4f,1.f));
    // Its current heading misses the wreck by 34 m. Following the bend
    // puts it in the lane the truck would need to borrow.
    const auto car=npc::vs_key(npc::VSys::Traffic,3);
    space.put(npc::vs_box(car,{131.9f,0.f,675.f},0.f,2.4f,1.f,14.f));
    const auto wait=run(q, space, wreck,150.f,false);
    INFO(q.describe());
    CHECK_FALSE(wait.beyond);
    CHECK(wait.nearest>15.f);
    CHECK(wait.nearest<25.f);
    space.drop(car);
    const auto go=run(q, space, wreck,100.f,false);
    INFO(q.describe());
    CHECK(go.beyond);
}

TEST_CASE("A tipper keeps its lane behind a queue or when the way past a wreck is blocked", "[quarry][drivingai]") {
    npc::VehicleSpace space;
    npc::Quarry q;
    hole_site(q,space);
    const glm::vec3 at(98.1f,0.f,500.f);
    space.set_eyes({at},{glm::vec2(0)});
    const auto car=npc::vs_key(npc::VSys::Commute,2);
    bool blocked=false;
    SECTION("A driver waiting in a queue is not an abandoned vehicle") {}
    SECTION("Leave space for recovery when both sides are blocked") {
        blocked=true;
        space.put(npc::vs_box(npc::vs_key(npc::VSys::Traffic,3),{101.9f,0.f,500.f},0.f,2.4f,1.f));
        space.put(npc::vs_box(npc::vs_key(npc::VSys::Traffic,4),{94.5f,0.f,500.f},0.f,2.4f,1.f));
    }
    SECTION("Allow for closing traffic during the slow swing into the other lane") {
        blocked=true;
        space.put(npc::vs_box(npc::vs_key(npc::VSys::Traffic,3),{101.9f,0.f,680.f},0.f,2.4f,1.f,14.f));
        space.put(npc::vs_box(npc::vs_key(npc::VSys::Traffic,4),{94.5f,0.f,500.f},0.f,2.4f,1.f));
    }
    space.put(npc::vs_box(car,at,0.f,2.4f,1.f,0.f,blocked?npc::kVsParked:0));
    const auto r=run(q, space, at,150.f,false);
    INFO(q.describe());
    CHECK_FALSE(r.beyond);
    CHECK(r.nearest>(blocked?15.f:5.6f));
    CHECK(r.nearest<25.f);
    space.drop(car);
    CHECK(run(q, space, at,100.f,false).beyond);
}

TEST_CASE("a lorry goes round a hole in the road and delivers its load", "[quarry][hole]") {
    npc::VehicleSpace space;
    npc::Quarry q;
    hole_site(q, space);
    const glm::vec3 hole(100.0f, 0.0f, 500.0f);
    space.put(npc::vs_box(npc::vs_key(npc::VSys::Hazard, 1u), hole, 0.0f, 3.0f, 3.0f, 0.0f, npc::kVsParked));
    const Seen r = run(q, space, hole, 600.0f, false);
    INFO(q.describe());
    INFO("nearest the hole's middle " << r.nearest << " m, loads out " << q.loads_out() << ", turned away " << q.turned_away());
    INFO("the most it moved across the way it faces: " << r.slide << " m/s at (" << r.slide_x << ", " << r.slide_z << ")");
    REQUIRE(r.nearest > 3.0f + 0.9f);        // never in it (its own half width is a metre)
    REQUIRE(r.beyond);                       // past it
    REQUIRE(q.loads_out() >= 1);             // and tipped at its drop
    REQUIRE(q.turned_away() == 0);
    REQUIRE(r.slide < 0.30f);                // it steered round: no speed across its own length (it was 1.2 m/s)
}

TEST_CASE("a lorry at a hole with no way round turns round in the road and drives back - it does not stand there for good", "[quarry][hole][turn]") {
    npc::VehicleSpace space;
    npc::Quarry q;
    hole_site(q, space);
    const glm::vec3 hole(100.0f, 0.0f, 500.0f);
    space.put(npc::vs_box(npc::vs_key(npc::VSys::Hazard, 1u), hole, 0.0f, 9.0f, 9.0f, 0.0f, npc::kVsParked));        // (the whole road)
    // (walls along both sides, 10.5 m from the middle: nothing gets by over the verge)
    uint32_t wk = 100u;
    for (float z = 440.0f; z <= 540.0f; z += 6.0f) for (float side : { -10.5f, 10.5f })
        space.put(npc::vs_box(npc::vs_key(npc::VSys::Hazard, wk++), glm::vec3(100.0f + side, 0.0f, z), 0.0f, 3.0f, 0.5f, 0.0f, npc::kVsParked));
    const Seen r = run(q, space, hole, 900.0f, true);
    INFO(q.describe());
    INFO("nearest the hole's middle " << r.nearest << " m, turned away " << q.turned_away());
    REQUIRE(r.nearest > 9.0f + 0.9f);
    REQUIRE_FALSE(r.beyond);
    REQUIRE(q.turned_away() >= 1);
    REQUIRE(r.home_again);                   // back in the yard after its turn
    REQUIRE(q.loads_out() == 0);
}

TEST_CASE("a lorry at a hole on a one-lane road backs out to the two-lane road, turns there and drives back", "[quarry][hole][turn][plan]") {
    npc::VehicleSpace space;
    npc::Quarry q;
    {
        npc::QuarrySite s;
        s.in = { glm::vec3(101.9f, 0.0f, 40.0f), glm::vec3(60.0f, 0.0f, 40.0f), glm::vec3(20.0f, 0.0f, 40.0f) };
        s.out = { glm::vec3(20.0f, 0.0f, 40.0f), glm::vec3(20.0f, 0.0f, 20.0f) };
        s.exit = { glm::vec3(20.0f, 0.0f, 20.0f), glm::vec3(60.0f, 0.0f, 20.0f), glm::vec3(98.1f, 0.0f, 30.0f) };
        s.yard = glm::vec4(0.0f, 0.0f, 60.0f, 60.0f);
        s.drops = { glm::vec3(100.0f, 0.0f, 1000.0f) };
        // (one lane from z = 380 on, to beyond the hole)
        s.narrow.emplace_back();
        for (float z = 380.0f; z <= 700.0f; z += 4.0f) s.narrow.back().push_back(glm::vec3(100.0f, 0.0f, z));
        REQUIRE(q.set_site(s));
        std::vector<npc::RoadGraph::LineIn> lines(1);
        for (float z = -100.0f; z <= 1200.0f; z += 25.0f) lines[0].pts.push_back(glm::vec3(100.0f, 0.0f, z));
        lines[0].lane = 1.9f; lines[0].half_w = 5.5f;
        q.set_roads(lines);
        q.set_space(&space);
        q.populate(7, 1);
    }
    const glm::vec3 hole(100.0f, 0.0f, 500.0f);
    space.put(npc::vs_box(npc::vs_key(npc::VSys::Hazard, 1u), hole, 0.0f, 9.0f, 9.0f, 0.0f, npc::kVsParked));
    // (it must really BACK: never facing north while still on the one-lane stretch)
    std::vector<npc::Quarry::Unit> u;
    bool turned_on_narrow = false, home = false; float nearest = 1e9f, far_back = 1e9f;
    for (float t = 0.0f; t < 1200.0f && !home; t += 0.1f) {
        q.update(0.1f);
        space.director().tick(0.1f, space);      // (the world's part: who may turn at a junction)
        q.units(u);
        if (u.empty()) break;
        const glm::vec3 p = u[0].pos;
        if (std::abs(p.y) > 1000.0f) continue;
        nearest = std::min(nearest, std::max(std::abs(p.x - hole.x), std::abs(p.z - hole.z)));
        if (q.turned_away() > 0) {
            far_back = std::min(far_back, p.z);
            if (p.z > 392.0f && std::cos(u[0].yaw) > 0.3f) turned_on_narrow = true;      // (forward (sin, -cos): cos > 0 faces -z, north)
            if (p.x < 60.0f) home = true;
        }
    }
    INFO(q.describe());
    INFO("nearest the hole's middle " << nearest << " m, turned away " << q.turned_away());
    REQUIRE(nearest > 9.0f + 0.9f);
    REQUIRE(q.turned_away() >= 1);
    REQUIRE_FALSE(turned_on_narrow);
    REQUIRE(home);
}

TEST_CASE("a lorry whose road the others found closed stops in good time and turns - it does not drive up to the place", "[quarry][hole][closed]") {
    npc::VehicleSpace space;
    npc::Quarry q;
    hole_site(q, space);
    const glm::vec3 hole(100.0f, 0.0f, 500.0f);
    space.put(npc::vs_box(npc::vs_key(npc::VSys::Hazard, 1u), hole, 0.0f, 9.0f, 9.0f, 0.0f, npc::kVsParked));
    space.close_lane(glm::vec2(hole.x, hole.z), glm::vec2(0.0f, 1.0f), 1);      // (the lane that runs to the drop: closed, said the commuters)
    const Seen r = run(q, space, hole, 900.0f, true);
    INFO(q.describe());
    INFO("nearest the hole's middle " << r.nearest << " m, turned away " << q.turned_away());
    REQUIRE(r.nearest > 40.0f);              // nowhere near it
    REQUIRE(q.turned_away() >= 1);
    REQUIRE(r.home_again);
    // open again: the next one drives through to where the hole was (the hole is gone too)
    space.open_lane(glm::vec2(hole.x, hole.z), glm::vec2(0.0f, 1.0f), 1);
    space.drop(npc::vs_key(npc::VSys::Hazard, 1u));
    const Seen r2 = run(q, space, hole, 900.0f, false);
    INFO("after it was opened: nearest " << r2.nearest << " m");
    REQUIRE(r2.beyond);
}

// (2026-12-29: a tipper that had made way for a siren steered back into its lane beside a queue, its nose into the car next to it; neither could go on.)
TEST_CASE("A tipper on the shoulder comes back into its lane when nobody is beside it", "[quarry][drivingai]") {
    npc::VehicleSpace space;
    npc::Quarry q;
    hole_site(q, space);
    space.set_eyes({ { 98.1f, 0.f, 400.f } }, { glm::vec2(0) });
    const auto siren = npc::vs_key(npc::VSys::Medic, 1), car = npc::vs_key(npc::VSys::Commute, 2);
    std::vector<npc::Quarry::Unit> u;
    auto step = [&] { q.update(0.1f); space.director().tick(0.1f, space); q.units(u); REQUIRE_FALSE(u.empty()); return u[0].pos; };
    glm::vec3 p(0.f);
    for (int i = 0; i < 3000 && !(p.x > 90.f && p.z > 300.f); ++i) p = step();
    REQUIRE(p.z > 300.f);
    for (int i = 0; i < 200 && p.x > 97.1f; ++i) { space.put(npc::vs_box(siren, { 100.2f, 0.f, p.z - 25.f }, 3.1416f, 2.6f, 1.f, 8.f, npc::kVsSiren)); p = step(); }
    CHECK(p.x < 97.2f);                                     // over on the shoulder
    space.drop(siren);
    // a car beside it that sets off with it, and stops after a while
    float z = p.z;
    for (int i = 0; i < 600 && p.z < z + 30.f; ++i) {
        const float to = i < 80 ? p.z : z;
        if (const npc::VBox c = npc::vs_box(car, { 99.3f, 0.f, to }, 3.1416f, 2.33f, 0.94f); space.may_move(c)) { space.put(c); z = to; }
        p = step();
    }
    INFO(q.describe()); INFO("the tipper at (" << p.x << ", " << p.z << "), the car at " << z);
    CHECK(p.z > z + 20.f);                                  // it drove on
    for (int i = 0; i < 80; ++i) p = step();
    CHECK(std::abs(p.x - 98.1f) < 0.3f);                    // and is back in its lane
}
