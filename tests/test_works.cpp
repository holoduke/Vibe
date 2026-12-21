// The road works (npc/works.h): the job queue, and a team's whole story at a hole in a road.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "npc/works.h"
#include "npc/vehicle_space.h"
#include "engine/vk_engine/people/works_board.h"

using namespace vibe;

TEST_CASE("The amber lights run in from both ends of a road repair", "[works][signs]") {
    using works_board::cone_light;
    for (int first : {4, 9}) {
        CHECK(cone_light(first, 0.) > .99f);
        CHECK(cone_light(first, 1.3) > .99f);
        CHECK(cone_light(first, .65) < .1f);
    }
    CHECK(cone_light(0, .165) > cone_light(4, .165));
    CHECK(cone_light(8, .165) > cone_light(9, .165));
    CHECK(cone_light(3, .66) > .99f);
    CHECK(cone_light(5, .66) > .99f);
    CHECK(cone_light(npc::Works::kCones, .0) == 0.f);
    std::vector<game::MeshGroup> groups;
    groups.push_back({"c_base", {}});
    works_board::add_cone_lamp(groups);
    REQUIRE(groups.size() == 2);
    CHECK(groups.back().name == "c_lamp");
    CHECK_FALSE(groups.back().mesh.idx.empty());
    for (auto& vertex : groups.back().mesh.verts) {
        CHECK(vertex.p.y > .75f);
        CHECK(vertex.p.y < .95f);
    }
}

TEST_CASE("a wide repair keeps both approaches clear until the last roller pass", "[works][traffic]") {
    using W = npc::Works;
    CHECK(W::hold_entries(W::Phase::Turn, 1.5f));
    CHECK_FALSE(W::hold_entries(W::Phase::Back, 1.5f));
    CHECK(W::hold_entries(W::Phase::Roll, 3.f));
    CHECK_FALSE(W::hold_entries(W::Phase::Clear, 4.6f));
    CHECK_FALSE(W::hold_entries(W::Phase::Home, 4.6f));
}

TEST_CASE("Roadworks approach speeds account for both directions, grade and clearance", "[works][traffic]") {
    using namespace npc;
    VehicleSpace space;
    const auto key=vs_key(VSys::Works,2);
    auto speed=[&](float x,float z,float yaw=3.14159265f,float extra_height=0.f,float desire=24.f) {
        return space.approach_speed(vs_box(vs_key(VSys::Traffic,1),{x,10.f+.04f*z+extra_height,z},yaw,2.f,1.f,12.f),desire);
    };
    REQUIRE_FALSE(space.has_slow_zones());
    space.set_slow_zone(key,{0,10,0},{0,14,100},30.f/3.6f);
    CHECK(speed(0,-95)>speed(0,-35));
    CHECK(speed(0,-35)>speed(0,0));
    CHECK(speed(0,-95)<24.f);
    CHECK(speed(0,50)==30.f/3.6f);
    CHECK(speed(4,110,0.f)<10.f);
    CHECK(speed(4,110)==24.f);
    CHECK(speed(0,-20,0.f)==24.f);
    CHECK(speed(0,50,1.5707963f)==24.f);
    CHECK(speed(12,50)==24.f);
    CHECK(speed(0,50,0.f,6.f)==24.f);
    CHECK(speed(0,50,0.f,0.f,0.f)==0.f);
    space.set_slow_zone(key,{0,10,0},{0,14,100},30.f/3.6f,true);
    CHECK(speed(0,-95) > speed(0,-35));
    CHECK(speed(0,-24) == 0.f);
    CHECK(speed(4,124,0.f) == 0.f);
    CHECK(speed(0,-22,3.14159265f,0.f,2.f) == 0.f);
    CHECK(speed(0,8) == 30.f/3.6f);
    CHECK(speed(0,92,0.f) == 30.f/3.6f);
    CHECK(speed(0,-24,0.f) == 24.f);
    space.set_slow_zone(key,{0,10,0},{0,14,100},30.f/3.6f);
    CHECK(speed(0,-24) > 0.f);
    const auto second=vs_key(VSys::Works,6);
    space.set_slow_zone(second,{0,10,0},{0,14,100},5.f);
    CHECK(speed(0,50)==5.f);
    space.remove_slow_zone(second);
    CHECK(speed(0,50)==30.f/3.6f);
    space.set_slow_zone(key,{50,10,0},{50,14,100},6.f);
    CHECK(speed(0,50)==24.f);
    CHECK(speed(50,50)==6.f);
    space.drop_system(VSys::Works);
    CHECK_FALSE(space.has_slow_zones());
    space.set_slow_zone(key,{0,10,0},{0,14,100},6.f);
    space.clear();
    CHECK_FALSE(space.has_slow_zones());
}

