#pragma once
// LIVING HANDS (2026-12-24, the owner: "do finger animation improvements all over the place"). The motion clips come from bodies without
// fingers, so each layer of the animator bent all four alike and left them: everybody on the street had one and the same still hand. Here
// are the shapes a hand takes and what a hand does that has nothing to do: everybody's own way of holding it, another every few
// seconds, never quite still, now and then the thumb rubbing the first finger or the fingers drumming. Plain functions of who and
// when, nothing remembered. Put on by CharacterAnimator (wear_hand, free_hand_at). Tests: tests/anim/test_animator.cpp [hands].
#include "anim/hand_pose.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::anim::shapes {
enum Shape : uint8_t { kLoose = 0, kOpen, kHalf, kFist, kRing, kFlat, kSnapUp, kSnapDown, kRun, kShapes };
//                                index                  middle                 ring                   little                  fanned                         thumb                     what it touches
inline constexpr HandPose kShape[kShapes] = {
    { { { 0.23f, 0.30f, 0.13f }, { 0.30f, 0.44f, 0.15f }, { 0.28f, 0.54f, 0.16f }, { 0.20f, 0.50f, 0.22f } }, { -0.18f, 0.00f, -0.15f, -0.22f }, { 0.14f, 0.14f, 0.15f }, { 0.0f, 0.0f, 0.0f, 0.85f } },      // hanging easy
    { { { 0.02f, 0.14f, 0.08f }, { 0.10f, 0.18f, 0.10f }, { 0.17f, 0.24f, 0.14f }, { 0.14f, 0.22f, 0.12f } }, { -0.04f, 0.00f, -0.05f, -0.04f }, { -0.10f, 0.02f, 0.05f }, { 0.0f, 0.0f, 0.0f, 0.20f } },     // open, fanned a little
    { { { 0.58f, 0.86f, 0.46f }, { 0.72f, 0.98f, 0.52f }, { 0.86f, 1.06f, 0.56f }, { 0.92f, 1.04f, 0.54f } }, { -0.12f, 0.00f, -0.10f, -0.14f }, { 0.10f, 0.20f, 0.30f }, { 0.30f, 0.0f, 0.55f, 0.0f } },      // half closed
    { { { 1.18f, 1.46f, 0.80f }, { 1.28f, 1.52f, 0.84f }, { 1.34f, 1.52f, 0.84f }, { 1.38f, 1.46f, 0.80f } }, { 0.00f, 0.00f, 0.00f, 0.00f }, { 0.10f, 0.20f, 0.60f }, { 0.0f, 0.0f, 1.0f, 0.0f } },      // a fist, the thumb over it
    { { { 0.62f, 0.86f, 0.44f }, { 0.34f, 0.46f, 0.24f }, { 0.20f, 0.32f, 0.18f }, { 0.08f, 0.22f, 0.12f } }, { 0.02f, 0.00f, -0.06f, -0.06f }, { 0.10f, 0.15f, 0.25f }, { 1.0f, 0.0f, 0.0f, 0.0f } },      // thumb to the first finger, the rest open
    { { { 0.06f, 0.10f, 0.05f }, { 0.08f, 0.11f, 0.06f }, { 0.10f, 0.13f, 0.07f }, { 0.12f, 0.15f, 0.08f } }, { -0.16f, 0.00f, -0.13f, -0.20f }, { 0.02f, 0.05f, 0.06f }, { 0.0f, 0.0f, 0.0f, 0.80f } },      // flat, to clap with
    { { { 0.34f, 0.50f, 0.28f }, { 0.62f, 0.72f, 0.36f }, { 1.10f, 1.20f, 0.64f }, { 1.20f, 1.22f, 0.64f } }, { 0.03f, 0.00f, 0.00f, 0.00f }, { 0.10f, 0.15f, 0.25f }, { 0.0f, 1.0f, 0.0f, 0.0f } },      // a snap: the middle finger on the thumb
    { { { 0.28f, 0.44f, 0.24f }, { 1.24f, 1.36f, 0.72f }, { 1.22f, 1.32f, 0.70f }, { 1.28f, 1.28f, 0.68f } }, { 0.06f, 0.00f, 0.00f, 0.00f }, { 0.10f, 0.12f, 0.20f }, { 0.3f, 0.0f, 0.4f, 0.0f } },    // ... and let go into the palm
    { { { 0.38f, 0.74f, 0.36f }, { 0.50f, 0.82f, 0.40f }, { 0.60f, 0.86f, 0.42f }, { 0.66f, 0.84f, 0.40f } }, { -0.13f, 0.00f, -0.11f, -0.16f }, { 0.10f, 0.18f, 0.28f }, { 0.35f, 0.0f, 0.0f, 0.25f } } };      // who runs: loosely round nothing, as if it held an egg
}  // namespace vibe::anim::shapes

