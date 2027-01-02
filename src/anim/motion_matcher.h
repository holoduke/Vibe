#pragma once
// Motion matching for grounded locomotion: keeps a play position in the database, advances
// it, and several times a second asks the database for a better frame - one that continues
// the pose the character is in and goes where the controller is about to take it.
//
// The game moves far faster than a person in a capture studio (8 - 12 m/s against 1 - 2), so
// the request is made at the capture's scale: speeds are mapped into the captured range and
// the predicted path is shrunk by the same factor. What is left of the difference is covered
// downstream by playback rate, stride warping and lean (never by distorting the controller).
#include "anim/motion_db.h"
#include "anim/trajectory.h"

namespace vibe::anim {

struct MatcherParams {
    float search_interval = 0.10f;      // seconds between searches while nothing changes
    float change_interval = 0.04f;      // ... when the request changed (new direction, speed, stance)
    float change_speed = 0.35f;         // m/s (capture scale) of request change that counts as "changed"
    float min_switch_interval = 0.07f;  // never switch clips more often than this (no thrashing)
    float keep_ratio = 0.90f;           // stay unless the best cost is below this share of the current one ...
    float keep_margin = 0.02f;          // ... by at least this much
    int   min_hop_frames = 8;           // a jump of fewer frames within the same clip is not worth a transition
    // HYSTERESIS (2026-12-02): a request that has held still for steady_time keeps what plays unless the best is
    // below steady_keep_ratio of it - a steady 1.6 m/s walk hopped between start clips 3.5 times a second
    // (vibe_animbench posture), each hop a small restart of the gait.
    float steady_time = 0.35f;
    float steady_keep_ratio = 0.65f;
    float run_hold_time = 2.25f;       // let short runs into cuts finish before biasing longer strides
    float run_keep_ratio = 1.f;        // opt in per movement set
    float steady_max_speed = 2.5f;      // game m/s: only the walking band (a run or sprint switching on is the start of a cut or a stop)
    // SHORT PIECES (2026-12-12, "gait3"): a jump lands only where at least this many seconds of the piece are left before its tail
    // (MotionQuery::min_left). 0 (off): 0.35 ended the aimed back-walk's mirror loop (flips 1.0 -> 0 a s) but a quarter turn at
    // a run slid 1.8 -> 11 cm/s and the fallback set's ramp 18 -> 24 (vibe_animgait motion --mp.min_entry_left=<s>)
    float min_entry_left = 0.0f;
    // (2027-01-02) ... AND FOR SOMEBODY WALKING (not strafing), always: a stroll at 0.5 m/s was caught in the last 0.16 s of a sidestep's
    // take - at its end the pose most like the last one is that same tail's, so it was played again, seven times a second, the head thrown back 2.5 cm each time.
    float walk_entry_left = 0.6f;
    // THE WALK BAND (2026-12-12, "gait3"): requests between walk_hold_lo and walk_hold_hi m/s are asked for at about walk_hold_lo
    // (the clean walks top out near 1.4 m/s; the stick's 1.8 m/s walk otherwise found a slowed run), the warps play it at
    // the real speed; above, the request catches up with the real speed by hi + 0.6. lo = hi: off.
    float walk_hold_lo = 0.0f, walk_hold_hi = 0.0f;
    // Speed mapping game -> capture: 1:1 up to walk_speed, then easing toward run_speed.
    float walk_speed = 1.0f;
    float run_speed = 2.1f;
    float speed_knee = 2.5f;
    // High-speed split: above fast_speed (game m/s) the path counts for more against the pose,
    // so reversals at speed pick the new direction at once.
    float fast_speed = 5.0f;
    float fast_pose_weight = 0.55f;
    // A best match whose path cost is above this did not really fit: the request is outside
    // what was captured. The search is then repeated by path alone (directional fallback).
    float fallback_traj_cost = 9.0f;
    // (2026-12-25) THAT SEARCH KEEPS A HAND ON THE POSE. By the path alone (0, as it was) every search through a running turn
    // about jumped to whatever leg came with the nearest path - five jumps in a third of a second, each a leg thrown across.
    // Nothing fits there, so a little of the path is given for a step that goes on.
    float fallback_pose_weight = 0.5f;
    // A SPRINT IS A SPRINT (2026-12-25): at fast_speed and over, a request held steady for steady_time keeps the take it is
    // in unless another costs less than this share of it. Sprinting straight on, three six-second takes gave way to each other
    // every quarter second for a cost of 2.2 against 3.0 - the same stride from another performance, a blend of the whole body.
    float sprint_keep_ratio = 0.55f;
};

struct MatcherInput {
    Trajectory traj;                    // game scale, character frame
    glm::vec2  velocity{0.0f};          // game scale, character frame (x right, z back)
    uint32_t   require_tags = kTagLocomotion;
    uint32_t   exclude_tags = 0;
    float      rate = 1.0f;             // playback rate
    int        start_support = -1; // loaded leg when stepping out of rest
    bool       force_search = false;    // e.g. after landing
};

struct MatcherState {
    int       frame = -1;               // database frame; -1 = nothing playing yet
    float     frac = 0.0f;
    bool      mirrored = false;
    float     since_search = 1e9f, since_switch = 1e9f;
    glm::vec2 last_request{0.0f};
    float     steady = 0.0f;            // seconds the request has stayed within change_speed of steady_ref
    glm::vec2 steady_ref{0.0f};
    uint32_t  last_tags = 0;
    // debug / statistics
    MotionMatch last_match;             // the candidate the last search found
    float       last_current_cost = 0.0f;
    bool        last_fallback = false;
    uint32_t    searches = 0, switches = 0;
};

struct MatcherOutput {
    int       clip = -1;
    float     time = 0.0f;              // seconds into the clip
    bool      mirrored = false;
    bool      switched = false;         // jumped to another place this update: inertialise
    bool      searched = false;
    glm::vec2 root_vel{0.0f};           // the animation's own velocity (character frame, capture scale)
    float     yaw_rate = 0.0f;
    float     sway_x = 0.0f, sway_yaw = 0.0f;      // the step's own swing of the root about that path, + right (motion_db.h StepSway)
    glm::vec2 way{0.0f};                // the velocity without the steps' swing, in the frame without it
    float     hips_y = 0.0f;
    bool      contact[2] = { false, false };    // left, right (after mirroring)
    float     speed_scale = 1.0f;       // capture speed / game speed of the request (<= 1)
};

// Game speed -> the capture's equivalent.
float capture_speed(float game_speed, const MatcherParams& p);

MatcherOutput update_matcher(const MotionDatabase& db, MatcherState& st, const MatcherInput& in, const MatcherParams& p, float dt);
// Jump straight to a database frame (used by the airborne model); reports it as a switch.
MatcherOutput matcher_goto(const MotionDatabase& db, MatcherState& st, int frame, bool mirrored);
// The output for the state as it is (no advance, no search).
MatcherOutput matcher_output(const MotionDatabase& db, const MatcherState& st);

}  // namespace vibe::anim
