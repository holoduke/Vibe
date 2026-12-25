// The service pistol (anim/pistol_hold.h; docs/animation/aim_grid.md "The pistol"): the pistol class of the aim pose grid,
// the two-hand hold over an action clip (CharacterAnimationInput::arms_over_clip), the draw from the holster and back, the
// reload. 2026-12-13, agent "pistol".
#include <catch2/catch_test_macros.hpp>

#include "anim/aim_grid.h"
#include "anim/character_animator.h"
#include "anim/joint_limits.h"
#include "anim/pistol_hold.h"
#include "fixtures.h"
#include "game/player.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <string>

using namespace vibe;
using namespace vibe::anim;

namespace {

constexpr float kDeg = 0.01745329f;
// A wrist whose palm lies on its grip is this far from the grip point at most (m): on the canonical skeleton 0.095 (0.8 of its
// palm back along the hand, 2.8 cm out of it) - the game's builds have smaller palms, 0.07 in VIBE_LOG_NPC_HOLD.
constexpr float kOnGrip = 0.10f;

float turn_of(const glm::quat& q) { return 2.0f * std::acos(std::clamp(std::abs(glm::normalize(q).w), 0.0f, 1.0f)); }
float yaw_of(const glm::quat& q) { const glm::vec3 f = q * glm::vec3(0.0f, 0.0f, -1.0f); return std::atan2(f.x, -f.z); }
float pitch_of(const glm::quat& q) { const glm::vec3 f = q * glm::vec3(0.0f, 0.0f, -1.0f); return std::asin(std::clamp(f.y, -1.0f, 1.0f)); }

// The NPC world's input for an officer with the pistol out (npc_world.cpp npc_pose).
CharacterAnimationInput officer(bool aiming, float pitch = 0.0f, float yaw = 0.0f) {
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.11f / game::Player::kBodyScale);
    in.stand_eye_height = game::Player::kBodyEyeHeight;
    in.held = HeldItem::Rifle;
    in.first_person = false;
    in.aiming = aiming;
    in.aim_pitch = aiming ? pitch : 0.15f;
    in.aim_yaw = aiming ? yaw : 0.0f;
    if (aiming) {
        in.sight_aim = true;
        in.has_aim_point = true;
        in.aim_point = in.eye_local + glm::vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)) * 30.0f;
    }
    return in;
}

struct Held { float wg[2] = { 0, 0 }, barrel = 0, limits = 0, face = 0, elbow[2] = { 0, 0 }; };

// Each wrist from its grip point on the gun (what VIBE_LOG_NPC_HOLD logs), the barrel off the aim point, what the run-time
// joint limits would still change, the face against the horizon, the elbows' angles.
Held held(const CharacterAnimator& an, const CharacterAnimationInput& in) {
    Held r;
    const Rig& rig = an.set().runtime->rig();
    const auto m = an.model();
    for (int s = 0; s < 2; ++s) {
        const int hd = rig[s ? Role::RightHand : Role::LeftHand], fa = rig[s ? Role::RightForeArm : Role::LeftForeArm], ua = rig[s ? Role::RightArm : Role::LeftArm];
        const glm::vec3 ph(m[size_t(hd)][3]), pf(m[size_t(fa)][3]), pu(m[size_t(ua)][3]);
        r.wg[s] = glm::distance(ph, glm::vec3(an.weapon_frame() * glm::vec4(s ? an.weapon.grip_r : an.weapon.grip_l, 1.0f)));
        r.elbow[s] = std::acos(std::clamp(glm::dot(glm::normalize(pu - pf), glm::normalize(ph - pf)), -1.0f, 1.0f)) / kDeg;
    }
    if (in.has_aim_point) r.barrel = std::acos(std::clamp(glm::dot(an.muzzle_direction(), glm::normalize(in.aim_point - an.muzzle_position())), -1.0f, 1.0f)) / kDeg;
    std::vector<glm::quat> R(m.size());
    std::vector<glm::vec3> P(m.size());
    for (size_t j = 0; j < m.size(); ++j) { R[j] = glm::normalize(glm::quat_cast(glm::mat3(m[j]))); P[j] = glm::vec3(m[j][3]); }
    r.face = pitch_of(R[size_t(rig[Role::Head])]) / kDeg;
    limits::Scratch sc;
    limits::Stats st;
    const auto& par = an.set().runtime->skeleton().parents;
    limits::clamp_pose(R, P, std::span<const int>(par.data(), par.size()), limits::joints_of(rig), limits::runtime_table(), sc, &st);
    r.limits = st.worst_deg;
    return r;
}

