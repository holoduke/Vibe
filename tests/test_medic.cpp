// The ambulance service (src/npc/medic.h) and the road graph it plans on (src/npc/road_graph.h).
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "npc/medic.h"
#include "npc/collection.h"
#include "npc/fire_response.h"

TEST_CASE("A water monitor accounts for flight time, wind, obstructions and tank capacity", "[fire]") {
    using namespace vibe::npc;
    for (float range : {9.f,24.f,36.f}) {
        PumpStream jet;
        const glm::vec3 source(0,3.6f,0), target(range,.8f,0), wind(0,0,9);
        float tank=90.f, water=0;
        for (int i=0;i<190;++i) {
            water+=jet.advance(1.f/60,source,target,wind,tank,[](auto,auto){return false;});
            if (i<10) CHECK(water==0);
        }
        CHECK(water>40);
        CHECK(water+tank<=90.001f);
        CHECK(tank>=0);
        PumpStream wall;
        tank=90;
        for (int i=0;i<160;++i) wall.advance(1.f/60,source,target,wind,tank,[](auto,auto b){return b.x>5;});
        CHECK(wall.wet==0);
        CHECK(wall.hit>0);
    }
}

TEST_CASE("The engines reserve separate calls, stop for people, pump and return to their own bays", "[fire]") {
    using namespace vibe::npc;
    RoadGraph graph;
    RoadGraph::LineIn link;
    for (int x=-352;x<=-24;x+=4)link.pts.push_back({float(x),0,0});
    graph.build({link});
    VehicleSpace space;
    FireService f;
    f.init({0,0,0});
    std::vector<FireCall> jobs={{3,{-200,1,6},1,true},{4,{-110,1,-9},1,false}};
    auto step=[&] {
        f.update(1.f/30,graph,&space,jobs,glm::vec3(0),[](auto,auto){return false;},[](auto,float){});
    };
    VBox walker;
    walker.key=vs_key(VSys::Walker,429);
    walker.flags=kVsPerson;
    walker.c={-3,-6}; walker.hl=walker.hw=.36f;
    space.put(walker);
    for(int i=0;i<130;++i)step();
    CAPTURE(graph.size(),f.trucks[0].call,f.trucks[0].p.x);
    CHECK(f.trucks[0].blocked>0);
    CHECK(f.trucks[0].p.x>1.f);
    space.drop(walker.key);
    bool separate=false;
    for(int i=0;i<900;++i) {
        step();
        if(f.trucks[0].call && f.trucks[1].call) {
            separate=true;
            REQUIRE(f.trucks[0].call!=f.trucks[1].call);
        }
        if(f.trucks[0].jet.wet>20 && f.trucks[1].jet.wet>20)break;
    }
    CHECK(separate);
    for(const auto& t:f.trucks) {
        CAPTURE(t.call,t.p.x,t.p.z,t.blocked,int(t.phase));
        CHECK(t.jet.wet>20);
    }
    jobs.clear();
    for(int i=0;i<2100;++i)step();
    for(const auto& t:f.trucks) {
        CAPTURE(t.p.x,t.p.z,t.blocked,int(t.phase));
        CHECK(t.phase==FireService::Ready);
        CHECK(glm::distance(t.bay,t.p)<.2f);
        CHECK(t.tank==FireService::capacity);
    }
}
// (2026-12-26: a refuse lorry at a red light was "parked" to everybody: the cars behind it pulled out round it into
//  what came the other way, and the light never counted it.)
TEST_CASE("a service vehicle that waits on the road is traffic, not a parked one", "[fire][collection]") {
    using namespace vibe::npc;
    collection::Truck t;
    t.route.duration = 600.0f;
    t.elapsed = 100.0f;
    collection::Pose p;
    p.speed = 0.0f;
    CHECK((t.box(0, p).flags & kVsParked) == 0);      // stands in a queue on its round
    p.bin = 2;
    CHECK((t.box(0, p).flags & kVsParked) != 0);      // at a bin: the others may go round
    p.bin = -1; p.unload = 0.5f;
    CHECK((t.box(0, p).flags & kVsParked) != 0);      // tipping
    p.unload = 1.0f;
    CHECK((t.box(0, p).flags & kVsParked) == 0);      // done, on its way again
    t.elapsed = -1.0f;
    CHECK((t.box(0, p).flags & kVsParked) != 0);      // in its yard
    p.speed = 8.0f;
    CHECK((t.box(0, p).flags & kVsParked) == 0);

    FireService::Truck f;
    f.speed = 0.0f;
    for (auto ph : { FireService::Ready, FireService::Pump, FireService::Refill }) { f.phase = ph; CHECK((FireService::box(f, 0).flags & kVsParked) != 0); }
    for (auto ph : { FireService::Return, FireService::Reverse }) { f.phase = ph; CHECK(FireService::box(f, 0).flags == 0); }
    f.phase = FireService::Respond;
    CHECK(FireService::box(f, 0).flags == kVsSiren);
}
TEST_CASE("Fire engines recover behind a stationary car and rejoin the road", "[fire]") {
    using namespace vibe::npc;
    RoadGraph::LineIn road;
    road.half_w=5.5f;
    for (int x=-300;x<=-24;x+=4) road.pts.push_back({float(x),0,0});
    RoadGraph graph;
    graph.build({road});
    VehicleSpace space;
    FireService f;
    f.init({0,0,0});
    auto& t=f.trucks[0];
    std::vector<FireCall> jobs={{8,{-245,1,-5},1,true}};
    Manoeuvre planner;
    planner.set_space(&space);
    int frame=0;
    auto step=[&] {
        const auto old=t.p;
        if(frame++%3==0)planner.tick();
        f.update(1.f/30,graph,&space,jobs,glm::vec3(0),[](auto,auto){return false;},[](auto,float){},&planner);
        REQUIRE(FireService::distance(t.p,old)<1.1f);
        REQUIRE(space.overlaps(nullptr,.001f)==0);
    };
    for(int n=0;n<600 && t.p.x>-80;++n)step();
    REQUIRE(t.p.x<=-80);
    const auto car=vs_key(VSys::Traffic,7);
    bool reverse=false, passed=false;
    SECTION("a car stops across the lane just in front of the bumper") {
        const float stop=t.p.x;
        space.put(vs_box(car,{stop-6,0,-1.8f},0,2.4f,1.f));
        for(int n=0;n<1500 && t.jet.wet==0;++n) {
            step();
            reverse |= t.speed<-.1f;
            passed |= t.p.x<stop-32 && std::abs(t.p.z+1.8f)<.4f;
        }
        CAPTURE(t.p.x,t.p.z,t.blocked);
        CHECK(reverse);
        CHECK(passed);
        CHECK(t.jet.wet>0);
    }
    SECTION("a second parked car closes the usual passing lane") {
        space.put(vs_box(car,{-145,0,-1.8f},t.yaw,2.4f,1.f,0,kVsParked));
        space.put(vs_box(vs_key(VSys::Player,3),{-145,0,2.f},t.yaw,2.4f,1.f,0,kVsPhysical));
        for(int n=0;n<1500 && t.jet.wet==0;++n) {
            step();
            passed |= std::abs(t.p.x+145)<1 && t.p.z<-4.6f;
        }
        CAPTURE(t.p.x,t.p.z,t.blocked);
        CHECK(passed);
        REQUIRE(t.jet.wet>0);
        jobs.clear();
        for(int n=0;n<1800 && t.phase!=FireService::Ready;++n)step();
        CHECK(t.phase==FireService::Ready);
        CHECK(glm::distance(t.p,t.bay)<.2f);
    }
    SECTION("solid barriers prevent a pass until traffic clears") {
        PlanLand land;
        land.boxes=[](auto,float,std::vector<LandBox>& boxes) {
            for(float z:{-5.f,5.f})boxes.push_back({{-145,z},0,.5f,8.f});
        };
        planner.set_land(land);
        space.put(vs_box(car,{-145,0,0},t.yaw,2.4f,1.f));
        for(int n=0;n<360;++n)step();
        CHECK(t.p.x>-139);
        CHECK(t.blocked>0);
        CHECK(t.call==8);
        CHECK(planner.stats().asked>0);
        CHECK(planner.stats().asked<5);
        space.drop(car);
        for(int n=0;n<600 && t.jet.wet==0;++n)step();
        CHECK(t.jet.wet>0);
    }
    SECTION("a stopped car near the incident leaves little road for merging back") {
        space.put(vs_box(car,{-216,0,-1.8f},0,2.4f,1.f));
        for(int n=0;n<1000 && t.jet.wet==0;++n)step();
        CAPTURE(t.p.x,t.p.z,t.blocked);
        CHECK(t.jet.wet>0);
    }
    SECTION("a cleared call cancels an outstanding plan") {
        space.put(vs_box(car,{-145,0,-1.8f},0,2.4f,1.f));
        for(int n=0;n<500 && !t.detour.ticket;++n)step();
        REQUIRE(t.detour.ticket!=0);
        const int ticket=t.detour.ticket;
        jobs.clear();
        step();
        CHECK(t.phase==FireService::Return);
        CHECK(t.detour.ticket==0);
        std::shared_ptr<const Plan> result;
        CHECK(planner.poll(ticket,result)==Manoeuvre::St::Unknown);
    }
    CHECK(planner.shown().empty());
}

