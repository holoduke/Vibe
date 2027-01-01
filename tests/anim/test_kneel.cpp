// ON ONE KNEE (anim/kneel.h, kneel_layer.cpp) and a pistol's shot in the hands (anim/pistol_kick.h), against what was measured on film.
#include <catch2/catch_test_macros.hpp>

#include "anim/character_animator.h"
#include "anim/kneel.h"
#include "anim/pistol_hold.h"
#include "anim/pistol_kick.h"
#include "fixtures.h"
#include "game/player.h"
#include "npc/cover_stance.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace vibe;
using namespace vibe::anim;

namespace {
constexpr float kDt = 1.0f / 60.0f;
// npc_world.cpp's input for somebody in a fight
CharacterAnimationInput fighter(const npc::combat::Hold& h, bool aims) {
    CharacterAnimationInput in;
    in.dt = kDt;
    in.stand_eye_height = game::Player::kBodyEyeHeight;
    in.eye_local = glm::vec3(0.0f, in.stand_eye_height - h.deep - 0.56f * h.crouch, -0.11f / game::Player::kBodyScale - h.ahead);
    in.held = HeldItem::Rifle;
    in.aiming = in.sight_aim = aims;
    in.crouch = h.crouch; in.stoop = h.stoop; in.lean = h.lean; in.kneel = h.kneel; in.kneel_low = h.low;
    if (aims) { in.has_aim_point = true; in.aim_point = glm::vec3(0.0f, 1.3f, -20.0f); }
    return in;
}
bool load_real(AnimationSet& set) {
    std::string why;
    if (set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) return true;
    WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
    return false;
}
glm::vec3 at(const CharacterAnimator& an, Role r) { return glm::vec3(an.model()[size_t(an.set().runtime->rig()[r])][3]); }
}  // namespace

TEST_CASE("on one knee: the knee on the ground, the feet where they stood", "[kneel][asset]") {
    namespace cb = npc::combat;
    AnimationSet set; if (!load_real(set)) return;
    CharacterAnimator an(set);
    an.weapon = pistol::def();
    auto in = fighter({}, false); in.teleported = true; an.update(in); in.teleported = false;
    for (int i = 0; i < 60; ++i) an.update(in);
    const float stand = at(an, Role::Hips).y;
    // down behind something low
    const cb::Hold down = cb::hold_of(cb::Stance::Over, true, false, false), up = cb::hold_of(cb::Stance::Over, false, true, false);
    REQUIRE(down.kneel); REQUIRE(up.kneel);
    in = fighter(down, false);
    float fastest = 0.0f; glm::vec3 was = at(an, Role::Hips);
    for (int i = 0; i < 90; ++i) { an.update(in); const glm::vec3 h = at(an, Role::Hips); fastest = std::max(fastest, glm::distance(h, was) / kDt); was = h; }
    CHECK(fastest < 2.6f);                                                   // (he goes down, he does not drop)
    const glm::vec3 knee = at(an, Role::RightLeg), front = at(an, Role::LeftFoot), rear = at(an, Role::RightFoot);
    CHECK(std::abs(knee.y - kneel::kKneeUp) < 0.02f);
    CHECK(front.z < knee.z - 0.25f); CHECK(rear.z > knee.z + 0.3f); CHECK(at(an, Role::LeftLeg).y > 0.35f);
    CHECK(at(an, Role::Hips).y < 0.55f * stand);
    const float low_head = at(an, Role::Head).y;
    // up to fire, and down again: the same knee, the same feet
    for (int round = 0; round < 2; ++round) {
        in = fighter(up, true);
        float moved = 0.0f;
        for (int i = 0; i < 60; ++i) { an.update(in); moved = std::max({ moved, glm::distance(knee, at(an, Role::RightLeg)), glm::distance(front, at(an, Role::LeftFoot)), glm::distance(rear, at(an, Role::RightFoot)) }); }
        CHECK(moved < 0.02f);
        const glm::vec3 head = at(an, Role::Head);
        INFO("the head " << head.y << " m up, " << -head.z << " ahead; the eye put at " << in.eye_local.y << ", " << -in.eye_local.z);
        CHECK(head.y > low_head + 0.22f);
        CHECK(std::abs(head.y + 0.07f - in.eye_local.y) < 0.07f);
        const glm::vec3 trunk = at(an, Role::Neck) - at(an, Role::Hips);
        const float lean = std::atan2(-trunk.z, trunk.y) * 57.29578f;
        CHECK(lean > 2.0f); CHECK(lean < 24.0f);                              // (filmed: 5 .. 16)
        in = fighter(down, false);
        for (int i = 0; i < 60; ++i) an.update(in);
        const glm::vec3 h = at(an, Role::Head);
        INFO("down: the head " << h.y << " m up, " << -h.z << " ahead; the eye put at " << in.eye_local.y << ", " << -in.eye_local.z);
        CHECK(h.y < 0.90f); CHECK(std::abs(h.y + 0.05f - in.eye_local.y) < 0.10f);
    }
    // up and on his feet again
    in = fighter({}, false);
    for (int i = 0; i < 90; ++i) an.update(in);
    CHECK(std::abs(at(an, Role::Hips).y - stand) < 0.03f);
    CHECK(at(an, Role::RightFoot).y < 0.14f);
}

