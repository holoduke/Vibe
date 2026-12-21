// One space for every vehicle (src/npc/vehicle_space.h): outlines, the guard, the look ahead, sirens.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <vector>

#include "npc/vehicle_space.h"
#include "npc/foot_traffic.h"
#include "npc/walk_path.h"

using namespace vibe;
using npc::VBox;
using npc::VehicleSpace;
using npc::VSys;

namespace {
// A car on the road along +x (yaw pi/2: forward (1, 0)), `lat` metres right of the line z = 0 (right of +x is +z).
VBox car(VSys s, uint32_t i, float x, float lat = 0.0f, float speed = 0.0f, uint8_t flags = 0) {
    return npc::vs_box(npc::vs_key(s, i), glm::vec3(x, 0.0f, lat), 1.5707963f, 2.35f, 1.02f, speed, flags);
}
// A straight way along +x from x0.
auto along_x(float x0, float lat) {
    return [x0, lat](float d, glm::vec2& c, float& yaw) { c = glm::vec2(x0 + d, lat); yaw = 1.5707963f; return true; };
}
}  // namespace

TEST_CASE("A fleeing pedestrian clears a bonnet or flank before resuming the escape line", "[vehicle_space][crowd]") {
    using namespace npc::foot_traffic;
    for (float yaw:{0.f,.67f,1.57f,-1.23f}) for (float offset:{-.51f,0.f,.62f}) {
        const auto body=npc::vs_box(npc::vs_key(VSys::Player,1),{0,0,0},yaw,2.4f,1.05f);
        std::vector<Outline> obs{Outline(body)};
        Choice prior;
        glm::vec2 p(offset,9), goal(0,-10);
        int stopped=0;
        float heading=0, rate=0, speed=4;
        for (int i=0;i<240 && glm::distance(goal,p)>1;++i) {
            const auto dir=steer(obs,p,goal,glm::normalize(goal-p),4,prior,[](glm::vec2){return true;});
            const float err=std::remainder(std::atan2(dir.x,-dir.y)-heading,6.2831853f);
            heading=npc::walkpath::steer_yaw(heading,rate,heading+err,.05f,3,10);
            const float pace=4.f*std::clamp(1.f-(std::abs(err)-.25f)/1.1f,.1f,1.f);
            speed+=std::clamp(pace-speed,-.4f,.25f);
            const glm::vec2 facing(std::sin(heading),-std::cos(heading));
            const float step=stride(obs,p,facing,speed*.05f,.05f);
            p+=facing*step;
            speed=step/.05f;
            if (step<.001f) ++stopped;
            const auto gap=glm::abs(obs[0].local(p))-obs[0].half;
            REQUIRE(std::max(gap.x,gap.y)>.335f);
        }
        CAPTURE(yaw,offset,p.x,p.y,stopped);
        CHECK(glm::distance(p,goal)<=1);
        CHECK(stopped<20);
    }
}

TEST_CASE("Escape corners respect the ground mask and swept traffic", "[vehicle_space][crowd]") {
    using namespace npc::foot_traffic;
    const auto body=car(VSys::Commute,2,0);
    std::vector<Outline> obs{Outline(body)};
    Choice prior;
    const auto turn=steer(obs,{0,4},{0,-7},{0,-1},4,prior,[](glm::vec2 p){return p.x<0;});
    CHECK(turn.x<0);
    CHECK(stride(obs,{0,1.9f},{0,-1},1.f,.2f)<.6f);
    CHECK(stride(obs,{0,1.3f},{0,1},1.f,.2f)==1.f);
    obs[0].velocity={0,4};
    CHECK(stride(obs,{0,2.5f},{0,-1},1.f,.2f)<.7f);
}

TEST_CASE("Passing clearance uses the sides when the bounding circles nearly touch", "[vehicle_space][drivingai]") {
    VehicleSpace space;
    space.put(car(VSys::Traffic, 2, 4.6f, 2.45f));
    const auto me = car(VSys::Traffic, 1, 0.f);
    // Each half width is 1.02 m. The lateral gap is 41 cm.
    CHECK(space.free(me, .30f));
    CHECK_FALSE(space.free(me, .45f));
}

