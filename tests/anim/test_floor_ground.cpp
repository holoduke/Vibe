// A BODY ON A RAISED FLOOR IN FREE PLAY (2026-12-14, agent "outfit_floor"; engine/ground_support.h, anim/mbricks_policy.h
// probe_ground). On floor 33 of the tower the ground lookup gives the terrain 132 m down wherever the floor is not one of the boxes
// it knows (a doorway between two slabs, a lift's threshold, a window): the planner and the flight rule took that for a drop.
#include <catch2/catch_test_macros.hpp>

#include "anim/character_animator.h"
#include "anim/mbricks_policy.h"
#include "engine/ground_support.h"
#include "fixtures.h"

#include <cmath>

using namespace vibe;
using namespace vibe::anim;

namespace {
constexpr float kFloor = 198.22f, kTerrain = 65.55f;      // (floor 33 and the terrain under it, as the story session logged them)
}

TEST_CASE("floor: the stairs probe reads the end of a floor as an edge - no scramble, no stairs from a 132 m drop", "[anim][mbricks]") {
    // the floor ends 0.7 m ahead (a window, a gap between two floor boxes): beyond it the lookup gives the terrain
    CHECK_FALSE(mbricks::stairs_ahead([](float s) { return s < 0.7f ? kFloor : kTerrain; }));
    CHECK_FALSE(mbricks::stairs_ahead([](float s) { return s < 0.25f ? kFloor : kTerrain; }));
    // ... and with the capsule's support the gap is the floor
    CHECK_FALSE(mbricks::stairs_ahead([](float s) { return ground::with_support(s < 0.7f ? kFloor : kTerrain, kFloor); }));
    // a real flight of stairs is still one (17 cm risers)
    CHECK(mbricks::stairs_ahead([](float s) { return kFloor + 0.17f * std::floor(s / 0.28f); }));
    // the support leaves a step down and a stair alone, and a ground higher than it
    CHECK(ground::with_support(kFloor - 0.17f, kFloor) == kFloor - 0.17f);
    CHECK(ground::with_support(kFloor - 0.45f, kFloor) == kFloor - 0.45f);
    CHECK(ground::with_support(kFloor + 0.3f, kFloor) == kFloor + 0.3f);
    CHECK(ground::with_support(kTerrain, kFloor) == kFloor);
    CHECK(ground::with_support(kTerrain, ground::kNoSupport) == kTerrain);
}

TEST_CASE("floor: a body on a floor 132 m over the terrain, its grounded flag dropping over a gap, takes no flight", "[anim][airborne]") {
    fx::SetFixture f;
    REQUIRE(!f.set.db.jumps().empty());
    struct G { float support; };
    auto walk = [&](float support) {
        CharacterAnimator a(f.set);
        G g{ support };
        CharacterAnimationInput in;
        in.dt = 1.0f / 60.0f;
        in.position = glm::vec3(0.0f, kFloor, 0.0f);
        in.velocity = glm::vec3(0.0f, 0.0f, -1.8f);
        in.desired_velocity = in.velocity;
        in.gravity = 25.0f;
        // the lookup knows no floor box here (the gap): the terrain 132 m down - with the capsule's support, the floor
        in.ground_height = [](void* u, float, float) { return ground::with_support(kTerrain, static_cast<const G*>(u)->support); };
        in.ground_user = &g;
        for (int i = 0; i < 60; ++i) { in.grounded = true; in.velocity.y = 0.0f; a.update(in); }
        for (int i = 0; i < 12; ++i) { in.grounded = false; in.velocity.y = 0.0f; a.update(in); }      // (the flag drops for 0.2 s on the floor)
        for (int i = 0; i < 30; ++i) { in.grounded = true; a.update(in); }
        return a.debug().flights;
    };
    CHECK(walk(ground::kNoSupport) == 1);      // (before: the 132 m "drop" under him was a flight)
    CHECK(walk(kFloor) == 0);
}