bool load_real(AnimationSet& set) {
    std::string why;
    if (set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) return true;
    WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
    return false;
}

}  // namespace

TEST_CASE("pistol grid: chosen by the weapon's class; its centre is a stance with the shoulders forward and the face level", "[anim][aimgrid][pistol]") {
    CHECK(aimgrid::class_of(1.0f) == aimgrid::Class::Rifle);
    CHECK(aimgrid::class_of(0.0f) == aimgrid::Class::Pistol);
    CHECK(aimgrid::class_of(pistol::def().stock) == aimgrid::Class::Pistol);
    CHECK(aimgrid::class_of(default_rifle().stock) == aimgrid::Class::Rifle);
    // the rifle's centre is the identity (additive from the centre); the pistol's is the stance itself
    const aimgrid::Pose r0 = aimgrid::sample(aimgrid::Class::Rifle, 0.0f, 0.0f), p0 = aimgrid::sample(aimgrid::Class::Pistol, 0.0f, 0.0f);
    for (int j = 0; j < aimgrid::kJoints; ++j) CHECK(turn_of(r0.q[j]) < 1e-3f);
    CHECK(turn_of(p0.q[5]) > 8.0f * kDeg);            // both collarbones forward ...
    CHECK(turn_of(p0.q[6]) > 8.0f * kDeg);
    CHECK(std::abs(pitch_of(p0.q[2])) < 1.0f * kDeg); // ... the chest as the stand has it (it leans over the gun already) ...
    CHECK(pitch_of(p0.q[4]) > 10.0f * kDeg);          // ... and the head lifted on it: the face level (the real-asset test below)
    CHECK(pitch_of(p0.q[4]) < 20.0f * kDeg);
    CHECK(std::abs(yaw_of(p0.q[4])) < 1.0f * kDeg);
    // at weight 0 it is nothing
    const aimgrid::Pose none = aimgrid::sample(aimgrid::Class::Pistol, 0.3f, -0.4f, 0.0f);
    for (int j = 0; j < aimgrid::kJoints; ++j) CHECK(turn_of(none.q[j]) < 1e-3f);
}

TEST_CASE("pistol grid: the chest faces the target, the head carries the pitch; continuous across the grid", "[anim][aimgrid][pistol]") {
    const float g = aimgrid::kYawMax;
    for (float s : { -1.0f, 1.0f }) {
        const aimgrid::Pose y = aimgrid::sample(aimgrid::Class::Pistol, 0.0f, s * g);
        // both arms reach to one point: the chest takes most of the yaw (the rifle's takes 36 of 60), the face is on it
        CHECK(s * yaw_of(y.q[2]) > 44.0f * kDeg);
        CHECK(s * yaw_of(y.q[2]) < 56.0f * kDeg);
        CHECK(std::abs(s * yaw_of(y.q[4]) - 60.0f * kDeg) < 6.0f * kDeg);
        const aimgrid::Pose p = aimgrid::sample(aimgrid::Class::Pistol, s * g, 0.0f);
        // the trunk gives a little, the head most of what a head can (the eyes the rest); never past the line
        CHECK(s * pitch_of(p.q[4]) > 30.0f * kDeg);
        CHECK(s * pitch_of(p.q[4]) < 60.0f * kDeg);
        CHECK(std::abs(pitch_of(p.q[2])) < 28.0f * kDeg);
    }
    // no step anywhere: a degree of aim moves no joint more than two
    float worst = 0.0f;
    for (int k = 0; k < 2; ++k) {
        aimgrid::Pose last = aimgrid::sample(aimgrid::Class::Pistol, k ? -1.2f : 0.5f, k ? -0.7f : -1.2f);
        for (float a = -1.2f; a <= 1.2f; a += kDeg) {
            const aimgrid::Pose now = aimgrid::sample(aimgrid::Class::Pistol, k ? a : 0.5f, k ? -0.7f : a);
            for (int j = 0; j < aimgrid::kJoints; ++j) worst = std::max(worst, turn_of(now.q[j] * glm::inverse(last.q[j])));
            last = now;
        }
    }
    CHECK(worst < 2.0f * kDeg);
}

