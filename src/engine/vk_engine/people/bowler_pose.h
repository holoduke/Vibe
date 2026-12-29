#pragma once
// THE BALL IN A BOWLER'S HANDS (2026-12-29): read off the clip itself (assets/character/bowl_motion.qanim, tools/anim/acts_bowling.py), so that hand, ball and
// body can never part again. The arm is a pendulum: the fingers lie along the forearm, the palm is what goes ahead in the swing - at the chest that is
// upward, under the ball; at the bottom ahead, behind it; at the top of the backswing downward, over it. Model space: x right, y up, -z ahead.
#include "anim/runtime.h"
#include "engine/party_bowler.h"

#include <array>
#include <vector>

namespace vibe::bowler_pose {
inline constexpr const char* kClip[2] = { "kimodo_bowl_throw", "kimodo_bowl_take" };
struct Take {
    static constexpr float kRate = 60.0f;
    std::vector<glm::vec3> go, wrist[2], fore[2];              // how far he has walked; the wrists and the ways of the forearms of a body that stays where it began
    bool ok() const { return !go.empty(); }
    glm::vec3 at(const std::vector<glm::vec3>& v, float t) const {
        const float x = std::clamp(t * kRate, 0.0f, float(v.size() - 1)); const size_t i = std::min(size_t(x), v.size() - 1), j = std::min(i + 1, v.size() - 1);
        return glm::mix(v[i], v[j], x - float(i));
    }
};
inline Take read(const anim::IAnimationRuntime& rt, int which) {
    Take k;
    const anim::ClipId id = rt.find_clip(kClip[which]); if (id < 0) return k;
    const auto ctx = rt.create_context(1);
    std::vector<anim::Transform> local(size_t(rt.skeleton().size())); std::vector<glm::mat4> model(local.size());
    const auto& rig = rt.rig(); using R = anim::Role;
    const int wrist[2] = { rig[R::LeftHand], rig[R::RightHand] }, elbow[2] = { rig[R::LeftForeArm], rig[R::RightForeArm] };
    if (wrist[0] < 0 || wrist[1] < 0 || elbow[0] < 0 || elbow[1] < 0) return k;
    anim::Transform first; const float len = rt.clip(id).duration;
    for (int i = 0; float(i) / Take::kRate <= len; ++i) {
        rt.sample(*ctx, 0, id, std::min(float(i) / Take::kRate, len - 1e-3f), local);
        if (!i) first = local[0];
        const glm::quat back = glm::inverse(glm::normalize(first.r));
        const glm::vec3 go = back * (local[0].t - first.t);
        local[0] = anim::Transform{}; rt.local_to_model(*ctx, local, model);
        k.go.push_back(glm::vec3(go.x, 0.0f, go.z));
        for (int h = 0; h < 2; ++h) { const glm::vec3 w(model[size_t(wrist[h])][3]), e(model[size_t(elbow[h])][3]); k.wrist[h].push_back(w); k.fore[h].push_back(glm::normalize(w - e)); }
    }
    return k;
}
// (read once, the first time anybody asks: the main thread, as every caller)
inline const Take& take(const anim::IAnimationRuntime& rt, int which) {
    static std::array<Take, 2> k; static const anim::IAnimationRuntime* of = nullptr;
    if (of != &rt) { of = &rt; for (int i = 0; i < 2; ++i) k[size_t(i)] = read(rt, i); }
    return k[size_t(which)];
}

struct Held { glm::vec3 ball{ 0.08f, 1.16f, -0.35f }, grip[2]{}, fingers[2]{ { 0.0f, 0.1f, -1.0f }, { 0.0f, 0.1f, -1.0f } }, palm[2]{ { 1.0f, 0.1f, 0.0f }, { 0.0f, 1.0f, 0.0f } }; uint8_t hands = 0; };
constexpr float kSkin = party::kBallR + 0.004f;
inline Held swung(const Take& k, float t) {
    Held h; if (!k.ok()) return h;
    using party::ease;
    const glm::vec3 a = k.at(k.fore[1], t), n = glm::normalize(glm::vec3(0.0f, -a.z, a.y));
    h.fingers[1] = a; h.palm[1] = n;
    h.grip[1] = k.at(k.wrist[1], t) + a * 0.075f + n * 0.028f;
    h.ball = h.grip[1] + n * kSkin;
    h.grip[0] = h.ball + kSkin * glm::normalize(glm::vec3(-1.0f, -0.35f, 0.0f)); h.palm[0] = glm::normalize(glm::vec3(1.0f, 0.35f, 0.0f));
    h.hands = uint8_t((t < 0.95f ? 1 : 0) | (t < party::kThrowRelease ? 2 : 0));
    return h;
}
// off the return: `rest` where the ball lies (model space)
inline Held taken(const Take& k, float t, glm::vec3 rest) {
    Held h; if (!k.ok()) return h;
    using party::ease;
    const Held up = swung(k, t); const float w = ease(party::kTakeLift + 0.2f, party::kTakeLift + 1.2f, t);
    const glm::vec3 between = 0.5f * (k.at(k.wrist[0], t) + k.at(k.wrist[1], t)) + glm::vec3(0.0f, -0.02f, -0.085f);
    h.ball = glm::mix(rest, glm::mix(between, up.ball, w), ease(party::kTakeLift, party::kTakeLift + 0.35f, t));
    h.palm[1] = glm::normalize(glm::mix(glm::vec3(-1.0f, 0.15f, 0.0f), up.palm[1], w)); h.palm[0] = glm::normalize(glm::mix(glm::vec3(1.0f, 0.15f, 0.0f), up.palm[0], w));
    h.fingers[1] = glm::normalize(glm::mix(glm::vec3(0.0f, -0.55f, -0.85f), up.fingers[1], w)); h.fingers[0] = glm::normalize(glm::mix(glm::vec3(0.0f, -0.55f, -0.85f), up.fingers[0], w));
    for (int i = 0; i < 2; ++i) h.grip[i] = h.ball - h.palm[i] * kSkin;
    h.hands = t > 0.5f ? 3 : 0;
    return h;
}
}  // namespace vibe::bowler_pose
