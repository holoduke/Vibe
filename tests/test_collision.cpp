#include "game/collision.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <array>

using vibe::collision::AABB;
using vibe::collision::aabb_overlap;
using vibe::collision::sweep_aabb;
using vibe::collision::slide_move;
using Catch::Approx;

namespace {
AABB unit(glm::vec3 center) {
    return AABB{ center - glm::vec3(0.5f), center + glm::vec3(0.5f) };
}
}

TEST_CASE("aabb_overlap detects intersecting boxes") {
    AABB a{ glm::vec3(0,0,0), glm::vec3(1,1,1) };
    AABB b{ glm::vec3(0.5f,0.5f,0.5f), glm::vec3(2,2,2) };
    REQUIRE(aabb_overlap(a, b));
}

TEST_CASE("aabb_overlap rejects disjoint boxes") {
    AABB a{ glm::vec3(0), glm::vec3(1) };
    AABB b{ glm::vec3(2), glm::vec3(3) };
    REQUIRE_FALSE(aabb_overlap(a, b));
}

TEST_CASE("aabb_overlap rejects touching (strict overlap)") {
    AABB a{ glm::vec3(0), glm::vec3(1) };
    AABB b{ glm::vec3(1, 0, 0), glm::vec3(2, 1, 1) };
    REQUIRE_FALSE(aabb_overlap(a, b));
}

TEST_CASE("slide_move depenetrates if spawned inside a wall") {
    AABB player{ glm::vec3(-0.5f), glm::vec3(0.5f) };
    glm::vec3 pos(0.0f, 0.0f, 0.0f);          // CENTER of player
    glm::vec3 vel(0.0f);                       // no input motion
    std::array<AABB, 1> world{
        AABB{ glm::vec3(-1.0f, -1.0f, -1.0f), glm::vec3(1.0f, 0.2f, 1.0f) }
    };
    auto r = slide_move(player, pos, vel, world, 1.0f / 60.0f);
    // Player should have been pushed up so its bottom (pos.y - 0.5) >= top of brush (0.2).
    REQUIRE(r.position.y - 0.5f >= 0.2f - 1e-3f);
}

TEST_CASE("sweep_aabb hits a box directly in front") {
    AABB moving{ glm::vec3(0), glm::vec3(1) };
    AABB fixed{ glm::vec3(3, 0, 0), glm::vec3(4, 1, 1) };
    glm::vec3 disp(4.0f, 0.0f, 0.0f);
    auto r = sweep_aabb(moving, disp, fixed);
    REQUIRE(r.hit);
    REQUIRE(r.t == Approx(0.5f));  // 2 units to gap, displacement 4 -> t=0.5
    REQUIRE(r.normal.x == Approx(-1.0f));
    REQUIRE(r.normal.y == Approx(0.0f));
    REQUIRE(r.normal.z == Approx(0.0f));
}

TEST_CASE("sweep_aabb misses when path goes past") {
    AABB moving{ glm::vec3(0), glm::vec3(1) };
    AABB fixed{ glm::vec3(3, 5, 0), glm::vec3(4, 6, 1) };
    glm::vec3 disp(4.0f, 0.0f, 0.0f);
    auto r = sweep_aabb(moving, disp, fixed);
    REQUIRE_FALSE(r.hit);
}

TEST_CASE("sweep_aabb misses when displacement points away") {
    AABB moving{ glm::vec3(0), glm::vec3(1) };
    AABB fixed{ glm::vec3(3, 0, 0), glm::vec3(4, 1, 1) };
    glm::vec3 disp(-4.0f, 0.0f, 0.0f);
    auto r = sweep_aabb(moving, disp, fixed);
    REQUIRE_FALSE(r.hit);
}

TEST_CASE("sweep_aabb returns hit with correct y-down normal when falling") {
    AABB moving{ glm::vec3(0, 5, 0), glm::vec3(1, 6, 1) };
    AABB floor{ glm::vec3(-10, 0, -10), glm::vec3(10, 1, 10) };
    glm::vec3 disp(0.0f, -10.0f, 0.0f);  // falling
    auto r = sweep_aabb(moving, disp, floor);
    REQUIRE(r.hit);
    REQUIRE(r.normal.y == Approx(1.0f));  // floor pushes up against the falling box
}

