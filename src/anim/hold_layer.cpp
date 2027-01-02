// HOLDING SOMETHING (CharacterAnimationInput::hold_*): the last layer before the pose is handed on.
// Whatever made the pose - motion matching, an action clip, the seat - and whatever the life
// layers put on it, a hand that holds something is taken to it: the arm solved to the grip (two
// bones, the elbow out and down), the hand turned so its fingers and palm lie as the grip says,
// the fingers closed round it. Eased in and out (hold_halflife), so a cup taken up or a box set
// down is a movement, not a jump; the caller moves the grip itself for what the hand DOES with
// it (a cup to the mouth, a box down on a table: npc_world.cpp "WHAT THEY CARRY").
#include "anim/character_animator.h"
#include "anim/hand_wear.h"
#include "anim/live_hands.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::anim {

namespace {
// a to b by t, each kept in the half of the quaternions it was in last frame. q and -q are the same turn,
// and glm::slerp goes the short way: when a and b pass half a turn apart the short way changes sides,
// and at t the joint jumps by t * 2 pi in one frame (2026-12-02: a hand on the bar's counter, 1.1 rad in
// one frame at t = 0.18). Here the way is chosen when the blend begins (the short one) and kept while it
// runs; a new choice only at t = 0 or 1, where both ways are the same pose.
glm::quat steady_mix(CharacterAnimator::SteadyBlend& s, glm::quat a, glm::quat b, float t) {
    if (t <= 1e-4f || t >= 0.9999f) { s.on = false; return t <= 1e-4f ? a : b; }
    if (s.on) { if (glm::dot(a, s.a) < 0.0f) a = -a; if (glm::dot(b, s.b) < 0.0f) b = -b; }
    else if (glm::dot(a, b) < 0.0f) b = -b;
    s.a = a; s.b = b; s.on = true;
    return glm::normalize(glm::mix(a, b, t));             // (glm::mix of quaternions: the way given, not the short one)
}
}  // namespace

// THE HAND SHAPED TO WHAT IT TAKES (hold_shaped; 2026-12-24, the DJ: "animations of hands and fingers ... not even working"). A grasp
// was switched in one frame: the fingers jumped from flat to pinched in the air and the hand with them, for its fingertip went where
// its palm had been. Here the fingers go over to the new grasp (half way in 0.065 s), and so does WHICH point of the hand is on the
// grip; on the way the hand is opened (hold_open), so it closes on a knob instead of arriving closed.
static constexpr HandPose kGrasp[4] = {
    { { { 0.10f, 0.20f, 0.12f }, { 0.16f, 0.24f, 0.14f }, { 0.22f, 0.28f, 0.16f }, { 0.24f, 0.28f, 0.16f } }, { 0.08f, 0.0f, 0.05f, 0.12f }, { 0.10f, 0.08f, 0.12f } },      // the palm: hold_curl closes it
    { { { 0.60f, 0.50f, 0.32f }, { 0.68f, 0.56f, 0.34f }, { 0.60f, 0.56f, 0.34f }, { 0.44f, 0.50f, 0.32f } }, { 0.0f, 0.0f, 0.04f, 0.12f }, { 0.62f, 0.30f, 0.34f } },      // a pinch, the last two standing off it
    { { { 0.34f, 0.42f, 0.24f }, { 0.38f, 0.46f, 0.26f }, { 0.36f, 0.44f, 0.26f }, { 0.28f, 0.40f, 0.24f } }, { 0.07f, 0.0f, 0.06f, 0.16f }, { 0.22f, 0.30f, 0.16f } },      // fingertips
    { { { 0.20f, 0.26f, 0.12f }, { 0.86f, 1.00f, 0.56f }, { 1.04f, 1.12f, 0.60f }, { 1.10f, 1.10f, 0.58f } }, { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.52f, 0.28f, 0.40f } } };      // the first finger on a button