TEST_CASE("Vehicle clearances agree with all four separating axes at every orientation", "[vehicle_space]") {
    auto reference=[](const VBox& a,const VBox& b) {
        const auto d=b.c-a.c;
        const float reach=std::sqrt(a.hl*a.hl+a.hw*a.hw)+std::sqrt(b.hl*b.hl+b.hw*b.hw);
        const float dl=glm::length(d);
        if (dl>reach) return dl-reach;
        const auto af=a.fwd(),ar=a.right(),bf=b.fwd(),br=b.right();
        float best=-1e9f;
        for (auto axis:{af,ar,bf,br}) {
            const float ra=a.hl*std::abs(glm::dot(af,axis))+a.hw*std::abs(glm::dot(ar,axis));
            const float rb=b.hl*std::abs(glm::dot(bf,axis))+b.hw*std::abs(glm::dot(br,axis));
            best=std::max(best,std::abs(glm::dot(d,axis))-ra-rb);
        }
        return best;
    };
    std::vector<std::pair<VBox,VBox>> pairs;
    for (int i=0;i<4096;++i) {
        VBox a=car(VSys::Player,1,0),b=car(VSys::Traffic,2,float(i%61-30)*.135f,float(i%43-21)*.162f);
        a.yaw=i*.075f; b.yaw=i*.177f;
        a.hl=1.f+float(i%25)*.21f;
        b.hw=.3f+float(i%18)*.1f;
        pairs.emplace_back(a,b);
    }
    float error=0;
    for (const auto& [a,b]:pairs) error=std::max(error,std::abs(reference(a,b)-npc::vs_gap(a,b)));
    REQUIRE(error<.000005f);
    auto measure=[&](auto gap) {
        using Clock=std::chrono::steady_clock;
        double best=1.e9, sum=0;
        for (int round=0;round<5;++round) {
            const auto t=Clock::now();
            for (const auto& [a,b]:pairs) sum+=gap(a,b);
            best=std::min(best,std::chrono::duration<double,std::nano>(Clock::now()-t).count()/pairs.size());
        }
        REQUIRE(std::isfinite(sum));
        return best;
    };
    const double old=measure(reference), current=measure(npc::vs_gap);
    std::printf("Vehicle clearance, best of five over 4096 pairs: reference %.1f ns, current %.1f ns\n",old,current);
}

TEST_CASE("outlines: apart, touching, in each other; heights apart never touch", "[vehicle_space]") {
    const VBox a = car(VSys::Traffic, 1, 0.0f);
    REQUIRE(npc::vs_gap(a, car(VSys::Traffic, 2, 10.0f)) > 4.0f);      // (far apart: a lower bound, the bounding circles)
    REQUIRE(std::abs(npc::vs_gap(a, car(VSys::Traffic, 2, 4.7f))) < 1e-3f);       // nose to tail, touching
    REQUIRE(npc::vs_gap(a, car(VSys::Traffic, 2, 3.0f)) < -1.0f);
    REQUIRE(npc::vs_gap(a, car(VSys::Traffic, 2, 0.0f, 3.8f)) > 1.7f);            // the other lane
    VBox up = car(VSys::Traffic, 2, 0.0f); up.y = 6.0f;                           // on a bridge above
    REQUIRE(!npc::vs_overlap(a, up));
    // turned across: a car crossing in front
    const VBox x = npc::vs_box(npc::vs_key(VSys::Commute, 0), glm::vec3(3.0f, 0.0f, 0.0f), 0.0f, 2.35f, 1.02f);
    REQUIRE(npc::vs_overlap(a, x));
    REQUIRE(!npc::vs_overlap(a, npc::vs_box(npc::vs_key(VSys::Commute, 0), glm::vec3(3.6f, 0.0f, 0.0f), 0.0f, 2.35f, 1.02f)));
}

