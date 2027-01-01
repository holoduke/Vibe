#pragma once
// HOW SOMEBODY IN A FIGHT HOLDS HIMSELF (2027-01-01, the owner: "improve shootout animations ... from hiding to shooting"). Until then
// he crouched or he stood upright: behind a car he rose to his full height to fire and stood there. Now the fight (combat_ai.h)
// says which of these it is, and the renderer makes the pose of it (npc_world.cpp, CharacterAnimationInput::lean).
//
// It travels in View::mood beside the mood - the manner's three bits, which a fighter had no use for -, so every machine shows it.
// Mood::Hide: he is down behind his cover; else he is up, and this is how.
#include <algorithm>
#include <cstdint>

#include <glm/glm.hpp>

#include "anim/kneel.h"

namespace vibe::npc::combat {

enum class Stance : uint8_t {
    None = 0,      // upright
    Over,          // on one knee: over a bonnet, a low wall; in the open, making himself small; running, bent over
    OverHigh,      // knees bent: over something chest high
    Left, Right,   // beside a wall or a trunk: the trunk leans out that way when he aims
    LowLeft, LowRight,      // on one knee at a corner, leaning out past it
    Blind          // down behind something low, the pistol held up over it: pinned, he fires without looking
};

// What the body does: how far it crouches (0 upright .. 1 a player's deep crouch), how much lower still (m), how far the trunk leans
// over (radians, + to his right).
// `lift`, `back`: the gun's place over and toward him from where it would be before his eyes (m). `stoop`: the trunk bent forward from
// the hips (radians).
// `kneel`: on one knee (anim/kneel.h), `low` 0 upright on it .. 1 sat back on the heel, the eye `ahead` of his place (m).
struct Hold { float crouch = 0.0f, deep = 0.0f, lean = 0.0f, lift = 0.0f, back = 0.0f, stoop = 0.0f; bool kneel = false; float low = 0.0f, ahead = 0.0f; };

constexpr float kLean = 0.44f;            // radians
constexpr float kLeanReach = 0.60f;       // m from the hips to the eye: what the lean moves
// How far the eye is moved sideways by it.
constexpr float kLeanOut = 0.25f;

// ON ONE KNEE (2027-01-01, the owner: "use real video for reference"): who stays low stays there on a knee, as everybody filmed does -
// until then he squatted on his toes and rose into a half squat to fire. The eye is where that puts it.
constexpr float kEyeUp = 1.58f;           // m, upright
inline Hold kneeling(float low, float stoop, float lean = 0.0f, float lift = 0.0f, float back = 0.0f) {
    const anim::kneel::Eye e = anim::kneel::eye(low, stoop);
    return { 0.0f, kEyeUp - e.up, lean, lift, back, stoop, true, low, e.ahead };
}
// `still`: he stands where he is (else he steps, crouched as far as the stance says).
inline Hold hold_of(Stance s, bool down, bool aims, bool runs, bool still = true) {
    // (A RUN IS A RUN, 2027-01-01, the owner: "running from one car to the other is weird ... the legs are flying": crouched at 0.30, and at
    //  0.64 when a shot passed him, he was given the sneaking steps at 4.8 m/s - a lunge with both feet in the air under an upright back.
    //  Somebody who runs for cover keeps his hips nearly as high as ever and bends at the waist.)
    if (runs) return s == Stance::None ? Hold{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.12f } : Hold{ 0.02f, 0.0f, 0.0f, 0.0f, 0.0f, 0.40f };
    if (still) {
        if (s == Stance::Blind) return kneeling(0.95f, 0.30f, 0.0f, aims ? 0.40f : 0.0f, aims ? 0.14f : 0.0f);
        if (down) return kneeling(1.0f, 0.62f);      // (his back round, the head between the shoulders)
        if (s == Stance::Over) return kneeling(0.0f, 0.14f);
        if (s == Stance::LowLeft || s == Stance::LowRight) return kneeling(0.12f, 0.16f, !aims ? 0.0f : s == Stance::LowLeft ? -kLean : kLean);
    }
    if (s == Stance::Blind) return { 1.0f, 0.10f, 0.0f, aims ? 0.40f : 0.0f, aims ? 0.14f : 0.0f, 0.12f };
    if (down) return { 1.0f, 0.14f, 0.0f, 0.0f, 0.0f, 0.26f };      // (his back round, the head between the shoulders)
    const float out = aims ? kLean : 0.0f;
    switch (s) {
        case Stance::Over:     return { 0.55f, 0.0f, 0.0f };
        case Stance::OverHigh: return { 0.28f, 0.0f, 0.0f };
        case Stance::Left:     return { 0.10f, 0.0f, -out };
        case Stance::Right:    return { 0.10f, 0.0f, out };
        case Stance::LowLeft:  return { 0.85f, 0.0f, -out };
        case Stance::LowRight: return { 0.85f, 0.0f, out };
        default: return {};
    }
}
// A ROUND PAST HIS HEAD: he starts and ducks for a moment, whatever he was doing.
constexpr float kDuckNear = 0.9f;         // m from the eye
constexpr float kDuckFor = 0.45f;         // s
inline Hold ducked(Hold h, bool runs = false) {
    if (runs) { h.stoop += 0.20f; return h; }      // (on the run only the trunk goes down)
    if (h.kneel) { const Hold d = kneeling(std::min(1.0f, h.low + 0.55f), h.stoop + 0.22f, h.lean, h.lift, h.back); return d; }
    h.crouch = std::min(1.0f, h.crouch + 0.34f); h.deep += 0.05f; h.stoop += 0.10f;
    return h;
}
// How near a shot from `o` along the unit `d` comes to `eye` (m); -1: it was fired from beside him, or away from him.
inline float passes_by(glm::vec3 o, glm::vec3 d, glm::vec3 eye) {
    const float t = glm::dot(eye - o, d);
    return t < 1.5f || t > 150.0f ? -1.0f : glm::length(o + d * t - eye);
}
// How high his eye is then (m; 1.6 upright): what the fight looks along before he takes a place.
inline float eye_of(Stance s) { const Hold h = hold_of(s, false, true, false); return kEyeUp - 0.56f * h.crouch - h.deep; }
// The one that looks over something that high.
inline Stance over(float top) { return top <= 1.00f ? Stance::Over : top <= 1.24f ? Stance::OverHigh : Stance::None; }

}  // namespace vibe::npc::combat