namespace vibe::anim {
inline float hand_hash(uint32_t a, uint32_t b) {
    uint32_t x = a * 0x9E3779B1u + b * 0x85EBCA77u + 0x165667B1u;
    x ^= x >> 15; x *= 0x2C1B3C6Du; x ^= x >> 12; x *= 0x297A2D39u; x ^= x >> 15;
    return float(x & 0xFFFFFFu) / float(0x1000000);
}
// A HAND ROUND SOMETHING, closed 0 .. 1: the little finger, with the least to go round, the furthest, the thumb over them once it is shut
inline HandPose closed_hand(float c, float index = 1.0f) {
    static constexpr float kBend[3] = { 1.05f, 1.30f, 0.85f }, kOwn[4] = { 0.90f, 0.99f, 1.06f, 1.12f };
    HandPose p{}; c = std::clamp(c, 0.0f, 1.0f); const float b = 0.35f + 0.65f * c;
    for (int f = 0; f < 4; ++f) { for (int j = 0; j < 3; ++j) p.curl[f][j] = kBend[j] * b * kOwn[f] * (f == 0 ? index : 1.0f); p.spread[f] = f == 1 ? 0.0f : 0.05f * (1.0f - c); }
    const float shut = std::clamp((c - 0.60f) / 0.35f, 0.0f, 1.0f);
    p.thumb[0] = 0.70f * c * (1.0f - 0.7f * shut); p.thumb[1] = 0.30f; p.thumb[2] = 0.45f * c; p.touch[2] = 0.85f * shut * shut * (3.0f - 2.0f * shut);
    return p;
}
// (2026-12-31: at rest these fingers stand 35 degrees off the hand's line already - tests/anim/test_free_arms.cpp - so a bend of 1.1 rad looks like 100 degrees)
// WHAT A HAND DOES THAT HAS NOTHING TO DO. `still`: 1 somebody who stands or sits, 0 somebody walking (no fiddling then)
inline HandPose idle_hand(uint32_t who, int side, float time, float still) {
    using namespace shapes;
    const uint32_t key = who * 2u + uint32_t(side); const float tau = 6.2831853f;
    const float span = 5.0f + 5.0f * hand_hash(key, 1u), c = time / span + 7.0f * hand_hash(key, 2u); const uint32_t slot = uint32_t(int32_t(std::floor(c))); const float in = (c - std::floor(c)) * span;
    const auto smooth = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
    const auto rest = [&](uint32_t s) {      // (between hanging easy and half closed, some a little opened; everybody's own middle)
        // (2026-12-31: whoever walks lets them hang - most were half shut, a street of people with clenched hands; who stands may close them, some more than others)
        const float h = (0.55f * hand_hash(key, 3u) + 0.45f * hand_hash(key + s * 7919u, 4u)) * (0.62f + 0.38f * still), open = 0.22f + 0.13f * (1.0f - still);
        return h < open ? mix(kShape[kLoose], kShape[kOpen], 0.65f * (open - h) / open) : mix(kShape[kLoose], kShape[kHalf], 0.65f * (h - open) / 0.78f);
    };
    HandPose p = mix(rest(slot - 1u), rest(slot), smooth(in / 0.9f));
    for (int f = 0; f < 4; ++f) {      // (each finger its own, and a slow breath through them)
        const float own = 0.16f * (hand_hash(key, 10u + uint32_t(f)) - 0.5f), sway = 0.035f * std::sin(time * (0.7f + 0.25f * hand_hash(key, 20u + uint32_t(f))) + tau * hand_hash(key, 30u + uint32_t(f)));
        p.curl[f][0] += own + sway; p.curl[f][1] += 0.8f * (own + sway); p.curl[f][2] += 0.4f * own;
    }
    const float what = hand_hash(key + slot * 104729u, 5u), at = 1.2f + 1.5f * hand_hash(key + slot * 31u, 6u);
    const float on = still * smooth((in - at) / 0.35f) * (1.0f - smooth((in - at - 1.9f) / 0.4f));
    if (on > 1e-3f && what < 0.13f) {                            // the thumb rubs along the first finger
        HandPose q = kShape[kRing]; for (int f = 1; f < 4; ++f) for (int j = 0; j < 3; ++j) q.curl[f][j] = p.curl[f][j] + 0.10f;
        q.curl[0][1] += 0.16f * std::sin(in * 7.5f); q.curl[0][0] -= 0.06f * std::sin(in * 7.5f);
        p = mix(p, q, on);
    } else if (on > 1e-3f && what < 0.23f) {                     // the fingers drum, the little one first
        for (int f = 0; f < 4; ++f) { const float x = in * 2.3f + 0.15f * float(f), u = x - std::floor(x); p.curl[f][0] += on * (0.24f * std::exp(-9.0f * (u - 0.35f) * (u - 0.35f) * 4.0f) - 0.10f); }
    } else if (on > 1e-3f && what < 0.31f) {                     // stretched, and eased again
        p = mix(p, kShape[kOpen], 0.9f * on * smooth(1.2f - std::abs(in - at - 0.9f)));
    }
    return p;
}
// a hand that lies on something - a knee, a table's top, a bed: long, a little bent, the fingers side by side
inline HandPose lying_hand(uint32_t who, int side, float time) {
    HandPose p = mix(shapes::kShape[shapes::kFlat], idle_hand(who, side, time, 0.6f), 0.38f);
    for (int f = 0; f < 4; ++f) p.curl[f][1] += 0.06f;
    return p;
}
}  // namespace vibe::anim
