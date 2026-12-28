// Aircraft that live on the ground (src/npc/taxi.h): the network, the ways, the steering, the reservations,
// the runway, the shared space, a flight - without an engine. The network is the airfield's own file.
#include <catch2/catch_test_macros.hpp>
#include <glm/gtx/intersect.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "engine/npc_feet.h"
#include "engine/regional_sound.h"
#include "game/level.h"
#include "game/player.h"
#include "npc/taxi.h"
#include "npc/airfield_service.h"
#include "npc/npc.h"
#include "npc/vehicle_space.h"

using namespace vibe;
using npc::TaxiKind;
using npc::TaxiNet;
using npc::TaxiPath;
using npc::TaxiPlane;
using npc::TaxiSim;

namespace {
const glm::vec2 kOrigin(1200.0f, -450.0f);
TaxiNet the_net() {
    TaxiNet n;
    REQUIRE(n.load(std::string(VIBE_SOURCE_DIR) + "/levels/city/airfield/taxi.net", kOrigin));
    return n;
}
npc::VBox outline(const TaxiSim& S, int k) {
    const TaxiPlane& w = S.planes()[size_t(k)];
    return npc::vs_box(npc::vs_key(npc::VSys::Aircraft, uint32_t(k)), glm::vec3(w.pos.x, 0.0f, w.pos.z), w.yaw, S.params().half_len, S.params().half_span);
}
bool on_ground(const TaxiPlane& w) { return w.phase != TaxiPlane::Gone && w.agl < 1.0f; }
}  // namespace

TEST_CASE("the airfield's taxi network is sound and its routes are the ways one would taxi", "[taxi]") {
    const TaxiNet N = the_net();
    INFO(N.check());
    CHECK(N.check().empty());
    CHECK(N.has_runway);
    CHECK(N.of_kind(TaxiKind::Stand).size() >= 3);
    CHECK(N.of_kind(TaxiKind::Fuel).size() == 1);
    CHECK(N.of_kind(TaxiKind::Hangar).size() == 1);
    CHECK(N.of_kind(TaxiKind::Hold).size() == 1);
    // one way: no edge is driven both ways
    for (const npc::TaxiEdge& e : N.edges()) CHECK(N.edge(e.b, e.a) < 0);
    auto names = [&](const std::vector<int>& r) { std::string s; for (int n : r) { s += N.nodes()[size_t(n)].name; s += ' '; } return s; };
    // from a stand out ahead onto the taxiway, round by the entry lane and the back lane to the hangar's doors
    CHECK(names(N.route(N.find("S3"), N.find("H1"))) == "S3 P3 P4 PL E1 B4 B3 H1 ");
    // the fuel point lies beyond the hangar stop on the same lane
    CHECK(names(N.route(N.find("H1"), N.find("F1"))) == "H1 BW F1 ");
    // to the holding point: along the taxiway east and down connector A
    CHECK(names(N.route(N.find("F1"), N.find("HA"))) == "F1 PW P3 P4 PL P6 PA HA ");
    // and back: only by the runway and connector B
    CHECK(names(N.route(N.find("HA"), N.find("S6"))) == "HA RA RB PB PW P3 P4 PL E1 B6 S6 ");
    // a stand back to itself: the whole way round
    CHECK(N.route(N.find("S4"), N.find("S4")).size() > 4);
    CHECK(N.route(N.find("LU"), N.find("S3")).empty());        // (from the line-up point the only way is up)
    TaxiNet bad;
    CHECK_FALSE(bad.parse("node A 0 0 way 12\nedge A B 5\n"));
    CHECK(bad.parse("node A 0 0 stand 12\nnode B 30 0 way 12\nnode C 30 30 stand 12\nedge A B 5\nedge B C 5\n"));
    CHECK_FALSE(bad.check().empty());                           // (no way back, no way round)
}

TEST_CASE("a way is legs joined by arcs that never take more than half a leg", "[taxi]") {
    TaxiPath p;
    // north 100 m, then east 100 m: a right turn of radius 12
    p.build({ { glm::vec2(0.0f, 0.0f), 12.0f }, { glm::vec2(0.0f, -100.0f), 12.0f }, { glm::vec2(100.0f, -100.0f), 12.0f } });
    CHECK(std::abs(p.length() - (200.0f - 24.0f + 0.5f * 3.14159265f * 12.0f)) < 0.01f);
    CHECK(std::abs(p.corner_radius(1) - 12.0f) < 1e-3f);
    glm::vec2 q; float yaw, k;
    p.at(10.0f, q, yaw, k);
    CHECK(glm::distance(q, glm::vec2(0.0f, -10.0f)) < 1e-3f); CHECK(std::abs(yaw) < 1e-4f); CHECK(k == 0.0f);
    p.at(p.corner_s(1), q, yaw, k);                             // the middle of the arc: heading north-east, turning right
    CHECK(std::abs(yaw - 0.785398f) < 1e-3f); CHECK(std::abs(k - 1.0f / 12.0f) < 1e-4f);
    CHECK(std::abs(glm::distance(q, glm::vec2(12.0f, -88.0f)) - 12.0f) < 1e-3f);
    p.at(p.length(), q, yaw, k);
    CHECK(glm::distance(q, glm::vec2(100.0f, -100.0f)) < 1e-2f); CHECK(std::abs(yaw - 1.570796f) < 1e-3f);
    // it is one unbroken line: no step in place or heading anywhere along it
    glm::vec2 q0; float y0; p.at(0.0f, q0, y0, k);
    for (float s = 0.1f; s <= p.length(); s += 0.1f) {
        p.at(s, q, yaw, k);
        REQUIRE(std::abs(glm::distance(q, q0) - 0.1f) < 2e-3f);
        REQUIRE(std::abs(std::remainder(yaw - y0, 6.2831853f)) < 0.1f / 12.0f + 1e-3f);
        q0 = q; y0 = yaw;
    }
    CHECK(std::abs(p.project(glm::vec2(1.0f, -40.0f), 30.0f, 5.0f, 20.0f) - 40.0f) < 0.06f);
    // two corners 17.5 m apart: each arc may take half of that leg - a turn round 17.5 m wide
    p.build({ { glm::vec2(0.0f, 0.0f), 12.0f }, { glm::vec2(0.0f, -100.0f), 12.0f }, { glm::vec2(17.5f, -100.0f), 12.0f }, { glm::vec2(17.5f, 0.0f), 12.0f } });
    CHECK(std::abs(p.corner_radius(1) - 8.75f) < 1e-3f);
    CHECK(std::abs(p.corner_radius(2) - 8.75f) < 1e-3f);
    // a left turn curves the other way
    p.build({ { glm::vec2(0.0f, 0.0f), 12.0f }, { glm::vec2(0.0f, -100.0f), 12.0f }, { glm::vec2(-100.0f, -100.0f), 12.0f } });
    p.at(p.corner_s(1), q, yaw, k);
    CHECK(k < 0.0f);
}

