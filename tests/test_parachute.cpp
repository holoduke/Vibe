#include "game/parachute_cloth.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

using namespace vibe::game::parachute;

namespace {
constexpr float tick = 1.f / 120.f;

struct Drop {
    Flight wing;
    glm::vec3 velocity{0,-18,0}, wind{0}, position{0};
    Drop() { wing.deploy(0); }
    void fly(int ticks, float turn = 0, float drive = 0) {
        while (ticks-- > 0) {
            wing.step(velocity, wind, turn, drive, 24.f, tick);
            position += velocity * tick;
        }
    }
};
}

TEST_CASE("Parachute requires a real fall on foot", "[parachute]") {
    CHECK(falling(-12, 3, false, false, false));
    CHECK(falling(-3, 80, false, false, false));
    CHECK_FALSE(falling(-8.5f, 1, false, false, false));
    CHECK_FALSE(falling(5, 80, false, false, false));
    CHECK_FALSE(falling(-20, 80, true, false, false));
    CHECK_FALSE(falling(-20, 80, false, true, false));
    CHECK_FALSE(falling(-20, 80, false, false, true));
}

TEST_CASE("Deployment preserves inertia then settles to a forward glide", "[parachute]") {
    Drop d;
    d.velocity.y = -80;
    d.fly(24);
    CHECK(d.wing.lines < 1.f);
    CHECK(d.wing.fill < .2f);
    CHECK(d.velocity.y < -75);
    for (int i = 0; i < 1200; ++i) {
        const auto v = d.velocity;
        d.fly(1);
        REQUIRE(glm::length(d.velocity - v) < 52.f * tick);
    }
    CHECK(d.wing.fill == 1.f);
    CHECK(d.velocity.z < -9.f);
    CHECK(d.velocity.y < -2.f);
    CHECK(d.velocity.y > -5.f);
    CHECK(d.velocity.z/d.velocity.y > 2.5f);
}

TEST_CASE("Brakes steer symmetrically and crosswind carries a trimmed wing", "[parachute]") {
    Drop a, b;
    a.fly(700);
    b = a;
    a.fly(180, 1);
    b.fly(180, -1);
    CHECK(a.wing.bank > .5f);
    CHECK(a.velocity.x > 4);
    CHECK(b.velocity.x == Catch::Approx(-a.velocity.x));
    a.fly(540);
    CHECK(std::abs(a.wing.bank) < .01f);
    Drop drift;
    drift.wind.x = 4;
    drift.fly(960);
    CHECK(drift.velocity.x == Catch::Approx(4.f).margin(.05));
}

TEST_CASE("A flare trades speed for a soft touchdown and cannot sustain a climb", "[parachute]") {
    Drop d;
    d.fly(1200);
    const auto trim = d.velocity;
    auto fast = d;
    fast.fly(960, 0, 1);
    CHECK(fast.velocity.z < trim.z - 1);
    CHECK(fast.velocity.y < trim.y - 1);
    d.fly(50, 0, -1);
    CHECK(d.velocity.y > trim.y + 1.5f);
    CHECK(d.velocity.z > trim.z + 1);
    d.fly(1200, 0, -1);
    CHECK(d.velocity.y < -1);
    CHECK(d.velocity.z > trim.z + 2);
}

TEST_CASE("Canopy inflates, bends under a brake and keeps closed seams", "[parachute]") {
    Drop d;
    Canopy c;
    auto point = [&](int i, int j, int k) { return c.node[c.index(i,j,k)].p; };
    for (int step = 0; step < 720; ++step) {
        d.fly(1, step >= 480 ? 1.f : 0.f);
        c.step(d.wing, tick);
        if (step == 16) CHECK(glm::distance(point(0,4,0),point(36,4,0)) < 1.f);
    }
    CHECK(point(36,4,0).x - point(0,4,0).x > 8.f);
    CHECK(point(28,8,0).y < point(8,8,0).y - .3f);
    CHECK(point(18,3,0).y > point(18,3,1).y + .24f);
    for (int i = 0; i < c.nx; ++i) {
        CHECK(glm::distance(point(i,8,0),point(i,8,1)) < .01f);
        for (int j = 0; j < c.ny; ++j) {
            REQUIRE(glm::length(point(i,j,0)) < 9.f);
            if (i) REQUIRE(glm::distance(point(i,j,0),point(i-1,j,0)) < .6f);
        }
    }
}

TEST_CASE("A fast aircraft exit settles and the next jump starts with a packed wing", "[parachute]") {
    Drop d;
    d.velocity = {37.f,-12.f,0.f};
    d.wind = {-4.f,0.f,3.f};
    d.fly(1200);
    CHECK(std::abs(d.velocity.x - d.wind.x) < .1f);
    CHECK(d.velocity.y < -2.f);
    CHECK(d.velocity.y > -5.f);
    d.fly(180,1.f);
    auto rig = d.wing.harness({0,0,0});
    CHECK(rig.up.x * d.wing.lateral().x + rig.up.z * d.wing.lateral().z > .1f);
    CHECK(glm::dot(rig.up,rig.right) == Catch::Approx(0.f).margin(.001));
    d.wing.active = false;
    const auto v = d.velocity;
    d.fly(1);
    CHECK(d.velocity == v);
    d.wing.deploy(-1.f);
    CHECK(d.wing.heading == -1.f);
    CHECK(d.wing.fill == 0.f);
    CHECK(d.wing.bank == 0.f);
    CHECK(d.wing.swing == 0.f);
    CHECK(d.wing.right == 0.f);
}