TEST_CASE("sweep_aabb reports no hit for initially overlapping boxes") {
    AABB moving{ glm::vec3(0), glm::vec3(2) };
    AABB fixed{ glm::vec3(1), glm::vec3(3) };
    auto r = sweep_aabb(moving, glm::vec3(1, 0, 0), fixed);
    REQUIRE_FALSE(r.hit);
}

TEST_CASE("slide_move in empty world moves freely") {
    AABB player = unit(glm::vec3(0));
    glm::vec3 pos(0, 5, 0);
    glm::vec3 vel(100, 0, 0);
    std::array<AABB, 0> world{};
    auto r = slide_move(player, pos, vel, world, 1.0f / 60.0f);
    REQUIRE(r.position.x == Approx(pos.x + vel.x / 60.0f));
    REQUIRE(r.position.y == Approx(pos.y));
    REQUIRE_FALSE(r.grounded);
}

TEST_CASE("slide_move stops at a wall") {
    AABB player = unit(glm::vec3(0));
    glm::vec3 pos(0, 5, 0);
    glm::vec3 vel(1000, 0, 0);  // very fast into wall
    std::array<AABB, 1> world{
        AABB{ glm::vec3(2, 0, -10), glm::vec3(3, 10, 10) }
    };
    auto r = slide_move(player, pos, vel, world, 1.0f / 60.0f);
    // Player should be stopped before x=2 (its right edge can't pass x=2).
    REQUIRE(r.position.x + 0.5f <= 2.0f + 1e-3f);
}

TEST_CASE("slide_move sets grounded when landing on floor") {
    AABB player = unit(glm::vec3(0));
    glm::vec3 pos(0, 1.0f, 0);
    glm::vec3 vel(0, -200, 0);  // falling
    std::array<AABB, 1> world{
        AABB{ glm::vec3(-10, -1, -10), glm::vec3(10, 0, 10) }  // floor at y=0
    };
    auto r = slide_move(player, pos, vel, world, 1.0f / 60.0f);
    REQUIRE(r.grounded);
}

TEST_CASE("slide_move slides along a wall when moving diagonally into it") {
    AABB player = unit(glm::vec3(0));
    glm::vec3 pos(0, 5, 0);
    // Velocity has both forward and sideways components; wall blocks +x.
    glm::vec3 vel(500, 0, 100);
    std::array<AABB, 1> world{
        AABB{ glm::vec3(2, 0, -10), glm::vec3(3, 10, 10) }
    };
    auto r = slide_move(player, pos, vel, world, 1.0f / 60.0f);
    // x velocity should have been zeroed after hitting the wall, z should remain.
    REQUIRE(r.velocity.x == Approx(0.0f).margin(1e-3f));
    REQUIRE(r.velocity.z == Approx(100.0f));
    // Position advanced in z (slid along the wall).
    REQUIRE(r.position.z > 0.0f);
}

TEST_CASE("Walk up a low threshold with only enough clearance for the actual rise", "[movement]") {
    const AABB player = unit(glm::vec3(0));
    const glm::vec3 pos(0,.5f,0);
    std::array<AABB,2> world{
        AABB{{.6f,-1,-1},{3,.16f,1}},
        AABB{{-1,1.20f,-1},{3,1.3f,1}}
    };
    auto walk = [&] { return slide_move(player,pos,{3,-.25f,0},world,.1f); };
    auto clear = walk();
    REQUIRE(clear.position.x == Approx(.30f));
    REQUIRE(clear.step_amount == Approx(.16f).margin(.0002f));
    REQUIRE(clear.grounded);
    REQUIRE(clear.velocity.y == 0.f);
    world[1].min.y = 1.14f;
    const auto blocked = walk();
    REQUIRE(blocked.position.x <= .1001f);
    REQUIRE(blocked.step_amount == 0.f);
    REQUIRE(blocked.velocity.x == 0.f);
}

