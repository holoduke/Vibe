#pragma once
// Third person (tps.cpp): its state.
//
// Private to tps.cpp - vk_engine.h only knows the name of this struct and holds a pointer to it
// (tps_). Made on first use, freed by tps_destroy() (destroy_player_body).

#include "engine/vk_engine.h"
#include "anim/jump_pose.h"
#include "engine/body_drive.h"
#include "game/parachute_cloth.h"

namespace vibe {

struct VulkanEngine::TpsState {
    // Local to the player. The render rig and animation read the same
    // suspension and brake positions as the fixed step.
    game::parachute::Flight chute;
    game::parachute::Canopy canopy;
    bool can_deploy = false;
    float chute_height = 0.f;
    bool      prev_key = false, prev_shoulder = false;   // T and the shoulder key, last frame (edges)
    bool      on = false;                 // this frame's camera is the one behind the body
    glm::vec3 cam{0.0f};                  // where the camera is
    glm::vec3 eye{0.0f};                  // the player's own eye it was placed from
    float     dist = -1.0f;               // the camera's distance behind the shoulder, eased (-1: not yet placed)
    float     shoulder_room = -1.f, corner_room = -1.f;
    float     side = 1.0f;                // +1 over the right shoulder, -1 over the left, eased between
    float     ads = 0.0f;                 // aiming down the sights, 0..1 eased: the camera comes in closer
    // where the crosshair is: the first thing the ray from the camera meets beyond the body
    glm::vec3 aim_point{0.0f};
    // ... and as the body aims at it: the same ray, its depth eased (log of the distance, a
    // critically damped spring) so a jump of the distance - past a wall's edge - is no pop
    glm::vec3 aim_smooth{0.0f};
    float     depth_log = 0.0f, depth_v = 0.0f;
    bool      depth_set = false;
    // A LANDING (2026-12-25; the owner: "fall over etc. i find it a bit jerky"): the camera fell with him at 12 m/s and stood still in one
    // tick. It keeps part of that speed now and is taken back by a critically damped spring - it sinks 10 to 20 cm and comes up.
    float     land_off = 0.0f, land_v = 0.0f, air_v = 0.0f;
    anim::jump::State jump;               // (a jump: the drawn body comes after the capsule, and the camera goes with the body - anim/jump_pose.h)
    bool      was_air = false;
    // the aim's angles, which way the hips face, how far the body is on the aim, a fresh shot: engine/body_drive.h Facing -
    // the rule every other player's copy of this body runs too (net_anim.h remote_body_input)
    body_drive::Facing f;
    body_drive::Aim look;            // (this frame's: where the head looks - tps_head_look)
    // VIBE_TEST_TPS_AIM=<pitch>,<yaw> (degrees): the view held there, the hips on the starting yaw, aiming
    bool      test_aim = false;
    float     test_pitch = 0.0f, test_yaw = 0.0f, test_base = 0.0f;
    bool      test_up = true;             // ... aiming (right mouse); false: the same view at the hip
    std::string test_orbit;               // VIBE_TEST_STAGES: this stage's VIBE_TEST_TPS_ORBIT (empty: the hook's own, if any)
    // the body as it is drawn: another player's draw path (draw_viewmodel with mp_->draw), our own palette
    MpAvatar  av;
    glm::mat4 prev_model{1.0f};
    bool      have_prev = false;
    bool      body_ok = false;            // av was filled this frame
};

} // namespace vibe
