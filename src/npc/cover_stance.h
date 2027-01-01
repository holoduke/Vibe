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

namespace vibe::npc::combat {

enum class Stance : uint8_t {
    None = 0,      // upright
    Over,          // half crouched: over a bonnet, a low wall; in the open, making himself small; running, bent over
    OverHigh,      // knees bent: over something chest high
    Left, Right,   // beside a wall or a trunk: the trunk leans out that way when he aims
    LowLeft, LowRight,      // crouched at a corner, leaning out past it
    Blind          // down behind something low, the pistol held up over it: pinned, he fires without looking
};

// What the body does: how far it crouches (0 upright .. 1 a player's deep crouch), how much lower still (m), how far the trunk leans
// over (radians, + to his right).
// `lift`, `back`: the gun's place over and toward him from where it would be before his eyes (m).
struct Hold { float crouch = 0.0f, deep = 0.0f, lean = 0.0f, lift = 0.0f, back = 0.0f; };

constexpr float kLean = 0.44f;            // radians
constexpr float kLeanReach = 0.60f;       // m from the hips to the eye: what the lean moves
// How far the eye is moved sideways by it.
constexpr float kLeanOut = 0.25f;

inline Hold hold_of(Stance s, bool down, bool aims, bool runs) {
    if (runs) return { s == Stance::None ? 0.0f : 0.30f, 0.0f, 0.0f };
    if (s == Stance::Blind) return { 1.0f, 0.10f, 0.0f, aims ? 0.40f : 0.0f, aims ? 0.14f : 0.0f };
    if (down) return { 1.0f, 0.14f, 0.0f };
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
inline Hold ducked(Hold h) { h.crouch = std::min(1.0f, h.crouch + 0.34f); h.deep += 0.05f; return h; }
// How near a shot from `o` along the unit `d` comes to `eye` (m); -1: it was fired from beside him, or away from him.
inline float passes_by(glm::vec3 o, glm::vec3 d, glm::vec3 eye) {
    const float t = glm::dot(eye - o, d);
    return t < 1.5f || t > 150.0f ? -1.0f : glm::length(o + d * t - eye);
}
// How high his eye is then (m; 1.6 upright): what the fight looks along before he takes a place.
inline float eye_of(Stance s) { const Hold h = hold_of(s, false, true, false); return 1.58f - 0.56f * h.crouch - h.deep; }
// The one that looks over something that high.
inline Stance over(float top) { return top <= 1.06f ? Stance::Over : top <= 1.24f ? Stance::OverHigh : Stance::None; }

}  // namespace vibe::npc::combat
