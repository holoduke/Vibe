#include <catch2/catch_test_macros.hpp>

#include "anim/character_animator.h"
#include "game/npc_injury.h"
#include "fixtures.h"

using namespace vibe;
using namespace vibe::anim;

TEST_CASE("Injured locomotion follows distance, recovers in stages and belongs to one identity", "[anim][injury]") {
    game::NpcInjury a;
    unsigned styles = 0;
    for (unsigned id=1; id<128; ++id) {
        REQUIRE_FALSE(a.fatal((id<<8)|19, false, .49f, -.16f));
        CHECK(a.gait.side == -1.f);
        CHECK(a.gait.site == game::WoundSite::Leg);
        CHECK(a.gait.low == 0.f);
        styles |= 1u << a.gait.style;
    }
    CHECK(styles == 255);
    a.tick(1.f);
    CHECK(a.gait.pace() < 1.75f);
    CHECK_FALSE(a.fatal(a.identity, false));
    a.tick(1.f);
    CHECK(a.gait.low == 1.f);
    CHECK(a.gait.pace() < .9f);
    a.travel(0,0,.1f);
    const float phase = a.gait.phase;
    a.travel(0,0,.1f);
    CHECK(a.gait.phase == phase);
    a.travel(.1f,0,.1f);
    CHECK(a.gait.phase != phase);
    a.tick(14.5f);
    CHECK(a.gait.low == 0.f);
    CHECK(a.gait.weight == 1.f);
    a.tick(3.f);
    CHECK(a.hits == 0);
    CHECK(a.gait.weight == 0.f);
}

TEST_CASE("Game rig: a resting crawler supports its weight on sloping ground", "[anim][injury][asset]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        SKIP("Game rig unavailable: " << why);
    }
    const auto& rig = set.runtime->rig();
    CharacterAnimator a(set);
    CharacterAnimationInput in;
    in.held = HeldItem::None;
    in.dt = 1.f/60.f;
    in.grounded = true;
    in.injury.low = in.injury.weight = 1.f;
    in.injury.phase = .87f; // stop halfway through a hand recovery
    in.ground_height = [](void* u, float, float z) { return z * *static_cast<float*>(u); };
    for (float slope : {-.13f,0.f,.13f}) {
        in.ground_user = &slope;
        for (int style=0; style<8; ++style) {
            CAPTURE(style,slope);
            in.injury.style = static_cast<unsigned char>(style);
            a.update(in);
            REQUIRE(a.debug().invalid_poses == 0);
            for (Role r : {Role::LeftHand,Role::RightHand,Role::LeftLeg,Role::RightLeg}) {
                const auto p = glm::vec3(a.model()[rig[r]][3]);
                const float clearance = p.y-slope*p.z;
                CAPTURE(int(r),clearance);
                CHECK(clearance > -.02f);
                CHECK(clearance < .16f);
            }
        }
    }
}

TEST_CASE("Every injury style produces grounded, articulated poses on both sides", "[anim][injury]") {
    fx::SetFixture f;
    const auto& rig = f.set.runtime->rig();
    const auto& sk = f.set.runtime->skeleton();
    CharacterAnimator a(f.set);
    CharacterAnimationInput in;
    in.held = HeldItem::None;
    in.dt = 1.f/60.f;
    in.grounded = true;
    in.velocity = in.desired_velocity = glm::vec3(0,0,-.52f);
    auto point = [&](Role r) { return glm::vec3(a.model()[rig[r]][3]); };
    for (int style=0; style<8; ++style) for (float side : {-1.f,1.f}) {
        in.injury.style = static_cast<unsigned char>(style);
        in.injury.weight = 1.f;
        in.injury.side = side;
        in.injury.low = 0.f;
        a.update(in);
        CHECK(point(Role::Head).y > 1.f);
        for (int frame=0; frame<60; ++frame) {
            CAPTURE(style, side, frame);
            in.injury.phase = float(frame)/60.f;
            in.injury.low = std::min(1.f, float(frame)/12.f);
            in.position += in.dt*in.velocity;
            a.update(in);
            REQUIRE(a.debug().invalid_poses == 0);
            for (Role r : {Role::LeftFoot,Role::RightFoot,Role::LeftHand,Role::RightHand,
                           Role::LeftLeg,Role::RightLeg,Role::LeftForeArm,Role::RightForeArm}) {
                const int j = rig[r];
                const float length = glm::distance(point(r), glm::vec3(a.model()[sk.parents[j]][3]));
                REQUIRE(std::abs(length - glm::length(sk.rest_local(j))) < .002f);
            }
            if (in.injury.low < 1.f) continue;
            REQUIRE(point(Role::Hips).y < .55f);
            REQUIRE(point(Role::Head).y < .87f);
            REQUIRE(point(Role::Head).z < point(Role::Hips).z-.4f);
            REQUIRE(std::min(point(Role::LeftHand).y,point(Role::RightHand).y) < .14f);
            for (Role r : {Role::LeftFoot,Role::RightFoot,Role::LeftHand,Role::RightHand,
                           Role::LeftLeg,Role::RightLeg,Role::LeftForeArm,Role::RightForeArm}) {
                CAPTURE(int(r));
                REQUIRE(point(r).y > -.01f);
            }
        }
    }
}
