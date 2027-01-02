#pragma once
// THE BALL IN A BOWLER'S HANDS (2026-12-29): read off the clip itself (people/bowler_take.h; assets/character/bowl_motion.qanim, tools/anim/acts_bowling.py), so that hand, ball and
// body can never part again. The arm is a pendulum: the fingers lie along the forearm, the palm is what goes ahead in the swing - at the chest that is
// upward, under the ball; at the bottom ahead, behind it; at the top of the backswing downward, over it. Model space: x right, y up, -z ahead.
#include "anim/live_hands.h"
#include "anim/runtime.h"
#include "engine/vk_engine/people/bowler_grip.h"
#include "engine/vk_engine/people/bowler_take.h"
#include "engine/party_bowler.h"

#include <array>
#include <vector>

namespace vibe::bowler_pose {
using bowler_take::kClip;
using bowler_take::Take;
// the clip as the skeleton itself has it (how far he walks: the same for everybody); each body's own arms: Grip::own
inline const Take& take(const anim::IAnimationRuntime& rt, int which) {
    static std::array<Take, 2> k; static const anim::IAnimationRuntime* of = nullptr;
    if (of != &rt) { of = &rt; for (int i = 0; i < 2; ++i) k[size_t(i)] = bowler_take::read(rt, i, {}); }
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
// (2026-12-31) BOTH HANDS ARE LED TO THE CLIP'S END: the bowling hand after the ball has gone, up before his face and down to his side; the other one from the moment it lets go, out to the
// side for the balance, long, the palm down. The clip has their wrists bent by 65 - 77 degrees all that time.
constexpr float kLeaves = 0.86f;      // the carrying hand lets it go, as it is pushed away
inline Held swung(const Take& whose, float t, const Grip& G) {
    const Take& k = G.own[whose.which & 1] ? *G.own[whose.which & 1] : whose;      // (his own arms)
    Held h; if (!k.ok()) return h;
    using party::ease;
    const glm::vec3 arm = k.at(k.fore[1], t), up = glm::normalize(glm::vec3(0.0f, -arm.z, arm.y));
    // (seven kilos pull at the fingers: at the bottom of the swing the hand gives, and the ball hangs under it more than before it)
    const float gives = k.which ? 0.0f : bowler_take::kGives * (ease(1.15f, 1.50f, t) * (1.0f - 0.7f * ease(1.65f, 2.0f, t) * (1.0f - ease(2.15f, 2.45f, t))) * (1.0f - ease(party::kThrowRelease, party::kThrowRelease + 0.18f, t)));
    const glm::vec3 a = glm::normalize(arm * std::cos(gives) - up * std::sin(gives));
    // (the palm up under the ball; when it is gone and the arm comes down, to his side)
    glm::vec3 n = glm::normalize(glm::vec3(0.0f, -a.z, a.y));
    if (const float in = k.which ? 0.0f : ease(party::kThrowRelease + 0.25f, party::kThrowRelease + 1.3f, t); in > 0.0f) { n = glm::normalize(glm::mix(n, glm::vec3(-1.0f, 0.1f, 0.15f), in)); n = glm::normalize(n - a * glm::dot(n, a)); }
    lay(h, G, k.at(k.wrist[1], t), a, n);
    if (const float off = k.which ? 0.0f : ease(kLeaves, kLeaves + 0.40f, t); off > 0.0f) {
        const glm::vec3 fore = k.at(k.fore[0], t), wide = glm::normalize(glm::vec3(fore.x, 0.0f, fore.z) + glm::vec3(-0.02f, 0.0f, 0.0f)); const float out = std::clamp(1.0f + 1.4f * fore.y, 0.0f, 1.0f);      // (1: the forearm is level; 0: it hangs)
        const glm::vec3 b = glm::normalize(fore + glm::vec3(0.0f, 0.16f * out, 0.0f)); glm::vec3 p = glm::mix(glm::vec3(1.0f, 0.0f, 0.10f), glm::vec3(0.0f, -1.0f, 0.0f) + 0.25f * wide, out); p = glm::normalize(p - b * glm::dot(p, b));
        const glm::vec3 free = k.at(k.wrist[0], t) + b * kPalm + p * kPalmOff;
        h.grip[0] = glm::mix(h.grip[0], free, off); h.fingers[0] = glm::normalize(glm::mix(h.fingers[0], b, off)); h.palm[0] = glm::normalize(glm::mix(h.palm[0], p, off)); h.palm[0] = glm::normalize(h.palm[0] - h.fingers[0] * glm::dot(h.palm[0], h.fingers[0]));
    }
    for (int i = 0; i < 2; ++i) h.elbow[i] = k.at(k.pole[i], t);
    h.pose[0] = anim::mix(G.flat[0], kOpen, ease(kLeaves - 0.12f, kLeaves + 0.06f, t)); h.pose[1] = anim::mix(G.in, kOpen, ease(party::kThrowRelease - 0.05f, party::kThrowRelease + 0.03f, t));
    const float calm = ease(party::kThrowRelease + 0.5f, party::kThrowRelease + 1.6f, t); for (auto& p : h.idle) p = anim::mix(kOpen, anim::shapes::kShape[anim::shapes::kLoose], 0.2f + 0.8f * calm);
    h.hands = k.which ? uint8_t((t < kLeaves ? 1 : 0) | (t < party::kThrowRelease ? 2 : 0)) : uint8_t(3);
    return h;
}
// off the return: `rest` where the ball lies (model space)
inline Held taken(const Take& whose, float t, glm::vec3 rest, const Grip& G) {
    const Take& k = G.own[whose.which & 1] ? *G.own[whose.which & 1] : whose;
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
    h.hands = t > 0.3f ? 3 : 0;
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