TEST_CASE("the works' queue: a highway before a lane, a long queue before a short one, the older first", "[works][queue]") {
    npc::WorksQueue q;
    const uint32_t lane = q.report(glm::vec3(0.0f, 0.0f, 0.0f), 4.0f, 1);
    const uint32_t side = q.report(glm::vec3(500.0f, 0.0f, 0.0f), 4.0f, 2);
    const uint32_t hw_a = q.report(glm::vec3(1000.0f, 0.0f, 0.0f), 4.0f, 3);
    q.tick(30.0f);
    const uint32_t hw_b = q.report(glm::vec3(2000.0f, 0.0f, 0.0f), 4.0f, 3);
    REQUIRE((lane && side && hw_a && hw_b));
    REQUIRE(q.waiting() == 4);
    // the older highway job first
    REQUIRE(q.next(glm::vec3(0.0f))->id == hw_a);
    // ... unless more traffic waits at the other (2 vehicles = 40 s)
    q.set_queue(hw_b, 2);
    REQUIRE(q.next(glm::vec3(0.0f))->id == hw_b);
    q.assign(hw_b, 0);
    REQUIRE(q.next(glm::vec3(0.0f))->id == hw_a);
    q.assign(hw_a, 1);
    REQUIRE(q.next(glm::vec3(0.0f))->id == side);
    // a job nobody could reach is held back, then comes again
    q.put_back(hw_a, 60.0f);
    REQUIRE(q.next(glm::vec3(0.0f))->id == side);
    q.tick(61.0f);
    REQUIRE(q.next(glm::vec3(0.0f))->id == hw_a);
    // a second report of the same place is the same job, and takes the bigger hole
    REQUIRE(q.report(glm::vec3(3.0f, 0.0f, 2.0f), 6.0f, 1) == lane);
    REQUIRE(q.find(lane)->radius == 6.0f);
    q.done(hw_b); q.drop(side);
    REQUIRE(q.open() == 2);
    // equal jobs: the nearer one
    npc::WorksQueue e;
    const uint32_t far_j = e.report(glm::vec3(900.0f, 0.0f, 0.0f), 4.0f, 2), near_j = e.report(glm::vec3(100.0f, 0.0f, 0.0f), 4.0f, 2);
    (void)far_j;
    REQUIRE(e.next(glm::vec3(0.0f))->id == near_j);
}

