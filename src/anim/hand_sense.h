#pragma once
// HANDS THAT FIT WHERE THEY ARE (2026-12-24, the owner: "add more hand animations. make it also relevant and realistic"). The clips come
// from bodies without fingers, and a free hand did something of its own whatever the arm was doing: arms crossed, on the hip, one hand
// in the other - the same half open hand. Here a hand is told by the pose what it lies on - the other hand, the other arm, the hip, the
// belly, the chin, a thigh - and takes the shape for it, its palm turned toward it; in the air while its owner speaks (`say`) it goes
// with the words. By place, not by clip: it holds for every clip there is. Every weight goes smoothly with the distance, so a hand that
// comes to something closes on the way. Plain functions, nothing remembered. Put on by CharacterAnimator::free_hand_at.
// Tests: tests/test_hand_life.cpp. VIBE_OLD_HANDS=1: without it (to compare).
#include "anim/live_hands.h"

#include <glm/glm.hpp>

namespace vibe::anim::sense {
inline float ease(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
inline float to_line(glm::vec3 p, glm::vec3 a, glm::vec3 b, glm::vec3& at) {
    const glm::vec3 d = b - a; const float t = std::clamp(glm::dot(p - a, d) / std::max(glm::dot(d, d), 1e-6f), 0.0f, 1.0f); at = a + t * d; return glm::length(p - at);
}
// the joints a hand is judged by, model space (y up, -z forward); [side]: 0 left, 1 right
struct Body { glm::vec3 hand[2], wrist[2], elbow[2], shoulder[2], hips, chest, head; bool seated = false; };
enum Place : int { kAir = 0, kOther, kArm, kHip, kBelly, kChin, kThigh, kPlaces };
struct Where { float w[kPlaces]{}; glm::vec3 to{ 0.0f }; };      // how much it is at each (together 1), and what it lies on (a direction: where the palm belongs)

inline Where where(const Body& b, int s) {
    const int o = 1 - s; const float sx = s ? 1.0f : -1.0f; const glm::vec3 h = b.hand[s]; Where r; glm::vec3 at[kPlaces]{}; float left = 1.0f;
    const auto take = [&](Place p, float w, glm::vec3 to) { w = std::clamp(w, 0.0f, 1.0f) * left; r.w[p] = w; left -= w; at[p] = to; };
    take(kOther, 1.0f - ease(0.095f, 0.165f, glm::length(h - b.hand[o])), b.hand[o]);
    glm::vec3 on_fore, on_up; const float fore = to_line(h, b.elbow[o], b.wrist[o], on_fore), up = to_line(h, b.shoulder[o], b.elbow[o], on_up);
    take(kArm, 1.0f - ease(0.10f, 0.165f, std::min(fore, up)), fore < up ? on_fore : on_up);
    const glm::vec3 chin = b.head + glm::vec3(0.0f, 0.02f, -0.09f);
    take(kChin, 1.0f - ease(0.13f, 0.20f, glm::length(h - chin)), chin);
    if (b.seated) take(kThigh, (1.0f - ease(0.17f, 0.25f, h.y - b.hips.y)) * ease(0.08f, 0.16f, b.hips.z - h.z) * (1.0f - ease(0.24f, 0.36f, std::abs(h.x - b.hips.x))), glm::vec3(h.x, h.y - 0.2f, h.z));
    // (on the hip: beside the pelvis, the elbow standing out from it)
    const float out = sx * (h.x - b.hips.x), wing = std::max(sx * (b.elbow[s].x - h.x), 0.8f * (b.elbow[s].z - h.z));
    take(kHip, ease(0.07f, 0.11f, out) * (1.0f - ease(0.23f, 0.29f, out)) * ease(-0.08f, -0.03f, h.y - b.hips.y) * (1.0f - ease(0.20f, 0.27f, h.y - b.hips.y)) * (1.0f - ease(0.14f, 0.21f, std::abs(h.z - b.hips.z))) * ease(0.05f, 0.11f, wing), b.hips + glm::vec3(0.0f, 0.05f, 0.0f));
    glm::vec3 mid; const float trunk = to_line(h, b.hips, b.chest, mid);
    take(kBelly, (1.0f - ease(0.16f, 0.22f, trunk)) * ease(0.03f, 0.08f, mid.z - h.z), mid);
    r.w[kAir] = left;
    for (int p = 1; p < kPlaces; ++p) if (r.w[p] > 0.0f) { const glm::vec3 d = at[p] - h; const float l = glm::length(d); if (l > 1e-4f) r.to += r.w[p] * d / l; }
    return r;
}

// THE HAND OF SOMEBODY WHO SPEAKS: a new shape with each phrase (0.8 - 1.7 s) - open to the listener, eased, thumb and first finger on a
// fine point, the edge of a flat hand, something round held between the fingers - opened a little further on the stressed words, the
// wrist giving with them; both hands mostly say the same. flex: the wrist toward the palm, aside: toward the little finger (radians).
struct Said { HandPose pose; float flex = 0.0f, aside = 0.0f; };
inline Said talking(uint32_t who, int side, float time) {
    using namespace shapes;
    static constexpr HandPose kCup = { { { 0.24f, 0.42f, 0.24f }, { 0.28f, 0.46f, 0.26f }, { 0.32f, 0.48f, 0.27f }, { 0.34f, 0.46f, 0.26f } }, { 0.14f, 0.0f, 0.10f, 0.20f }, { 0.55f, 0.20f, 0.20f }, {} };
    static constexpr HandPose kTell = { { { 0.10f, 0.20f, 0.12f }, { 0.62f, 0.78f, 0.42f }, { 0.84f, 0.96f, 0.50f }, { 0.90f, 0.94f, 0.48f } }, { 0.05f, 0.0f, 0.02f, 0.04f }, { 0.10f, 0.15f, 0.25f }, { 0.0f, 0.35f, 0.25f, 0.0f } };
    const float span = 0.8f + 0.9f * hand_hash(who, 71u), c = time / span + 5.0f * hand_hash(who, 72u); const uint32_t n = uint32_t(int32_t(std::floor(c))); const float in = c - std::floor(c);
    const auto shape = [&](uint32_t k) {
        const bool alike = hand_hash(who + k * 7919u, 73u) < 0.72f; const float h = hand_hash(who + k * 104729u + (alike ? 0u : uint32_t(side + 1) * 31337u), 74u);
        return h < 0.36f ? mix(kShape[kLoose], kShape[kOpen], 0.75f) : h < 0.56f ? kShape[kLoose] : h < 0.70f ? kShape[kRing] : h < 0.81f ? mix(kShape[kFlat], kShape[kLoose], 0.25f) : h < 0.93f ? kCup : kTell;
    };
    Said r; const float k = ease(0.0f, 0.38f, in); const HandPose a = shape(n - 1u), b = shape(n);
    for (int f = 0; f < 4; ++f) {      // (the little finger first, the first finger last)
        const HandPose m = mix(a, b, ease(0.06f * float(3 - f), 0.36f + 0.06f * float(3 - f), in)); for (int j = 0; j < 3; ++j) r.pose.curl[f][j] = m.curl[f][j]; r.pose.spread[f] = m.spread[f];
    }
    const HandPose m = mix(a, b, k); for (int j = 0; j < 3; ++j) r.pose.thumb[j] = m.thumb[j]; for (int j = 0; j < 4; ++j) r.pose.touch[j] = m.touch[j];
    const float stress = ease(0.30f, 0.50f, in) * (1.0f - ease(0.52f, 0.95f, in)) * (0.4f + 0.6f * hand_hash(who + n, 75u));
    for (int f = 0; f < 4; ++f) { const float own = 0.12f * (hand_hash(who * 5u + uint32_t(f), 76u) - 0.5f) + 0.03f * std::sin(time * 2.1f + 1.7f * float(f)); r.pose.curl[f][0] += own - 0.12f * stress; r.pose.curl[f][1] += 0.8f * own - 0.10f * stress; }
    r.flex = -0.16f * stress + 0.05f * std::sin(time * 1.3f + float(side)); r.aside = 0.06f * std::sin(time * 1.7f + 2.0f * hand_hash(who, 77u));
    return r;
}

// THE HAND THAT LIES ON SOMETHING, by what it is. `idle`: what a hand in the air does (idle_hand), a little of which stays in each
inline HandPose resting(Place p, uint32_t who, int side, float time, const HandPose& idle) {
    using namespace shapes;
    static constexpr HandPose kRound = { { { 0.46f, 0.52f, 0.30f }, { 0.52f, 0.58f, 0.32f }, { 0.58f, 0.62f, 0.34f }, { 0.60f, 0.60f, 0.32f } }, { 0.05f, 0.0f, 0.04f, 0.09f }, { 0.45f, 0.20f, 0.25f }, {} };                          // round an arm
    static constexpr HandPose kHold = { { { 0.62f, 0.74f, 0.38f }, { 0.68f, 0.80f, 0.40f }, { 0.72f, 0.82f, 0.42f }, { 0.74f, 0.78f, 0.40f } }, { 0.02f, 0.0f, 0.02f, 0.04f }, { 0.50f, 0.25f, 0.25f }, {} };                          // round the other hand
    static constexpr HandPose kWaist = { { { 0.30f, 0.26f, 0.14f }, { 0.34f, 0.32f, 0.18f }, { 0.42f, 0.40f, 0.22f }, { 0.48f, 0.44f, 0.24f } }, { 0.10f, 0.0f, 0.06f, 0.14f }, { -0.25f, 0.05f, 0.10f }, {} };                        // on the hip, the thumb behind
    static constexpr HandPose kThink = { { { 0.12f, 0.22f, 0.14f }, { 0.86f, 1.10f, 0.58f }, { 1.02f, 1.18f, 0.62f }, { 1.08f, 1.14f, 0.60f } }, { 0.03f, 0.0f, 0.0f, 0.0f }, { 0.12f, 0.12f, 0.20f }, { 0.0f, 0.35f, 0.30f, 0.0f } };      // at the chin, the first finger along it
    const uint32_t key = who * 2u + uint32_t(side); const float span = 6.0f + 5.0f * hand_hash(key, 81u), c = time / span + 3.0f * hand_hash(key, 82u); const uint32_t n = uint32_t(int32_t(std::floor(c))); const float in = (c - std::floor(c)) * span;
    const float now = ease(1.0f, 1.4f, in) * (1.0f - ease(3.2f, 3.7f, in)) * (hand_hash(key + n * 7919u, 83u) < 0.38f ? 1.0f : 0.0f);      // (now and then the fingers do something there)
    HandPose r;
    switch (p) {
    case kOther: r = mix(kHold, idle, 0.12f); if (side) { r.thumb[0] += 0.22f * now * std::sin(in * 4.2f); r.thumb[1] += 0.12f * now * std::cos(in * 4.2f); } break;      // (one thumb over the other hand)
    case kArm: r = mix(kRound, idle, 0.15f); for (int f = 0; f < 4; ++f) { const float x = in * 1.9f + 0.16f * float(f), u = x - std::floor(x); r.curl[f][0] -= now * 0.20f * std::exp(-30.0f * (u - 0.4f) * (u - 0.4f)); } break;      // (the fingers tap on the sleeve)
    case kHip: r = mix(kWaist, idle, 0.18f); break;
    case kBelly: r = mix(kShape[kFlat], idle, 0.30f); for (int f = 0; f < 4; ++f) r.curl[f][1] += 0.10f; break;
    case kChin: r = mix(kThink, idle, 0.10f); r.curl[0][1] += 0.14f * now * std::sin(in * 3.1f); break;
    case kThigh: r = lying_hand(who, side, time); for (int f = 0; f < 4; ++f) { const float x = in * 2.1f + 0.14f * float(f), u = x - std::floor(x); r.curl[f][0] -= now * 0.22f * std::exp(-30.0f * (u - 0.4f) * (u - 0.4f)); } break;
    default: r = idle;
    }
    return r;
}
// the whole of it: `say` 0 .. 1 how much its owner speaks. A hand that hangs beside the leg says little.
inline Said hand(const Body& b, const Where& at, uint32_t who, int side, float time, float say, const HandPose& idle) {
    Said r; r.pose = idle;
    const float raised = ease(-0.04f, 0.12f, b.hand[side].y - b.hips.y) * std::clamp(say, 0.0f, 1.0f);
    if (raised > 1e-3f) { const Said s = talking(who, side, time); r.pose = mix(idle, s.pose, raised); r.flex = raised * s.flex; r.aside = raised * s.aside; }
    float sum = at.w[kAir]; r.flex *= sum; r.aside *= sum;
    for (int p = 1; p < kPlaces; ++p) if (at.w[p] > 1e-3f) { sum += at.w[p]; r.pose = mix(r.pose, resting(Place(p), who, side, time, idle), at.w[p] / std::max(sum, 1e-3f)); }
    return r;
}
}  // namespace vibe::anim::sense