TEST_CASE("real asset: the pistol aimed across its grid - the barrel on the point, both hands on the gun, arms out, the face level", "[anim][aimgrid][pistol][asset]") {
    AnimationSet set;
    if (!load_real(set)) return;
    for (float pitch : { -60.0f, -30.0f, 0.0f, 30.0f, 60.0f })
        for (float yaw : { -60.0f, 0.0f, 45.0f, 60.0f }) {
            CharacterAnimator an(set);
            an.weapon = pistol::def();
            const CharacterAnimationInput in = officer(true, pitch * kDeg, yaw * kDeg);
            for (int i = 0; i < 90; ++i) an.update(in);
            const Held h = held(an, in);
            INFO("pitch " << pitch << " yaw " << yaw << ": barrel " << h.barrel << " deg, wrist to grip " << h.wg[0] << " / " << h.wg[1] << " m, limits " << h.limits << ", elbows " << h.elbow[0] << " / " << h.elbow[1]);
            CHECK(an.aim_grid_weight() > 0.99f);       // (the pistol's grid: it was 0 for a gun without a stock)
            CHECK(h.barrel < 0.5f);
            CHECK(h.wg[0] < kOnGrip);
            CHECK(h.wg[1] < kOnGrip);
            CHECK(h.limits < 12.0f);
            CHECK(an.sight_weight() > 0.99f);
            if (pitch == 0.0f && yaw == 0.0f) {
                CHECK(std::abs(h.face) < 10.0f);       // the head level
                CHECK(h.elbow[0] > 120.0f);            // the arms out, not folded
                CHECK(h.elbow[1] > 120.0f);
                CHECK(an.eye_off_sight_line() < 0.04f);      // the sights at the eye
            }
        }
    // without the grid (aim_grid 0) the same holds - the grid shapes the trunk, the chain puts the gun on the line
    CharacterAnimator an(set);
    an.weapon = pistol::def();
    an.tuning.aim_grid = 0.0f;
    const CharacterAnimationInput in = officer(true, 0.5f, -0.6f);
    for (int i = 0; i < 90; ++i) an.update(in);
    CHECK(an.aim_grid_weight() == 0.0f);
    CHECK(held(an, in).barrel < 0.5f);
}

TEST_CASE("real asset: the gun's arms over an action clip - a walk loop keeps both hands on the pistol, at the ready and aimed", "[anim][animator][pistol][asset]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const IAnimationRuntime& rt = *set.runtime;
    int found = 0;
    for (const char* nm : { "walk_relaxed", "walk_brisk", "look_around", "look_hips" }) {
        const ClipId clip = rt.find_clip(nm);
        if (clip < 0) continue;
        ++found;
        const float dur = std::max(rt.clip(clip).duration, 0.1f);
        for (int mode = 0; mode < 3; ++mode) {       // 0: no arms_over_clip (as before), 1: at the ready, 2: aimed
            CharacterAnimator an(set);
            an.weapon = pistol::def();
            float worst[2] = { 0.0f, 0.0f }, barrel = 0.0f;
            for (int i = 0; i < 180; ++i) {
                CharacterAnimationInput in = officer(mode == 2);
                in.action_clip = clip;
                in.action_time = std::fmod(float(i) / 60.0f, dur);
                in.action_in_place = true;
                in.life_on_clip = true;
                in.arms_over_clip = mode > 0;
                an.update(in);
                if (i < 30) continue;
                const Held h = held(an, in);
                for (int s = 0; s < 2; ++s) worst[s] = std::max(worst[s], h.wg[s]);
                barrel = std::max(barrel, h.barrel);
            }
            INFO(nm << " mode " << mode << ": wrist to grip " << worst[0] << " / " << worst[1] << " m, barrel " << barrel);
            if (mode == 0) {
                // (what it was: the clip is the whole pose, no hand is fitted - the root cause of the floating pistol)
                CHECK(std::max(worst[0], worst[1]) > 0.15f);
            } else {
                CHECK(worst[0] < kOnGrip);
                CHECK(worst[1] < kOnGrip);
                if (mode == 2) { CHECK(barrel < 0.5f); CHECK(an.aim_grid_weight() > 0.99f); }
            }
        }
    }
    if (!found) WARN("no walk / idle action clip in the asset: skipped");
    // off by default: an action clip without the flag is the clip alone (the player's own actions are unchanged)
    CHECK(CharacterAnimationInput{}.arms_over_clip == false);
}

