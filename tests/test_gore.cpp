// What a shot takes off (game/gore.h) and a severed limb in the physics (PhysicsWorld::ragdoll_cut).
#include "engine/physics_world.h"
#include "game/gore.h"
#include "anim/stagger.h"
#include "anim/hit_takes.h"

#include <catch2/catch_test_macros.hpp>

using namespace vibe;
using bodyhit::Zone;

TEST_CASE("No number of bullets takes a limb; a shotgun's blast from close by does, once", "[gore][bodyhit]") {
    gore::Loss l;
    for (int i = 0; i < 300; ++i) for (bool heavy : { true, false }) CHECK(l.strike({ Zone::LeftThigh, heavy }) == -1);
    CHECK_FALSE(l.any());
    const bodyhit::Site pellet{ Zone::LeftThigh, false, true };
    for (int i = 1; i < gore::Loss::kGives; ++i) CHECK(l.strike(pellet) == -1);
    CHECK(l.strike(pellet) == 7);
    CHECK(l.strike(pellet) == -1);                                         // (it lies over there: it is not cut again)
    CHECK(l.strike({ Zone::LeftShin, false, true }) == -1);
    gore::Loss spread;                                                     // (a blast spread over the body takes nothing)
    for (Zone z : { Zone::Head, Zone::Chest, Zone::Abdomen, Zone::None, Zone::LeftArm, Zone::RightArm, Zone::RightThigh, Zone::LeftShin }) CHECK(spread.strike({ z, false, true }) == -1);
    for (int z = 1; z < 16; ++z) for (bool h : { false, true }) for (bool c : { false, true }) {
        const auto s = bodyhit::Site::decode(bodyhit::Site{ Zone(z), h, c }.wire());
        CHECK(s.zone == Zone(z)); CHECK(s.heavy == h); CHECK(s.close == c);
    }
}

TEST_CASE("What hangs from a severed limb goes with it", "[gore][bodyhit]") {
    gore::Loss l;
    l.off = 1u << 8 | 1u << 5;
    CHECK_FALSE(l.attached(8)); CHECK_FALSE(l.attached(10)); CHECK_FALSE(l.attached(5));
    for (int k : { 0, 1, 2, 3, 4, 6, 7, 9 }) { CHECK(l.attached(k)); CHECK(l.piece(k) == 0); }
    CHECK(l.piece(10) == 8);
    l.off |= 1u << 10;
    CHECK(l.piece(10) == 10); CHECK(l.piece(8) == 8);
}

TEST_CASE("The draw of lots is the hit's own and even", "[gore][bodyhit]") {
    int low = 0;
    for (int i = 0; i < 4000; ++i) {
        const float u = gore::lot(2200.0f + 0.013f * float(i), 24.0f + 0.001f * float(i % 90), 4470.0f);
        REQUIRE(u >= 0.0f); REQUIRE(u < 1.0f);
        low += u < 0.4f;
    }
    CHECK(low > 1450); CHECK(low < 1750);
    CHECK(gore::lot(1.5f, 2.5f, -3.5f) == gore::lot(1.5f, 2.5f, -3.5f));
    CHECK(gore::bursts_head({ Zone::Head, false, true }, 0.9f)); CHECK_FALSE(gore::bursts_head({ Zone::Head, false }, 0.9f)); CHECK_FALSE(gore::bursts_head({ Zone::Chest, true }, 0.0f));
}

TEST_CASE("A severed part leaves its body and comes to lie on the ground", "[gore][ragdoll][physics]") {
    PhysicsWorld world;
    const PhysicsWorld::StaticBox floor{ { 0, -1, 0 }, { 45, 1, 45 } };
    world.add_static_boxes(&floor, 1);
    PhysicsWorld::RagdollPart p[3];
    p[0].a = { 0, 1.0f, 0 };      p[0].b = { 0, 1.5f, 0 };      p[0].mass = 36; p[0].radius = 0.12f;
    p[1].a = { 0.15f, 1.4f, 0 };  p[1].b = { 0.45f, 1.4f, 0 };  p[1].mass = 3;  p[1].radius = 0.05f; p[1].parent = 0;
    p[2].a = { 0.45f, 1.4f, 0 };  p[2].b = { 0.75f, 1.4f, 0 };  p[2].mass = 2;  p[2].radius = 0.045f; p[2].parent = 1;
    const uint32_t rag = world.add_ragdoll(p, 3, glm::vec3(0));
    REQUIRE(rag != 0);
    world.ragdoll_cut(rag, 1);
    world.ragdoll_cut(rag, 1);                                             // (twice does no harm)
    for (size_t k : { 1u, 2u }) world.ragdoll_set_velocity(rag, k, { 4, 3, 0 });
    glm::vec3 a, b, c; glm::quat q;
    for (int i = 0; i < 360; ++i) {
        if (i == 40) for (size_t k : { 1u, 2u }) world.ragdoll_part_solid(rag, k, 1u);
        world.step(1.0f / 120.0f);
        REQUIRE(world.ragdoll_part(rag, 1, b, q)); REQUIRE(world.ragdoll_part(rag, 2, c, q));
        CHECK(glm::distance(b, c) < 0.36f);                                // (the elbow still holds)
    }
    REQUIRE(world.ragdoll_part(rag, 0, a, q));
    CHECK(glm::distance(a, b) > 1.0f);
    CHECK(b.y < 0.2f); CHECK(b.y > 0.0f);
}

