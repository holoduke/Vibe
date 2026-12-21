// The road works (npc/works.h): the job queue, and a team's whole story at a hole in a road.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "npc/works.h"
#include "npc/vehicle_space.h"

using namespace vibe;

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
void depot(npc::Works& w, npc::VehicleSpace& space, int teams) {
    npc::WorksSite s;
    for (int k = 0; k < 6; ++k) s.bays.push_back(glm::vec4(20.0f - 6.0f * float(k), 0.0f, 318.0f, 0.0f));
    s.gate = glm::vec3(38.0f, 0.0f, 300.0f);
    s.road = glm::vec3(52.0f, 0.0f, 300.0f);
    s.yard = glm::vec4(-40.0f, 270.0f, 38.0f, 330.0f);
    REQUIRE(w.set_site(s));
    std::vector<npc::RoadGraph::LineIn> lines(2);
    for (float z = -200.0f; z <= 1600.0f; z += 25.0f) lines[0].pts.push_back(glm::vec3(100.0f, 0.0f, z));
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
        for (const npc::Works::Unit& x : u) {
            st.phases[int(x.phase)] = true;
            ready = ready && x.phase == npc::Works::Phase::Ready;
            int n = 0; for (int c = 0; c < npc::Works::kCones; ++c) n += (x.cones >> c) & 1;
            st.cones_most = std::max(st.cones_most, n);
            if (x.phase == npc::Works::Phase::Tip) st.tail_gap = std::min(st.tail_gap, glm::distance(glm::vec2(x.car[0].pos.x, x.car[0].pos.z), glm::vec2(x.hole.x, x.hole.z)) - x.radius - 3.2f);
        }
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
    space.drop(signal);
    CHECK(run(w, space, { { 7u, hole } }, 400.0f).repaired == 1);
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
