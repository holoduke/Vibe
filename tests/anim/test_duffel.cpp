// Carrying the duffel bag (engine/carry_bag.h, the hold layer's hold_lean): the hand stays on the handles walking and standing,
// the trunk stays upright, putting it down brings the handles to where the bag stands on the floor. Tag [duffel].
#include <catch2/catch_test_macros.hpp>

#include "anim/character_animator.h"
#include "engine/carry_bag.h"
#include "anim/player_tuning.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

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
    const int hd = set.runtime->rig()[h.side == 0 ? Role::LeftHand : Role::RightHand];
    return carry_bag::grip_of_wrist(glm::vec3(a.model()[size_t(hd)][3]), h, carry_bag::palm_of(set, h.side));
}
// The trunk's sideways lean: degrees from upright, + towards his left (the free side when the bag is in the right hand).
float lean_left(const CharacterAnimator& a, const AnimationSet& set) {
    const Rig& rig = set.runtime->rig();
    const glm::vec3 d = glm::vec3(a.model()[size_t(rig[Role::Neck])][3]) - glm::vec3(a.model()[size_t(rig[Role::Hips])][3]);
    return glm::degrees(std::atan2(-d.x, d.y));
}
}  // namespace

TEST_CASE("duffel: the hand stays on the handles walking and standing, the trunk upright - in either hand", "[duffel][anim][asset]") {
    AnimationSet set;
    if (!load_soldier(set)) return;
    const float dt = 1.0f / 60.0f;
    for (int side : { 1, 0 })      // (duffel4: the right hand, then the left - the lean then to his right)
    for (float speed : { 0.0f, 1.4f }) {
        const carry_bag::Hold h = carry_bag::side_hold(set, side);
        const float free_side = side == 1 ? 1.0f : -1.0f;
        CharacterAnimator a(set), bare(set);
        float splay = 0.0f, bent = 0.0f, wrist = 0.0f, thumb = 0.0f, tilt = 0.0f, lean_max = -90.0f, lean_sum = 0.0f, bare_sum = 0.0f; int n = 0;
        const Rig& rig = set.runtime->rig(); const auto& H = set.hand[side];
        const int ua = rig[side ? Role::RightArm : Role::LeftArm], fa = rig[side ? Role::RightForeArm : Role::LeftForeArm], hd = rig[side ? Role::RightHand : Role::LeftHand];
        REQUIRE((H.ok && ua >= 0 && fa >= 0 && hd >= 0 && H.thumb[2] >= 0 && H.finger[1][1] >= 0));
        for (int i = 0; i < 300; ++i) {
            CharacterAnimationInput in = walker(speed, dt), b = in;
            carry_bag::apply(in, h, h.grip, carry_bag::Motion{});
            a.update(in); bare.update(b);
            if (i < 60) continue;
            // (2026-12-25, "his hands are not correct": the arm hangs from its shoulder, the hand goes on in its line, the thumb closes over the fingers)
            const auto at = [&](int j) { return glm::vec3(a.model()[size_t(j)][3]); };
            const auto apart = [](glm::vec3 x, glm::vec3 y) { return glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(x), glm::normalize(y)), -1.0f, 1.0f))); };
            const glm::vec3 fore = at(hd) - at(fa), along = glm::mat3(a.model()[size_t(hd)]) * H.a0;
            bent = std::max(bent, apart(at(fa) - at(ua), fore)); wrist = std::max(wrist, apart(fore, along)); tilt = std::max(tilt, apart(at(hd) - at(ua), glm::vec3(0.0f, -1.0f, 0.0f)));
            const glm::vec3 across = glm::normalize(glm::mat3(a.model()[size_t(hd)]) * H.b0);
            splay = std::max(splay, std::abs(glm::dot(at(H.finger[3][2]) - at(H.finger[3][0]), across)));
            const glm::vec3 t2 = at(H.thumb[2]), end = t2 + 0.8f * (t2 - at(H.thumb[1]));
            float near_ = 1.0f; for (int f = 0; f < 3; ++f) for (int j = 1; j < 3; ++j) near_ = std::min(near_, glm::length(end - at(H.finger[f][j])));
            thumb = std::max(thumb, near_);
            const float l = free_side * lean_left(a, set);
            lean_max = std::max(lean_max, l); lean_sum += l; bare_sum += free_side * lean_left(bare, set); ++n;
        }
        INFO((side == 1 ? "right" : "left") << " hand, speed " << speed << ": elbow bent " << bent << ", wrist " << wrist << ", the arm " << tilt << " deg off the vertical, the thumb's end " << thumb * 100.0f << " cm from a finger; lean towards the free side up to "
             << lean_max << " deg, mean " << lean_sum / float(n) << " (without the bag " << bare_sum / float(n) << ")");
        CHECK(bent < 32.0f);
        CHECK(wrist < 25.0f);
        CHECK(tilt < 16.0f);
        CHECK(splay < 0.007f);      // (the little finger, knuckle to last joint: 15 mm outward before)
        CHECK(thumb < 0.042f)      /* (5.0 when it stood out) */;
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

