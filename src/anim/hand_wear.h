#pragma once
// A HandPose AS TURNS OF THE HAND'S JOINTS (rest axes, as every finger of the animator is posed).
#include "anim/character_animator.h"
#include "anim/finger_wrap.h"

#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::anim {
inline glm::quat finger_turn(const AnimationSet::Hand& H, const HandPose& p, int f, int j) {
    glm::quat bend = glm::angleAxis(p.curl[f][j], H.b0);
    if (j == 0) {      // (closing, a finger comes in line with the others: bent as splayed as it rests, the little one stood out of every fist)
        const float in = std::clamp((p.curl[f][0] - 0.45f) / 0.55f, 0.0f, 1.0f);
        bend = bend * glm::angleAxis((f == 3 ? 1.9f : 0.9f) * in * in * (3.0f - 2.0f * in) * H.splay[f], H.n0);
    }
    return j ? bend : glm::angleAxis((f < 2 ? 1.0f : -1.0f) * H.index_side * p.spread[f], H.n0) * bend;
}
inline glm::quat thumb_turn(const AnimationSet::Hand& H, const HandPose& p, int side, int j) {
    const float sx = side == 0 ? -1.0f : 1.0f;
    return glm::angleAxis(-sx * (j == 0 ? p.thumb[0] : 0.0f), H.a0) * glm::angleAxis(p.thumb[j == 0 ? 1 : 2], H.b0);
}
// THE THUMB TAKEN TO WHAT IT TOUCHES (HandPose::touch), the fingers and the thumb posed already: turned at its root until its end is on the
// way there. Its joints' own bends alone cannot: at rest it stands off to the side, and in every fist it stayed there. `gap`: how far
// behind the fingertip it stops (a knob's breadth; 0 the two touch). Every finger joint must be there.
inline void oppose_thumb(std::vector<Transform>& pose, const AnimationSet::Hand& H, const float touch[4], float gap) {
    const float w = std::min(1.0f, touch[0] + touch[1] + touch[2] + touch[3]);
    if (w < 1e-3f) return;
    struct Chain { glm::vec3 root, mid, last, tip; };
    const auto chain = [&](const int* b, glm::vec3 end) {      // (in the hand's frame)
        const Transform &a = pose[size_t(b[0])], &m = pose[size_t(b[1])], &e = pose[size_t(b[2])]; Chain c;
        c.root = a.t; c.mid = a.t + a.r * m.t; const glm::quat q = a.r * m.r; c.last = c.mid + q * e.t; c.tip = c.last + q * e.r * end; return c;
    };
    const Transform& t3 = pose[size_t(H.thumb[2])];
    const Chain t = chain(H.thumb, 0.8f * (glm::inverse(t3.r) * t3.t)), a = chain(H.finger[0], H.tip[0]), b = chain(H.finger[1], H.tip[1]);
    const glm::vec3 behind = gap * glm::normalize(H.a0 - 0.35f * H.n0);
    // (a fist: the thumb lies ACROSS the backs of the first two fingers' middle bones. 2026-12-25: it was sent 4 cm out past their ends and
    // stood straight out of every closed hand - John Vibe's, round his bag)
    const glm::vec3 bone = 0.5f * (a.last - a.mid + b.last - b.mid), back = glm::cross(bone, H.b0);
    const glm::vec3 over = 0.25f * (a.mid + a.last + b.mid + b.last) + 0.019f * back / std::max(glm::length(back), 1e-5f);
    const glm::vec3 want = ((a.tip - behind) * touch[0] + (b.tip - behind) * touch[1] + over * touch[2] +
                            (0.5f * (a.root + a.mid) + 0.026f * H.n0 + 0.4f * (a.root - b.root)) * touch[3]) / std::max(touch[0] + touch[1] + touch[2] + touch[3], 1e-4f) - t.root, have = t.tip - t.root;
    if (glm::length(want) < 1e-4f || glm::length(have) < 1e-4f) return;
    const glm::quat q = glm::rotation(glm::normalize(have), glm::normalize(want));
    const float ang = 2.0f * std::acos(std::clamp(std::abs(q.w), 0.0f, 1.0f));
    glm::quat& r = pose[size_t(H.thumb[0])].r;
    r = glm::normalize(glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), q, w * std::min(1.0f, 1.45f / std::max(ang, 1e-4f))) * r);
}
inline bool whole_hand(const AnimationSet::Hand& H) {
    bool ok = H.ok && H.thumb[0] >= 0 && H.thumb[1] >= 0 && H.thumb[2] >= 0;
    for (int f = 0; f < 4; ++f) for (int j = 0; j < 3; ++j) ok = ok && H.finger[f][j] >= 0;
    return ok;
}
// A HAND ON A STEERING WHEEL (2026-12-30; the owner: "gloves and finger position"). The rim lies across the roots of the fingers, against the
// palm; every finger closes on it by finger_wrap.h's rule, the thumb lies up along its near side. The hand was a fist held beside the
// rim, its thumb in the air. The same in every car - their rims are 32 - 36 mm thick -, so worked out once and kept.
namespace rim {
constexpr float kRim = 0.0168f, kFinger = 0.0085f, kSkin = 0.0125f;      // the rim's radius, half a finger, from the knuckles' line to the palm's skin
constexpr float kAlong = 0.95f, kUp = 0.18f;                            // where along the palm the rim lies; how far the fingers go up along it
}  // namespace rim
struct RimGrip { bool ok = false; float palm = 0.0f; glm::quat finger[4][3]{}, thumb[3]{}; };
// The hand of the body the pose is DRAWN on (CharacterAnimationInput::body_rest: its joints at rest): the same turns are put on it, its own
// palm and fingers are another length - the hero's knuckles were 3 cm short of every wheel. `hd`: the hand's joint; `t`: its joints' places from their parents.
inline AnimationSet::Hand own_hand(AnimationSet::Hand H, int hd, std::span<const glm::vec3> own, const std::vector<int>& parent, std::vector<Transform>& t) {
    if (!whole_hand(H) || hd < 0 || own.size() < t.size() || parent.size() < t.size()) return H;
    auto from_parent = [&](int j) { const int p = parent[size_t(j)]; if (p >= 0) t[size_t(j)].t = own[size_t(j)] - own[size_t(p)]; };
    for (int f = 0; f < 4; ++f) {
        const float was = glm::length(t[size_t(H.finger[f][2])].t);
        for (int j = 0; j < 3; ++j) from_parent(H.finger[f][j]);
        H.tip[f] *= glm::length(t[size_t(H.finger[f][2])].t) / std::max(was, 1e-4f);
    }
    for (int j = 0; j < 3; ++j) from_parent(H.thumb[j]);
    const glm::vec3 wrist = own[size_t(hd)], m = own[size_t(H.finger[1][0])] - wrist;
    if (glm::length(m) < 0.03f) return H;
    H.palm = glm::length(m); H.a0 = m / H.palm;
    H.n0 = glm::normalize(glm::cross(H.a0, own[size_t(H.finger[0][0])] - own[size_t(H.finger[3][0])]));
    if (H.n0.y > 0.0f) H.n0 = -H.n0;
    H.b0 = glm::cross(H.a0, H.n0);
    for (int f = 0; f < 4; ++f) {
        const glm::vec3 way = own[size_t(H.finger[f][2])] + H.tip[f] - own[size_t(H.finger[f][0])];
        const float along = glm::dot(way, H.a0); H.splay[f] = along > 1e-4f ? std::atan2(glm::dot(way, H.b0), along) : 0.0f;
    }
    return H;
}
// `up`: the rim's way (up along it) in the hand's rest axes
inline RimGrip rim_grip(const AnimationSet::Hand& H, const std::vector<Transform>& rest, glm::vec3 up) {
    RimGrip g; if (!whole_hand(H)) return g;
    const wrap::Cyl cyl{ H.a0 * (H.palm * rim::kAlong) + H.n0 * (rim::kSkin + rim::kRim), up, rim::kRim + rim::kFinger, rim::kRim + 0.55f * rim::kFinger };
    for (int f = 0; f < 4; ++f) {
        wrap::Finger F;
        F.knuckle = rest[size_t(H.finger[f][0])].t;
        F.pre[0] = glm::angleAxis(0.8f * H.splay[f], H.n0);      // (side by side)
        F.b = H.b0; F.share[0] = 0.85f; F.share[1] = 1.15f; F.share[2] = 0.80f;
        F.bone[0] = rest[size_t(H.finger[f][1])].t; F.bone[1] = rest[size_t(H.finger[f][2])].t; F.bone[2] = H.tip[f];
        const float s = wrap::close(F, cyl, 0.0f, 0.0f, 1.6f);
        for (int j = 0; j < 3; ++j) g.finger[f][j] = F.pre[j] * glm::angleAxis(wrap::bend_at(F, j, s), F.b);
    }
    // the thumb: its end on the rim's near side (toward the wrist), a little above the hand, its own joints nearly straight
    const glm::vec3 t0 = rest[size_t(H.thumb[0])].t, t1 = rest[size_t(H.thumb[1])].t, t2 = rest[size_t(H.thumb[2])].t, end = 0.8f * t2;
    const glm::quat b1 = glm::angleAxis(0.10f, H.b0), b2 = glm::angleAxis(0.22f, H.b0);
    const glm::vec3 tip = t1 + b1 * (t2 + b2 * end);
    const glm::vec3 near_side = glm::normalize(-H.a0 + up * glm::dot(H.a0, up));
    const glm::vec3 want = cyl.p + up * 0.050f + near_side * (rim::kRim + 0.009f) + H.n0 * 0.006f - t0;
    g.thumb[0] = glm::rotation(glm::normalize(tip), glm::normalize(want)); g.thumb[1] = b1; g.thumb[2] = b2;
    g.palm = H.palm; g.ok = true; return g;
}
}  // namespace vibe::anim