TEST_CASE("an aircraft steers like a tricycle: within its nose wheel's limits, never turning on the spot, on its line", "[taxi]") {
    const TaxiNet N = the_net();
    TaxiSim S(N);
    S.set_flights(false);
    S.populate(7u, 1);
    for (int k = 0; k < int(S.planes().size()); ++k) S.set_idle(k, 1e9f);
    REQUIRE(S.send(0, TaxiSim::Full));
    const npc::TaxiParams P = S.params();
    const float dt = 0.02f;
    float max_steer = 0.0f, max_rate = 0.0f, max_off = 0.0f, max_lat = 0.0f, max_v = 0.0f, max_acc = 0.0f, turned = 0.0f;
    TaxiPlane prev = S.planes()[0];
    bool was_taxi = false;
    int steps = 0;
    for (; steps < 200000 && !(was_taxi && S.planes()[0].phase == TaxiPlane::Parked); ++steps) {
        S.step(dt);
        const TaxiPlane& w = S.planes()[0];
        if (w.phase == TaxiPlane::Taxi && prev.phase == TaxiPlane::Taxi) {
            was_taxi = true;
            max_steer = std::max(max_steer, std::abs(w.steer));
            max_rate = std::max(max_rate, std::abs(w.steer - prev.steer) / dt);
            max_off = std::max(max_off, S.off_track(0));
            max_v = std::max(max_v, w.speed);
            max_acc = std::max(max_acc, std::abs(w.speed - prev.speed) / dt);
            const float dyaw = std::abs(std::remainder(w.yaw - prev.yaw, 6.2831853f));
            turned += dyaw;
            // it turns only as it rolls: the heading's change is the nose wheel's angle times the way rolled
            REQUIRE(dyaw <= prev.speed * dt * std::tan(P.max_steer) / P.wheelbase + 1e-4f);
            REQUIRE(dyaw <= glm::distance(glm::vec2(w.pos.x, w.pos.z), glm::vec2(prev.pos.x, prev.pos.z)) / (P.wheelbase / std::tan(P.max_steer)) + 2e-3f);
            max_lat = std::max(max_lat, w.speed * dyaw / dt);
        }
        prev = w;
    }
    INFO("steps " << steps << " steer " << max_steer << " rate " << max_rate << " off " << max_off << " lat " << max_lat << " v " << max_v << " turned " << turned);
    REQUIRE(was_taxi);
    CHECK(S.planes()[0].phase == TaxiPlane::Parked);
    CHECK(S.movements() == 1);
    CHECK(max_steer <= P.max_steer + 1e-4f);
    CHECK(max_steer < 0.60f);                       // (the tightest turn of the network, 8.75 m, needs 24 degrees: the limit is never what steers)
    CHECK(max_rate <= P.steer_rate + 1e-2f);
    CHECK(max_off < 0.6f);                          // on the painted line
    CHECK(max_lat < P.lat_acc * 1.5f);              // slow in the turns
    CHECK(max_v <= 14.01f);
    CHECK(max_v > 9.0f);
    CHECK(max_acc <= P.brake + 0.05f);
    CHECK(turned > 6.0f);                           // it went round
}

TEST_CASE("aircraft reserve their way: none meets another, none waits for ever, whatever they do for an hour", "[taxi]") {
    const TaxiNet N = the_net();
    for (int with_space = 0; with_space < 2; ++with_space) {
        npc::VehicleSpace V;
        TaxiSim S(N);
        if (with_space) S.set_space(&V);
        S.set_fast(true);
        S.set_flights(with_space != 0);
        S.populate(2026u + uint32_t(with_space), 3);
        REQUIRE(S.planes().size() == 3);
        const float dt = 0.05f;
        float least = 1e9f, longest = 0.0f;
        int on_rwy_most = 0;
        for (int i = 0; i < int(3600.0f / dt); ++i) {
            S.step(dt);
            // the runway is one aircraft's
            int on_rwy = 0;
            for (int k = 0; k < 3; ++k) {
                const TaxiPlane& w = S.planes()[size_t(k)];
                longest = std::max(longest, S.waited(k));
                if (on_ground(w) && std::abs(w.pos.z - N.rwy_z) < N.rwy_hw + 4.0f) { ++on_rwy; REQUIRE(S.runway_owner() == k); }
                for (int j = k + 1; j < 3; ++j)
                    if (on_ground(w) && on_ground(S.planes()[size_t(j)])) least = std::min(least, npc::vs_gap(outline(S, k), outline(S, j)));
            }
            on_rwy_most = std::max(on_rwy_most, on_rwy);
            REQUIRE(least > 0.5f);
            REQUIRE(longest < 240.0f);
            // what is held is held by one: an edge's holder is under way or stands at its end
            if (i % 200 == 0)
                for (size_t n = 0; n < N.nodes().size(); ++n) { const int o = S.node_owner(int(n)); REQUIRE((o >= -1 && o < 3)); }
        }
        INFO("space " << with_space << ": movements " << S.movements() << ", least gap " << least << " m, longest wait " << longest << " s");
        CHECK(S.movements() >= 20);
        CHECK(on_rwy_most == 1);
        CHECK(least > 0.5f);
        if (with_space) CHECK(V.overlaps() == 0);
        std::string log = S.take_log();
        CHECK(log.find("gives way") != std::string::npos);
    }
}

