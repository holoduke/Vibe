// remove_static_box and the static cells (2026-12-07, the crash at speed on the test PC; src/engine/physics_world.cpp):
// a cell holding ONE box is a bare box body at that box's centre. remove_static_box took that body as if it were its own;
// the cell kept the dead BodyID, and when the cell was rebuilt it destroyed whatever body had the slot by then - the
// box just added in the removed one's place (the race track's things put on the ground as drawn do exactly that) -
// while it was still in the broadphase: the next step read a freed slot.
#include "engine/physics_world.h"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

using namespace vibe;

namespace {
bool floor_at(PhysicsWorld& world, float x) {
    return world.raycast({x,5.f,64.f}, {0.f,-1.f,0.f}, 10.f).hit;
}
}

TEST_CASE("Static streaming rechecks changes to a shared cell while standing still", "[static_cells][physics]") {
    PhysicsWorld world;
    const PhysicsWorld::StreamPlace place{{64.f,10.f,64.f},32.f,16.f};
    world.static_stream(&place,1);
    PhysicsWorld::StaticBox box{{40.f,0.f,64.f},{2.f,1.f,2.f}};
    world.static_set_group(PhysicsWorld::kStaticWorld, &box,1);
    world.step(1.f/60.f);
    REQUIRE(floor_at(world,40.f));
    const glm::vec3 deck[] = {{70.f,0.f,60.f},{70.f,0.f,68.f},{80.f,0.f,64.f}};
    world.static_set_triangles(PhysicsWorld::kStaticPaving,deck,3);
    world.static_stream(&place,1);
    CHECK(floor_at(world,74.f));
    box.center.x = 50.f;
    world.static_set_group(PhysicsWorld::kStaticWorld, &box,1);
    world.static_stream(&place,1);
    CHECK_FALSE(floor_at(world,40.f));
    CHECK(floor_at(world,50.f));
    CHECK(floor_at(world,74.f));
    world.static_set_triangles(PhysicsWorld::kStaticPaving,nullptr,0);
    world.static_stream(&place,1);
    CHECK_FALSE(floor_at(world,74.f));
    CHECK(floor_at(world,50.f));
    const glm::vec2 p(50.f,64.f);
    CHECK(world.static_remove_at(PhysicsWorld::kStaticWorld,&p,1,1.f) == 1);
    world.static_stream(&place,1);
    CHECK_FALSE(floor_at(world,50.f));
    CHECK(world.body_count() == 0);
}

TEST_CASE("A new fast body gets support before the next step far from the player", "[static_cells][physics]") {
    PhysicsWorld world;
    const PhysicsWorld::StaticBox box{{-32760.f,0.f,64.f},{2.f,1.f,2.f}};
    world.static_set_group(PhysicsWorld::kStaticWorld,&box,1);
    const PhysicsWorld::StreamPlace place{{64.f,10.f,64.f},512.f,64.f};
    world.static_stream(&place,1);
    REQUIRE_FALSE(floor_at(world,box.center.x));
    // The next cell starts 20 m ahead, only urgent at speed.
    world.add_dynamic_sphere({-32788.f,3.f,64.f},0.1f,{220.f,0.f,0.f},1.f);
    world.step(1.f/60.f);
    CHECK(floor_at(world,box.center.x));
}

TEST_CASE("A queued cell replaced and promoted to urgent uses the latest geometry", "[static_cells][physics]") {
    PhysicsWorld world;
    PhysicsWorld::StreamPlace place{{64.f,10.f,64.f},100.f,32.f};
    PhysicsWorld::StaticBox box{{160.f,0.f,64.f},{1.f,1.f,1.f}};
    for (int i=0; i<32; ++i) {
        world.static_set_group(PhysicsWorld::kStaticSite,&box,1);
        world.static_stream(&place,1);
        world.static_set_group(PhysicsWorld::kStaticSite,nullptr,0);
    }
    box.center.x = 180.f;
    world.static_set_group(PhysicsWorld::kStaticSite,&box,1);
    SECTION("promoted before the next simulation step") {
        place.urgent = 64.f;
    }
    SECTION("worker completes while the player stands still") {
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        do {
            world.static_stream(&place,1);
            if (world.body_count()) break;
            std::this_thread::yield();
        } while (std::chrono::steady_clock::now() < limit);
        REQUIRE(world.body_count() == 1);
    }
    for (int i=0; i<8; ++i) {
        world.static_stream(&place,1);
        REQUIRE(floor_at(world,180.f));
        REQUIRE_FALSE(floor_at(world,160.f));
    }
}

