#pragma once
// PRESSING A BUTTON WITH ONE FINGER (2026-12-13, agent "press"; the story's `act t press <button anchor> [<s>]`: game/story_seq.h
// press_at, the tower's button anchors: engine/tower.h). Standing, the near hand comes up with the index finger out (the
// animator's hold layer, CharacterAnimationInput::hold_point: the other fingers and the thumb curled), the fingertip comes to
// the button along its normal from kOut in front of it, rests on it kHold seconds, goes back out and the arm lets go.
// The button is pressed (it lights, the lift answers) at the CONTACT: contact_u. Model space of the body (+x right, +y up,
// -z forward, the model's units), as engine/carry_bag.h.
#include "anim/character_animator.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::press {

constexpr float kTime = 0.9f;          // the whole press (s), when the act gives no seconds
constexpr float kHold = 0.15f;         // the fingertip on the button (s)
constexpr float kOut = 0.10f;          // the fingertip comes in from this far in front of the face (m)
constexpr float kPad = 0.006f;         // the tip joint stays this far off the face (the finger's pad)
constexpr float kIn = 0.42f;           // the share of the press at which the tip reaches the face

inline float smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// When the tip is on the face: [contact_u, release_u] of the press (0 .. 1) for a press of `secs` seconds.
inline float contact_u(float secs) { (void)secs; return kIn; }
inline float release_u(float secs) { return std::min(kIn + kHold / std::max(secs, 0.3f), 0.8f); }
// The tip's distance in front of the face at u.
inline float out_at(float u, float secs) {
    const float r = release_u(secs);
    if (u < kIn) return kOut * (1.0f - smooth(0.12f, kIn, u));
    if (u <= r) return 0.0f;
    return kOut * smooth(r, r + 0.15f, u);
}
// The arm holds (the hold layer's want) until shortly after the tip left the face.
inline bool held_at(float u, float secs) { return u < release_u(secs) + 0.12f; }
// The near hand: 1 right, 0 left (the button's side of the body).
inline int side_of(glm::vec3 button) { return button.x >= 0.0f ? 1 : 0; }

// Into the animator's input: button and n (its face's outward normal) in model space, u the press's share.
inline void apply(anim::CharacterAnimationInput& in, glm::vec3 button, glm::vec3 n, float u, float secs) {
    if (u < 0.0f || u > 1.0f) return;
    n = glm::length(n) > 1e-4f ? glm::normalize(n) : glm::vec3(0.0f, 0.0f, 1.0f);
    const int s = side_of(button);
    const float sx = s == 1 ? 1.0f : -1.0f;
    const glm::vec3 shoulder(sx * 0.18f, 1.42f, 0.0f);
    in.hold_point[s] = true;                                        // (all the press long: the hand lets go pointing)
    in.hold_grip[s] = button + n * (kPad + out_at(u, secs));
    const glm::vec3 reach = in.hold_grip[s] - shoulder;
    glm::vec3 f = -n + (glm::length(reach) > 1e-4f ? glm::normalize(reach) : -n);      // (the finger into the face, a little along the arm)
    f = glm::length(f) > 1e-4f ? glm::normalize(f) : -n;
    glm::vec3 p = glm::vec3(-sx * 0.5f, -1.0f, 0.0f);                // (the palm down and in)
    p = p - f * glm::dot(p, f);
    in.hold_fingers[s] = f;
    in.hold_palm[s] = glm::length(p) > 1e-4f ? glm::normalize(p) : glm::vec3(0.0f, -1.0f, 0.0f);
    in.hold_curl[s] = 1.0f;
    if (held_at(u, secs)) { in.hold_hands = uint8_t(in.hold_hands | (1u << s)); in.hold_halflife = 0.07f; }
    in.velocity = in.desired_velocity = glm::vec3(0.0f);
}

}  // namespace vibe::press