TEST_CASE("the runway: an aircraft holds short while it is not free, and has it alone while it is on it", "[taxi]") {
    const TaxiNet N = the_net();
    TaxiSim S(N);
    S.set_flights(false);
    S.populate(3u, 2);
    for (int k = 0; k < 2; ++k) S.set_idle(k, 1e9f);
    S.set_runway_busy(true);
    REQUIRE(S.send(0, TaxiSim::RunwayLoop));
    const int ha = N.find("HA");
    for (int i = 0; i < int(300.0f / 0.05f); ++i) S.step(0.05f);
    // it stands at the holding point, 83 m from the centre line, and has not been given the runway
    const TaxiPlane& w = S.planes()[0];
    CHECK(glm::distance(glm::vec2(w.pos.x, w.pos.z), N.nodes()[size_t(ha)].p) < 1.5f);
    CHECK(std::abs(w.pos.z - N.rwy_z) > 75.0f);
    CHECK(w.speed == 0.0f);
    CHECK(w.wait == TaxiPlane::Runway);
    CHECK_FALSE(S.runway_held());
    CHECK(S.take_log().find("holds short of the runway") != std::string::npos);
    S.set_runway_busy(false);
    bool held = false, vacated = false, crossed = false;
    for (int i = 0; i < int(600.0f / 0.05f) && S.planes()[0].phase != TaxiPlane::Parked; ++i) {
        S.step(0.05f);
        if (std::abs(S.planes()[0].pos.z - N.rwy_z) < N.rwy_hw) { crossed = true; REQUIRE(S.runway_owner() == 0); }
        if (S.runway_held()) held = true;
        else if (held) vacated = true;
    }
    CHECK(crossed); CHECK(held); CHECK(vacated);
    CHECK(S.planes()[0].phase == TaxiPlane::Parked);
    CHECK(N.nodes()[size_t(S.planes()[0].at)].kind == TaxiKind::Stand);
    CHECK(S.planes()[0].at != N.of_kind(TaxiKind::Stand)[0]);       // another stand than the one it left
}

TEST_CASE("an aircraft stops for what is in its way and goes on when it has gone", "[taxi]") {
    const TaxiNet N = the_net();
    npc::VehicleSpace V;
    TaxiSim S(N);
    S.set_space(&V);
    S.set_flights(false);
    S.populate(5u, 1);
    S.set_idle(0, 1e9f);
    // a car parked on the taxiway's centre line 20 m east of P4, across it
    const glm::vec2 p4 = N.nodes()[size_t(N.find("P4"))].p;
    const npc::VBox car = npc::vs_box(npc::vs_key(npc::VSys::Player, 1), glm::vec3(p4.x + 20.0f, 0.0f, p4.y), 0.0f, 2.3f, 1.0f, 0.0f, npc::kVsPhysical);
    V.put(car);
    REQUIRE(S.send(0, TaxiSim::RunwayLoop));
    float least = 1e9f;
    for (int i = 0; i < int(200.0f / 0.05f); ++i) {
        S.step(0.05f);
        least = std::min(least, npc::vs_gap(outline(S, 0), car));
        REQUIRE(least > 0.0f);
    }
    CHECK(S.planes()[0].speed == 0.0f);
    CHECK(S.planes()[0].wait == TaxiPlane::Traffic);
    CHECK(least < 12.0f);                            // it came up to it
    CHECK(least > 1.0f);                             // and kept off it
    V.drop(car.key);
    for (int i = 0; i < int(8.0f / 0.05f); ++i) S.step(0.05f);
    CHECK(S.planes()[0].pos.x > p4.x + 22.0f);       // on its way again
    // a person who steps in front of it while it rolls: it brakes and does not reach him
    const TaxiPlane w = S.planes()[0];
    REQUIRE(w.phase == TaxiPlane::Taxi);
    REQUIRE(w.speed > 5.0f);
    {
        const glm::vec2 ahead = glm::vec2(w.pos.x, w.pos.z) + glm::vec2(std::sin(w.yaw), -std::cos(w.yaw)) * (w.speed * w.speed / (2.0f * S.params().brake * 0.8f) + 14.0f);
        const npc::VBox man = npc::vs_box(npc::vs_key(npc::VSys::Walker, 0), glm::vec3(ahead.x, 0.0f, ahead.y), 0.0f, 0.35f, 0.35f, 0.0f, npc::kVsPerson);
        V.put(man);
        // (its nose to him, along the taxiway: vs_gap is exact only once two outlines are near)
        auto nose_gap = [&] { return man.c.x - 0.35f - (S.planes()[0].pos.x + S.params().half_len); };
        float gap = 1e9f;
        for (int i = 0; i < int(10.0f / 0.05f); ++i) { S.step(0.05f); gap = std::min(gap, nose_gap()); }
        CHECK(gap > 2.0f);                           // stopped well short of him
        CHECK(S.planes()[0].speed < 0.2f);
        // he does not move: after a while it rolls up to him, slowly (the guard then asks him aside), and never touches him
        for (int i = 0; i < int(25.0f / 0.05f); ++i) { S.step(0.05f); gap = std::min(gap, nose_gap()); REQUIRE(S.planes()[0].speed <= 0.61f); REQUIRE(npc::vs_gap(outline(S, 0), man) > 0.0f); }
        CHECK(gap > 0.0f);
        CHECK(gap < 1.5f);
    }
}

