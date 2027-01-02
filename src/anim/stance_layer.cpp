// Standing, and getting from one posture to the next: stance_layer.h says how; the postures themselves are anim/stance.h's.
#include "anim/stance_layer.h"

#include "anim/character_animator.h"
#include "anim/live_hands.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::anim {
namespace stance {
namespace {
using glm::quat; using glm::vec3;
// at rest at both ends, and its speed's change too: how a limb is moved
float glide(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * x * (10.0f + x * (6.0f * x - 15.0f)); }
float part(float t, float at, float takes) { return takes > 1e-4f ? std::clamp((t - at) / takes, 0.0f, 1.0f) : t >= at ? 1.0f : 0.0f; }
vec3 flat(vec3 v) { return vec3(v.x, 0.0f, v.z); }
float wrap(float a) { return std::remainder(a, 6.2831853f); }
constexpr Role kArm[2][4] = { { Role::LeftShoulder, Role::LeftArm, Role::LeftForeArm, Role::LeftHand }, { Role::RightShoulder, Role::RightArm, Role::RightForeArm, Role::RightHand } };
// Does the arm get there round the side of the body, not straight up or down its front?
bool behind(Arm a) { return a == Arm::Behind || a == Arm::BackPocket || a == Arm::HipBack; }
}  // namespace

glm::vec3 sway_of(uint32_t who, float time) {
    const auto wave = [&](uint32_t k, float rate) { const float p = 6.2831853f * hand_hash(who, k), r = rate * (0.8f + 0.4f * hand_hash(who, k + 1u)); return 0.62f * std::sin(time * r + p) + 0.38f * std::sin(time * r * 2.37f + 1.7f * p); };
    return vec3(0.0042f * wave(901u, 0.55f), 0.0f, 0.0055f * wave(903u, 0.47f));
}

void Change::plan(const Body& b, uint32_t who) {
    const float size = std::max(0.5f, to.hips.y / 0.95f);
    // who carries now: where the hips are between the feet
    const vec3 d = flat(from.ankle[1] - from.ankle[0]); const float dd = glm::dot(d, d);
    const float r = dd > 1e-4f ? std::clamp(glm::dot(flat(from.hips - from.ankle[0]), d) / dd, 0.0f, 1.0f) : 0.5f;
    from.load[0] = 1.0f - r; from.load[1] = r;
    int first = std::abs(r - 0.5f) > 0.12f ? (r > 0.5f ? 0 : 1) : std::abs(to.load[0] - to.load[1]) > 0.1f ? (to.load[0] < to.load[1] ? 0 : 1) : int(who & 1u);
    const int still = 1 - first;
    // (the foot that stands first stays where it is: the whole posture a little aside instead - within reason, or he would wander off his place)
    vec3 by = flat(from.ankle[still] - to.ankle[still]); const float far = glm::length(by); if (far > 0.06f) by *= 0.06f / far;
    for (vec3& a : to.ankle) a += by;
    to.hips += by; to.mass += by; if (const int h = (*b.rig)[Role::Hips]; h >= 0) to.local[size_t(h)].t += by;
    for (int k = 0; k < 2; ++k) {
        const float way = glm::length(flat(to.ankle[k] - from.ankle[k])), round = std::abs(wrap(to.yaw[k] - from.yaw[k]));
        foot[k] = Step{}; foot[k].on = way > 0.008f || round > 0.05f || std::abs(to.pitch[k] - from.pitch[k]) > 0.05f;
        foot[k].takes = std::clamp(0.34f + 0.9f * way + 0.25f * round, 0.34f, 0.62f); foot[k].lift = std::clamp(0.006f + 0.24f * way + 0.02f * round, 0.0f, 0.045f) * size;
    }
    float t = 0.0f; over = from.hips; over_at = over_till = 0.0f;
    if (foot[first].on) {
        if (from.load[first] > 0.28f) {
            const float in = (still ? -1.0f : 1.0f) * 0.045f * size;      // (the hips a little inside the foot that carries)
            over.x = glm::mix(from.hips.x, from.ankle[still].x + in, 0.85f); t = 0.34f;
        }
        over_at = t; foot[first].at = std::max(0.0f, t - 0.06f); t = foot[first].at + foot[first].takes; over_till = t - 0.08f;
    }
    const float go = 0.42f + 1.6f * glm::length(flat(to.hips - over));
    if (foot[still].on) {
        // (the second foot: when the weight has left it - or, when it is the one that will carry, turned where it stands as the weight comes)
        if (to.load[still] < 0.62f) { foot[still].at = over_till + 0.55f * go; t = foot[still].at + foot[still].takes; }
        else { foot[still].at = over_till; foot[still].takes = go; foot[still].lift = std::min(foot[still].lift, 0.004f); }
    }
    legs_take = std::max(t, over_till + go);
    // ---- the arms ----
    const SkeletonDef& sk = *b.skel; const Rig& rig = *b.rig; vec3 w[2][2];
    for (int e = 0; e < 2; ++e) for (int k = 0; k < 2; ++k) {
        const std::vector<Transform>& L = e ? to.local : from.local; quat q(1.0f, 0.0f, 0.0f, 0.0f); vec3 p(0.0f);
        for (int i = 0; i < 4; ++i) { const int j = rig[kArm[k][i]]; if (j < 0) break; if (i) p += q * sk.rest_local(j); q = q * L[size_t(j)].r; }
        w[e][k] = p;
    }
    takes = legs_take;
    const auto upper = [](Arm a) { return a == Arm::Over || a == Arm::LowHold || a == Arm::HoldElbow || a == Arm::HoldArm; };      // (lies on the other arm: last to come, first to go)
    for (int k = 0; k < 2; ++k) {
        const float way = glm::length(w[1][k] - w[0][k]);
        arm_takes[k] = std::clamp(0.62f + 1.05f * way, 0.62f, 1.55f);
        arm_at[k] = 0.06f + 0.22f * hand_hash(who * 2u + uint32_t(k), 941u) + (upper(to.arm[k]) ? 0.26f : 0.0f) + (upper(from.arm[1 - k]) && !upper(from.arm[k]) ? 0.20f : 0.0f);
        wide[k] = (behind(to.arm[k]) != behind(from.arm[k]) ? 0.42f : way > 0.25f ? 0.16f : 0.0f) * std::min(1.0f, way / 0.35f);
        takes = std::max(takes, arm_at[k] + arm_takes[k]);
    }
}

float Change::arm(int side, float t) const { return glide(part(t, arm_at[side], arm_takes[side])); }
float Change::feet_up(int k, float t) const { if (!foot[k].on) return 0.0f; const float s = std::sin(3.14159265f * glide(part(t, foot[k].at, foot[k].takes))); return foot[k].lift * s * s; }

void Change::at(const Body& b, float t, vec3 sway, std::vector<Transform>& out) const {
    const SkeletonDef& sk = *b.skel; const Rig& rig = *b.rig; const size_t n = to.local.size();
    out.resize(n);
    const float all = std::max(legs_take, 0.01f);
    const bool moves = t < takes;
    if (!moves) for (size_t j = 0; j < n; ++j) out[j] = to.local[j];
    else {
        const float trunk = glide(t / all), head = glide(part(t, 0.22f * all, 0.95f * all));
        for (size_t j = 0; j < n; ++j) {
            const float u = j == size_t(std::max(rig[Role::Head], 0)) || j == size_t(std::max(rig[Role::Neck], 0)) ? head : trunk;
            out[j].t = glm::mix(from.local[j].t, to.local[j].t, u); out[j].r = glm::normalize(glm::slerp(from.local[j].r, to.local[j].r, u));
        }
        for (int k = 0; k < 2; ++k) {
            const float u = arm(k, t);
            for (const Role r : kArm[k]) if (const int j = rig[r]; j >= 0) out[size_t(j)].r = glm::normalize(glm::slerp(from.local[size_t(j)].r, to.local[size_t(j)].r, u));
            if (wide[k] > 0.0f) if (const int j = rig[kArm[k][1]]; j >= 0) { const float s = std::sin(3.14159265f * u); out[size_t(j)].r = glm::normalize(glm::angleAxis((k ? 1.0f : -1.0f) * wide[k] * s, vec3(0.0f, 0.0f, 1.0f)) * out[size_t(j)].r); }
        }
    }
    // ---- the legs ----
    vec3 ankle[2], hips; float yaw[2], pitch[2]; quat hips_r;
    if (!moves) { for (int k = 0; k < 2; ++k) { ankle[k] = to.ankle[k]; yaw[k] = to.yaw[k]; pitch[k] = to.pitch[k]; } hips = to.hips + sway; hips_r = to_r; }
    else {
        for (int k = 0; k < 2; ++k) {
            const float u = foot[k].on ? glide(part(t, foot[k].at, foot[k].takes)) : glide(t / all), up = feet_up(k, t);      // (one that does not step: the millimetres it is off go with the body)
            ankle[k] = glm::mix(from.ankle[k], to.ankle[k], u) + vec3(0.0f, up, 0.0f);
            yaw[k] = from.yaw[k] + wrap(to.yaw[k] - from.yaw[k]) * u;
            pitch[k] = glm::mix(from.pitch[k], to.pitch[k], u) + 2.5f * up * std::max(0.0f, 1.0f - 1.6f * u);      // (the heel leaves first)
        }
        if (!foot[0].on && !foot[1].on) for (int k = 0; k < 2; ++k) { ankle[k] = glm::mix(from.ankle[k], to.ankle[k], glide(t / all)); yaw[k] = to.yaw[k]; pitch[k] = to.pitch[k]; }
        const float a = over_at > 0.0f ? glide(t / over_at) : 1.0f, z = glide(part(t, over_till, all - over_till)), e = glide(t / all);
        hips = glm::mix(glm::mix(from.hips, over, a), to.hips, z); hips.y = glm::mix(from.hips.y, to.hips.y, e);
        hips += sway * e; hips_r = glm::normalize(glm::slerp(from_r, to_r, e));
    }
    // (never higher than both legs reach: a leg that runs out of length takes the hips down with it)
    const std::span<const vec3> g = b.rest.size() >= n ? b.rest : std::span<const vec3>(sk.rest_pos);
    static constexpr Role kLeg[2][3] = { { Role::LeftUpLeg, Role::LeftLeg, Role::LeftFoot }, { Role::RightUpLeg, Role::RightLeg, Role::RightFoot } };
    for (int k = 0; k < 2; ++k) {
        const int A = rig[kLeg[k][0]], B = rig[kLeg[k][1]], C = rig[kLeg[k][2]], H = rig[Role::Hips]; if (A < 0 || B < 0 || C < 0 || H < 0) continue;
        const float len = 0.9988f * (glm::length(g[size_t(B)] - g[size_t(A)]) + glm::length(g[size_t(C)] - g[size_t(B)])); const vec3 j = hips_r * (g[size_t(A)] - g[size_t(H)]), w = hips + j - ankle[k];
        const float most = ankle[k].y + std::sqrt(std::max(0.01f, len * len - w.x * w.x - w.z * w.z)) - j.y, over_by = hips.y - most;
        constexpr float s = 0.006f; hips.y -= over_by > s ? over_by : over_by > -s ? (over_by + s) * (over_by + s) / (4.0f * s) : 0.0f;
    }
    stance::legs(b, out, hips, hips_r, ankle, yaw, pitch);
}
}  // namespace stance

