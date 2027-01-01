// ONTO ONE KNEE AND UP AGAIN (anim/kneel.h: the places and the times). Runs after the feet are on the ground (feet()) and before the arms take
// the gun: the hips go over the knee, each foot from where it stands to its place, one after the other, and there it stays in the world until
// he gets up or turns. So nothing slides, whatever he was doing before: a run that ends in it, a stand, a walk.
#include "anim/character_animator.h"
#include "anim/kneel.h"

#include <algorithm>
#include <cmath>

namespace vibe::anim {

namespace {
glm::vec3 out_of(glm::vec3 m, float yaw) { const float s = std::sin(yaw), c = std::cos(yaw); return { c * m.x - s * m.z, m.y, s * m.x + c * m.z }; }
glm::vec3 into(glm::vec3 w, float yaw) { const float s = std::sin(yaw), c = std::cos(yaw); return { c * w.x + s * w.z, w.y, -s * w.x + c * w.z }; }
glm::quat about_up(float right) { return glm::angleAxis(-right, glm::vec3(0.0f, 1.0f, 0.0f)); }
float turned(float a) { return std::remainder(a, 6.2831853f); }
}  // namespace

void CharacterAnimator::kneel_layer(const CharacterAnimationInput& in, float speed) {
    namespace kn = kneel;
    Kneel& k = kneel_;
    const bool want = in.kneel && in.grounded && !in.swimming && !in.first_person && in.dying <= 0.0f;
    if (in.teleported || !started_) { k = Kneel{}; if (want) k.u = 1.0f; }
    if (!want && k.u <= 0.0f) { k = Kneel{}; return; }
    const IAnimationRuntime& rt = *set_.runtime;
    const Rig& rig = rt.rig();
    const SkeletonDef& sk = rt.skeleton();
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    const int hips = rig[Role::Hips];
    const int up[2] = { rig[Role::LeftUpLeg], rig[Role::RightUpLeg] }, lo[2] = { rig[Role::LeftLeg], rig[Role::RightLeg] }, ft[2] = { rig[Role::LeftFoot], rig[Role::RightFoot] },
              toe[2] = { rig[Role::LeftToe], rig[Role::RightToe] };
    if (hips < 0 || up[0] < 0 || up[1] < 0 || lo[0] < 0 || lo[1] < 0 || ft[0] < 0 || ft[1] < 0) return;
    const auto at = [&](int j) { return glm::vec3(model_[size_t(j)][3]); };
    const auto world = [&](glm::vec3 m) { return in.position + out_of(m, in.facing_yaw); };
    const auto model = [&](glm::vec3 w) { return into(w - in.position, in.facing_yaw); };
    const float thigh = glm::length(at(lo[1]) - at(up[1])), shank = glm::length(at(ft[1]) - at(lo[1]));
    const float ankle = std::clamp(sk.rest_pos[size_t(ft[0])].y, 0.05f, 0.14f);
    // his places, as he stands now
    const auto place = [&](glm::vec3 (&foot)[2], glm::vec3& knee) {
        const auto on_ground = [&](glm::vec3 m) { return world(glm::vec3(m.x, m.y + ground_at(in, m), m.z)); };
        foot[0] = on_ground(kn::foot_front(ankle)); foot[1] = on_ground(kn::foot_back(shank)); knee = on_ground(kn::knee());
    };
    const glm::vec3 live[2] = { at(ft[0]), at(ft[1]) };
    const glm::quat live_q[2] = { model_rotation(ft[0]), model_rotation(ft[1]) };
    const glm::vec3 live_knee[2] = { at(lo[0]), at(lo[1]) }, live_hip[2] = { at(up[0]), at(up[1]) };
    if (want && !k.down) {
        k.down = true;
        if (k.u <= 0.0f) for (int s = 0; s < 2; ++s) k.from[s] = world(live[s]);
        if (k.u <= 0.0f || k.u >= 1.0f) { place(k.foot, k.knee); k.yaw = in.facing_yaw; }
        if (k.u >= 1.0f) for (int s = 0; s < 2; ++s) k.from[s] = world(live[s]);
    }
    if (!want) k.down = false;
    k.u = std::clamp(k.u + (want ? dt / kn::kDown : -dt / (speed > 0.5f ? kn::kAway : kn::kUp)), 0.0f, 1.0f);
    const kn::Parts p = kn::at(k.u);
    spring_to(k.low, k.low_v, std::clamp(in.kneel_low, 0.0f, 1.0f), 0.085f, dt);
    if (want) {
        // (a foot that is not down yet goes to where he is now: he may still be coming to a stand)
        glm::vec3 foot[2], knee; place(foot, knee);
        if (p.front < 0.97f) { k.foot[0] = foot[0]; k.yaw = in.facing_yaw; }
        if (p.rear < 0.97f) { k.foot[1] = foot[1]; k.knee = knee; }
        // the body has turned, or was pushed: round after it, one foot after the other
        if (k.u >= 1.0f && k.turn < 0.0f && (std::abs(turned(in.facing_yaw - k.yaw)) > kn::kTurnAt || glm::length(glm::vec2(knee.x - k.knee.x, knee.z - k.knee.z)) > kn::kMoveAt + 0.45f * std::abs(turned(in.facing_yaw - k.yaw)))) {
            k.turn = 0.0f; k.old_foot[0] = k.foot[0]; k.old_foot[1] = k.foot[1]; k.old_knee = k.knee; k.old_yaw = k.yaw;
            k.foot[0] = foot[0]; k.foot[1] = foot[1]; k.knee = knee; k.yaw = in.facing_yaw;
        }
    } else {      // (getting up, the feet go to where the legs under him want them)
        for (int s = 0; s < 2; ++s) k.from[s] += (world(live[s]) - k.from[s]) * (1.0f - std::exp(-16.0f * dt));
    }
    glm::vec3 foot[2] = { model(k.foot[0]), model(k.foot[1]) }, knee = model(k.knee);
    float yaw[2] = { turned(k.yaw - in.facing_yaw), turned(k.yaw - in.facing_yaw) };
    if (k.turn >= 0.0f) {
        k.turn += dt / kn::kTurn;
        const float e[2] = { kn::ease(k.turn / 0.52f), kn::ease((k.turn - 0.44f) / 0.56f) };
        const float way = turned(k.yaw - k.old_yaw);
        for (int s = 0; s < 2; ++s) {
            foot[s] = glm::mix(model(k.old_foot[s]), foot[s], e[s]) + glm::vec3(0.0f, (s ? 0.025f : 0.05f) * std::sin(3.14159f * e[s]), 0.0f);
            yaw[s] = turned(k.old_yaw + way * e[s] - in.facing_yaw);
        }
        knee = glm::mix(model(k.old_knee), knee, e[1]) + glm::vec3(0.0f, 0.03f * std::sin(3.14159f * e[1]), 0.0f);
        if (k.turn >= 1.0f) k.turn = -1.0f;
    }
    // ---- the hips over the knee ----
    const glm::vec3 want_hip = knee + about_up(yaw[1]) * kn::hip(thigh, k.low);
    glm::vec3 d = (want_hip - live_hip[1]) * p.hips;
    if (const int par = sk.parents[size_t(hips)]; par >= 0) d = glm::transpose(glm::mat3(model_[size_t(par)])) * d;
    pose_[size_t(hips)].t += d;
    rt.local_to_model(*ctx_, pose_, model_, hips);
    // ---- the legs ----
    const float leave = want ? 0.0f : 1.0f - kn::ease(k.u / 0.22f);      // (the last of it: the legs' own again)
    for (int s = 0; s < 2; ++s) {
        const float w = s ? p.rear : p.front;
        const glm::vec3 from = glm::mix(model(k.from[s]), live[s], leave);
        glm::vec3 t = glm::mix(from, foot[s], w);
        t.y += 0.055f * std::sin(3.14159f * w) * std::min(1.0f, glm::length(glm::vec2(from.x - foot[s].x, from.z - foot[s].z)) / 0.15f);
        const glm::vec3 own = live_knee[s] - 0.5f * (live_hip[s] + live[s]), mid = 0.5f * (at(up[s]) + t);
        const glm::vec3 to = s ? knee - mid : about_up(yaw[0]) * glm::vec3(-0.10f, 0.35f, -1.0f);
        const auto unit = [](glm::vec3 v) { const float l = glm::length(v); return l > 1e-4f ? v / l : glm::vec3(0.0f, 0.0f, -1.0f); };
        const glm::vec3 pole = glm::mix(unit(own), unit(to), w);
        fit_limb(up[s], lo[s], ft[s], t, &pole, false, 0.0f);
        // the front sole flat, the other foot on its toes, the heel over them
        const float out = s ? 0.05f : -0.12f;
        const auto set = [&](int j, const glm::quat& q, float weight) {
            const int par = sk.parents[size_t(j)];
            const glm::quat P = par >= 0 ? model_rotation(par) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            pose_[size_t(j)].r = glm::normalize(glm::slerp(pose_[size_t(j)].r, glm::normalize(glm::inverse(P) * q), weight));
            rt.local_to_model(*ctx_, pose_, model_, j);
        };
        const glm::quat flat = about_up(yaw[s] + out) * (size_t(ft[s]) < rest_model_q_.size() ? rest_model_q_[size_t(ft[s])] : live_q[s]);
        const glm::quat tip = glm::angleAxis(-1.12f, about_up(yaw[s]) * glm::vec3(1.0f, 0.0f, 0.0f));
        set(ft[s], s ? tip * flat : flat, w);
        if (s && toe[s] >= 0 && size_t(toe[s]) < rest_model_q_.size()) set(toe[s], about_up(yaw[s] + out) * rest_model_q_[size_t(toe[s])], w);
    }
}

}  // namespace vibe::anim