TEST_CASE("A fire engine takes a connecting road around a blocked section", "[fire]") {
    using namespace vibe::npc;
    RoadGraph::LineIn road, bypass;
    for(int x=-324;x<=-24;x+=4)road.pts.push_back({float(x),0,0});
    bypass.pts={{-104,0,3},{-104,0,28},{-116,0,40},{-192,0,40},{-204,0,28},{-204,0,3}};
    bypass.oneway=true;
    bypass.lane=0;
    RoadGraph graph;
    graph.build({road,bypass});
    VehicleSpace space;
    for(int i=-2;i<=2;++i)
        space.put(vs_box(vs_key(VSys::Traffic,10+i),{-146,0,float(i*4)},-1.57f,2.4f,1.f,0,kVsParked));
    FireService f;
    f.init({0,0,0});
    std::vector<FireCall> jobs={{11,{-280,1,-4},1,false}};
    auto& t=f.trucks[0];
    bool detour=false;
    for(int n=0;n<1200 && t.jet.wet==0;++n) {
        f.update(1.f/30,graph,&space,jobs,glm::vec3(0),[](auto,auto){return false;},[](auto,float){});
        REQUIRE(space.overlaps()==0);
        detour |= t.p.z>35 && std::abs(t.p.x+146)<2;
    }
    CAPTURE(t.p.x,t.p.z,t.blocked);
    CHECK(detour);
    CHECK(graph.backwards_steps()==0);
    CHECK(t.jet.wet>0);

    // The bypass goes only towards the incident. Probing a closure on
    // the way back must leave the road available for other drivers.
    const int from=graph.nearest(jobs.front().at), to=graph.nearest(f.gate);
    std::vector<int> nodes;
    RoadGraph::Obstruction obstruction{{-146,0,0},1.f}; // between graph nodes
    CHECK_FALSE(graph.route(from,to,nodes,nullptr,&obstruction));
    CHECK(graph.route(from,to,nodes));
    obstruction.at.y=7.f;
    CHECK(graph.route(from,to,nodes,nullptr,&obstruction));
}

#include "npc/medic_rejoin.h"
#include "npc/manoeuvre.h"
#include "npc/road_graph.h"
#include "npc/vehicle_space.h"
#include "engine/tower_access.h"

using namespace vibe;

namespace {

// A small hospital west of a straight road that runs east 2 km from x = 25 along z = 0 (and a side
// road from it north at x = 1000, 300 m): three bays facing south, a way out to the road and in again.
npc::MedicSite site() {
    npc::MedicSite s;
    for (int k = 0; k < 3; ++k) s.bays.push_back(glm::vec4(4.0f * float(k), 0.0f, -20.0f, 3.14159265f));
    s.out = { glm::vec3(5.0f, 0.0f, -6.0f), glm::vec3(15.0f, 0.0f, 1.6f), glm::vec3(26.0f, 0.0f, 1.6f) };
    s.in = { glm::vec3(26.0f, 0.0f, -1.6f), glm::vec3(12.0f, 0.0f, -1.6f), glm::vec3(5.0f, 0.0f, -4.0f) };
    s.stop = glm::vec4(5.0f, 0.0f, -9.0f, 0.0f);
    s.apron = { glm::vec3(5.0f, 0.0f, -13.0f), glm::vec3(9.0f, 0.0f, -11.5f) };
    s.door = glm::vec3(-1.0f, 0.0f, -9.0f);
    s.plot = glm::vec4(-10.0f, -30.0f, 24.0f, 5.0f);
    return s;
}
std::vector<npc::RoadGraph::LineIn> roads() {
    npc::RoadGraph::LineIn a, b;
    a.half_w = 5.5f; a.lane = 1.9f;
    b.half_w = 3.0f; b.lane = 1.4f;
    for (int i = 0; i <= 200; ++i) a.pts.push_back(glm::vec3(25.0f + 10.0f * float(i), 0.0f, 0.0f));
    // (a side road as highway.cpp makes them: its first point 7 m from the highway's middle)
    for (int i = 0; i < 30; ++i) b.pts.push_back(glm::vec3(1000.0f, 0.0f, -7.0f - 10.0f * float(i)));
    return { a, b };
}

float L0x(float z) { return 0.002f * z * z * 0.05f; }      // (t_roads: the highway's x at z)

// The game's T (highway.cpp build_south_highway): a highway bending through it, a side road leaving it square
// from 7 m out to a car park's gate 70 m away, a second one 136 m along whose gate end lies 70 m from the
// highway too, and a one-way ramp merging onto it.
std::vector<npc::RoadGraph::LineIn> t_roads() {
    std::vector<npc::RoadGraph::LineIn> L(4);
    L[0].half_w = 5.5f; L[0].lane = 1.9f;
    for (int i = 0; i <= 100; ++i) {                    // (south from z = -200 to 600, a gentle bend east)
        const float z = -200.0f + 8.0f * float(i);
        L[0].pts.push_back(glm::vec3(0.002f * z * z * 0.05f, 0.0f, z));
    }
    auto side = [&](npc::RoadGraph::LineIn& S, float z0) {
        S.half_w = 3.0f; S.lane = 1.4f;
        const float x0 = 0.002f * z0 * z0 * 0.05f;
        for (float d = 7.0f; d <= 70.0f; d += 4.0f) S.pts.push_back(glm::vec3(x0 - d, 0.0f, z0));
    };
    side(L[1], 100.0f);
    side(L[2], 236.0f);
    L[3].half_w = 2.5f; L[3].lane = 0.0f; L[3].oneway = true;      // (a ramp coming in from the east onto the highway, heading south)
    for (int i = 0; i <= 20; ++i) {
        const float u = float(i) / 20.0f;
        const float z = 300.0f + 80.0f * u;
        L[3].pts.push_back(glm::vec3(0.002f * z * z * 0.05f + 9.0f * (1.0f - u) + 7.0f * (1.0f - u) * (1.0f - u), 0.0f, z));
    }
    return L;
}

}  // namespace

