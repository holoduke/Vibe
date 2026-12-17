// The flight model a player flies (engine/flight_model.h): take-off, level flight with the stick let go,
// the stall, landings soft and hard, a belly landing, turns.
#include "engine/flight_model.h"
#include "engine/trainer_sound.h"
#include "engine/trainer_climb.h"
#include "engine/trainer_tail.h"
#include "engine/net/net_state.h"

#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include <cmath>

using namespace vibe::flight;

namespace {
constexpr float kDt = 1.0f / 120.0f;
Ground flat(float h = 0.0f) {
    Ground g;
    g.height = [h](float, float) { return h; };
    g.water = [](float, float) { return false; };
    return g;
}
State parked(const Airframe& a) {
    State s;
    s.pos = glm::vec3(0.0f, a.gear_h, 0.0f);
    s.fwd = glm::vec3(1.0f, 0.0f, 0.0f); s.up = glm::vec3(0.0f, 1.0f, 0.0f);
    s.on_ground = true;
    return s;
}
State flying(const Airframe&, float speed, float alt) {
    State s;
    s.pos = glm::vec3(0.0f, alt, 0.0f);
    s.fwd = glm::vec3(1.0f, 0.0f, 0.0f); s.up = glm::vec3(0.0f, 1.0f, 0.0f);
    s.vel = s.fwd * speed;
    s.on_ground = false;
    return s;
}
void run(State& s, const Controls& c, const Airframe& a, const Ground& g, float secs) {
    for (int i = 0; i < int(secs / kDt) && !s.crashed; ++i) step(s, c, a, g, kDt);
}
}  // namespace

TEST_CASE("the stall speed of the default airframe is a light jet's", "[flight]") {
    const Airframe a;
    const float vs = stall_speed(a);
    REQUIRE(vs > 45.0f);
    REQUIRE(vs < 65.0f);
}

TEST_CASE("standing still with the throttle closed it stays put on its gear", "[flight]") {
    const Airframe a; State s = parked(a);
    Controls c; c.throttle = 0.0f; c.brake = 1.0f;
    run(s, c, a, flat(), 5.0f);
    REQUIRE_FALSE(s.crashed);
    REQUIRE(s.on_ground);
    REQUIRE(glm::length(s.vel) < 0.1f);
    REQUIRE(std::abs(s.pos.y - a.gear_h) < 0.01f);
}

TEST_CASE("full power down the runway, the stick back at take-off speed: it lifts off within a kilometre", "[flight]") {
    const Airframe a; State s = parked(a);
    Controls c; c.throttle = 1.0f; c.afterburner = true;
    float lifted_at = -1.0f;
    for (int i = 0; i < int(60.0f / kDt) && !s.crashed; ++i) {
        const float sp = glm::length(s.vel);
        c.pitch = sp > 1.15f * stall_speed(a) ? 0.6f : 0.0f;
        step(s, c, a, flat(), kDt);
        if (!s.on_ground && lifted_at < 0.0f) lifted_at = s.pos.x;
        if (s.pos.y > 60.0f) break;
    }
    REQUIRE_FALSE(s.crashed);
    REQUIRE(lifted_at > 100.0f);
    REQUIRE(lifted_at < 1000.0f);
    REQUIRE(s.pos.y > 30.0f);
}

TEST_CASE("cruising with the stick let go it holds its height within a few metres a second", "[flight]") {
    const Airframe a; State s = flying(a, 150.0f, 500.0f);
    Controls c; c.throttle = 0.35f; c.gear_down = false;
    run(s, c, a, flat(), 3.0f);              // (settles)
    const float y0 = s.pos.y;
    run(s, c, a, flat(), 10.0f);
    REQUIRE_FALSE(s.crashed);
    REQUIRE(std::abs(s.pos.y - y0) < 60.0f);
    REQUIRE(std::abs(bank_angle(s)) < 0.1f);
}

TEST_CASE("held in a bank with the stick let go it turns and keeps flying", "[flight]") {
    const Airframe a; State s = flying(a, 160.0f, 800.0f);
    Controls c; c.throttle = 0.6f; c.gear_down = false;
    c.roll = 0.5f; run(s, c, a, flat(), 0.8f);        // (into a bank of some 50 degrees)
    c.roll = 0.0f;
    const glm::vec3 f0 = s.fwd;
    run(s, c, a, flat(), 6.0f);
    REQUIRE_FALSE(s.crashed);
    REQUIRE(glm::dot(glm::normalize(glm::vec3(s.fwd.x, 0, s.fwd.z)), glm::normalize(glm::vec3(f0.x, 0, f0.z))) < 0.95f);   // (it has turned)
    REQUIRE(s.pos.y > 500.0f);
}

TEST_CASE("slow with the stick held back it stalls: the nose drops and it loses height", "[flight]") {
    const Airframe a; State s = flying(a, 70.0f, 1000.0f);
    Controls c; c.throttle = 0.0f; c.pitch = 1.0f; c.gear_down = false;
    run(s, c, a, flat(), 30.0f);             // (it zooms up on its speed first, then sinks)
    REQUIRE_FALSE(s.crashed);
    REQUIRE(s.pos.y < 1000.0f);
    REQUIRE(angle_of_attack(s) < a.alpha_stall + 0.25f);
}

