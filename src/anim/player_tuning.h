#pragma once
// THE PLAYER'S OWN ANIMATION TUNING (2026-12-12, agent "gait3"; docs/animation/lafan.md "Motion, round 2"). What the
// player's body (vk_engine/player_body.cpp) sets on its animator beyond the defaults every character shares - measured on
// the player's paces with the motion harness (anim/gait_harness.h, which applies the same) and the animation lab; the NPC
// world keeps the defaults (not measured there).
//
//   walk band          a stick's brisk walk (1.4 - 2.0 m/s) is asked for at the captured walks' pace (the clean walks top out
//                      near 1.4 m/s; asked for at 1.8 the search found a run played slowly) and the rate / stride warps
//                      play it at the real speed - not while aiming (the aimed walk's own captures fit it as it is)
//   warp-rate release  a held foot is let go when the legs' orientation warp swings faster than 12 rad/s (default 6): through
//                      a turn about or the crest of a ramp the warp swings 6 - 12 rad/s while a foot is down, and let go
//                      there the foot slid over the ground
//   plant pivot        (2026-12-12, "gait4") a turn about over 120 degrees at over 1 m/s, not aiming, LaFAN1 set, holds the search 0.15 s and
//                      turns the body over the planted foot (AnimTuning::turn_pivot_time; the lab's run turn about 20.7 -> 1.1 cm/s,
//                      its worst frame 1154 -> 37; the ramp's turn at the foot 20.6 -> 2.9; its round-4 costs - the
//                      stairs' pop, the back-pedal, the strafe - gone in round 5: only a reversal while still going the old
//                      way, a foot down, on level ground, no MotionBricks) - docs/animation/lafan.md "Motion, round 4" and "round 5"
//   run stance width   (2026-12-12, "gait6") at a run, on level ground, each foot at least 7.5 cm out from the hips' line of travel (the captured runs
//                      put the feet 2 cm out and crossed them in 9 - 18 % of the planted frames: from behind, a tightrope) -
//                      AnimTuning::step_half_min; docs/animation/lafan.md "Motion, round 6"
#include "anim/character_animator.h"

namespace vibe::anim {

inline constexpr float kPlayerWalkBandLo = 1.4f, kPlayerWalkBandHi = 2.0f;
inline constexpr float kPlayerLockMaxWarpRate = 12.0f;
inline constexpr float kPlayerTurnPivotTime = 0.15f;
inline constexpr float kPlayerStepHalfMin = 0.075f;

// The LaFAN1 set (cooked on this machine) - its aimed takes are the only kTagArmed pieces. The plant pivot is measured on it;
// on the shipped set alone it made the run's turn about worse (0.6 -> 2.7 cm/s offline), so it is on only with LaFAN1.
inline bool lafan_set(const MotionDatabase& db) {
    for (const MotionRange& r : db.ranges()) if (r.tags & kTagArmed) return true;
    return false;
}

// Once, after the animator is made (and after VIBE_ANIM_TUNE, which may change it again).
inline void apply_player_tuning(AnimTuning& t, const MotionDatabase& db) {
    t.balance_walk = true;
    // The alternate capture set already holds long runs through its pivot.
    const bool captured = lafan_set(db);
    t.matcher.run_keep_ratio = captured ? 1.f : .78f;
    // Where no take fits the path, the captured set has a run for nearly every way to go: the nearest path is right, and a hand
    // kept on the pose held on to takes going the wrong way (its strafe slid 8 cm/s, a stop looked up at the sky). The shipped
    // set has none, and there it threw a leg across at every search.
    t.matcher.fallback_pose_weight = captured ? 0.f : .5f;
    t.support_shift = captured ? 0.f : .20f;
    t.moving_aim = 1.f;
    t.aim_performer = 3;  // v6 local capture, with legacy and procedural fallbacks
    t.lock_max_warp_rate = kPlayerLockMaxWarpRate;
    t.turn_pivot_time = captured ? kPlayerTurnPivotTime : 0.0f;
    t.step_half_min = captured ? kPlayerStepHalfMin : 0.0f;      // (the shipped set alone: its 10-degree ramp's stop slid 18 -> 32 cm/s)
}

// Every frame: the walk band on or off with the aim.
inline void player_walk_band(AnimTuning& t, bool aiming, bool on = true) {
    t.matcher.walk_hold_lo = on && !aiming ? kPlayerWalkBandLo : 0.0f;
    t.matcher.walk_hold_hi = on && !aiming ? kPlayerWalkBandHi : 0.0f;
}

}  // namespace vibe::anim