void CharacterAnimator::shaped_hand(const CharacterAnimationInput& in, int side, float dt) {
    const AnimationSet::Hand& H = set_.hand[side];
    const int g = std::clamp(int(in.hold_grasp[side]), 0, 3);
    HandPose p = kGrasp[g];
    const float open = std::clamp(in.hold_open[side], 0.0f, 1.0f), curl = g == 0 ? std::clamp(hold_curl_[side], 0.0f, 1.0f) : 0.0f;
    for (int f = 0; f < 4; ++f) {
        static constexpr float kFist[3] = { 1.05f, 1.25f, 0.75f };
        for (int j = 0; j < 3; ++j) p.curl[f][j] = (p.curl[f][j] + (kFist[j] - p.curl[f][j]) * curl) * (1.0f - 0.55f * open);
        p.curl[f][0] += in.hold_tap[side][f];
        p.spread[f] = p.spread[f] * (1.0f - curl) + 0.05f * open * (f == 1 ? 0.0f : 1.0f);
    }
    p.thumb[0] = (p.thumb[0] + 0.55f * curl) * (1.0f - 0.5f * open); p.thumb[2] = (p.thumb[2] + 0.3f * curl) * (1.0f - 0.5f * open);
    const bool fresh = !shape_on_[side] || !started_ || in.teleported;
    const float e = fresh ? 1.0f : 1.0f - std::exp(-dt * 0.69314718f / 0.065f), quick = fresh ? 1.0f : 1.0f - std::exp(-dt * 0.69314718f / 0.035f);
    for (int k = 0; k < 4; ++k) shape_w_[side][k] += ((k == g ? 1.0f : 0.0f) - shape_w_[side][k]) * e;
    const float settle = std::max(e, quick * shape_w_[side][g]);      // (in a grasp the fingers follow at once: a drum on the desk's edge is quick)
    for (int f = 0; f < 4; ++f)
        for (int j = 0; j < 3; ++j) {
            const glm::quat q = finger_turn(H, p, f, j);
            shape_f_[side][f][j] = fresh ? q : glm::slerp(shape_f_[side][f][j], q, settle);
            pose_[size_t(H.finger[f][j])].r = shape_f_[side][f][j];
        }
    for (int j = 0; j < 3; ++j) {
        const glm::quat q = thumb_turn(H, p, side, j);
        shape_t_[side][j] = fresh ? q : glm::slerp(shape_t_[side][j], q, settle);
        pose_[size_t(H.thumb[j])].r = shape_t_[side][j];
    }
    // (a pinch: the thumb a knob's breadth from the first finger's tip; the palm closed: over the fingers)
    const float touch[4] = { shape_w_[side][1], 0.0f, shape_w_[side][0] * curl, shape_w_[side][0] * (1.0f - curl) * 0.4f + shape_w_[side][2] * 0.3f };
    oppose_thumb(pose_, H, touch, 0.022f + 0.030f * open);
    shape_on_[side] = true;
}

