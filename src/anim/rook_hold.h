#pragma once
#include "anim/character_animator.h"
#include "game/break_action.h"

namespace vibe::anim {
inline void fit_rook(WeaponDef& w) {
    w.break_action = true;
    w.grip_r = rook::origin;
    w.grip_l = w.grip_r + glm::vec3(0,.031f,-.328f);
    w.fore_r = .0245f;
    w.trigger = glm::vec3(-.002f,.012f,-.070f);      // (the front one of the two)
    w.muzzle = rook::muzzle;
    w.butt = w.grip_r + glm::vec3(0,.009f,.285f);
    w.sight = w.grip_r + glm::vec3(0,.094f,-.105f);
    w.ready_shift_fp = glm::vec3(-.017f,.089f,-.095f);
    w.ready_roll_fp = -.055f;
    w.ads_shift_fp = glm::vec3(-w.sight.x,-w.sight.y,-.097f);
    w.recoil_stroke = .087f;
    w.recoil_pitch = .265f;
    w.recoil_duration = .205f;
    w.hip_fire_hold = .27f;
    w.reload_time = rook::seconds;
    w.reload_mag_out = rook::unlock;
    w.reload_grab = rook::grab;
    w.reload_fetch = rook::align;
    w.reload_mag_in = rook::seat;
    w.reload_chamber = rook::lock;
    w.reload_slap = false;
    w.mag_well = w.grip_r + rook::mouth;
}
} // namespace vibe::anim