// A posture instead of a clip. Everything after the pose - the fingers, the breath, the look, the face - is an action's (character_animator.cpp action()).
bool CharacterAnimator::stand(const CharacterAnimationInput& in) {
    using namespace stance;
    const IAnimationRuntime& rt = *set_.runtime; const SkeletonDef& sk = rt.skeleton(); const Rig& rig = rt.rig();
    const float dt = std::clamp(in.dt, 0.0f, 0.1f);
    if (!standing_) standing_ = std::make_shared<Layer>();
    Layer& L = *standing_;
    const Body own{ &sk, &rig, in.body_rest, in.stance.flesh, in.stance.hull, in.stance.skull };
    const bool fresh = !started_ || in.teleported;
    if (fresh) { L.on = false; L.had = false; }
    bool moved = false, onward = false;
    const bool same = L.on && L.row == in.stance.row && L.left == in.stance.left && L.who == in.stance.who && L.rest == in.body_rest.data();
    // (the same posture on another body: his own belly and the clothes over it are worked out a moment after he appears. The hands were inside them.)
    const bool refit = same && (L.flesh != in.stance.flesh || L.hull != in.stance.hull);
    if (!same || refit) {
        Posed to; solve(own, *in.stance.row, in.stance.left, own_of(in.stance.who), nullptr, to);
        if (!to.ok) return false;
        Change& c = L.c; std::vector<Transform> shown;
        const bool from_shown = !fresh && !refit && inert_.shown_from(Transform{}, shown); onward = from_shown;
        if (from_shown) {
            // from where his feet are DRAWN: the ankles at his own height over the ground as the pose has them over its own (engine/build_fit.h foot_target)
            Posed f; f.local = std::move(shown); glm::quat r0; glm::vec3 h; feet_of(own, f.local, f.ankle, f.yaw, f.pitch, f.hips, c.from_r);
            glm::vec3 a[2]; float y[2], p[2]; feet_of(Body{ &sk, &rig, {}, nullptr, nullptr, nullptr }, f.local, a, y, p, h, r0);
            const std::span<const glm::vec3> g = in.body_rest.size() >= f.local.size() ? in.body_rest : std::span<const glm::vec3>(sk.rest_pos);
            for (int k = 0; k < 2; ++k) if (const int j = rig[k ? Role::RightFoot : Role::LeftFoot]; j >= 0) f.ankle[k].y = glm::mix(g[size_t(j)].y + a[k].y - sk.rest_pos[size_t(j)].y, f.ankle[k].y, L.legs);
            for (int k = 0; k < 2; ++k) { f.arm[k] = L.on ? c.to.arm[k] : Arm::Hang; L.old[k] = L.now[k]; L.from[k] = L.shown[k]; }
            c.from = std::move(f); c.to = std::move(to);
            c.to_r = glm::normalize(c.to.local[0].r * c.to.local[size_t(rig[Role::Hips])].r);
            c.plan(own, in.stance.who); L.t = 0.0f;
        } else {
            c.from = to; c.to = std::move(to); c.from_r = c.to_r = glm::normalize(c.to.local[0].r * c.to.local[size_t(rig[Role::Hips])].r);
            c.takes = c.legs_take = 0.0f; L.t = 1e3f; L.legs = L.arms = L.style = 1.0f; L.old[0] = L.old[1] = Layer::Grip{};
            for (int k = 0; k < 2; ++k) { c.arm_at[k] = 0.0f; c.arm_takes[k] = 0.0f; c.foot[k] = Step{}; }
        }
        // what each hand keeps to: its place on the pelvis, the chest or the head of the posture itself
        rt.local_to_model(*ctx_, L.c.to.local, model_);
        for (int k = 0; k < 2; ++k) {
            L.now[k] = Layer::Grip{}; L.now[k].to = anchor_of(L.c.to.arm[k]);
            const int A = L.now[k].to == Anchor::Pelvis ? rig[Role::Hips] : L.now[k].to == Anchor::Head ? rig[Role::Head] : rig[Role::Spine2], H = rig[kArm[k][3]];
            if (L.now[k].to != Anchor::None && A >= 0 && H >= 0) L.now[k].at = glm::inverse(model_[size_t(A)]) * model_[size_t(H)]; else L.now[k].to = Anchor::None;
        }
        L.row = in.stance.row; L.left = in.stance.left; L.who = in.stance.who; L.rest = in.body_rest.data(); L.flesh = in.stance.flesh; L.hull = in.stance.hull; moved = !L.on || refit || last_mode_ != 2; L.had = L.on; L.on = true;
    } else L.t += dt;

    const bool near = in.lod <= 1;
    const glm::vec3 sway = near ? sway_of(in.stance.who, time_) * tuning.idle_sway : glm::vec3(0.0f);
    if (!near && L.t >= L.c.takes) { src_.assign(L.c.to.local.begin(), L.c.to.local.end()); }
    else L.c.at(own, L.t, sway, src_);

    // WHO SPEAKS keeps the clip's arms and the way it turns the trunk, on these legs
    const bool speaks = (in.stance.says || L.c.to.arm[0] == Arm::Clip || L.c.to.arm[1] == Arm::Clip) && in.action_clip >= 0 && in.action_clip < rt.num_clips();
    if (speaks) {
        rt.sample(*ctx_, 0, in.action_clip, std::clamp(in.action_time, 0.0f, std::max(0.0f, rt.clip(in.action_clip).duration - 1e-3f)), next_);
        if (in.action_mirror) mirror_pose(rig, next_, scratch_);
        const int hips = rig[Role::Hips], sp[3] = { rig[Role::Spine], rig[Role::Spine1], rig[Role::Spine2] };
        const float u = glide(std::min(1.0f, L.t / 0.8f));
        if (hips >= 0 && sp[0] >= 0 && sp[1] >= 0 && sp[2] >= 0) {      // (the chest turned as the clip's is, whatever the hips under it do)
            const glm::quat chest = next_[0].r * next_[size_t(hips)].r * next_[size_t(sp[0])].r * next_[size_t(sp[1])].r * next_[size_t(sp[2])].r, q = glm::normalize(glm::inverse(src_[0].r * src_[size_t(hips)].r) * chest);
            const glm::quat third = glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), q.w < 0.0f ? -q : q, 1.0f / 3.0f);
            for (const int j : sp) src_[size_t(j)].r = glm::normalize(glm::slerp(src_[size_t(j)].r, third, u));
            for (const Role r : { Role::Neck, Role::Head }) if (const int j = rig[r]; j >= 0) src_[size_t(j)].r = glm::normalize(glm::slerp(src_[size_t(j)].r, next_[size_t(j)].r, u));
        }
        for (int k = 0; k < 2; ++k) if (L.c.to.arm[k] == Arm::Clip) for (const Role r : kArm[k]) if (const int j = rig[r]; j >= 0) src_[size_t(j)].r = glm::normalize(glm::slerp(src_[size_t(j)].r, next_[size_t(j)].r, u));
        const float went = in.action_time - L.clip_t;
        if (L.clip != in.action_clip || went < -0.08f || went > std::max(0.25f, 3.0f * dt)) moved = true;
        L.clip = in.action_clip; L.clip_t = in.action_time;
    } else { if (L.clip != kNoClip) moved = true; L.clip = kNoClip; }
    if (moved && started_ && !in.teleported) { inert_.transition_still(src_); calm_blend_ = 1.5f; source_cut_ = true; }
    else if (onward) inert_.transition_still(src_);      // (the way to this posture begins at what is shown: what was left of the change before it is in that already. Added again, a head jumped 7 cm; 2027-01-02)
    inert_.apply(src_, dt, calm_blend_ > 0.0f ? std::max(tuning.inertial_halflife, 0.3f) : tuning.inertial_halflife, pose_);
    calm_blend_ = std::max(0.0f, calm_blend_ - dt);
    action_clip_ = kNoClip; last_mode_ = 2; was_calm_ = true; rises_ = false; action_hopped_ = false; fade_left_ = 0.0f; warp_had_ = false; warp_carry_ = glm::vec3(0.0f);
    started_ = true;

    const auto toward = [&](float& x, float to, float half) { x += (to - x) * (1.0f - std::exp(-dt * 0.6931f / half)); if (std::abs(to - x) < 0.003f) x = to; };
    L.legs = 1.0f; toward(L.style, 1.0f, 0.25f);
    const float busy = L.t < L.c.takes ? std::min(1.0f, std::min(L.t, L.c.takes - L.t) / 0.25f) : 0.0f;      // (an arm on its way: the limb guard looks after it)
    toward(L.arms, 1.0f, 0.15f); L.guard = std::max(1.0f - L.arms, busy);

    rt.local_to_model(*ctx_, pose_, model_);
    if (in.held == HeldItem::None && in.lod < 3) for (int side = 0; side < 2; ++side) free_hand_at(in, side, dt);
    balance_ = {};
    life_layers(in, 2);
    if (in.life_on_clip || hlook_w_ > 1e-3f) face_layer(in);
    rt.local_to_model(*ctx_, pose_, model_);
    if (near) keep_hands(in, dt);
    dbg_.mode = "stand"; dbg_.clip = in.action_clip; dbg_.clip_time = L.t;
    return true;
}

