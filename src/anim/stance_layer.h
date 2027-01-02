#pragma once
// SOMEBODY WHO STANDS, IN TIME (2027-01-01): the animator's part of anim/stance.h. A posture is a pose; people get from one to the next by
// STEPPING: the weight goes over one leg, the other foot is lifted to its new place, the weight comes to where it will rest, and only then
// the second foot, if it has to move at all; meanwhile the arms go their way round the body, and the head comes last. Then half a minute of
// standing: the body sways a few millimetres over the feet, which stay where they are, and the hands stay on what they lie on.
#include "anim/stance.h"

namespace vibe::anim::stance {

struct Step { bool on = false; float at = 0.0f, takes = 0.4f, lift = 0.0f; };

// A change from one pose to another: when each foot goes, where the hips are, how far each arm is.
struct Change {
    Posed from, to;
    glm::quat from_r{1.0f, 0.0f, 0.0f, 0.0f}, to_r{1.0f, 0.0f, 0.0f, 0.0f};      // the hips' turn
    glm::vec3 over{0.0f};                        // the hips' place over the leg that stands while the first foot steps
    float     over_at = 0.0f, over_till = 0.0f;  // seconds: there, and away again
    Step      foot[2];
    float     arm_at[2] = { 0.0f, 0.0f }, arm_takes[2] = { 1.0f, 1.0f }, wide[2] = { 0.0f, 0.0f };      // (wide: the elbow further out on its way, radians)
    float     legs_take = 0.0f, takes = 0.0f;    // seconds: the legs and the trunk; all of it
    void plan(const Body& b, uint32_t who);      // from `from` and `to` (whose place is moved so that the foot that stands first can stay)
    // The pose `t` seconds into it. `sway`: the hips' drift (model space, metres).
    void at(const Body& b, float t, glm::vec3 sway, std::vector<Transform>& out) const;
    float arm(int side, float t) const;          // 0 .. 1
    float feet_up(int side, float t) const;      // metres off the ground (tests)
};

struct Layer {
    const Stance* row = nullptr; bool left = false; uint32_t who = 0; const glm::vec3* rest = nullptr;
    const void* flesh = nullptr; const void* hull = nullptr;      // (what his hands were laid on)
    Change c;
    float  t = 0.0f;                             // seconds since it began
    bool   on = false;
    float  legs = 0.0f, arms = 0.0f, style = 0.0f;      // how much of the legs / arms is his own body's already (player_body.cpp), and of his habits he has given up (posture_layer)
    float  guard = 1.0f;                         // the limb guard's share (an arm on its way)
    HandPose shown[2]{}; HandPose from[2]{}; bool had = false;
    struct Grip { Anchor to = Anchor::None; glm::mat4 at{1.0f}; float w = 0.0f; } now[2], old[2];
    ClipId clip = kNoClip; float clip_t = 0.0f;
    std::vector<Transform> goal;
};

glm::vec3 sway_of(uint32_t who, float time);

}  // namespace vibe::anim::stance
