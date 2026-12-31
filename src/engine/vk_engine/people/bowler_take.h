#pragma once
// A BOWLER'S ARMS, read off the clip on one person's own bones (2026-12-29; on his own bones, and the swing a pendulum: 2026-12-31, the owner: "further improve
// bowling ball throw animation"). The clip (assets/character/bowl_motion.qanim, tools/anim/acts_bowling.py) is made on one skeleton: with its wrists' places a person of
// another build threw with a bent arm, and the generator bends it anyhow - by 60 degrees as the ball left the hand. So from the push away until the arm is up before him
// the bowling hand hangs from THAT PERSON'S shoulder on a straight arm, by the angle of a table: ahead, past the leg, as high behind as the shoulder, down with the
// weight of the ball - fastest at the boards -, and up. Model space: x right, y up, -z ahead. Tests: tests/anim/test_bowler_hand.cpp [swing].
#include "anim/runtime.h"
#include "engine/party_bowler.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace vibe::bowler_take {
inline constexpr const char* kClip[2] = { "kimodo_bowl_throw", "kimodo_bowl_take" };
struct Take {
    static constexpr float kRate = 60.0f;
    int which = 0;
    std::vector<glm::vec3> go, wrist[2], fore[2], pole[2], shoulder;    // how far he has walked; the wrists, the ways of the forearms and the bowling shoulder of a body that stays where it began
    bool ok() const { return !go.empty(); }
    glm::vec3 at(const std::vector<glm::vec3>& v, float t) const {
        const float x = std::clamp(t * kRate, 0.0f, float(v.size() - 1)); const size_t i = std::min(size_t(x), v.size() - 1), j = std::min(i + 1, v.size() - 1);
        return glm::mix(v[i], v[j], x - float(i));
    }
};
// HOW HE STANDS WITH IT, which the clip has not: there the elbows stand out and the hands cross under the ball, each other's fingers in the way. The ball
// before the shoulder that swings it, that elbow at his side and the palm up, the other hand on its side. From the shoulders to the wrists, and which way
// the elbows are; it goes over into the swing as the ball is pushed away.
constexpr glm::vec3 kStandWrist[2]{ { 0.185f, -0.330f, -0.300f }, { -0.035f, -0.370f, -0.265f } }, kStandElbow[2]{ { -0.45f, -0.75f, 0.50f }, { 0.30f, -0.75f, 0.60f } };
// THE SWING: seconds of the clip (it is let go at 2.6), the arm's angle from straight down (degrees, + ahead), how far the hand is to the right of the shoulder
// (metres), how long the arm is (of its length). The angles are the clip's own (acts_bowling.py ARM).
struct Key { float t, deg, out, len; };
constexpr Key kSwing[] = {
    { 0.87f, 44.0f, 0.04f, 0.90f }, { 1.07f, 53.0f, 0.06f, 0.96f }, { 1.20f, 48.0f, 0.07f, 0.970f }, { 1.37f, 22.0f, 0.08f, 0.958f }, { 1.50f, -6.0f, 0.08f, 0.958f }, { 1.67f, -42.0f, 0.07f, 0.974f },
    { 1.83f, -70.0f, 0.06f, 0.988f }, { 1.97f, -83.0f, 0.05f, 0.988f }, { 2.07f, -88.0f, 0.04f, 0.988f }, { 2.17f, -85.0f, 0.03f, 0.988f }, { 2.27f, -73.0f, 0.02f, 0.988f }, { 2.37f, -50.0f, 0.00f, 0.988f },
    { 2.47f, -23.0f, -0.03f, 0.988f }, { 2.53f, -4.0f, -0.05f, 0.988f }, { 2.60f, 14.0f, -0.06f, 0.988f }, { 2.70f, 42.0f, -0.055f, 0.980f }, { 2.80f, 68.0f, -0.045f, 0.955f }, { 2.90f, 90.0f, -0.035f, 0.915f },
    { 3.03f, 112.0f, -0.025f, 0.875f }, { 3.20f, 126.0f, -0.02f, 0.855f }, { 3.40f, 130.0f, -0.02f, 0.850f } };