TEST_CASE("on the knee he turns after who he looks for, one foot after the other", "[kneel][asset]") {
    namespace cb = npc::combat;
    AnimationSet set; if (!load_real(set)) return;
    CharacterAnimator an(set);
    an.weapon = pistol::def();
    auto in = fighter(cb::hold_of(cb::Stance::Over, false, true, false), true); in.teleported = true; an.update(in); in.teleported = false;
    for (int i = 0; i < 30; ++i) an.update(in);
    const auto world = [&](Role r) { const glm::vec3 m = at(an, r); const float s = std::sin(in.facing_yaw), c = std::cos(in.facing_yaw); return glm::vec3(c * m.x - s * m.z, m.y, s * m.x + c * m.z); };
    const glm::vec3 f0 = world(Role::LeftFoot), r0 = world(Role::RightFoot);
    for (int i = 0; i < 30; ++i) { in.facing_yaw += 0.35f / 30.0f; an.update(in); }
    CHECK(glm::distance(f0, world(Role::LeftFoot)) < 0.02f); CHECK(glm::distance(r0, world(Role::RightFoot)) < 0.02f);      // (a little: over his feet)
    for (int i = 0; i < 40; ++i) { in.facing_yaw += 0.9f / 40.0f; an.update(in); }
    for (int i = 0; i < 60; ++i) an.update(in);
    CHECK(glm::distance(f0, world(Role::LeftFoot)) > 0.2f);
    CHECK(std::abs(at(an, Role::RightLeg).y - kneel::kKneeUp) < 0.02f);
}

TEST_CASE("a pistol's shot: the flip, the arms, and over", "[kneel][asset]") {
    CHECK(pistol::kick(0.055f).x > 0.95f); CHECK(pistol::kick(0.12f).x < 0.40f); CHECK(pistol::kick(0.14f).y > 0.95f); CHECK(pistol::kick(0.43f).y < 0.05f);
    AnimationSet set; if (!load_real(set)) return;
    CharacterAnimator an(set);
    an.weapon = pistol::def();
    auto in = fighter({}, true); in.teleported = true; an.update(in); in.teleported = false;
    for (int i = 0; i < 90; ++i) an.update(in);
    const auto pitch = [&] { return std::asin(std::clamp(an.muzzle_direction().y, -1.0f, 1.0f)) * 57.29578f; };
    const float p0 = pitch(), h0 = at(an, Role::RightHand).y, head0 = at(an, Role::Head).y;
    float flip = 0.0f, hand = 0.0f, head = 0.0f; int top = 0;
    ++in.shot_seq;
    for (int i = 0; i < 36; ++i) {
        an.update(in);
        if (pitch() - p0 > flip) { flip = pitch() - p0; top = i; }
        hand = std::max(hand, at(an, Role::RightHand).y - h0); head = std::max(head, std::abs(at(an, Role::Head).y - head0));
    }
    INFO("flip " << flip << " at " << top << ", the hand up " << hand << ", the head " << head);
    CHECK(flip > 20.0f); CHECK(flip < 40.0f); CHECK(top <= 5);
    CHECK(hand > 0.03f); CHECK(hand < 0.11f); CHECK(head < 0.015f);
    CHECK(std::abs(pitch() - p0) < 1.0f); CHECK(std::abs(at(an, Role::RightHand).y - h0) < 0.012f);
}