// ---- the bag swings (duffel3: carry_bag::Swing, a damped pendulum from the handles) ----------------------------------------
namespace {
// A hand that walks along -z (yaw 0): speed eased in over 0.6 s from t0 and out over 0.6 s from t1 (t1 <= 0: never), plus
// the arm's swing `arm` m fore and aft at 0.9 Hz; stepped at `hz` frames a second. `fwd` every 0.05 s.
std::vector<float> walk_run(float hz, float total, float t0, float t1, float speed, float arm, float every_s = 0.05f) {
    carry_bag::Swing s;
    auto vel = [&](float u) {
        auto ease = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
        float v = speed * ease((u - t0) / 0.6f);
        if (t1 > 0.0f) v *= 1.0f - ease((u - t1) / 0.6f);
        return v;
    };
    const float dt = 1.0f / hz;
    std::vector<float> out;
    float d = 0.0f, t = 0.0f;
    const int every = std::max(1, int(std::lround(every_s * hz)));      // (sampled on frames only: at 30 Hz a sample between frames read a state up to 33 ms old)
    const int frames = int(total * hz);
    for (int i = 0; i <= frames; ++i) {
        t = float(i) * dt;
        const float swing = arm * std::sin(6.2831853f * 0.9f * t) * (vel(t) / speed);
        const glm::vec3 grip(0.35f, 0.8f, -d - swing);
        carry_bag::step(s, grip, 0.0f, 0.35f, dt);
        if (i % every == 0) out.push_back(s.fwd);
        for (int k = 0; k < 20; ++k) d += vel(t + (float(k) + 0.5f) * dt / 20.0f) * dt / 20.0f;      // (the walked distance, finely)
    }
    return out;
}
}  // namespace