void CharacterAnimator::hold_layer(const CharacterAnimationInput& in, float dt) {
    const IAnimationRuntime& rt = *set_.runtime;
    const Rig& rig = rt.rig();
    const float e = in.hold_halflife > 1e-4f ? 1.0f - std::exp(-dt * 0.69314718f / in.hold_halflife) : 1.0f;
    // action() can mark the clip started before this layer receives its first target.
    // A newly visible carrier already holds the item. Only ease an actual change of grip.
    const bool first = !started_ || in.teleported || post_lod_ < 0 || post_lod_ == 3;
    bool any = false;
    // (what the drawn arm goes on past the skeleton's own reach: given by hold_exact below, and gone by half in 0.12 s once the hand lets go -
    //  it was gone at once, and a bowler's arm jumped 13 cm when he turned from the throw to watching his ball)
    for (glm::vec3& b : hold_beyond_) { b = first ? glm::vec3(0.0f) : b * std::exp(-dt * 0.69314718f / 0.12f); if (glm::dot(b, b) < 1e-8f) b = glm::vec3(0.0f); }
    for (int side = 0; side < 2; ++side) {
        const float want = (in.hold_hands >> side) & 1u ? 1.0f : 0.0f;
        if (first) hold_w_[side] = want;
        // (TAKEN AGAIN BEFORE IT HAD QUITE LET GO: the hand is on its way from the last grip still, and goes on from there to the new one over half a second. It took
        //  the new one at once, and a bowler's elbow jumped 7 - 18 cm as he reached for his ball with the last throw not out of his arm yet; 2027-01-02)
        if (first || hold_w_[side] <= 0.0f) hold_again_[side] = 1.0f;
        else if (want > 0.0f && !hold_had_[side]) hold_again_[side] = 0.0f;
        else hold_again_[side] = std::min(1.0f, hold_again_[side] + dt / 0.5f);
        hold_had_[side] = want > 0.0f;
        // (the grip is the caller's while the hand holds; letting go, the caller says nothing more of it -
        //  hold_grip was then the model's origin, and the arm was swung to the feet as it eased out: a
        //  hand 103 rad/s, a forearm 62 at a phone put away; 2026-12-02. It lets go from the last grip.)
        // (and the grip follows the caller's through a short spring, 0.05 s to half way: a caller that moves
        //  it in a jump - an item that changes, a cup that went from the mouth to the waist in one frame -
        //  moves the hand quickly, never in one frame)
        if (want > 0.0f) {
            const bool fresh = first || hold_w_[side] <= 0.0f || in.hold_exact || in.hold_point[side];      // (a pointing hand: the caller's path as it is - "press")
            const float way = hold_again_[side] * hold_again_[side] * (3.0f - 2.0f * hold_again_[side]);
            const float g = fresh ? (way >= 1.0f ? 1.0f : 1.0f - std::exp(-dt * 0.69314718f / glm::mix(0.40f, 0.01f, way))) : 1.0f - std::exp(-dt * 0.69314718f / CharacterAnimationInput::kGripHalflife);
            auto dir = [&](glm::vec3 from, glm::vec3 to) { const glm::vec3 m = glm::mix(from, to, g); return glm::length(m) > 1e-4f ? glm::normalize(m) : to; };
            hold_grip_[side] = glm::mix(hold_grip_[side], in.hold_grip[side], g);
            hold_fingers_[side] = dir(hold_fingers_[side], in.hold_fingers[side]);
            hold_palm_[side] = dir(hold_palm_[side], in.hold_palm[side]);
            hold_curl_[side] += (in.hold_curl[side] - hold_curl_[side]) * g; hold_tuck_[side] += (in.hold_tuck[side] - hold_tuck_[side]) * g;
            hold_elbow_[side] = glm::mix(hold_elbow_[side], in.hold_elbow[side], g);
            hold_posed_ = in.hold_posed; hold_pointed_[side] = in.hold_point[side]; hold_pose_[side] = fresh && g < 1.0f ? mix(hold_pose_[side], in.hold_pose[side], g) : in.hold_pose[side]; if (side) hold_on_ = in.hold_on_finger;
        }
        hold_w_[side] += (want - hold_w_[side]) * e;
        if (hold_w_[side] < 1e-3f) hold_w_[side] = 0.0f;
        any = any || hold_w_[side] > 0.0f;
    }
    if (!any || in.lod >= 3) { shape_on_[0] = shape_on_[1] = false; return; }
    rt.local_to_model(*ctx_, pose_, model_);
    // the trunk away from a weight in one hand (hold_lean, a bag: engine/carry_bag.h) - about the body's forward axis at the
    // first spine joint (the hips stay as the walk has them), the neck taking half of it back; before the arms, so the hand
    // still goes to its grip
    if (const float lean = in.hold_lean * std::max(hold_w_[0], hold_w_[1]); std::abs(lean) > 1e-4f) {
        const int sp = rig[Role::Spine], hp = rig[Role::Hips], s2 = rig[Role::Spine2], nk = rig[Role::Neck];
        if (sp >= 0 && hp >= 0) {
            const glm::quat Q = glm::angleAxis(lean, glm::vec3(0.0f, 0.0f, 1.0f));
            auto turn = [&](int j, glm::quat parent, glm::quat q) { pose_[size_t(j)].r = glm::normalize(glm::inverse(parent) * q * parent * pose_[size_t(j)].r); };
            const glm::quat r_s2 = s2 >= 0 ? glm::quat_cast(glm::mat3(model_[size_t(s2)])) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            turn(sp, glm::normalize(glm::quat_cast(glm::mat3(model_[size_t(hp)]))), Q);
            if (nk >= 0 && s2 >= 0) turn(nk, glm::normalize(Q * r_s2), glm::angleAxis(-0.5f * lean, glm::vec3(0.0f, 0.0f, 1.0f)));
            rt.local_to_model(*ctx_, pose_, model_);
            // (duffel3) the carrying side's shoulder pulled down by the weight: its collar bone turned down 0.3 x the lean (1.2 until 2026-12-25: 5 degrees under the other, it hung)
            // (a lean to the left carries on the right)
            const int cl = rig[lean > 0.0f ? Role::RightShoulder : Role::LeftShoulder];
            if (cl >= 0 && s2 >= 0) {
                turn(cl, glm::normalize(glm::quat_cast(glm::mat3(model_[size_t(s2)]))), glm::angleAxis(-0.3f * lean, glm::vec3(0.0f, 0.0f, 1.0f)));
                rt.local_to_model(*ctx_, pose_, model_);
            }
        }
    }
    // LEANING IN TO WHAT IS OUT OF REACH (hold_shaped): what an arm is short of is made up by the trunk, turned over the hips toward it - a
    // little forward for the far knobs, over to one side for a turntable's slider -, the head staying up; over a fifth of a second
    if (in.hold_shaped && in.lod < 2) {
        const int sp = rig[Role::Spine], hp = rig[Role::Hips], s2 = rig[Role::Spine2], nk = rig[Role::Neck];
        glm::vec3 turn(0.0f);
        if (sp >= 0 && hp >= 0 && s2 >= 0 && nk >= 0) {
            const glm::vec3 at(model_[size_t(sp)][3]);
            for (int it = 0; it < 4; ++it)
                for (int side = 0; side < 2; ++side) {
                    if (hold_w_[side] < 0.5f || !shape_on_[side]) continue;
                    const int ua = rig[side == 0 ? Role::LeftArm : Role::RightArm], fa = rig[side == 0 ? Role::LeftForeArm : Role::RightForeArm], hd = rig[side == 0 ? Role::LeftHand : Role::RightHand];
                    const float arm = glm::length(pose_[size_t(fa)].t) + glm::length(pose_[size_t(hd)].t), a0 = glm::length(turn);
                    const glm::vec3 r = (a0 > 1e-5f ? glm::angleAxis(a0, turn / a0) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f)) * (glm::vec3(model_[size_t(ua)][3]) - at);
                    const glm::vec3 way = hold_grip_[side] + shape_back_[side] - at - r; const float far_ = glm::length(way), by = far_ - 0.955f * arm;
                    if (by > 0.0f) turn += glm::cross(r, way / far_ * by) / std::max(glm::dot(r, r), 0.01f);
                }
            if (const float l = glm::length(turn); l > 0.55f) turn *= 0.55f / l;
        }
        shape_lean_ = !started_ || in.teleported ? turn : glm::mix(shape_lean_, turn, 1.0f - std::exp(-dt * 0.69314718f / 0.09f));
        if (const float l = glm::length(shape_lean_); l > 1e-4f && sp >= 0 && hp >= 0 && s2 >= 0 && nk >= 0) {
            const auto put = [&](int j, glm::quat parent, glm::quat q) { pose_[size_t(j)].r = glm::normalize(glm::inverse(parent) * q * parent * pose_[size_t(j)].r); };
            const glm::quat Q = glm::angleAxis(l, shape_lean_ / l), chest = glm::normalize(glm::quat_cast(glm::mat3(model_[size_t(s2)])));
            put(sp, glm::normalize(glm::quat_cast(glm::mat3(model_[size_t(hp)]))), Q);
            put(nk, glm::normalize(Q * chest), glm::angleAxis(-0.65f * l, shape_lean_ / l));
            rt.local_to_model(*ctx_, pose_, model_);
        }
    } else shape_lean_ = glm::vec3(0.0f);
    for (int side = 0; side < 2; ++side) {
        const float w = hold_w_[side];
        if (w <= 0.0f) { for (auto& b : hold_blend_[side]) b.on = false; shape_on_[side] = false; continue; }
        const AnimationSet::Hand& H = set_.hand[side];
        const int ua = rig[side == 0 ? Role::LeftArm : Role::RightArm], fa = rig[side == 0 ? Role::LeftForeArm : Role::RightForeArm],
                  hd = rig[side == 0 ? Role::LeftHand : Role::RightHand];
        if (!H.ok || ua < 0 || fa < 0 || hd < 0) continue;
        const glm::quat r_ua = pose_[size_t(ua)].r, r_fa = pose_[size_t(fa)].r, r_hd = pose_[size_t(hd)].r;
        const float sx = side == 0 ? -1.0f : 1.0f;
        glm::vec3 a1 = glm::length(hold_fingers_[side]) > 1e-4f ? glm::normalize(hold_fingers_[side]) : glm::vec3(0.0f, 0.0f, -1.0f);
        glm::vec3 n1 = hold_palm_[side] - a1 * glm::dot(hold_palm_[side], a1);
        n1 = glm::length(n1) > 1e-4f ? glm::normalize(n1) : glm::vec3(-sx, 0.0f, 0.0f);
        // the palm's middle is on the grip: the wrist a palm's length back along the fingers, and off the surface
        const bool shaped = in.hold_shaped && whole_hand(H) && in.lod < 2;
        const bool point = !shaped && (in.hold_point[side] || (hold_posed_ && hold_pointed_[side])) && H.finger[0][2] >= 0;
        glm::vec3 grip = hold_grip_[side];
        if (const AnimationSet::Hand& L = set_.hand[0]; side && point && hold_posed_ && hold_on_ >= 0.0f && whole_hand(L)) {
            const auto end = [&](int f) { const int j3 = L.finger[f][2]; return glm::vec3(model_[size_t(j3)] * glm::vec4(L.tip[f], 1.0f)); };
            const int f = std::min(int(hold_on_), 3); grip += glm::mix(end(f), end(std::min(f + 1, 3)), std::clamp(hold_on_ - float(f), 0.0f, 1.0f));
        }
        glm::vec3 wrist = grip - a1 * (H.palm * 0.80f) - n1 * 0.028f;
        const float hang = std::clamp(in.hold_hang[side], 0.0f, 1.0f);
        if (hang > 0.0f) {
            const glm::vec3 sh(model_[size_t(ua)][3]), way = glm::normalize(in.hold_hang_way[side]);
            const float arm = glm::length(pose_[size_t(fa)].t) + glm::length(pose_[size_t(hd)].t);
            wrist = glm::mix(wrist, sh + way * (0.982f * arm), hang);
            a1 = glm::normalize(glm::mix(a1, glm::normalize(way + glm::vec3(-0.05f * sx, 0.0f, 0.02f)), hang));
            glm::vec3 to_leg(-sx, 0.0f, 0.22f);                       // (the palm to the thigh and a little back: the thumb's side forward and in)
            to_leg -= a1 * glm::dot(to_leg, a1); n1 -= a1 * glm::dot(n1, a1);
            n1 = glm::normalize(glm::mix(glm::normalize(n1), glm::normalize(to_leg), hang)); n1 = glm::normalize(n1 - a1 * glm::dot(n1, a1));
        }
        // The normal outward/back pole becomes parallel to the reach when
        // a bent arm brings a drink to the face. Keep the elbow below
        // the wrist and slightly ahead of the ribs through that arc.
        glm::vec3 pole = glm::mix(glm::vec3(sx * .9f, -1.f, .5f),
                                  glm::vec3(sx * .38f, -1.f, -.53f),
                                  std::clamp(hold_tuck_[side], 0.f, 1.f)) + hang * glm::vec3(-sx * .65f, 0.f, .7f);      // (hanging: the elbow back, not out)
        if (glm::dot(hold_elbow_[side], hold_elbow_[side]) > .01f) pole = hold_elbow_[side];
        const glm::mat3 F0(H.a0, H.n0, H.b0), F1(a1, n1, glm::cross(a1, n1));
        const glm::quat G = glm::quat_cast(F1 * glm::transpose(F0));
        glm::quat f_was[4][3], t_was[3];
        for (int f = 0; f < 4; ++f) for (int j = 0; j < 3; ++j) f_was[f][j] = H.finger[f][j] >= 0 ? pose_[size_t(H.finger[f][j])].r : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        for (int j = 0; j < 3; ++j) t_was[j] = H.thumb[j] >= 0 ? pose_[size_t(H.thumb[j])].r : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        const int grasp = !point && !shaped && in.lod < 2 && H.finger[0][2] >= 0 && H.finger[1][2] >= 0 && H.thumb[2] >= 0 ? in.hold_grasp[side] : 0;
        if (grasp) {
            // A PINCH or FINGERTIPS: the fingers first, the hand turned as the grip says, then the wrist where that brings the tips to it
            static const float kPinch[4][3] = { { 0.62f, 0.78f, 0.42f }, { 0.78f, 0.86f, 0.46f }, { 0.94f, 0.98f, 0.52f }, { 1.04f, 1.06f, 0.56f } };
            static const float kTips[4][3] = { { 0.34f, 0.42f, 0.24f }, { 0.36f, 0.44f, 0.24f }, { 0.40f, 0.46f, 0.26f }, { 0.42f, 0.48f, 0.28f } };
            const auto& bend = grasp == 1 ? kPinch : kTips;
            for (int f = 0; f < 4; ++f)
                for (int j = 0; j < 3; ++j)
                    if (H.finger[f][j] >= 0) pose_[size_t(H.finger[f][j])].r = glm::angleAxis(bend[f][j] + (j == 0 ? in.hold_tap[side][f] : 0.0f), H.b0);
            for (int j = 0; j < 3; ++j)
                pose_[size_t(H.thumb[j])].r = glm::angleAxis(-sx * (j == 0 ? (grasp == 1 ? 0.62f : 0.22f) : 0.0f), H.a0) * glm::angleAxis(j == 0 ? 0.30f : grasp == 1 ? 0.34f : 0.16f, H.b0);
            fit_limb(ua, fa, hd, wrist, &pole, true);
            pose_[size_t(hd)].r = glm::normalize(glm::inverse(glm::quat_cast(glm::mat3(model_[size_t(fa)]))) * G);
            rt.local_to_model(*ctx_, pose_, model_);
            const auto tip_of = [&](int f) { const int j3 = H.finger[f][2]; return glm::vec3(model_[size_t(j3)][3]) + glm::mat3(model_[size_t(j3)]) * H.tip[f]; };
            const glm::vec3 t1(model_[size_t(H.thumb[1])][3]), t2(model_[size_t(H.thumb[2])][3]);
            const glm::vec3 tip = grasp == 1 ? 0.5f * (tip_of(0) + t2 + 0.8f * (t2 - t1)) : 0.5f * (tip_of(0) + tip_of(1));
            wrist = glm::vec3(model_[size_t(hd)][3]) + (hold_grip_[side] - tip);
        }
        if (shaped) {
            shaped_hand(in, side, dt);
            fit_limb(ua, fa, hd, wrist, &pole, true);
            pose_[size_t(hd)].r = glm::normalize(glm::inverse(glm::quat_cast(glm::mat3(model_[size_t(fa)]))) * G);
            rt.local_to_model(*ctx_, pose_, model_);
            const auto tip_of = [&](int f) { const int j3 = H.finger[f][2]; return glm::vec3(model_[size_t(j3)][3]) + glm::mat3(model_[size_t(j3)]) * H.tip[f]; };
            const glm::vec3 t1(model_[size_t(H.thumb[1])][3]), t2(model_[size_t(H.thumb[2])][3]), hand_at(model_[size_t(hd)][3]);
            const float* k = shape_w_[side];
            const glm::vec3 on = k[0] * (hand_at + a1 * (H.palm * 0.80f) + n1 * 0.028f) + k[1] * 0.5f * (tip_of(0) + t2 + 0.8f * (t2 - t1)) + k[2] * 0.5f * (tip_of(0) + tip_of(1)) + k[3] * tip_of(0);
            wrist = hand_at + (hold_grip_[side] - on / std::max(k[0] + k[1] + k[2] + k[3], 1e-4f));
            shape_back_[side] = wrist - hold_grip_[side];
        } else shape_on_[side] = false;
        if (point) {
            // ("press") POINTING: the index straight, the others and the thumb a fist; the hand turned as the grip says, and
            // the wrist where that puts the index FINGERTIP on hold_grip (the hand's turn is fixed in model space, so the tip's
            // offset from the wrist is too: measured once on the posed hand)
            for (int f = 0; f < 4; ++f)
                for (int j = 0; j < 3; ++j)
                    if (H.finger[f][j] >= 0) pose_[size_t(H.finger[f][j])].r = f == 0 ? glm::angleAxis(0.04f, H.b0) : glm::angleAxis(j == 0 ? 1.45f : j == 1 ? 1.55f : 1.0f, H.b0);
            for (int j = 0; j < 3; ++j)
                if (H.thumb[j] >= 0) pose_[size_t(H.thumb[j])].r = glm::angleAxis(-sx * (j == 0 ? 0.70f : 0.0f), H.a0) * glm::angleAxis(j == 0 ? 0.30f : 0.45f, H.b0);
            fit_limb(ua, fa, hd, wrist, &pole, true);
            pose_[size_t(hd)].r = glm::normalize(glm::inverse(glm::quat_cast(glm::mat3(model_[size_t(fa)]))) * G);
            rt.local_to_model(*ctx_, pose_, model_);
            const int j3 = H.finger[0][2];
            const glm::vec3 tip = glm::vec3(model_[size_t(j3)][3]) + glm::mat3(model_[size_t(j3)]) * H.tip[0];
            wrist = glm::vec3(model_[size_t(hd)][3]) + (grip - tip);
        }
        if (in.hold_exact) {      // (out of this arm's reach: the drawn body's own goes on to it; the skeleton's own shoulder gives a little, as a heavy ball pulls it)
            const glm::vec3 sh(model_[size_t(ua)][3]), to = wrist - sh; const float far = glm::length(to), arm = 0.998f * (glm::length(pose_[size_t(fa)].t) + glm::length(pose_[size_t(hd)].t));
            hold_beyond_[side] = glm::vec3(0.0f);
            if (far > arm) {
                const glm::vec3 short_by = to * ((far - arm) / far); const int above = rt.skeleton().parents[size_t(ua)];
                if (in.body_rest.empty() && above >= 0) {
                    pose_[size_t(ua)].t += glm::inverse(glm::quat_cast(glm::mat3(model_[size_t(above)]))) * (short_by * (std::min(w, 0.03f / glm::length(short_by))));
                    rt.local_to_model(*ctx_, pose_, model_);
                } else hold_beyond_[side] = short_by * w;
            }
        }
        fit_limb(ua, fa, hd, wrist, &pole, true);
        const glm::quat Rf = glm::quat_cast(glm::mat3(model_[size_t(fa)]));
        pose_[size_t(hd)].r = glm::normalize(glm::inverse(Rf) * G);
        // eased: between where the arm was and where the grip wants it
        const float s = w * w * (3.0f - 2.0f * w);
        pose_[size_t(ua)].r = steady_mix(hold_blend_[side][0], r_ua, pose_[size_t(ua)].r, s);
        pose_[size_t(fa)].r = steady_mix(hold_blend_[side][1], r_fa, pose_[size_t(fa)].r, s);
        pose_[size_t(hd)].r = steady_mix(hold_blend_[side][2], r_hd, pose_[size_t(hd)].r, s);
        // the fingers round it, the thumb over them
        if (point || grasp || shaped) {  // (the pointing hand's fingers, eased from the pose's own as the arm is)
            for (int f = 0; f < 4; ++f) for (int j = 0; j < 3; ++j) if (H.finger[f][j] >= 0) { glm::quat& q = pose_[size_t(H.finger[f][j])].r; q = glm::slerp(f_was[f][j], q, s); }
            for (int j = 0; j < 3; ++j) if (H.thumb[j] >= 0) { glm::quat& q = pose_[size_t(H.thumb[j])].r; q = glm::slerp(t_was[j], q, s); }
        } else if (in.lod < 2) {
            wear_hand(side, hold_posed_ ? hold_pose_[side] : closed_hand(std::clamp(hold_curl_[side], 0.0f, 1.0f) * s), s);      // (each finger as far as it has to go, the thumb over them: anim/live_hands.h)
        }
        rt.local_to_model(*ctx_, pose_, model_);
    }
}