TEST_CASE("Rapid travel can reuse a distant body's slot under pressure", "[static_cells][physics]") {
    PhysicsWorld world;
    std::vector<PhysicsWorld::StaticBox> fixed;
    for (int i=0; i<2047; ++i)
        fixed.push_back({{float(i)*3.f,0.f,-50.f},{1.f,1.f,1.f}});
    world.add_static_boxes(fixed.data(),fixed.size());
    const PhysicsWorld::StaticBox boxes[] = {{{64.f,0.f,64.f},{1.f,1.f,1.f}},{{32064.f,0.f,64.f},{1.f,1.f,1.f}}};
    world.static_set_group(PhysicsWorld::kStaticWorld,boxes,2);
    PhysicsWorld::StreamPlace place{{64.f,10.f,64.f},32.f,16.f};
    world.static_stream(&place,1);
    REQUIRE(floor_at(world,64.f));
    REQUIRE(world.body_count() == 2048);
    const PhysicsWorld::StreamPlace remote{{32064.f,10.f,64.f},32.f,16.f};
    SECTION("travel leaves an old cell in grace") {
        world.static_stream(&remote,1);
        CHECK(floor_at(world,32064.f));
        CHECK_FALSE(floor_at(world,64.f));
        CHECK(world.body_count() == 2048);
    }
    SECTION("both cells are needed until another body frees its slot") {
        const PhysicsWorld::StreamPlace both[] = {place,remote};
        world.static_stream(both,2);
        CHECK(floor_at(world,64.f));
        CHECK_FALSE(floor_at(world,32064.f));
        REQUIRE(world.remove_static_box(fixed.front().center, fixed.front().half_extents));
        world.static_stream(both,2);
        CHECK(floor_at(world,64.f));
        CHECK(floor_at(world,32064.f));
        CHECK(world.body_count() == 2048);
    }
}

// Opt in with --tests=static_scaling. Keep the same 25 live cells while
// growing the distant catalogue. Exclude construction and warm-up.
TEST_CASE("Static streaming cost with a growing world", "[.][static_scaling]") {
    using Clock = std::chrono::steady_clock;
    PhysicsWorld world;
    std::vector<PhysicsWorld::StaticBox> boxes;
    for (int x=-2; x<=2; ++x)
        for (int z=-2; z<=2; ++z)
            boxes.push_back({{128.f*x+64.f,0.f,128.f*z+64.f},{2.f,1.f,2.f}});
    for (int count : {256,4096,32768}) {
        while (int(boxes.size()) < count) {
            const int j = int(boxes.size());
            boxes.push_back({{20000.f+128.f*(j%256),0.f,128.f*(j/256)},{1.f,1.f,1.f}});
        }
        world.static_set_group(PhysicsWorld::kStaticWorld, boxes.data(),boxes.size());
        PhysicsWorld::StreamPlace place{{64.f,10.f,64.f},512.f,400.f};
        for (bool jump : {false,true}) {
            std::vector<double> samples;
            samples.reserve(120);
            for (int i=-8; i<120; ++i) {
                const auto start = Clock::now();
                for (int j=0; j<4; ++j) {
                    // The jump changes the required cells on every call.
                    place.pos.x = jump ? (j%2 ? 112.f : 16.f) : 40.f + float(((i+8)*4+j)%48);
                    world.static_stream(&place,1);
                }
                if (i>=0) samples.push_back(std::chrono::duration<double,std::micro>(Clock::now()-start).count()/4.);
            }
            REQUIRE(world.body_count() == 25);
            std::sort(samples.begin(),samples.end());
            std::printf("static_stream %d cells, 25 live, %s, median %.2f us, p95 %.2f us\n",
                        count, jump ? "jump" : "move", samples[60], samples[113]);
        }
    }
}

