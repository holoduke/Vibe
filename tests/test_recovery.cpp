// The owner's list of 2026-12-05 (npc/works.h recovery trucks, works vehicles passing a queue, engine/car_engine.h,
// npc/car_kinds.h jeeps and the recovery truck's look, npc/npc.h desk_aim).
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include <fstream>
#include "home_level.h"
#include "engine/highway_roadnet.h"
#include "engine/service_sites.h"
#include "engine/salvage_yard.h"
#include "engine/water_course.h"
#include "engine/world_places.h"

#include "engine/car_engine.h"
#include "npc/car_kinds.h"
#include "npc/car_ride.h"
#include "npc/npc.h"
#include "npc/works.h"
#include "npc/vehicle_space.h"

using namespace vibe;

namespace {
float engine_at(float kmh, float tough = 1.0f) { const float c = car_engine::crush_of(kmh / 3.6f, tough); return car_engine::health(c, c); }
}  // namespace

TEST_CASE("the engine: a 30 km/h hit leaves it running, a 60 km/h one stops it or leaves it rough", "[car_engine]") {
    for (float k = 0.0f; k <= 100.0f; k += 5.0f) std::printf("engine after a %3.0f km/h front hit: %3.0f %%\n", double(k), double(100.0f * engine_at(k)));
    CHECK(engine_at(30.0f) > car_engine::kSmoke);             // (runs, not even smoking)
    CHECK(engine_at(40.0f) > car_engine::kSmoke);
    CHECK(engine_at(45.0f) > car_engine::kDead);
    CHECK(engine_at(50.0f) > car_engine::kDead);
    CHECK(engine_at(60.0f) < 0.3f);                           // (stopped, or rough)
    CHECK(engine_at(90.0f) < car_engine::kDead);
    // two hits of 30 km/h in the same place: running, smoking
    const float two = 2.0f * car_engine::crush_of(30.0f / 3.6f);
    CHECK(car_engine::health(two, two) > car_engine::kDead);
    // never better for a harder hit
    for (float k = 5.0f; k <= 100.0f; k += 5.0f) CHECK(engine_at(k) <= engine_at(k - 5.0f) + 1e-6f);
    // the jeep is tougher: 60 km/h and it runs
    CHECK(engine_at(60.0f, 1.4f) > car_engine::kDead);
}

TEST_CASE("the jeeps are a third of the SUVs; the recovery truck's look is its own", "[car_kinds]") {
    int suv = 0, jeep = 0, tow = 0;
    for (int look = 0; look < 21 * npc::kCarKinds; ++look) {
        const uint8_t l = uint8_t(look);
        const int show = npc::car_show_kind(l);
        CHECK(npc::car_wire_kind(show) == npc::car_kind(l));      // (on the wire it is what the NPC engine knows)
        suv += npc::car_kind(l) == npc::kSuv;
        jeep += show == npc::kJeep;
        tow += show == npc::kTow;
        // the traffic never makes a recovery truck out of a look
        CHECK(npc::car_show_kind(npc::car_look(npc::kTruck, l)) != npc::kTow);
        if (npc::car_kind(l) == npc::kSuv) { CHECK(npc::car_show_kind(npc::car_look_jeep(l)) == npc::kJeep); CHECK(npc::car_kind(npc::car_look_jeep(l)) == npc::kSuv); }
    }
    CHECK(jeep * 3 == suv);
    CHECK(tow == 1);
    CHECK(npc::car_show_kind(npc::kTowLook) == npc::kTow);
    CHECK(npc::car_kind(npc::kTowLook) == npc::kTruck);
}

TEST_CASE("a man at a desk: his hands on its top before him", "[npc][desk]") {
    const glm::vec3 seat(10.0f, 0.45f, 20.0f);
    for (float yaw : { 0.0f, 1.2f, -2.5f }) {
        const glm::vec3 a = npc::desk_aim(seat, yaw);
        const glm::vec2 f(std::sin(yaw), -std::cos(yaw)), d(a.x - seat.x, a.z - seat.z);
        CHECK(std::abs(glm::dot(d, f) - npc::kDeskReach) < 1e-4f);
        CHECK(std::abs(d.x * f.y - d.y * f.x) < 1e-4f);           // (straight before him)
        CHECK(a.y > seat.y);
    }
}