// THE HANDS STAY ON WHAT THEY LIE ON: the breath, the look and a shrug moved the chest or the head under them.
void CharacterAnimator::keep_hands(const CharacterAnimationInput& in, float dt) {
    using namespace stance;
    (void)in; (void)dt;
    Layer& L = *standing_; const Rig& rig = set_.runtime->rig(); bool any = false;
    for (int k = 0; k < 2; ++k) {
        L.now[k].w = glm::smoothstep(0.80f, 1.0f, L.c.arm(k, L.t)) * (1.0f - std::clamp(hold_w_[k], 0.0f, 1.0f)); if (gest_w_ > 0.02f && gestures_with(k)) L.now[k].w *= 1.0f - std::min(1.0f, 3.0f * gest_w_);
        const float was = L.old[k].w * (1.0f - glm::smoothstep(0.0f, 0.22f, L.t));
        for (int o = 0; o < 2; ++o) {
            const Layer::Grip& G = o ? L.now[k] : L.old[k]; float w = o ? G.w : was; if (G.to == Anchor::None || w < 0.01f) continue;
            const int A = G.to == Anchor::Pelvis ? rig[Role::Hips] : G.to == Anchor::Head ? rig[Role::Head] : rig[Role::Spine2], a = rig[kArm[k][1]], f = rig[kArm[k][2]], h = rig[kArm[k][3]];
            if (A < 0 || a < 0 || f < 0 || h < 0) continue;
            const glm::mat4 M = model_[size_t(A)] * G.at; const glm::vec3 now(model_[size_t(h)][3]); glm::vec3 want(M[3]);
            // (a hand that lies on the other arm goes along it: a cuff drawn straight, an elbow rubbed)
            if (o && L.row->stir != Stir::None && (holds_arm(L.c.to.arm[k]) || L.c.to.arm[k] == Arm::Over)) {
                const int e = rig[kArm[1 - k][2]], q = rig[kArm[1 - k][3]];
                if (e >= 0 && q >= 0) { const glm::vec3 d(model_[size_t(q)][3] - model_[size_t(e)][3]); if (glm::length(d) > 0.05f) want += glm::normalize(d) * stirred(L.row->stir, L.t - L.c.arm_at[k] - L.c.arm_takes[k]).along; }
            }
            const float off = glm::length(want - now);
            w *= 1.0f - glm::smoothstep(0.10f, 0.22f, off);      // (too far to be that: a head turned right round, an arm pulled away)
            if (w < 0.01f || off < 0.0008f) continue;
            const glm::quat turned = glm::normalize(glm::slerp(glm::quat_cast(glm::mat3(model_[size_t(h)])), glm::quat_cast(glm::mat3(M)), w));
            fit_limb(a, f, h, glm::mix(now, want, w), nullptr);
            pose_[size_t(h)].r = glm::normalize(glm::inverse(model_rotation(f)) * turned);
            set_.runtime->local_to_model(*ctx_, pose_, model_); any = true;
        }
    }
    (void)any;
}