TEST_CASE("A stacked doorway sill is one riser in either collider order", "[movement]") {
    const AABB player = unit(glm::vec3(0));
    std::array<AABB,3> world{
        AABB{{.6f,-.7f,-3},{3,.2f,3}},
        AABB{{.6f,.2f,-1},{.84f,.3f,1}},
        AABB{{.6f,1.35f,-1},{.84f,1.6f,1}}
    };
    for (int i=0; i<2; ++i) {
        const auto walk = slide_move(player,{0,.5f,0},{3,0,0},world,.1f);
        REQUIRE(walk.grounded);
        REQUIRE(walk.step_amount == Approx(.30f).margin(.001f));
        REQUIRE(walk.position.x == Approx(.30f));
        std::swap(world[0],world[1]);
    }
    const auto crate = slide_move(player,{0,.5f,0},{3,0,0},world,.1f,4,1);
    REQUIRE(crate.step_amount == 0.f);
}

TEST_CASE("A walking step consumes only its share of a diagonal move", "[movement]") {
    const AABB player = unit(glm::vec3(0));
    std::array<AABB,2> world{
        AABB{{.60f,-1,-3},{3,.18f,3}},
        AABB{{.80f,0,-3},{1,3,3}}
    };
    auto walk = [&] { return slide_move(player,{0,.5f,0},{6,0,4},world,.1f); };
    const auto blocked = walk();
    REQUIRE(blocked.position.x == Approx(.30f).margin(.001f));
    REQUIRE(blocked.position.z == Approx(.40f).margin(.001f));
    REQUIRE(blocked.velocity.x == 0.f);
    REQUIRE(blocked.velocity.z == 4.f);
    REQUIRE(blocked.grounded);
    world[1].max.y = .36f;
    const auto two = walk();
    REQUIRE(two.position.x == Approx(.60f).margin(.001f));
    REQUIRE(two.step_amount == Approx(.36f).margin(.001f));
    world[1].max.y = .50f;
    const auto tall = walk();
    REQUIRE(tall.position.x <= .3001f);
    REQUIRE(tall.step_amount == Approx(.18f).margin(.001f));
}

TEST_CASE("No step boost on a jump, over a drop or onto a dynamic body", "[movement]") {
    const AABB player = unit(glm::vec3(0));
    const glm::vec3 pos(0,.5f,0);
    std::array<AABB,1> step{AABB{{.51f,-1,-3},{.8f,.18f,3}}};
    const auto jump = slide_move(player,pos,{5,3,0},step,1.f/120.f);
    REQUIRE(jump.step_amount == 0.f);
    REQUIRE_FALSE(jump.grounded);
    REQUIRE(jump.velocity.y == 3.f);
    REQUIRE(slide_move(player,pos,{5,0,0},step,.05f,4,0).step_amount == 0.f);
    REQUIRE(slide_move(player,pos,{15,0,0},step,.1f).step_amount == 0.f);
    std::array<AABB,2> crate{step[0],AABB{{1,0,-1},{3,.15f,1}}};
    const auto stop = slide_move(player,pos,{15,0,0},crate,.1f,4,1);
    REQUIRE(stop.step_amount == 0.f);
    REQUIRE(stop.position.x < .011f);
}

TEST_CASE("Downward step picks the nearest support and excludes touching side walls", "[movement]") {
    const AABB player = unit(glm::vec3(0));
    std::array<AABB,3> world{
        AABB{{-1,-1,-1},{1,.1f,1}},
        AABB{{-1,0,-1},{1,.2f,1}},
        AABB{{.5f,.1f,-1},{1,.4f,1}}
    };
    using vibe::collision::step_down;
    REQUIRE(step_down(player,{0,1,0},world,.45f) == Approx(.3f).margin(.0001f));
    REQUIRE(step_down(player,{0,1,0},world,.25f) == -1.f);
    world[1].max.y = .25f;
    REQUIRE(step_down(player,{0,.75f,0},world,.45f) == 0.f);
}
