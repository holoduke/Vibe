#pragma once
// THE MOTION HARNESS (2026-12-12, agent "gait2"; the owner, playing d17a7e77: the player's animations are "still wonkey" -
// the stills stand upright since c23fe74c, the trouble is in the MOTION). Drives the real runtime path without the game:
// the player's capsule (game::update_player at the game's 120 Hz), the third-person body frame as tps.cpp makes it (the
// body springs after the aim - or its travel, not aiming -, the feet 0.11 m behind the eye), the drawn body's human pace
// and soft sync (pace_sync.h, as player_body.cpp), and CharacterAnimator (matcher, inertialiser, warps, foot lock) at
// 60 Hz - with scripted stick input - and measures it with gait_meter.h (the animation lab's gait_metrics.h) (foot slide, hips sway, matcher switches and
// mirror flips, pops) plus the share of frames the MotionBricks policy (mbricks_policy.h, selective) would take.
//
// vibe_animgait `motion` prints the table and draws frame strips; tests/anim/test_gait.cpp ([gait]) holds bounds.
// VIBE_GAIT_TRACE=<scenario|*>: every frame of a run on stdout (clip, switch, locks, lag, leg extension, warps).
#include "anim/character_animator.h"
#include "anim/gait_meter.h"
#include "anim/pace_sync.h"
#include "anim/player_tuning.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace vibe::anim::gait {

struct Keys {                        // what the player does at a moment
    float ax = 0.0f, ay = 0.0f;      // the stick (x right, y forward; keys = 1)
    bool  sprint = false, aiming = false;
    float view_yaw = 0.0f;           // radians (the mouse)
    float view_pitch = 0.f;
    bool  stick = false;             // pushed on a controller's stick (the lab's scripts), not with the keys
    bool  crouch = false;
};

struct Scenario {
    std::string name;                // (lab_<name>: the animation lab's own script - game/animlab_script.h - on flat ground)
    float preroll;                   // seconds run before measuring (the input of t = 0 held from the start)
    float seconds;                   // measured
    float slope_deg;                 // the ground rises ahead along -z
    std::function<Keys(float)> keys; // t from the start of the measured part (0 in the preroll)
    // (2026-12-12, "gait3") ON THE LAB'S FLOOR (game/animlab_layout.h): its boxes are the capsule's world (the stairs by the
    // controller's own step-up), its sloping pads are floors as game_loop.cpp makes them (snap up, sticky down), the feet
    // drawn from the eye's step-smoothed height, the animator's ground the lab's floor_at - the ramps and stairs offline
    bool  lab_floor = false;
    glm::vec2 start{0.0f};           // where it starts (lab: the scenario's spot)
    float yaw0 = 0.0f;               // the spot's yaw: the keys' view_yaw is from it
    // (2026-12-13, "falls") A LEDGE: a box this high under the start, its edge 3 m ahead (a kerb, a rock's edge) - walked off with
    // the controller's own step-down (0.45 m) and fall; and a grounded flag that drops for `flicker` frames every half second
    float ledge = 0.0f;
    float riser = 0.f;
    int   flicker = 0;
    // (2026-12-14, "hills": "when running on steep hills the character is constantly falling") A HILLSIDE as the game's terrain:
    // slope_deg with ripples (the local slope swings about 20 degrees either way), the capsule kept on it by game_loop.cpp's
    // terrain rule (snapped up; held down - the sticky snap - within kStepDown 0.45 m while walkable, steeper than 56 degrees not)
    bool  hill = false;
    float hill_ripple = 0.25f;            // ("hills2") metres: the bumps' height (4 m long) - 0.10 on the 20 - 40 degree hills (an ordinary hillside, +-9 degrees), 0.25 on the 50 / 60 ones (past the walkable limit in places)
    // (2026-12-13, "scenewalk") A STORY SCENE'S WALK: no controller - the body is put along a straight line at this speed (m/s), its
    // facing the line's, the velocity and the wish along it, as story.cpp / player_body.cpp hand a scene's `act t walk` to the animator
    float scene_speed = 0.0f;
    bool  scene_face_travel = false;      // (the body turns to its travel - third person, not aiming)
    float scene_view_rate = 0.0f;         // (the player's own view turning meanwhile, rad/s - the film camera)
    float scene_ground_below = 0.0f;      // (the ground the animator is given this far under the feet - in the game a scene's floor not in the ground probe: 0.66 m)
    bool  scene_empty_hands = false;      // (nothing held - as the scene draws him; else the rifle, as his game holds it)
    bool  scene_turn = false;             // ("lean") the story session's plaza walk: off at 1.7 m/s, turned 105 degrees slowing to a stop, off again to 2.2 m/s
    int   scene_step = 0;                 // ("sceneturn") 1 a 90-degree turn in place (1 s); 2 a 0.7 m step aside with a 90-degree turn as step_out played it (facing the way, then the place, the feet told forward); 3 the same as it plays now (one turn, the real way)
    bool  scene_ride = false;             // ("lean") walked, then carried 40 m in a clip (the bus: seated, standing up), then walked again - the plaza lean
};