TEST_CASE("a flight: take-off, a circuit, the landing, back to a stand; and round again while the runway is not free", "[taxi]") {
    const TaxiNet N = the_net();
    TaxiSim S(N);
    S.populate(11u, 1);
    S.set_idle(0, 1e9f);
    REQUIRE(S.send(0, TaxiSim::Fly));
    const npc::TaxiParams P = S.params();
    float top = 0.0f, max_bank = 0.0f, max_pitch = 0.0f, min_pitch = 0.0f, touch_x = 0.0f, max_sink = 0.0f;
    bool flew = false, busy_done = false;
    TaxiPlane prev = S.planes()[0];
    int i = 0;
    for (; i < int(2400.0f / 0.05f); ++i) {
        S.step(0.05f);
        const TaxiPlane& w = S.planes()[0];
        if (w.phase == TaxiPlane::Flight) {
            flew = true;
            top = std::max(top, w.agl); max_bank = std::max(max_bank, std::abs(w.bank));
            max_pitch = std::max(max_pitch, w.pitch); min_pitch = std::min(min_pitch, w.pitch);
            if (prev.phase == TaxiPlane::Flight && w.agl < 30.0f) max_sink = std::max(max_sink, (prev.agl - w.agl) / 0.05f);
            // the runway is not free the first time it comes to its turn to final: it goes round
            if (!busy_done && w.agl > P.circuit_h - 1.0f && w.pos.x > N.rwy_x1 + 1000.0f) { S.set_runway_busy(true); busy_done = true; }
        }
        if (busy_done && S.take_log().find("goes round") != std::string::npos) S.set_runway_busy(false);
        if (prev.phase == TaxiPlane::Flight && w.phase == TaxiPlane::Rollout) touch_x = w.pos.x;
        if (w.phase == TaxiPlane::Rollout) REQUIRE(w.gear < 0.01f);          // on its wheels
        if (w.phase == TaxiPlane::Flight && w.agl > P.circuit_h - 1.0f) REQUIRE(w.gear > 0.99f);
        if (flew && w.phase == TaxiPlane::Parked) break;
        prev = w;
    }
    INFO("seconds " << i * 0.05f << " top " << top << " bank " << max_bank << " pitch " << min_pitch << " .. " << max_pitch << " touch-down x " << touch_x << " sink " << max_sink);
    REQUIRE(flew);
    CHECK(busy_done);
    CHECK(S.planes()[0].phase == TaxiPlane::Parked);
    CHECK(N.nodes()[size_t(S.planes()[0].at)].kind == TaxiKind::Stand);
    CHECK(std::abs(top - P.circuit_h) < 1.0f);
    CHECK(max_bank > 0.5f); CHECK(max_bank < 1.06f);
    CHECK(max_pitch < 0.36f); CHECK(min_pitch > -0.12f);
    CHECK(std::abs(touch_x - (N.rwy_x1 - P.aim_in)) < 8.0f);        // on the aiming point
    CHECK(max_sink < 6.0f);
    CHECK_FALSE(S.runway_held());
}

TEST_CASE("another machine follows what the authority sends", "[taxi]") {
    const TaxiNet N = the_net();
    TaxiSim A(N), B(N);
    A.set_fast(true);
    A.populate(9u, 3);
    B.populate(1u, 0);
    std::vector<uint8_t> m;
    for (int i = 0; i < 4000; ++i) {
        A.step(0.05f);
        if (i % 2 == 0) { A.serialize(m); REQUIRE(B.apply(m.data(), m.size())); }
        B.step(0.05f);
    }
    REQUIRE(B.replica());
    REQUIRE(B.planes().size() == 3);
    for (size_t k = 0; k < 3; ++k) {
        CHECK(glm::distance(A.planes()[k].pos, B.planes()[k].pos) < 1.0f + 0.11f * A.planes()[k].speed);      // (a step's way ahead or behind at most)
        CHECK(A.planes()[k].phase == B.planes()[k].phase);
        CHECK(A.planes()[k].lights == B.planes()[k].lights);
    }
    CHECK_FALSE(B.apply(m.data(), m.size() - 1));
    m[0] = 9;
    CHECK_FALSE(B.apply(m.data(), m.size()));
}

TEST_CASE("A runway incursion after clearance triggers a continuous climb and a second landing", "[taxi][air]") {
    const TaxiNet N = the_net();
    TaxiSim sim(N);
    sim.populate(11u, 1);
    sim.set_idle(0, 1e9f);
    REQUIRE(sim.send(0, TaxiSim::Fly));
    bool blocked = false, climbed = false, landed = false;
    for (int step = 0; step < 48000; ++step) {
        const auto before = sim.planes()[0];
        sim.step(.05f);
        const auto& w = sim.planes()[0];
        if (!blocked && w.phase == TaxiPlane::Flight && sim.runway_held() &&
            w.agl < 70.f && w.agl > 45.f && w.agl < before.agl) {
            blocked = true;
            sim.set_runway_busy(true);
        }
        if (blocked && !climbed) {
            REQUIRE(w.phase == TaxiPlane::Flight);
            REQUIRE(std::abs(w.agl - before.agl) < 2.f);
            REQUIRE(glm::distance(w.pos, before.pos) < 10.f);
            if (w.agl > 130.f) {
                climbed = true;
                sim.set_runway_busy(false);
            }
        }
        if (w.phase == TaxiPlane::Rollout) landed = true;
        if (landed && w.phase == TaxiPlane::Parked) break;
    }
    REQUIRE(blocked);
    REQUIRE(climbed);
    REQUIRE(landed);
    REQUIRE(sim.planes()[0].phase == TaxiPlane::Parked);
    CHECK_FALSE(sim.runway_held());
}

TEST_CASE("Regional jet glazing sits in open frames on both sides of the aircraft", "[airfield]") {
    const auto parts = game::load_mesh_groups(VIBE_SOURCE_DIR "/levels/city/airfield/regional.mesh");
    // Probe the visible surface through the middle of each opening in aircraft space.
    // Back faces are culled in the game. A buried or reversed pane fails this test.
    auto surface = [&](glm::vec3 eye, glm::vec3 dir, bool boarding = false) {
        float nearest = 1.f; // stop the probe before the far wall
        std::string material;
        for (const auto& g : parts) {
            if (g.name.starts_with(boarding ? "cls_" : "air_")) continue;
            const auto& m = g.mesh;
            for (size_t i = 0; i + 2 < m.idx.size(); i += 3) {
                const auto a = m.verts[m.idx[i]].p;
                const auto b = m.verts[m.idx[i+1]].p;
                const auto c = m.verts[m.idx[i+2]].p;
                glm::vec2 uv;
                float t;
                if (glm::intersectRayTriangle(eye, dir, a, b, c, uv, t) && t > 0 && t < nearest &&
                    glm::dot(glm::cross(b-a,c-a),dir) < 0) {
                    nearest = t;
                    material = g.name;
                }
            }
        }
        return material;
    };
    for (float side : {-1.f,1.f}) {
        for (int i = 0; i < 9; ++i) {
            CAPTURE(side,i);
            const float z = .73f*i-3.95f;
            CHECK(surface({side*1.6f,2.37f,z},{-side,0,0}) == "jet_g_glass_t");
            CHECK(surface({side*1.6f,2.37f,z+.31f},{-side,0,0}) == "jet_g_white");
        }
        for (float angle : {.19f,.65f,1.24f}) {
            CAPTURE(side,angle);
            const glm::vec3 radial(side*std::cos(angle),0,-1.6f*std::sin(angle));
            CHECK(surface(glm::vec3(0,2.63f,-5.62f)+radial*1.5f,-radial) == "jet_g_glass_t");
        }
    }
    const glm::vec3 eye(1.6f,2.4f,-5.f), dir(-1,0,0);
    CHECK(surface(eye,dir) == "cls_g_white");
    CHECK(surface(eye,dir,true).empty());
    for (float y : {1.56f,2.1f,3.12f,3.25f}) {
        // The hole must extend from the sill past the player's head.
        CHECK(surface({1.6f,y,-5.f},{-1.6f,0,0},true).empty());
    }
}