TEST_CASE("the guard: never into anything, always out of what it is in", "[vehicle_space]") {
    VehicleSpace S;
    S.put(car(VSys::Traffic, 1, 0.0f));
    S.put(car(VSys::Medic, 0, -6.0f, 0.0f, 20.0f, npc::kVsSiren));
    // the ambulance may close up to the car, never into it
    REQUIRE(S.may_move(car(VSys::Medic, 0, -5.0f)));
    uint32_t who = 0;
    REQUIRE(!S.may_move(car(VSys::Medic, 0, -4.0f), &who));
    REQUIRE(who == npc::vs_key(VSys::Traffic, 1));
    // a player's car came into a commuter (the physics): the commuter may back out, not go deeper
    S.put(car(VSys::Player, 0, 50.0f));
    S.put(car(VSys::Commute, 3, 53.5f));
    REQUIRE(S.may_move(car(VSys::Commute, 3, 54.0f)));
    REQUIRE(!S.may_move(car(VSys::Commute, 3, 52.5f)));
    // (2026-12-05) corner in corner: a move that brings the middles nearer but leaves them less deep in each other is
    // a move out; driving on beside it at the same depth is not
    S.put(car(VSys::Traffic, 20, 200.0f));
    S.put(car(VSys::Commute, 20, 204.4f, 1.9f));                           // (its rear corner in the other's front corner)
    const float g0 = npc::vs_gap(*S.get(npc::vs_key(VSys::Traffic, 20)), *S.get(npc::vs_key(VSys::Commute, 20)));
    REQUIRE(g0 < 0.0f);
    const VBox side = car(VSys::Commute, 20, 204.0f, 2.0f);                  // (back and out to the side: nearer, shallower, still in it)
    REQUIRE(glm::distance(side.c, glm::vec2(200.0f, 0.0f)) < glm::distance(glm::vec2(204.4f, 1.9f), glm::vec2(200.0f, 0.0f)));
    REQUIRE(npc::vs_gap(side, *S.get(npc::vs_key(VSys::Traffic, 20))) > g0);
    REQUIRE(npc::vs_gap(side, *S.get(npc::vs_key(VSys::Traffic, 20))) < 0.0f);
    REQUIRE(S.may_move(side));
    REQUIRE(!S.may_move(car(VSys::Commute, 20, 204.0f, 1.9f)));             // (nearer and as deep, or deeper: refused)
    // somebody on foot
    S.put(npc::vs_box(npc::vs_key(VSys::Walker, 0), glm::vec3(100.0f, 0.0f, 0.0f), 0.0f, 0.3f, 0.3f, 0.0f, npc::kVsPerson));
    REQUIRE(!S.may_move(car(VSys::Quarry, 1, 98.0f)));
    REQUIRE(!S.free(car(VSys::Quarry, 1, 97.0f), 0.5f));
    REQUIRE(S.free(car(VSys::Quarry, 1, 80.0f), 0.5f));
}

TEST_CASE("the grid: moved, dropped, a whole system dropped", "[vehicle_space]") {
    VehicleSpace S;
    for (uint32_t i = 0; i < 50; ++i) S.put(car(VSys::Commute, i, float(i) * 40.0f));
    REQUIRE(S.size() == 50);
    S.put(car(VSys::Commute, 7, 5000.0f));                     // (moved far: another cell)
    REQUIRE(S.size() == 50);
    REQUIRE(S.may_move(car(VSys::Traffic, 0, 280.0f)));           // (where 7 was)
    REQUIRE(!S.may_move(car(VSys::Traffic, 0, 5001.0f)));
    S.drop(npc::vs_key(VSys::Commute, 7));
    REQUIRE(S.may_move(car(VSys::Traffic, 0, 5001.0f)));
    S.put(car(VSys::Medic, 0, 0.0f));
    S.drop_system(VSys::Commute);
    REQUIRE(S.size() == 1);
}