TEST_CASE("real asset: the pistol is drawn from the holster on the hip and put back, without a jump", "[anim][animator][pistol][asset]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    CharacterAnimator an(set);
    an.weapon = pistol::def();
    const int hips = rig[Role::Hips], leg = rig[Role::RightUpLeg], hr = rig[Role::RightHand], hl = rig[Role::LeftHand];
    auto mouth = [&] { const auto m = an.model(); return glm::vec3(m[size_t(leg)][3]) + glm::mat3(m[size_t(hips)]) * an.weapon.holster_at; };
    auto grip = [&] { return glm::vec3(an.weapon_frame() * glm::vec4(an.weapon.grip_r, 1.0f)); };
    glm::vec3 prev_r(0.0f), prev_l(0.0f), prev_g(0.0f);
    float step_r = 0.0f, step_l = 0.0f, step_g = 0.0f;
    auto run = [&](int frames, bool has_gun, bool holstered, bool track) {
        for (int i = 0; i < frames; ++i) {
            CharacterAnimationInput in = officer(false);
            if (!has_gun) in.held = HeldItem::None;
            in.holstered = holstered;
            an.update(in);
            const auto m = an.model();
            const glm::vec3 r(m[size_t(hr)][3]), l(m[size_t(hl)][3]), g = grip();
            if (track) { step_r = std::max(step_r, glm::distance(r, prev_r)); step_l = std::max(step_l, glm::distance(l, prev_l)); if (has_gun) step_g = std::max(step_g, glm::distance(g, prev_g)); }
            prev_r = r; prev_l = l; prev_g = g;
        }
    };
    run(40, false, false, false);                     // the hands free
    const glm::vec3 free_r = prev_r;
    run(1, true, false, false);                       // the gun becomes what is held: it is in the holster, the hand still where it was
    CHECK(an.draw_weight() < 0.1f);
    CHECK(glm::distance(grip(), mouth()) < 0.20f);
    CHECK(glm::distance(prev_r, free_r) < 0.05f);
    run(59, true, false, true);                       // drawn: a second later both hands are on it at the low ready
    CHECK(an.draw_weight() == 1.0f);
    {
        const Held h = held(an, officer(false));
        CHECK(h.wg[0] < kOnGrip);
        CHECK(h.wg[1] < kOnGrip);
        CHECK(glm::distance(grip(), mouth()) > 0.25f);
    }
    run(60, true, true, true);                        // put away: back in the holster, the support hand let go
    CHECK(an.draw_weight() == 0.0f);
    CHECK(glm::distance(grip(), mouth()) < 0.20f);
    CHECK(held(an, officer(false)).wg[0] > 0.15f);
    run(20, false, false, true);                      // and nothing held: the arms are the stand's, no pop
    // no hand and no gun moves more than 6 m/s (10 cm a frame)
    INFO("largest step a frame: right hand " << step_r << ", left hand " << step_l << ", gun " << step_g << " m");
    CHECK(step_r < 0.10f);
    CHECK(step_l < 0.10f);
    CHECK(step_g < 0.10f);
}