TEST_CASE("Parked service vehicles leave the passenger stand and connector clear", "[airfield][taxi]") {
    std::ifstream spots(std::string(VIBE_SOURCE_DIR)+"/levels/city/airfield/vehicles.spots");
    REQUIRE(spots.good());
    bool tender=false;
    for (std::string line;std::getline(spots,line);) {
        std::istringstream row(line);
        std::string type,model;
        float x,y;
        if (!(row>>type) || type!="car") continue;
        REQUIRE(bool(row>>model>>x>>y));
        CAPTURE(model,x,y);
        CHECK_FALSE(npc::blocks_regional_connector({kOrigin.x+x,66.f,kOrigin.y-y}));
        tender |= model=="crashtender";
    }
    REQUIRE(tender);
    CHECK(npc::blocks_regional_connector({1312,66,-448}));
}

TEST_CASE("Daytime traffic launches from the stands and shares the strip with returning passengers", "[taxi][airfield]") {
    const auto net=the_net();
    TaxiSim sim(net);
    sim.populate(0x7A21u,3);
    npc::Regional f;
    bool departure=false, climb=false, arrival=false, overlap=false;
    for (int i=0;i<2000*20;++i) {
        bool blocked=false;
        for (const auto& a:sim.planes()) {
            blocked |= a.agl<5 && std::abs(a.pos.x-1300)<16 && a.pos.z<-367 && a.pos.z>-531;
            departure |= a.agl>50 && a.phase==TaxiPlane::Flight;
        }
        const bool held=npc::step_regional(f,sim,.05f,14.f,false,blocked);
        if (!i) REQUIRE(f.phase==npc::Regional::Stand);
        sim.set_runway_busy(held);
        sim.step(.05f);
        overlap |= held && sim.runway_held();
        climb |= f.phase==npc::Regional::Climb && f.p.y>npc::Regional::ground+100;
        arrival |= f.phase==npc::Regional::Approach && f.p.x>21000;
    }
    CHECK(departure);
    CHECK(climb);
    CHECK(arrival);
    CHECK_FALSE(overlap);
    CHECK(f.arrivals>=2);
}

TEST_CASE("A passenger boards inside, follows the aisle through takeoff and exits with the jet's momentum", "[airfield][taxi]") {
    npc::Regional r;
    r.start(npc::Regional::Stand);
    r.t=r.visit-2;
    REQUIRE_FALSE(r.board(r.p+glm::vec3(1.7f,1.8f,-5)));
    REQUIRE_FALSE(r.board(r.p+glm::vec3(0,0,0)));
    REQUIRE(r.board(r.p+glm::vec3(0,r.deck+.9f,0)));
    r.walk(1,0,0,10);
    CHECK(r.aisle==-5);
    for (int i=0;i<2500 && !r.can_jump();++i) {
        r.step(.05f,14,false,false);
        CHECK(glm::distance(r.passenger_centre(),r.p)<6.f);
    }
    REQUIRE(r.can_jump());
    glm::vec3 centre,velocity;
    r.jump(centre,velocity);
    CHECK_FALSE(r.passenger);
    CHECK(centre.z<r.p.z-2);
    CHECK(velocity.x<-60);
    CHECK(velocity.z<-5);
}

TEST_CASE("The shuttle and passengers have actual world slots even at maximum traffic", "[taxi][airfield]") {
    npc::World world;
    REQUIRE(world.load_site(std::string(VIBE_SOURCE_DIR)+"/levels/city/places/service_station/gasstation.nav",glm::vec3(0)));
    REQUIRE(world.add_site(std::string(VIBE_SOURCE_DIR)+"/levels/city/places/airfield/airfield.nav",glm::vec3(1300,66,-500)));
    npc::Road road;
    road.length=18000;
    road.at=[](float s,glm::vec3& p,glm::vec2& d) {
        p={40,0,s}; d={0,1}; return true;
    };
    world.set_road(road);
    world.populate(9,npc::kMaxAgents);
    REQUIRE(world.agent_count()==npc::kMaxAgents);
    npc::Regional f;
    f.start(npc::Regional::Stand);
    f.t=190.f;
    world.set_eyes({f.shuttle()});
    world.set_regional(f);
    world.update(npc::kStep);
    int walkers=0, buses=0;
    for (const auto& a:world.state()) {
        if (a.hidden || glm::distance(a.pos,f.shuttle())>24.f) continue;
        if (a.kind==npc::Kind::Person && a.pose==npc::Pose::Walk) ++walkers;
        if (a.kind==npc::Kind::Car && (a.style&npc::kCarBus)) ++buses;
    }
    CHECK(walkers==npc::Regional::seats);
    CHECK(buses==1);

    // Nothing pushes them out of the bus they walk through, or off the
    // stairs: every step shows them where the timetable has them.
    {
        std::vector<size_t> who;
        for (size_t i=0;i<world.state().size();++i)
            for (int id=0;id<npc::Regional::passengers;++id)
                if (!world.state()[i].hidden && world.state()[i].kind==npc::Kind::Person &&
                    glm::distance(world.state()[i].pos,f.rider(id).pos)<.6f) who.push_back(i);
        REQUIRE(who.size()==size_t(npc::Regional::passengers));
        int walked=0;
        for (f.t=8.f;f.t<200.f;f.t+=.1f) {
            world.set_regional(f);
            world.update(npc::kStep);
            for (int id=0;id<npc::Regional::passengers;++id) {
                const auto r=f.rider(id);
                if (!r.own_floor || r.speed<=.05f) continue;
                CAPTURE(id,f.t);
                float nearest=100;
                for (const size_t i:who) nearest=std::min(nearest,glm::distance(world.state()[i].pos,r.pos));
                CHECK(nearest<.01f);
                ++walked;
            }
        }
        CHECK(walked>400);
    }

    // Check what the animation renderer receives, including the floor to
    // cushion transition. The groups have separate rows during turnaround.
    for (float time : {0.f, 2.f, 200.6f, 202.f}) {
        f.t=time;
        world.set_regional(f);
        world.update(npc::kStep);
        int seated=0, rising=0, sitting=0, waiting=0;
        for (const auto& a:world.state()) {
            if (a.hidden || a.kind!=npc::Kind::Person) continue;
            if (a.pose==npc::Pose::Sit) for (int i=0;i<npc::Regional::seats;++i) {
                for (int id : {i, i+npc::Regional::seats})
                    if (glm::distance(a.pos,npc::Regional::pickup(id)+glm::vec3(0,.5f,0))<.01f) ++waiting;
                const auto seat=f.cabin_seat(i);
                if (glm::distance(a.pos,seat.pos+glm::vec3(0,seat.seat_lift,0))<.01f) ++seated;
            }
            if (glm::distance(a.pos,f.p)>7 || std::abs(a.aim.y-f.p.y-npc::Regional::cushion)>.01f) continue;
            if (a.act==npc::Act::StandUp) ++rising;
            if (a.act==npc::Act::SitDown) ++sitting;
        }
        CHECK(waiting==npc::Regional::seats);
        if (time==0 || time==202) CHECK(seated==npc::Regional::seats);
        if (time==2) CHECK(rising>=1);
        if (time==200.6f) CHECK(sitting>=1);
    }
}