TEST_CASE("Who keeps his feet is carried off his place and comes back, at any frame rate", "[gore][anim]") {
    using namespace anim::stagger;
    CHECK(at(0.0f) == 0.0f); CHECK(at(kBack) == 0.0f); CHECK(at(0.8f) == 1.0f);
    float x = 0.0f, last = 0.0f;
    for (float t = 0.0f; t < kBack; t += 0.0005f) {
        x += rate(t + 0.00025f) * 0.0005f;
        REQUIRE(std::abs(x - at(t + 0.0005f)) < 0.003f);                  // (the velocity is the place's own)
        REQUIRE(std::abs(at(t + 0.0005f) - last) < 0.004f);
        last = at(t + 0.0005f);
    }
    CHECK(reach({ Zone::Chest, true }, 0.0f) > reach({ Zone::LeftShin, true }, 0.0f));
    CHECK(reach({ Zone::Chest, true }, 0.0f) < 0.5f);
}

TEST_CASE("Every kind of hit has several falls and standing reactions, the same on every machine", "[gore][anim]") {
    using namespace anim;
    using G = reaction::Group;
    bool fell[std::size(hits::falls)]{}, stood[std::size(hits::stands)]{};
    for (uint32_t id = 1; id < 900; ++id)
        for (int g = 0; g <= int(G::Low); ++g)
            for (float side : { -1.0f, 1.0f })
                for (float speed : { 0.0f, 1.3f }) {
                    const bodyhit::Site site{ Zone(1 + id % 15), id % 2 == 0 };
                    const auto f = hits::fall(3 * g, site, side, speed, id), s = hits::stand(3 * g, site, side, id);
                    CHECK(f.take == hits::fall(3 * g, site, side, speed, id).take);
                    if (f.take) { REQUIRE((f.take->groups >> g & 1u)); CHECK((!f.take->walk || speed > 0.7f)); fell[f.take - hits::falls] = true; }
                    if (s.take) { REQUIRE((s.take->groups >> g & 1u)); stood[s.take - hits::stands] = true; }
                    if (f.take && f.take->side) CHECK((f.mirror ? -f.take->side : f.take->side) == int(side));
                    if (s.take && s.take->side) CHECK((s.mirror ? -s.take->side : s.take->side) == int(side));
                    if (g >= int(G::Run)) CHECK(!f.take);
                }
    for (bool b : fell) CHECK(b);
    for (bool b : stood) CHECK(b);
    CHECK(hits::left(0.0f) == 1.0f); CHECK(hits::left(hits::kReturn) == 0.0f);
}

TEST_CASE("A head shot opens or bursts a skull, a blast tears off by its strength", "[gore]") {
    int open = 0, burst = 0;
    for (int i = 0; i < 1000; ++i) {
        const float c = (float(i) + 0.5f) / 1000.0f;
        const auto h = gore::head_of({ Zone::Head, true }, c);
        open += h == gore::Head::Open; burst += h == gore::Head::Burst;
        CHECK(gore::head_of({ Zone::Head, false }, c) != gore::Head::Burst);
        CHECK(gore::head_of({ Zone::Chest, true }, c) == gore::Head::Whole);
    }
    CHECK(open > 400); CHECK(burst < 60);
    int weak = 0, strong = 0;
    for (int i = 0; i < 1000; ++i) {
        const float seed = 0.37f * float(i);
        CHECK(gore::blast_takes(3.4f, seed) == 0);
        const uint16_t w = gore::blast_takes(4.3f, seed), s = gore::blast_takes(20.0f, seed);
        CHECK(s == gore::blast_takes(20.0f, seed));
        CHECK(std::popcount(unsigned(s)) <= 3); CHECK((s & 7u) == 0);
        weak += w != 0; strong += s != 0;
    }
    CHECK(strong > 850); CHECK(weak < strong / 2 + 150); CHECK(weak > 50);
}
