#pragma once
#include "anim/character_animator.h"
#include "npc/gallery.h"
#include <algorithm>

namespace vibe::gallery_pose {
// All three lane markers face world +Z. Aim and gaze below are in the
// character's frame, where forward is -Z. Only the eyes wander between cues.
inline constexpr float lane_yaw=3.14159265f;
inline float pitch(const npc::gallery::Beat& beat) {
    return -.32f+.325f*beat.lift-.23f*beat.rest;
}

inline void apply(anim::CharacterAnimationInput& in,anim::WeaponDef& rifle,
                  const npc::gallery::Beat& beat) {
    // The full standing weapon solve needs control of the hips, spine and
    // clavicles. A mirrored idle or a greeting can pull the stock off the body
    // even with both hands perfectly attached to the rifle.
    in.action_clip=in.layer_clip=anim::kNoClip;
    in.action_mirror=false;
    in.arms_over_clip=false;
    in.life_on_clip=false;
    in.fidgets=0.f;
    in.fidget_arms=0;
    in.gesture=anim::Gesture::None;
    in.hold_hands=0;
    in.held=anim::HeldItem::Rifle;
    in.carry=0.f;
    in.aiming=in.sight_aim=in.has_aim_point=beat.raised;
    in.aim_yaw=0.f;
    in.aim_pitch=pitch(beat);
    in.aim_point=in.eye_local+glm::vec3(0,20.f*std::tan(in.aim_pitch),-20.f);
    in.shot_seq=beat.sequence;

    // Keep the fore-end down the same lane as the sights when lowering.
    // The range optic is lower above the stock than the reference optic.
    // Raise the contact by that difference, while keeping the stock against
    // the shoulder. Derive it from the calibrated rifle, never last frame.
    const auto& base=anim::default_rifle();
    rifle.shoulder_pocket=base.shoulder_pocket;
    rifle.shoulder_pocket.y+=glm::clamp(base.sight.y-rifle.sight.y,0.f,.04f);
    rifle.shoulder_pocket.x-=.009f;
    rifle.shoulder_pocket.z-=.018f;
    // The handguard is 36 mm wide and 46 mm tall. Using only half the
    // width for the wrap lets the fingertips cut through its top rail.
    rifle.fore_r=std::max(rifle.fore_r,.023f);
    rifle.l_thumb=glm::normalize(glm::vec3(-.32f,.48f,-1.f));
    rifle.ready_yaw=0.f;
    rifle.ready_pitch=-.16f-.14f*beat.rest;
    in.has_look_at=!beat.raised;
    in.look_id=21;
    in.look_weight=4.f;
    in.look_at=in.eye_local+glm::vec3((1.7f+4.f*beat.rest)*beat.glance,-1.f+1.1f*beat.lift-2.f*beat.rest,-20.f);
}
} // namespace vibe::gallery_pose