TEST_CASE("Walk from the apron into the GH-08 and keep the stairs until the visitor clears", "[taxi][airfield]") {
    using R=npc::Regional;
    R f;
    f.start(R::Stand);
    f.t=201;
    std::vector<collision::AABB> boxes{{{1280,65,-530},{1320,R::ground,-490}}};
    f.walk_boxes([&](auto lo,auto hi) { boxes.push_back({lo,hi}); });
    game::Player player;
    player.position=f.p+glm::vec3(4.5f,.9f,-5);
    game::PlayerInput input{};
    auto tick=[&]{ game::update_player(player,input,boxes,1.f/120); };
    for (int i=0;i<20;++i) tick();
    input.ax=-.5f;
    for (int i=0;i<450 && player.position.x>f.p.x+.02f;++i) tick();
    REQUIRE(std::abs(player.position.x-f.p.x)<.06f);
    REQUIRE(std::abs(player.position.y-(R::ground+R::deck+.9f))<.015f);
    input.ax=0; input.ay=-1;
    for (int i=0;i<280;++i) tick();
    REQUIRE(player.position.z>f.p.z+1);
    REQUIRE(player.position.z<f.p.z+2.65f);
    f.visitor=f.aboard(player.position);
    f.step(20,14,false,false);
    REQUIRE(f.stairs());
    input.ay=.5f;
    for (int i=0;i<580 && player.position.z>f.p.z-5;++i) tick();
    REQUIRE(std::abs(player.position.z-f.p.z+5)<.055f);
    input.ay=0; input.ax=.5f;
    for (int i=0;i<370 && player.position.x<f.p.x+5;++i) tick();
    REQUIRE(player.position.x>=f.p.x+5);
    REQUIRE(std::abs(player.position.y-(R::ground+.9f))<.015f);
    f.visitor=f.aboard(player.position);
    f.step(3,14,false,false);
    REQUIRE(f.phase==R::Push);
    f.walk_boxes([](auto,auto){ FAIL("parked collision left behind"); });
}

TEST_CASE("Regional service waits at night, shares the runway and returns after a full transfer", "[taxi][airfield]") {
    using R = npc::Regional;
    R r;
    r.step(90, 2, false, false);
    REQUIRE(r.phase == R::Away);
    r.step(90, 13, true, false);
    REQUIRE(r.phase == R::Away);
    r.step(.05f, 13, false, false);
    REQUIRE(r.p.x >= 21379);
    REQUIRE(r.held());
    bool atDoor=false, boarded=false, climbed=false;
    float jump=0;
    for (int k=0;k<20000 && r.phase!=R::Away;k++) {
        const auto p=r.p;
        r.step(.1f, 14, false, false);
        jump=std::max(jump,glm::distance(p,r.p));
        if (r.phase==R::Stand && r.t>84 && r.t<85) {
            REQUIRE_FALSE(r.held());
            REQUIRE(r.doors());
            for (int i=0;i<4;i++) {
                REQUIRE(r.rider(i).visible);
                REQUIRE(r.rider(i).pos.x>1348);
                REQUIRE(r.rider(i).speed>0);
            }
            atDoor=true;
        }
        if (r.phase==R::Stand && r.t>202)
            boarded=r.rider(0).seat_lift>0 && r.rider(R::seats).seat_lift>0;
        if (r.phase==R::Climb && r.p.y>200) climbed=true;
    }
    REQUIRE(jump<14);
    REQUIRE(atDoor);
    REQUIRE(boarded);
    REQUIRE(climbed);
    REQUIRE(r.phase==R::Away);
    r.step(160,15,false,false);
    REQUIRE(r.journey==2);
    r.step(.1f,15,true,false);
    REQUIRE(r.phase==R::Missed);
    const auto alt=r.p.y;
    r.step(10,15,false,false);
    REQUIRE(r.p.y>alt);
}

TEST_CASE("GH-08 spools separately during pushback and responds to taxi loads and holds", "[airfield][taxi][sound]") {
    using R = npc::Regional;
    R f;
    RegionalPower power;
    constexpr float dt=1.f/60;
    const auto run = [&](float seconds,bool blocked=false) {
        for (int i=0;i<int(std::round(seconds/dt));++i) {
            f.step(dt,14,false,blocked);
            power.step(f,dt);
        }
    };
    f.start(R::Stand);
    run(5);
    REQUIRE(power.apu>.99f);
    CHECK(power.engine[0].n1==0);
    CHECK(power.engine[1].n1==0);
    CHECK(std::abs(glm::distance(power.engine[0].at,power.engine[1].at)-3.3f)<.001f);
    f.t=R::visit;
    run(4);
    REQUIRE(f.phase==R::Push);
    CHECK(power.engine[1].n1>power.engine[0].n1+.08f);
    run(8);
    CHECK(power.engine[0].n1>.21f);
    CHECK(power.engine[1].n1<.24f);
    run(15);
    REQUIRE(f.phase==R::LineUp);
    // Runway speed has not been set yet, but it is moving at 5 m/s.
    CHECK(f.v==0);
    CHECK(std::abs(power.speed-5)<.05f);
    const float steady=power.engine[0].n1;
    run(6,true);
    const float held=power.engine[0].n1;
    CHECK(std::abs(held-RegionalPower::idle)<.01f);
    CHECK(steady>held+.035f);
    run(1);
    CHECK(power.engine[0].n1>steady+.025f);
    CHECK(power.engine[0].n1<.5f);
    run(29);
    REQUIRE(f.phase==R::Depart);
    CHECK(power.engine[0].n1>.91f);
    f.start(R::Away);
    power.step(f,dt);
    CHECK_FALSE(power.live);
    CHECK(power.engine[0].n1==0);
}