TEST_CASE("a gentle touch-down with the gear down rolls out and stops with the brakes", "[flight]") {
    const Airframe a; State s = flying(a, 70.0f, a.gear_h + 0.5f);
    s.vel.y = -2.0f;
    Controls c; c.throttle = 0.0f; c.gear_down = true;
    run(s, c, a, flat(), 1.0f);
    REQUIRE_FALSE(s.crashed);
    REQUIRE(s.on_ground);
    c.brake = 1.0f;
    run(s, c, a, flat(), 40.0f);
    REQUIRE_FALSE(s.crashed);
    REQUIRE(glm::length(s.vel) < 1.0f);
}

TEST_CASE("coming down at 10 m/s is a crash", "[flight]") {
    const Airframe a; State s = flying(a, 80.0f, a.gear_h + 0.3f);
    s.vel.y = -10.0f;
    Controls c; c.gear_down = true;
    run(s, c, a, flat(), 1.0f);
    REQUIRE(s.crashed);
    REQUIRE(s.impact > 6.0f);
}

// (2026-12-04: a gentle touch-down with the gear up is a belly landing - it slides to a stop, scraping;
//  it was a crash outright)
TEST_CASE("a gentle touch-down with the gear up is a belly landing: it slides to a stop on its belly, scraping", "[flight][air]") {
    const Airframe a; State s = flying(a, 70.0f, a.belly_h + 0.3f);
    s.vel.y = -1.0f;
    Controls c; c.gear_down = false;
    float scraped = 0.0f;
    for (int i = 0; i < int(20.0f / kDt) && !s.crashed; ++i) { step(s, c, a, flat(), kDt); scraped = std::max(scraped, s.scrape); }
    REQUIRE_FALSE(s.crashed);
    REQUIRE(s.belly);
    REQUIRE(s.on_ground);
    REQUIRE(scraped > 40.0f);                               // (it scraped at landing speed)
    REQUIRE(glm::length(s.vel) < 1.0f);                     // (0.45 g of metal on the ground: stopped well within 20 s)
    REQUIRE(std::abs(s.pos.y - a.belly_h) < 0.05f);         // (lower than on its wheels)
}

TEST_CASE("the gear half out at touch-down does not carry it: on its belly", "[flight][air]") {
    const Airframe a; State s = flying(a, 65.0f, a.belly_h + 0.2f);
    s.vel.y = -0.5f;
    Controls c; c.gear_down = true; c.gear_ext = 0.5f;
    run(s, c, a, flat(), 2.0f);
    REQUIRE_FALSE(s.crashed);
    REQUIRE(s.belly);
}

TEST_CASE("a hard or a fast touch-down with the gear up is a crash", "[flight][air]") {
    const Airframe a;
    State s = flying(a, 70.0f, a.belly_h + 0.3f); s.vel.y = -5.0f;          // (over 0.6 x crash_vs down)
    Controls c; c.gear_down = false;
    run(s, c, a, flat(), 1.0f);
    REQUIRE(s.crashed);
    State f = flying(a, kBellyMax + 20.0f, a.belly_h + 0.3f); f.vel.y = -1.0f;
    run(f, c, a, flat(), 1.0f);
    REQUIRE(f.crashed);
}

TEST_CASE("the flaps lower the stall speed and add drag; the gear out adds drag", "[flight][air]") {
    const Airframe a;
    REQUIRE(stall_speed(a, 0.0f, 1.0f) < stall_speed(a) * 0.92f);
    // the same speed and attitude, level: flaps and gear slow it down more over 5 s with the throttle closed
    auto slow_down = [&](float flaps, float gear) {
        State s = flying(a, 120.0f, 800.0f);
        Controls c; c.throttle = 0.0f; c.flaps = flaps; c.gear_ext = gear; c.gear_down = gear > 0.5f;
        run(s, c, a, flat(), 5.0f);
        return glm::length(s.vel);
    };
    const float clean = slow_down(0.0f, 0.0f), flapped = slow_down(1.0f, 0.0f), dirty = slow_down(1.0f, 1.0f);
    REQUIRE(flapped < clean - 1.0f);
    REQUIRE(dirty < flapped - 0.5f);
}

TEST_CASE("the nose wheel steers on the ground", "[flight]") {
    const Airframe a; State s = parked(a);
    s.vel = s.fwd * 10.0f;
    Controls c; c.throttle = 0.15f; c.yaw = 1.0f;
    run(s, c, a, flat(), 3.0f);
    REQUIRE_FALSE(s.crashed);
    REQUIRE(std::abs(s.fwd.z) > 0.3f);
    REQUIRE(std::abs(bank_angle(s)) < 0.05f);
}

