#pragma once
// THE SERVICE PISTOL IN TWO HANDS, seen from outside (2026-12-10, agent "kit": tps.cpp held_pistol_def; here since
// 2026-12-13, agent "pistol", so that the offline tool and the unit tests hold the same gun as the game -
// docs/animation/aim_grid.md "The pistol"). The same chain as a rifle's (CharacterAnimator::arms: the weapon's frame, the
// hands fitted to grip_r / grip_l, build_fit on the body's own joints) with a pistol's measures - no stock, no fore-end:
//   the "butt" is the slide's rear end (stock 0: no collarbone turned to it, no head canted - and the PISTOL aim pose grid,
//     anim/aim_grid.h Class::Pistol);
//   LOW READY (the gun out, not aimed): both hands in front of the belly, the muzzle about 45 degrees down; running the same;
//   AIMED (sight_aim): the rear sight on the line from the eye to the target as far out as the arms hold it (eye_relief, the arms' reach in arms());
//   the SUPPORT HAND wraps the firing hand (fore_r 0: grip_l is the palm's own place, the fingers by pose_l): its palm on
//     the grip's left side, the hand pointing forward and up from under the grip, the thumb forward along the frame; both
//     elbows down and out (no in-line elbow rule);
//   HOLSTER: on the right hip (WeaponDef::holster - drawn from it and put back, CharacterAnimationInput::holstered);
//   RELOAD: the support hand to the belt and to the magazine well (WeaponDef::reload_belt, mag_well), 2.2 s.
#include "anim/character_animator.h"

namespace vibe::anim::pistol {

// The bore's end of the drawn service pistol in the weapon frame (props.cpp places assets/pistol.glb so: the middle of its
// grip on WeaponDef::grip_r, the muzzle 7.6 cm over and 17.5 cm in front of it - tools/weapons/make_pistol.py prints both).
inline glm::vec3 service_muzzle() { return default_rifle().grip_r + glm::vec3(0.0f, 0.0760f, -0.1748f); }

// The hand path and contact times of a reload.
inline constexpr float reload_seconds = 2.2f;
// A shot seen from outside (anim/pistol_kick.h, from a filmed one).
inline constexpr float kKickFlip = 0.46f, kKickRise = 0.095f;
inline void configure_reload(WeaponDef& w) {
    w.reload_time = reload_seconds;
    w.mag_well = w.grip_r + glm::vec3(0.0f, -0.085f, 0.015f);
    w.reload_mag_out = 0.20f; w.reload_grab = 0.50f; w.reload_fetch = 0.78f;
    w.reload_mag_in = 0.88f; w.reload_chamber = 0.96f;
    w.reload_slap = false;  // the thumb releases the slide
}

inline WeaponDef def(glm::vec3 muzzle = service_muzzle()) {
    const WeaponDef& d0 = default_rifle();
    WeaponDef w = d0;
    const glm::vec3 g = d0.grip_r;
    w.muzzle = muzzle;
    w.butt = glm::vec3(muzzle.x, muzzle.y, muzzle.z + 0.191f);          // (the slide's rear, on the bore)
    w.sight = glm::vec3(muzzle.x, muzzle.y + 0.0185f, w.butt.z - 0.007f);   // (the rear notch)
    w.stock = 0.0f;
    w.fore_r = 0.0f;
    w.grip_l = g + glm::vec3(-0.027f, -0.014f, 0.002f);
    w.trigger = glm::vec3(-0.003f, 0.030f, -0.072f);
    w.l_palm = glm::vec3(1.0f, 0.05f, -0.12f);
    w.l_fingers = glm::vec3(0.10f, 0.42f, -0.90f);
    w.l_thumb = glm::vec3(0.12f, 0.30f, -1.0f);
    w.l_inline = 0.0f;
    w.r_inline_low = 0.2f;     // (2027-01-01: held low and running, the firing elbow was up to 9 cm inside the trunk; now 3 clear of it, the wrist 23 degrees bent)
    w.pose_l = HandPose{ { { 1.05f, 1.15f, 0.55f }, { 1.10f, 1.20f, 0.60f }, { 1.15f, 1.22f, 0.62f }, { 1.20f, 1.25f, 0.65f } },
                         { 0.03f, 0.0f, 0.02f, 0.04f }, { 0.30f, 0.12f, 0.20f } };
    w.shoulder_offset = glm::vec3(-0.15f, -0.06f, -0.40f);
    // (2026-12-13, agent "pistol": the low ready further out and lower - 0, -0.24, 0.13 had both elbows folded to 80 degrees
    //  against the belly, 24 degrees past the joint limits; now the arms hang half out in front of the belt)
    // (2026-12-25: and further out again - on a real body the upper arms lay in the chest)
    w.ready_shift = glm::vec3(0.0f, -0.31f, -0.09f);
    w.ready_pitch = -0.80f; w.ready_yaw = 0.0f;
    w.carry_yaw = 0.0f; w.carry_pitch = -0.80f; w.carry_roll = 0.0f;
    w.carry_shift = w.ready_shift;
    w.shoulder_pocket = glm::vec3(-0.16f, 0.20f, -0.50f);
    w.eye_relief = 0.64f;      // (0.44 until 2026-12-13, 0.54 until 2027-01-01: the elbows bent to 113 and 55 degrees. Past most arms: arms() brings it back to what they reach)
    w.hip_fire_hold = 0.4f;
    w.recoil_stroke = 0.025f; w.recoil_duration = 0.12f; w.recoil_pitch = 0.11f;
    w.kick_flip = kKickFlip; w.kick_rise = kKickRise;
    // the holster on the right hip, the draw, the reload (2026-12-13)
    w.holster = true;
    w.draw_time = 0.60f;
    configure_reload(w);
    return w;
}

// DOWN ON A KNEE, NOT AIMING: in both hands close to the chest, the muzzle a little up (filmed: nobody lets it hang between his feet).
inline void close_to_chest(WeaponDef& w, float k) {
    w.ready_shift = glm::mix(w.ready_shift, glm::vec3(0.0f, -0.06f, 0.12f), k);
    w.ready_pitch = glm::mix(w.ready_pitch, 0.35f, k);
}

}  // namespace vibe::anim::pistol
