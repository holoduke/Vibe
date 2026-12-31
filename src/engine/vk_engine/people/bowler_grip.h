#pragma once
// A HAND ON A BOWLING BALL, worked out on that person's own hand (2026-12-29, the owner: "Are the finger animations good in bowling?" / "Also the other
// hand is wrong"). The pose is the skeleton's, but it is drawn on a body with finger joints of its own (player_body.cpp body_push_pose): one shape for all
// put the fingers of every real person three to four centimetres beside the holes. So each finger is bent until it is where it belongs: middle,
// ring finger and thumb through the ball's skin AT its holes (a thumb comes in aslant: its end under the hole showed the hole open beside it), the others lying on it. Once a body, some microseconds. Checked on every body as it is
// drawn: tests/anim/test_bowler_hand.cpp.
#include "anim/hand_wear.h"
#include "engine/party_centre.h"
#include "engine/vk_engine/people/bowler_take.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <memory>
#include <span>
#include <unordered_map>

namespace vibe::bowler_grip {
// A hand's own frame: x from the wrist along the fingers, y out of the palm, z across (x cross y: the thumb's side of a right hand).
constexpr float kR = party::kBallR;
constexpr float kDeep = 0.018f, kLies = 0.008f;                 // how much of a finger is in its hole; how far a finger's bone lies from what it touches
constexpr glm::vec3 kMiddle{ 0.0568f, 0.1502f, -0.0091f };          // the ball's middle in the bowling hand, of a palm of kPalmLen (these come out of [.fit])
constexpr float kPalmLen = 0.0842f;                             // wrist to knuckles
constexpr glm::vec3 kHole[3]{ { 0.6284f, -0.7771f, -0.0347f }, { 0.5376f, -0.7910f, -0.2921f }, { 0.1484f, -0.7918f, 0.5924f } };      // the ways from there to the holes of the middle finger, the ring finger, the thumb
inline constexpr anim::HandPose kIn{ { { 0.291f, 0.338f, 0.186f }, { 0.304f, 0.611f, 0.336f }, { 0.291f, 0.633f, 0.348f }, { 0.238f, 0.305f, 0.168f } }, { 0.091f, -0.086f, -0.046f, 0.135f }, { 0.351f, -0.900f, 0.886f } };
inline constexpr anim::HandPose kFlat{ { { 0.215f, 0.295f, 0.162f }, { 0.224f, 0.305f, 0.168f }, { 0.228f, 0.310f, 0.170f }, { 0.180f, 0.271f, 0.149f } }, { 0.097f, 0.0f, 0.038f, 0.138f }, { -0.295f, -0.366f, 0.556f } };

struct Grip {
    glm::vec3 middle = kMiddle, side{ 0.0514f, 0.026f + kR, 0.0f };      // the ball's middle: in the bowling hand; in a hand flat against it
    glm::mat3 turn{ 1.0f };                                                        // the ball in the bowling hand's frame, its holes at the fingers
    anim::HandPose in = kIn, flat[2]{ kFlat, kFlat };
    std::shared_ptr<const bowler_take::Take> own[2];      // the throw and the taking of the ball, on his own bones (none: the skeleton's)
};
// The ball turned so that its holes are where the fingers' ends are: its own y goes out between them, z to the thumb's (the model's: tools/party/party_props.py ball_with_holes)
inline glm::mat3 ball_in_hand() {
    const glm::vec3 h0 = glm::normalize(kHole[0]), h1 = glm::normalize(kHole[1]), h2 = glm::normalize(kHole[2]), m = glm::normalize(h0 + h1), y = glm::normalize(m + h2), d = h2 - m, z = glm::normalize(d - y * glm::dot(d, y));
    return glm::mat3(glm::cross(y, z), y, z);
}

// A body's hand: its finger bones in the skeleton's own axes. `g`: that body's joints at rest.
struct Fingers {
    const anim::AnimationSet::Hand* H = nullptr; int side = 0; glm::mat3 to{ 1.0f }; std::array<glm::vec3, 4> o[5]; float palm = kPalmLen;
    Fingers(const anim::AnimationSet::Hand& hand, int s, int wrist, std::span<const glm::vec3> g) : H(&hand), side(s), to(glm::transpose(glm::mat3(hand.a0, hand.n0, hand.b0))) {
        for (int f = 0; f < 5; ++f) {
            const int* b = f < 4 ? hand.finger[f] : hand.thumb; const auto at = [&](int i) { return g[size_t(i)]; };
            o[f] = { at(b[0]) - at(wrist), at(b[1]) - at(b[0]), at(b[2]) - at(b[1]), 0.85f * (at(b[2]) - at(b[1])) };
        }
        o[4][3] += 0.007f * hand.a0 + 0.003f * hand.n0 - (s ? 0.0025f : -0.0025f) * hand.b0;      // (a thumb's skin ends beside the line of its bones: measured on the bodies)
        palm = glm::length(o[1][0]);
    }
    // finger f (4: the thumb): its joint j (3: its end) in the hand's frame
    glm::vec3 at(const anim::HandPose& p, int f, int j = 3) const {
        glm::vec3 q = o[f][0]; glm::quat r(1.0f, 0.0f, 0.0f, 0.0f);
        for (int i = 0; i < j; ++i) { r = r * (f < 4 ? anim::finger_turn(*H, p, f, i) : anim::thumb_turn(*H, p, side, i)); q += r * o[f][size_t(i) + 1]; }
        return to * q;
    }
    // ... and where it goes through the ball's skin
    glm::vec3 through(const anim::HandPose& p, int f) const { const glm::vec3 e = at(p, f), d = e - at(p, f, 2); return e - d * (kDeep / std::max(glm::length(d), 1e-4f)); }
};
// a finger's three numbers: root, middle joint (the outer one goes with it: 0.55 of it), and how far it stands aside; the thumb's own three
inline glm::vec3 get(const anim::HandPose& p, int f) { return f < 4 ? glm::vec3(p.curl[f][0], p.curl[f][1], p.spread[f]) : glm::vec3(p.thumb[0], p.thumb[1], p.thumb[2]); }
inline void set(anim::HandPose& p, int f, glm::vec3 v) {
    if (f == 4) { p.thumb[0] = std::clamp(v.x, -0.6f, 1.3f); p.thumb[1] = std::clamp(v.y, -1.0f, 0.8f); p.thumb[2] = std::clamp(v.z, -0.1f, 1.1f); return; }
    p.curl[f][0] = std::clamp(v.x, -0.45f, 1.5f); p.curl[f][1] = std::clamp(v.y, -0.1f, 1.5f); p.curl[f][2] = 0.55f * p.curl[f][1]; p.spread[f] = std::clamp(v.z, -0.45f, 0.45f);
}
// Bends finger f until `miss` (what is still wrong, metres) is nothing, as near to how it was as that allows: a few damped steps, each only
// as far as it helps (2026-12-29: two people's thumbs swung past the ball and stayed there), and off a joint's limit the other way.
template <class Miss> void bend(anim::HandPose& p, int f, const Miss& miss) {
    const glm::vec3 was = get(p, f); constexpr float kD = 0.02f, kStay = 0.006f;
    for (int step = 0; step < 24; ++step) {
        const glm::vec3 v = get(p, f), e = miss(p); glm::mat3 J(0.0f);
        for (int i = 0; i < 3; ++i) for (const float by : { kD, -kD }) {
            anim::HandPose q = p; glm::vec3 w = v; w[i] += by; set(q, f, w);
            const float went = get(q, f)[i] - v[i]; if (std::abs(went) < 0.5f * kD) continue;
            J[i] = (miss(q) - e) / went; break;
        }
        const float stay = kStay * std::max(0.05f, 1.0f - float(step) / 8.0f); const glm::mat3 A = glm::transpose(J) * J + glm::mat3(stay * stay);
        glm::vec3 d = -glm::inverse(A) * (glm::transpose(J) * e + stay * stay * (v - was));
        d *= std::min(1.0f, 0.35f / std::max(glm::length(d), 1e-6f));
        const auto wrong = [&](const anim::HandPose& q) { const glm::vec3 m = miss(q), o = get(q, f) - was; return glm::dot(m, m) + stay * stay * glm::dot(o, o); };
        const float now = wrong(p); bool better = false;
        for (int half = 0; half < 6 && !better; ++half, d *= 0.5f) { anim::HandPose q = p; set(q, f, v + d); if (wrong(q) < now) { p = q; better = true; } }
        if (!better && step >= 8) break;
    }
}
// `R`: how big the ball is to a body that is drawn larger or smaller than the skeleton
inline Grip fit(const Fingers& right, const Fingers& left, float R) {
    Grip g; g.turn = ball_in_hand(); g.middle += (R - kR) * -glm::normalize(kHole[0] + kHole[1] + kHole[2]); g.side.y += R - kR;
    g.middle.x += 0.75f * (right.palm - kPalmLen); g.side.x = 0.61f * right.palm;
    const auto lies = [&](const Fingers& F, anim::HandPose& p, int f, glm::vec3 c) { bend(p, f, [&](const anim::HandPose& q) { return glm::vec3(glm::distance(F.at(q, f), c) - R - kLies, 0.0f, 0.0f); }); };
    Grip best = g; float least = 1e9f;
    for (int round = 0; round < 6; ++round) {      // (a finger that cannot get there has the ball come to it by its part)
        glm::vec3 short_of(0.0f); float worst = 0.0f;
        for (int i = 0; i < 3; ++i) {
            const int f = i < 2 ? i + 1 : 4; const glm::vec3 to = g.middle + glm::normalize(kHole[i]) * R;
            bend(g.in, f, [&](const anim::HandPose& q) { return right.through(q, f) - to; }); const glm::vec3 e = right.through(g.in, f) - to; short_of += e / 3.0f; worst = std::max(worst, glm::length(e));
        }
        if (worst < least - 2e-4f) { least = worst; best = g; }
        if (worst < 1e-3f) break;
        g.middle += 0.8f * short_of; g.in = kIn;
    }
    g = best;
    for (int f : { 0, 3 }) lies(right, g.in, f, g.middle);
    for (int f = 0; f < 5; ++f) { lies(left, g.flat[0], f, g.side); lies(right, g.flat[1], f, g.side); }
    return g;
}
// ... kept, for each body and size (the main thread's). `g`: its joints at rest, none: the skeleton's own; `size`: how large it is drawn.
inline const Grip& of(const anim::AnimationSet& set, int build, std::span<const glm::vec3> g, float size) {
    static std::unordered_map<int, Grip> made; static const anim::AnimationSet* whose = nullptr;
    if (whose != &set) { whose = &set; made.clear(); }
    const int key = build * 1000 + int(std::clamp(size, 0.5f, 2.0f) * 100.0f + 0.5f);
    if (const auto it = made.find(key); it != made.end()) return it->second;
    const auto& rt = *set.runtime; const std::span<const glm::vec3> j = g.size() >= size_t(rt.skeleton().size()) ? g : std::span<const glm::vec3>(rt.skeleton().rest_pos);
    Grip& G = made[key];
    if (anim::whole_hand(set.hand[0]) && anim::whole_hand(set.hand[1])) G = fit(Fingers(set.hand[1], 1, rt.rig()[anim::Role::RightHand], j), Fingers(set.hand[0], 0, rt.rig()[anim::Role::LeftHand], j), kR / std::clamp(size, 0.5f, 2.0f));
    for (int i = 0; i < 2; ++i) G.own[i] = std::make_shared<const bowler_take::Take>(bowler_take::read(rt, i, j));
    return G;
}
}  // namespace vibe::bowler_grip