constexpr float kGives = 0.44f;      // radians the loaded hand bends back at the bottom of the swing (bowler_pose.h swung)
// between the keys: a smooth way through them that never goes past one (a monotone cubic)
inline Key swing(float t) {
    constexpr int n = int(std::size(kSwing)); if (t <= kSwing[0].t) return kSwing[0]; if (t >= kSwing[n - 1].t) return kSwing[n - 1];
    int i = 0; while (t > kSwing[i + 1].t) ++i;
    const auto along = [&](auto of) {
        const auto way = [&](int k) { return (of(kSwing[k + 1]) - of(kSwing[k])) / (kSwing[k + 1].t - kSwing[k].t); };
        const auto slope = [&](int k) { if (k == 0 || k == n - 1) return 0.0f; const float a = way(k - 1), b = way(k); return a * b <= 0.0f ? 0.0f : 2.0f * a * b / (a + b); };
        const float h = kSwing[i + 1].t - kSwing[i].t, u = (t - kSwing[i].t) / h, u2 = u * u, u3 = u2 * u;
        return (2.0f * u3 - 3.0f * u2 + 1.0f) * of(kSwing[i]) + (u3 - 2.0f * u2 + u) * h * slope(i) + (3.0f * u2 - 2.0f * u3) * of(kSwing[i + 1]) + (u3 - u2) * h * slope(i + 1);
    };
    return { t, along([](const Key& k) { return k.deg; }), along([](const Key& k) { return k.out; }), along([](const Key& k) { return k.len; }) };
}
// `g`: the body's joints at rest (none: the skeleton's own). Its joints at a moment: the clip's turns on its own bones, as it is drawn (engine/hold_probe.h).
inline Take read(const anim::IAnimationRuntime& rt, int which, std::span<const glm::vec3> g) {
    Take k; k.which = which;
    const anim::ClipId id = rt.find_clip(kClip[which]); if (id < 0) return k;
    const auto ctx = rt.create_context(1); const auto& sk = rt.skeleton(); const size_t J = size_t(sk.size());
    std::vector<anim::Transform> local(J); std::vector<glm::mat4> model(J); std::vector<glm::vec3> P(J);
    const auto& rig = rt.rig(); using R = anim::Role; const bool own = g.size() >= J;
    const int wrist[2] = { rig[R::LeftHand], rig[R::RightHand] }, elbow[2] = { rig[R::LeftForeArm], rig[R::RightForeArm] }, arm[2] = { rig[R::LeftArm], rig[R::RightArm] };
    if (wrist[0] < 0 || wrist[1] < 0 || elbow[0] < 0 || elbow[1] < 0 || arm[0] < 0 || arm[1] < 0) return k;
    anim::Transform first; const float len = rt.clip(id).duration;
    for (int i = 0; float(i) / Take::kRate <= len; ++i) {
        const float t = float(i) / Take::kRate;
        rt.sample(*ctx, 0, id, std::min(t, len - 1e-3f), local);
        if (!i) first = local[0];
        const glm::quat back = glm::inverse(glm::normalize(first.r));
        const glm::vec3 go = back * (local[0].t - first.t);
        local[0] = anim::Transform{}; rt.local_to_model(*ctx, local, model);
        for (size_t j = 0; j < J; ++j) {
            const glm::vec3 at(model[j][3]); const int p = sk.parents[j];
            if (!own) P[j] = at;
            else if (p < 0) P[j] = at + glm::mat3(model[j]) * (g[j] - sk.rest_pos[j]);
            else { const glm::mat3 T(model[size_t(p)]); P[j] = P[size_t(p)] + at - glm::vec3(model[size_t(p)][3]) + T * (g[j] - g[size_t(p)] - sk.rest_pos[j] + sk.rest_pos[size_t(p)]); }
        }
        k.go.push_back(glm::vec3(go.x, 0.0f, go.z)); k.shoulder.push_back(P[size_t(arm[1])]);
        for (int h = 0; h < 2; ++h) {
            const glm::vec3 a = P[size_t(arm[h])]; glm::vec3 w = P[size_t(wrist[h])], e = P[size_t(elbow[h])]; const float l1 = glm::distance(a, e), l2 = glm::distance(e, w);
            // (which way his elbow stands out: the hands' solver put it elsewhere, and his wrist was bent by 25 degrees. A straight arm: down and back)
            const glm::vec3 u = glm::normalize(w - a), out = e - a - u * glm::dot(e - a, u) + 0.006f * glm::vec3(0.0f, -0.7f, 0.7f); glm::vec3 pole = glm::normalize(out);
            bool solve = false;
            if (h && !which) if (const float hangs = party::ease(0.85f, 1.20f, t) * (1.0f - party::ease(3.00f, 3.45f, t)); hangs > 0.0f) {
                const Key q = swing(t); const float b = glm::radians(q.deg), L = q.len * (l1 + l2); const glm::vec3 way = glm::normalize(glm::vec3(q.out, -std::cos(b) * 0.55f, -std::sin(b) * 0.55f));
                // (the elbow of a hanging arm is behind it: what bends, bends the hand forward and up)
                const glm::vec3 behind(0.15f, -std::sin(b), std::cos(b)); w = glm::mix(w, a + way * L, hangs); pole = glm::normalize(glm::mix(pole, glm::normalize(behind), hangs)); solve = true;
            }
            if (const float stands = which ? 1.0f : 1.0f - party::ease(0.70f, 1.20f, t); stands > 0.0f) {
                w = glm::mix(w, a + kStandWrist[h], stands); pole = glm::normalize(glm::mix(pole, glm::normalize(kStandElbow[h]), stands)); solve = true;
            }
            if (solve) {
                const float d = std::clamp(glm::distance(a, w), 0.1f, 0.999f * (l1 + l2)), x = (l1 * l1 - l2 * l2 + d * d) / (2.0f * d); const glm::vec3 to = glm::normalize(w - a);
                e = a + to * x + glm::normalize(pole - to * glm::dot(pole, to)) * std::sqrt(std::max(l1 * l1 - x * x, 0.0f));
            }
            k.wrist[h].push_back(w); k.fore[h].push_back(glm::normalize(w - e)); k.pole[h].push_back(pole);
        }
    }
    return k;
}
}  // namespace vibe::bowler_take
