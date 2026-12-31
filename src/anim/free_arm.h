#pragma once
// A FREE ARM OF SOMEBODY WHO WALKS OR RUNS (2026-12-31, the owner: "continue working on animations in general. Hand and arm positions, fingers ... For walking people.
// Running people"). Measured (tests/anim/test_free_arms.cpp, VIBE_TEST_ARMS=1), what made arms look wrong was the same few things in different clips: the elbow
// carried out to the side instead of behind, bent all the way round the swing, the palm turned to the front, the hand hanging off its wrist. This keeps each inside
// what a loose arm does and leaves the rest - the swing, its time, who somebody is - as the clip has it: inside its range a value is not touched, beyond it only a
// part of what is over stays, so there is no edge to be seen. Pure functions of one arm; put on by CharacterAnimator::ease_free_arms (life_layers.cpp).
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::anim::freearm {

struct Arm { glm::vec3 shoulder, elbow, wrist; glm::quat upper, fore, hand; };      // model space
struct Trunk { glm::vec3 up, side, mid; };                                          // side: to his right, square to up; mid: a point of the trunk's middle

constexpr float kDeg = 0.01745329f;
constexpr float kHandClear = 0.235f;      // metres: no closer to the trunk's middle is a walker's hand taken (the thigh swings there)

// Inside lo .. hi as it is; beyond, `over` of what is over it, coming in gently (the first `soft` of it nearly whole).
inline float kept(float x, float lo, float hi, float over, float soft) {
    const auto past = [&](float d) { return over * d + (1.0f - over) * soft * (1.0f - std::exp(-d / soft)); };
    return x > hi ? hi + past(x - hi) : x < lo ? lo - past(lo - x) : x;
}
inline float smooth(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
inline glm::vec3 square_to(glm::vec3 v, glm::vec3 n) { return v - n * glm::dot(v, n); }
inline glm::vec3 unit(glm::vec3 v) { const float l = glm::length(v); return l > 1e-6f ? v / l : glm::vec3(0.0f); }

// What the pose has, in degrees: what the test reads and ease() keeps in bounds.
struct Look {
    float fore = 0.0f;       // the upper arm swung forward (+) or back
    float out = 0.0f;        // ... held off the body
    float elbow_out = 0.0f;  // where the elbow is about the line shoulder - wrist: 0 behind it (under it, the arm out in front), 90 out to the side
    float bend = 0.0f;       // the elbow's bend, 0 straight
    float palm = 0.0f;       // the palm, seen along the forearm: 0 to the body, + turned to the front, - to the back
    float wrist = 0.0f;      // the hand off the forearm's line
};
inline Look look(const Arm& a, const Trunk& t, float s, glm::vec3 palm, glm::vec3 along) {
    Look r; const glm::vec3 ahead = glm::cross(t.up, t.side), u = unit(a.elbow - a.shoulder), f = unit(a.wrist - a.elbow), n = unit(a.wrist - a.shoulder);
    r.fore = std::atan2(glm::dot(u, ahead), -glm::dot(u, t.up)) / kDeg; r.out = std::asin(std::clamp(s * glm::dot(u, t.side), -1.0f, 1.0f)) / kDeg;
    const glm::vec3 off = square_to(a.elbow - a.shoulder, n), b = unit(glm::cross(n, t.side)); glm::vec3 o = glm::cross(n, b); if (glm::dot(o, t.side) * s < 0.0f) o = -o;
    r.elbow_out = std::atan2(glm::dot(off, o), glm::dot(off, b)) / kDeg; r.bend = std::acos(std::clamp(glm::dot(u, f), -1.0f, 1.0f)) / kDeg;
    const glm::vec3 pn = unit(square_to(a.hand * palm, f)), pi = unit(square_to(-s * t.side, f)), pf = glm::cross(f, pi) * s;
    r.palm = std::atan2(glm::dot(pn, pf), glm::dot(pn, pi)) / kDeg; r.wrist = std::acos(std::clamp(glm::dot(unit(a.hand * along), f), -1.0f, 1.0f)) / kDeg;
    return r;
}

// 0 .. 1: AT SOMETHING - a walker's arm bent over 65 degrees holds a phone, a strap: it is left alone.
inline float at_work(const Arm& a, float run) {
    const float bend = std::acos(std::clamp(glm::dot(unit(a.elbow - a.shoulder), unit(a.wrist - a.elbow)), -1.0f, 1.0f)) / kDeg;
    return (1.0f - std::clamp(4.0f * run, 0.0f, 1.0f)) * smooth((bend - 65.0f) / 22.0f);
}
// s: -1 the left arm, 1 the right; palm, along: the palm's normal and the way the fingers point, in the hand's own axes; run: 0 a walk .. 1 a run; w: how much. busy (at_work): only the wrist is kept.
inline void ease(Arm& a, const Trunk& t, float s, glm::vec3 palm, glm::vec3 along, float run, float w, float busy = 0.0f) {
    if (w <= 1e-3f) return;
    const glm::vec3 ahead = glm::cross(t.up, t.side); run = std::clamp(run, 0.0f, 1.0f);
    const float whole = w; w *= 1.0f - std::clamp(busy, 0.0f, 1.0f);
    const auto between = [&](float walk, float running) { return (walk + (running - walk) * run); };
    const auto turn_all = [&](const glm::quat& q) { a.elbow = a.shoulder + q * (a.elbow - a.shoulder); a.wrist = a.shoulder + q * (a.wrist - a.shoulder); a.upper = q * a.upper; a.fore = q * a.fore; a.hand = q * a.hand; };
    {      // NO MARCHING: a stroll's hand comes a little before the body, not up in front of it
        const glm::vec3 u = unit(a.elbow - a.shoulder); const float at = std::atan2(glm::dot(u, ahead), -glm::dot(u, t.up)) / kDeg;
        turn_all(glm::angleAxis((kept(at, between(-24.0f, -60.0f), between(13.0f, 60.0f), 0.40f, 6.0f) - at) * kDeg * w, t.side));
    }
    {      // THE ELBOW BEHIND, NOT OUT TO THE SIDE: round the line from the shoulder to the wrist; the hand stays where it is
        const glm::vec3 n = unit(a.wrist - a.shoulder), off = square_to(a.elbow - a.shoulder, n), b = unit(glm::cross(n, t.side)); glm::vec3 o = glm::cross(n, b); if (glm::dot(o, t.side) * s < 0.0f) o = -o;
        const float at = std::atan2(glm::dot(off, o), glm::dot(off, b)) / kDeg, to = kept(at, -10.0f, between(26.0f, 34.0f), 0.25f, 5.0f);
        const float sure = smooth((glm::length(off) - 0.012f) / 0.035f) * (1.0f - smooth((std::abs(at) - 120.0f) / 40.0f));      // (a straight arm has no elbow side)
        turn_all(glm::angleAxis((to - at) * kDeg * w * sure, glm::cross(b, o)));
    }
    {      // THE UPPER ARM BY THE SIDE - never so far that the hand comes into the thigh
        const glm::vec3 u = unit(a.elbow - a.shoulder), ax = unit(glm::cross(u, s * t.side)); const float at = std::asin(std::clamp(s * glm::dot(u, t.side), -1.0f, 1.0f)) / kDeg;
        float by = (kept(at, -90.0f, between(12.0f, 20.0f), 0.35f, 5.0f) - at) * kDeg * w;
        const auto off = [&](const glm::quat& q) { return s * glm::dot(a.shoulder + q * (a.wrist - a.shoulder) + q * a.hand * along * 0.08f - t.mid, t.side); };
        const float now = off(glm::quat(1.0f, 0.0f, 0.0f, 0.0f)), then = off(glm::angleAxis(by, ax)), least = kHandClear * (1.0f - run);
        if (then < least && now - then > 1e-4f) by *= std::clamp((now - least) / (now - then), 0.0f, 1.0f);
        turn_all(glm::angleAxis(by, ax));
    }
    {      // THE ELBOW LETS GO: nearly straight behind him, bending as the hand comes forward
        const glm::vec3 u = unit(a.elbow - a.shoulder), f = unit(a.wrist - a.elbow), ax = glm::cross(u, f); const float sn = glm::length(ax), at = std::atan2(sn, glm::dot(u, f)) / kDeg;
        const float fore = std::atan2(glm::dot(u, ahead), -glm::dot(u, t.up)) / kDeg;
        const float to = kept(at, between(5.0f, 40.0f), between(24.0f + 0.8f * std::clamp(fore + 8.0f, 0.0f, 40.0f), 108.0f), 0.35f, 5.0f);
        if (sn > 0.03f) { const glm::quat q = glm::angleAxis((to - at) * kDeg * w, ax / sn); a.wrist = a.elbow + q * (a.wrist - a.elbow); a.fore = q * a.fore; a.hand = q * a.hand; }
    }
    const glm::vec3 f = unit(a.wrist - a.elbow);
    {      // THE PALM TO THE THIGH, turned a little back (running: to the body, the thumb up): over half of it in the forearm, as a forearm turns
        const glm::vec3 pn = unit(square_to(a.hand * palm, f)), pi = unit(square_to(-s * t.side, f)), pf = glm::cross(f, pi) * s; const float at = std::atan2(glm::dot(pn, pf), glm::dot(pn, pi)) / kDeg;
        const float by = (kept(at, between(-38.0f, -30.0f), between(-6.0f, 14.0f), 0.2f, 5.0f) - at) * kDeg * w * (1.0f - smooth((std::abs(at) - 110.0f) / 50.0f)); const glm::vec3 ax = glm::cross(pi, pf);
        a.fore = glm::angleAxis(0.55f * by, ax) * a.fore; a.hand = glm::angleAxis(by, ax) * a.hand;
    }
    {      // THE HAND ON WITH THE FOREARM
        const glm::vec3 h = a.hand * along, ax = glm::cross(f, h); const float sn = glm::length(ax), at = std::atan2(sn, glm::dot(f, h)) / kDeg;
        if (sn > 0.02f) a.hand = glm::angleAxis((kept(at, 0.0f, 13.0f, 0.35f, 4.0f) - at) * kDeg * whole, ax / sn) * a.hand;
    }
    a.upper = glm::normalize(a.upper); a.fore = glm::normalize(a.fore); a.hand = glm::normalize(a.hand);
}

}  // namespace vibe::anim::freearm
