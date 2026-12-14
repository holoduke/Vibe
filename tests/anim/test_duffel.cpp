// Carrying the duffel bag (engine/carry_bag.h, the hold layer's hold_lean): the hand stays on the handles walking and standing,
// the trunk stays upright, putting it down brings the handles to where the bag stands on the floor. Tag [duffel].
#include <catch2/catch_test_macros.hpp>

#include "anim/character_animator.h"
#include "engine/carry_bag.h"
#include "anim/player_tuning.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <string>

using namespace vibe;
using namespace vibe::anim;

namespace {
bool load_soldier(AnimationSet& set) {
    std::string why;
    if (set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) return true;
    WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
    return false;
}
CharacterAnimationInput walker(float speed, float dt) {
    CharacterAnimationInput in;
    in.dt = dt; in.held = HeldItem::None; in.aiming = false; in.variation = 3u * 7919u;
    in.velocity = in.desired_velocity = glm::vec3(0.0f, 0.0f, -speed);
    in.grounded = true; in.face_travel = false;
    return in;
}
// Where the posed right palm's middle is (the hold layer's rule from the posed wrist and the hold's directions).
glm::vec3 palm_mid(const CharacterAnimator& a, const AnimationSet& set, const carry_bag::Hold& h) {
    const int hd = set.runtime->rig()[Role::RightHand];
    return carry_bag::grip_of_wrist(glm::vec3(a.model()[size_t(hd)][3]), h, set.hand[1].ok ? set.hand[1].palm : 0.08f);
}
// The trunk's sideways lean: degrees from upright, + towards his left (the free side when the bag is in the right hand).
float lean_left(const CharacterAnimator& a, const AnimationSet& set) {
    const Rig& rig = set.runtime->rig();
    const glm::vec3 d = glm::vec3(a.model()[size_t(rig[Role::Neck])][3]) - glm::vec3(a.model()[size_t(rig[Role::Hips])][3]);
    return glm::degrees(std::atan2(-d.x, d.y));
}
}  // namespace

TEST_CASE("duffel: the hand stays on the handles walking and standing, the trunk upright", "[duffel][anim][asset]") {
    AnimationSet set;
    if (!load_soldier(set)) return;
    const carry_bag::Hold h = carry_bag::side_hold(set);
    const float dt = 1.0f / 60.0f;
    for (float speed : { 0.0f, 1.4f }) {
        CharacterAnimator a(set), bare(set);
        float worst = 0.0f, lean_max = -90.0f, lean_sum = 0.0f, bare_sum = 0.0f; int n = 0;
        for (int i = 0; i < 300; ++i) {
            CharacterAnimationInput in = walker(speed, dt), b = in;
            carry_bag::apply(in, h, h.grip, carry_bag::Motion{});
            a.update(in); bare.update(b);
            if (i < 60) continue;
            worst = std::max(worst, glm::length(palm_mid(a, set, h) - h.grip));
            const float l = lean_left(a, set);
            lean_max = std::max(lean_max, l); lean_sum += l; bare_sum += lean_left(bare, set); ++n;
        }
        INFO("speed " << speed << ": the palm at most " << worst * 100.0f << " cm from the handles; lean towards the free side up to "
             << lean_max << " deg, mean " << lean_sum / float(n) << " (without the bag " << bare_sum / float(n) << ")");
        CHECK(worst < 0.03f);
        CHECK(lean_max < 6.0f);
        CHECK(lean_sum / float(n) > bare_sum / float(n) + 0.5f);      // (it does lean away from the weight)
    }
}

TEST_CASE("duffel: putting it down, the handles reach where the bag stands on the floor; set down it rests on the floor", "[duffel][anim][asset]") {
    AnimationSet set;
    if (!load_soldier(set)) return;
    const carry_bag::Hold h = carry_bag::side_hold(set);
    const float dt = 1.0f / 60.0f;
    // the spot beside his right foot, on the floor (y 0 in model space)
    const glm::vec3 base(0.42f, 0.0f, -0.05f), floor_grip = base + carry_bag::kGrip;
    CharacterAnimator a(set); apply_player_tuning(a.tuning, set.db);
    float nearest = 1e9f;
    const int frames = int(1.8f / dt);
    for (int i = 0; i < 120 + frames; ++i) {
        CharacterAnimationInput in = walker(0.0f, dt);
        const float u = i < 120 ? 0.0f : float(i - 120) / float(frames);
        const carry_bag::Motion m = i < 120 ? carry_bag::Motion{} : carry_bag::put_down(u);
        carry_bag::apply(in, h, floor_grip, m);
        CHECK(in.crouch < 0.5f);      // (duffel2: past half a crouch the matcher went to the crouch takes and rose into a run take's pose, arms forward)
        a.update(in);
        if (i >= 120 && m.held && m.reach > 0.99f) nearest = std::min(nearest, glm::length(palm_mid(a, set, h) - floor_grip));
    }
    INFO("at the floor the palm came within " << nearest * 100.0f << " cm of the handles of the bag standing there");
    CHECK(nearest < 0.05f);
    // 0.5 s after the put-down the arms hang as a body's that never carried anything
    {
        CharacterAnimator bare(set); apply_player_tuning(bare.tuning, set.db);
        for (int i = 0; i < 120 + frames; ++i) bare.update(walker(0.0f, dt));
        const Rig& rig = set.runtime->rig();
        float worst = 0.0f;
        for (int i = 0; i < 30; ++i) {
            CharacterAnimationInput in = walker(0.0f, dt), b = walker(0.0f, dt);
            carry_bag::apply(in, h, floor_grip, carry_bag::Motion{ 0.0f, 0.0f, false });
            a.update(in); bare.update(b);
        }
        for (Role r : { Role::LeftHand, Role::RightHand })
            worst = std::max(worst, glm::length(glm::vec3(a.model()[size_t(rig[r])][3]) - glm::vec3(bare.model()[size_t(rig[r])][3])));
        INFO("0.5 s after: the wrists at most " << worst * 100.0f << " cm from a body that never carried the bag");
        CHECK(worst < 0.05f);
    }
    // set down: the frame puts its bottom on the floor, upright
    const glm::mat4 M = carry_bag::bag_on_floor(glm::vec3(3.0f, 12.5f, -4.0f), 0.7f);
    CHECK(std::abs(M[3].y - 12.5f) < 1e-5f);
    CHECK(std::abs(M[1].y - 1.0f) < 1e-5f);
    const glm::vec3 handles = glm::vec3(M * glm::vec4(carry_bag::kGrip, 1.0f));
    CHECK(std::abs(handles.y - (12.5f + carry_bag::kGrip.y)) < 1e-5f);
}