namespace {
// A road north-south at x = 100, a side road west from it at z = 300 to the depot's gate at x = 38; the yard beyond.
void depot(npc::Works& w, npc::VehicleSpace& space, int teams, bool bend = false) {
    npc::WorksSite s;
    for (int k = 0; k < 6; ++k) s.bays.push_back(glm::vec4(20.0f - 6.0f * float(k), 0.0f, 318.0f, 0.0f));
    s.gate = glm::vec3(38.0f, 0.0f, 300.0f);
    s.road = glm::vec3(52.0f, 0.0f, 300.0f);
    s.yard = glm::vec4(-40.0f, 270.0f, 38.0f, 330.0f);
    REQUIRE(w.set_site(s));
    std::vector<npc::RoadGraph::LineIn> lines(2);
    for (float z = -200.f; z <= 1600.f; z += 25.f) {
        const float x = 100.f + (bend ? .5f * std::max(0.f, z - 750.f) : 0.f);
        lines[0].pts.push_back(glm::vec3(x, 0.f, z));
    }
    lines[0].lane = 1.9f; lines[0].half_w = 5.5f;
    for (float x = 93.0f; x >= 40.0f; x -= 5.0f) lines[1].pts.push_back(glm::vec3(x, 0.0f, 300.0f));
    lines[1].lane = 1.5f; lines[1].half_w = 3.0f;
    w.set_roads(lines);
    w.set_space(&space);
    w.set_pace(4.0f);
    w.populate(teams);
}
struct Story { int fill_steps = 0, repaired = 0, overlaps = 0; float seconds = 0.0f; bool phases[int(npc::Works::Phase::kCount)] = {}; float tail_gap = 1e9f; int cones_most = 0; };
// Runs until every team is back in its bays (or `limit` seconds). The test plays the game's part: the hole is a
// hazard in the space until its fill is level.
Story run(npc::Works& w, npc::VehicleSpace& space, std::vector<std::pair<uint32_t, glm::vec3>> holes, float limit) {
    Story st;
    for (auto& h : holes) space.put(npc::vs_box(npc::vs_key(npc::VSys::Hazard, h.first), h.second, 0.0f, 3.4f, 3.4f, 0.0f, npc::kVsParked));      // (the bowl inside the rim: the crew rakes from the rim)
    std::vector<npc::Works::Unit> u;
    bool out = false;
    for (float t = 0.0f; t < limit; t += 0.1f) {
        w.update(0.1f);
        for (const npc::Works::Event& e : w.take_events()) {
            if (e.what == npc::Works::Event::FillStep) ++st.fill_steps;
            else { ++st.repaired; space.drop(npc::vs_key(npc::VSys::Hazard, e.hole)); }      // (a hazard to the traffic until the roller is done)
        }
        w.units(u);
        bool ready = true;
        bool working = false, arriving = false;
        for (const npc::Works::Unit& x : u) {
            arriving |= x.phase == npc::Works::Phase::Out;
            working |= x.job && x.phase >= npc::Works::Phase::Cones && x.phase <= npc::Works::Phase::Clear;
            st.phases[int(x.phase)] = true;
            ready = ready && x.phase == npc::Works::Phase::Ready;
            int n = 0; for (int c = 0; c < npc::Works::kCones; ++c) n += (x.cones >> c) & 1;
            st.cones_most = std::max(st.cones_most, n);
            if (x.phase == npc::Works::Phase::Tip) st.tail_gap = std::min(st.tail_gap, glm::distance(glm::vec2(x.car[0].pos.x, x.car[0].pos.z), glm::vec2(x.hole.x, x.hole.z)) - x.radius - 3.2f);
        }
        // The rendered vehicle positions interpolate across the final
        // approach. Check the exact lifetime from cone setup to departure.
        if (working || !arriving) REQUIRE(space.has_slow_zones() == working);
        if (!ready) out = true;
        std::vector<std::pair<uint32_t, uint32_t>> pairs;
        space.overlaps(&pairs);
        // (somebody on foot at a hole's rim, or beside a cone, is in nothing: vehicles in anything are what counts)
        pairs.erase(std::remove_if(pairs.begin(), pairs.end(), [](const std::pair<uint32_t, uint32_t>& pr) { const npc::VSys a = npc::vs_sys(pr.first), b = npc::vs_sys(pr.second);
            if ((a == npc::VSys::Hazard && b == npc::VSys::Works) || (a == npc::VSys::Works && b == npc::VSys::Hazard)) return true;      // (the roller on its own hole, filled level)
            return a == npc::VSys::People || b == npc::VSys::People; }), pairs.end());
        const int ov = int(pairs.size());
        if (ov > st.overlaps) for (const auto& pr : pairs) std::printf("overlap at %.1f s: %s / %s\n", double(t), npc::VehicleSpace::name(pr.first).c_str(), npc::VehicleSpace::name(pr.second).c_str());
        st.overlaps = std::max(st.overlaps, ov);
        st.seconds = t;
        if (out && ready && w.queue().open() == 0) break;
    }
    return st;
}
}  // namespace