TEST_CASE("down on his knee he holds the pistol close to the chest", "[kneel][asset]") {
    namespace cb = npc::combat;
    AnimationSet set; if (!load_real(set)) return;
    CharacterAnimator an(set);
    an.weapon = pistol::def(); pistol::close_to_chest(an.weapon, 1.0f);
    auto in = fighter(cb::hold_of(cb::Stance::Over, true, false, false), false); in.aim_pitch = 0.15f; in.teleported = true; an.update(in); in.teleported = false;
    for (int i = 0; i < 90; ++i) an.update(in);
    const glm::vec3 hand = at(an, Role::RightHand), left = at(an, Role::LeftHand), shoulder = at(an, Role::RightArm), elbow = at(an, Role::RightForeArm), chest = at(an, Role::Spine2), knee = at(an, Role::LeftLeg);
    const float muzzle = std::asin(std::clamp(an.muzzle_direction().y, -1.0f, 1.0f)) * 57.29578f;
    const float bend = std::acos(std::clamp(glm::dot(glm::normalize(shoulder - elbow), glm::normalize(hand - elbow)), -1.0f, 1.0f)) * 57.29578f;
    INFO("hand " << hand.y << " m up, " << chest.z - hand.z << " before the chest, " << shoulder.y - hand.y << " under the shoulder; the elbow " << bend << " degrees; the muzzle " << muzzle << " up; the front knee " << knee.y << ", " << knee.z << "; hands " << glm::distance(hand, left));
    CHECK(shoulder.y - hand.y < 0.24f); CHECK(chest.z - hand.z > 0.12f); CHECK(chest.z - hand.z < 0.46f);
    CHECK(bend > 55.0f); CHECK(bend < 125.0f);
    CHECK(muzzle > -20.0f); CHECK(muzzle < 50.0f);
    CHECK(glm::distance(hand, left) < 0.16f);
}

TEST_CASE("out of a crouched step onto the knee, and up again into one: the hips never jump", "[kneel][asset]") {
    namespace cb = npc::combat;
    AnimationSet set; if (!load_real(set)) return;
    CharacterAnimator an(set);
    an.weapon = pistol::def();
    const auto crouched = [] { cb::Hold h; h.crouch = 1.0f; h.deep = 0.14f; h.stoop = 0.26f; return h; };
    auto in = fighter(crouched(), false); in.teleported = true; an.update(in); in.teleported = false;
    for (int i = 0; i < 90; ++i) an.update(in);
    float was = at(an, Role::Hips).y, fastest = 0.0f, highest = was;
    const auto go = [&](const CharacterAnimationInput& to, int n) {
        for (int i = 0; i < n; ++i) { an.update(to); const float h = at(an, Role::Hips).y; fastest = std::max(fastest, std::abs(h - was) / kDt); highest = std::max(highest, h); was = h; }
    };
    const float low = was;
    go(fighter(cb::hold_of(cb::Stance::Over, true, false, false), false), 60);
    INFO("crouched " << low << ", highest on the way down " << highest << ", on the knee " << was << ", fastest " << fastest);
    CHECK(highest < low + 0.10f); CHECK(fastest < 2.0f);
    go(fighter(crouched(), false), 60);
    INFO("up again " << was << ", fastest " << fastest);
    CHECK(fastest < 2.2f); CHECK(std::abs(was - low) < 0.06f);
}
