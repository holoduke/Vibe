// The players' and the other systems' vehicles as the course's traffic sees them (npc.cpp build_things):
// what finding them on the road costs. One that drives about AWAY from the road must not be looked for
// along the whole course again and again (2026-12-03: that was 5 - 10 ms every third step of the world).
#include <catch2/catch_test_macros.hpp>

#include "npc/npc.h"
#include "npc/traffic_follow.h"

#include <cmath>
#include <memory>

using namespace vibe;

namespace {
// A straight road of 6 km along +z, then back to its start far away (the test never gets there).
// `calls` counts how often the world asks where a point of it is.
npc::Road counted_road(std::shared_ptr<long> calls) {
    npc::Road r;
    r.length = 6000.0f;
    r.at = [calls](float s, glm::vec3& pos, glm::vec2& dir) {
        ++*calls;
        pos = glm::vec3(0.0f, 0.0f, s); dir = glm::vec2(0.0f, 1.0f);
        return true;
    };
    return r;
}
}  // namespace

TEST_CASE("Drivers anticipate a merge in either direction and ignore vehicles clearing the lane", "[traffic][drivingai]") {
    auto speed = [](int dir, float across, float along) {
        npc::World w;
        w.set_road(counted_road(std::make_shared<long>(0)));
        w.populate(3, 0);
        const int c = w.add_car(500.f, dir, 20.f);
        REQUIRE(c >= 0);
        npc::Obstacle o;
        o.id = 4;
        o.yaw = dir > 0 ? 3.14159265f : 0.f;
        o.pos = {1.9f * dir, 0.f, 500.f + 24.f * dir};
        o.vel = {-across * dir, 0.f, along * dir};
        for (int i = 0; i < 5; ++i) {
            w.set_obstacles({o});
            w.update(npc::kStep);
            o.pos += o.vel * npc::kStep;
        }
        return w.state()[size_t(c)].speed;
    };
    for (int dir : {1, -1}) {
        CAPTURE(dir);
        CHECK(speed(dir, 1.8f, 9.f) < 19.f);
        CHECK(speed(dir, -1.8f, 9.f) > 19.9f);
        CHECK(speed(dir, 0.f, 9.f) > 19.9f);
        CHECK(speed(dir, 1.8f, 24.f) > 19.9f);
    }
    CHECK_FALSE(npc::merging_ahead(-4.f, 12.f, 2.4f, 28.f, 5.f, 20.f));
    CHECK_FALSE(npc::merging_ahead(-4.f, 1.1f, 2.4f, 1.f, 5.f, 20.f));
    CHECK(npc::merging_ahead(-4.f, 4.f, 2.4f, 12.f, 5.f, 20.f));
}

TEST_CASE("A rolling queue releases the brakes smoothly through walking speed", "[traffic][drivingai]") {
    for (float parked : {3.f, 8.f}) {
        auto limit = [&](float lead) { return npc::traffic_follow(2.f, parked + 2.f, lead, 1.4f, parked, 2.f); };
        CHECK(std::abs(limit(.99f) - limit(1.01f)) < .03f);
        CHECK(npc::traffic_follow(0.f, parked, 0.f, 1.4f, parked, 2.f) == 0.f);
        CHECK(npc::traffic_follow(15.f, 23.f, 15.f, 1.4f, parked, 2.f) == 15.f);
    }
}

TEST_CASE("npc obstacles: a vehicle driving about far from the course costs no look along all of it", "[npc][npc_obstacles]") {
    auto calls = std::make_shared<long>(0);
    npc::World w;
    w.set_road(counted_road(calls));
    w.populate(3, 0);
    npc::Obstacle o; o.id = 7; o.pos = glm::vec3(800.0f, 0.0f, 1000.0f);        // 800 m beside the road
    w.set_obstacles({ o });
    w.update(npc::kStep);                             // (found once: a look along the whole road)
    const long first = *calls;
    REQUIRE(first >= 600);                            // 6 km in steps of 10 m
    *calls = 0;
    for (int i = 0; i < 300; ++i) {                   // half a minute at 10 m/s, along the road, 800 m from it
        o.pos.z += 1.0f; o.vel = glm::vec3(0.0f, 0.0f, 10.0f);
        w.set_obstacles({ o });
        w.update(npc::kStep);
    }
    INFO("looks at the road in 300 steps: " << *calls << " (the first step: " << first << ")");
    REQUIRE(*calls < first);                          // was: one whole look every third step, 100 x `first`
}

TEST_CASE("npc obstacles: a vehicle that comes from far away onto the lane is still seen in time", "[npc][npc_obstacles]") {
    auto calls = std::make_shared<long>(0);
    npc::World w;
    w.set_road(counted_road(calls));
    w.populate(3, 0);
    const int c = w.add_car(100.0f, 1, 20.0f);        // drives up the road in its lane (x = -1.9)
    // It starts 400 m from the road and drives straight at the lane 500 m ahead of the car, 25 m a step
    // (far faster than anything drives), then stands there.
    npc::Obstacle o; o.id = 4; o.pos = glm::vec3(-401.9f, 0.0f, 600.0f); o.yaw = 3.14159265f;
    float nearest = 1e9f;
    for (int i = 0; i < 10 * 60; ++i) {
        if (o.pos.x < -1.9f) o.pos.x = std::min(o.pos.x + 25.0f, -1.9f);
        w.set_obstacles({ o });
        w.update(npc::kStep);
        if (o.pos.x >= -1.9f) nearest = std::min(nearest, glm::distance(w.state()[size_t(c)].pos, o.pos));
    }
    const npc::View v = w.state()[size_t(c)];
    INFO("nearest to it " << nearest << " m; after a minute the car is at z " << v.pos.z << ", x " << v.pos.x << ", " << v.speed << " m/s");
    REQUIRE(nearest > 2.25f);                         // never in it: beside it at least (two car widths are 2.04 m)
    REQUIRE(v.pos.z > 650.0f);                        // and it went round it, as round a car left on the lane
    REQUIRE(w.sane());
}