TEST_CASE("the cone taper follows the approach road before a bend", "[works][pass]") {
    using namespace npc;
    Works w; VehicleSpace space;
    depot(w, space, 1, true);
    REQUIRE(w.report({123.3f, 0.f, 800.85f}, 4.6f, 3, 7) != 0);
    std::vector<Works::Unit> units;
    bool held = false;
    for (int step = 0; step < 2400; ++step) {
        w.update(.1f);
        w.units(units);
        const auto& u = units[0];
        if (u.phase == Works::Phase::Out && space.has_slow_zones()) held = true;
        if (u.phase == Works::Phase::Turn) break;
    }
    INFO(w.take_log());
    REQUIRE(held);
    REQUIRE(units[0].phase == Works::Phase::Turn);
    REQUIRE((units[0].cones & 31u) == 31u);
    const auto* cone = units[0].cone;
    // At the approach the road is still straight with its centre at x=100.
    CHECK(std::abs(cone[4].x - 95.5f) < .6f);
    CHECK(std::abs(cone[3].x - 99.8f) < .6f);
    CHECK(cone[4].z < cone[0].z);
    CHECK(cone[0].z < cone[3].z);
    CHECK(cone[3].z < 750.f);
    w.populate(0);
    CHECK_FALSE(space.has_slow_zones());
}

TEST_CASE("live world keeps the crew and job together on the road", "[live][works]") {
    npc::Works a,b;
    npc::VehicleSpace spaceA,spaceB;
    depot(a,spaceA,1);
    depot(b,spaceB,1);
    REQUIRE(a.report({98.1f,0.f,800.f},4.6f,3,7)!=0);
    for (int i=0;i<200;++i) a.update(.1f);
    const auto saved=a.moving();
    REQUIRE(b.restore_moving(saved));
    CHECK(b.moving()==saved);
    for (int i=0;i<120;++i) b.update(.1f);
    CHECK(b.moving()!=saved);
}

TEST_CASE("road works hold behind a red light even when the opposing lane is empty", "[works][pass]") {
    npc::Works w; npc::VehicleSpace space;
    depot(w, space, 1);
    const glm::vec3 hole(98.1f, 0.0f, 800.0f);
    REQUIRE(w.report(hole, 4.6f, 3, 7) != 0);
    const uint32_t signal = npc::vs_key(npc::VSys::None, 0xFFF007u);
    space.put(npc::vs_box(signal, {98.1f, 0.0f, 530.0f}, 0.0f, 0.2f, 0.5f, 0.0f, npc::kVsParked));
    std::vector<npc::Works::Unit> units;
    float front = 0.0f;
    for (int step = 0; step < 650; ++step) {
        w.update(0.1f);
        w.units(units);
        for (const auto& car : units[0].car) front = std::max(front, car.pos.z);
    }
    CHECK(front > 520.0f);
    CHECK(front < 530.0f);
    const auto& line = units[0].car;
    CHECK(line[npc::Works::Tipper].pos.z > line[npc::Works::Roller].pos.z);
    CHECK(line[npc::Works::Tipper].pos.z > line[npc::Works::Van].pos.z);
    space.drop(signal);
    const auto story = run(w, space, { { 7u, hole } }, 800.f);
    CHECK(story.repaired == 1);
    w.units(units);
    INFO(w.take_log());
    INFO(w.describe());
    CHECK(units[0].phase == npc::Works::Phase::Ready);
    CHECK(w.gave_up() == 0);
}