TEST_CASE("GH-08 reverses on rollout and winds down at its stand", "[airfield][taxi][sound]") {
    using R = npc::Regional;
    R f;
    f.p={1260,R::ground+7,-330};
    f.yaw=-R::pi*.5f;
    f.start(R::Approach);
    RegionalPower power;
    float reverse=0, rollout=0;
    for (int i=0;i<4000 && f.phase!=R::Stand;++i) {
        f.step(.05f,14,false,false);
        power.step(f,.05f);
        if (f.phase==R::Roll) {
            reverse=std::max(reverse,power.reverse);
            rollout=std::max(rollout,power.engine[1].n1);
        }
        if (f.phase==R::Backtrack) REQUIRE(power.reverse<.01f);
    }
    REQUIRE(reverse>.98f);
    REQUIRE(rollout>.60f);
    REQUIRE(f.phase==R::Stand);
    CHECK(power.engine[0].n1>.18f);
    for (int i=0;i<300;++i) {
        f.step(.05f,14,false,false);
        power.step(f,.05f);
    }
    CHECK(power.engine[0].n1<.001f);
    CHECK(power.engine[1].n1<.001f);
    CHECK(power.apu>.99f);
}

TEST_CASE("GH-08 turbine loudness follows fan rpm and its rear exhaust", "[airfield][sound]") {
    const auto rms=[](float n1,float direction) {
        RegionalFan engine{49};
        float block[512];
        double energy=0;
        float peak=0;
        for (int k=0;k<50;++k) {
            engine.render(block,512,{n1,direction,0,0});
            for (float v:block) {
                if (k>=10) energy+=v*v;
                peak=std::max(peak,std::abs(v));
            }
        }
        REQUIRE(peak<.85f);
        return std::sqrt(energy/(40*512));
    };
    const double idle=rms(RegionalPower::idle,0), taxi=rms(.31f,0), rolling=rms(.44f,0),
                 takeoff=rms(.985f,0), ahead=rms(.85f,1), behind=rms(.85f,-1);
    CAPTURE(idle,taxi,rolling,takeoff,ahead,behind);
    CHECK(rms(0,0)==0);
    CHECK(idle>.008);
    CHECK(taxi>1.45*idle);
    CHECK(rolling>1.4*taxi);
    CHECK(takeoff>2*rolling);
    CHECK(behind>1.16*ahead);
}

// Every tenth of a second of so many seconds.
static std::vector<float> tenths(float seconds) {
    std::vector<float> all;
    for (int i=0;i*.1f<seconds;++i) all.push_back(i*.1f);
    return all;
}

TEST_CASE("The airside hall has headroom, seats and a clear two-way walk to the shuttle", "[airfield][taxi]") {
    using R = npc::Regional;
    std::ifstream input(VIBE_SOURCE_DIR "/levels/city/places/airfield/airfield.col");
    REQUIRE(input.good());
    struct Box { glm::vec3 lo, hi; };
    std::vector<Box> hall;
    for (std::string line;std::getline(input,line);) {
        std::istringstream row(line);
        std::string type;
        Box b;
        if (!(row>>type) || type!="box") continue;
        REQUIRE(bool(row>>b.lo.x>>b.lo.y>>b.lo.z>>b.hi.x>>b.hi.y>>b.hi.z));
        b.lo+=glm::vec3(kOrigin.x,66,kOrigin.y);
        b.hi+=glm::vec3(kOrigin.x,66,kOrigin.y);
        if (b.hi.x>=1345 && b.lo.x<=1371 && b.hi.z>=-512 && b.lo.z<=-491 && b.hi.y>66.23f)
            hall.push_back(b);
    }
    const auto contains=[](const Box& b, glm::vec3 p,float radius) {
        return p.x>=b.lo.x-radius && p.x<=b.hi.x+radius &&
               p.z>=b.lo.z-radius && p.z<=b.hi.z+radius;
    };
    for (float x : {1354.f,1361.f,1368.f}) for (float z : {-495.f,-501.5f,-507.f}) {
        for (const auto& b:hall)
            if (contains(b,{x,0,z},0) && b.hi.y>69.5f) REQUIRE(b.lo.y>71.7f);
    }
    for (int id=0;id<R::passengers;++id) {
        CAPTURE(id);
        const auto seat=R::pickup(id);
        REQUIRE(std::any_of(hall.begin(),hall.end(),[&](const Box& b){
            return contains(b,seat,0) && std::abs(b.hi.y-seat.y-.5f)<.01f;
        }));
        for (bool leaving : {false,true}) for (const auto trip=R::hall_trip(id,leaving); float s : tenths(trip.total())) {
            const auto walker=trip.at(s,leaving);
            if (!walker.speed) continue;
            for (const auto& b:hall) {
                if (b.lo.y<68 && contains(b,walker.pos,.22f)) {
                    CAPTURE(leaving,walker.pos.x,walker.pos.z,b.lo.x,b.lo.z,b.hi.x,b.hi.z);
                    FAIL("passenger route intersects airport furniture or a wall");
                }
            }
        }
    }
}