const std::vector<Scenario>& scenarios();
const Scenario* find_scenario(const std::string& name);

struct Frame {                                           // one drawn moment (strips)
    std::vector<glm::vec3> model;                        // joint positions, model space
    glm::vec3 feet{0.0f};                                // world
    float yaw = 0.0f;
    bool  mirrored = false, switched = false;
    bool contact[2]{}, locked[2]{}, pivot = false;
    std::vector<glm::mat4> skin; // optional palette, followed by the held prop
    float ground[2]{}, angular_pop = 0.f;
    float moving_aim[2]{};
    int   clip = -1; float clip_time = 0.0f;              // (AnimDebug: the clip playing and its time)
    float base_weight = 0.0f;                             // (Options::base_pose: the weight of the pose it gave, 0 = the matcher's)
};

// What Options::base_pose is given each frame, before the animator's update: this frame's input, the model matrices
// the animator showed last frame, the body's frame (rigid x Player::kBodyScale, as net::player_body_frame makes it),
// whether the policy lets the model in (Options::base_mode), and the ground under a target.
struct BaseTick {
    const CharacterAnimationInput& in;
    std::span<const glm::mat4> shown;
    glm::mat4 world_from_model{1.0f};
    bool allowed = false;
    float (*ground)(void* user, float x, float z, float reach_up) = nullptr;
    void* ground_user = nullptr;
};

struct Options {
    ClipId preview_action = kNoClip;
    bool raw_action = false;
    bool export_skin = false;
    bool walk_contact = true;
    MatcherParams* matcher = nullptr;                    // (a tuning to try in place of the animator's own)
    float inertial_halflife = -1.0f;
    bool  face_travel = true;                            // tps.cpp: the body turns to its travel unless aiming (false: third_person_strafe)
    bool  pace = false;                                  // pace_sync.h: the drawn root's human pace and soft sync (settings tps_pace, off)
    bool  pace_sync = true;                              // ... and the drawn root follows its own pace (false: the request only)
    PaceParams pace_params{};
    bool  slow_push = true;                              // the prediction's slow-pace push (AnimTuning::predict_slow_push)
    bool  stick_moves = true;                            // player_body.cpp tells the animation the stick's pace (false: b5754cf8 - the keys' full pace)
    bool  walk_band = true;                              // player_body.cpp: the player's walk band (anim/player_tuning.h), not aiming
    bool  player_tuning = true;                          // ... and the rest of anim/player_tuning.h (false: the shared defaults)
    bool player_layers = false;     // the weight shifts, the hill's lean and the sprint carry of the game's own player (CharacterAnimationInput::player_motion)
    std::vector<std::pair<std::string, float>> tune;     // AnimTuning switches by name (gait_harness.cpp apply_tune)
    // A base pose made elsewhere (MotionBricks: tools/anim/gait_report.cpp --mbricks; anim/mbricks_hook.h), as
    // mbricks_player.cpp hands the player's to the animator. Empty: the matcher alone, and the policy only counted.
    std::function<const BaseOverride*(const BaseTick&)> base_pose;
    int   base_mode = 1;                                 // anim/mbricks_policy.h Mode: 1 selective (the game's default), 2 every move on foot
};

Metrics run(const AnimationSet& set, const Scenario& sc, std::vector<Frame>* frames = nullptr, const Options& opt = {});

}  // namespace vibe::anim::gait
