#pragma once
// SWIMMING, AS A POSE (2026-12-26). There is no swim capture that came out well (docs/animation/actions.md "The beach"), so the strokes
// are drawn by hand: where the wrists and the ankles are through one cycle, measured from the shoulder and the hip in lengths of
// the limb, on closed smooth curves. Four things blended by weight:
//   TREADING  upright, leaning forward a little, the hands sweeping flat out and in under the surface, the legs turning slowly under him
//   BREAST    the calm stroke: a long glide, the hands out, in under the chin (the chest comes up, he breathes), forward again
//             while the legs draw up and close with a kick
//   CRAWL     the fast one: one arm pulling under the body while the other comes over with a high elbow, the trunk rolling to the arm
//             that reaches, three kicks a leg a cycle, a breath to the right every second cycle
//   UNDER     the breast stroke with the pull carried through to the thighs, and no lift for a breath
// Numbers in, a pose out: no skeleton here (CharacterAnimator::swim, swim_layer.cpp, puts it on one). Tests: tests/anim/test_swim_pose.cpp.
//
// THE BODY'S OWN AXES, for arms and legs: x outward (away from the middle), y along the spine to the head, z to the BACK (the skeleton's at rest: a man
// standing faces -z). A reach overhead is +y, what is under a swimmer who lies on his front is -z.

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace vibe::anim::swim {

inline constexpr float kTau = 6.2831853f;
inline float wrap01(float x) { return x - std::floor(x); }
inline float ease(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
// 0 .. 1 .. 0: up from a to b, down from c to d (a cycle's phase; no wrap)
inline float window(float p, float a, float b, float c, float d) { return ease((p - a) / (b - a)) * (1.0f - ease((p - c) / (d - c))); }

struct Key { float t; glm::vec3 v; };
// A closed curve through the keys (t rising in 0 .. 1, the last joins the first), smooth in place and in speed: cubic Hermite with
// each key's slope from its neighbours' distance in time, so uneven keys do not overshoot.
template <size_t N> glm::vec3 closed(const Key (&k)[N], float p) {
    p = wrap01(p);
    size_t i = N - 1;
    for (size_t j = 0; j < N; ++j) if (k[j].t <= p) i = j;
    if (p < k[0].t) i = N - 1;
    auto at = [&](int j) { const int n = int(N), w = ((j % n) + n) % n; return Key{ k[w].t + float((j - w) / n), k[w].v }; };
    const int a = int(i) - (p < k[0].t ? int(N) : 0);
    const Key K0 = at(a - 1), K1 = at(a), K2 = at(a + 1), K3 = at(a + 2);
    auto slope = [](const Key& l, const Key& m, const Key& r) {
        const float h0 = std::max(m.t - l.t, 1e-4f), h1 = std::max(r.t - m.t, 1e-4f);
        const glm::vec3 d0 = (m.v - l.v) / h0, d1 = (r.v - m.v) / h1;
        return (d0 * h1 + d1 * h0) / (h0 + h1);
    };
    const float h = std::max(K2.t - K1.t, 1e-4f), u = (p - K1.t) / h, u2 = u * u, u3 = u2 * u;
    return K1.v * (2 * u3 - 3 * u2 + 1) + slope(K0, K1, K2) * (h * (u3 - 2 * u2 + u)) + K2.v * (3 * u2 - 2 * u3) + slope(K1, K2, K3) * (h * (u3 - u2));
}

struct Limb {
    glm::vec3 end{ 0.0f };       // the wrist from the shoulder, the ankle from the hip: in lengths of the limb
    glm::vec3 pole{ 0.0f };      // which way the elbow, the knee points
    glm::vec3 dir{ 0.0f, 1.0f, 0.0f };      // the fingers, the toes
    glm::vec3 flat{ 0.0f, 0.0f, -1.0f };    // out of the palm, the sole
};
// (between two strokes a hand goes round in front of him, never through his shoulder)
inline Limb mix(const Limb& a, const Limb& b, float k) {
    Limb r{ glm::mix(a.end, b.end, k), glm::mix(a.pole, b.pole, k), glm::mix(a.dir, b.dir, k), glm::mix(a.flat, b.flat, k) };
    const float missing = std::max(0.0f, glm::mix(glm::length(a.end), glm::length(b.end), k) - glm::length(r.end));
    r.end += missing * glm::vec3(0.70f, 0.0f, -0.45f);
    r.pole += missing * glm::vec3(0.5f, 0.0f, 0.0f);
    return r;
}

struct Pose {
    Limb  arm[2], leg[2];        // left, right
    float pitch = 0.0f;          // rad the trunk lies forward from upright (pi / 2: flat on the water)
    float roll = 0.0f;           // rad about the spine: + the right shoulder down
    float hip_roll = 0.4f;       // the share of the roll the hips take
    float arch = 0.0f;           // rad the back bends backward over the spine (the chest up)
    float head_up = 0.0f;        // rad the head is lifted from the line of the spine
    float head_turn = 0.0f;      // rad the face is turned about the spine: + to the right
    float head = 0.0f;           // m the head's joint (under the skull) is over the surface, lying: the rest hangs from there at its pitch
};
inline Pose mix(const Pose& a, const Pose& b, float k) {
    Pose p;
    for (int s = 0; s < 2; ++s) { p.arm[s] = mix(a.arm[s], b.arm[s], k); p.leg[s] = mix(a.leg[s], b.leg[s], k); }
    p.pitch = glm::mix(a.pitch, b.pitch, k); p.roll = glm::mix(a.roll, b.roll, k); p.hip_roll = glm::mix(a.hip_roll, b.hip_roll, k); p.arch = glm::mix(a.arch, b.arch, k);
    p.head_up = glm::mix(a.head_up, b.head_up, k); p.head_turn = glm::mix(a.head_turn, b.head_turn, k); p.head = glm::mix(a.head, b.head, k);
    return p;
}

// ---- the front crawl ----
// One arm: 0 the hand goes in ahead, 0.12 reaching, 0.27 the catch (the elbow stays high), 0.38 under the shoulder, 0.55 past the hip, then
// out by the elbow and over the water with the forearm hanging.
inline Limb crawl_arm(float p) {
    static constexpr Key kHand[] = { { 0.00f, { 0.03f, 0.92f, -0.12f } }, { 0.12f, { 0.02f, 0.95f, -0.20f } }, { 0.26f, { 0.12f, 0.68f, -0.58f } }, { 0.38f, { 0.02f, 0.12f, -0.80f } },
                                     { 0.49f, { 0.02f, -0.46f, -0.66f } }, { 0.59f, { 0.14f, -0.88f, -0.24f } }, { 0.67f, { 0.30f, -0.80f, 0.10f } }, { 0.78f, { 0.60f, -0.22f, 0.22f } }, { 0.90f, { 0.40f, 0.58f, 0.10f } } };
    static constexpr Key kElbow[] = { { 0.00f, { 0.75f, 0.10f, 0.50f } }, { 0.12f, { 0.85f, 0.10f, 0.35f } }, { 0.26f, { 0.95f, 0.45f, 0.05f } }, { 0.38f, { 1.00f, 0.30f, 0.10f } },
                                      { 0.52f, { 0.80f, 0.00f, 0.60f } }, { 0.66f, { 0.45f, 0.10f, 1.00f } }, { 0.78f, { 0.35f, 0.25f, 1.00f } }, { 0.90f, { 0.55f, 0.20f, 0.85f } } };
    static constexpr Key kFingers[] = { { 0.00f, { -0.05f, 0.92f, -0.36f } }, { 0.12f, { -0.03f, 0.97f, -0.20f } }, { 0.26f, { -0.12f, 0.35f, -0.92f } }, { 0.38f, { -0.20f, -0.05f, -1.00f } },
                                        { 0.52f, { 0.00f, -0.55f, -0.85f } }, { 0.66f, { 0.10f, -0.95f, -0.10f } }, { 0.78f, { 0.45f, -0.45f, -0.60f } }, { 0.90f, { 0.10f, 0.55f, -0.75f } } };
    static constexpr Key kPalm[] = { { 0.00f, { 0.10f, -0.35f, -0.92f } }, { 0.12f, { 0.05f, -0.20f, -0.97f } }, { 0.26f, { 0.00f, -0.92f, -0.35f } }, { 0.38f, { 0.00f, -1.00f, 0.05f } },
                                     { 0.52f, { -0.10f, -0.85f, 0.50f } }, { 0.66f, { -0.90f, -0.10f, 0.30f } }, { 0.78f, { -0.75f, -0.60f, 0.10f } }, { 0.90f, { -0.25f, -0.60f, -0.70f } } };
    return { closed(kHand, p), closed(kElbow, p), closed(kFingers, p), closed(kPalm, p) };
}
// The kick from the hip, the knee following: `p` one beat.
inline Limb flutter_leg(float p, float size) {
    const float a = std::sin(kTau * p), lag = std::sin(kTau * (p - 0.16f));      // (+: the foot down)
    Limb l;
    l.end = glm::vec3(0.03f, -0.965f + 0.035f * std::max(0.0f, -lag), -0.02f - 0.13f * size * a);
    l.pole = glm::vec3(0.15f, 0.0f, -1.0f);
    l.dir = glm::normalize(glm::vec3(-0.10f, -0.90f, -0.22f + 0.20f * size * lag));      // (the ankles loose, the toes pointed)
    l.flat = glm::vec3(0.0f, -0.25f, 0.95f);
    return l;
}
// `cycle`: strokes since he began (its half counts too: the breath comes every second one). The left arm is half a cycle behind the right.
inline Pose crawl(float cycle) {
    const float p = wrap01(cycle);
    Pose o;
    o.arm[1] = crawl_arm(p); o.arm[0] = crawl_arm(p + 0.5f);
    for (int s = 0; s < 2; ++s) {
        const float beat = 3.0f * p + (s ? 0.5f : 0.0f);
        o.leg[s] = flutter_leg(beat, 0.85f + 0.25f * std::cos(kTau * (p + (s ? 0.5f : 0.0f) - 0.1f)));
    }
    o.pitch = glm::radians(84.0f);
    o.roll = glm::radians(33.0f) * std::cos(kTau * (p - 0.20f));      // (down on the side of the arm that reaches and catches)
    o.hip_roll = 0.45f;
    o.arch = glm::radians(5.0f);
    o.head_up = glm::radians(24.0f);
    // the breath: the face goes with the shoulders as the right arm leaves the water, and is back before the hand goes in
    const float two = 2.0f * wrap01(0.5f * cycle), b = window(two, 0.42f, 0.62f, 0.74f, 0.94f);
    // (else the head stays level while the shoulders roll under it)
    o.head_turn = glm::mix(o.roll, glm::radians(62.0f), b);
    o.head_up = glm::mix(o.head_up, glm::radians(12.0f), b);
    o.head = -0.05f;
    return o;
}

// ---- the breast stroke ----
inline Limb breast_arm(float p, float under) {
    static constexpr Key kHand[] = { { 0.00f, { -0.19f, 0.92f, -0.23f } }, { 0.20f, { -0.19f, 0.92f, -0.25f } }, { 0.33f, { 0.44f, 0.74f, -0.30f } }, { 0.43f, { 0.46f, 0.36f, -0.52f } },
                                     { 0.52f, { -0.02f, 0.18f, -0.62f } }, { 0.60f, { -0.19f, 0.36f, -0.50f } }, { 0.76f, { -0.19f, 0.87f, -0.26f } } };
    static constexpr Key kLong[] = { { 0.00f, { -0.19f, 0.93f, -0.10f } }, { 0.18f, { -0.18f, 0.93f, -0.12f } }, { 0.30f, { 0.46f, 0.74f, -0.20f } }, { 0.43f, { 0.42f, 0.02f, -0.55f } },
                                     { 0.57f, { 0.10f, -0.84f, -0.32f } }, { 0.70f, { 0.00f, -0.30f, -0.52f } }, { 0.84f, { -0.19f, 0.62f, -0.36f } } };
    static constexpr Key kElbow[] = { { 0.00f, { 1.00f, 0.00f, -0.15f } }, { 0.20f, { 1.00f, 0.10f, 0.00f } }, { 0.34f, { 0.90f, 0.45f, 0.20f } }, { 0.45f, { 1.00f, 0.10f, 0.15f } }, { 0.56f, { 0.80f, -0.60f, -0.10f } }, { 0.72f, { 0.90f, -0.30f, -0.30f } } };
    static constexpr Key kFingers[] = { { 0.00f, { -0.08f, 0.99f, -0.05f } }, { 0.20f, { 0.00f, 1.00f, -0.08f } }, { 0.33f, { 0.30f, 0.85f, -0.40f } }, { 0.43f, { -0.10f, 0.35f, -0.92f } }, { 0.52f, { -0.55f, 0.55f, -0.62f } }, { 0.62f, { -0.25f, 0.92f, -0.25f } } };
    static constexpr Key kPalm[] = { { 0.00f, { 0.10f, 0.00f, -0.99f } }, { 0.20f, { 0.45f, -0.05f, -0.88f } }, { 0.33f, { 0.45f, -0.55f, -0.70f } }, { 0.43f, { -0.35f, -0.85f, -0.30f } }, { 0.52f, { -0.80f, -0.10f, 0.45f } }, { 0.62f, { -0.75f, 0.00f, -0.60f } } };
    return { glm::mix(closed(kHand, p), closed(kLong, p), under), closed(kElbow, p), closed(kFingers, p), closed(kPalm, p) };
}
inline Limb breast_leg(float p) {
    static constexpr Key kFoot[] = { { 0.00f, { -0.05f, -0.97f, 0.02f } }, { 0.22f, { -0.05f, -0.97f, 0.02f } }, { 0.42f, { -0.04f, -0.95f, 0.02f } }, { 0.56f, { 0.08f, -0.62f, 0.16f } }, { 0.64f, { 0.24f, -0.46f, 0.18f } },
                                     { 0.72f, { 0.46f, -0.66f, 0.10f } }, { 0.80f, { 0.26f, -0.90f, 0.04f } }, { 0.88f, { 0.00f, -0.97f, 0.02f } } };
    static constexpr Key kKnee[] = { { 0.00f, { 0.30f, 0.0f, -1.0f } }, { 0.40f, { 0.35f, 0.0f, -1.0f } }, { 0.60f, { 0.80f, 0.10f, -0.80f } }, { 0.74f, { 0.60f, 0.0f, -0.90f } } };
    static constexpr Key kToes[] = { { 0.00f, { -0.10f, -0.95f, -0.10f } }, { 0.44f, { -0.05f, -0.92f, -0.15f } }, { 0.60f, { 0.55f, -0.25f, -0.50f } }, { 0.70f, { 0.90f, -0.25f, -0.25f } }, { 0.82f, { 0.15f, -0.90f, -0.10f } } };
    static constexpr Key kSole[] = { { 0.00f, { 0.0f, -0.15f, 0.98f } }, { 0.44f, { 0.0f, -0.25f, 0.95f } }, { 0.60f, { 0.0f, -0.80f, 0.60f } }, { 0.70f, { 0.10f, -0.92f, 0.35f } }, { 0.82f, { 0.0f, -0.20f, 0.95f } } };
    return { closed(kFoot, p), closed(kKnee, p), closed(kToes, p), closed(kSole, p) };
}
inline Pose breast(float cycle, float under) {
    const float p = wrap01(cycle);
    Pose o;
    for (int s = 0; s < 2; ++s) { o.arm[s] = breast_arm(p, under); o.leg[s] = breast_leg(p); }
    const float up = window(p, 0.30f, 0.52f, 0.56f, 0.80f) * (1.0f - under);      // (the chest comes up between the hands' pull and their way forward)
    o.pitch = glm::radians(80.0f - 15.0f * up + 7.0f * under);
    o.arch = glm::radians(5.0f + 13.0f * up);
    o.head_up = glm::radians(glm::mix(40.0f + 12.0f * up, 18.0f, under));
    o.head = -0.01f + 0.15f * up;
    return o;
}

// ---- treading water ----
inline Pose tread(float time) {
    Pose o;
    const float a = 0.62f * time;      // (hands: out and in every 1.6 s; the legs at two thirds of that)
    for (int s = 0; s < 2; ++s) {
        const float side = std::sin(kTau * (a + (s ? 0.06f : 0.0f))), slow = std::cos(kTau * (a + (s ? 0.06f : 0.0f)));
        Limb& h = o.arm[s];
        h.end = glm::vec3(0.36f + 0.26f * side, -0.40f + 0.03f * slow, -0.62f + 0.10f * side);
        h.pole = glm::vec3(0.75f, -0.70f, 0.45f);
        h.dir = glm::vec3(0.10f + 0.30f * side, 0.02f, -0.95f);
        h.flat = glm::vec3(-0.42f * slow, -0.90f, 0.0f);      // (the leading edge up, whichever way the hand goes: it carries)
        const float c = kTau * (0.42f * time + (s ? 0.5f : 0.0f));
        Limb& l = o.leg[s];
        l.end = glm::vec3(0.10f + 0.07f * std::cos(c + 0.7f), -0.80f + 0.09f * std::cos(c), -0.10f + 0.17f * std::sin(c));
        l.pole = glm::vec3(0.28f, 0.0f, -1.0f);
        l.dir = glm::normalize(glm::vec3(0.15f, -0.55f - 0.15f * std::sin(c), -0.75f));
        l.flat = glm::normalize(glm::vec3(0.0f, -0.80f, 0.55f));
    }
    o.pitch = glm::radians(13.0f + 1.5f * std::sin(kTau * 0.23f * time));
    o.roll = glm::radians(2.0f) * std::sin(kTau * 0.21f * time);
    o.hip_roll = 1.0f;
    o.head_up = glm::radians(13.0f);
    return o;
}

// ---- up over an edge ----
// `u` 0 .. 1 from the hands on it to standing on it. The hands are the caller's (they stay on the edge); this is the rest: hanging, pressed up
// straight, the right knee up onto it, up on that leg.
inline Pose climb_out(float u) {
    Pose o = tread(0.0f);
    const float press = ease((u - 0.10f) / 0.35f), knee = window(u, 0.38f, 0.58f, 0.68f, 0.96f), other = window(u, 0.55f, 0.74f, 0.80f, 1.0f), stand = ease((u - 0.62f) / 0.38f);
    o.pitch = glm::radians(glm::mix(glm::mix(6.0f, 46.0f, press), 3.0f, stand));
    o.arch = glm::radians(4.0f);
    o.head_up = glm::radians(glm::mix(glm::mix(14.0f, 26.0f, press), 4.0f, stand));
    const float hang = o.pitch - glm::radians(8.0f) * (1.0f - stand);      // (the legs hang down, however the trunk leans; a little behind him)
    for (int s = 0; s < 2; ++s) {
        const float k = s ? knee : other;
        o.leg[s].end = glm::mix(0.96f * glm::vec3(0.02f, -std::cos(hang), -std::sin(hang)), glm::vec3(0.06f, -0.52f, -0.30f), k);
        o.leg[s].pole = glm::vec3(0.18f, 0.1f, -1.0f);
        o.leg[s].dir = glm::normalize(glm::mix(glm::vec3(0.05f, -0.75f, -0.45f), glm::vec3(0.08f, -0.10f, -1.0f), std::max(k, stand)));
        o.leg[s].flat = glm::vec3(0.0f, -1.0f, 0.2f);
        o.arm[s].end = glm::vec3(0.10f, -0.92f, -0.12f);
        o.arm[s].pole = glm::vec3(0.45f, 0.0f, 1.0f);
        o.arm[s].dir = glm::vec3(0.0f, -0.9f, -0.3f);
        o.arm[s].flat = glm::vec3(-1.0f, 0.0f, 0.0f);
    }
    return o;
}

// How fast the strokes go (cycles a second) for a pace through the water: more of the pace comes from the length than from the rate.
inline float crawl_rate(float speed) { return std::clamp(0.42f + 0.17f * speed, 0.45f, 0.98f); }
inline float breast_rate(float speed) { return std::clamp(0.34f + 0.16f * speed, 0.38f, 0.72f); }
// Where in the cycle a hand goes into the water: crawl the right at 0, the left at 0.5; breast the pull at 0.36.
struct Beat { int hand = -1; float strength = 0.0f; };
inline Beat beat(float before, float now, float crawl_w) {
    auto passed = [&](float at) { return std::floor(now - at) > std::floor(before - at); };
    if (crawl_w > 0.5f) { if (passed(0.0f)) return { 1, 1.0f }; if (passed(0.5f)) return { 0, 1.0f }; return {}; }
    return passed(0.36f) ? Beat{ 2, 0.55f } : Beat{};
}

// What the animator is told (CharacterAnimationInput::swim), model space, and what it keeps from frame to frame.
struct Input {
    float surface = 1.55f;       // the water's height over the model's origin, about his head and shoulders
    float slope = 0.0f;          // ... and how much it rises from his feet to his head (rise over run)
    float under = 0.0f;          // 0 at the surface .. 1 well under it
    float climb = -1.0f;         // up over an edge: how far, 0 .. 1 (climb_out); < 0: not
    glm::vec3 edge[2]{};         // ... where the left and the right hand hold it
    glm::vec3 stand[2]{};        // ... and where his ankles come to stand on it
};
struct State {
    float cycle = 0.0f, tread_t = 0.0f;
    float prone = 0.0f, prone_v = 0.0f, crawl = 0.0f, crawl_v = 0.0f, under = 0.0f, under_v = 0.0f, slope = 0.0f, slope_v = 0.0f;
    float level = 0.0f, level_v = 0.0f, tilt = 0.0f, tilt_v = 0.0f;      // the water as the body rides it: world height, slope
    Beat  beat;                  // this frame's stroke, if one began
    int   beats = 0;             // how many there were
    glm::vec3 hand[2]{}, foot[2]{};      // model space, for the rings and the splashes
};

}  // namespace vibe::anim::swim
