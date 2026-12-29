#pragma once
// THE BALL IN A BOWLER'S HANDS (2026-12-29): read off the clip itself (assets/character/bowl_motion.qanim, tools/anim/acts_bowling.py), so that hand, ball and
// body can never part again. The arm is a pendulum: the fingers lie along the forearm, the palm is what goes ahead in the swing - at the chest that is
// upward, under the ball; at the bottom ahead, behind it; at the top of the backswing downward, over it. Model space: x right, y up, -z ahead.
#include "anim/live_hands.h"
#include "anim/runtime.h"
#include "engine/vk_engine/people/bowler_grip.h"
#include "engine/party_bowler.h"

#include <array>
#include <vector>

namespace vibe::bowler_pose {
inline constexpr const char* kClip[2] = { "kimodo_bowl_throw", "kimodo_bowl_take" };
struct Take {
    static constexpr float kRate = 60.0f;
    std::vector<glm::vec3> go, wrist[2], fore[2], pole[2];              // how far he has walked; the wrists and the ways of the forearms of a body that stays where it began
    bool ok() const { return !go.empty(); }
    glm::vec3 at(const std::vector<glm::vec3>& v, float t) const {
        const float x = std::clamp(t * kRate, 0.0f, float(v.size() - 1)); const size_t i = std::min(size_t(x), v.size() - 1), j = std::min(i + 1, v.size() - 1);
        return glm::mix(v[i], v[j], x - float(i));
    }
};
// HOW HE STANDS WITH IT, which the clip has not: there the elbows stand out and the hands cross under the ball, each other's fingers in the way. The ball
// before the shoulder that swings it, that elbow at his side and the palm up, the other hand on its side. From the shoulders to the wrists, and which way
// the elbows are; it goes over into the clip's own swing as the ball is pushed away.
constexpr glm::vec3 kStandWrist[2]{ { 0.185f, -0.330f, -0.300f }, { -0.035f, -0.370f, -0.265f } }, kStandElbow[2]{ { -0.45f, -0.75f, 0.50f }, { 0.30f, -0.75f, 0.60f } };
inline Take read(const anim::IAnimationRuntime& rt, int which) {
    Take k;
    const anim::ClipId id = rt.find_clip(kClip[which]); if (id < 0) return k;
    const auto ctx = rt.create_context(1);
    std::vector<anim::Transform> local(size_t(rt.skeleton().size())); std::vector<glm::mat4> model(local.size());
    const auto& rig = rt.rig(); using R = anim::Role;
    const int wrist[2] = { rig[R::LeftHand], rig[R::RightHand] }, elbow[2] = { rig[R::LeftForeArm], rig[R::RightForeArm] }, arm[2] = { rig[R::LeftArm], rig[R::RightArm] };
    if (wrist[0] < 0 || wrist[1] < 0 || elbow[0] < 0 || elbow[1] < 0 || arm[0] < 0 || arm[1] < 0) return k;
    anim::Transform first; const float len = rt.clip(id).duration;
    for (int i = 0; float(i) / Take::kRate <= len; ++i) {
        rt.sample(*ctx, 0, id, std::min(float(i) / Take::kRate, len - 1e-3f), local);
        if (!i) first = local[0];
        const glm::quat back = glm::inverse(glm::normalize(first.r));
        const glm::vec3 go = back * (local[0].t - first.t);
        local[0] = anim::Transform{}; rt.local_to_model(*ctx, local, model);
        k.go.push_back(glm::vec3(go.x, 0.0f, go.z));
        for (int h = 0; h < 2; ++h) { glm::vec3 w(model[size_t(wrist[h])][3]), e(model[size_t(elbow[h])][3]);
            // (which way his elbow stands out: the hands' solver put it elsewhere, and his wrist was bent by 25 degrees. A straight arm: down and back)
            const glm::vec3 a(model[size_t(arm[h])][3]), u = glm::normalize(w - a), out = e - a - u * glm::dot(e - a, u) + 0.006f * glm::vec3(0.0f, -0.7f, 0.7f); glm::vec3 pole = glm::normalize(out);
            if (const float stands = which ? 1.0f : 1.0f - party::ease(0.60f, 1.40f, float(i) / Take::kRate); stands > 0.0f) {
                const float l1 = glm::distance(a, e), l2 = glm::distance(e, w);
                w = glm::mix(w, a + kStandWrist[h], stands); pole = glm::normalize(glm::mix(pole, glm::normalize(kStandElbow[h]), stands));
                const float d = std::clamp(glm::distance(a, w), 0.1f, 0.999f * (l1 + l2)), x = (l1 * l1 - l2 * l2 + d * d) / (2.0f * d); const glm::vec3 to = glm::normalize(w - a);
                e = a + to * x + glm::normalize(pole - to * glm::dot(pole, to)) * std::sqrt(std::max(l1 * l1 - x * x, 0.0f));
            }
            k.wrist[h].push_back(w); k.fore[h].push_back(glm::normalize(w - e)); k.pole[h].push_back(pole); }
    }
    return k;
}
// (read once, the first time anybody asks: the main thread, as every caller)
inline const Take& take(const anim::IAnimationRuntime& rt, int which) {
    static std::array<Take, 2> k; static const anim::IAnimationRuntime* of = nullptr;
    if (of != &rt) { of = &rt; for (int i = 0; i < 2; ++i) k[size_t(i)] = read(rt, i); }
    return k[size_t(which)];
}

// THE HANDS ON IT: bowler_grip.h, worked out for each body's own fingers.
using bowler_grip::Grip;
constexpr float kPalmOff = 0.028f, kPalm = 0.0904f;      // the palm's middle from the wrist, as the hands' solver takes it: off it, and along the fingers (hold_layer.cpp)
// a hand that has just let go, and the one that balances the swing: open, the fingers a little apart
inline constexpr anim::HandPose kOpen{ { { 0.10f, 0.20f, 0.12f }, { 0.15f, 0.24f, 0.14f }, { 0.20f, 0.28f, 0.17f }, { 0.18f, 0.27f, 0.16f } }, { 0.12f, 0.00f, 0.07f, 0.17f }, { -0.05f, 0.04f, 0.08f }, { 0.0f, 0.0f, 0.0f, 0.15f } };
struct Held { glm::vec3 ball{ 0.08f, 1.16f, -0.35f }, grip[2]{}, fingers[2]{ { 0.0f, 0.1f, -1.0f }, { 0.0f, 0.1f, -1.0f } }, elbow[2]{}, palm[2]{ { 1.0f, 0.1f, 0.0f }, { 0.0f, 1.0f, 0.0f } }; glm::mat3 turn{ 1.0f };
              anim::HandPose pose[2]{ bowler_grip::kFlat, bowler_grip::kFlat }, idle[2]{ kOpen, kOpen }; uint8_t hands = 0; };      // turn: how the ball lies in it (model space); idle: the fingers of a hand that has nothing
// where a hand flat against the ball has its palm (the hands' solver's)
inline glm::vec3 against(glm::vec3 ball, const Grip& G, glm::vec3 fingers, glm::vec3 palm) { return ball + fingers * (kPalm - G.side.x) + palm * (kPalmOff - G.side.y); }
// the bowling hand at `wrist`, its fingers along a, its palm to n; the other one flat against the ball, low on its left
inline void lay(Held& h, const Grip& G, glm::vec3 wrist, glm::vec3 a, glm::vec3 n) {
    const glm::mat3 F(a, n, glm::cross(a, n));
    h.fingers[1] = a; h.palm[1] = n; h.grip[1] = wrist + a * kPalm + n * kPalmOff;
    h.ball = wrist + F * G.middle; h.turn = F * G.turn;
    const glm::vec3 p = glm::normalize(glm::vec3(0.86f, 0.46f, -0.10f)), f(0.0f, 0.10f, -1.0f);
    h.palm[0] = p; h.fingers[0] = glm::normalize(f - p * glm::dot(f, p)); h.grip[0] = against(h.ball, G, h.fingers[0], p);
}
constexpr float kLeaves = 0.86f;      // the carrying hand lets it go, as it is pushed away
inline Held swung(const Take& k, float t, const Grip& G) {
    Held h; if (!k.ok()) return h;
    using party::ease;
    const glm::vec3 a = k.at(k.fore[1], t);
    lay(h, G, k.at(k.wrist[1], t), a, glm::normalize(glm::vec3(0.0f, -a.z, a.y)));
    for (int i = 0; i < 2; ++i) h.elbow[i] = k.at(k.pole[i], t);
    h.pose[0] = anim::mix(G.flat[0], kOpen, ease(kLeaves - 0.12f, kLeaves + 0.06f, t)); h.pose[1] = anim::mix(G.in, kOpen, ease(party::kThrowRelease - 0.05f, party::kThrowRelease + 0.03f, t));
    const float calm = ease(party::kThrowRelease + 0.5f, party::kThrowRelease + 1.6f, t); for (auto& p : h.idle) p = anim::mix(kOpen, anim::shapes::kShape[anim::shapes::kLoose], 0.2f + 0.8f * calm);
    h.hands = uint8_t((t < kLeaves ? 1 : 0) | (t < party::kThrowRelease ? 2 : 0));
    return h;
}
// off the return: `rest` where the ball lies (model space)
inline Held taken(const Take& k, float t, glm::vec3 rest, const Grip& G) {
    Held h; if (!k.ok()) return h;
    using party::ease;
    const Held up = swung(k, t, G); const glm::mat3 turn = swung(k, party::kTakeS, G).turn; const float w = ease(party::kTakeLift + 0.2f, party::kTakeLift + 1.2f, t);
    const glm::vec3 between = 0.5f * (k.at(k.wrist[0], t) + k.at(k.wrist[1], t)) + glm::vec3(0.0f, -0.02f, -0.085f);
    h.ball = glm::mix(rest, glm::mix(between, up.ball, w), ease(party::kTakeLift, party::kTakeLift + 0.35f, t));
    h.turn = glm::mat3_cast(glm::slerp(glm::quat_cast(turn), glm::quat_cast(up.turn), w));      // (it lies on the return as he will hold it: it is not spun about in his hands)
    h.elbow[0] = up.elbow[0]; h.elbow[1] = up.elbow[1]; h.pose[0] = G.flat[0]; h.pose[1] = anim::mix(G.flat[1], G.in, w);
    h.palm[1] = glm::normalize(glm::mix(glm::vec3(-1.0f, 0.15f, 0.0f), up.palm[1], w)); h.palm[0] = glm::normalize(glm::mix(glm::vec3(1.0f, 0.15f, 0.0f), up.palm[0], w));
    h.fingers[1] = glm::normalize(glm::mix(glm::vec3(0.0f, -0.55f, -0.85f), up.fingers[1], w)); h.fingers[0] = glm::normalize(glm::mix(glm::vec3(0.0f, -0.55f, -0.85f), up.fingers[0], w));
    for (int i = 0; i < 2; ++i) { h.fingers[i] = glm::normalize(h.fingers[i] - h.palm[i] * glm::dot(h.fingers[i], h.palm[i])); h.grip[i] = against(h.ball, G, h.fingers[i], h.palm[i]); }
    h.grip[1] = glm::mix(h.grip[1], up.grip[1], w);
    h.hands = t > 0.5f ? 3 : 0;
    return h;
}
// the player's, as his own eyes see it: from where the hand-drawn arm has the hand (partyplay::own_bowler); t from the moment it leaves the hand
inline Held seen(glm::vec3 grip, glm::vec3 fingers, glm::vec3 palm, float weight, bool both, float t, const Grip& G) {
    Held h; const glm::vec3 a = glm::normalize(fingers), n = glm::normalize(palm - a * glm::dot(palm, a));
    lay(h, G, grip - a * kPalm - n * kPalmOff, a, n);
    h.pose[0] = G.flat[0]; h.pose[1] = anim::mix(G.in, kOpen, party::ease(-0.05f, 0.03f, t)); h.hands = weight > 0.02f ? both ? 3 : 2 : 0;
    return h;
}
// what the animator is told of it (CharacterAnimationInput, whichever body)
template <class In> void put(In& in, const Held& h, float halflife) {
    in.hold_hands = h.hands; in.hold_halflife = halflife; in.hold_exact = in.hold_posed = in.free_hands = true;
    for (int i = 0; i < 2; ++i) { in.hold_grip[i] = h.grip[i]; in.hold_fingers[i] = h.fingers[i]; in.hold_palm[i] = h.palm[i]; in.hold_elbow[i] = h.elbow[i]; in.hold_pose[i] = h.pose[i]; in.free_hand[i] = h.idle[i]; }
}
}  // namespace vibe::bowler_pose