TEST_CASE("the look along a way: the gap, its speed, a passing strip, what comes", "[vehicle_space]") {
    VehicleSpace S;
    S.put(car(VSys::Traffic, 1, 40.0f, 0.0f, 5.0f));               // ahead in its lane, 5 m/s
    const VBox me = car(VSys::Medic, 0, 0.0f, 0.0f, 20.0f, npc::kVsSiren);
    const VehicleSpace::Hit h = S.sweep(me, along_x(0.0f, 0.0f), 100.0f, 0.5f);
    REQUIRE(h.hit);
    REQUIRE(std::abs(h.d - (40.0f - 4.7f)) < 0.6f);
    REQUIRE(std::abs(h.v_along - 5.0f) < 1e-3f);
    // the strip down the middle (1.25 m left) is not free while the car is in its lane; the other lane is
    REQUIRE(S.sweep(me, along_x(0.0f, -1.25f), 100.0f).hit);
    REQUIRE(!S.sweep(me, along_x(0.0f, -3.8f), 100.0f).hit);
    // a car coming the other way 150 m off at 20 m/s: the other lane is free now, not over the next 5 s
    VBox on = npc::vs_box(npc::vs_key(VSys::Commute, 2), glm::vec3(150.0f, 0.0f, -3.8f), -1.5707963f, 2.35f, 1.02f, 20.0f);
    S.put(on);
    REQUIRE(!S.sweep(me, along_x(0.0f, -3.8f), 70.0f, 1.0f, 0.0f).hit);
    REQUIRE(S.sweep(me, along_x(0.0f, -3.8f), 70.0f, 1.0f, 5.0f).hit);
    // made way to its shoulder (1.25 m right): now the middle is free
    S.put(car(VSys::Traffic, 1, 40.0f, 1.25f, 0.0f));
    REQUIRE(!S.sweep(me, along_x(0.0f, -1.25f), 70.0f).hit);
    // what to skip
    REQUIRE(!S.sweep(me, along_x(0.0f, 0.0f), 100.0f, 0.5f, 0.0f, [](const VBox&) { return true; }).hit);
}

TEST_CASE("sirens: who makes way", "[vehicle_space]") {
    VehicleSpace S;
    S.put(car(VSys::Medic, 0, 0.0f, 0.0f, 20.0f, npc::kVsSiren));
    bool behind = false;
    REQUIRE(S.siren_for(car(VSys::Traffic, 1, 80.0f), 120.0f, 6.0f, &behind) > 79.0f);      // ahead on its way
    REQUIRE(behind);
    REQUIRE(S.siren_for(car(VSys::Traffic, 1, 200.0f)) < 0.0f);                               // too far
    REQUIRE(S.siren_for(car(VSys::Traffic, 1, -30.0f)) < 0.0f);                               // behind it: not in its way
    REQUIRE(S.siren_for(car(VSys::Traffic, 1, 60.0f, 30.0f)) < 0.0f);                         // off to the side
    const VBox toward = npc::vs_box(npc::vs_key(VSys::Commute, 0), glm::vec3(90.0f, 0.0f, -3.8f), -1.5707963f, 2.35f, 1.02f, 15.0f);
    REQUIRE(S.siren_for(toward, 120.0f, 6.0f, &behind) > 0.0f);                               // coming toward it
    REQUIRE(!behind);
    REQUIRE(S.siren_near(glm::vec2(50.0f, 20.0f), 90.0f));
    REQUIRE(!S.siren_near(glm::vec2(500.0f, 20.0f), 90.0f));
    // A stationary unit must not mask another one coming through the junction.
    S.put(car(VSys::Medic, 0, 0.f, 0.f, 0.f, npc::kVsSiren));
    CHECK(S.siren_near({0,0}, 90.f));
    CHECK_FALSE(S.siren_near({0,0}, 90.f, 0, .5f));
    S.put(car(VSys::Medic, 1, 50.f, 0.f, 12.f, npc::kVsSiren));
    CHECK(S.siren_near({0,0}, 90.f, 0, .5f));
    CHECK_FALSE(S.siren_near({0,0}, 90.f, npc::vs_key(VSys::Medic, 1), .5f));
}

TEST_CASE("following: never faster than it can stop, closing on the time gap", "[vehicle_space]") {
    REQUIRE(npc::follow_speed(1.0f, 0.0f, 1.4f) == 0.0f);
    REQUIRE(npc::follow_speed(100.0f, 0.0f, 1.4f) <= std::sqrt(2.0f * 2.4f * 98.0f) + 1e-3f);
    // behind something at 15 m/s at its time gap: about its speed
    REQUIRE(std::abs(npc::follow_speed(2.0f + 1.4f * 15.0f, 15.0f, 1.4f) - 15.0f) < 0.01f);
    REQUIRE(npc::follow_speed(10.0f, 15.0f, 1.4f) < 15.0f);
    // a car driven by it never comes within the stand-off of a standing one
    float x = 0.0f, v = 20.0f;
    for (int i = 0; i < 600; ++i) {
        const float vw = npc::follow_speed(60.0f - 4.7f - x, 0.0f, 1.4f, 2.4f, 2.0f);
        v = std::max(0.0f, v + std::clamp(vw - v, -7.0f * 0.1f, 2.0f * 0.1f));
        x += v * 0.1f;
    }
    REQUIRE(x < 60.0f - 4.7f);
    REQUIRE(x > 60.0f - 4.7f - 4.0f);
}