TEST_CASE("real asset: the pistol's reload takes the support hand to the belt and to the magazine well; the gun stays in the trigger hand", "[anim][animator][pistol][asset]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    CharacterAnimator an(set);
    an.weapon = pistol::def();
    const int hips = rig[Role::Hips], leg = rig[Role::LeftUpLeg], hl = rig[Role::LeftHand];
    for (int i = 0; i < 60; ++i) an.update(officer(true));
    float to_belt = 1e9f, to_well = 1e9f, trigger = 0.0f, step = 0.0f;
    bool mag = false;
    glm::vec3 prev(an.model()[size_t(hl)][3]);
    const int frames = int(an.weapon.reload_time * 60.0f) + 40;
    for (int i = 0; i < frames; ++i) {
        CharacterAnimationInput in = officer(true);
        in.reloading = i < frames - 30;
        in.reload_seq = 1;
        an.update(in);
        const auto m = an.model();
        const glm::vec3 palm = an.debug().grip_point[0];
        to_belt = std::min(to_belt, glm::distance(palm, glm::vec3(m[size_t(leg)][3]) + glm::mat3(m[size_t(hips)]) * an.weapon.reload_belt));
        to_well = std::min(to_well, glm::distance(palm, glm::vec3(an.weapon_frame() * glm::vec4(an.weapon.mag_well, 1.0f))));
        trigger = std::max(trigger, held(an, in).wg[1]);
        mag = mag || an.magazine_in_hand();
        step = std::max(step, glm::distance(glm::vec3(m[size_t(hl)][3]), prev));
        prev = glm::vec3(m[size_t(hl)][3]);
    }
    INFO("palm to belt " << to_belt << " m, to the well " << to_well << " m, trigger wrist to grip " << trigger << " m, the hand's largest step " << step << " m");
    CHECK(to_belt < 0.03f);
    CHECK(to_well < 0.03f);
    CHECK(trigger < kOnGrip);
    CHECK(mag);
    CHECK(step < 0.10f);
    // afterwards: aimed again, both hands on it, the barrel on the point
    const CharacterAnimationInput in = officer(true);
    const Held h = held(an, in);
    CHECK(an.sight_weight() > 0.95f);
    CHECK(h.wg[0] < kOnGrip);
    CHECK(h.barrel < 0.5f);
}

TEST_CASE("real asset: a pistol not in use is held in one hand, in several ways, and comes up in both without a jump", "[anim][animator][pistol][asset]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    CharacterAnimator an(set);
    an.weapon = pistol::def();
    const int hr = rig[Role::RightHand], hl = rig[Role::LeftHand], er = rig[Role::RightForeArm], sr = rig[Role::RightArm];
    glm::vec3 pr(0.0f), pl(0.0f);
    float step = 0.0f, off = 0.0f;
    bool seen[3] = { false, false, false };
    int frame = 0;
    auto run = [&](int n, bool aim, bool one) {
        for (int i = 0; i < n; ++i, ++frame) {
            CharacterAnimationInput in = officer(aim);
            in.one_hand = one;
            an.update(in);
            const auto m = an.model();
            const glm::vec3 r(m[size_t(hr)][3]), l(m[size_t(hl)][3]);
            const float now = std::max(glm::distance(r, pr), glm::distance(l, pl));
            if (frame > 30) step = std::max(step, now);
            pr = r; pl = l;
            const int h = an.carry_hold();
            if (h >= 0) seen[h] = true;
            if (h >= 0 && an.stow_weight() > 0.99f) {
                const Held g = held(an, in);

                off = std::max(off, g.wg[1]);
                CHECK(g.wg[0] > 0.12f);                                                           // (the other hand is off the gun)
                CHECK(m[size_t(er)][3].x > m[size_t(sr)][3].x - 0.03f);                             // (the elbow not in the trunk)
            }
        }
    };
    run(90 * 60, false, true);
    CHECK(step < 0.07f);
    CHECK(seen[0]); CHECK(seen[1]); CHECK(seen[2]);
    run(60, true, true);
    CHECK(an.carry_hold() == -1);
    const CharacterAnimationInput in = officer(true);
    CHECK(held(an, in).wg[0] < kOnGrip);
    run(400, false, true);
    CHECK(an.carry_hold() >= 0);
    INFO("largest step of a hand " << step << " m a frame, the trigger hand off its grip " << off);
    CHECK(step < 0.15f);      // (up to the eye in a quarter of a second is 13 cm a frame at its fastest)
    CHECK(off < kOnGrip);
    // nobody who does not ask for it
    CharacterAnimator b(set); b.weapon = pistol::def();
    for (int i = 0; i < 300; ++i) b.update(officer(false));
    CHECK(b.carry_hold() == -1);
}
