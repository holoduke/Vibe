#pragma once
// CARRYING A BAG IN ONE HAND (2026-12-13, agent "duffel"; the story's `act t carry duffel` / `put_down` / `pick_up`:
// game/story_seq.h carry_at). The duffel (tools/props/make_duffel.py -> assets/props/duffel/: its origin on the floor under
// its middle, x along it, y up, its handles' grip 0.415 m up) hangs from the RIGHT hand: the arm nearly straight down at the
// side, a little out from the thigh, the palm towards the leg, the fingers down round the handles - the animator's hold layer
// (anim/hold_layer.cpp) takes the arm there after everything else, so the walk's legs and the free arm's swing stay the
// walk's. The trunk leans kLean away from the weight (CharacterAnimationInput::hold_lean). Putting it down: the knees bend
// (the crouch, deeper than the clips by the eye's drop), the grip goes to the floor spot, the hand lets go, he straightens.
// The bag is drawn from the posed hand while held (story.cpp story_body_after_pose), at its spot when set down.
// All model space of the body (+x right, +y up, -z forward, the model's units).
#include "anim/character_animator.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::carry_bag {

constexpr glm::vec3 kGrip{ 0.0f, 0.415f, 0.0f };     // the handles' grip in the bag's frame (duffel.txt `grip`)
constexpr float kLean = 0.05f;                        // radians the trunk leans away (about 2.9 degrees)
constexpr float kOut = 0.17f;                         // the wrist this far out to the side of the shoulder (clear of the thigh)
constexpr float kReach = 0.93f;                       // shoulder to wrist: this share of the arm (the elbow a touch bent)
constexpr float kCrouch = 0.45f;                      // bent fully: the crouch input (under 0.5: the standing takes, see apply)
constexpr float kDrop = 0.80f;                       // bent fully: the eye this much lower than standing (the hips follow)

struct Hold { glm::vec3 grip{0.0f}, fingers{0.0f, -1.0f, 0.0f}, palm{-1.0f, 0.0f, 0.0f}; };

inline float smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// Where the palm's middle is for a wrist (the hold layer's own rule, anim/hold_layer.cpp: the wrist a palm's length back
// along the fingers and off the surface).
inline glm::vec3 grip_of_wrist(glm::vec3 wrist, const Hold& h, float palm_len) { return wrist + h.fingers * (palm_len * 0.80f) + h.palm * 0.028f; }
inline glm::vec3 wrist_of_grip(glm::vec3 grip, const Hold& h, float palm_len) { return grip - h.fingers * (palm_len * 0.80f) - h.palm * 0.028f; }

// The right hand at the side with the bag: from this body's own rest skeleton (its shoulder and arm's length).
inline Hold side_hold(const anim::AnimationSet& set) {
    Hold h;
    h.fingers = glm::normalize(glm::vec3(-0.12f, -1.0f, -0.10f));
    h.palm = glm::normalize(glm::vec3(-1.0f, 0.0f, 0.0f) - h.fingers * glm::dot(glm::vec3(-1.0f, 0.0f, 0.0f), h.fingers));
    const anim::IAnimationRuntime& rt = *set.runtime;
    const int ua = rt.rig()[anim::Role::RightArm], fa = rt.rig()[anim::Role::RightForeArm], hd = rt.rig()[anim::Role::RightHand];
    glm::vec3 sh(0.18f, 1.42f, 0.0f); float L = 0.56f;
    if (ua >= 0 && fa >= 0 && hd >= 0) {
        const auto& rp = rt.skeleton().rest_pos;
        sh = rp[size_t(ua)];
        L = glm::length(rp[size_t(fa)] - sh) + glm::length(rp[size_t(hd)] - rp[size_t(fa)]);
    }
    const float r = kReach * L;
    const glm::vec3 wrist = sh + glm::vec3(kOut, -std::sqrt(std::max(r * r - kOut * kOut - 0.0049f, 0.01f)), -0.07f);
    h.grip = grip_of_wrist(wrist, h, set.hand[1].ok ? set.hand[1].palm : 0.08f);
    return h;
}

// What a put-down or a pick-up does at u (0 .. 1): how far bent (0 standing .. 1 down), how far the grip is from the carry
// (0) to the floor spot (1), whether the hand holds the bag.
struct Motion { float bend = 0.0f, reach = 0.0f; bool held = true; };
inline Motion put_down(float u) {
    Motion m;
    m.bend = smooth(0.0f, 0.42f, u) * (1.0f - smooth(0.62f, 1.0f, u));
    m.reach = smooth(0.08f, 0.45f, u);
    m.held = u < 0.55f;
    return m;
}
inline Motion pick_up(float u) {
    Motion m;
    m.bend = smooth(0.0f, 0.40f, u) * (1.0f - smooth(0.55f, 1.0f, u));
    m.reach = 1.0f - smooth(0.50f, 0.92f, u);
    m.held = true;                   // (the hand goes to the bag from the start; it is the bag's from `attached`)
    return m;
}
inline bool attached_pick(float u) { return u >= 0.45f; }

// Into the animator's input: the hand on the grip (between the carry and floor_grip by the motion's reach), the lean, the bend.
inline void apply(anim::CharacterAnimationInput& in, const Hold& carry, glm::vec3 floor_grip, const Motion& m) {
    if (m.held) {
        in.hold_hands = uint8_t(in.hold_hands | 2u);
        in.hold_grip[1] = glm::mix(carry.grip, floor_grip, m.reach);
        in.hold_fingers[1] = carry.fingers;
        in.hold_palm[1] = carry.palm;
        in.hold_curl[1] = 1.0f;
        in.hold_halflife = 0.15f;
        in.hold_lean = kLean * (1.0f - m.reach);      // (+: to his left, away from the right hand's weight)
    }
    if (m.bend > 1e-3f) {
        // (duffel2: never past half a crouch. At crouch > 0.5 the matcher goes to the crouch takes (Crouched_ID); rising,
        //  its search from that crouched pose found the best standing match in a LaFAN run take (lafan_run1_s2_id00) and
        //  held it 2.7 s after he was up - both forearms forward. Below 0.5 it stays on the standing idle; the depth is the
        //  eye's drop - the knees - and the crouch's own forward bend of the back.)
        in.crouch = kCrouch * m.bend;
        in.eye_local.y = std::min(in.eye_local.y, in.stand_eye_height - kDrop * m.bend);
        in.velocity = in.desired_velocity = glm::vec3(0.0f);
    }
}

// The bag's frame in the world: its grip at `grip`, hanging upright, its length along the yaw (0 looks down -z).
inline glm::mat4 bag_frame(glm::vec3 grip, float yaw) {
    const glm::vec3 f(std::sin(yaw), 0.0f, -std::cos(yaw)), up(0.0f, 1.0f, 0.0f), z = glm::cross(f, up);
    return glm::mat4(glm::vec4(f, 0.0f), glm::vec4(up, 0.0f), glm::vec4(z, 0.0f), glm::vec4(grip - kGrip, 1.0f));
}
// ... standing on the floor at `base` (its bottom's middle)
inline glm::mat4 bag_on_floor(glm::vec3 base, float yaw) { return bag_frame(base + kGrip, yaw); }

}  // namespace vibe::carry_bag