TEST_CASE("overlaps counted, the players' own cars left to the physics", "[vehicle_space]") {
    VehicleSpace S;
    S.put(car(VSys::Traffic, 1, 0.0f));
    S.put(car(VSys::Commute, 1, 3.0f));
    S.put(car(VSys::Player, 1, 100.0f));
    S.put(car(VSys::Player, 2, 102.0f));
    std::vector<std::pair<uint32_t, uint32_t>> pairs;
    REQUIRE(S.overlaps(&pairs) == 1);
    REQUIRE(VehicleSpace::name(pairs[0].first) == "traffic 1");
    // somebody on foot in a vehicle counts (once); two people side by side do not
    S.put(npc::vs_box(npc::vs_key(VSys::Walker, 0), glm::vec3(0.0f, 0.0f, 0.5f), 0.0f, 0.3f, 0.3f, 0.0f, npc::kVsPerson));
    S.put(npc::vs_box(npc::vs_key(VSys::People, 0), glm::vec3(50.0f, 0.0f, 0.0f), 0.0f, 0.3f, 0.3f, 0.0f, npc::kVsPerson));
    S.put(npc::vs_box(npc::vs_key(VSys::People, 1), glm::vec3(50.2f, 0.0f, 0.0f), 0.0f, 0.3f, 0.3f, 0.0f, npc::kVsPerson));
    pairs.clear();
    REQUIRE(S.overlaps(&pairs) == 2);
    REQUIRE(VehicleSpace::name(npc::vs_key(VSys::People, 1)) == "person 1");
    // ... but not one at his own car's door (its owner): neither counted nor in its way
    VBox d = npc::vs_box(npc::vs_key(VSys::People, 2), glm::vec3(3.0f, 0.0f, 1.1f), 0.0f, 0.25f, 0.25f, 0.0f, npc::kVsPerson);
    d.owner = npc::vs_key(VSys::Commute, 1);
    S.put(d);
    REQUIRE(S.overlaps() == 2);
    REQUIRE(S.may_move(car(VSys::Commute, 1, 3.2f)));
    REQUIRE(!S.may_move(car(VSys::Quarry, 5, 4.0f, 1.1f)));
}

TEST_CASE("seen: near, or in front of a player's eye", "[vehicle_space]") {
    VehicleSpace S;
    S.set_eyes({ glm::vec3(0.0f) }, { glm::vec2(0.0f, -1.0f) });
    REQUIRE(S.seen(glm::vec3(0.0f, 0.0f, -100.0f), 300.0f));
    REQUIRE(!S.seen(glm::vec3(0.0f, 0.0f, 100.0f), 300.0f));      // behind his back
    REQUIRE(S.seen(glm::vec3(0.0f, 0.0f, 10.0f), 300.0f));        // right beside
    REQUIRE(!S.seen(glm::vec3(0.0f, 0.0f, -400.0f), 300.0f));
}

// (2026-12-05 review: the works vehicles exempted their own cones / hole / wreck by looking at the ONE blocker the guard
//  returned - the first box it met. A car in the same outline behind an exempt cone was not seen: a works vehicle drove into it.)
TEST_CASE("the guard: what a caller may overlap is skipped, and whatever else is there still blocks", "[vehicle_space][works]") {
    VehicleSpace S;
    const uint32_t cone = npc::vs_key(VSys::Works, 1000u);
    S.put(npc::vs_box(cone, glm::vec3(4.0f, 0.0f, 0.0f), 0.0f, 0.2f, 0.2f));      // a cone, overlapped by the move
    const auto skip_cones = [](const VBox& o) { return npc::vs_sys(o.key) == VSys::Works && npc::vs_index(o.key) >= 1000u; };
    // the cone alone: the move may go
    REQUIRE(S.may_move(car(VSys::Works, 0, 3.0f), nullptr, skip_cones));
    REQUIRE(!S.may_move(car(VSys::Works, 0, 3.0f)));                                    // (without the rule the cone blocks)
    // a car in the same outline as well: blocked, and the car is named - whatever order the boxes are met in
    S.put(car(VSys::Traffic, 7, 5.5f));
    uint32_t who = 0;
    REQUIRE(!S.may_move(car(VSys::Works, 0, 3.0f), &who, skip_cones));
    REQUIRE(who == npc::vs_key(VSys::Traffic, 7));
}

