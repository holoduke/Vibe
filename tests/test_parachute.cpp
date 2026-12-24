#include "game/parachute_collision.h"
#include "engine/vk_engine/player/parachute_mesh.h"
#include "engine/net/parachute.h"
#include "engine/net/player_stream.h"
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
    CHECK(falling(-12, 9, false, false, false));
    CHECK_FALSE(falling(-12, 3, false, false, false));      // (a double jump)
    CHECK_FALSE(falling(-5, 7, false, false, false));       // (a jump down a hillside)
    CHECK(falling(-3, 80, false, false, false));
    CHECK_FALSE(falling(-8.5f, 1, false, false, false));
    CHECK_FALSE(falling(5, 80, false, false, false));
    CHECK_FALSE(falling(-20, 80, true, false, false));
    CHECK_FALSE(falling(-20, 80, false, true, false));
    CHECK_FALSE(falling(-20, 80, false, false, true));
}

TEST_CASE("Cutting away lets the next press open a fresh wing even during a flare", "[parachute]") {
    Flight wing;
    REQUIRE_FALSE(wing.may_open(-1,30,false,false,false));
    for (int i=0;i<3;++i) {
        wing.deploy(1);
        CHECK_FALSE(wing.released);
        CHECK_FALSE(wing.may_open(-12,30,false,false,false));
        wing.release();
        CHECK_FALSE(wing.active);
        CHECK(wing.may_open(-1,30,false,false,false));
        CHECK_FALSE(wing.may_open(-1,30,true,false,false));
        CHECK_FALSE(wing.may_open(-1,30,false,true,false));
        CHECK_FALSE(wing.may_open(-1,.2f,false,false,false));
    }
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

TEST_CASE("Close canopy smooths both skins and stays within the cloth budget", "[parachute]") {
    Drop d;
    Canopy c;
    d.fly(280);
    c.step(d.wing,tick);
    std::vector<vibe::Vertex> v;
    auto draw=[&](bool close) {
        v.clear();
        vibe::parachute_mesh::append(v,&c,d.wing,{0,0,0},{1,0,2},.5f,.001f,close);
        return v.size();
    };
    const auto normal=draw(false);
    const auto near_count=draw(true);
    REQUIRE(normal>3500);
    CHECK(normal<=5000);
    CHECK(near_count>normal*3);
    CHECK(near_count<18000);
    CHECK(std::all_of(v.begin(),v.end(),[](auto& a){return std::isfinite(glm::length(a.position));}));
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

TEST_CASE("A banked wing survives a player delta and a change of pilot", "[parachute][netint]") {
    using namespace vibe;
    Drop d;
    d.fly(430,-.65f,.4f);
    net::PlayerState s{};
    s.flags = net::kFlagAim | net::kFlagReload;
    s.weapon = 2;
    const auto base = net::pack_state(s);
    net::send_wing(s,d.wing);
    REQUIRE(s.wing.active);
    const auto cur = net::pack_state(s);
    STATIC_REQUIRE(sizeof(cur) == 50);
    auto falling = cur;
    falling.seat = 0;
    CHECK_FALSE(net::ps_carry_right(falling,cur,0,180,2));
    CHECK_FALSE(net::ps_carry_right(cur,falling,0,180,2));
    const auto delta = net::state_delta(base,cur);
    std::vector<uint8_t> bytes;
    { server::BitWriter writer(bytes); net::state_write(writer,&base,cur,&delta); }
    server::BitReader reader(bytes.data(),bytes.size());
    net::PackedState packet{};
    REQUIRE(net::state_read(reader,&base,packet));
    auto other = net::unpack_state(packet);
    REQUIRE(net::state_is_sane(other));
    CHECK(other.weapon == 3);
    CHECK(other.flags == 0);
    CHECK(other.seat == 0);
    CHECK(other.wish_push == 0);
    CHECK(other.aim_dist == 0);
    CHECK(other.wing.left == Catch::Approx(d.wing.left).margin(.01));
    CHECK(other.wing.front == Catch::Approx(d.wing.front).margin(.01));
    CHECK(other.wing.bank == Catch::Approx(d.wing.bank).margin(.01));
    CHECK(other.wing.swing == Catch::Approx(d.wing.swing).margin(.01));
    CHECK(other.wing.pitch == Catch::Approx(d.wing.pitch).margin(.01));
    CHECK(other.wing.lean == Catch::Approx(d.wing.lean).margin(.01));
    CHECK(other.wing.fill == 1.f);
    auto next = other;
    next.wing.bank = -other.wing.bank;
    other.yaw = 3.13f;
    next.yaw = -3.13f;
    const auto mid = net::mix_state(other,next,.5f);
    CHECK(std::abs(mid.yaw) > 3.14f);
    CHECK(std::abs(mid.wing.bank) < .001f);
    net::RemoteWing remote;
    remote.update(7,mid,glm::vec3(0),.02f,true);
    REQUIRE(remote.cloth);
    CHECK_FALSE(remote.cloth->packed);
    remote.update(9,next,glm::vec3(0),.01f,false);
    CHECK(remote.id == 9);
    CHECK_FALSE(remote.cloth);
    CHECK(remote.flight.age == .01f);
    remote.update(0,next,glm::vec3(0),.01f,false);
    CHECK_FALSE(remote.id);
    CHECK_FALSE(remote.flight.active);
    next.wing.bank = NAN;
    CHECK_FALSE(net::state_is_sane(next));
    for (auto flag : {net::kFlagSwim,net::kFlagGround,net::kFlagSleep}) {
        other.flags = flag;
        CHECK_FALSE(net::unpack_state(net::pack_state(other)).wing.active);
    }
    other.flags = 0;
    other.seat = 0x81u;
    CHECK(net::unpack_state(net::pack_state(other)).seat == 0x81u);
    other.seat = 0;
    other.ride_key = 10;
    CHECK_FALSE(net::unpack_state(net::pack_state(other)).wing.active);
    other.ride_key = 0;
    other.health = 0;
    CHECK_FALSE(net::unpack_state(net::pack_state(other)).wing.active);
}

TEST_CASE("Canopy contact sweeps walls, suspension lines and tree crowns", "[parachute]") {
    using Box = vibe::collision::AABB;
    Drop d;
    d.fly(460);
    Canopy c;
    c.step(d.wing,tick);
    const auto before = d.wing.suspension({0,.29f,-.11f});
    auto after = before;
    auto& v = d.velocity;
    SECTION("A high branch catches a line above the walking collider") {
        const Box trunk[] = {{{-.15f,-6.5f,-.15f},{.15f,1.2f,.15f},1}};
        CHECK(collide(d.wing,c,v,before,after,{},trunk) == Contact::Snag);
        CHECK_FALSE(d.wing.active);
    }
    SECTION("Clear of an adjacent wall and low roof") {
        const Box boxes[] = {{{4.6f,-10,-1},{6,20,1}},{{-6,-1,-6},{6,-.5f,6}}};
        CHECK(collide(d.wing,c,v,before,after,boxes,{}) == Contact::Clear);
        CHECK(d.wing.active);
    }
    SECTION("A glancing contact folds a tip and resists motion into the wall") {
        const Box boxes[] = {{{4.32f,2,-3},{5,10,3}}};
        after.origin.x += .07f;
        v.x = 2;
        CHECK(collide(d.wing,c,v,before,after,boxes,{}) == Contact::Brush);
        CHECK(d.wing.active);
        CHECK(v.x < 2);
        for (const auto& n : c.node) REQUIRE(after.world(n.p).x < 4.32f);
    }
    SECTION("The leading edge passes completely through a thin panel between samples") {
        const Box wall[] = {{{-4,6,-1.85f},{4,9,-1.84f}}};
        after.origin.z -= 1.4f;
        CHECK(collide(d.wing,c,v,before,after,wall,{}) == Contact::Snag);
        CHECK_FALSE(d.wing.active);
    }
    SECTION("A roof between the hands and the cloth catches the inner lines") {
        const Box ceiling[] = {{{-.8f,2,-1},{.8f,2.1f,1}}};
        CHECK(collide(d.wing,c,v,before,after,ceiling,{}) == Contact::Snag);
    }
    SECTION("Cylinders reject a corner miss and keep a radial hit") {
        Obstacle tree{{-1,0,-1},{1,4,1},1};
        glm::vec3 p,n;
        CHECK_FALSE(tree.sweep({.8f,1,.8f},{.99f,1,.8f},0,p,n));
        CHECK(tree.sweep({-2,1,0},{2,1,0},0,p,n));
        CHECK(n.x == Catch::Approx(-1.f));
        CHECK(p.x == Catch::Approx(-1.f));
    }
}