// Somebody who stood so does something else now.
void CharacterAnimator::stand_over(float dt) {
    stance::Layer& L = *standing_; L.on = false; L.had = false; L.guard = 1.0f;
    for (float* x : { &L.legs, &L.arms, &L.style }) { *x *= std::exp(-dt / 0.14f); if (*x < 0.004f) *x = 0.0f; }
    if (L.legs <= 0.0f && L.arms <= 0.0f && L.style <= 0.0f) { L.now[0] = L.now[1] = stance::Layer::Grip{}; }
}

float CharacterAnimator::own_legs() const { return standing_ ? standing_->legs : 0.0f; }
float CharacterAnimator::own_arms() const { return standing_ ? standing_->arms : 0.0f; }
float CharacterAnimator::guard_share() const { return standing_ ? std::max(standing_->guard, 1.0f - standing_->arms) : 1.0f; }
bool  CharacterAnimator::standing_so() const { return standing_ && standing_->on; }
const stance::Layer* CharacterAnimator::stance_layer() const { return standing_.get(); }

// The fingers of a hand that stands so (free_hand_at): `p` comes in as an idle hand's and goes out as this posture's, as far as the arm is there.
float CharacterAnimator::stance_fingers(int side, HandPose& p) {
    if (!standing_ || !standing_->on) return 0.0f;
    stance::Layer& L = *standing_; const float u = glm::smoothstep(0.30f, 0.95f, L.c.arm(side, L.t));
    const bool clip = L.c.to.arm[side] == stance::Arm::Clip;      // (who speaks: the hands go with the words, as ever)
    HandPose to = clip ? p : stance::fingers(L.c.to.arm[side], L.who, side, time_);
    if (!clip && L.row->stir != stance::Stir::None && (side == 0) == L.left) {      // (the hand of the side that carries is the upper one, or the one that holds)
        const stance::Stirred s = stance::stirred(L.row->stir, L.t - L.c.arm_at[side] - L.c.arm_takes[side]);
        for (auto& f : to.curl) { f[0] += s.curl; f[1] += s.curl; } to.thumb[0] += s.thumb; to.thumb[1] += 0.5f * s.thumb;
    }
    p = mix(L.had ? L.from[side] : p, to, u); L.shown[side] = p;
    return clip ? 0.0f : L.had ? 1.0f : u;
}
}  // namespace vibe::anim