TEST_CASE("the pickup queues behind the roller on the last junction out of the depot", "[works][pass]") {
    using namespace npc;
    Works w; VehicleSpace space;
    depot(w, space, 1);
    const glm::vec3 hole(98.1f, 0.f, 390.f);
    REQUIRE(w.report(hole, 4.6f, 3, 7) != 0);
    const auto signal = vs_key(VSys::None, 0xFFF007u);
    space.put(vs_box(signal, {79.f, 0.f, 301.5f}, 1.5707963f, .2f, .75f, 0.f, kVsParked));
    for (int step = 0; step < 500; ++step) w.update(.1f);
    std::vector<Works::Unit> units;
    w.units(units);
    const auto& line = units[0].car;
    INFO(w.describe());
    CHECK(line[Works::Tipper].pos.x > 70.f);
    CHECK(line[Works::Tipper].pos.x < 79.f);
    CHECK(line[Works::Tipper].pos.x > line[Works::Roller].pos.x);
    CHECK(line[Works::Roller].pos.x > line[Works::Van].pos.x);
    space.drop(signal);
    const auto story = run(w, space, {{7u, hole}}, 600.f);
    INFO(w.take_log());
    CHECK(story.repaired == 1);
    CHECK(w.gave_up() == 0);
}

TEST_CASE("a delayed pickup has room to turn before the roller leaves the patch", "[works][pass]") {
    using namespace npc;
    Works w; VehicleSpace space;
    depot(w, space, 1);
    REQUIRE(w.report({98.1f, 0.f, 800.f}, 4.6f, 3, 7) != 0);
    std::vector<Works::Unit> units;
    for (int step = 0; step < 4500; ++step) {
        w.update(.1f);
        w.units(units);
        if (units[0].phase == Works::Phase::Home) break;
    }
    REQUIRE(units[0].phase == Works::Phase::Home);
    const auto van = units[0].car[Works::Van].pos;
    const auto roller = units[0].car[Works::Roller].pos;
    const auto queue = vs_key(VSys::Commute, 87);
    // The pickup pulls forwards into the cleared lane before turning.
    space.put(vs_box(queue, van + glm::vec3(3.f, 0.f, 22.f), 0.f, 2.4f, 1.f, 0.f));
    for (int step = 0; step < 320; ++step) w.update(.1f);
    w.units(units);
    CHECK(units[0].car[Works::Van].pos.z > van.z + 12.f);
    CHECK(glm::distance(roller, units[0].car[Works::Roller].pos) < .1f);
    space.drop(queue);
    run(w, space, {}, 600.f);
    w.units(units);
    INFO(w.take_log());
    CHECK(units[0].phase == Works::Phase::Ready);
    CHECK(w.gave_up() == 0);
}

TEST_CASE("a tipper stays in its clear lane beside a stopped oncoming queue", "[works][pass]") {
    using namespace npc;
    Works w; VehicleSpace space;
    depot(w, space, 1);
    const glm::vec3 hole(98.1f, 0.f, 800.f);
    REQUIRE(w.report(hole, 4.6f, 3, 7) != 0);
    for (unsigned i = 0; i < 3; ++i)
        space.put(vs_box(vs_key(VSys::Commute, 100+i), {101.75f, 0.f, 746.f + 7.f*i}, 0.f, 2.4f, 1.f, 0.f));
    std::vector<Works::Unit> units;
    for (int step = 0; step < 1300; ++step) {
        w.update(.1f);
        w.units(units);
        const auto& truck = units[0].car[Works::Tipper];
        if (truck.pos.z > 740.f && truck.pos.z < 762.f)
            REQUIRE(truck.pos.x < 99.25f);
        if (units[0].phase == Works::Phase::Cones) break;
    }
    INFO(w.take_log());
    REQUIRE(units[0].phase == Works::Phase::Cones);
    CHECK(units[0].car[Works::Tipper].pos.z > 767.f);
    CHECK(w.gave_up() == 0);
}