TEST_CASE("remove_static_box takes a cell's box out of its cell, never the cell's body", "[static_cells][physics]") {
    PhysicsWorld w;
    const PhysicsWorld::StaticBox a{ glm::vec3(10.0f, 1.0f, 10.0f), glm::vec3(0.5f) };
    w.static_set_group(PhysicsWorld::kStaticWorld, &a, 1);
    const PhysicsWorld::StreamPlace near{ glm::vec3(10.0f, 0.0f, 10.0f), 512.0f, 96.0f };
    w.static_stream(&near, 1);                       // (urgent: the one-box cell is a body now)
    REQUIRE(w.body_count() == 1);

    // the box moved 0.3 m up: out where it was, in where it is (roadside_break.cpp track_seat)
    REQUIRE(w.remove_static_box(a.center, a.half_extents));
    const PhysicsWorld::StaticBox b{ a.center + glm::vec3(0.0f, 0.3f, 0.0f), a.half_extents };
    w.add_static_boxes(&b, 1);
    CHECK(w.body_count() == 1);                      // (the cell emptied, the moved box its own body)

    // the cell is touched again (a tree blown down there, a rebuild): the moved box's body must survive it
    const glm::vec2 p(a.center.x, a.center.z);
    w.static_remove_at(PhysicsWorld::kStaticWorld, &p, 1, 1.0f);
    w.static_stream(&near, 1);
    CHECK(w.body_count() == 1);
    w.step(1.0f / 60.0f);                            // (the broadphase rebuilt: no freed body in it)
    const PhysicsWorld::RayHit h = w.raycast(glm::vec3(10.0f, 5.0f, 10.0f), glm::vec3(0.0f, -1.0f, 0.0f), 10.0f);
    REQUIRE(h.hit);
    CHECK(h.position.y > 1.7f);                        // (the moved box's top: 1.8 m)

    // and the moved box itself goes as before
    CHECK(w.remove_static_box(b.center, b.half_extents));
    CHECK(w.body_count() == 0);
}

TEST_CASE("triangles sorted into cells on another thread are the same ground", "[static_cells][physics]") {
    // (a chart's road paving: sorted while the frames go on, handed over in one step)
    std::vector<glm::vec3> tri;
    for (int x = 0; x < 40; ++x) for (int z = 0; z < 6; ++z) {
        const glm::vec3 a{ x * 8.f, 0.f, 40.f + z * 8.f };
        for (const glm::vec3 d : { glm::vec3(0,0,0), glm::vec3(0,0,8), glm::vec3(8,0,0), glm::vec3(8,0,0), glm::vec3(0,0,8), glm::vec3(8,0,8) }) tri.push_back(a + d);
    }
    PhysicsWorld::StaticTriangles cells;
    const size_t half = tri.size() / 2;
    std::thread([&] {      // (in two lumps: they add up)
        PhysicsWorld::static_sort_triangles(tri.data(), half, cells);
        PhysicsWorld::static_sort_triangles(tri.data() + half, tri.size() - half, cells);
    }).join();
    size_t corners = 0;
    for (const auto& c : cells) { CHECK(c.second.size() % 3 == 0); corners += c.second.size(); }
    CHECK(corners == tri.size());
    PhysicsWorld world;
    const PhysicsWorld::StreamPlace place{ {160.f,10.f,64.f}, 220.f, 200.f };
    world.static_stream(&place, 1);
    world.static_set_triangles(PhysicsWorld::kStaticWorld, std::move(cells));
    world.static_stream(&place, 1);
    world.step(1.f / 60.f);
    for (float x = 4.f; x < 320.f; x += 12.f) CHECK(floor_at(world, x));
}