TEST_CASE("duffel: the bag hangs from the handles, swings with the stride, settles after a stop, never into the leg", "[duffel]") {
    using namespace vibe::carry_bag;
    {   // at rest: straight down under the hand
        Swing s;
        const glm::vec3 grip(0.35f, 0.8f, 0.0f);
        for (int i = 0; i < 120; ++i) step(s, grip, 0.0f, 0.35f, 1.0f / 60.0f);
        const glm::vec3 d = grip - bag_point(grip, 0.0f, s, glm::vec3(0.0f));
        const float deg = glm::degrees(std::acos(std::clamp(d.y / glm::length(d), -1.0f, 1.0f)));
        INFO("at rest the bag hangs " << deg << " deg off the vertical");
        CHECK(deg < 2.0f);
    }
    {   // walking: a swing of a few degrees at the stride's rate (0.9 Hz)
        const std::vector<float> f = walk_run(60.0f, 10.0f, 0.5f, 0.0f, 1.4f, 0.03f);
        float top = 0.0f; int flips = 0;
        for (size_t i = 61; i < f.size(); ++i) {      // (from 3 s on)
            top = std::max(top, std::abs(f[i]));
            if ((f[i] > 0.0f) != (f[i - 1] > 0.0f)) ++flips;
        }
        const float rate = float(flips) / 2.0f / (float(f.size() - 61) * 0.05f);
        INFO("walking: swing up to " << glm::degrees(top) << " deg, " << rate << " swings a second");
        CHECK(glm::degrees(top) > 1.0f);
        CHECK(glm::degrees(top) < 15.0f);
        CHECK(std::abs(rate - 0.9f) < 0.15f);
    }
    {   // a stop (eased over 0.6 s from 3 s): it swings on past the hand and back, and settles within about 1.5 s
        const std::vector<float> f = walk_run(60.0f, 8.0f, 0.5f, 3.0f, 1.4f, 0.0f);
        float peak = 0.0f, late = 0.0f;
        for (size_t i = 0; i < f.size(); ++i) {
            const float t = float(i) * 0.05f;
            if (t > 3.0f && t < 4.5f) peak = std::max(peak, std::abs(f[i]));
            if (t > 3.6f + 1.5f) late = std::max(late, std::abs(f[i]));
        }
        INFO("stopping: overshoot " << glm::degrees(peak) << " deg; 1.5 s after the stop at most " << glm::degrees(late) << " deg");
        CHECK(glm::degrees(peak) > 2.0f);
        CHECK(glm::degrees(late) < 1.0f);
    }
    {   // never into the leg: shaken hard sideways, the bag's inner edge stays outside the leg's surface
        Swing s;
        float closest = 1.0f;
        for (int i = 0; i < 600; ++i) {
            const float t = float(i) / 60.0f;
            const glm::vec3 grip(0.35f + 0.05f * std::sin(6.2831853f * 1.1f * t), 0.8f, 0.0f);      // (the hand shaken 5 cm in and out)
            step(s, grip, 0.0f, grip.x, 1.0f / 60.0f);
            for (float y : { 0.0f, kBottom - kTopEdge }) closest = std::min(closest, bag_point(grip, 0.0f, s, glm::vec3(0.0f, y, -kHalfAcross)).x - kLegOut);
        }
        INFO("the inner edge came within " << closest * 100.0f << " cm of the leg's surface (negative: into it)");
        CHECK(closest > -0.002f);
    }
    {   // the same at 30, 60 and 144 frames a second
        const std::vector<float> a = walk_run(30.0f, 8.0f, 0.5f, 3.0f, 1.4f, 0.03f, 1.0f / 6.0f), b = walk_run(60.0f, 8.0f, 0.5f, 3.0f, 1.4f, 0.03f, 1.0f / 6.0f),
                                 c = walk_run(144.0f, 8.0f, 0.5f, 3.0f, 1.4f, 0.03f, 1.0f / 6.0f);      // (compared every 1/6 s: a frame at all three rates)
        float worst = 0.0f;
        for (size_t i = 0; i < std::min({ a.size(), b.size(), c.size() }); ++i) worst = std::max({ worst, std::abs(a[i] - c[i]), std::abs(b[i] - c[i]) });
        INFO("30 / 60 / 144 Hz differ by at most " << glm::degrees(worst) << " deg");
        CHECK(glm::degrees(worst) < 1.0f);
    }
}