TEST_CASE("Regional passengers use the departure hall and return on a later service", "[taxi][airfield]") {
    using R = npc::Regional;
    R f;
    for (int visit = 0; visit < 3; ++visit) {
        const int in = (visit%2)*R::seats, out = R::seats-in;
        f.start(R::Missed);
        REQUIRE(f.rider(out).visible);
        REQUIRE_FALSE(f.rider(in).visible);
        f.start(R::Stand);
        REQUIRE(f.rider(out).pos == R::pickup(out));
        bool west=false, aisle=false, shelter=false;
        float closest=100, aboard=100, jump=0;
        for (int step=0; step<2040; ++step) {
            f.t = .1f*step;
            int seated=0;
            for (int i=0; i<R::passengers; ++i) {
                if (f.riding(i)) ++seated;
                const auto a=f.rider(i);
                if (!a.visible) continue;
                if (i==in) {
                    west |= std::abs(a.pos.x-1350)<.1f && std::abs(a.pos.z+501.5f)<1;
                    aisle |= std::abs(a.pos.z+499.5f)<.1f && std::abs(a.pos.x-1366.5f)<1;
                    shelter |= a.pos==R::pickup(in);
                }
                for (int j=0;j<i;++j) {
                    const auto b=f.rider(j);
                    if (b.visible) (a.aboard && b.aboard ? aboard : closest)=std::min(a.aboard && b.aboard ? aboard : closest,glm::distance(a.pos,b.pos));
                }
                R next=f;
                next.t+=.1f;
                const auto b=next.rider(i);
                if (b.visible && !f.riding(i) && !next.riding(i)) jump=std::max(jump,glm::distance(a.pos,b.pos));
            }
            if (seated>R::seats) FAIL("shuttle seat assigned twice");
        }
        REQUIRE(west);
        REQUIRE(aisle);
        REQUIRE(shelter);
        REQUIRE(jump<.15f);
        REQUIRE(closest>.65f);
        REQUIRE(aboard>.65f);
        f.start(R::Push);
        REQUIRE(f.rider(in).visible);
        REQUIRE(f.rider(out).seat_lift>0);
        f.step(3,13,false,false);
        for (int j=0;j<R::seats;++j) {
            const auto aboard=f.rider(out+j), inHall=f.rider(in+j);
            CHECK(aboard.visible);
            CHECK(aboard.seat_lift>0);
            CHECK(std::abs(std::abs(aboard.pos.x-f.p.x)-R::seatX)<.001f);
            CHECK(inHall.pos==R::pickup(in+j));
            CHECK(inHall.seat_lift>0);
        }
    }
}

// "The animation of people stepping in the airplane is a bit broken. From walking instant at higher position." The feet were
// looked up in a world without the stairs: held on the apron for the first 0.4 m of the climb, then put up in one go. And from
// the pavement to the seat in the shuttle there was nothing in between.
TEST_CASE("Passengers climb the jet's stairs and the bus's step without a jump in height, place or heading", "[taxi][airfield]") {
    using R = npc::Regional;
    constexpr float dt=1.f/60;
    R f;
    for (int visit=0;visit<2;++visit) {
        f.start(R::Missed);
        f.start(R::Stand);
        NpcFeet feet;
        std::vector<npc::View> views(R::passengers);
        std::vector<glm::vec3> shown(R::passengers);
        std::vector<R::Rider> last(R::passengers);
        int climbing=0, inBus=0;
        for (int k=0;k*dt<R::visit-1.1f;++k) {
            f.t=1.1f+k*dt;
            for (int i=0;i<R::passengers;++i) {
                const auto r=f.rider(i);
                auto& v=views[size_t(i)];
                REQUIRE(r.visible);
                const bool onFoot=r.seat_lift<=0 && r.progress>=1;
                v.pos=r.pos; v.pose=onFoot ? npc::Pose::Walk : npc::Pose::Sit;
                v.mood=r.own_floor ? npc::kOwnFloor : 0;
            }
            // An apron and a hall floor; nothing solid for the stairs and the bus, as in the game.
            feet.place(views,dt,{1320,68,-505},false,[](glm::vec3){ return npc::kNoSolid; },
                       [](float x,float) { return glm::mix(R::ground,66.2f,std::clamp((x-1348.f)/1.7f,0.f,1.f)); },[](float,float,float,float){ return npc::kNoSolid; });
            for (int i=0;i<R::passengers;++i) {
                const auto r=f.rider(i);
                const auto at=views[size_t(i)].pos;
                const bool ride=f.riding(i), onFoot=r.seat_lift<=0 && r.progress>=1;
                if (k && !ride && last[size_t(i)].visible) {
                    CAPTURE(visit,i,f.t,at.x,at.y,at.z);
                    const auto& b=last[size_t(i)];
                    REQUIRE(std::abs(at.y-shown[size_t(i)].y)<.02f);
                    REQUIRE(glm::distance(r.pos,b.pos)<.03f);
                    REQUIRE(std::abs(std::remainder(r.yaw-b.yaw,2*R::pi))<.13f);
                    REQUIRE(std::abs(r.speed-b.speed)<.08f);
                }
                if (onFoot && r.own_floor) {
                    CAPTURE(visit,i,f.t,at.x,at.y,at.z);
                    REQUIRE(std::abs(at.y-r.pos.y)<.03f);
                    if (r.aboard) ++inBus;
                    else if (at.y<f.p.y+R::deck-.05f) {
                        // A tread is under every foot, within half a riser and a bit.
                        ++climbing;
                        if (at.x-f.p.x>1.2f && at.x-f.p.x<3.6f) CHECK(r.speed<.7f);
                        CHECK(std::abs(f.floor(at.x,at.z,at.y,f.p.y)-at.y)<.115f);
                    }
                }
                shown[size_t(i)]=at;
                last[size_t(i)]=r;
                if (ride) last[size_t(i)].visible=false;
            }
        }
        CHECK(climbing>4*4*60);
        CHECK(inBus>4*4*60);
        // Everybody has sat down before the doors close, on both sides, and when a visitor holds the clock.
        for (float t : {R::busOut-1,R::busBack-1}) { f.t=t; int n=0; for (int i=0;i<R::passengers;++i) n+=f.riding(i); CHECK(n==R::seats); }
        f.t=R::visit-2;
        for (int i=0;i<R::passengers;++i) { CHECK(f.rider(i).seat_lift>0); CHECK(f.rider(i).progress>=1); }
        for (float t=0;t<R::visit;t+=.25f) {      // nobody goes through a closed door or a moving bus
            f.t=t;
            for (int i=0;i<R::passengers;++i) if (const auto r=f.rider(i); r.aboard && r.speed>.05f) { CAPTURE(t,i); CHECK(f.doors()); }
        }
    }
}
