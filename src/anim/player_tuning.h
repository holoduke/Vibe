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
#include "anim/character_animator.h"

namespace vibe::anim {

inline constexpr float kPlayerWalkBandLo = 1.4f, kPlayerWalkBandHi = 2.0f;
inline constexpr float kPlayerLockMaxWarpRate = 12.0f;

// Once, after the animator is made (and after VIBE_ANIM_TUNE, which may change it again).
inline void apply_player_tuning(AnimTuning& t) { t.lock_max_warp_rate = kPlayerLockMaxWarpRate; }

// Every frame: the walk band on or off with the aim.
inline void player_walk_band(AnimTuning& t, bool aiming, bool on = true) {
    t.matcher.walk_hold_lo = on && !aiming ? kPlayerWalkBandLo : 0.0f;
    t.matcher.walk_hold_hi = on && !aiming ? kPlayerWalkBandHi : 0.0f;
}

}  // namespace vibe::anim