// RESTING THE FOREARMS (CharacterAnimationInput::rest_*): the clips at the bar were made without
// a counter, and their hands are where the generator's counter was - out in front at about
// shoulder height, the arms straight. Here each hand that is out in front at about the counter's
// height goes on THIS counter: the wrist just over its top, a little past its edge (never further
// than the forearm reaches with the elbow bent), the palm down, the fingers forward and in. A
// hand that goes up (the glass to the mouth) or stays near the body is left as the clip has it.
void CharacterAnimator::rest_layer(const CharacterAnimationInput& in) {
    rest_k_[0] = rest_k_[1] = 0.0f;
    if (!in.rest_hands || in.lod >= 3) { rest_blend_[0].on = rest_blend_[1].on = false; return; }
    const IAnimationRuntime& rt = *set_.runtime;
    const Rig& rig = rt.rig();
    rt.local_to_model(*ctx_, pose_, model_);
    auto smooth = [](float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
    for (int side = 0; side < 2; ++side) {
        if (!((in.rest_hands >> side) & 1u)) continue;
        const AnimationSet::Hand& H = set_.hand[side];
        const int ua = rig[side == 0 ? Role::LeftArm : Role::RightArm], fa = rig[side == 0 ? Role::LeftForeArm : Role::RightForeArm],
                  hd = rig[side == 0 ? Role::LeftHand : Role::RightHand];
        if (ua < 0 || fa < 0 || hd < 0) continue;
        const glm::vec3 w(model_[size_t(hd)][3]), sh(model_[size_t(ua)][3]);
        rest_from_[side] = w;
        const float fwd = -w.z, up = w.y - in.rest_top;
        // (up to the mouth: left alone from 0.22 m over the top; in the lap or at the side: from
        //  0.30 m under it, or nearer the body than a hand before the edge)
        const float k = (1.0f - smooth(0.22f, 0.42f, up)) * smooth(-0.30f, -0.14f, up) * smooth(in.rest_edge - 0.24f, in.rest_edge - 0.08f, fwd);
        rest_k_[side] = k;
        if (k <= 1e-3f) { rest_blend_[side].on = false; continue; }
        const float sx = side == 0 ? -1.0f : 1.0f;
        // where on the counter: a little past the edge, not further than the arm reaches bent
        // (shoulder to wrist at most 0.82 of the arm: the elbow stays bent)
        const float l1 = glm::length(glm::vec3(model_[size_t(fa)][3]) - sh), l2 = glm::length(w - glm::vec3(model_[size_t(fa)][3]));
        // (the clips reach 0.09 - 0.12 m past this counter's edge with the arms nearly straight: the
        //  wrist is taken back to where a forearm lies on it, the hands nearer each other)
        glm::vec3 t(std::clamp(w.x * sx, 0.10f, 0.26f) * sx, in.rest_top + in.rest_wrist_up,
                    -std::clamp(fwd, in.rest_edge + 0.06f, in.rest_edge + in.rest_reach));
        // (by as much as it is too far. It went back in steps of 3 cm until 2027-01-02: with every breath the arm was one step nearer or further,
        //  and who sat at a bar twitched at the elbow two or three times a second)
        if (const glm::vec3 d = t - sh; glm::length(d) > 0.80f * (l1 + l2)) {
            const float most = 0.80f * (l1 + l2), fits = std::sqrt(std::max(0.0f, most * most - d.x * d.x - d.y * d.y));
            t.z = std::min({ sh.z - fits, t.z + 0.18f, std::max(t.z, -(in.rest_edge - 0.05f)) });
        }
        const glm::vec3 target = glm::mix(w, t, k);
        const glm::quat r_hd = glm::quat_cast(glm::mat3(model_[size_t(hd)]));
        // (the elbow: the clip's own where the hand is the clip's, the counter's way out and down as it goes on
        //  it - 2026-12-02: the counter's way at every k, and at k = 0.001 the layer let go and the elbow
        //  jumped 16 cm back to the clip's, 46 rad/s)
        const glm::vec3 own = glm::vec3(model_[size_t(fa)][3]) - sh;
        const glm::vec3 pole = glm::mix(glm::length(own) > 1e-4f ? glm::normalize(own) : glm::vec3(0.0f, -1.0f, 0.0f), glm::normalize(glm::vec3(sx * 0.8f, -1.0f, 0.6f)), k);
        fit_limb(ua, fa, hd, target, &pole, false);
        // the hand flat on the counter: palm down, fingers forward and a little in
        if (H.ok) {
            const glm::vec3 a1 = glm::normalize(glm::vec3(-sx * 0.35f, -0.08f, -1.0f)), n1(0.0f, -1.0f, 0.0f);
            const glm::vec3 n1o = glm::normalize(n1 - a1 * glm::dot(n1, a1));
            const glm::mat3 F0(H.a0, H.n0, H.b0), F1(a1, n1o, glm::cross(a1, n1o));
            const glm::quat G = glm::quat_cast(F1 * glm::transpose(F0));
            const glm::quat Rf = glm::quat_cast(glm::mat3(model_[size_t(fa)]));
            const glm::quat want = steady_mix(rest_blend_[side], r_hd, G, k);
            pose_[size_t(hd)].r = glm::normalize(glm::inverse(Rf) * want);
            // (a hand that lies on something: the fingers nearly straight, not a hanging hand's curl)
            if (in.lod < 2) wear_hand(side, lying_hand(in.variation, side, time_), k);
        }
        rt.local_to_model(*ctx_, pose_, model_);
    }
}

}  // namespace vibe::anim