TEST_CASE("the recovery truck's bed: level on the chassis, tilted with its tail on the road", "[works][tow]") {
    const npc::Works::BedPose a = npc::Works::tow_bed(0.0f), b = npc::Works::tow_bed(1.0f);
    CHECK(std::abs(a.slope) < 1e-5f);
    CHECK(std::abs(a.tail_h - 1.30f) < 1e-4f);
    CHECK(b.tail_h < 0.1f);
    CHECK(b.tail_along < a.tail_along - 0.5f);
    // (its front stays on the sub-frame's height when tilted)
    CHECK(std::abs(b.tail_h + npc::Works::kBedLen * std::sin(b.slope) - 1.30f) < 0.03f);
    // in between: no jumps
    for (float t = 0.0f; t < 1.0f; t += 0.01f) {
        const npc::Works::BedPose p = npc::Works::tow_bed(t), q = npc::Works::tow_bed(t + 0.01f);
        CHECK(std::abs(p.tail_h - q.tail_h) < 0.05f);
        CHECK(std::abs(p.tail_along - q.tail_along) < 0.05f);
    }
}

namespace {
// test_works.cpp's depot: a road north-south at x = 100, a side road west at z = 300 to the gate; two recovery bays.
void depot(npc::Works& w, npc::VehicleSpace& space, int teams) {
    npc::WorksSite s;
    for (int k = 0; k < 6; ++k) s.bays.push_back(glm::vec4(20.0f - 6.0f * float(k), 0.0f, 318.0f, 0.0f));
    s.tow_bays = { glm::vec4(-20.0f, 0.0f, 312.0f, 0.0f), glm::vec4(-26.0f, 0.0f, 312.0f, 0.0f) };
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
// vehicles in each other (not a man at his own vehicle; not the recovery truck and the wreck on its own winch)
int overlaps(const npc::VehicleSpace& space, float t) {
    std::vector<std::pair<uint32_t, uint32_t>> pairs;
    space.overlaps(&pairs);
    pairs.erase(std::remove_if(pairs.begin(), pairs.end(), [](const std::pair<uint32_t, uint32_t>& pr) {
        const npc::VSys a = npc::vs_sys(pr.first), b = npc::vs_sys(pr.second);
        if (a == npc::VSys::People || b == npc::VSys::People) return true;
        if ((a == npc::VSys::Hazard && b == npc::VSys::Works) || (a == npc::VSys::Works && b == npc::VSys::Hazard)) return true;
        if (a == npc::VSys::Works && b == npc::VSys::Works) { const uint32_t i = npc::vs_index(pr.first), j = npc::vs_index(pr.second); return (i >= 100 && i < 140) && (j >= 100 && j < 140) && (i % 20) == (j % 20); }
        return false; }), pairs.end());
    for (const auto& pr : pairs) std::printf("overlap at %.1f s: %s / %s\n", double(t), npc::VehicleSpace::name(pr.first).c_str(), npc::VehicleSpace::name(pr.second).c_str());
    return int(pairs.size());
}
}  // namespace

TEST_CASE("a recovery truck: out to a wreck in the lane, past it, backs up, winches it up, home - the road open", "[works][tow]") {
    npc::Works w; npc::VehicleSpace space;
    depot(w, space, 0);
    const glm::vec3 wreck(98.1f, 0.0f, 800.0f);
    const float wyaw = 3.14159265f;                                 // (it faced up the lane, +z)
    const uint32_t wkey = npc::vs_key(npc::VSys::Commute, 5);
    space.put(npc::vs_box(wkey, wreck, wyaw, 2.35f, 1.02f, 0.0f, npc::kVsParked));
    bool taken = false, gone = false; int ov = 0; float t_taken = -1.0f, t_gone = -1.0f, rep = 0.0f;
    float bed_most = 0.0f, pitch_most = 0.0f;
    std::vector<npc::Works::Tow> tows;
    float t = 0.0f;
    for (; t < 3000.0f && !gone; t += 0.1f) {
        if (!taken && (rep -= 0.1f) <= 0.0f) { rep = 1.0f; REQUIRE(w.report_wreck(77u, wreck, wyaw, 2.35f, 1.02f, uint8_t(npc::kSaloon)) != 0); }
        w.update(0.1f);
        for (const npc::Works::Event& e : w.take_events()) {
            if (e.what == npc::Works::Event::WreckTaken) { CHECK(e.hole == 77u); taken = true; t_taken = t; space.drop(wkey); }
            if (e.what == npc::Works::Event::WreckGone) { CHECK(e.hole == 77u); gone = true; t_gone = t; }
        }
        w.tows(tows);
        for (const auto& u : tows) { bed_most = std::max(bed_most, u.bed); if (u.carrying) pitch_most = std::max(pitch_most, std::abs(u.wpitch)); }
        ov = std::max(ov, overlaps(space, t));
    }
    INFO(w.take_log());
    INFO(w.describe());
    std::printf("recovery truck: the wreck on its winch %.0f s after it was reported, back in its bay with it %.0f s after\n", double(t_taken), double(t_gone));
    CHECK(taken);
    CHECK(gone);
    CHECK(w.towed() == 1);
    CHECK(ov == 0);
    CHECK(bed_most > 0.99f);
    CHECK(pitch_most > 0.15f);                                     // (it went up the tilted bed)
    CHECK(w.gave_up() == 0);
    REQUIRE(tows.size() == 2);
    CHECK(tows[0].car.parked);
    CHECK(!tows[0].carrying);
    CHECK(glm::distance(tows[0].car.pos, glm::vec3(-20.0f, 0.0f, 312.0f)) < 0.6f);
    CHECK(tows[1].car.parked);
    // what a client is sent holds the trucks
    std::vector<uint8_t> m; w.serialize(m);
    npc::Works copy; REQUIRE(copy.apply(m.data(), m.size()));
    std::vector<npc::Works::Tow> ct; copy.update(1.0f); copy.tows(ct);
    REQUIRE(ct.size() == 2);
    CHECK(glm::distance(ct[0].car.pos, tows[0].car.pos) < 0.5f);
}

TEST_CASE("a recovery truck: a wreck that goes by other means calls it home; a taken truck comes back unseen", "[works][tow]") {
    npc::Works w; npc::VehicleSpace space;
    depot(w, space, 1);
    REQUIRE(w.can_take(2 * npc::Works::kTeams));
    for (int i = 0; i < 300; ++i) {      // (the game tells of it every second while it stands)
        if (i % 10 == 0) REQUIRE(w.report_wreck(9u, glm::vec3(98.1f, 0.0f, 900.0f), 3.14159265f, 2.35f, 1.02f, 0) != 0);
        w.update(0.1f);
    }
    std::vector<npc::Works::Tow> tows; w.tows(tows);
    REQUIRE(tows.size() == 2);
    CHECK(tows[0].phase == npc::Works::TowPhase::Out);
    CHECK(!w.can_take(2 * npc::Works::kTeams));                    // (out on a job: not to be taken)
    w.cancel_wreck(9u);
    for (int i = 0; i < 6000 && !(tows[0].car.parked && tows[0].phase == npc::Works::TowPhase::Ready); ++i) { w.update(0.1f); w.tows(tows); }
    INFO(w.take_log());
    CHECK(tows[0].car.parked);
    CHECK(w.towed() == 0);
    // the second truck and a team's tipper taken by players: gone, back after kTakenBack
    REQUIRE(w.take(2 * npc::Works::kTeams + 1));
    REQUIRE(w.take(0));
    w.tows(tows); CHECK(tows[1].car.gone);
    std::vector<npc::Works::Unit> u; w.units(u); CHECK(u[0].car[npc::Works::Tipper].gone);
    CHECK(!w.can_take(0));
    for (int i = 0; i < int((npc::Works::kTakenBack + 10.0f) / 0.1f); ++i) w.update(0.1f);
    w.tows(tows); w.units(u);
    CHECK(!tows[1].car.gone);
    CHECK(!u[0].car[npc::Works::Tipper].gone);
}

TEST_CASE("works vehicles on their way to a job pass a queue that stands in their lane", "[works][pass]") {
    npc::Works w; npc::VehicleSpace space;
    depot(w, space, 1);
    // a queue of six cars that stand in the southbound lane 120..160 m before the hole (they wait for nothing the
    // team can see - in the game they would make way; here they stand: the team must go round them)
    for (int k = 0; k < 6; ++k) space.put(npc::vs_box(npc::vs_key(npc::VSys::Traffic, uint32_t(k)), glm::vec3(98.1f, 0.0f, 640.0f + 7.0f * float(k)), 3.14159265f, 2.35f, 1.02f, 0.0f, 0));
    const glm::vec3 hole(98.1f, 0.0f, 820.0f);
    REQUIRE(w.report(hole, 4.0f, 3, 3) != 0);
    space.put(npc::vs_box(npc::vs_key(npc::VSys::Hazard, 3u), hole, 0.0f, 3.4f, 3.4f, 0.0f, npc::kVsParked));
    int ov = 0, repaired = 0; bool siren = false;
    for (float t = 0.0f; t < 4000.0f && repaired == 0; t += 0.1f) {
        w.update(0.1f);
        for (const npc::Works::Event& e : w.take_events()) if (e.what == npc::Works::Event::Repaired) { ++repaired; space.drop(npc::vs_key(npc::VSys::Hazard, e.hole)); }
        for (int v = 0; v < npc::Works::kVehicles; ++v) if (const npc::VBox* b = space.get(npc::vs_key(npc::VSys::Works, uint32_t(v)))) siren = siren || (b->flags & npc::kVsSiren);
        ov = std::max(ov, overlaps(space, t));
    }
    INFO(w.take_log());
    CHECK(repaired == 1);
    CHECK(siren);                                                   // (the others are told to make way)
    CHECK(ov == 0);
    CHECK(w.gave_up() == 0);
}

TEST_CASE("a recovery truck reaches a wreck on a one-way side lane (the commuters' lanes added to its graph)", "[works][tow]") {
    npc::Works w; npc::VehicleSpace space;
    depot(w, space, 0);
    // the main road and the depot's road again, and a one-way loop west off the main road at z = 1000 (in, then back out)
    std::vector<npc::RoadGraph::LineIn> lines(4);
    for (float z = -200.0f; z <= 1600.0f; z += 25.0f) lines[0].pts.push_back(glm::vec3(100.0f, 0.0f, z));
    lines[0].lane = 1.9f; lines[0].half_w = 5.5f;
    for (float x = 93.0f; x >= 40.0f; x -= 5.0f) lines[1].pts.push_back(glm::vec3(x, 0.0f, 300.0f));
    lines[1].lane = 1.5f; lines[1].half_w = 3.0f;
    for (float x = 96.0f; x >= 30.0f; x -= 3.0f) lines[2].pts.push_back(glm::vec3(x, 0.0f, 998.0f));
    for (float x = 30.0f; x <= 96.0f; x += 3.0f) lines[3].pts.push_back(glm::vec3(x, 0.0f, 1004.0f));
    for (int k = 2; k < 4; ++k) { lines[size_t(k)].oneway = true; lines[size_t(k)].lane = 0.0f; lines[size_t(k)].half_w = 2.5f; }
    lines[2].pts.push_back(glm::vec3(27.0f, 0.0f, 1001.0f)); lines[3].pts.insert(lines[3].pts.begin(), glm::vec3(27.0f, 0.0f, 1001.0f));
    w.set_roads(lines);
    const glm::vec3 wreck(70.0f, 0.0f, 998.0f);
    const float wyaw = -1.5707963f;                                 // (it faced west, the lane's way)
    bool taken = false, gone = false; int ov = 0; float rep = 0.0f;
    for (float t = 0.0f; t < 3000.0f && !gone; t += 0.1f) {
        if (!taken && (rep -= 0.1f) <= 0.0f) { rep = 1.0f; REQUIRE(w.report_wreck(5u, wreck, wyaw, 2.35f, 1.02f, 0) != 0); }
        w.update(0.1f);
        for (const npc::Works::Event& e : w.take_events()) { if (e.what == npc::Works::Event::WreckTaken) taken = true; if (e.what == npc::Works::Event::WreckGone) gone = true; }
        ov = std::max(ov, overlaps(space, t));
    }
    INFO(w.take_log());
    CHECK(taken);
    CHECK(gone);
    CHECK(ov == 0);
}

// 2026-12-10 (the owner: "towing must be seen to work"): with a tow yard the truck brings the wreck THERE - by road
// past the yard's drive, backing through the gate - and sets it down in the bay it was given; then home, empty.
TEST_CASE("a recovery truck brings the wreck to the tow yard and sets it down in a free bay", "[works][tow]") {
    npc::Works w; npc::VehicleSpace space;
    depot(w, space, 0);
    // the yard south of the side road (z = 300), its drive at x = 70: the gate 14 m from the road, bays 20 m inside it
    const glm::vec3 top(70.0f, 0.0f, 302.0f), gate(70.0f, 0.0f, 314.0f), stand(70.0f, 0.0f, 317.5f);
    const glm::vec4 bay(69.0f, 0.0f, 333.0f, 3.14159265f), bay2(72.2f, 0.0f, 333.0f, 3.14159265f);
    w.set_tow_yard(top, gate, stand);
    w.set_tow_bays({ bay, bay2 });
    bool shoulder=false, reserved_turn=false, cleared_turn=false;
    SECTION("Wreck in the driving lane") {}
    SECTION("Passing a wreck on the shoulder before turning with the load") { shoulder=true; }
    const glm::vec3 wreck(shoulder ? 95.6f : 98.1f, 0.0f, 800.0f);
    const float wyaw = 3.14159265f;
    const uint32_t wkey = npc::vs_key(npc::VSys::Commute, 5);
    space.put(npc::vs_box(wkey, wreck, wyaw, 2.35f, 1.02f, 0.0f, npc::kVsParked));
    bool taken = false, set = false, gone = false, home = false, in_yard = false; int ov = 0; glm::vec3 at(0.0f); float at_yaw = 0.0f, rep = 0.0f;
    std::vector<npc::Works::Tow> tows;
    float t = 0.0f;
    for (; t < 4000.0f && !home; t += 0.1f) {
        if (!taken && (rep -= 0.1f) <= 0.0f) { rep = 1.0f; REQUIRE(w.report_wreck(77u, wreck, wyaw, 2.35f, 1.02f, uint8_t(npc::kSaloon)) != 0); }
        w.update(0.1f);
        for (const npc::Works::Event& e : w.take_events()) {
            if (e.what == npc::Works::Event::WreckTaken) { taken = true; space.drop(wkey); }
            if (e.what == npc::Works::Event::WreckGone) gone = true;
            if (e.what == npc::Works::Event::WreckSet) { CHECK(e.hole == 77u); set = true; at = e.pos; at_yaw = e.yaw; }
        }
        w.tows(tows);
        for (const auto& u : tows) {
            if (shoulder && u.phase==npc::Works::TowPhase::Yard) {
                std::vector<npc::Obstacle> traffic;
                w.append_tow_obstacles(traffic);
                if (traffic.size()==2 && u.car.pos.z>790.f) reserved_turn=true;
                if (traffic.size()==1 && u.car.pos.z<700.f) cleared_turn=true;
            }
            if (u.phase == npc::Works::TowPhase::Set) in_yard = in_yard || glm::distance(glm::vec2(u.car.pos.x, u.car.pos.z), glm::vec2(stand.x, stand.z)) < 2.5f;
            if (set && u.wreck == 0 && u.car.parked) home = true;
        }
        ov = std::max(ov, overlaps(space, t));
    }
    INFO(w.take_log());
    INFO(w.describe());
    CHECK(taken);
    if (shoulder) {
        CHECK(reserved_turn);
        CHECK(cleared_turn);
    }
    CHECK(in_yard);                                               // (it unloaded standing inside the gate)
    CHECK(set);
    CHECK_FALSE(gone);                                            // (not taken to the depot)
    CHECK(glm::distance(at, glm::vec3(bay)) < 0.01f);             // (the bay nearest first, as given)
    CHECK(std::abs(at_yaw - bay.w) < 0.01f);
    CHECK(home);                                                  // (and the truck is back in its own bay, empty)
    CHECK(w.towed() == 1);
    CHECK(ov == 0);
}

TEST_CASE("A tow truck waits in its own lane at a red signal", "[tow][drivingai]") {
    npc::VehicleSpace space;
    npc::Works w;
    depot(w,space,0);
    constexpr float yaw=3.14159265f;
    const glm::vec3 wreck(98.1f,0.f,800.f);
    const auto light=npc::vs_key(npc::VSys::None,0xfff001u);
    space.put(npc::vs_box(light,{98.1f,0.f,670.f},yaw,.35f,1.7f,0.f,npc::kVsParked));
    space.set_eyes({{100.f,0.f,670.f}},{glm::vec2(0)});
    std::vector<npc::Works::Tow> tows;
    int wait=0;
    float offset=0.f;
    bool ran_red=false, passed=false;
    for (int tick=0;tick<1500 && !passed;++tick) {
        if (tick%10==0) w.report_wreck(77u,wreck,yaw,2.35f,1.f,uint8_t(npc::kSaloon));
        w.update(.1f);
        w.tows(tows);
        for (const auto& t : tows) if (t.wreck==77u && t.car.pos.z>620.f) {
            if (wait<100) {
                offset=std::max(offset,std::abs(t.car.pos.x-98.1f));
                if (t.car.pos.z>667.f) ran_red=true;
                if (t.car.pos.z>658.f && std::abs(t.car.speed)<.2f && ++wait==100) space.drop(light);
            } else if (t.car.pos.z>700.f) passed=true;
        }
    }
    INFO(w.take_log());
    CHECK_FALSE(ran_red);
    CHECK(offset<.3f);
    CHECK(wait==100);
    CHECK(passed);
}

TEST_CASE("A responding truck can use the space between two queues that have pulled over", "[tow][drivingai]") {
    npc::VehicleSpace space;
    npc::Works w;
    depot(w,space,0);
    const glm::vec3 wreck(98.1f,0.f,800.f);
    constexpr float yaw=3.14159265f;
    const auto key=npc::vs_key(npc::VSys::Commute,2);
    space.put(npc::vs_box(key,wreck,yaw,2.35f,1.f,0.f,npc::kVsParked));
    space.set_eyes({{100.f,0.f,690.f}},{glm::vec2(0)});
    uint32_t car=1;
    for (float x : {96.9f,103.1f})
        for (float z=650;z<=712;z+=7.f)
            space.put(npc::vs_box(npc::vs_key(npc::VSys::Traffic,car++),{x,0.f,z},x<100.f?yaw:0.f,2.35f,1.f));
    bool taken=false;
    int centre=0, contacts=0;
    float error=0.f;
    std::vector<npc::Works::Tow> tows;
    for (int tick=0;tick<2000 && !taken;++tick) {
        if (tick%10==0) w.report_wreck(77u,wreck,yaw,2.35f,1.02f,uint8_t(npc::kSaloon));
        w.update(.1f);
        w.tows(tows);
        for (auto e : w.take_events()) if (e.what==npc::Works::Event::WreckTaken) {
            space.drop(key);
            taken=true;
        }
        for (const auto& t : tows) if (t.wreck==77u && t.car.pos.z>651.f && t.car.pos.z<711.f) {
            ++centre;
            error=std::max(error,std::abs(t.car.pos.x-100.f));
        }
        contacts=std::max(contacts,overlaps(space,.1f*tick));
    }
    INFO(w.take_log());
    CHECK(centre>30);
    CHECK(error<.8f);
    CHECK(contacts==0);
    CHECK(taken);
}

TEST_CASE("A tow truck leaves turning room when a wreck and oncoming traffic fill the road", "[tow][drivingai]") {
    npc::VehicleSpace space;
    npc::Works w;
    depot(w,space,0);
    constexpr float yaw=3.14159265f;
    const glm::vec3 wreck(98.1f,0.f,800.f);
    const auto key=npc::vs_key(npc::VSys::Commute,2);
    space.put(npc::vs_box(key,wreck,yaw,2.35f,1.f,0.f,npc::kVsParked));
    space.put(npc::vs_box(npc::vs_key(npc::VSys::Traffic,1),{101.9f,0.f,800.f},0.f,2.35f,1.f));
    space.set_eyes({wreck},{glm::vec2(0)});
    std::vector<npc::Works::Tow> tows;
    bool taken=false, reversed=false;
    float alignment=-1.f, deck_length=0.f;
    int turn_samples=0;
    int contacts=0;
    float furthest=0.f;
    for (int tick=0;tick<2000 && !taken;++tick) {
        if (tick%10==0) w.report_wreck(77u,wreck,yaw,2.35f,1.f,uint8_t(npc::kSaloon));
        w.update(.1f);
        w.tows(tows);
        for (const auto& t : tows) if (t.wreck==77u) {
            furthest=std::max(furthest,t.car.pos.z);
            std::vector<npc::Obstacle> traffic;
            w.append_tow_obstacles(traffic);
            if (t.car.pos.z>750.f && std::abs(std::sin(t.car.yaw))>.7f) {
                ++turn_samples;
                REQUIRE(traffic.size()==2);
                CHECK(glm::length(traffic.back().vel)==0.f);
                CHECK(std::abs(traffic.back().pos.x-wreck.x)<1.f);
            }
            if (t.phase==npc::Works::TowPhase::Tilt) {
                alignment=std::cos(t.car.yaw);
                REQUIRE(traffic.size()==1);
                const auto& o=traffic.front();
                deck_length=std::max(deck_length,2.f*o.half_l);
                const glm::vec3 f(std::sin(o.yaw),0.f,-std::cos(o.yaw));
                CHECK(std::abs(glm::dot(o.pos-t.car.pos,f)+o.half_l-3.f)<.1f);
            }
            reversed |= t.car.pos.z>775.f && t.car.speed<-.1f && std::cos(t.car.yaw)>.8f;
        }
        for (auto e : w.take_events()) if (e.what==npc::Works::Event::WreckTaken) {
            space.drop(key);
            taken=true;
        }
        contacts=std::max(contacts,overlaps(space,.1f*tick));
    }
    INFO(w.take_log());
    CHECK(furthest<795.f);
    CHECK(turn_samples>0);
    CHECK(alignment>.97f);
    CHECK(deck_length>9.5f);
    CHECK(contacts==0);
    CHECK(reversed);
    CHECK(taken);
}

TEST_CASE("A recovery truck waits for the pickup space to clear before reversing", "[tow][works][salvage]") {
    npc::VehicleSpace space;
    npc::Works w;
    depot(w,space,0);
    const glm::vec3 wreck(98.1f,0.f,800.f);
    constexpr float yaw=3.14159265f;
    const auto key=npc::vs_key(npc::VSys::Commute,5);
    space.put(npc::vs_box(key,wreck,yaw,2.35f,1.02f,0.f,npc::kVsParked));
    // Traffic fills both lanes up to the wreck. Keep the queue visible so
    // this exercises the actual drive, including a wait longer than 20 s.
    space.set_eyes({wreck},{glm::vec2(0)});
    std::vector<uint32_t> queue;
    bool fill_spot=false;
    SECTION("A car is on the spot needed to lower the bed") { fill_spot=true; }
    SECTION("The loading spot is open but the queue blocks the way to it") {}
    for (float x : {98.1f,101.9f}) for (float z : {775.f,783.f,791.f}) {
        if (!fill_spot && z>780.f) continue;
        const auto car=npc::vs_key(npc::VSys::Traffic,uint32_t(queue.size()+1));
        queue.push_back(car);
        space.put(npc::vs_box(car,{x,0.f,z},yaw,2.35f,1.02f,0.f,npc::kVsParked));
    }
    bool reversed=false, sideways=false, taken=false;
    int wait=0, contacts=0;
    std::vector<npc::Works::Tow> tows;
    for (int tick=0;tick<3000 && !taken;++tick) {
        if (tick%10==0) w.report_wreck(77u,wreck,yaw,2.35f,1.02f,uint8_t(npc::kSaloon));
        w.update(.1f);
        w.tows(tows);
        for (auto e : w.take_events()) if (e.what==npc::Works::Event::WreckTaken) {
            taken=true;
            space.drop(key);
        }
        for (const auto& t : tows) if (t.wreck==77u && t.car.pos.z>748.f && wait<350) {
            reversed |= t.car.speed<-.1f;
            sideways |= std::abs(std::sin(t.car.yaw))>.6f;
            if (++wait==350) for (auto car : queue) space.drop(car);
        }
        contacts=std::max(contacts,overlaps(space,.1f*tick));
    }
    INFO(w.take_log());
    CHECK(wait==350);
    CHECK_FALSE(reversed);
    CHECK_FALSE(sideways);
    CHECK(contacts==0);
    CHECK(taken);
}

TEST_CASE("An accelerated tow settles on the apron after the climb to Westvale", "[ride][salvage]") {
    npc::RideTune tune;
    npc::AxleRide axle;
    constexpr float speed=14.f, grade=.08f;
    // Climb the recycling approach at 14 m/s, then level out and reverse
    // slowly. The height samples are one simulation step apart.
    for (float dt : {1.f/60.f,14.f/120.f,14.f/60.f}) {
        CAPTURE(dt);
        npc::ride_step(axle,53.f,dt,tune,true);
        float highest=0.f;
        for (float t=dt;t<6.f;t+=dt) {
            const float floor=std::min(57.f,53.f+grade*speed*t);
            tune.throw_max=.35f*(floor<57.f ? speed : 1.5f);
            npc::ride_step(axle,floor,dt,tune);
            highest=std::max(highest,axle.y-floor);
        }
        CHECK(highest<.25f);
        CHECK(std::abs(axle.y-57.f)<.01f);
        CHECK_FALSE(axle.air);
        // Missing samples across a long frame cannot define a launch ramp.
        npc::ride_step(axle,58.f,.6f,tune);
        CHECK(axle.y==58.f);
        CHECK(axle.vy==0.f);
    }
}

TEST_CASE("A recovery truck takes a disabled commuter from the south highway to Westvale and returns empty", "[tow][salvage]") {
    constexpr float wl = highway::roadnet::kWaterLevel;
    wc::build_streams({}, wl, [](float,float){return 0.f;}, [](float,float){return wl;});
    highway::roadnet::reset();
    struct Reset { ~Reset() { highway::roadnet::reset(); } } reset;
    highway::roadnet::search(wl);
    const int access = highway::road_line(salvage::road);
    REQUIRE(access >= 0);
    places::Registry level;
    REQUIRE(level.parse(test::home_level_text()));
    REQUIRE(level.find(salvage::place));
    const salvage::Layout yard(level.origin(salvage::place));
    const auto& drive=highway::line_points(access);
    REQUIRE(drive.size() >= 2);
    // The mouth of the driveway must stay on the recycling road at carriageway height.
    float gap=1e6f;
    for (size_t i=1;i<drive.size();++i) {
        const auto d=drive[i]-drive[i-1];
        if (std::abs(d.z)<.001f) continue;
        const float u=glm::clamp((yard.top.z-drive[i-1].z)/d.z,0.f,1.f);
        gap=std::min(gap,glm::distance(drive[i-1]+u*d,yard.top));
    }
    CHECK(gap<.25f);
    const auto base = level.origin("works_depot");
    npc::WorksSite site;
    std::ifstream file(VIBE_SOURCE_DIR "/levels/city/places/works_depot/depot.col");
    for (std::string line; std::getline(file,line);) {
        glm::vec3 p; float yaw;
        if (std::sscanf(line.c_str(),"bay %f %f %f %f",&p.x,&p.y,&p.z,&yaw)==4)
            site.bays.emplace_back(base+p,yaw);
        else if (std::sscanf(line.c_str(),"gate %f %f %f",&p.x,&p.y,&p.z)==3) site.gate=base+p;
    }
    REQUIRE(highway::depot_road_line() >= 0);
    service_sites::depot(site,base,highway::depot_road_line(),[&](float,float){ return base.y; });
    npc::VehicleSpace space;
    npc::Works w;
    REQUIRE(w.set_site(site));
    w.set_roads(service_sites::roads());
    w.set_space(&space);
    w.set_pace(4.f);
    w.populate(0);
    w.set_tow_yard(yard.top,yard.gate,yard.stand);
    w.set_tow_bays({yard.bays[0],yard.bays[1]});
    float len,lo,hi,st; int south;
    REQUIRE(highway::south_highway(len,lo,hi,st,south));
    const auto& road=highway::line_points(south);
    REQUIRE(road.size()>=2);
    const auto pickup=std::min_element(road.begin(),road.end()-1,[](auto a,auto b){return std::abs(a.z-2170)<std::abs(b.z-2170);});
    const auto dir=glm::normalize(pickup[1]-pickup[0]);
    const auto wreck=*pickup+1.9f*glm::vec3(-dir.z,0,dir.x);
    const float yaw=std::atan2(dir.x,-dir.z);
    const auto key=npc::vs_key(npc::VSys::Commute,5);
    space.put(npc::vs_box(key,wreck,yaw,2.35f,1.02f,0.f,npc::kVsParked));
    bool taken=false, backed=false, diverted=false, delivered=false, home=false;
    bool merging=false, cruising=false, kept_priority=false;
    int truck=-1;
    std::vector<npc::Works::Tow> tows;
    for (int tick=0; tick<40000 && !home; ++tick) {
        if (!taken && tick%10==0) w.report_wreck(77u,wreck,yaw,2.35f,1.02f,uint8_t(npc::kSaloon));
        w.update(.1f);
        for (auto e : w.take_events()) {
            if (e.what==npc::Works::Event::WreckTaken) { taken=true; space.drop(key); }
            if (e.what==npc::Works::Event::WreckSet) {
                CHECK(e.hole==77u);
                CHECK(glm::distance(e.pos,glm::vec3(yard.bays[1]))<.01f);
                delivered=true;
            }
        }
        w.tows(tows);
        for (size_t i=0;i<tows.size();++i) {
            const auto& u=tows[i];
            if (u.wreck==77u) truck=int(i);
            if (u.phase==npc::Works::TowPhase::Yard && u.car.speed>1.f) {
                const auto p=glm::vec2(u.car.pos.x,u.car.pos.z);
                const float distance=glm::distance(p,glm::vec2(wreck.x,wreck.z));
                const bool priority=space.siren_near(p,10.f);
                std::vector<npc::Obstacle> traffic;
                w.append_tow_obstacles(traffic);
                if (distance<60.f && priority) merging=true;
                if (distance>100.f) { cruising=true; kept_priority|=priority || traffic.size()>1; }
            }
            // Someone parked under the first press after dispatch.
            if (u.phase==npc::Works::TowPhase::Yard && !diverted) {
                space.put(npc::vs_box(npc::vs_key(npc::VSys::Commute,6),glm::vec3(yard.bays[0]),yard.bays[0].w,
                                      2.35f,1.02f,0.f,npc::kVsParked));
                w.set_tow_bays({yard.bays[1]});
                diverted=true;
            }
            if (u.phase==npc::Works::TowPhase::Set && glm::distance(u.car.pos,yard.stand)<2.5f) backed=true;
            if (int(i)==truck && taken && !u.wreck && u.car.parked) home=true;
        }
    }
    INFO(w.take_log());
    INFO(w.describe());
    CHECK(taken);
    CHECK(backed);
    CHECK(merging);
    CHECK(cruising);
    CHECK_FALSE(kept_priority);
    CHECK(diverted);
    CHECK(delivered);
    CHECK(home);
    CHECK(w.towed()==1);
}

TEST_CASE("A full yard or a player vehicle sends the recovery truck back to the depot", "[works][tow][salvage]") {
    npc::Works w; npc::VehicleSpace space;
    depot(w, space, 0);
    w.set_tow_yard(glm::vec3(70.0f, 0.0f, 302.0f), glm::vec3(70.0f, 0.0f, 314.0f), glm::vec3(70.0f, 0.0f, 317.5f));
    uint32_t id=78u;
    SECTION("All receiving lanes are occupied") {
        w.set_tow_bays({});
    }
    SECTION("A player car never goes to the press even with a free lane") {
        id=npc::Works::kPlayersWreck+7u;
        w.set_tow_bays({glm::vec4(69.f,0.f,333.f,3.14159265f)});
    }
    const glm::vec3 wreck(98.1f, 0.0f, 800.0f);
    bool taken = false, set = false, gone = false; float rep = 0.0f;
    for (float t = 0.0f; t < 3000.0f && !gone; t += 0.1f) {
        if (!taken && (rep -= 0.1f) <= 0.0f) { rep = 1.0f; REQUIRE(w.report_wreck(id, wreck, 3.14159265f, 2.35f, 1.02f, uint8_t(npc::kSaloon)) != 0); }
        w.update(0.1f);
        for (const npc::Works::Event& e : w.take_events()) { taken = taken || e.what == npc::Works::Event::WreckTaken; gone = gone || e.what == npc::Works::Event::WreckGone; set = set || e.what == npc::Works::Event::WreckSet; }
    }
    CHECK(taken);
    CHECK(gone);
    CHECK_FALSE(set);
}