TEST_CASE("duffel: in the left hand it swings the same, mirrored, and never into the left leg; switching hands passes it over", "[duffel]") {
    using namespace vibe::carry_bag;
    {   // walking on with the hand at his left: the same fore-and-aft swing as on the right
        Swing l, r;
        float diff = 0.0f, top = 0.0f;
        for (int i = 0; i < 600; ++i) {
            const float t = float(i) / 60.0f, z = -1.4f * t - 0.03f * std::sin(6.2831853f * 0.9f * t);
            step(r, glm::vec3(0.35f, 0.8f, z), 0.0f, 0.35f, 1.0f / 60.0f, 0.0f, 1.0f);
            step(l, glm::vec3(-0.35f, 0.8f, z), 0.0f, 0.35f, 1.0f / 60.0f, 0.0f, -1.0f);
            diff = std::max(diff, std::abs(l.fwd - r.fwd)); top = std::max(top, std::abs(l.fwd));
        }
        INFO("left hand: swing up to " << glm::degrees(top) << " deg, the right's differs by " << glm::degrees(diff));
        CHECK(glm::degrees(top) > 1.0f);
        CHECK(diff < 1e-4f);
    }
    {   // shaken in and out at his left side: the inner edge (toward his middle: +x there) stays outside the left leg
        Swing s;
        float closest = 1.0f;
        for (int i = 0; i < 600; ++i) {
            const float t = float(i) / 60.0f;
            const glm::vec3 grip(-0.35f - 0.05f * std::sin(6.2831853f * 1.1f * t), 0.8f, 0.0f);
            step(s, grip, 0.0f, -grip.x, 1.0f / 60.0f, 0.0f, -1.0f);
            for (float y : { 0.0f, kBottom - kTopEdge }) closest = std::min(closest, -bag_point(grip, 0.0f, s, glm::vec3(0.0f, y, kHalfAcross), -1.0f).x - kLegOut);
        }
        INFO("left hand: the inner edge came within " << closest * 100.0f << " cm of the leg's surface (negative: into it)");
        CHECK(closest > -0.002f);
    }
    {   // switching: the handles start at the first hand's place and end at the other's, both hands on them in the middle
        Hold a, b; a.side = 1; a.grip = glm::vec3(0.36f, 0.78f, -0.05f); b.side = 0; b.grip = glm::vec3(-0.36f, 0.78f, -0.05f);
        CHECK(glm::length(switch_pose(a, b, 0.0f).handle - a.grip) < 1e-5f);
        CHECK(glm::length(switch_pose(a, b, 1.0f).handle - b.grip) < 1e-5f);
        const SwitchPose mid = switch_pose(a, b, 0.5f);
        CHECK((mid.from_holds && mid.to_holds));
        CHECK(std::abs(mid.handle.x) < 1e-5f);
        float step_max = 0.0f;
        for (int i = 1; i <= 100; ++i) step_max = std::max(step_max, glm::length(switch_pose(a, b, float(i) / 100.0f).handle - switch_pose(a, b, float(i - 1) / 100.0f).handle));
        CHECK(step_max < 0.05f);      // (no jump: at most 5 cm a hundredth of the way)
        anim::CharacterAnimationInput in;
        apply_switch(in, a, b, 0.5f);
        CHECK(in.hold_hands == 3);
    }
}

