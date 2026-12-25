#pragma once
// A HandPose AS TURNS OF THE HAND'S JOINTS (rest axes, as every finger of the animator is posed).
#include "anim/character_animator.h"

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
}  // namespace vibe::anim