TEST_CASE("road graph: lines joined at their ends, routes along them", "[medic]") {
    npc::RoadGraph g;
    g.build(roads());
    REQUIRE(g.components() == 1);
    REQUIRE(g.joins() >= 1);
    const int a = g.nearest(glm::vec3(30.0f, 0.0f, 0.0f)), b = g.nearest(glm::vec3(1000.0f, 0.0f, -300.0f));
    std::vector<int> path; float len = 0.0f;
    REQUIRE(g.route(a, b, path, &len));
    CHECK(len > 1250.0f);
    CHECK(len < 1320.0f);
    // the lane: driving east along z = 0, the right-hand lane is at +z (south)
    const std::vector<glm::vec3> lp = g.lane_points(path);
    REQUIRE(lp.size() == path.size());
    CHECK(lp[2].z > 1.0f);
}

TEST_CASE("road graph: every edge lies on a road, side roads join only where they touch", "[medic]") {
    npc::RoadGraph g;
    g.build(t_roads());
    INFO(g.describe_joins());
    // every edge, sampled every metre, within some road's asphalt
    glm::vec3 w(0.0f);
    CHECK(g.off_road(&w, 1.0f) < 0.05f);
    // the side roads' first ends and the ramp's last end join; their gate ends (70 m from the highway) do not
    CHECK(g.joins() == 3);
    CHECK(g.components() == 1);
    // into the first side road from the north and from the south, and out of it both ways: each drive's lane
    // points stay on the asphalt (a car's middle at least 0.5 m inside its edge: where the side road's rounded end meets the
    // highway's edge, 5.5 .. 7 m from its middle, there is no more room for a lane 1.4 m off the middle)
    glm::vec3 worst_at(0.0f);
    auto inside = [&](const std::vector<glm::vec3>& lp) {
        float worst = -1e9f;
        const auto L = t_roads();
        for (const glm::vec3& p : lp) {
            float best = 1e9f;
            for (const auto& l : L)
                for (size_t i = 0; i + 1 < l.pts.size(); ++i) {
                    const glm::vec2 a(l.pts[i].x, l.pts[i].z), b(l.pts[i + 1].x, l.pts[i + 1].z), q(p.x, p.z), ab = b - a;
                    const float t = std::clamp(glm::dot(q - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
                    best = std::min(best, glm::length(q - (a + ab * t)) - l.half_w);
                }
            if (best > worst) { worst = best; worst_at = p; }
        }
        return worst;
    };
    const glm::vec3 gate(L0x(100.0f) - 70.0f, 0.0f, 100.0f), north(L0x(-150.0f), 0.0f, -150.0f), south(L0x(500.0f), 0.0f, 500.0f);
    for (const auto& [from, to] : { std::pair{ north, gate }, std::pair{ south, gate }, std::pair{ gate, north }, std::pair{ gate, south } }) {
        std::vector<int> path; float len = 0.0f;
        REQUIRE(g.route(g.nearest(from), g.nearest(to), path, &len));
        // (no shortcut: at least the way along the roads)
        CHECK(len > glm::distance(glm::vec2(from.x, from.z), glm::vec2(L0x(100.0f), 100.0f)) + 60.0f);
        const float in_by = inside(g.lane_points(path));
        INFO("from " << from.z << " to " << to.z << ": worst lane point at " << worst_at.x << ", " << worst_at.z << " (" << in_by << ")");
        CHECK(in_by < -0.5f);
    }
    // the gate of the first side road to the gate of the second: by the highway, never across the land between
    {
        const glm::vec3 gate2(L0x(236.0f) - 70.0f, 0.0f, 236.0f);
        std::vector<int> path; float len = 0.0f;
        REQUIRE(g.route(g.nearest(gate), g.nearest(gate2), path, &len));
        CHECK(len > 136.0f + 2.0f * 60.0f);
    }
    // the one-way ramp: from it onto the highway southward, but no way from the highway up it
    {
        const glm::vec3 ramp0 = t_roads()[3].pts.front();
        std::vector<int> path;
        REQUIRE(g.route(g.nearest(ramp0), g.nearest(south), path));
        CHECK(inside(g.lane_points(path)) < 0.0f);
        CHECK_FALSE(g.route(g.nearest(north), g.nearest(ramp0), path));
        CHECK(g.take_route_log().find("no legal route") != std::string::npos);
        // (every node to every other where a way exists: none of them takes a one-way line backwards)
        for (int a = 0; a < int(g.size()); a += 7)
            for (int b = 0; b < int(g.size()); b += 11)
                if (g.route(a, b, path)) CHECK(g.backwards(path) == 0);
        CHECK(g.backwards_steps() == 0);
    }
}

TEST_CASE("road graph: a goal with no legal way - the path still keeps to the roads", "[medic]") {
    // the T layout, and a road 400 m off that touches nothing (a goal there cannot be reached)
    std::vector<npc::RoadGraph::LineIn> L = t_roads();
    npc::RoadGraph::LineIn far;
    far.half_w = 3.0f; far.lane = 1.4f;
    for (int i = 0; i <= 20; ++i) far.pts.push_back(glm::vec3(400.0f + 8.0f * float(i), 0.0f, 100.0f));
    L.push_back(far);
    npc::RoadGraph g;
    g.build(L);
    CHECK(g.components() == 2);
    const int from = g.nearest(glm::vec3(L0x(-150.0f), 0.0f, -150.0f)), to = g.nearest(glm::vec3(480.0f, 0.0f, 100.0f));
    std::vector<int> path;
    CHECK_FALSE(g.route(from, to, path));
    bool partial = false;
    REQUIRE(g.route_toward(from, to, path, partial));
    CHECK(partial);
    REQUIRE(path.size() > 1);
    // every step an edge of the roads (neighbours along a line: under two node spacings apart) and every metre of it on the asphalt
    for (size_t i = 1; i < path.size(); ++i) {
        const glm::vec3 a = g.node(path[i - 1]).p, b = g.node(path[i]).p;
        CHECK(glm::distance(a, b) < 16.1f);
        for (int k = 0; k <= 8; ++k) CHECK(g.off_road_at(glm::mix(a, b, float(k) / 8.0f)) < 0.05f);
    }
    CHECK(g.backwards(path) == 0);
    // it ends at the road point it can reach nearest the goal: on the highway abreast of it, not on the far road
    CHECK(g.node(path.back()).line == 0);
    CHECK(std::abs(g.node(path.back()).p.z - 100.0f) < 10.0f);
    CHECK(g.take_route_log().find("nearest road point it can reach") != std::string::npos);
    // an ambulance sent there: no way for any of them - the case is given up, nothing drives across the land
    npc::Medic m;
    REQUIRE(m.set_site(site()));
    std::vector<npc::RoadGraph::LineIn> R = roads();
    npc::RoadGraph::LineIn far2 = far;
    for (glm::vec3& p : far2.pts) p.z = -900.0f;
    R.push_back(far2);
    m.set_roads(R);
    m.set_ground([](float, float) { return 0.0f; });
    m.populate();
    REQUIRE(m.report(glm::vec3(480.0f, 0.0f, -903.0f), npc::Medic::CaseKind::Dead) > 0);
    m.update(0.1f);
    CHECK(m.ready() == 3);
    CHECK(m.waiting() == 0);
}

TEST_CASE("an ambulance stops on the asphalt, also at a road's dead end", "[medic]") {
    // (a body in the grass beyond the side road's far end, x = 1000 z = -297: the way ends at that end; 6 m on
    //  from there was grass)
    for (const glm::vec3 body : { glm::vec3(1003.0f, 0.0f, -310.0f), glm::vec3(600.0f, 0.0f, 25.0f) }) {
        npc::Medic m;
        REQUIRE(m.set_site(site()));
        m.set_roads(roads());
        m.set_ground([](float, float) { return 0.0f; });
        m.populate();
        REQUIRE(m.report(body, npc::Medic::CaseKind::Dead) > 0);
        m.update(0.1f);
        REQUIRE(!m.last_way().empty());
        npc::RoadGraph g;
        g.build(roads());
        INFO("body at " << body.x << ", " << body.z << ": stops at " << m.last_way().back().x << ", " << m.last_way().back().z);
        CHECK(g.off_road_at(m.last_way().back()) < -0.9f);
    }
}

TEST_CASE("two ambulances reserve separate stops at a dead end", "[medic]") {
    npc::Medic m;
    REQUIRE(m.set_site(site()));
    m.set_roads(roads());
    m.set_ground([](float,float){return 0.f;});
    m.populate();
    REQUIRE(m.report({1003.f,0,-310.f},npc::Medic::CaseKind::Dead)>0);
    m.update(.1f);
    REQUIRE(!m.last_way().empty());
    const auto first=m.last_way().back();
    REQUIRE(m.report({997.f,0,-310.f},npc::Medic::CaseKind::Dead)>0);
    for(int i=0;i<50;++i) {
        m.update(.1f);
        REQUIRE(!m.last_way().empty());
        if (glm::distance(m.last_way().back(),first)>.1f) break;
    }
    REQUIRE(!m.last_way().empty());
    const auto second=m.last_way().back();
    CHECK(glm::distance(first,second)>=7.49f);
    npc::RoadGraph g;
    g.build(roads());
    CHECK(g.off_road_at(second)<-.9f);
}

TEST_CASE("three cases at the hospital entrance use both doors and finish without sending cars", "[medic]") {
    npc::Medic m;
    auto s = site();
    s.triage = glm::vec3(0,0,-12);
    REQUIRE(m.set_site(s));
    m.set_roads(roads());
    m.set_ground([](float,float) { return 0.f; });
    m.populate();
    for (float z : {-10.f,-18.f,-13.f})
        REQUIRE(m.report({0,0,z},npc::Medic::CaseKind::Wounded)>0);
    m.update(.1f);
    CHECK(m.ready()==1);
    CHECK(m.waiting()==1);
    int completed=0;
    bool saw_team=false, moved=false;
    std::vector<npc::Medic::Unit> units;
    for (int i=0; i<900; ++i) {
        m.update(.1f);
        m.units(units);
        for (size_t j=0; j<units.size(); ++j) {
            const auto& u=units[j];
            saw_team |= u.crew[0].shown && u.crew[1].shown;
            moved |= u.siren || u.lights || glm::distance(u.pos,glm::vec3(s.bays.at(j)))>.01f;
        }
        completed+=int(m.take_done().size());
    }
    CHECK(saw_team);
    CHECK_FALSE(moved);
    CHECK(completed==3);
    CHECK(m.ready()==3);
    CHECK(m.waiting()==0);
}

TEST_CASE("a partial ambulance detour resumes at the vehicle without skipping a second pass", "[medic]") {
    std::vector<glm::vec3> p;
    std::vector<float> d;
    for (int i=0; i<=100; ++i) {
        p.emplace_back(float(i),0,0);
        d.push_back(float(i));
    }
    // A later stretch runs closer to the ambulance than its own lane.
    p.emplace_back(38.f,0.f,3.f);
    d.push_back(162.1f);
    const auto turn = npc::medic_route::resume(p,d,25.f,{38,0,3},{1,0});
    REQUIRE(turn.size()>4);
    CHECK(glm::distance(turn.front(),glm::vec3(38,0,3))<.001f);
    CHECK(turn[1].x>38.f);
    CHECK(turn[1].z==3.f);
    CHECK(turn[2].x==44.f);
    CHECK(turn[2].z==0.f);
    CHECK(turn.back()==p.back());
    const auto backed = npc::medic_route::resume(p,d,25.f,{19,0,-1},{1,0});
    REQUIRE(backed.size()>4);
    CHECK(backed.front().x==19.f);
    CHECK(backed[2].x<25.f);
    const auto end = npc::medic_route::resume(p,d,159.f,{39,0,3},{-1,0});
    REQUIRE(end.size()==2);
    CHECK(end.back()==p.back());
}

TEST_CASE("adjacent ambulance bays take turns on the shared apron", "[medic]") {
    npc::VehicleSpace space;
    npc::Medic m;
    REQUIRE(m.set_site(site()));
    m.set_roads(roads());
    m.set_ground([](float,float) { return 0.f; });
    m.set_space(&space);
    m.populate();
    for (float x : {210.f,245.f,280.f})
        REQUIRE(m.report({x,0,6},npc::Medic::CaseKind::Wounded)>0);
    std::vector<npc::Medic::Unit> units;
    m.update(.9f);
    m.units(units);
    REQUIRE(units.size()==3);
    int rolling=0;
    for (const auto& u : units) rolling+=u.speed>.1f;
    CHECK(rolling==1);
    CHECK(m.waiting()==0);
    for (int i=0; i<220; ++i) m.update(.1f);
    m.units(units);
    for (const auto& u : units) CHECK(u.pos.x>25.f);
}

TEST_CASE("three crews leave room behind a blocked approach and fill the curb in order", "[medic]") {
    npc::VehicleSpace space;
    npc::Medic m;
    REQUIRE(m.set_site(site()));
    m.set_roads(roads());
    m.set_ground([](float,float) { return 0.f; });
    m.set_space(&space);
    m.populate();
    for (float x : {215.f,205.f,195.f})
        REQUIRE(m.report({x,0,6},npc::Medic::CaseKind::Wounded)>0);
    std::vector<npc::Medic::Unit> u;
    for (int i=0; i<500; ++i) {
        m.update(.1f);
        m.units(u);
        if (u.at(2).pos.x>=195.f) break;
    }
    REQUIRE(u.at(2).pos.x>=195.f);
    const auto key=npc::vs_key(npc::VSys::Traffic,1);
    space.put(npc::vs_box(key,{211.f,0,3.f},1.5707963f,2.3f,1.f));
    for (int i=0; i<90; ++i) m.update(.1f);
    m.units(u);
    REQUIRE(u.size()==3);
    CHECK(u[2].pos.x<211.f);
    CHECK(u[2].pos.x-u[1].pos.x>10.f);
    CHECK(u[1].pos.x-u[0].pos.x>10.f);
    space.drop(key);
    int completed=0;
    for (int i=0; i<900 && completed<3; ++i) {
        m.update(.1f);
        completed+=int(m.take_done().size());
    }
    CHECK(completed==3);
}

TEST_CASE("calls reported nearest first fill the curb from the far end", "[medic]") {
    npc::VehicleSpace space;
    npc::Medic m;
    REQUIRE(m.set_site(site()));
    m.set_roads(roads());
    m.set_ground([](float,float) { return 0.f; });
    m.set_space(&space);
    m.populate();
    for (float x : {202.4f,205.f,207.6f})
        REQUIRE(m.report({x,0,-4},npc::Medic::CaseKind::Dead)>0);
    std::vector<npc::Medic::Unit> units;
    float stops[3]{};
    for (int i=0; i<650; ++i) {
        m.update(.1f);
        m.units(units);
        for (size_t j=0; j<3; ++j)
            if (units[j].crew[0].shown && !stops[j]) stops[j]=units[j].pos.x;
        if (stops[0] && stops[1] && stops[2]) break;
    }
    REQUIRE(stops[0]>180.f);
    CHECK(stops[1]-stops[0]>=7.49f);
    CHECK(stops[2]-stops[1]>=7.49f);
    CHECK(std::abs(stops[1]-205.f)<5.f);
}

TEST_CASE("a blocked turn inside the last thirty metres can still request a detour", "[medic]") {
    npc::VehicleSpace space;
    npc::Manoeuvre planner;
    planner.set_space(&space);
    npc::Medic m;
    REQUIRE(m.set_site(site()));
    m.set_roads(roads());
    m.set_ground([](float,float) { return 0.f; });
    m.set_space(&space);
    m.set_planner(&planner);
    m.populate();
    REQUIRE(m.report({215,0,6},npc::Medic::CaseKind::Wounded)>0);
    std::vector<npc::Medic::Unit> u;
    auto tick=[&] { planner.tick(); m.update(.1f); m.units(u); };
    for (int i=0; i<500; ++i) {
        tick();
        if (u.at(2).pos.x>=181.f) break;
    }
    REQUIRE(u.at(2).pos.x>=181.f);
    space.put(npc::vs_box(npc::vs_key(npc::VSys::Traffic,1),{198.f,0,2.f},0.f,2.4f,1.f));
    for (int i=0; i<200 && !planner.stats().asked; ++i) tick();
    REQUIRE(planner.stats().asked>0);
    CHECK(glm::distance(u[2].pos,m.last_way().back())<30.f);
    for (int i=0; i<450 && !u[2].crew[0].shown; ++i) {
        const auto prev=u[2].pos;
        tick();
        REQUIRE(glm::distance(u[2].pos,prev)<2.5f);
    }
    CHECK(u[2].crew[0].shown);
}

TEST_CASE("a returning ambulance checks its rear and replans from the space it made", "[medic][recovery]") {
    using namespace vibe::npc;
    VehicleSpace space;
    Manoeuvre planner;
    planner.set_space(&space);
    planner.set_budget(15000,1);
    Medic m;
    REQUIRE(m.set_site(site()));
    m.set_roads(roads());
    m.set_ground([](float,float){return 0.f;});
    m.set_space(&space);
    m.populate();
    REQUIRE(m.report({800,0,14},Medic::CaseKind::Dead)>0);
    std::vector<Medic::Unit> units;
    auto tick=[&]{planner.tick(); m.update(.1f); m.units(units);};
    for (int i=0;i<2400;++i) {
        tick();
        if (units.at(2).phase==Medic::Phase::Home && units[2].pos.x<700.f) break;
    }
    REQUIRE(units.at(2).phase==Medic::Phase::Home);
    const auto wreck=vs_box(vs_key(VSys::Player,3),{630.f,0.f,-1.9f},1.57f,2.f,1.f,0.f,kVsPhysical);
    space.put(wreck);
    space.set_eyes({{631,0,0}},{{0,0}});
    for(int i=0;i<230 && units[2].speed>.01f;++i) tick();
    REQUIRE(units[2].pos.x>634.f);
    REQUIRE(units[2].pos.x<638.f);
    const auto start=units[2].pos;
    // Force the first search to fail. The road reopens as soon as the
    // planner reports failure, leaving the wreck in the original lane.
    PlanLand land;
    land.boxes=[](glm::vec3,float,std::vector<LandBox>& boxes) {
        boxes.push_back({{627.f,-2.f},0.f,50.f,1.f});
    };
    planner.set_land(land);
    m.set_planner(&planner);
    bool blocked=false;
    SECTION("free behind") {}
    SECTION("a pedestrian is behind the van") {
        blocked=true;
        space.put(vs_box(vs_key(VSys::Walker,4),start+glm::vec3(4,0,0),0.f,.3f,.3f,0.f,kVsPerson));
    }
    for(int i=0;i<140 && !planner.stats().failed;++i) tick();
    REQUIRE(planner.stats().failed==1);
    planner.set_land({});
    float furthest=start.x;
    for(int i=0;i<90 && planner.stats().asked<2;++i) {
        tick();
        furthest=std::max(furthest,units[2].pos.x);
    }
    if(blocked) CHECK(furthest<=start.x+.15f);
    else {
        CHECK(furthest>=start.x+3.5f);
        CHECK(furthest<=start.x+4.15f);
        CHECK(planner.stats().asked==2);
        CHECK(units[2].pos.x>=start.x+3.5f);
    }
}

TEST_CASE("a second call at a full curb waits for the first ambulance to leave", "[medic]") {
    npc::Medic m;
    REQUIRE(m.set_site(site()));
    auto lines=roads();
    lines.resize(1);
    lines[0].pts.resize(2);
    lines[0].pts[1].x=29.f;
    lines[0].half_w=3.f;
    m.set_roads(lines);
    m.set_ground([](float,float) { return 0.f; });
    m.populate();
    const auto first=m.report({25,0,9},npc::Medic::CaseKind::Wounded);
    const auto second=m.report({25,0,11},npc::Medic::CaseKind::Wounded);
    m.update(.2f);
    REQUIRE(m.open_case(first));
    REQUIRE(m.open_case(second));
    CHECK(m.waiting()==1);
    int completed=0;
    for (int i=0; i<1500 && completed<2; ++i) {
        m.update(.1f);
        completed+=int(m.take_done().size());
    }
    CHECK(completed==2);
}

TEST_CASE("live world resumes an ambulance on the same call", "[live][medic]") {
    npc::Medic a,b;
    for (auto* m:{&a,&b}) {
        REQUIRE(m->set_site(site()));
        m->set_roads(roads());
        m->set_ground([](float,float){return 0.f;});
        m->populate();
    }
    const auto id=a.report({800,0,14},npc::Medic::CaseKind::Dead);
    for (int i=0;i<180;++i) a.update(.1f);
    const auto saved=a.moving();
    REQUIRE(b.restore_moving(saved));
    CHECK(b.moving()==saved);
    REQUIRE(b.open_case(id));
    for (int i=0;i<4500 && b.open_case(id);++i) b.update(.1f);
    CHECK_FALSE(b.open_case(id));
}

TEST_CASE("ambulances follow the one-way hotel drive from the gate and back", "[medic][tower]") {
    using M = npc::Medic;
    const glm::vec3 origin(890,0,180);
    auto hospital = site();
    tower::add_ambulance_access(hospital,origin);
    auto streets = roads();
    auto& spur = streets[1].pts;
    spur.clear();
    for (int z=7; z<180; z+=5) spur.emplace_back(1200,0,z);
    for (int x=1200; x>=1000; x-=5) spur.emplace_back(x,0,180);
    npc::VehicleSpace space;
    M m;
    REQUIRE(m.set_site(hospital));
    m.set_roads(streets);
    m.set_ground([](float,float) { return .06f; });
    m.set_space(&space);
    m.populate();
    std::vector<M::Unit> us;
    const auto call = [&](float x,float z) {
        return m.report(origin+glm::vec3(x,.2f,z),M::CaseKind::Wounded);
    };
    SECTION("the lobby uses the kerb by the entrance and returns via the south ramp") {
        const auto id = call(-27,0);
        bool north=false, south=false, parked=false;
        float speed = 0.f;
        for (int i=0; i<5000; ++i) {
            m.update(.1f);
            m.units(us);
            for (const auto& u : us) {
                const auto p = u.pos-origin;
                if (p.x < -25.f || p.x > 109.f || std::abs(p.z)>74.f) continue;
                speed = std::max(speed,std::abs(u.speed));
                if (p.x>11.f && p.x<94.f) {
                    if (u.phase == M::Phase::Out) { REQUIRE(p.z < -60.f); north=true; }
                    if (u.phase == M::Phase::Home) { REQUIRE(p.z > 60.f); south=true; }
                }
                if (u.phase == M::Phase::Work && !parked) {
                    REQUIRE(north);
                    CHECK(glm::distance(p,glm::vec3(-27,.2f,0)) < 10.f);
                    CHECK(std::abs(p.z) > 4.f);
                    parked=true;
                }
            }
            if (parked && m.ready()==3) break;
        }
        REQUIRE(parked);
        CHECK(south);
        CHECK(speed <= 8.1f);
        CHECK_FALSE(m.open_case(id));
        CHECK(m.ready()==3);
    }
    SECTION("two responders reserve distinct bays and a third call waits") {
        call(-27,0); call(-33,0);
        const auto third = call(-43,-3);
        m.update(.2f);
        CHECK(m.ready()==1);
        CHECK(m.waiting()==1);
        CHECK(m.open_case(third));
        for (int i=0; i<7500 && (m.open_case(third) || m.ready()!=3); ++i) m.update(.1f);
        CHECK(m.take_done().size()==3);
        CHECK(m.ready()==3);
    }
    SECTION("a cancelled call still follows the perimeter out of the car park") {
        const auto id = call(-40,10);
        bool cancelled=false, left=false;
        for (int i=0; i<5000; ++i) {
            m.update(.1f);
            m.units(us);
            for (const auto& u:us) {
                const auto p = u.pos-origin;
                if (!cancelled && u.phase==M::Phase::Out && p.x>40 && p.x<60 && p.z<-60 && p.z>-70) {
                    m.cancel(id);
                    cancelled=true;
                }
                if (u.phase==M::Phase::Home && p.x>12 && p.x<92) {
                    REQUIRE(std::abs(p.z)>60.f);
                    if (p.z>60) left=true;
                }
            }
            if (cancelled && m.ready()==3) break;
        }
        CHECK(cancelled);
        CHECK(left);
        CHECK(m.take_done().empty());
        CHECK(m.ready()==3);
    }
    SECTION("a car park call uses its aisle and keeps the central walkway clear") {
        call(49,2);
        m.update(.2f);
        REQUIRE_FALSE(m.last_way().empty());
        const auto p=m.last_way().back()-origin;
        CHECK(std::abs(p.x-52.25f)<2.f);
        CHECK(p.z == 10.f);
    }
    SECTION("a queue before the gate does not send an ambulance into the exit lane") {
        const auto queue = npc::vs_key(npc::VSys::Commute,2);
        const auto red = npc::vs_key(npc::VSys::None,0xFFF002u);
        space.put(npc::vs_box(queue,{1040,0,178.6f},-1.5708f,2.4f,1.f));
        space.put(npc::vs_box(red,{1030,0,181.4f},1.5708f,.35f,1.3f,0.f,npc::kVsParked));
        const auto id = call(-27,0);
        int waiting=0;
        for (int i=0; i<3500 && m.open_case(id); ++i) {
            m.update(.1f);
            m.units(us);
            for (const auto& u:us) {
                if (u.phase!=M::Phase::Out || u.pos.x<1005 || u.pos.x>1070 || u.pos.z<165) continue;
                REQUIRE(u.pos.z<180.f);
                if (u.pos.x<1050 && ++waiting==100) space.drop(queue);
            }
        }
        CHECK(waiting>=100);
        CHECK_FALSE(m.open_case(id));
    }
}

TEST_CASE("only visible responders on foot map to the ambulance crew", "[medic]") {
    using M = npc::Medic;
    constexpr int first = npc::kMaxViews + 6;
    npc::View v{};
    v.kind = npc::Kind::Person;
    v.pose = npc::Pose::Work;
    v.look = uint8_t((uint8_t(npc::Dress::Medic) << 4) | 1);
    v.hidden = false;
    auto slot = [&](int id) { v.id = uint16_t(id); return M::crew_slot(v,first,M::kFleet); };
    CHECK(slot(first-1) == -1);
    CHECK(slot(first) == -1);
    CHECK(slot(first+1) == 0);
    CHECK(slot(first+2) == 1);
    CHECK(slot(first+3) == -1);
    CHECK(slot(first+3*M::kFleet-1) == 2*M::kFleet-1);
    CHECK(slot(first+3*M::kFleet+1) == -1);
    CHECK(slot(first+4) == 2);
    CHECK(M::crew_slot(v,first,1) == -1);
    v.hidden = true;
    CHECK(slot(first+1) == -1);
    v.hidden = false;
    v.kind = npc::Kind::Car;
    CHECK(slot(first+1) == -1);
    v.kind = npc::Kind::Person;
    v.look = 0;
    CHECK(slot(first+1) == -1);
}

TEST_CASE("a downed responder pauses treatment and transport until relief arrives", "[medic]") {
    using M = npc::Medic;
    M m;
    REQUIRE(m.set_site(site()));
    m.set_roads(roads());
    m.set_ground([](float,float) { return 0.f; });
    m.populate();
    CHECK_FALSE(m.crew_down(0,0));
    const auto id = m.report({800.f,0.f,14.f}, M::CaseKind::Wounded);
    std::vector<M::Unit> us;
    int k = -1;
    for (int i=0; i<3000 && k<0; ++i) {
        m.update(.1f);
        m.units(us);
        for (size_t j=0; j<us.size(); ++j)
            if (us[j].phase == M::Phase::Work && us[j].crew[0].pose == npc::Pose::Work) k = int(j);
    }
    REQUIRE(k >= 0);
    const auto before = m.moving();
    CHECK_FALSE(m.crew_down(-1,0));
    CHECK_FALSE(m.crew_down(k,2));
    REQUIRE(m.crew_down(k,0));
    CHECK_FALSE(m.crew_down(k,0));
    m.units(us);
    CHECK_FALSE(us[k].crew[0].shown);
    CHECK(us[k].crew[1].shown);
    M client;
    std::vector<uint8_t> wire;
    m.serialize(wire);
    REQUIRE(client.apply(wire.data(),wire.size()));
    client.units(us);
    CHECK_FALSE(us[k].crew[0].shown);
    CHECK(us[k].crew[1].shown);
    CHECK_FALSE(client.crew_down(k,1));

    REQUIRE(m.crew_down(k,1));
    const auto paused = m.moving();
    REQUIRE(m.restore_moving(before));
    m.units(us);
    CHECK(us[k].crew[0].shown);
    REQUIRE(m.restore_moving(paused));
    m.update(10.f);
    m.units(us);
    CHECK_FALSE(us[k].crew[0].shown);
    CHECK_FALSE(us[k].crew[1].shown);
    m.update(5.f);
    CHECK(m.open_case(id));
    CHECK(m.take_done().empty());
    bool ran = false;
    for (int i=0; i<900; ++i) {
        m.update(.1f);
        m.units(us);
        const auto& u = us[k];
        ran |= u.crew[0].shown && u.crew[0].pose == npc::Pose::Run;
        if (u.phase == M::Phase::CrewBack && u.stretcher.loaded) break;
    }
    CHECK(ran);
    REQUIRE(us[k].phase == M::Phase::CrewBack);
    REQUIRE(us[k].stretcher.loaded);
    const auto done = m.take_done();
    REQUIRE(done.size() == 1);
    CHECK(done[0].id == id);
    REQUIRE(m.crew_down(k,1));
    m.update(.5f);
    m.units(us);
    const auto stopped = us[k].stretcher.pos;
    CHECK(stopped.y == .25f);
    CHECK(us[k].crew[0].speed == 0.f);
    CHECK_FALSE(us[k].crew[1].shown);
    m.update(4.f);
    m.units(us);
    CHECK(us[k].stretcher.loaded);
    CHECK(us[k].stretcher.shown);
    CHECK(glm::distance(stopped,us[k].stretcher.pos) < .001f);
    for (int i=0; i<4000 && m.ready()!=3; ++i) m.update(.1f);
    CHECK(m.ready() == 3);
    CHECK(m.take_done().empty());
}

TEST_CASE("A stranded ambulance hands off one call and the next crew can finish it", "[recovery][medic]") {
    npc::VehicleSpace space;
    npc::Medic m;
    REQUIRE(m.set_site(site()));
    m.set_roads(roads());
    m.set_ground([](float,float){return 0.f;});
    m.set_space(&space);
    m.populate();
    m.update(.2f);
    const auto* parked=space.get(npc::vs_key(npc::VSys::Medic,1));
    REQUIRE(parked);
    CHECK((parked->flags & npc::kVsParked)!=0);
    space.set_eyes({{150,0,0}},{{0,0}});
    for (unsigned i=0;i<17;++i)
        space.put(npc::vs_box(npc::vs_key(npc::VSys::Traffic,i),
            {150,0,2.4f*float(i)-19.2f},1.57f,2.4f,1.15f));
    const auto id=m.report({600,0,12},npc::Medic::CaseKind::Wounded);
    REQUIRE(id>0);
    int first=-1,second=-1,pickups=0;
    std::vector<npc::Medic::Unit> units;
    for (int i=0;i<4500 && !pickups;++i) {
        m.update(.1f);
        m.units(units);
        for (int j=0;j<int(units.size());++j) {
            if (units[j].phase!=npc::Medic::Phase::Out) continue;
            if (first<0) first=j;
            if (j!=first && second<0) {
                second=j;
                REQUIRE(m.open_case(id));
                for (unsigned k=0;k<17;++k) space.drop(npc::vs_key(npc::VSys::Traffic,k));
            }
        }
        for (auto& event:m.take_done()) if (event.id==id) ++pickups;
    }
    REQUIRE(first>=0);
    CHECK(second>=0);
    CHECK(pickups==1);
    CHECK_FALSE(m.open_case(id));
}

TEST_CASE("An inaccessible patient releases the ambulance without a false pickup", "[recovery][medic]") {
    npc::Medic m;
    REQUIRE(m.set_site(site()));
    m.set_roads(roads());
    m.set_ground([](float,float){return 0.f;});
    m.populate();
    const auto id=m.report({800,0,14},npc::Medic::CaseKind::Dead);
    REQUIRE(id>0);
    bool approached=false;
    for (int i=0;i<6000;++i) {
        m.update(.1f);
        if (!approached) {
            std::vector<npc::Medic::Unit> units;
            m.units(units);
            for (const auto& u:units) if (u.phase==npc::Medic::Phase::CrewOut) {
                approached=true;
                m.move_case(id,{800,-25,14});
            }
        }
        if (!m.open_case(id) && m.ready()==3) break;
    }
    REQUIRE(approached);
    CHECK_FALSE(m.open_case(id));
    CHECK(m.take_done().empty());
    CHECK(m.ready()==3);
}

TEST_CASE("an ambulance fetches a body and is ready again", "[medic]") {
    npc::Medic m;
    REQUIRE(m.set_site(site()));
    m.set_roads(roads());
    m.set_ground([](float, float) { return 0.0f; });
    m.populate();
    REQUIRE(m.ready() == 3);
    const uint32_t id = m.report(glm::vec3(800.0f, 0.0f, 14.0f), npc::Medic::CaseKind::Dead);
    REQUIRE(id > 0);
    bool fetched = false, siren = false, crew_seen = false;
    float t_fetch = 0.0f, t_ready = -1.0f;
    std::vector<npc::Medic::Unit> us;
    for (int i = 0; i < 6000; ++i) {
        m.update(0.1f);
        m.units(us);
        for (const auto& u : us) {
            siren |= u.siren;
            crew_seen |= u.crew[0].shown && u.crew[1].shown;
            REQUIRE(std::isfinite(u.pos.x + u.pos.z + u.yaw));
        }
        for (const auto& d : m.take_done()) if (d.id == id) { fetched = true; t_fetch = float(i) * 0.1f; }
        if (fetched && m.ready() == 3) { t_ready = float(i) * 0.1f; break; }
    }
    CHECK(siren);
    CHECK(crew_seen);
    REQUIRE(fetched);
    CHECK(t_fetch > 30.0f);                  // (775 m away: it drives, they walk, they load)
    CHECK(t_fetch < 200.0f);
    REQUIRE(t_ready > t_fetch);
    CHECK_FALSE(m.open_case(id));
}

TEST_CASE("an ambulance taken by a player: another takes its case, a new one comes later", "[medic]") {
    npc::Medic m;
    REQUIRE(m.set_site(site()));
    m.set_roads(roads());
    m.set_ground([](float, float) { return 0.0f; });
    m.populate();
    REQUIRE(m.can_take(0));
    REQUIRE(m.take(0));
    CHECK_FALSE(m.can_take(0));
    CHECK(m.ready() == 2);
    std::vector<npc::Medic::Unit> us;
    m.update(0.1f); m.units(us);
    REQUIRE(us.size() == 3);
    CHECK(us[0].pos.y < -5000.0f);               // (out of the world: the game hides its view)
    const uint32_t id = m.report(glm::vec3(800.0f, 0.0f, 14.0f), npc::Medic::CaseKind::Dead);
    bool fetched = false;
    for (int i = 0; i < 4000 && !fetched; ++i) {
        m.update(0.1f);
        for (const auto& d : m.take_done()) if (d.id == id) fetched = true;
        m.units(us);
        CHECK(us[0].pos.y < -5000.0f);           // (the taken one never went)
    }
    CHECK(fetched);
    for (int i = 0; i < int(npc::Medic::kTakenFor * 10.0f) + 20; ++i) m.update(0.1f);
    m.units(us);
    CHECK(us[0].pos.y > -100.0f);                // (a new one stands in its bay)
    CHECK(m.can_take(0));
}

TEST_CASE("the others follow the authority's ambulances", "[medic]") {
    npc::Medic host, client;
    REQUIRE(host.set_site(site()));
    host.set_roads(roads());
    host.populate();
    host.report(glm::vec3(300.0f, 0.0f, 5.0f), npc::Medic::CaseKind::Dead);
    for (int i = 0; i < 300; ++i) host.update(0.1f);
    std::vector<uint8_t> wire;
    host.serialize(wire);
    REQUIRE(wire.size() > 100);
    REQUIRE(wire.size() < 1024);
    REQUIRE(client.apply(wire.data(), wire.size()));
    REQUIRE(client.replica());
    std::vector<npc::Medic::Unit> a, b;
    host.units(a); client.units(b);
    REQUIRE(a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i) {
        CHECK(std::abs(a[i].pos.x - b[i].pos.x) < 0.01f);
        CHECK(a[i].phase == b[i].phase);
    }
    // (a damaged state is refused)
    wire.resize(wire.size() / 2);
    CHECK_FALSE(client.apply(wire.data(), wire.size()));
}

// THE VERGE (medic.cpp drive_step): a queue that stands cannot make way, and the cars the other way
// stand at the wreck too.
TEST_CASE("an ambulance held up by a standing queue goes round it over the verge", "[medic]") {
    using npc::VBox;
    auto run = [](bool bank_right, bool solid_right, float* worst_gap, float* max_out, float* min_out) {
        npc::Medic m;
        npc::VehicleSpace space;
        REQUIRE(m.set_site(site()));
        m.set_roads(roads());
        // (level ground - or a bank dropping away right of the road: south of its edge)
        m.set_ground([bank_right](float, float z) { return bank_right && z > 5.6f ? -4.0f : 0.0f; });
        if (solid_right) m.set_solid([](glm::vec3 p, float r) { return std::abs(p.x - 700.0f) < 2.0f + r && p.z > 5.0f; });      // (a wall across the right verge at x = 700)
        m.set_space(&space);
        m.populate();
        // The wreck's place, 800 m east; a queue of ten standing in the eastbound lane (z = +1.9) from x = 690
        // back, and another of ten in the westbound lane beside it: no room in the middle, none in the other lane.
        std::vector<VBox> jam;
        for (int k = 0; k < 10; ++k) {
            jam.push_back(npc::vs_box(npc::vs_key(npc::VSys::Traffic, uint32_t(k)), glm::vec3(690.0f - 7.0f * float(k), 0.0f, 1.9f), 1.5707963f, 2.3f, 0.95f, 0.0f));
            jam.push_back(npc::vs_box(npc::vs_key(npc::VSys::Traffic, uint32_t(100 + k)), glm::vec3(640.0f + 7.0f * float(k), 0.0f, -1.9f), -1.5707963f, 2.3f, 0.95f, 0.0f));
        }
        for (const VBox& b : jam) space.put(b);
        const uint32_t id = m.report(glm::vec3(760.0f, 0.0f, 6.0f), npc::Medic::CaseKind::Dead);
        REQUIRE(id > 0);
        bool fetched = false;
        std::vector<npc::Medic::Unit> us;
        *worst_gap = 1e9f; *max_out = -1e9f; *min_out = 1e9f;
        float t = 0.0f;
        for (int i = 0; i < 4000 && !fetched; ++i) {
            m.update(0.1f);
            t += 0.1f;
            m.units(us);
            for (const auto& u : us) {
                if (!u.siren || u.pos.x < 600.0f) continue;
                const VBox me = npc::vs_box(1u, u.pos, u.yaw, 2.70f, 1.02f);
                for (const VBox& b : jam) *worst_gap = std::min(*worst_gap, npc::vs_gap(me, b));
                *max_out = std::max(*max_out, u.pos.z);
                *min_out = std::min(*min_out, u.pos.z);
            }
            for (const auto& d : m.take_done()) if (d.id == id) fetched = true;
        }
        return fetched ? t : -1.0f;
    };
    float gap = 0.0f, zmax = 0.0f, zmin = 0.0f;
    // Level verges: round the queue on its own side, and the body is fetched.
    const float t0 = run(false, false, &gap, &zmax, &zmin);
    CHECK(t0 > 0.0f);
    CHECK(t0 < 260.0f);
    CHECK(gap > 0.0f);                       // never into anybody
    CHECK(zmax > 5.5f);                      // it was off the asphalt (the road's edge: 5.5 m), on the right
    // A bank on its own side: the far verge.
    const float t1 = run(true, false, &gap, &zmax, &zmin);
    CHECK(t1 > 0.0f);
    CHECK(gap > 0.0f);
    CHECK(zmax < 5.5f);                      // never over the bank
    CHECK(zmin < -5.5f);                     // ... but out on the other side
    // Something standing across its own verge: not through it.
    const float t2 = run(false, true, &gap, &zmax, &zmin);
    CHECK(gap > 0.0f);
    CHECK(t2 > 0.0f);
}