TEST_CASE("duffel: off the bus and the walk with the bag are recordings whose feet stand and whose ends fit", "[duffel][anim][asset]") {
    AnimationSet set; std::string why;
    const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/";
    if (!set.load((dir + "soldier.qanim").c_str(), &why, (dir + "player_motion.qanim").c_str())) { WARN("soldier.qanim not loaded: skipped"); return; }
    const auto& rt = *set.runtime; const Rig& rig = rt.rig();
    const ClipId off = rt.find_clip("kimodo_bag_off"), walk = rt.find_clip("kimodo_bag_walk");
    REQUIRE((off >= 0 && walk >= 0));
    CharacterAnimator a(set);
    const auto feet = [&](ClipId id, float t, glm::vec3* out, float* hips, glm::vec3* toes = nullptr) {
        CharacterAnimationInput in = walker(0.0f, 1.0f / 60.0f); in.action_clip = id; in.action_time = t; in.action_in_place = true; in.teleported = true; a.update(in);
        const glm::vec3 r = a.action_root(id, t).t;
        out[0] = glm::vec3(a.model()[size_t(rig[Role::LeftFoot])][3]) + glm::vec3(r.x, 0.0f, r.z); out[1] = glm::vec3(a.model()[size_t(rig[Role::RightFoot])][3]) + glm::vec3(r.x, 0.0f, r.z);
        if (toes) for (int s = 0; s < 2; ++s) toes[s] = glm::vec3(a.model()[size_t(rig[s ? Role::RightToe : Role::LeftToe])][3]) + glm::vec3(r.x, 0.0f, r.z);
        if (hips) *hips = a.model()[size_t(rig[Role::Hips])][3].y;
    };
    float back = -90.0f;      // (the trunk over the feet: the take leant back 16 degrees on the way down)
    for (float t = 0.0f; t < rt.clip(off).duration; t += 0.1f) {
        glm::vec3 f[2]; feet(off, t, f, nullptr);
        const glm::vec3 d = glm::vec3(a.model()[size_t(rig[Role::Neck])][3] - a.model()[size_t(rig[Role::Hips])][3]); back = std::max(back, glm::degrees(std::atan2(d.z, d.y)));
    }
    CHECK(back < 5.0f);
    for (const ClipId id : { off, walk }) {      // his other arm hangs and swings: no hand on the hip, no elbow stuck out
        float swing[2] = { 90.0f, -90.0f }, bend = 0.0f, aside = 0.0f;
        for (float t = 0.0f; t < rt.clip(id).duration; t += 0.05f) {
            glm::vec3 f[2]; feet(id, t, f, nullptr);
            const auto at = [&](Role r) { return glm::vec3(a.model()[size_t(rig[r])][3]); };
            const glm::vec3 up = at(Role::RightForeArm) - at(Role::RightArm), fore = at(Role::RightHand) - at(Role::RightForeArm);
            const float sw = glm::degrees(std::atan2(-up.z, -up.y)); swing[0] = std::min(swing[0], sw); swing[1] = std::max(swing[1], sw);
            bend = std::max(bend, glm::degrees(std::acos(glm::dot(glm::normalize(up), glm::normalize(fore))))); aside = std::max(aside, glm::degrees(std::atan2(std::abs(up.x), -up.y)));
        }
        INFO((id == off ? "off" : "walk") << ": the free arm swings " << swing[0] << " to " << swing[1] << ", elbow up to " << bend << ", out up to " << aside);
        CHECK((bend > 12.0f && bend < 45.0f));
        CHECK(aside < 20.0f);
        if (id == walk) CHECK((swing[1] - swing[0] > 15.0f && swing[1] - swing[0] < 55.0f));
    }
    {   // from the bus's floor, 0.41 m up, to the pavement, 2.2 m on
        glm::vec3 f0[2], f1[2]; float h0, h1; const float dur = rt.clip(off).duration;
        feet(off, 0.0f, f0, &h0); feet(off, dur - 0.01f, f1, &h1);
        const glm::vec3 far_ = a.action_root(off, dur).t;
        INFO("goes " << -far_.z << " m, the feet from " << f0[0].y << " / " << f0[1].y << " to " << f1[0].y << " / " << f1[1].y << ", hips " << h0 << " to " << h1);
        CHECK(std::abs(-far_.z - 2.2f) < 0.12f);
        CHECK(std::abs(f0[0].y - f1[0].y - 0.41f) < 0.06f);
        CHECK((f1[0].y > 0.04f && f1[0].y < 0.13f && f1[1].y > 0.04f && f1[1].y < 0.13f));       // (on the pavement, not in it)
        CHECK(std::abs(f0[1].y - f1[1].y - 0.41f) < 0.06f);
    }
    for (const ClipId id : { off, walk }) {      // a foot that stands does not slide (its ankle or its toes, whichever it rolls about)
        const float dt = 1.0f / 30.0f; std::vector<std::array<glm::vec3, 4>> all; float ground = 1e9f;
        for (float t = 0.0f; t < rt.clip(id).duration - dt; t += dt) { std::array<glm::vec3, 4> f; feet(id, t, f.data(), nullptr, f.data() + 2); all.push_back(f); ground = std::min({ ground, f[2].y, f[3].y }); }
        float slide = 0.0f, worst = 0.0f; int n = 0; std::vector<float> each;
        constexpr size_t kSpan = 5;      // (over a sixth of a second: a millimetre's tremble is not a slide)
        for (size_t i = kSpan; i < all.size(); ++i) for (int s = 0; s < 2; ++s) {
            const auto over = [&](size_t k) { const float h = all[k][size_t(s) + 2].y - ground; return id == off && h > 0.3f ? h - 0.41f : h; };
            const auto v = [&](size_t k) { return glm::length(all[i][k] - all[i - kSpan][k]) / (dt * float(kSpan)); };
            const float u = std::min(v(size_t(s)), v(size_t(s) + 2));
            if (std::abs(over(i)) < 0.03f && std::abs(over(i - kSpan)) < 0.03f && u < 0.35f) { slide += u; worst = std::max(worst, u); ++n; each.push_back(u); }
        }
        std::sort(each.begin(), each.end()); const float mid = each.empty() ? 1.0f : each[each.size() / 2];     // (the mean has the landing and the lifting in it)
        INFO("median " << 100.0f * mid);
        INFO((id == off ? "off the bus" : "walking") << ": standing feet slide " << 100.0f * slide / float(std::max(n, 1)) << " cm/s in the mean over " << n << " samples, most " << 100.0f * worst);
        CHECK(n > 40);
        CHECK(mid < 0.06f);
        CHECK(slide / float(std::max(n, 1)) < 0.10f);
    }
}

