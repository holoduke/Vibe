#pragma once
// ON ONE KNEE (2027-01-01, the owner: "really focus on all kinds of animations ... use real video for reference"). Until then somebody
// behind a car squatted on his toes with his knees together, and rose into a half squat to fire. Filmed soldiers and officers go down on
// the knee of the gun's side, the other foot flat in front of them, and fire from there; behind something low they sit back on the heel
// and come up again by the same knee. Measured on film (docs/systems/gameplay.md "Measured on real film"): the trunk 5 - 16 degrees
// forward when they aim, the hips 0.43 of a leg up.
//
// The places of the feet and the knee, the hips over them, and when each part of the way down happens. Model axes: +x his right, +y up,
// -z ahead. CharacterAnimator::kneel_layer puts it on the skeleton (kneel_layer.cpp).
#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>

namespace vibe::anim::kneel {

constexpr float kKneeUp  = 0.062f;      // m: the knee's joint over the ground it stands on
constexpr float kHeelUp  = 0.135f;      // the ankle of the foot behind, on its toes
constexpr float kDown = 0.48f, kUp = 0.52f, kAway = 0.34f;      // seconds: down, up, up into a run
constexpr float kTurn = 0.44f;          // ... round to another way, the feet after each other
constexpr float kTurnAt = 0.50f;        // radians the body may turn over its feet before they follow
constexpr float kMoveAt = 0.17f;        // m ... and be pushed aside

inline float ease(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

inline glm::vec3 knee() { return { 0.105f, kKneeUp, -0.10f }; }
inline glm::vec3 foot_front(float ankle) { return { -0.150f, ankle, -0.47f }; }
inline glm::vec3 foot_back(float shank) { const float h = kHeelUp - kKneeUp; return knee() + glm::vec3(0.015f, h, std::sqrt(std::max(shank * shank - h * h, 0.0f))); }
// How far the thigh over the knee leans back: 0 upright on the knee .. 1 sat back on the heel.
inline float back(float low) { return -0.05f + 0.85f * std::clamp(low, 0.0f, 1.0f); }
// The hip's joint from the knee.
inline glm::vec3 hip(float thigh, float low) { const float b = back(low); return { -0.015f, thigh * std::cos(b), thigh * std::sin(b) }; }

// Going down (u 0 .. 1) the front foot steps first, the other slides back onto its toes while the hips sink; getting up the same back.
struct Parts { float front, rear, hips; };
inline Parts at(float u) { return { ease(u / 0.56f), ease((u - 0.24f) / 0.60f), ease((u - 0.06f) / 0.90f) }; }

// Where his eyes are then: how high, and how far ahead of where he stands (m; a body of the usual size, the trunk bent forward by `stoop`).
struct Eye { float up, ahead; };
inline Eye eye(float low, float stoop) {
    const glm::vec3 h = knee() + hip(0.425f, low);
    return { h.y + 0.085f + 0.60f * std::cos(stoop), -h.z + 0.09f + 0.56f * std::sin(stoop) };
}

}  // namespace vibe::anim::kneel
