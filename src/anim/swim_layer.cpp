// SWIMMING ON THE SKELETON (2026-12-26): anim/swim_pose.h says where the limbs are, this puts them there. A body in the water stands on nothing: the
// whole pose is made here from the rest pose - trunk, head, arms, legs, hands, feet - and blended in and out like a seat's.
//
// Each upper arm, forearm, thigh and shin is placed by a FRAME (along the bone, the way the joint bends), not by the shortest turn from
// where it was: an arm that goes right round once a stroke would come out of shortest turns with its skin wrung.
#include "anim/character_animator.h"
#include "anim/live_hands.h"
#include "anim/swim_pose.h"

#include <algorithm>
#include <cmath>

namespace vibe::anim {

namespace {
glm::vec3 unit(glm::vec3 v, glm::vec3 or_else) { const float l = glm::length(v); return l > 1e-5f ? v / l : or_else; }
// along a, b as near as it goes square to it
glm::mat3 frame(glm::vec3 a, glm::vec3 b) {
    a = unit(a, { 0.0f, 1.0f, 0.0f });
    b = unit(b - a * glm::dot(a, b), std::abs(a.y) < 0.9f ? glm::normalize(glm::vec3(0, 1, 0) - a * a.y) : glm::normalize(glm::vec3(0, 0, 1) - a * a.z));
    return { a, b, glm::cross(a, b) };
}
}  // namespace

void CharacterAnimator::swim(const CharacterAnimationInput& in) {
    using namespace vibe::anim::swim;
    const IAnimationRuntime& rt = *set_.runtime;
    const Rig& rig = rt.rig();
    const SkeletonDef& sk = rt.skeleton();
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    const glm::vec3 X(1.0f, 0.0f, 0.0f), Y(0.0f, 1.0f, 0.0f), Z(0.0f, 0.0f, 1.0f);
    State& w = swim_;
    const bool entered = !started_ || in.teleported || last_mode_ != 3;
    const glm::vec2 v(in.velocity.x, in.velocity.z);
    const float flat = glm::length(v), speed = glm::length(in.velocity);
    if (entered) { const int n = w.beats; w = State{}; w.beats = n; w.cycle = 0.80f; w.under = in.swim.under; w.level = in.position.y + in.swim.surface; w.tilt = in.swim.slope; }

    // ---- which stroke, how far into it ----
    const float under_now = std::clamp(in.swim.under, 0.0f, 1.0f);
    const float pace = glm::mix(flat, speed, under_now);
    // (seen from himself he may go sideways or back: then he treads)
    const float ahead = in.face_travel || flat < 0.05f ? 1.0f : std::clamp(0.5f + glm::dot(v / std::max(flat, 1e-3f), glm::vec2(std::sin(in.facing_yaw), -std::cos(in.facing_yaw))), 0.0f, 1.0f);
    spring_to(w.prone, w.prone_v, ease((pace - 0.35f) / 0.75f) * glm::mix(ahead, 1.0f, under_now), 0.17f, dt);
    spring_to(w.crawl, w.crawl_v, ease((flat - 2.05f) / 0.5f) * (1.0f - under_now), 0.20f, dt);
    spring_to(w.under, w.under_v, under_now, 0.15f, dt);
    // (under water the body lies along its way; in his own view along the view, so that his arms stay where he looks)
    spring_to(w.slope, w.slope_v, under_now * (in.first_person ? std::clamp(in.aim_pitch, -1.2f, 1.2f) : std::atan2(in.velocity.y, std::max(flat, 0.35f)) * ease(speed / 0.8f)), 0.16f, dt);
    // (a body a man long and as heavy as the water does not follow every ripple)
    spring_to(w.level, w.level_v, in.position.y + in.swim.surface, 0.035f, dt);
    spring_to(w.tilt, w.tilt_v, std::clamp(in.swim.slope, -0.40f, 0.40f), 0.07f, dt);
    const float surface = w.level - in.position.y;
    const float prone = std::clamp(w.prone, 0.0f, 1.0f), fast = std::clamp(w.crawl, 0.0f, 1.0f), deep = std::clamp(w.under, 0.0f, 1.0f);
    const float before = w.cycle;
    w.cycle += dt * glm::mix(breast_rate(pace), crawl_rate(flat), fast) * glm::mix(0.6f, 1.0f, prone);
    w.tread_t += dt;
    w.beat = prone > 0.5f && !entered ? beat(before, w.cycle, fast) : Beat{};
    if (w.beat.hand >= 0) { ++w.beats; w.beat.strength *= prone; }
    if (w.cycle > 4096.0f) w.cycle -= 4096.0f;
    Pose p = tread(w.tread_t);
    if (prone > 1e-3f) {
        Pose s = fast < 0.999f ? breast(w.cycle, deep) : Pose{};
        if (fast > 1e-3f) { const Pose c = crawl(w.cycle); s = fast < 0.999f ? mix(s, c, fast) : c; }
        p = prone < 0.999f ? mix(p, s, prone) : s;
    }
    const bool climbing = in.swim.climb >= 0.0f;
    if (climbing) p = mix(p, climb_out(in.swim.climb), ease(in.swim.climb / 0.18f));

    // ---- the trunk and the head ----
    rt.rest_pose(pose_);
    rt.local_to_model(*ctx_, pose_, model_);
    glm::quat rest_q[4]{};
    const Role arm_r[2][4] = { { Role::LeftShoulder, Role::LeftArm, Role::LeftForeArm, Role::LeftHand }, { Role::RightShoulder, Role::RightArm, Role::RightForeArm, Role::RightHand } };
    const Role leg_r[2][3] = { { Role::LeftUpLeg, Role::LeftLeg, Role::LeftFoot }, { Role::RightUpLeg, Role::RightLeg, Role::RightFoot } };
    for (int s = 0; s < 2; ++s) if (const int f = rig[leg_r[s][2]]; f >= 0) rest_q[s] = glm::quat_cast(glm::mat3(model_[size_t(f)]));
    // The rest pose is a standing man facing -z: `R` is how far a part has been turned from there, in the model.
    const int hips = rig[Role::Hips];
    glm::quat R(1.0f, 0.0f, 0.0f, 0.0f);
    auto turn = [&](Role r, const glm::quat& q) {      // (q about the part's own axes)
        const int j = rig[r];
        if (j < 0) return;
        rotate_in_model(j, glm::normalize(R * q * glm::inverse(R)));
        R = glm::normalize(R * q);
    };
    turn(Role::Hips, glm::angleAxis(-p.pitch + (w.slope + std::atan(w.tilt) * (1.0f - deep)) * prone, X) * glm::angleAxis(p.roll * p.hip_roll, Y));
    const glm::quat Rh = R;
    const float breath = 0.010f * std::sin(time_ * 1.9f);
    for (Role r : { Role::Spine, Role::Spine1, Role::Spine2 }) turn(r, glm::angleAxis(p.roll * (1.0f - p.hip_roll) / 3.0f, Y) * glm::angleAxis(p.arch / 3.0f + breath, X));
    const glm::quat Rc = R;
    const float look_y = -p.head_turn;      // (a turn to the right is a negative one about the spine)
    turn(Role::Neck, glm::angleAxis(0.45f * look_y, Y) * glm::angleAxis(0.45f * p.head_up, X));
    turn(Role::Head, glm::angleAxis(0.55f * look_y, Y) * glm::angleAxis(0.55f * p.head_up, X));
    // (reaching: the shoulder goes with the arm)
    for (int s = 0; s < 2; ++s) {
        R = Rc;
        const float side = s ? 1.0f : -1.0f, reach = std::clamp(p.arm[s].end.y, -0.35f, 1.0f), fore = std::clamp(-p.arm[s].end.z, 0.0f, 1.0f);
        turn(arm_r[s][0], glm::angleAxis(side * 0.36f * reach, Z) * glm::angleAxis(side * 0.16f * fore * (1.0f - std::abs(reach)), Y));
    }
    rt.local_to_model(*ctx_, pose_, model_);

    // ---- the limbs, from the shoulders and the hips ----
    auto limb = [&](int a, int b, int c, glm::vec3 to, glm::vec3 pole, glm::vec3 rest_pole, const glm::quat& frame_q, float soft) {
        const glm::vec3 pa(model_[size_t(a)][3]);
        const float l1 = glm::length(sk.rest_pos[size_t(b)] - sk.rest_pos[size_t(a)]), l2 = glm::length(sk.rest_pos[size_t(c)] - sk.rest_pos[size_t(b)]), L = l1 + l2;
        glm::vec3 d = to - pa;
        float dist = std::max(glm::length(d), 1e-3f);
        const glm::vec3 dir = d / dist;
        if (const float ds = L * (1.0f - soft); dist > ds) dist = ds + soft * L * (1.0f - std::exp(-(dist - ds) / (soft * L)));
        dist = std::clamp(dist, std::abs(l1 - l2) + 0.02f, L * 0.996f);
        const float ca = std::clamp((l1 * l1 + dist * dist - l2 * l2) / (2.0f * l1 * dist), -1.0f, 1.0f);
        const glm::vec3 side = frame(dir, frame_q * pole)[1];
        const glm::vec3 pb = pa + dir * (l1 * ca) + side * (l1 * std::sqrt(std::max(0.0f, 1.0f - ca * ca))), pc = pa + dir * dist;
        const glm::vec3 hinge = glm::normalize(glm::cross(dir, side));
        // (the hinge is square to both bones: the frames carry it, at rest and now)
        const glm::vec3 ra = glm::normalize(sk.rest_pos[size_t(b)] - sk.rest_pos[size_t(a)]), rb = glm::normalize(sk.rest_pos[size_t(c)] - sk.rest_pos[size_t(b)]);
        const glm::vec3 rh = glm::normalize(glm::cross(ra, frame(ra, rest_pole)[1]));
        rt.rest_pose(next_);
        auto put = [&](int j, glm::vec3 rest_dir, glm::vec3 now_dir) {
            // the joint's rest turn in the model
            glm::quat rq = next_[size_t(j)].r;
            for (int q = sk.parents[size_t(j)]; q >= 0; q = sk.parents[size_t(q)]) rq = next_[size_t(q)].r * rq;
            const glm::quat want = glm::normalize(glm::quat_cast(frame(now_dir, hinge) * glm::transpose(frame(rest_dir, rh))) * rq);
            const int par = sk.parents[size_t(j)];
            pose_[size_t(j)].r = glm::normalize(glm::inverse(par >= 0 ? model_rotation(par) : glm::quat(1, 0, 0, 0)) * want);
        };
        put(a, ra, pb - pa);
        put(b, rb, pc - pb);
        rt.local_to_model(*ctx_, pose_, model_);
    };
    // ---- where it lies in the water ----
    // Upright the eye is where the controller has it (just over the water, on the swell); lying, the head is as high as the stroke has it.
    const int head = rig[Role::Head];
    if (hips >= 0 && head >= 0) {
        const float eye_over = std::max(1.66f - sk.rest_pos[size_t(head)].y, 0.05f);
        const glm::vec3 hd(model_[size_t(head)][3]);
        const glm::vec3 eye = hd + Rc * glm::vec3(0.0f, eye_over, -0.09f);
        // (from himself the eye stays the eye; in the crawl the body is 0.3 m further on and a little higher, or his reaching hand is 60 degrees
        //  under the view and never seen - not when he looks down at himself. Seen from outside the capsule's middle is under the chest, not at the brow)
        const float show = in.first_person ? fast * std::clamp(1.0f + in.aim_pitch / 0.7f, 0.0f, 1.0f) : 0.0f;
        const float back = (in.first_person ? 0.02f + 0.25f * show : 0.36f) * prone;
        glm::vec3 to(in.eye_local.x - eye.x, 0.0f, in.eye_local.z - back - eye.z);
        const float upright = in.eye_local.y - eye.y, lying = glm::mix(surface + p.head - hd.y, in.eye_local.y - eye.y, deep);
        to.y = glm::mix(upright, lying, prone) + 0.08f * show * prone;
        if (climbing) to.y = upright - 0.32f * window(in.swim.climb, 0.22f, 0.46f, 0.58f, 0.92f);      // (bent over his hands while they press, and over the knee)
        const int par = sk.parents[size_t(hips)];
        pose_[size_t(hips)].t += glm::inverse(par >= 0 ? model_rotation(par) : glm::quat(1, 0, 0, 0)) * to;
        rt.local_to_model(*ctx_, pose_, model_);
    }

    for (int s = 0; s < 2; ++s) {
        const float side = s ? 1.0f : -1.0f;
        const int a = rig[leg_r[s][0]], b = rig[leg_r[s][1]], c = rig[leg_r[s][2]];
        if (a < 0 || b < 0 || c < 0) continue;
        const float len = glm::length(sk.rest_pos[size_t(b)] - sk.rest_pos[size_t(a)]) + glm::length(sk.rest_pos[size_t(c)] - sk.rest_pos[size_t(b)]);
        auto own = [&](glm::vec3 q) { return Rh * glm::vec3(side * q.x, q.y, q.z); };
        glm::vec3 to = glm::vec3(model_[size_t(a)][3]) + own(p.leg[s].end) * len, toes = own(p.leg[s].dir), sole = own(p.leg[s].flat);
        if (climbing) {      // (the right foot up on to it, then the left)
            const float on = s ? ease((in.swim.climb - 0.36f) / 0.26f) : ease((in.swim.climb - 0.56f) / 0.28f);
            to = glm::mix(to, in.swim.stand[s], on) + glm::vec3(0.0f, 0.16f * std::sin(3.14159f * on), 0.0f);
            toes = glm::mix(toes, -Z, on); sole = glm::mix(sole, -Y, on);
        }
        limb(a, b, c, to, glm::vec3(side * p.leg[s].pole.x, p.leg[s].pole.y, p.leg[s].pole.z), -Z, Rh, 0.05f);
        const glm::mat3 F0 = frame(-Z, -Y), F1 = frame(toes, sole);
        pose_[size_t(c)].r = glm::normalize(glm::inverse(model_rotation(b)) * glm::quat_cast(F1 * glm::transpose(F0)) * rest_q[s]);
    }
    rt.local_to_model(*ctx_, pose_, model_);

    // ---- the arms, the hands ----
    for (int s = 0; s < 2; ++s) {
        const float side = s ? 1.0f : -1.0f;
        const int a = rig[arm_r[s][1]], b = rig[arm_r[s][2]], c = rig[arm_r[s][3]];
        if (a < 0 || b < 0 || c < 0) continue;
        const float len = glm::length(sk.rest_pos[size_t(b)] - sk.rest_pos[size_t(a)]) + glm::length(sk.rest_pos[size_t(c)] - sk.rest_pos[size_t(b)]);
        auto own = [&](glm::vec3 q) { return Rc * glm::vec3(side * q.x, q.y, q.z); };
        glm::vec3 to = glm::vec3(model_[size_t(a)][3]) + own(p.arm[s].end) * len;
        glm::vec3 fingers = own(p.arm[s].dir), palm = own(p.arm[s].flat);
        if (climbing) {
            const float on = ease(in.swim.climb / 0.22f) * (1.0f - ease((in.swim.climb - 0.52f) / 0.16f));
            const glm::vec3 a1 = glm::normalize(glm::vec3(-side * 0.20f, 0.10f, -1.0f)), n1(0.0f, -1.0f, 0.0f);
            const float palm_len = set_.hand[s].ok ? set_.hand[s].palm : 0.08f;
            to = glm::mix(to, in.swim.edge[s] - a1 * (0.7f * palm_len) + glm::vec3(0.0f, 0.03f, 0.0f), on);
            fingers = glm::mix(unit(fingers, a1), a1, on); palm = glm::mix(unit(palm, n1), n1, on);
        }
        limb(a, b, c, to, glm::vec3(side * p.arm[s].pole.x, p.arm[s].pole.y, p.arm[s].pole.z), Z, Rc, 0.05f);
        if (const AnimationSet::Hand& H = set_.hand[s]; H.ok) {
            const glm::mat3 F0(H.a0, H.n0, H.b0), F1 = frame(fingers, palm);
            // (never further out of line with the forearm than a loose wrist goes)
            const glm::quat want = glm::quat_cast(F1 * glm::transpose(F0)), fore = model_rotation(b);
            glm::quat rel = glm::normalize(glm::inverse(fore) * want), rest = next_[size_t(c)].r, off = glm::normalize(rel * glm::inverse(rest));
            if (off.w < 0.0f) off = -off;
            const float ang = 2.0f * std::acos(std::clamp(off.w, -1.0f, 1.0f)), most = 1.25f;
            if (ang > most) off = glm::slerp(glm::quat(1, 0, 0, 0), off, (most + 0.35f * (1.0f - std::exp(-(ang - most) / 0.35f))) / ang);
            pose_[size_t(c)].r = glm::normalize(off * rest);
            // the fingers together and long, not stiff: a little cupped in the pull, loose over the water
            if (in.lod < 2) {
                HandPose h = anim::mix(shapes::kShape[shapes::kFlat], shapes::kShape[shapes::kLoose], 0.28f);
                for (int f = 0; f < 4; ++f) { h.curl[f][0] += 0.05f * std::sin(time_ * 1.3f + float(f) * 0.7f + float(s)); h.spread[f] *= 0.7f; }
                wear_hand(s, h, 1.0f);
            }
        }
    }
    rt.local_to_model(*ctx_, pose_, model_);
    if (in.life_on_clip || !in.first_person) face_layer(in);

    src_ = pose_;
    if (entered && started_ && !in.teleported) {
        inert_.transition(src_, src_, 0.0f);
        if (last_mode_ == 2 && warp_had_ && hips >= 0) inert_.add_offset(size_t(hips), glm::inverse(src_[0].r) * warp_last_);
    }
    warp_had_ = false; warp_carry_ = glm::vec3(0.0f);
    last_mode_ = 3;
    inert_.apply(src_, dt, std::max(tuning.inertial_halflife, 0.13f), pose_);
    started_ = true;
    rt.local_to_model(*ctx_, pose_, model_);
    for (int s = 0; s < 2; ++s) {
        if (const int c = rig[arm_r[s][3]]; c >= 0) w.hand[s] = glm::vec3(model_[size_t(c)][3]);
        if (const int c = rig[leg_r[s][2]]; c >= 0) w.foot[s] = glm::vec3(model_[size_t(c)][3]);
    }
    dbg_.mode = climbing ? "climb out" : prone < 0.5f ? "tread" : fast > 0.5f ? "crawl" : deep > 0.5f ? "dive" : "breast";
}

}  // namespace vibe::anim