TEST_CASE("duffel: with the bag his shoulders stand as they do without it", "[duffel][anim][asset][shoulders]") {
    AnimationSet set; std::string why;
    const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/";
    if (!set.load((dir + "soldier.qanim").c_str(), &why, (dir + "player_motion.qanim").c_str())) { WARN("soldier.qanim not loaded: skipped"); return; }
    const auto& rt = *set.runtime; const Rig& rig = rt.rig();
    // degrees each collar bone rises from its root to the arm's joint, against the chest's own across (0 left, 1 right)
    const auto rise = [&](const CharacterAnimator& a, int s) {
        const auto at = [&](Role r) { return glm::vec3(a.model()[size_t(rig[r])][3]); };
        const glm::vec3 up = glm::normalize(at(Role::Neck) - at(Role::Spine)), d = glm::normalize(at(s ? Role::RightArm : Role::LeftArm) - at(s ? Role::RightShoulder : Role::LeftShoulder));
        return glm::degrees(std::asin(std::clamp(glm::dot(d, up), -1.0f, 1.0f)));
    };
    const auto run = [&](const char* clip, bool bag, float speed, const char* what) {
        CharacterAnimator a(set); const carry_bag::Hold h = carry_bag::side_hold(set, 0);
        float lo[2] = { 90, 90 }, sum[2] = {}; int n = 0;
        for (int i = 0; i < 300; ++i) {
            CharacterAnimationInput in = walker(speed, 1.0f / 60.0f);
            if (bag) carry_bag::apply(in, h, h.grip, carry_bag::Motion{});
            if (clip) { const ClipId id = rt.find_clip(clip); REQUIRE(id >= 0); in.action_clip = id; in.action_time = std::fmod(float(i) / 60.0f, rt.clip(id).duration); in.action_in_place = true; in.hold_lean *= 0.25f; }
            a.update(in); if (i < 60) continue;
            for (int s = 0; s < 2; ++s) { const float r = rise(a, s); lo[s] = std::min(lo[s], r); sum[s] += r; } ++n;
        }
        INFO(what << ": left mean " << sum[0] / float(n) << " lowest " << lo[0] << ", right mean " << sum[1] / float(n) << " lowest " << lo[1]);
        const float low = clip && !bag ? -13.0f : -6.0f;      // (the takes with nothing in the bent hand - never played so - keep their own height)
        for (int s = 0; s < 2; ++s) { CHECK(sum[s] / float(n) > low); CHECK(lo[s] > -12.0f); CHECK(sum[s] / float(n) < 6.0f); }      // (2026-12-26: 11 degrees higher than before, AnimTuning::shoulder_up)
    };
    // (the takes hung to 26 and 32 degrees: "his shoulders are too low hanging")
    run(nullptr, false, 0.0f, "stand"); run(nullptr, false, 1.4f, "walk"); run(nullptr, true, 0.0f, "stand+bag"); run(nullptr, true, 1.4f, "walk+bag");
    run("kimodo_bag_off", false, 0.0f, "off clip"); run("kimodo_bag_off", true, 0.0f, "off clip+bag"); run("kimodo_bag_walk", false, 1.67f, "walk clip"); run("kimodo_bag_walk", true, 1.67f, "walk clip+bag");
}