TEST_CASE("a queue at the tipper's parking spot does not delay setting out cones", "[works][pass]") {
    npc::Works w; npc::VehicleSpace space;
    depot(w, space, 1);
    const glm::vec3 hole(98.1f, 0.0f, 800.0f);
    REQUIRE(w.report(hole, 4.6f, 3, 7) != 0);
    const auto car = npc::vs_key(npc::VSys::Player, 77);
    space.put(npc::vs_box(car, {98.1f, 0.0f, 771.4f}, 0.0f, 2.3f, 1.0f, 0.0f, npc::kVsParked));
    std::vector<npc::Works::Unit> units;
    for (int step = 0; step < 1300; ++step) {
        w.update(0.1f);
        w.units(units);
        if (units[0].phase == npc::Works::Phase::Cones) break;
    }
    INFO(w.take_log());
    REQUIRE(units[0].phase == npc::Works::Phase::Cones);
    const auto& tipper = units[0].car[npc::Works::Tipper];
    CHECK(tipper.pos.z < 766.0f);
    CHECK(tipper.pos.z > 759.4f);
    CHECK(w.gave_up() == 0);
    space.drop(car);
    CHECK(run(w, space, { { 7u, hole } }, 400.0f).repaired == 1);
}

TEST_CASE("road works reach the repair through two rows of yielding cars", "[works][pass]") {
    npc::Works w; npc::VehicleSpace space;
    depot(w, space, 1);
    const glm::vec3 hole(98.1f, 0.0f, 800.0f);
    REQUIRE(w.report(hole, 4.6f, 3, 7) != 0);
    for (int i = 0; i < 6; ++i) {
        const float side = (i & 1) ? 1.0f : -1.0f;
        const glm::vec3 p(100.0f + 3.2f * side, 0.0f, 530.0f + 7.0f * float(i / 2));
        space.put(npc::vs_box(npc::vs_key(npc::VSys::Commute, uint32_t(i)), p,
            side > 0.0f ? 0.0f : 3.141593f, 2.3f, 0.96f, 0.0f));
    }
    const Story st = run(w, space, { { 7u, hole } }, 400.0f);
    INFO(w.take_log());
    CHECK(st.overlaps == 0);
    CHECK(st.repaired == 1);
    CHECK(st.cones_most == 10);
    CHECK(w.gave_up() == 0);
}

TEST_CASE("a works team: out, cones, the tipper backs up and tips, raked, rolled, cones in, the road open, home", "[works]") {
    npc::Works w; npc::VehicleSpace space;
    depot(w, space, 1);
    const glm::vec3 hole(98.1f, 0.0f, 800.0f);         // in the southbound lane, 500 m down the road
    const uint32_t job = w.report(hole, 4.6f, 3, 7);
    REQUIRE(job != 0);
    space.close_lane(glm::vec2(98.1f, 780.0f), glm::vec2(0.0f, 1.0f), 2);
    const Story st = run(w, space, { { 7u, hole } }, 3000.0f);
    INFO(w.take_log());
    INFO(w.describe());
    INFO("seconds " << st.seconds << ", tail gap " << st.tail_gap);
    CHECK(st.repaired == 1);
    CHECK(st.fill_steps == npc::Works::kFillSteps);
    for (int p = 0; p < int(npc::Works::Phase::kCount); ++p) CHECK(st.phases[p]);
    CHECK(st.cones_most == 10);
    CHECK(st.overlaps == 0);                            // (nothing in anything, ever)
    CHECK(st.tail_gap < 3.0f);                          // (its tail at the hole's edge when it tips)
    CHECK(st.tail_gap > 0.0f);
    CHECK(w.gave_up() == 0);
    CHECK(space.closures().empty());                    // (the lane somebody had closed there is open again)
    CHECK(w.repaired() == 1);
    std::vector<npc::Works::Patch> ps; w.patches(ps);
    REQUIRE(ps.size() == 1);
    CHECK(glm::distance(ps[0].pos, hole) < 0.1f);
    // everybody back in his bay, the tipper loaded again, no cone left, nobody on foot
    std::vector<npc::Works::Unit> u; w.units(u);
    REQUIRE(u.size() == 1);
    CHECK(u[0].phase == npc::Works::Phase::Ready);
    for (int v = 0; v < npc::Works::kVehicles; ++v) {
        CHECK(u[0].car[v].parked);
        CHECK(glm::distance(u[0].car[v].pos, glm::vec3(20.0f - 6.0f * float(v), 0.0f, 318.0f)) < 0.6f);
    }
    CHECK(u[0].cones == 0);
    for (const auto& p : u[0].crew) CHECK(!p.shown);
}