TEST_CASE("A stationary beacon cannot hide a moving ambulance", "[vehicle_space][drivingai]") {
    VehicleSpace space;
    const auto me = car(VSys::Commute, 1, 100.f, 3.f);
    auto stopped = car(VSys::Works, 100, 88.f, 0.f, 0.f, npc::kVsSiren);
    const auto ambulance = car(VSys::Medic, 1, 55.f, 0.f, 14.f, npc::kVsSiren);
    space.put(stopped);
    space.put(ambulance);
    float speed = 0.f;
    CHECK(space.siren_for(me, 120.f, 6.f, nullptr, &speed) > 44.f);
    CHECK(speed > 13.f);
    space.drop(ambulance.key);
    CHECK(space.siren_for(me, 120.f, 6.f, nullptr, &speed) < 13.f);
    CHECK(speed == 0.f);
}

TEST_CASE("Drivers hold the shoulder until the tail of a passing truck clears them", "[vehicle_space][drivingai]") {
    VehicleSpace space;
    const auto me=car(VSys::Traffic,1,100.f,3.1f,0.f);
    auto truck=car(VSys::Works,100,100.f,0.f,8.f,npc::kVsSiren);
    truck.hl=4.4f;
    space.put(truck);
    CHECK(space.siren_for(me)>0.f);
    truck.c.x+=6.f;
    space.put(truck);
    CHECK(space.siren_for(me)>0.f);
    truck.c.x+=3.f;
    space.put(truck);
    CHECK(space.siren_for(me)<0.f);
    truck.c.x=100.f;
    truck.y+=6.f;
    space.put(truck);
    CHECK(space.siren_for(me)<0.f);
}

TEST_CASE("sirens follow switches, cell moves, recycled slots and resets", "[vehicle_space]") {
    VehicleSpace s;
    const auto me=car(VSys::Traffic,1,100.f);
    auto a=car(VSys::Medic,1,20.f,0.f,12.f,npc::kVsSiren);
    auto b=car(VSys::Medic,2,70.f,0.f,18.f,npc::kVsSiren);
    s.put(a);
    s.put(a);
    CHECK_FALSE(s.siren_near(a.c,120.f,a.key));
    CHECK(s.siren_for(me)==80.f);
    s.put(b);
    CHECK(s.siren_for(me)==30.f);
    b.flags=0;
    s.put(b);
    CHECK(s.siren_for(me)==80.f);
    a.c.x=-500.f;
    s.put(a);
    CHECK_FALSE(s.siren_near(me.c,120.f));
    s.drop(a.key);
    s.put(car(VSys::Traffic,7,90.f));
    CHECK_FALSE(s.siren_near(me.c,120.f));
    b.flags=npc::kVsSiren;
    s.put(b);
    s.drop_system(VSys::Medic);
    CHECK(s.siren_for(me)<0);
    s.put(b);
    s.clear();
    CHECK_FALSE(s.siren_near(me.c,120.f));
    CHECK(s.siren_for(me)<0);
}

TEST_CASE("dense vehicle cells match exhaustive queries after moves and removals", "[vehicle_space]") {
    VehicleSpace s;
    for (int i=0;i<200;++i) s.put(car(VSys::Traffic,i,1.f));
    for (int i=0;i<200;i+=3) s.drop(npc::vs_key(VSys::Traffic,i));
    for (int i=0;i<200;i+=5) s.put(car(VSys::Traffic,i,-40.f));
    std::vector<const VBox*> found;
    for (float r:{0.f,41.f,10000000.f}) {
        const glm::vec2 p(1,0);
        s.around(p,r,found);
        std::vector<uint32_t> expected,actual;
        for (int i=0;i<200;++i) {
            const auto key=npc::vs_key(VSys::Traffic,i);
            if (i%5==0 ? r>=41.f : i%3!=0) expected.push_back(key);
        }
        for (auto v:found) actual.push_back(v->key);
        std::sort(actual.begin(),actual.end());
        REQUIRE(actual==expected);
    }
}