TEST_CASE("trainer tail controls turn about their hinge pins and centre again", "[flight][trainer]") {
    using vibe::aircraft::TrainerTail;
    TrainerTail tail;
    tail.step(1.f/60.f, 1.f, 1.f);
    CHECK(tail.previous == glm::vec2(0));
    const auto first = tail.angles;
    tail.step(.4f, 1.f, 1.f);
    CHECK(tail.previous == first);
    for (bool rudder : {true, false}) {
        const auto m = tail.pose(tail.angles, rudder);
        const auto pin = rudder ? glm::vec4(0,1,tail.rudder_z,1)
                                : glm::vec4(1,tail.elevator_y,tail.elevator_z,1);
        CHECK(glm::length(m * pin - pin) < 1e-5f);
        const auto tip = pin + glm::vec4(0,0,.5f,0);
        const auto deflection = m * tip - pin;
        CHECK(deflection[rudder ? 0 : 1] > .18f);
        CHECK(std::abs(glm::length(deflection) - .5f) < 1e-5f);
    }
    tail.step(1.f, 0.f, 0.f);
    CHECK(glm::length(tail.angles) < .001f);
}

TEST_CASE("trainer rotates on a short strip and climbs under piston power", "[flight][trainer]") {
    const auto a = for_stand(4);
    REQUIRE(stall_speed(a) > 17.0f);
    REQUIRE(stall_speed(a) < 21.0f);
    State s = parked(a);
    Controls c;
    c.gear_down = false;
    c.throttle = 1;
    const auto ground = flat();
    float roll = -1;
    for (int i = 0; i < 20 * 120; ++i) {
        c.pitch = s.on_ground && s.vel.x > 22.0f ? 0.65f : 0.0f;
        step(s, c, a, ground, kDt);
        if (!s.on_ground && roll < 0) roll = s.pos.x;
    }
    CAPTURE(roll, s.pos.y, s.vel.x);
    REQUIRE_FALSE(s.crashed);
    REQUIRE_FALSE(s.belly);
    REQUIRE(roll > 60);
    REQUIRE(roll < 200);
    REQUIRE(s.pos.y > 15);
}

TEST_CASE("demonstration trainer climbs without losing flying speed", "[trainer][flight]") {
    const auto a = for_stand(5);
    State s = parked(a);
    Controls c;
    c.throttle = 1;
    const auto ground = flat();
    float slowest = 100;
    for (int i = 0; i < 65 * 120; ++i) {
        if (s.on_ground) c.pitch = s.vel.x > 1.15f * stall_speed(a) ? 0.55f : 0;
        else {
            trainer_climb(s, c, s.pos.y);
            slowest = std::min(slowest, glm::length(s.vel));
        }
        step(s, c, a, ground, kDt);
    }
    CAPTURE(slowest, s.pos.y, s.pos.z, s.vel.x);
    REQUIRE_FALSE(s.crashed);
    REQUIRE(slowest > stall_speed(a));
    REQUIRE(s.pos.y > 120);
    REQUIRE(s.pos.y < 165);
    REQUIRE(std::abs(bank_angle(s)) < .05f);
}

TEST_CASE("trainer has limited top speed, fixed gear and a seven-cylinder engine", "[flight][trainer]") {
    const auto a = for_stand(6);
    REQUIRE(a.prop_power > 0);
    REQUIRE(for_stand(3).prop_power == 0);
    State s = parked(a);
    s.on_ground = false;
    s.pos.y = 500;
    s.vel.x = 65;
    Controls c;
    c.afterburner = true; c.throttle = 1;
    step(s, c, a, flat(), kDt);
    REQUIRE(s.vel.x < 65);
    vibe::TrainerSound engine;
    float wave[512];
    for (int j = 0; j < 140; ++j) engine.render(wave, 512, 1, 44100);
    REQUIRE(engine.rpm > 2150);
    float e = 0;
    for (float v : wave) e += v*v;
    REQUIRE(e > 0.1f);
    REQUIRE(e < 2.0f);
    for (int j = 0; j < 450; ++j) engine.render(wave, 512, -1, 44100);
    REQUIRE(engine.rpm < 1);
}

TEST_CASE("trainer ids survive the multiplayer packet and fit the stand table", "[trainer][flight]") {
    using namespace vibe;
    for (int i = 0; i < aircraft::kTrainers; ++i) {
        net::PlaneState s;
        s.plane = uint8_t(aircraft::kJets + i);
        s.throttle = 0.72f;
        s.flags = net::kPlaneGearDown | net::kPlanePiloted;
        const auto p = net::unpack_plane(net::pack_plane(s));
        REQUIRE(net::plane_is_sane(p));
        REQUIRE(aircraft::trainer(p.plane));
        REQUIRE(p.plane == s.plane);
        REQUIRE(p.flags == s.flags);
        REQUIRE(std::abs(s.throttle - p.throttle) < .005f);
    }
    net::PlaneState invalid;
    invalid.plane = aircraft::kCount;
    REQUIRE_FALSE(net::plane_is_sane(invalid));
}