TEST_CASE("Idle road crews and their vehicles arrive even with unused cone slots from an earlier host", "[works][netint]") {
    npc::VehicleSpace space;
    npc::Works host, client;
    depot(host,space,2);
    std::vector<uint8_t> bytes;
    host.serialize(bytes);
    REQUIRE(client.apply(bytes.data(),bytes.size()));
    REQUIRE(bytes[2]==2);
    // W header, phase, job, hole, radius, fill, cone mask.
    constexpr size_t mask=4+1+4+12+4+1, first=mask+2;
    REQUIRE(bytes.size()>first+12*npc::Works::kCones);
    CHECK(bytes[mask]==0);
    for (size_t i=first;i<first+12*npc::Works::kCones;++i) CHECK(bytes[i]==0);
    std::fill_n(bytes.begin()+first,12,0xff);
    REQUIRE(client.apply(bytes.data(),bytes.size()));
    client.update(1.f);
    std::vector<npc::Works::Unit> units;
    client.units(units);
    REQUIRE(units.size()==2);
    CHECK(units[0].cone[0]==glm::vec3(0));
    CHECK_FALSE(client.apply(bytes.data(),first+8));
    bytes[mask]=1;
    CHECK_FALSE(client.apply(bytes.data(),bytes.size()));
}

TEST_CASE("the works: a second job is done after the first without going home; what a client is sent holds it all", "[works]") {
    npc::Works w; npc::VehicleSpace space;
    depot(w, space, 1);
    const glm::vec3 h1(98.1f, 0.0f, 700.0f), h2(98.1f, 0.0f, 1100.0f);
    REQUIRE(w.report(h1, 4.0f, 3, 1) != 0);
    REQUIRE(w.report(h2, 4.0f, 3, 2) != 0);
    // a copy on another machine, fed what the authority sends
    npc::Works copy;
    std::vector<uint8_t> m;
    for (int i = 0; i < 600; ++i) w.update(0.1f);
    w.serialize(m);
    REQUIRE(!m.empty());
    REQUIRE(copy.apply(m.data(), m.size()));
    REQUIRE(copy.replica());
    std::vector<npc::Works::Unit> a, b;
    w.units(a); copy.update(1.0f); copy.units(b);
    REQUIRE(b.size() == a.size());
    CHECK(b[0].phase == a[0].phase);
    CHECK(b[0].job == a[0].job);
    for (int v = 0; v < npc::Works::kVehicles; ++v) CHECK(glm::distance(a[0].car[v].pos, b[0].car[v].pos) < 2.0f);
    CHECK(!copy.apply(m.data(), m.size() - 3));         // (a damaged block is refused)
    const Story st = run(w, space, { { 1u, h1 }, { 2u, h2 } }, 6000.0f);
    INFO(w.take_log());
    INFO(w.describe());
    CHECK(st.repaired == 2);
    CHECK(st.overlaps == 0);
    CHECK(w.gave_up() == 0);
    CHECK(w.queue().open() == 0);
}
