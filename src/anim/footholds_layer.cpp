// ONE FOOT TO A TREAD, on the body (anim/footholds.h says where; CharacterAnimationInput::footholds): after the walk's own feet
// (CharacterAnimator::feet), which go on underneath, so the first and the last of these steps begin and end in it.
#include "anim/character_animator.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::anim {

namespace {
glm::vec3 to_model(glm::vec3 w, float yaw) {
    const float s = std::sin(yaw), c = std::cos(yaw);
    return {c * w.x + s * w.z, w.y, -s * w.x + c * w.z};
}
glm::vec3 to_world(glm::vec3 m, float yaw) {
    const float s = std::sin(yaw), c = std::cos(yaw);
    return {c * m.x - s * m.z, m.y, s * m.x + c * m.z};
}
glm::quat about_x(float a) { return glm::angleAxis(a, glm::vec3(1.f, 0.f, 0.f)); }
}  // namespace

void CharacterAnimator::footholds_layer(const CharacterAnimationInput& in, float dt) {
    namespace fh = footholds;
    auto& me = treads_;
    // (whoever knew the places may stop saying so with a foot still on one - he has turned off into the aisle: it is let go over a fifth of a second)
    const bool given = in.footholds.n >= 2;
    if (given) me.last = in.footholds;
    if ((!given && me.t <= 0.f) || in.first_person || !in.grounded || in.teleported && !given) { me = {}; return; }
    const Footholds& f = me.last;
    const IAnimationRuntime& rt = *set_.runtime;
    const Rig& rig = rt.rig();
    const SkeletonDef& sk = rt.skeleton();
    static constexpr Role kUp[2] = { Role::LeftUpLeg, Role::RightUpLeg }, kKnee[2] = { Role::LeftLeg, Role::RightLeg },
                          kFoot[2] = { Role::LeftFoot, Role::RightFoot }, kToe[2] = { Role::LeftToe, Role::RightToe };
    const int hips = rig[Role::Hips];
    if (hips < 0 || rest_model_q_.size() != pose_.size()) return;
    fh::Leg leg[2];
    glm::vec3 was[2], ahead_rest[2];
    for (int s = 0; s < 2; ++s) {
        const int up = rig[kUp[s]], lo = rig[kKnee[s]], ft = rig[kFoot[s]], toe = rig[kToe[s]];
        if (up < 0 || lo < 0 || ft < 0 || toe < 0) return;
        glm::vec3 sole = sk.rest_pos[size_t(toe)] - sk.rest_pos[size_t(ft)];
        sole.y = 0.f;
        leg[s] = { std::clamp(sk.rest_pos[size_t(ft)].y, .05f, .16f), std::clamp(glm::length(sole), .08f, .2f),
                   glm::length(sk.rest_pos[size_t(lo)] - sk.rest_pos[size_t(up)]) + glm::length(sk.rest_pos[size_t(ft)] - sk.rest_pos[size_t(lo)]),
                   stand_hips_ + sk.rest_pos[size_t(up)].y - sk.rest_pos[size_t(hips)].y };
        ahead_rest[s] = glm::length(sole) > 1e-4f ? glm::normalize(sole) : glm::vec3(0.f, 0.f, -1.f);
        was[s] = glm::vec3(model_[size_t(ft)][3]);
    }
    const glm::vec3 ahead = to_model({ f.way.x, 0.f, f.way.y }, in.facing_yaw);
    // The foot that is in the air goes first, or the one behind: which one takes the even places. (Settled as the first of them is left
    // for: two steps before it the walk still has both, and may land the other one past it.)
    const bool begins = !me.on;
    if (begins) { const Footholds l = me.last; me = {}; me.last = l; me.on = true; }
    if (begins || f.u < f.down - 2.f) {
        const int behind = dbg_.locked[0] != dbg_.locked[1] ? (dbg_.locked[0] ? 1 : 0) : glm::dot(was[0] - was[1], ahead) < 0.f ? 0 : 1;
        const int goes = fh::stands(0, f.u, f.down) < fh::stands(1, f.u, f.down) ? 0 : 1;    // (even or odd: which of them is a place behind)
        me.even = goes == 0 ? behind : behind ^ 1;
    }
    me.t = in.teleported || !started_ ? 1.f : std::clamp(me.t + (given ? dt : -dt) / .22f, 0.f, 1.f);
    fh::Foot foot[2];
    glm::vec3 want[2];
    float w[2];
    for (int s = 0; s < 2; ++s) {
        const int odd = s == me.even ? 0 : 1;
        const float out = (s ? 1.f : -1.f) * .095f;
        const int k = fh::stands(odd, f.u, f.down);
        const bool own = f.u - float(k) > f.down && (k < 0 || k >= f.n);
        const auto f1 = to_world(ahead, in.facing_yaw);
        if (!own) me.left[s] = false;
        else if (!me.left[s]) {      // (it leaves the ground: from where the walk has it)
            me.left[s] = true;
            const glm::vec3 a = in.position + to_world(was[s], in.facing_yaw);
            me.from[s] = a + f1 * leg[s].ball - glm::vec3(0.f, leg[s].ankle, 0.f);
        }
        foot[s] = fh::foot(f, odd, f.u, out, leg[s], me.left[s] ? &me.from[s] : nullptr);
        w[s] = foot[s].w * fh::smooth(me.t);
        want[s] = to_model(fh::ankle(f, foot[s], leg[s]) - in.position, in.facing_yaw);
    }
    const float W = std::max(w[0], w[1]);
    if (W <= 1e-4f) return;
    // THE HIPS: as high as the legs allow, a little over the leg that stands.
    {
        const float hip_y = fh::hips(f, f.u, leg[0]) - in.position.y - (leg[0].hip - stand_hips_);
        const float over = (foot[1].swing >= 0.f ? -1.f : 0.f) + (foot[0].swing >= 0.f ? 1.f : 0.f);
        spring_to(me.shift, me.shift_v, .018f * over, .10f, dt);
        pose_[size_t(hips)].t.y += (hip_y - model_[size_t(hips)][3].y) * W;
        pose_[size_t(hips)].t.x += me.shift * W;
    }
    // The trunk into the climb, the eyes on the steps.
    const float climb = f.between(f.u + .8f).y - f.between(f.u - .3f).y;
    spring_to(me.climb, me.climb_v, climb, .12f, dt);
    const float lean = std::clamp(me.climb * .55f, -.02f, .24f), look = std::clamp(.10f + std::abs(me.climb) * .45f, 0.f, .28f);
    if (rig[Role::Spine] >= 0) rotate_in_model(rig[Role::Spine], about_x(-lean * W));
    if (rig[Role::Neck] >= 0) rotate_in_model(rig[Role::Neck], about_x((lean * .7f - look) * .5f * W));
    if (rig[Role::Head] >= 0) rotate_in_model(rig[Role::Head], about_x((lean * .7f - look) * .5f * W));
    rt.local_to_model(*ctx_, pose_, model_, hips);
    // THE ARMS with the legs: the walk's own swing is that of a flat stride, half as fast as feet that take a tread each.
    if (f.arms > 0.f) {
        const glm::vec3 a0 = f.place(int(std::floor(f.u))), a1 = f.place(int(std::floor(f.u)) + 1), way(f.way.x, 0.f, f.way.y), across = glm::cross(ahead, glm::vec3(0.f, 1.f, 0.f));
        const float gap = std::max(glm::length(glm::vec2(a1.x - a0.x, a1.z - a0.z)), .15f);
        const float left = std::clamp(glm::dot(foot[0].ball - foot[1].ball, way) / (1.15f * gap), -1.f, 1.f);      // (1: the left foot is a step ahead)
        spring_to(me.arm, me.arm_v, left, .022f, dt);
        static constexpr Role kArm[2] = { Role::LeftArm, Role::RightArm }, kFore[2] = { Role::LeftForeArm, Role::RightForeArm };
        for (int s = 0; s < 2; ++s) {
            const int up = rig[kArm[s]], lo = rig[kFore[s]];
            if (up < 0 || lo < 0) continue;
            const glm::vec3 d = glm::vec3(model_[size_t(lo)][3]) - glm::vec3(model_[size_t(up)][3]);
            const float now = std::atan2(glm::dot(d, ahead), std::max(-d.y, .05f));
            rotate_in_model(up, glm::angleAxis(((s ? me.arm : -me.arm) * f.arms + .05f - now) * fh::smooth(me.t), across));
            rt.local_to_model(*ctx_, pose_, model_, up);
        }
    }
    for (int s = 0; s < 2; ++s) {
        // the leg as the walk has it, under the hips as they are now ...
        const int up = rig[kUp[s]], lo = rig[kKnee[s]], ft = rig[kFoot[s]], toe = rig[kToe[s]];
        fit_limb(up, lo, ft, was[s], nullptr, false, .02f);
        if (w[s] <= 1e-4f) continue;
        const int joint[4] = { up, lo, ft, toe };
        glm::quat walk[4];
        for (int j = 0; j < 4; ++j) walk[j] = pose_[size_t(joint[j])].r;
        const glm::vec3 pole = glm::mix(ahead, glm::vec3(s ? 1.f : -1.f, 0.f, 0.f), .10f) + glm::vec3(0.f, .25f, 0.f);
        // ... and on its place; between the two joint by joint (the knees do not point the same way)
        fit_limb(up, lo, ft, want[s], &pole, false, .02f);
        // the sole: level along the way, turned out a little, the heel up about the ball; the toes stay flat under it
        const float c = std::cos(foot[s].heel), sn = std::sin(foot[s].heel);
        const glm::vec3 to = glm::angleAxis(s ? -.09f : .09f, glm::vec3(0.f, 1.f, 0.f)) * ahead, Y(0.f, 1.f, 0.f);
        const glm::vec3 f1 = to * c - Y * sn, u1 = Y * c + to * sn;
        const glm::mat3 F0(ahead_rest[s], Y, glm::cross(ahead_rest[s], Y)), F1(f1, u1, glm::cross(f1, u1));
        const glm::quat flat = glm::quat_cast(F1 * glm::transpose(F0)) * rest_model_q_[size_t(ft)];
        pose_[size_t(ft)].r = glm::normalize(glm::inverse(model_rotation(lo)) * flat);
        const glm::quat toe_rest = glm::inverse(rest_model_q_[size_t(ft)]) * rest_model_q_[size_t(toe)];
        pose_[size_t(toe)].r = toe_rest;
        const float bend = std::clamp(foot[s].heel, 0.f, .7f) * (foot[s].swing < 0.f ? 1.f : std::max(1.f - fh::smooth(foot[s].swing * 2.5f), fh::smooth((foot[s].swing - .55f) / .45f)));      // (and up again before they touch)
        rotate_in_model(toe, glm::angleAxis(bend, glm::cross(ahead, Y)));
        for (int j = 0; j < 4; ++j) pose_[size_t(joint[j])].r = glm::normalize(glm::slerp(walk[j], pose_[size_t(joint[j])].r, w[s]));
        rt.local_to_model(*ctx_, pose_, model_, up);
        dbg_.foot_target[s] = want[s];
        dbg_.locked[s] = foot[s].swing < 0.f && w[s] > .5f;
    }
}

}  // namespace vibe::anim
