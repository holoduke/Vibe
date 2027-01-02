#pragma once
// One character's animation: controller state in, pose out.
//
//   CharacterAnimationInput (const)  ->  CharacterAnimator::update  ->  model-space joint matrices
//
// The animator never writes to the controller and has no pointer to it: position, velocity,
// collisions, jumps, aim and fire timing are decided elsewhere and arrive here as numbers.
// For another player they are the interpolated network state; the code path is the same.
//
// Order of evaluation (later steps see the earlier ones' result; IK is last so nothing fights it):
//   1  movement mode from the controller (ground / air / swim)
//   2  lower body: motion matching on the ground, the airborne model in the air
//   3  clip sampling, mirroring, inertialisation of any change of source
//   4  pelvis: crouch depth, landing dip, lean
//   5  orientation warp: legs toward the travel direction, chest stays on the aim
//   6  upper body: the aim pose grid (aim_grid.h; by weapon class - a shouldered rifle, a pistol in two hands -, +-60 degrees), the rest of the aim spread over
//      spine / neck / head, recoil
//   7  feet: stride warp, ground height, world locks, pelvis compensation, two-bone fit
//   8  weapon frame (from gameplay aim), reload / equip offsets, both arms fitted to the grips, fingers
// On top of whatever made the pose - locomotion, an action clip, the seat - come the LIFE LAYERS
// (life_layers.cpp; docs/animation/actions.md "Life layers"), always in this order:
//   a  the person's own posture (PersonStyle: constant offsets)           additive
//   b  a clip over part of the body (layer_clip + LayerMask)               override, masked
//   c  breathing, the weight from one side to the other                    additive, own clocks
//   d  a gesture or a fidget (a hand to the head, a look at the wrist)     override, one arm
//   e  the look: head, neck, chest and eyes to what is worth one           within limits
// and only then what fits the body to the world (feet, the seat's hips, hands on a weapon).
#include "anim/walk_gaze.h"
#include "anim/footholds.h"
#include "anim/airborne.h"
#include "anim/finger_wrap.h"
#include "anim/finger_tracks.h"
#include "anim/hand_pose.h"
#include "anim/hit_reaction.h"
#include "anim/inertializer.h"
#include "anim/motion_matcher.h"
#include "anim/person_style.h"
#include "anim/posture.h"
#include "anim/locomotion_balance.h"
#include "anim/pedestrian_motion.h"
#include "anim/jump_pose.h"
#include "anim/player_motion.h"
#include "anim/runtime.h"
#include "anim/distant_pose.h"
#include "anim/seat_extras.h"
#include "anim/swim_pose.h"
#include "game/physics.h"
#include "game/traversal.h"
#include "game/injury_motion.h"
#include "game/traffic_step.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <span>

namespace vibe::anim {

// Everything characters share: the runtime (skeleton + clips), the motion database, joint lookups.
struct AnimationSet {
    std::unique_ptr<IAnimationRuntime> runtime;
    MotionDatabase                     db;
    FingerTracks                       fingers;
    std::unique_ptr<DistantPoseCache> distant = std::make_unique<DistantPoseCache>();
    struct Hand {
        int       finger[4][3], thumb[3];     // index, middle, ring, pinky; -1 if absent
        glm::vec3 a0{0.0f}, n0{0.0f}, b0{0.0f};  // at rest: wrist -> knuckles, out of the palm, a0 x n0
        float     palm = 0.08f;               // wrist to knuckles, metres
        float     index_side = 1.0f;          // +1 / -1: the turn about n0 that takes a finger towards the index finger's side
        glm::vec3 bf[4]{};                    // each finger's own bend axis: b0 made square to the way the finger points at rest (bend_axis)
        float     splay[4]{};                 // the turn about n0 that takes a finger from its rest splay to straight ahead (a0)
        glm::vec3 tip[4]{};                   // each finger's last bone, its joint to the tip (rest axes; rest_tail)
        bool      ok = false;
    };
    Hand   hand[2]{};                    // left, right
    // The face, if the skeleton has one (Jaw, Left/RightEye, ...UpperLid, ...LowerLid, ...Brow, all
    // on the head; the lids turn about the eye's centre). -1 = absent; `ok` = eyes and upper lids.
    struct Face {
        int  jaw = -1, eye[2] = { -1, -1 }, lid_up[2] = { -1, -1 }, lid_lo[2] = { -1, -1 }, brow[2] = { -1, -1 };
        bool ok = false;
    };
    Face   face{};
    float  stand_hips = 1.0f;            // hips height of the standing idle, metres
    // A weight a joint for every LayerMask (life_layers.cpp build_layer_masks).
    std::vector<float> mask[int(LayerMask::Count)];
    size_t asset_bytes = 0;

    bool load(const char* path, std::string* why = nullptr, const char* motion_pack = nullptr);
    static constexpr const char* traversal_names[] = {
        "", "kimodo_fall", "kimodo_recover", "kimodo_climb", "kimodo_step", "kimodo_slide"
    };
    ClipId traversal[6] = {-1,-1,-1,-1,-1,-1};
    std::vector<WalkCycle> walks; // shared samples for entering pedestrian walk loops
    ClipId moving_aim[2] = {-1, -1}; // optional player walk and run
    bool init(const AnimAsset& asset, std::string* why = nullptr);
    void build_masks();
    bool ok() const { return runtime != nullptr && db.ok(); }
};

enum class HeldItem : uint8_t { None, Rifle, Tablet, Torch };

// (HandPose, one hand's fingers: anim/hand_pose.h)

// Where the hands go on what is carried, in view space (x right, y up, z toward the viewer),
// and how it kicks and reloads. Gameplay aim places the view frame; the hands follow it.
struct WeaponDef {
    // grip_r: the trigger hand's palm centre. grip_l: the middle of the fore-end's UNDERSIDE where the support hand holds
    // it, fore_r its half thickness there (both measured from the drawn model: props.cpp load_gun). fore_r 0: grip_l is
    // the support palm's own place (as before 2026-12-10). grip_l.z -0.47 (was -0.43; the owner, 2026-12-10: "fix the grip hand
    // position as well" - the support hand toward the front of the fore-end, where a person holds it).
    glm::vec3 grip_r{0.165f, -0.300f, -0.120f}, grip_l{0.178f, -0.243f, -0.470f};
    float     fore_r = 0.022f;
    glm::vec3 r_fingers{-0.10f, 0.25f, -1.0f}, r_palm{-1.0f, 0.0f, 0.10f};          // direction of the fingers, palm normal
    // THE SUPPORT HAND ROUND THE FORE-END (2026-12-10, agent "grip3"; the owner: "the hand is not holding the gun
    // properly"): the palm against the fore-end's lower near (left) side, facing its axis (l_palm: from the palm to the
    // axis), the hand pointing forward along the gun and across under it (l_fingers), so the fingers wrap round the far
    // side and the thumb lies along the near one. Was (0.95, 0.20, -0.35) / (0.05, 1.0, 0.15): straight across, palm up,
    // its centre under a 4.5 cm gun - the heel and the open palm stood out to the left, facing the player's eye.
    // (2026-12-10, grip5: both turned 0.4 rad about the bore, the hand a little more under the fore-end, from (0.70, -0.50,
    //  -0.50) / (0.62, 0.78, 0.06): the fingers pointed 30 degrees down and the forearm rose into them - a 63 degree wrist)
    glm::vec3 l_fingers{0.84f, -0.19f, -0.50f}, l_palm{0.27f, 0.96f, 0.06f};
    // (2026-12-10, grip5) the support elbow turned round the shoulder-wrist line toward where the forearm is in line with
    // the hand (anim/arm_swivel.h; l_inline 0..1 how far, 0 = the old fixed pole), never higher than l_elbow_top over the
    // shoulder joint (m)
    float     l_inline = 1.0f, l_elbow_top = 0.0f;
    // (2026-12-10, agent "guns2"; the owner: "The wrist for the machine gun is still wrong. Too much bent") THE HANDS TAKE THE
    // FOREARM'S LINE as far as a grip lets a hand turn (character_animator.cpp arms rifle_hand): the support hand goes round
    // the fore-end (l_roll, radians either way from l_palm) and points more along it or more across (its long axis
    // l_along_min .. l_along_max radians from the bore toward the muzzle; l_follow 0..1 how much of it, 0: as before); the
    // trigger hand turns on the pistol grip about its palm's normal (r_follow radians at most). The trigger elbow goes
    // round like the support one (r_inline, r_elbow_top).
    float     l_follow = 1.0f, l_roll = 0.75f, l_along_min = 0.70f, l_along_max = 1.60f;
    // (2026-12-12, aimgrid4: 2.1, was 1.4 - with the face higher on the stock - stock_weld 0.3 - the rifle rides higher and the 13
    //  places round the fore-end within 1.4 left one body's support wrist at 25.6 degrees, the supination at its limit; within 2.1 the
    //  worst of the cast is 24.7. vibe_animaimgrid hold measures it.)
    float     l_roll_twist = 2.1f;           // radians the support hand goes round the fore-end further when the forearm's pronation would be outside a person's range (anim/arm_swivel.h)
    float     r_follow = 0.35f, r_inline = 1.0f, r_elbow_top = 0.0f;
    float     r_inline_low = 1.0f;           // ... of it while the gun is not at the eye (a pistol held low: in line, the elbow went into the belly)
    float     fp_follow = 1.0f;              // in the own view the hands turn on their grips this much of what they would (the shoulder does the rest; the hand keeps its look)
    float     fp_elbow_under = 0.66f;        // the support elbow in the own view: under the eye's line by at least this much of its distance out (0.5625 is the picture's lower edge at 90 degrees across 16:9)
    float     fp_pron_l = -50.0f, fp_pron_r = -10.0f;      // degrees: the forearms' pronation the own view's shoulder rule gives the support and the trigger arm (anim/arm_swivel.h arm_twist)
    float     fp_shoulder_move = 0.30f;      // m: in the own view a rifle hand's shoulder joint may go this far to where the forearm lines up with the hand (0: not)
    // (2026-12-10, agent "guns3": aimed through the sight - the owner's "under 25 degrees" - the support wrist was 24 - 30 on the
    //  cast: the elbow held under a picture that is narrower then. Aimed the picture's lower edge is fp_aim_view of its distance
    //  at the ready (world_render.cpp: the aimed view is 0.72 of the view's height), the support forearm turns further and the
    //  shoulder joint may go further; blended by the own view's aim weight, ads.)
    float     fp_aim_view = 0.72f, fp_pron_l_aimed = -55.0f, fp_shoulder_move_aimed = 0.40f;
    float     finger_r = 0.011f;     // half a finger's thickness: the support fingers close until they are this far off the fore-end
    // (2026-12-10, grip4) how the support fingers curl round it: the knuckle, middle and last joint's bends per unit of the one
    // curl that closes each finger until it touches (anim/finger_wrap.h; radians)
    glm::vec3 wrap_share{1.10f, 1.00f, 0.50f};
    float     wrap_across = 1.05f, wrap_fan = 0.42f;      // radians: the support fingers point this far off the bore, turned at the knuckles by at most wrap_fan when the hand lies more along it (character_animator.cpp arms)
    // The right hand on a pistol grip: three fingers wrapped, tighter towards the little finger
    // (it has the least to go round); the index finger laid on the trigger, hardly bent; the
    // thumb round the other side, pointing forward.
    HandPose  pose_r{ { { 0.30f, 0.62f, 0.30f }, { 1.02f, 1.32f, 0.80f }, { 1.10f, 1.38f, 0.85f }, { 1.18f, 1.42f, 0.88f } },
                      { 0.10f, 0.0f, 0.03f, 0.07f }, { 0.85f, 0.30f, 0.45f } };
    // THE TRIGGER (2026-12-23, the owner: "correct hand positions with all types of guns"): where the index finger's tip lies, from
    // grip_r (weapon frame; measured on each model - the rifle's here, the pistol's and the shotgun's where they are fitted). The
    // finger is bent until it is as long as the way there and turned at the knuckle to it (anim/finger_wrap.h point_at).
    glm::vec3 trigger{-0.003f, 0.034f, -0.053f};
    // The left hand under the fore-end: the palm carries it, the fingers come up round its far
    // side, a little fanned along it; the thumb lies along the near side.
    // (2026-12-10: the fingers less fanned - 0.13 / 0.02 / 0.07 / 0.16 read as a spread, open hand on a bare hand - and
    //  the thumb's first bone then laid along the fore-end toward the muzzle: l_thumb, character_animator.cpp arms)
    HandPose  pose_l{ { { 0.50f, 1.20f, 0.70f }, { 0.58f, 1.28f, 0.78f }, { 0.64f, 1.30f, 0.80f }, { 0.72f, 1.34f, 0.84f } },
                      { 0.05f, 0.0f, 0.03f, 0.07f }, { 0.22f, 0.10f, 0.22f } };
    glm::vec3 l_thumb{0.10f, 0.35f, -1.0f};                // the support hand's thumb: along the fore-end's near (left) side toward the muzzle, in toward it and up over its shoulder - a clamp, not a thumb laid alongside (weapon frame; 0.08, 0.10 until 2026-12-10, guns3: "not really having a strong grip")
    glm::vec3 muzzle{0.18f, -0.18f, -0.72f};
    glm::vec3 butt{0.172f, -0.175f, 0.03f};                // the end of the stock (weapon frame)
    glm::vec3 shoulder_offset{-0.035f, 0.020f, -0.07f};    // where the butt sits from the right shoulder joint (aim frame: +x right, -z forward)
    // (2026-12-10, agent "kit") 1: a long gun, its butt in the shoulder. 0: a pistol held out in two hands - the shouldered
    // pose turns no collarbone to the "butt" (the slide's rear), cants no head to a stock, leans the chest half as much
    float     stock = 1.0f;
    float     recoil_stroke = 0.05f;     // metres the weapon comes back
    float     recoil_duration = 0.14f;
    float     recoil_pitch = 0.035f;     // radians the muzzle climbs
    float     kick_flip = 0.0f, kick_rise = 0.0f;      // a pistol's shot, seen from outside: radians the muzzle flips about the wrists, and the arms rise about the shoulders (anim/pistol_kick.h; 0: the short kick above)
    float     reload_time = 2.3f;        // seconds (1.5 until 2026-12-13: too short for the pouch and the bolt)
    glm::vec3 reload_hand{0.10f, -0.42f, -0.16f};      // (weapon frame) the "pouch" for a body with no hips / left hip in its rig
    // THE RELOAD'S PHASES (2026-12-13, agent "reload"; CharacterAnimator::reload_phase(); docs/animation/reload.md): each is the
    // fraction of reload_time at which a phase ENDS - the game schedules its sounds and the falling magazine on them.
    //   MagOut  0 .. reload_mag_out          the support hand to the magazine, strips it; at reload_mag_out it is let go (drop it)
    //   Fetch   reload_mag_out .. _fetch     to the pouch (the fresh one taken at reload_grab) and back under the well
    //   MagIn   reload_fetch .. _mag_in      pushed up; seated at reload_mag_in (the click)
    //   Chamber reload_mag_in .. _chamber    the bolt slapped (reload_slap: at reload_chamber) / a handgun's hand back on the grip
    //   Done    reload_chamber .. 1          the hand back on the gun; firing may resume
    // magazine_in_hand(): reload_grab .. reload_mag_in only. In order: 0 < mag_out < grab < fetch < mag_in < chamber < 1.
    float     reload_mag_out = 0.18f, reload_grab = 0.42f, reload_fetch = 0.58f, reload_mag_in = 0.68f, reload_chamber = 0.84f;
    bool      break_action = false;
    bool      reload_slap = true;                       // a long gun: the bolt release slapped from the left after the magazine
    glm::vec3 reload_bolt{0.140f, -0.215f, -0.215f};    // (weapon frame) the palm on the bolt release, the receiver's left side
    // A HANDGUN WITH A HIP HOLSTER (2026-12-13, agent "pistol"; anim/pistol_hold.h makes one; docs/animation/aim_grid.md "The
    // pistol"). holster: the gun is DRAWN from a holster on the right hip and put back there (CharacterAnimationInput::holstered;
    // CharacterAnimator::arms): over draw_time seconds the trigger hand goes to the holstered gun, brings it up to where the
    // stance has it, and the support hand comes on last - and the other way round. holster_at: the holster's mouth from the
    // right hip joint (RightUpLeg) in the pelvis' frame (+x right, +y up, -z forward); the gun stands in it muzzle down, the grip
    // back, raked holster_rake radians. Its RELOAD: the support hand leaves the grip, goes to the pouch on the belt
    // (reload_belt: from the LEFT hip joint, pelvis frame), comes back under the magazine well (mag_well, weapon frame: the
    // palm's place under the grip's foot) and pushes up into it.
    bool      holster = false;
    glm::vec3 holster_at{0.105f, 0.045f, 0.0f};
    float     holster_rake = 0.21f;
    float     draw_time = 0.60f;
    glm::vec3 reload_belt{-0.115f, 0.070f, -0.075f};
    glm::vec3 mag_well{0.150f, -0.370f, -0.245f};       // (2026-12-13, "reload": the MR-7's magazine, palm on its lower half - measured from rifle.glb; a pistol's: pistol_hold.h)
    // At the ready (not aiming) the weapon points where the view does, like the aimed one: only
    // lower. Seen from outside the butt comes down from the shoulder to the ribs; in the player's
    // own view it sits lower and a little canted. (ready_pitch / ready_yaw let the muzzle hang
    // while nothing is fired; 0 = it never does. It read as a weapon pointing the wrong way.)
    glm::vec3 ready_shift{0.015f, -0.135f, 0.015f};     // aim frame, added to shoulder_offset
    float     ready_pitch = 0.0f, ready_yaw = 0.0f;     // radians: muzzle down, and to the left
    glm::vec3 ready_shift_fp{0.015f, 0.070f, 0.020f};       // (2026-12-10, grip4: 0.050 -> 0.070, the support hand higher in the picture; was -0.045: the owner, "head slightly to the left, the gun more to the right"; before that 0.020, -0.045, 0.030: only the barrel's end showed in the corner)
    float     ready_pitch_fp = 0.0f, ready_yaw_fp = 0.0f, ready_roll_fp = -0.07f;
    // Aiming, in the player's own view only: the weapon comes to the middle of the screen, its
    // sights under the crosshair. Nobody else sees this: for them it is in the shoulder.
    // (LR-9: brings its holo sight, at (0.162, -0.119) in the weapon frame, onto the crosshair.)
    glm::vec3 ads_shift_fp{-0.162f, 0.119f, -0.120f};
    // THROUGH THE SIGHT, seen from outside (third person, aiming at a known point: CharacterAnimator
    // ::arms): the rear sight's place in the weapon frame (the line of sight runs along -z through
    // it) and how far behind it the eye is held. The engine sets it from the drawn gun's lens.
    glm::vec3 sight{0.162f, -0.119f, -0.15f};
    float     eye_relief = 0.07f;
    glm::vec3 shoulder_pocket{-0.08f, 0.055f, -0.09f};    // where the butt sits from the right shoulder joint, aimed (aim frame: just inside it, in front, up toward the collarbone - the head stays upright)
    float     hip_fire_hold = 0.7f;     // seconds a weapon fired from the hip stays level before it sinks again
    // CARRIED (CharacterAnimationInput::carry; seen from outside): not aimed at all - the rifle
    // held across the body at the low ready, as a soldier runs with it. About the butt: the muzzle
    // turned to the left and down, the weapon canted; the butt comes off the shoulder to the
    // right of the belly. Independent of where the head looks (the view's pitch is not followed).
    float     carry_yaw = 0.62f, carry_pitch = -0.58f, carry_roll = 0.35f;   // radians: left, down (-), cant
    glm::vec3 carry_shift{-0.03f, -0.30f, -0.10f};      // aim frame, added to shoulder_offset (+x right, +y up, -z forward)
    glm::vec3 tablet_centre{0.155f, -0.165f, -0.40f};   // the tablet in the weapon frame (as drawn)
    // the tablet hand's thumb turned about the hand's long axis (radians; + away from the palm side, under the tablet) and bent in
    // (2026-12-10, guns3: it stood 3.5 cm up through the screen - "fingertip blobs on its screen with no hand"; test "[tablet]")
    float     tablet_thumb = 1.1f, tablet_thumb_bend = 0.0f;      // (test [tablet]: with tablet_roll -0.45, 1.0 and up keeps every joint and tip under the screen; 0 stood 2.3 cm through it)
    float     tablet_roll = -0.45f;   // radians the tablet hand is turned about its long axis: its forearm's pronation -80, in a person's range (guns3: -104 measured with 0, palm straight up)
    glm::vec3 tablet_chest{0.10f, -0.20f, -0.30f};      // ... and from the neck joint when seen from outside (model axes)
};
const WeaponDef& default_rifle();

// THE RELOAD'S PHASES (WeaponDef::reload_mag_out ..; CharacterAnimator::reload_phase()). None: no reload runs.
enum class ReloadPhase : uint8_t { None, MagOut, Fetch, MagIn, Chamber, Done };
struct ReloadTimes { float mag_out, grab, fetch, mag_in, chamber; };      // fractions of reload_time, each a phase's end
// The weapon's phase ends, kept in order and inside 0 .. 1 whatever was set (each at least 1 % after the one before).
inline ReloadTimes reload_times(const WeaponDef& w) {
    ReloadTimes t{};
    t.mag_out = std::clamp(w.reload_mag_out, 0.01f, 0.95f);
    t.grab    = std::clamp(w.reload_grab,    t.mag_out + 0.01f, 0.96f);
    t.fetch   = std::clamp(w.reload_fetch,   t.grab + 0.01f, 0.97f);
    t.mag_in  = std::clamp(w.reload_mag_in,  t.fetch + 0.01f, 0.98f);
    t.chamber = std::clamp(w.reload_chamber, t.mag_in + 0.01f, 0.99f);
    return t;
}
// The phase at u (0 .. 1 of the reload).
inline ReloadPhase reload_phase_at(const WeaponDef& w, float u) {
    const ReloadTimes t = reload_times(w);
    return u < t.mag_out ? ReloadPhase::MagOut : u < t.fetch ? ReloadPhase::Fetch : u < t.mag_in ? ReloadPhase::MagIn
         : u < t.chamber ? ReloadPhase::Chamber : ReloadPhase::Done;
}
// Where the two long guns' reloads take the support hand (weapon frame, as props.cpp load_gun places the models; measured from
// them 2026-12-13): the MR-7 (rifle.glb) has its magazine ahead of the grip (z -0.28 .. -0.21, down to y -0.41), the LR-9
// (gun.glb) a power cell behind the grip (z -0.03 .. 0.01, down to y -0.32). Called by tps.cpp held_weapon_def and
// engine/hold_probe.h weapon_as_game.
inline void reload_points(WeaponDef& w, bool mr7) {
    w.mag_well    = mr7 ? glm::vec3(0.150f, -0.370f, -0.245f) : glm::vec3(0.150f, -0.300f, -0.010f);
    w.reload_bolt = mr7 ? glm::vec3(0.140f, -0.215f, -0.215f) : glm::vec3(0.140f, -0.180f, -0.120f);
}

struct AnimTuning {
    MatcherParams  matcher;
    AirborneParams air;
    physics::MoveParams move;            // the controller's movement model (set from game::kPlayerMove)
    float inertial_halflife = 0.085f;    // seconds; shorter = snappier, more visible changes
    bool  predict_slow_push = true;      // the prediction has the controller's slow-pace push (trajectory.h TrajectoryInput::slow_push)
    float min_rate = 0.75f, max_rate = 1.5f;           // playback rate fitted to the real speed
    float min_stride = 0.7f, max_stride = 4.5f;        // then stride length
    float stride_reach = 0.72f;                        // a striding foot goes this share of the leg's length from the hip at most
    float stride_leg = 0.90f;                          // ... and is lifted off the ground where the leg would be longer than this share
    float stride_drop = 0.04f, max_stride_drop = 0.10f;// metres the hips come down per unit of extra stride, and at most
    float max_orient_warp = 1.45f;       // radians the legs may turn away from the capture's travel direction
    float max_hips_warp = 1.05f;         // radians of it the hips and legs take (60 degrees: a human twist under the chest); the feet step the rest (2026-12-02)
    float strafe_run_speed = 2.0f;       // (3.2 until 2026-12-02, when the sideways gallops left the capture: its sidestep tops out at 1.2; was 5.5 with the old 8 m/s run) m/s: faster than this sideways, the legs run forward turned to the side (no sidestep)
    float lean_strength = 1.0f;          // 0 = none
    float accel_lean = 0.012f;           // radians per m/s^2 (turning at speed is an acceleration too)
    float speed_lean = 0.010f;           // radians per m/s, into the direction of travel
    float turn_lean_ahead = 0.020f;      // radians per m/s^2 of the sideways acceleration the input's future (has_future) has over its first third of a second: the lean into a turn begins before it
    // A WALKER'S BANK (2027-01-01; recorded people lean 9 degrees into a turn of a quarter circle, the game's 2 - docs/animation/real_people.md): on foot
    // with empty hands the whole body leans by what the turn asks, a / g. The trunk takes bank_trunk of it from the hips up, the hips go over
    // the feet by bank_hips metres a radian (the feet stay), the neck keeps the head nearer level. In a walking loop of his own: all of him, bank_whole.
    float bank_trunk = 0.85f, bank_hips = 0.55f, bank_most = 0.24f, bank_whole = 0.70f;
    float turn_lean_mix = 0.6f;          // ... that share of the lean's sideways part is the coming turn's, the rest the acceleration now
    float max_lean = 0.22f;
    float max_lean_back = 0.05f;         // (2026-12-13, "leanback") radians the acceleration lean may take the trunk BACK (a stop: 3 degrees)
    float trunk_back_max = 0.07f;        // (2026-12-13, "leanback") radians the trunk (hips -> neck, against its rest) may lean back on the ground; past it turned forward at the base of the spine (< 0: no limit)
    float flinch = 0.22f;                // radians the torso gives under an ordinary hit (0 = none)
    // The face (seen from outside, full detail only). The three *_hold values are for looking at
    // it: they force the lids shut / the jaw open / the eyes to a side, whatever else is going on.
    float face = 1.0f;                   // 0 = a still face
    float blink_hold = 0.0f, jaw_hold = 0.0f, eyes_hold = 0.0f;
    float blink_rate = 1.0f;             // how often he blinks, of 14 - 15 times a minute (people: 17 at rest, 26 and more speaking, 5 - 10 reading)
    float idle_look = 1.0f;              // not aiming: the head looks about, at others, or nowhere for a while (0 = never)
    // STANDING AND STOPPING (2026-12-25, life_layers): the hips' way over the leg that carries (metres; at 2.2 cm nobody saw it),
    // the head ahead of a turn of the body (seconds of the turn's rate, at most turn_lead_max radians; the eyes and the head go
    // first, the body comes after), and the body's mass carrying on at a stop and coming back once (0: off).
    float shift_hips = 0.030f, turn_lead = 0.13f, turn_lead_max = 0.32f, settle = 1.0f;
    float idle_sway = 1.0f;              // standing, not aiming: breathing and a shift of weight now and then (0 = none)
    float follow_through = 1.0f;         // response of the relaxed upper body to a step, stop or turn
    float loose_arms = 1.0f;             // how much a walker's and a runner's free arms, hands and chin are kept inside what a loose body does (free_arm.h); 0: as the clip has them
    // How far a look may turn the head from the way the chest faces (radians; the eyes do the
    // rest), what is added by the look included to what the clip already has.
    float look_yaw_max = 1.05f, look_pitch_up = 0.45f, look_pitch_down = 0.60f;
    // HOW the head gets there (2026-12-08, agent "anim2": "no snapping or whipping necks"): a head turns at most
    // look_speed_max radians a second (200 deg/s; busy - an aim, a shot - look_speed_busy) and speeds up by at most
    // look_accel_max rad/s^2 (no jerk at the start of a turn; braking is the spring's). The eyes are there first
    // (face_layer). Beyond look_chest_from radians the chest takes look_chest_share of the rest of a turn.
    float look_speed_max = 3.5f, look_speed_busy = 7.0f, look_accel_max = 30.0f;
    float look_chest_from = 0.55f, look_chest_share = 0.35f;
    float layer_halflife = 0.16f;        // seconds: a clip over part of the body comes and goes this fast
    float lod_halflife = 0.12f;          // seconds: a change of the level of detail (feet, fingers, life layers on or off) is carried over this fast
    // (2027-01-02: from the matched walk into a clip or a posture, out of a seat into getting up, the joints of the clip are carried over -
    //  what was laid over them is not: the feet the lock held, the lean on a back rest, the feet on a stool's ring were gone in one picture,
    //  9 - 47 cm. The pose as it was SHOWN is carried over then too. Empty hands only: a gun, a wheel is where it is.)
    bool  carry_cuts = true;
    float cut_halflife = 0.16f;
    float cut_hand_speed = 1.3f;         // m/s: a hand's, at such a change, of somebody who stands
    float head_to_sights = 1.0f;         // seen from outside: the head leans to the stock (0 = stays upright)
    int aim_performer = 1;              // LaFAN1 stationary upper body, selected before playback
    float moving_aim = 0.f; // player-only moving torso layer
    float aim_data = 1.0f;               // (2026-12-11) how much of the captured aim's upper body is taken when aiming a long gun (0 = the built pose only; needs lafan_aim_stand)
    float aim_blade = 0.3f;              // (2026-12-11) share of the captured aim's blade (the chest turned against the gun) that is kept
    // (2026-12-12, agent "aimgrid") THE AIM POSE GRID (anim/aim_grid.h; docs/animation/aim_grid.md): how much of the authored
    // nine-way upper-body poses a shouldered rifle aim takes, seen from outside (in.sight_aim) - within +-60 degrees of pitch
    // and yaw it takes the place of the procedural spread below (spine_pitch_share, spine_aim_weights, the neck's and head's
    // shares); beyond, the procedural spread does the rest. 0 = the procedural spread alone (as before).
    float aim_grid = 1.0f;
    float chest_keep = 0.35f;            // share of the torso's lean away from its rest place that is kept (1 = all of it)
    // POSTURE SEEN FROM OUTSIDE (2026-12-02, posture.h; everybody but the player's own first-person body):
    //   the trunk's lean follows the pace (trunk_lean), not the take - the clip's slow lean is moved onto it,
    //   its step-to-step rocking kept; the head is steadied (head_steady of its fast swing taken out while
    //   moving); with a rifle in both hands the chest's twist from the facing is damped (carry_twist_damp) and
    //   the rifle hanging at the ready or carried low takes the chest's swing (rifle_follow; aimed or fired: none).
    bool  posture_tp = true;
    bool  balance_walk = false;
    float support_shift = 0.f;          // metres per radian of lateral load
    float crouch_lean_still = 0.44f, crouch_lean = 0.74f;      // radians the trunk is bent forward crouched: standing so, walking so (recorded 0.47 with the hips higher; seen from outside)
    TrunkLean trunk_lean{};
    float head_steady = 0.65f, head_steady_tau = 0.25f;
    float counter_rotation = 0.4f;       // at a run (from 1.5 m/s, fully at 3) the chest turns against the hips' swing by this share of it (0 = off; a take that already counters is left)
    float carry_twist_damp = 0.55f;
    float shoulder_drive = 1.0f;         // the shoulders answering the legs at a run (posture_steady THE SHOULDERS DRIVE THE RUN; 0: off)
    float rifle_follow = 0.8f, chest_swing_tau = 0.35f;
    float spine_pitch_share = 0.30f;     // share of the aim pitch taken by the spine (third person)
    float spine_pitch_share_fp = 0.10f;  // ... when seen from the character's own eyes
    float spine_aim_weights[3] = { 0.20f, 0.35f, 0.45f };   // how the aim's pitch (that share) and yaw are spread: lower spine, chest, upper chest
    float aim_pitch_down = 1.22f, aim_pitch_up = 1.40f;     // radians the body follows the aim (-70 .. +80 degrees)
    float aim_yaw_max = 1.6f;            // radians the chest twists from the hips at most
    float sight_halflife = 0.07f;        // seconds: the rifle comes up to the eye (and goes down to the hip) - a critically damped spring, settled in about 0.2 s
    float pistol_halflife = 0.16f;      // ... a pistol goes half a metre up and out: in the rifle's time its barrel whipped up at 14 m/s (2027-01-01)
    float foot_ik_weight = 1.0f;
    float foot_lock_max_speed = 20.0f;   // m/s: above it feet are never held (was 4: at a walk and a sprint a planted foot slid 9 - 11 % of the speed; held, 0 %)
    float foot_lock_break_fast = 0.10f;  // metres a held foot may lag at 5.5 m/s and more (foot_lock_break below 2.5; between: in proportion) - a long hold at speed snapped the knee on release
    float foot_lock_max_accel = 1000.0f; // m/s^2: a hard start or stop lets go at once (2026-12-01: was 30 - the planted foot slid 2 - 3.6 m/s through a reversal; now held, and a recovery step when it falls too far behind)
    // (2027-01-02) A FOOT THAT PUSHES OFF ROLLS OVER ITS BALL: what stays on the ground is the ball, the ankle comes up and goes forward over
    // it. Held by the ankle, the leg was dragged out to its full length behind him and the knee snapped 20 degrees in the frame it was let go
    // (at 1.35 m/s its bend at the toes' leaving was 7 degrees; people walking: 35 - 40). 1 = so, 0 = held by the ankle, as it was.
    float roll_over = 1.0f;
    float foot_lock_break = 0.22f;       // metres a held foot may lag before it is let go
    float lock_reach = 0.65f;            // share of the leg's length a held foot may be from its hip (across the ground) before it is let go (0 = no limit)
    float pivot_step_min = 0.06f;        // metres: recover_step_min through such a pivot
    float pivot_warp_rate = 9.0f;
    float pivot_break = 0.45f, pivot_accel = 8.0f;    // metres a planted foot is held while the body accelerates harder than pivot_accel m/s^2 (fully at twice it): the plant of a change of direction
    float pivot_yaw_rate = 0.0f;         // (2026-12-12, "gait4") rad/s of the body's turn that is a plant pivot as well (0: off; anim/player_tuning.h sets the player's)
    // DISTANCE-MATCHED STOPS (2026-12-12, "gait4"): the keys let go, a stop the playing clip has ahead is played by the way left
    // (character_animator.cpp lower_body); its standstill is where the root speed falls under stop_match_end m/s
    bool  stop_match = false;
    float stop_match_end = 0.15f;
    float stop_match_reach = 1.2f;       // ... and only a stop whose way is at most this many metres longer than the controller's (skipped into: a blended jump)
    // THE PLANT PIVOT OF A TURN ABOUT (2026-12-12, "gait4"; lower_body): the travel or the wish more than turn_pivot_angle off the
    // facing at over turn_pivot_speed m/s holds the search off for turn_pivot_time s and the planted foot as a pivot (0: off)
    float turn_pivot_time = 0.0f, turn_pivot_angle = 2.09f, turn_pivot_speed = 1.0f;
    float turn_pivot_flat = 0.04f;        // (gait5) the ground within 0.6 m no more than this off level (m), else no pivot
    bool  turn_pivot_air = false;         // (gait5) true: a pivot may start with both feet off the ground (a run strafe's reversal: nothing to pivot on, 1.2 -> 3.6 cm/s)
    bool  turn_pivot_setoff = true;       // (gait5) also a set-off the other way after a stop and a turn in place - on since 2026-12-14 ("ramppivot": the lab, new meter: ramp20 21.3 -> 2.5 cm/s, stairs 11.3 -> 11.5, pop 31 -> 23 cm; docs/animation/lafan.md)
    bool  touchdown = true;              // a foot taken hold of is held where it was drawn the frame before, not where the pose has it now (round 3, 2026-12-02)
    float touchdown_share = 0.15f;        // ... by at most this share of what a held foot may lag at that pace (foot_lock_break .. _fast)
    bool  reach_keep = true;             // a foot not held is kept within lock_reach of its hip (below 5 m/s; and in a recovery step)
    float foot_release_halflife = 0.09f; // seconds: a foot let go eases back to where the pose has it
    // SOFT LEGS (2026-12-12, "gait2"; vibe_animgait motion): the legs' IK eases off over the last leg_soft share of the leg's
    // length instead of stopping dead at 0.998 of it. A held foot falls behind the pose's in the push-off (the capture's ankle
    // rolls forward over the toes while its contact still says "down"); the leg was driven to the stop, straight, for the
    // whole of it, and when the hold let go the knee caught up with the capture's bend at once - 17 - 19 degrees in one frame
    // at every step of a walk since the cook straightened the knees (c23fe74c), 30 at a sprint. 0.02 (LaFAN cook v2, the
    // largest change of a joint's turn between frames): walk 18.8 -> 11.6, run 18 -> 10.1, a start and stop 22 -> 10.9, the
    // slope 16.6 -> 10.3 degrees; the feet slide no more; the carrying knee 2 degrees more bent on average (16.3 -> 18.4 at
    // the walk - 0.03 halves the pops further but gives 4). 0: the old dead stop.
    float leg_soft = 0.018f;
    float recover_step_min = 0.15f;      // (0.20 until 2026-12-25: at a run a hold lets go at 17 cm, and that foot was dragged for three frames before it stepped) metres: a held foot let go further than this from its place steps there (lifted), not slides
    // THE FREE FOOT IS CARRIED (2026-12-25): what a held foot, a stride, a warp and the ground ask of a leg can jump from one
    // frame to the next - a hold let go, a clip changed. A foot off the ground answers with no more than this acceleration
    // (m/s^2, at a walk and at a sprint; a captured swing stays under it), and what it could not follow is an offset with its
    // own speed that dies away over carry_halflife (as the inertializer does for the joints). 0: off.
    float carry_accel_walk = 50.0f, carry_accel_run = 220.0f, carry_halflife = 0.06f, carry_max = 0.20f, carry_plant = 0.10f;      // (carry_max: metres it may be behind)
    // (carry_plant: a carried foot that lands stands where it is drawn, up to this far (m) beyond what it carries: through a turn
    //  about the pose's own foot has moved on as well, and the plant slid after it)
    // A STEPPING FOOT IS AS HIGH AS ITS WAY ASKS FOR: metres of lift per metre from where it stood or to where it lands (the
    // nearer of the two), at most step_height. The leg's reach may pull it off its place before the step's own lift has come.
    float step_clear = 1.35f;
    float free_leg = 1.2f;               // share of a leg's length a foot that is not held may be from its hip, unless the pose has it further: past it the foot comes UP (toe-off), the knee keeps a bend
    float heel_ground = 0.9f;            // share of the higher ground behind the body a heel swung up there is not lifted by (downhill it went into the sprinter's hip)
    float sink_reach = 0.965f, sink_max = 0.06f;      // a held foot further off than this share of its leg brings the hips down to it (at most sink_max metres), up to a slow run
    float knee_accel = 180.0f;           // rad/s2: how fast the speed of a knee may change at a walk (0: no limit); four times that at a run - see THE KNEE HAS A SPEED OF ITS OWN
    float leg_soft_run = 0.02f;          // leg_soft more at a run
    float aim_stance = 1.0f;             // standing and aiming, one foot ahead of the other (feet()); 0 side by side
    float aim_walk_up = 0.021f;          // m the hips are higher walking with a gun up (feet())
    float run_fold = 1.78f;              // radians the trailing knee folds on the run at most, something in the hands (feet(); 0.30 more in a sprint)
    float step_plant = 0.84f;            // share of a step at which the foot is down: held in the world from there (1: as before, dragged along with the body for the rest of it)
    float slow_clip_stride = 1.35f;      // the stride a take that hardly travels (a pivot, a stop's last step) is stretched to at most (max_stride from 2 m/s on)
    float warp_halflife = 0.08f, warp_max_rate = 5.5f;      // the legs' turn to the travel: a spring, and no faster than this (rad/s)
    // MEASURED ON RECORDED PEOPLE (2027-01-01; docs/animation/real_people.md, tools/anim/real_gait.py)
    float step_sway = 1.0f;              // share of the step's own swing of the hips, aside and round, that the clips' roots took (motion_db.h StepSway)
    float step_in = 0.042f;              // metres each foot of a walk comes in toward the line of travel (never closer to it than step_in_least)
    float step_in_least = 0.06f;
    float stroll_elbow = 0.44f;         // radians a free arm's elbow is bent at least, walking
    float swing_fold = 0.15f;            // radians more bend in the knee of a walk's swinging leg (the cook took 8 degrees off every bend: retarget.h knee_unbend)
    float step_half_min = 0.0f;          // (gait6) metres: at a run each foot at least this far out from the hips' line of travel, its own side (0: off)
    float recover_step_time = 0.16f;     // seconds such a step takes (at least; and no faster than recover_step_speed)
    float recover_step_speed = 3.0f;     // m/s a recovery step covers its way at most on average (a 0.5 m step in 0.16 s bent the knee at 44 rad/s)
    float lock_max_warp_rate = 6.0f;     // rad/s (through a pivot - pivot_accel - up to pivot_warp_rate: at 6 a strafe flip at a run let both feet go and skated 1.1 m/s; 9 everywhere snapped a steady diagonal sprint's knee, 46 rad/s): the orientation warp swinging the legs faster than this lets a held foot go (2 until the recovery step)
    float foot_ground_range = 0.40f;     // metres up / down a foot follows the ground
    float land_dip = 0.022f;             // metres of pelvis dip per m/s of impact
    float max_land_dip = 0.14f;          // (0.28 while the feet went down with the hips - into the ground; the knees take it now)
    // TURN IN PLACE (2026-12-01): standing, the hips and legs stay where they face in the world while
    // the facing turns (the spine takes the twist); past turn_start - or a smaller twist held still
    // for a moment - they turn after it at turn_rate, and the feet STEP round (each held foot that
    // has fallen step_trigger behind its place is lifted over step_time, one foot at a time).
    bool  turn_in_place = true;
    float turn_start = 0.70f;            // radians the hips are left behind before they turn
    float turn_max = 1.40f;              // radians they are left behind at most (beyond, they are dragged round)
    float turn_rate = 4.5f;              // radians a second the hips turn in place
    float step_trigger = 0.10f;          // metres a held foot may be off its place, standing, before it steps
    float step_time = 0.26f;             // seconds a step takes
    float step_height = 0.08f;           // metres a stepping foot is lifted at most
    // FIRST-PERSON WEAPON MOTION (2026-12-01): what the player's own weapon (and the hands on it) does
    // with the body - lag behind a turn of the view and behind a change of speed, a bob in step with
    // the hips of the gait (so with the footfalls), the sprint pose, the jump and the landing. 0 = none.
    float fp_motion = 1.0f;
    // FIRST-PERSON CAMERA BOB (2026-12-01): at each foot plant of the played gait the camera dips,
    // sways a little toward the planted foot and rolls a hair, then comes back (critically damped).
    // Scales with the speed; aiming takes 80 % away. 0 = none. The caller moves its camera by
    // fp_camera_bob().
    float fp_camera_bob = 1.0f;
    float jump_pose = 1.0f;              // the player from outside: push-off, knees up, and how much the legs give on landing (jump_pose.h)
    float airborne_pose_strength = 1.0f; // 0 = keep standing pose in the air (comparison)
    float air_sway = 1.0f;               // movement of the limbs through a long fall
    bool  shoulder_weapon = true;        // seen from outside, the rifle's butt is in the shoulder (off: where the player's own view has it)
    float shoulder_up = 0.16f;           // radians a collarbone is raised over the bodies' own low one while its arm hangs, seen from outside (arms() THE SHOULDER STAYS UP; 0: off)
    float clav_drop_max = 0.05f;         // radians a collarbone may sink under the pose's own when a reach turns it (anim/shoulder_girdle.h kMaxDrop; < 0: no floor, as before 2026-12-10)
    // (2026-12-12, agent "aimgrid2"; docs/animation/aim_grid.md "The shoulder") radians a collarbone may RISE over the pose's own
    // when arms() turns it - to the butt (shouldered) or toward a far hand (the girdle). < 0: no ceiling (as before: 25 - 50
    // degrees of shrug aiming). What the shoulder may not give, the head, the neck and the chest give: stock_weld.
    float clav_lift_max = 0.18f;
    // (2026-12-12, aimgrid2) shouldered, seen from outside: how much of the eye's height over the butt's pocket that the
    // collarbone may not give is taken by bringing the face down onto the stock - the chest, the neck and the head pitched
    // forward a little each (arms() step b2; 0 = off: the head stays upright and the rest is the collarbone's, as before)
    // (2026-12-24: 0. The gun sits higher in the shoulder instead - WeaponDef::shoulder_pocket.y 0.055, was 0.03, and further forward with the eye: the butt's toe in
    //  the pocket, the sight nearer the eye. The neck leans 15 degrees, was 27, the trunk 4, was 9; eye and butt nearer too)
    float stock_weld = 0.0f;             // (the neck's and the head's part since aimgrid3; 1 until aimgrid4: the head 19 degrees down on the chest - hunched from behind; 0.3: about 11, with WeaponDef::l_roll_twist 2.1 for the support wrist)
    // (2026-12-12, aimgrid2) a rifle's arms: their bones turned about themselves as the drawn body's are (anim/arm_swivel.h
    // settle_rolls: half the hand's turn about the forearm in the forearm). 0 = the whole turn in the wrist, as before.
    float arm_settle = 1.0f;
    // (2026-12-12, aimgrid5) shouldered, seen from outside: the face (the head's forward) is kept no lower than the line of sight
    // less this (radians). < 0: no floor (as before: at a level aim the face pointed 46 degrees under the horizon).
    float ready_face = 1.0f;             // a player's gun down: the face lifted to where he looks (0 = as captured, 17 degrees down)
    float fight_posture = 1.0f;          // leaning into the gun, the face along it (posture_layer.cpp; 0: as the pose comes)
    float face_below_line = 0.26f;       // (arms(): after the head's turn onto the sight, step f)
    bool  debug_head = false;            // (2026-12-12, aimgrid5) AnimDebug::head_stage: the head's pitch on the chest after each stage (VIBE_LOG_AIMHEAD)
    // (2026-12-12, aimgrid3) shouldered, seen from outside: the rifle turned about its rear sight until its BORE goes through the
    // aim point (arms() step h; the line of sight runs parallel to it the sight's height above). 0 = the sight line on it and
    // the bore beside it (as before: 2 - 4 degrees off a point a few metres away).
    float bore_to_point = 1.0f;
    // (2026-12-13, agent "aimdown"; docs/animation/aim_grid.md "Aiming down") seen from outside, the line the gun is held on (sight
    // and bore) goes no steeper down than aim_line_down (80 degrees) - eased in over aim_line_knee (10) above it - however far
    // the view goes (to -89 degrees); the shouldered pose and the own view's support elbow work in the view's frame eased the
    // same way. The body follows the aim only to aim_pitch_down (70 degrees); past it a gun kept on the crosshair turned in
    // front of a still trunk, and the arms holding it went over the top: elbows round the shoulder, both hands 20 cm in a step.
    // Past the knee the drawn barrel points short of the crosshair. < 0: no limit (as before).
    float aim_line_down = 1.40f, aim_line_knee = 0.17f;
    // THE GUN COMES TO THE ARMS (2026-12-10, agent "guns2"; character_animator.cpp arms): seen from outside a rifle whose grips
    // the drawn body's arms (in.body_rest) cannot hold is turned about its butt (gun_turn_max radians at most) and moved
    // (gun_move_max m) toward the shoulder that is short; an arm counts as reaching to gun_arm_reach of its length; a
    // trigger hand nearer its own shoulder than gun_near (m) pushes the gun out. false: the gun where the butt's anchor puts it.
    float stow_halflife = 0.07f;         // seconds (a spring: there in about 0.3 s)
    bool  gun_to_arms = true;
    float pistol_girdle = 0.07f;      // m the shoulders come forward to a pistol held out: it is that much further than the arms alone reach
    float gun_turn_max = 0.25f, gun_move_max = 0.12f, gun_arm_reach = 0.90f, gun_near = 0.16f;
    float gun_slide = 0.05f, gun_girdle = 0.02f;      // (m: what the support hand's slide back along the fore-end and the shoulder's coming forward are counted on for before the gun turns)
    float gun_halflife = 0.10f;          // seconds: the gun's move and turn toward the arms, eased
    bool  stride_warp = true, orient_warp = true, foot_ik = true, foot_lock = true, hand_ik = true;
};

struct BaseOverride;                     // (anim/mbricks_hook.h)

namespace stance { struct Stance; struct Hull; struct Skull; struct Layer; }
namespace limb { struct Body; }
// HOW SOMEBODY STANDS (anim/stance.h, stance_layer.cpp): a row of the table of postures, on which leg, whose own small differences, and this body's shapes.
struct StanceAsk {
    const stance::Stance* row = nullptr; bool left = false; uint32_t who = 0;
    bool says = false;      // he speaks or laughs: the clip's way of turning the trunk and the head, on these legs and with these arms
    const limb::Body* flesh = nullptr; const stance::Hull* hull = nullptr; const stance::Skull* skull = nullptr;      // (these three: given for everybody near by, standing so or not - his gestures)
};

struct CharacterAnimationInput {
    game::TraversalPose traversal{};
    float listen_nod=0.f, weather_tuck=0.f;
    float walk_glance=0.f; // signed attention to the person beside us
    float bump=0.f, queue=0.f, wall[2]{};
    float stop_in=-1.f;
    bool share_sample=false;
    float pass_side=0.f, give_way=0.f; // local side of a close pedestrian, braking intent
    float     dt = 0.0f;
    // A BASE POSE FROM ELSEWHERE (2026-12-10, MotionBricks for the player: anim/mbricks_hook.h). On foot only: it takes
    // the place of the motion matcher's pose by its weight, before every layer (lean, aim, feet, arms, hands, face).
    const BaseOverride* base_override = nullptr;
    glm::vec3 position{0.0f};            // world: the model's origin (on the ground under the body)
    glm::vec3 velocity{0.0f};            // world
    glm::vec3 desired_velocity{0.0f};    // world, horizontal: wish direction x wish speed
    glm::vec3 ground_velocity{0.0f};     // world: what the character stands on moves like this
    // THE WAY AHEAD FROM THE CALLER (2026-12-11, agent "npcturn"; anim/future_path.h - the NPC people: their planned way, or
    // their drawn motion carried on). has_future: the motion matcher is asked with `future` (the character frame, as
    // predict_trajectory gives it) instead of the path predicted from the controller's movement model, and the trunk leans
    // into the turn that is coming (AnimTuning::turn_lean_ahead). turn_start >= 0: radians of twist after which the hips
    // follow the facing in a turn in place (AnimTuning::turn_start otherwise) - an NPC's start or arrival turns on its feet.
    // THE DRAWN BODY'S OWN PACE (2026-12-12, agent "gait2"; anim/pace_sync.h - the player in third person on foot): `velocity`
    // is the drawn root's, `pace_vel` / `pace_acc` the human-pace spring's (world), and the matcher's prediction runs that
    // spring (start / stop times, turn rate) instead of the capsule's 40 m/s^2.
    bool       pace = false;
    glm::vec3  pace_vel{0.0f}, pace_acc{0.0f};
    float      pace_start_time = 0.40f, pace_stop_time = 0.35f, pace_turn_rate = 7.0f;
    // THE BODY TURNS TO ITS TRAVEL (2026-12-12, "gait2"; tps.cpp, third person not aiming): the prediction turns the facing
    // toward the predicted travel (face_halflife, as tps.cpp springs it) and the wish with the VIEW's turn (view_yaw_rate,
    // smoothed by the caller) - not with the body's.
    bool       face_travel = false;
    float      face_halflife = 0.12f;
    float      view_yaw_rate = 0.0f;
    bool       has_future = false;
    Trajectory future{};
    float      turn_start = -1.0f;
    float     facing_yaw = 0.0f;         // the body's and the aim's yaw (0 looks down -Z, + turns right)
    float     aim_pitch = 0.0f;          // + up
    // AIM OFFSET (2026-12-01, third person): the aim's yaw from facing_yaw (radians, + right). The
    // chest twists to it over the three spine joints (AnimTuning::spine_aim_weights), the weapon
    // frame turns with it; the hips and legs stay on facing_yaw (the caller turns facing_yaw when
    // the twist grows too far: a turn in place). 0 for everybody who faces the aim.
    float     aim_yaw = 0.0f;
    // What the rifle's line must pass through (model space), when the caller knows it: the weapon
    // is turned about its butt so the bore goes through it exactly (the eye's aim is a few cm off
    // the shoulder's - at 10 m about a degree). Weighted by how far the rifle is up (aiming, a
    // fresh shot); a point within 0.5 m of the muzzle or behind it is ignored.
    bool      has_aim_point = false;
    glm::vec3 aim_point{0.0f, 1.5f, -10.0f};
    bool      aim_point_always = false;  // ... also at the ready (hip fire): the rifle held low but pointed at it
    // Seen from outside, AIMING (`aiming`) a rifle is the shouldered pose: the butt in the shoulder's
    // pocket, the line of sight through the aim point (or 60 m along the aim without one), the head
    // down onto the stock, the eye eye_relief behind the sight (CharacterAnimator::arms). Players
    // (the own third-person body and other players' copies); off for the NPC world's people.
    bool      sight_aim = false;

    bool      grounded = true;
    bool      swimming = false;
    swim::Input swim;                    // ... and where the water is (anim/swim_pose.h, swim_layer.cpp)
    bool      wants_jump = false;
    float     crouch = 0.0f;             // 0 standing .. 1 lowest
    float     stoop = 0.0f;              // radians the trunk is bent forward from the hips, the face kept up by half of it (npc/cover_stance.h)
    float     gun_lift = 0.0f, gun_back = 0.0f;      // m: the gun held higher than before the eyes, and nearer: over a cover he stays down behind (npc/cover_stance.h Blind)
    bool      kneel = false;             // on one knee, the gun's side down (anim/kneel.h; the eye comes down with it: eye_local)
    float     kneel_low = 0.0f;          // ... 0 upright on it .. 1 sat back on the heel
    bool      look_quick = false;        // (what he looks at is found with a snap of the head: somebody under fire looks round)
    float     lean = 0.0f;               // the trunk leaned over to his right (+) or left, radians: out past a corner (npc/cover_stance.h)
    float     gravity = 25.0f;
    glm::vec3 eye_local{0.0f, 1.6f, 0.0f};             // the eye in model space (the weapon hangs on it)
    float     stand_eye_height = 1.6f;
    HeldItem  held = HeldItem::Rifle;
    glm::vec3 torch_pos{0.0f}, torch_fwd{0.0f, 0.0f, -1.0f}, torch_right{1.0f, 0.0f, 0.0f};   // model space, HeldItem::Torch
    uint32_t  shot_seq = 0;              // counts shots; a change kicks the recoil
    uint32_t  reload_seq = 0;            // counts reload starts
    uint32_t  hit_seq = 0;               // counts hits taken; a change makes the body flinch
    // Killed: 0 -> 1 over the moment before the body is the physics' (a ragdoll). The legs give,
    // the torso goes the way the last shot went (hit_dir), the head drops, the weapon sinks.
    float     dying = 0.0f;
    glm::vec3 hit_dir{0.0f, 0.0f, 1.0f};  // model space: the way the shot travelled
    game::InjuryMotion injury{};
    const game::LandingPose* landing = nullptr;
    game::TrafficPose traffic{};
    float     hit_power = 1.0f;          // 1 = an ordinary hit
    // A BULLET'S IMPACT (2026-11-30): where it struck (model space) and its push; a change of
    // impact_seq gives the struck bone and the ones above it a turn, r x J over each one's reach
    // (impact_layer). Every mode - on foot, seated, in a clip (a death reaction) - takes it.
    uint32_t  impact_seq = 0;
    bodyhit::Site impact_site{};
    bool      vehicle_bump = false;         // low-speed contact while still on foot
    glm::vec3 impact_point{0.0f};
    glm::vec3 impact_dir{0.0f, 0.0f, 1.0f};
    float     impact_power = 0.0f;           // 1 = a rifle bullet; 0 = none
    bool      impact_limp = false;           // the body is dying: it does not come back from it
    int       fall_take = -1;                // fall_reaction.h, -1 outside the reaction
    float     fall_phase = 0.f, fall_side = 1.f;
    bool      reloading = false;         // false while a reload runs = it was interrupted
    // Aiming (the player holds the aim button): the rifle is up in the shoulder, the head on the
    // sights. Not aiming it is carried at the ready - lower, canted, the muzzle down until a
    // shot is fired from the hip. Default true: the stance everything had before there were two.
    bool      aiming = true;
    // Carried, not held at the ready (0 .. 1): the low ready of somebody running with a rifle he is
    // not about to use (WeaponDef carry_*). A shot brings it level for hip_fire_hold, then it goes
    // back; aiming overrides it. Followed in about a quarter of a second.
    float     carry = 0.0f;
    // At the wheel of a vehicle: the pose is a driver's - the model's hips where they are at
    // rest (the caller puts them on the seat), the legs forward to the pedals (seat_legs: 0 an
    // upright seat, 1 a low one with the legs stretched out), the hands on the wheel's rim.
    bool      seated = false;
    glm::vec3 seat_hand_l{0.0f}, seat_hand_r{0.0f};      // model space: where the wrists go
    float     seat_legs = 0.0f;
    // What the car itself knows of its seat (SeatExtras, below; take_seat() fills these). Model space.
    //   seat_wheel: the hands HOLD a wheel. seat_hand_* are then points on its rim (not
    //     wrists), seat_hub is its middle and seat_axis the column, pointing at the driver: the
    //     palm lies on the outside of the rim, the knuckles along it, the fingers round it.
    //   seat_feet: the feet have places. seat_heel_* on the floor, seat_ball_* where the ball
    //     of the foot presses (the accelerator's pad; the floor or the foot rest).
    //   seat_back: degrees the backrest leans back (negative: as seat_legs says, as before).
    //   seat_steer: -1 .. 1, how far the wheel is turned to the right (the head goes into the bend).
    bool      seat_wheel = false, seat_feet = false;
    glm::vec3 seat_hub{0.0f}, seat_axis{0.0f, 0.0f, 1.0f};
    glm::vec3 seat_heel_l{0.0f}, seat_ball_l{0.0f}, seat_heel_r{0.0f}, seat_ball_r{0.0f};
    float     seat_back = -1.0f, seat_steer = 0.0f;
    //   seat_lie_l / seat_lie_r (2026-12-06; with seat_feet): LYING with the legs out - a sunbed, a towel. Above 0 the
    //     ankle is slid along the line from the hip through its place until the leg is stretched to this share of
    //     its length (0.97 nearly straight, 0.88 a knee a little drawn up). Legs differ in length by build: a heel
    //     at a fixed distance gave everybody both knees in the air. The head then rests back with the trunk
    //     instead of being held level.
    float     seat_lie_l = 0.0f, seat_lie_r = 0.0f;
    //   seat_fingers_* / seat_palm_* (2026-12-10; model space, zero = not given): a hand that LIES somewhere - on the
    //     belly, on a mattress - has its fingers along the first and its palm facing the second (what it lies on).
    //     Without them the hand points forward and a little down in the MODEL's space, which is a hand on a knee on an
    //     upright seat and a hand sticking up into the air on a body tipped back to lie.
    glm::vec3 seat_fingers_l{0.0f}, seat_fingers_r{0.0f}, seat_palm_l{0.0f}, seat_palm_r{0.0f};
    // (the same in the caller's space - the world - brought into the model's)
    using SeatExtras = ::vibe::anim::SeatExtras;      // (anim/seat_extras.h)
    void take_seat(const SeatExtras& e, const glm::mat4& to_model) {
        auto pt = [&](glm::vec3 p) { return glm::vec3(to_model * glm::vec4(p, 1.0f)); };
        seat_wheel = e.wheel; seat_feet = e.feet;
        seat_hub = pt(e.hub); seat_axis = glm::vec3(to_model * glm::vec4(e.axis, 0.0f));
        seat_heel_l = pt(e.heel_l); seat_ball_l = pt(e.ball_l); seat_heel_r = pt(e.heel_r); seat_ball_r = pt(e.ball_r);
        seat_back = e.back; seat_steer = e.steer;
    }
    // AN ACTION: something done once, from a clip played by name (IAnimationRuntime::find_clip;
    // clips tagged kTagAction) instead of locomotion - sitting down, getting up, getting into
    // a car. The caller owns its time (action_time, seconds into the clip) and where the model
    // stands; the clip's own travel from its first frame is kept (the body really steps back
    // on to the seat). The change into it, between two of them and out of it is inertialised.
    //   Motion warping: with action_warp the hips are carried, over the clip, to
    //   action_hips (model space) - the seat this chair really has, not the one the capture
    //   had. action_warp_from_start: the clip BEGINS there instead (getting up).
    //   Full-body follow-through: feet that stand on the ground stay where the clip put
    //   them while the hips are moved (the legs are solved again).
    ClipId    action_clip = kNoClip;
    float     action_time = 0.0f;
    bool      action_warp = false, action_warp_from_start = false;
    // The clip's own travel is taken out again over its length, so that it ENDS where the
    // model stands (getting up from a seat: the caller has the character standing at one
    // known place afterwards, wherever the capture walked to).
    bool      action_end_at_origin = false;
    // LOOPS. action_in_place: the clip's travel over the ground is left out altogether - the
    // caller moves the model (a way of walking played round and round while the character is
    // walked along its path). action_warp_full: the hips are at action_hips for the whole
    // clip, not carried there over it (somebody who sits, eating: every loop on the seat).
    bool      action_in_place = false, action_warp_full = false;
    // action_steps (2027-01-02): what the warp adds over the ground is WALKED, a step of each foot while he is up - before he lets himself down on
    // the seat, after he has risen from it. Without it hips and feet are carried over there together: a glide of up to a metre.
    bool      action_steps = false;
    // THE BACK OF THE SEAT (seat_rest.h; with action_warp_full): how far behind the seat's point its back is at the seat's height (m) and
    // the tangent it leans back with; the trunk comes up to it, never through it. seat_rest.h kNoBack: nothing there to lean on. < 0: not known.
    float     back_rest_at = -1.0f, back_rest_lean = 0.0f;
    // DANCES (2026-12-31, the owner: "in the beach people dance the arms are sometimes too far behind"). action_fade > 0: this clip is a closed loop
    // danced on without end. Into it from anything else: out of the pose he had. When it starts over nothing is blended (it was, with the arms' speed carried on: they overshot by up to half a metre every
    // four seconds), and from one dance into another the old one goes on while the new one comes in over that many seconds - never an arm thrown on
    // with the speed of the dance before.
    float     action_fade = 0.0f;
    // ON A STOOL (2026-12-10, agent "guns3"): the seat is higher than the clip's own (the bar clips were made on a stool 0.52 m
    // high, the game's are 0.75 - 0.78): the feet go up with the hips - onto the stool's ring - instead of staying on the floor.
    // Held on the floor, a leg 0.23 m short ran straight down to it: the guest stood at the counter (the owner's tour).
    bool      action_feet_up = false;
    glm::vec3 action_hips{0.0f};
    // Something worth a look (another player), model space; the head turns to it now and then
    // while the character is not aiming. `variation` makes two characters not move in step.
    // THE FACE'S EXPRESSION, the part the face's bones make (the mouth's shape is the engine's:
    // cube_skin.vert): the jaw open (radians), the brows up (-1 .. 1; 1 = 4.5 mm), the lids
    // (-1 wide open .. 0 .. 1 nearly shut). Eased here; a hit, dying and a blink come on top.
    float     face_jaw = 0.0f, face_brow = 0.0f, face_lid = 0.0f;
    bool      has_look_at = false;
    glm::vec3 look_at{0.0f, 1.6f, -5.0f};
    uint32_t  variation = 0;
    // ---- LIFE LAYERS (see the top of this file; PersonStyle in person_style.h) ----
    // individuality: how much of this person's own posture (person_style(variation)) is put on
    //   top of what is played. 0 = nobody in particular (the players' soldiers).
    // life_on_clip: an action clip or the seat pose also breathes, shifts its weight, looks
    //   and fidgets, as locomotion always does. Off for something done once (sitting down).
    // look_weight: how much of the time the head goes to look_at (1 = now and then, 2.5 = most
    //   of the time: who is talked to; 4 and more = fixed on it). look_id: what is looked at -
    //   a change is something new that catches the eye soon.
    // fidgets: how often a hand goes to the head or the wrist by itself (0 never, 1 every
    //   quarter of a minute or so). fidget_arms: which hands are free for it (1 left, 2 right).
    // gesture + gesture_seq: one asked for (a change of gesture_seq starts it).
    // layer_clip: a clip over part of the body (layer_mask) while the rest goes on as it was -
    //   an upper body that talks on legs that sit, a head that looks about on a body that
    //   walks. The animator owns its time (layer_rate) and its coming and going; it is played
    //   round and round and let go for a moment where it wraps.
    // action_mirror: the action clip is played left for right.
    float     individuality = 0.0f;
    bool player_motion = false, sprint_requested = false;  // local and network player controllers
    bool pedestrian_motion = false;
    float walk_rate = 0.f; // positive for a speed-driven in-place walking loop
    WalkStyle walk_style = WalkStyle::Natural;  // civilian locomotion only
    // presence 0 .. 1: standing tall (posture.h upright_turns) - a straight back, an open chest, the shoulders back, the
    //   chin level - on top of whatever is played. The local player in a talk; 0 = as the takes stand.
    float     presence = 0.0f;
    bool      life_on_clip = false;
    float     look_weight = 1.0f;
    uint32_t  look_id = 0;
    // THE HELD LOOK (2026-12-11, agent uniform; a story scene's `gaze` - Ritler looking out of the bus's window): the head
    // turned to a set way and held there, whatever the clip or the seat does - head_look_yaw / _pitch radians from the
    // body's forward (model -Z; + yaw to the right, + pitch up), head_look_w 0 .. 1 how much (eased by the animator, so a
    // switch in one frame still turns as a head does). Shared by the chest, the neck, the head and the eyes, within a
    // neck's reach (anim/look_split.h: how it is shared, look::kYawMax, kPitchUp / kPitchDown). Runs when the idle look does not (seated, a clip).
    float     head_look_w = 0.0f, head_look_yaw = 0.0f, head_look_pitch = 0.0f;
    // (the look is a player's crosshair - body_drive.h step: it follows at the pace of somebody who means it, reaches further
    //  up and down, and leaves the head to a seat, a clip, a swim and a fall)
    bool      head_look_aim = false;
    float     fidgets = 0.0f;
    uint8_t   fidget_arms = 3;
    Gesture   gesture = Gesture::None;
    uint32_t  gesture_seq = 0;
    glm::vec3 gesture_at{0.0f, 1.2f, -1.0f};   // model space: what Gesture::Point points at
    // CALM TALK (2026-12-08, the owner: "when people talk, don't let the arms move so erratically ... calm movements"):
    // gesture_amp: how far the arm goes from where it was toward the gesture's place (1 all the way; 0.4: a hand lifted a
    // little), and the size of the hand's stir within it; gesture_rate: the pace of that stir (1 as made, 0.5 half as
    // fast); gesture_blend: seconds the arm takes to go in and to come out again (0: the gesture's own, about 1 s).
    // Read when a gesture begins and while it plays; the defaults are the gestures as before.
    float     gesture_amp = 1.0f, gesture_rate = 1.0f, gesture_blend = 0.0f;
    // SPEAKING (2026-12-10; anim/speak_body.h): head_nod - radians the head dips (a nod with a stressed syllable), head_tilt -
    // radians it leans to its right (+) or left. Added after the look, not eased here (the caller's are); neck and head share them.
    float     head_nod = 0.0f, head_tilt = 0.0f;
    // AT A DESK (with `seated`, not at a wheel): seat_hand_* are the wrists over a keyboard, a
    // mouse or the desk - the hands lie flat, fingers forward. seat_typing 0 .. 1: how busily
    // the fingers go.
    bool      seat_desk = false;
    float     seat_typing = 0.0f;
    ClipId    layer_clip = kNoClip;
    LayerMask layer_mask = LayerMask::UpperBody;
    float     layer_rate = 1.0f, layer_weight = 1.0f;
    // layer_time >= 0: the CALLER owns the layer's time (seconds into the clip, not wrapped, no let-go at the ends) and
    // may change the clip at once - a passenger leaning out of a window plays car_lean_out by how far out he is,
    // car_lean_in coming back (2026-11-28).
    float     layer_time = -1.0f;
    bool      action_mirror = false;
    // HOLDING something that is not a weapon (a cup, a box, a bag - npc_world.cpp "WHAT THEY CARRY"):
    // each hand in hold_hands (1 left, 2 right) goes to its grip after everything else - hold_grip the
    // middle of the palm, hold_fingers the way the fingers point, hold_palm the way the palm faces,
    // model space - eased in and out by the animator (hold_halflife); hold_curl: how far its fingers
    // close round it (0 open .. 1 a fist). A hand let go goes back to what the layers below have.
    uint8_t   hold_hands = 0;
    bool      hold_exact = false;      // the grips are the clip's own hands' places (a bowler's ball): followed to the letter, not eased - at six metres a second the ease was a hand's length late
    glm::vec3 hold_grip[2]{};
    glm::vec3 hold_fingers[2]{ glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, 0.0f, -1.0f) };
    glm::vec3 hold_palm[2]{ glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(-1.0f, 0.0f, 0.0f) };
    float     hold_curl[2]{ 1.0f, 1.0f };
    // (which way the elbow points, for an arm that reaches down to a rail beside or behind: zero, as ever, down and out - which is the
    //  way such an arm itself goes, and the elbow then flew round it)
    glm::vec3 hold_elbow[2]{};
    // hold_hang (2026-12-25, a heavy bag): how much (0..1) the arm HANGS from its own shoulder, wherever that goes, instead of going to
    // hold_grip: nearly straight along hold_hang_way, the hand in line with the forearm, the fingers hooked. A hand held at a fixed
    // place beside a body that moves looked like a doll's.
    float     hold_hang[2]{};
    glm::vec3 hold_hang_way[2]{ glm::vec3(-0.1f, -1.0f, 0.0f), glm::vec3(0.1f, -1.0f, 0.0f) };
    // Blend toward a tucked, forward elbow as a hand comes in to the face.
    float     hold_tuck[2]{};
    float     hold_halflife = 0.12f;      // (how fast an arm goes to its grip and leaves it)
    static constexpr float kGripHalflife = 0.05f;      // (how fast a hand that holds follows a grip that moves: engine/car_entry.h shown)
    // hold_lean: radians the trunk leans to its left (+) or right (-) away from a weight carried in one hand (a bag: engine/
    // carry_bag.h) - shared over the three spine joints, the neck taking half of it back (the head stays near level); eased
    // in and out with the holding hands' weight (hold_layer.cpp).
    float     hold_lean = 0.0f;
    // hold_point (2026-12-13, agent "press"): a hand of hold_hands with this set POINTS - the index finger straight, the other
    // fingers and the thumb curled - and hold_grip is then where its INDEX FINGERTIP goes (not the palm), followed without the
    // grip's spring (the caller moves it smoothly: engine/press_motion.h, a lift button pressed).
    bool      hold_point[2]{ false, false };
    // hold_grasp (2026-12-23, the DJ's hands): 0 the palm on hold_grip, as above. 1 a PINCH: hold_grip is between the tips of the thumb
    // and the index finger (a knob, a fader). 2 FINGERTIPS: hold_grip is under the tips of the index and middle fingers, the hand
    // arched over them (a record). hold_tap: radians each finger is lifted (-) or pressed (+) at its knuckle, index first.
    uint8_t   hold_grasp[2]{ 0, 0 };
    float     hold_tap[2][4]{};
    // hold_shaped (2026-12-24): the hands go from one grasp to another - a knob, a record, a button (3: the index finger's tip, as
    // hold_point), the palm - without a jump: the fingers and the point of the hand that lies on hold_grip are eased. hold_open: how far
    // the fingers are opened to take something or let it go (0..1). hold_layer.cpp shaped_hand
    bool      hold_shaped = false;
    float     hold_open[2]{};
    // free_hands (2026-12-24): what the fingers of hands that hold nothing do over an action clip (its body had none), instead of the one
    // easy curl; free_flex / free_aside: the wrist bent toward the palm / the little finger on top of the clip's. The dancers: engine/party_hands.h
    bool      free_hands = false;
    HandPose  free_hand[2]{};
    float     free_flex[2]{}, free_aside[2]{};
    // hands_say: how much its owner speaks (0 .. 1, eased here): free hands in the air go with the words (anim/hand_sense.h)
    float     hands_say = 0.0f;
    // hold_posed: the fingers of a hand on its hold_grip (the palm, not a grasp) are hold_pose, not a closed hand: npc/hand_habits.h
    // THE PLACES FOR THE FEET (anim/footholds.h: a stair's treads, a bus's step), when the caller knows them. n 0: an ordinary walk.
    Footholds footholds;
    bool      hold_posed = false;
    HandPose  hold_pose[2]{};
    // hold_on_finger: 0 .. 3 - the right hand POINTS (hold_point[1]) at that finger's end of the left one, wherever it is (between two: on its way); hold_grip[1] is then only how far off it (model space)
    float     hold_on_finger = -1.0f;
    // THE HELD WEAPON'S ARMS OVER AN ACTION CLIP (2026-12-13, agent "pistol"). An action clip is the whole pose: until now the
    // weapon chain (the weapon's frame, the aim's upper body, both arms fitted to the grips) ran for locomotion only, and a
    // body that played a walk or an idle clip had its gun drawn at the model's origin with the arms swinging beside it. With
    // arms_over_clip (and something held) the chain runs on top of the clip: the legs, the hips and the trunk are the clip's,
    // the aim (when aiming) bends the upper body, the hands hold the gun. Off: as before (the player's own action clips).
    bool      arms_over_clip = false;
    bool      smooth_action_arms = false;  // test generated clips with noisy arm rotations
    // IN THE HOLSTER (a weapon with WeaponDef::holster): true - the gun is put away (the animator plays the holstering and
    // then holds it at the hip, the hands free); false - it is drawn (from the holster when `held` has just become the gun or
    // this was true before). The caller keeps `held` the gun until draw_weight() is 0, then may set it to None.
    bool      holstered = false;
    // RESTING THE FOREARMS on a surface in front of the body (a bar counter: npc_world.cpp "AT THE
    // BAR"). A clip made without the surface has the hands where ITS surface was - in the air, the
    // arms out straight. Each hand in rest_hands (1 left, 2 right) that the layers below have out in
    // front at about the surface's height is put on it: the wrist rest_wrist_up over rest_top (model
    // y), between rest_edge + 0.06 and rest_edge + rest_reach in front of the model's origin (model
    // -z), the palm down, the elbow bent down and out. A hand the clip lifts (a glass to the mouth)
    // or keeps in the lap is left as it is (eased by its height and how far in front it is).
    uint8_t   rest_hands = 0;
    float     rest_top = 1.0f, rest_edge = 0.45f, rest_reach = 0.16f, rest_wrist_up = 0.035f;
    // THE BODY THE POSE IS DRAWN ON (2026-12-10, agent "guns2"): its joints at rest, in the canonical skeleton's order and
    // units (the engine's build joints; empty: the canonical skeleton itself). The arms' reach to what is held is this
    // body's - its shoulder joints where its own collarbones put them, its own arm lengths and palm: the held gun is
    // brought to where THESE arms hold it (character_animator.cpp arms "THE GUN COMES TO THE ARMS").
    std::span<const glm::vec3> body_rest;
    // A POSTURE (2027-01-01): with a row here the body stands as that row says, worked out on body_rest - with an action clip
    // given too: only who speaks uses it (the arms, the trunk's turns). Another row: he steps into it (stance_layer.cpp).
    StanceAsk stance;
    // STOWED (2026-12-10, agent "guns2"): what is held is not in use - a talk, a shop. Seen from outside the rifle hangs at the
    // right side in the trigger hand, its muzzle to the ground, the support arm free (as the clip has it); in the player's
    // own view it goes down out of the picture. Eased (AnimTuning::stow_halflife).
    bool      stow = false;
    // A HANDGUN IN ONE HAND (2026-12-25, the owner: "arm is inside body. maybe when not aiming should wear pistol with just one hand. maybe few
    // variations"): seen from outside and neither aimed, fired in the last kOneHandAfter seconds nor reloaded, a gun without a stock is held in the
    // trigger hand alone and the other arm is the clip's. Which way: carry_hold(), another each time and now and then while he stands.
    bool      one_hand = false;
    bool      one_hand_now = false;      // (at once, whatever he did with it before: an officer who runs to the next cover needs the arm)
    bool      first_person = false;
    bool      teleported = false;        // position jumped: drop every world-space memory
    // THE FRAME MOVED (2026-12-02): the caller placed the model somewhere else than it would have by the motion
    // alone - sitting down ended and the model is now the seat's, getting up began and it is where the feet
    // are. `frame_shift` is last frame's model frame seen from this one's (inverse(model) * model_before):
    // what was shown is kept where it was in the world and blended out from there.
    bool      frame_shift_on = false;
    glm::mat4 frame_shift{1.0f};
    int       lod = 0;                   // 0 full .. 3 no pose (see anim_lod.h)
    // Height of the ground at a world (x, z); nullptr = flat at position.y.
    float   (*ground_height)(void* user, float x, float z) = nullptr;
    void*     ground_user = nullptr;
};

struct AnimDebug {
    float bank = 0.0f, bank_now = 0.0f, bank_ahead = 0.0f;      // a walker's lean into a turn: shown; asked by the turn he is in, by the one that comes (rad)
    float moving_aim[2]{};
    const char* mode = "ground";
    bool shared_sample=false;
    int   clip = -1;  float clip_time = 0.0f;  bool mirrored = false;
    MotionMatch match;  float current_cost = 0.0f;  bool fallback = false;
    uint32_t searches = 0, switches = 0, flights = 0, invalid_poses = 0;
    Trajectory traj;
    AirPhase air_phase = AirPhase::Ground;  float time_to_contact = 0.0f, impact = 0.0f;
    float rate = 1.0f, stride = 1.0f, warp = 0.0f, lean_roll = 0.0f, lean_pitch = 0.0f;
    float anim_speed = 0.0f, speed = 0.0f, inertial_energy = 0.0f, pelvis_offset = 0.0f;
    bool  contact[2]{}, locked[2]{};
    float lock_lag[2]{};      // metres a foot is drawn from where the pose has it (the foot lock's offset; tests, vibe_animgait)
    bool  stop_match = false; // a distance-matched stop is playing (gait4)
    bool  pivot = false;      // a turn about's plant pivot is under way (gait4)
    glm::vec3 foot_target[2]{}, hand_target[2]{};      // model space
    glm::vec3 grip_point[2]{};      // model space: where each held hand's palm centre belongs on what it holds (the support hand's as slid along the fore-end); a free hand: its wrist
    float clav_e0[2]{};       // each collarbone's elevation (radians, model space) as the pose had it before the arms' reach (anim/shoulder_girdle.h)
    float recoil = 0.0f, reload = 0.0f, equip = 0.0f;
    int   lod = 0;
    float update_ms = 0.0f, search_ms = 0.0f;
    // (2026-12-12, aimgrid5; AnimTuning::debug_head) the head's pitch on the chest (degrees, + up: the head's forward in Spine2's frame)
    // after each stage: the clip, + the captured aim, + upper_body (grid, spread, life layers), + arms (the shouldered pose), handed on
    float head_stage[5] = { 0, 0, 0, 0, 0 };
    float l_roll = 0.0f, l_roll_best = 0.0f;      // (2026-12-13, aimdown) the support hand's place round the fore-end (radians from l_palm's): eased, and the search's choice
};

class CharacterAnimator {
public:
    explicit CharacterAnimator(const AnimationSet& set);

    AnimTuning tuning;
    WeaponDef  weapon = default_rifle();

    void reset();
    // An action clip's travel from its first frame to `t` seconds (see CharacterAnimationInput::action_clip).
    Transform action_root(ClipId clip, float t) const;
    // On entry from a matched stride, find the corresponding step of the loop.
    float walk_phase(ClipId clip, bool mirror, float fallback, float rate, float dt) const;
    void update(const CharacterAnimationInput& in);

    std::span<const glm::mat4> model() const { return model_; }       // joint matrices, model space
    std::span<const Transform> local() const { return pose_; }
    // What is carried is drawn at  view frame * weapon_offset()  (recoil, reload, equip).
    const glm::mat4& weapon_offset() const { return weapon_offset_; }
    // Where the weapon is the moment a shot leaves it: as weapon_offset, but level (a weapon at
    // the ready comes level to fire) and before the recoil. What a tracer starts from.
    const glm::mat4& weapon_fire_offset() const { return weapon_fire_offset_; }
    // The weapon frame the hands were fitted to, in model space (tests, the grip log).
    const glm::mat4& weapon_frame() const { return weapon_frame_; }
    // What the head is doing (debug views, tests): 0 at rest, 1 looking to a side, 2 looking at
    // look_at, 3 a slow sweep.
    int   gaze_mode() const { return gaze_mode_; }
    float gaze_yaw() const { return gaze_yaw_; }       // radians, + right
    float gaze_pitch() const { return gaze_pitch_; }   // radians, + up
    // The face: how far the lids are shut (0 open, 1 shut), the eyes off straight ahead, the jaw open.
    float lids() const { return lid_; }
    glm::vec2 eyes() const { return glm::vec2(eye_yaw_, eye_pitch_); }      // radians: + right, + up
    float jaw() const { return jaw_; }                                      // radians
    // The life layers (debug views, tests): the gesture in hand and how far it is in (0 .. 1),
    // how far the clip over part of the body is in, this person's style.
    Gesture gesture() const { return gest_; }
    float   gesture_weight() const { return gest_w_; }
    uint8_t touching() const { return gest_touch_ > 0.5f ? uint8_t(1u << gest_side_) : uint8_t(0); }      // a hand on his own head, neck or chin (1 left, 2 right)
    float   layer_weight() const { return layer_w_; }
    const PersonStyle& style() const { return style_; }
    int   blinks() const { return blinks_; }
    // Model-space muzzle position and direction (effects; never hit registration).
    glm::vec3 muzzle_position() const { return muzzle_pos_; }
    // The magazine in the support hand through the middle of a reload: its place in the weapon
    // frame (drawn at view * weapon_offset * this), and whether there is one to draw.
    bool      magazine_in_hand() const { return mag_visible_; }
    glm::vec3 magazine_position() const { return mag_pos_; }
    glm::vec3 muzzle_direction() const { return muzzle_dir_; }
    // Third person, aimed through the sight: how far up (0 at the hip .. 1 at the eye), the eye to
    // the rear sight and the butt to the shoulder joint (metres; tests and logs).
    float sight_weight() const { return sight_w_; }
    float eye_to_sight() const { return eye_sight_; }
    float butt_to_shoulder() const { return butt_shoulder_; }
    float eye_off_sight_line() const { return eye_line_; }
    float eye_off_side() const { return eye_side_; }       // (+ right of the line of sight)
    float eye_off_up() const { return eye_up_; }           // (+ above it)
    float aim_grid_weight() const { return grid_w_; }         // how much of the aim pose grid is on this frame (0 .. 1; anim/aim_grid.h)
    float head_pitch() const { return head_pitch_; }          // radians, + up: where the head looks, shouldered
    float sight_line_pitch() const { return line_pitch_; }    // radians: the line of sight's pitch, shouldered
    float butt_to_shoulder_joint() const { return butt_joint_; }
    const AnimDebug& debug() const { return dbg_; }
    const AnimationSet& set() const { return set_; }

private:
    void apply_base_override(const BaseOverride& o);      // (anim/mbricks_hook.cpp)
    float base_w_ = 0.0f;                                 // the base override's weight this frame
    void lower_body(const CharacterAnimationInput& in, glm::vec2 v_local, float speed, float yaw_rate, float ground_dist);
    float walker_bank(const CharacterAnimationInput& in, float speed);
    void pelvis_and_warp(const CharacterAnimationInput& in, glm::vec2 v_local, float speed, float yaw_rate, glm::vec2 accel_local);
    void upper_body(const CharacterAnimationInput& in);
    // The aim's part of the upper body: the aim pose grid of the weapon's class and the procedural spread over spine, neck and
    // head. on_clip: over an action clip (arms_over_clip) - only as far as the aim is up, no crouch fold (the clip has its own).
    void aim_spread(const CharacterAnimationInput& in, bool on_clip);
    void traffic_layer(const CharacterAnimationInput& in);
    void injury_layer(const CharacterAnimationInput& in);
    bool flinch_layer(const CharacterAnimationInput& in);
    void upper_body_rest(const CharacterAnimationInput& in);      // (dying, the hit flinch, the face)
    float head_pitch_on_chest() const;      // (degrees, + up; AnimDebug::head_stage)
    // (2026-12-11) The upper body of a real aim (LaFAN1's lafan_aim_stand, cooked on this machine) under the aim, before the
    // grips are reached for: spine and collarbones. Nothing when the set has no such clip (the shipped database).
    void aim_data_layer(const CharacterAnimationInput& in);
    void moving_aim_layer(const CharacterAnimationInput& in, glm::vec2 local, float speed);
    void traversal_layer(const CharacterAnimationInput& in, float dt);
    glm::vec3 hand_plant_[2]{};
    bool planted_[2]{};
    float palm_reach_[2]{};
    glm::vec3 climb_sole_[2]{};
    bool sole_planted_[2]{};
    game::TraversalPose travel_{};
    float hill_ = 0.f, hill_v_ = 0.f;      // the slope along the way under the player, eased (rise over run): the trunk leans into it
    float travel_blend_ = 0.f;
    bool  travel_cut_ = false;           // another clip was laid over the body this frame: carried over at the end (post_)
    bool  source_cut_ = false;           // what makes the pose changed this frame - the matched walk, a clip, a posture (AnimTuning::carry_cuts)
    float post_half_ = 0.12f;            // how fast post_ lets go of what it carries now
    float motion_time_[2]{}, motion_weight_[2]{}, moving_blend_ = 0.f;
    float thigh_lead_ = 0.f;
    ClipId aim_clip_ = -2;                     // (-2: not looked up yet)
    float  aim_clip_t_ = 0.0f;
    std::vector<Transform> aim_src_;
    std::vector<glm::mat4> aim_model_;         // (scratch: the aim clip in model space)
    float  aim_delta_ = 0.0f;                  // (the clip's gun line against its root's facing, radians: taken off)
    void feet(const CharacterAnimationInput& in, glm::vec2 v_local, float speed, float accel);
    bool shoulder_up(const CharacterAnimationInput& in, int s);
    void arms(const CharacterAnimationInput& in);
    void seated(const CharacterAnimationInput& in);
    void swim(const CharacterAnimationInput& in);                       // in deep water (swim_layer.cpp)
    void action(const CharacterAnimationInput& in);
    // The life layers: `base` 0 locomotion, 1 the seat pose, 2 an action clip.
    void pedestrian_layer(const CharacterAnimationInput& in, float dt);
    void life_layers(const CharacterAnimationInput& in, int base);
    void free_motion(const CharacterAnimationInput& in, float dt, float walking);
    void ease_free_arms(const CharacterAnimationInput& in, float dt, float free);      // (what a loose arm never does: anim/free_arm.h)
    void posture_layer(const CharacterAnimationInput& in, bool sitting);
    void clip_layer(const CharacterAnimationInput& in, float dt);
    void seat_rest_layer(const CharacterAnimationInput& in, float dt, bool sitting);
    void gesture_layer(const CharacterAnimationInput& in, float dt, bool alive, bool sitting, bool moving);
    void look_layer(const CharacterAnimationInput& in, float dt, bool busy, bool moving, bool sitting);
    void hold_look(const CharacterAnimationInput& in, float dt);      // the held look (head_look_*): life_layers.cpp
    void footholds_layer(const CharacterAnimationInput& in, float dt);  // one foot to a tread (footholds_layer.cpp)
    struct { bool on = false, left[2] = { false, false }; int even = 0; float t = 0.f, shift = 0.f, shift_v = 0.f, climb = 0.f, climb_v = 0.f, arm = 0.f, arm_v = 0.f; glm::vec3 from[2]{}; Footholds last; } treads_;
    void hold_layer(const CharacterAnimationInput& in, float dt);       // hands on what is carried (hold_layer.cpp)
    void rest_layer(const CharacterAnimationInput& in);                 // forearms on a counter (hold_layer.cpp)
    void impact_layer(const CharacterAnimationInput& in, float dt);     // a bullet's push on the bones it reaches (character_animator.cpp)
    void fall_layer(const CharacterAnimationInput& in);
    glm::vec3 rest_from_[2]{};                                          // (the wrists as the layers below had them; model space)
    float rest_k_[2] = { 0.0f, 0.0f };                                  // (how much each was put on the surface)
    // A blend of two rotations that goes on the way it went last frame (steady_mix, hold_layer.cpp).
  public:
    struct SteadyBlend { glm::quat a{1.0f, 0.0f, 0.0f, 0.0f}, b{1.0f, 0.0f, 0.0f, 0.0f}; bool on = false; };
  private:
    SteadyBlend rest_blend_[2], hold_blend_[2][3];
    glm::vec3 hold_grip_[2]{}, hold_fingers_[2]{}, hold_palm_[2]{};    // (the last grip each hand was given: it lets go from there)
    float hold_curl_[2] = { 1.0f, 1.0f };
    glm::vec3 hold_elbow_[2]{};
    // (hold_shaped: the fingers as they were last frame, and how much each grasp's point of the hand counts)
    glm::quat shape_f_[2][4][3], shape_t_[2][3]; float shape_w_[2][4]{}; bool shape_on_[2]{ false, false };
    glm::vec3 shape_back_[2]{}, shape_lean_{ 0.0f };      // (from the grip to the wrist; how the trunk is turned to reach: axis * radians)
    void wear_hand(int side, const HandPose& p, float w);
    void hold_rim(int side, const AnimationSet::Hand& own, const std::vector<Transform>& rest, glm::vec3 up);      // the fingers round a steering wheel's rim (anim/hand_wear.h rim_grip); up: along it, the hand's rest axes
    std::shared_ptr<const struct RimGrip> rim_[2];
    void free_hand_at(const CharacterAnimationInput& in, int side, float dt, ClipId take = kNoClip,
                      float seconds = 0.0f, bool mirror = false);
    void layer_fingers(const CharacterAnimationInput& in, int side);
    bool stand(const CharacterAnimationInput& in);      // (a posture instead of a clip: stance_layer.cpp)
    void stand_over(float dt);
    void keep_hands(const CharacterAnimationInput& in, float dt);
    float stance_fingers(int side, HandPose& p);
    std::shared_ptr<stance::Layer> standing_;              // (made when he first stands so)
    void shaped_hand(const CharacterAnimationInput& in, int side, float dt);
    // (free_hands: a hand's way last frame, and how far its fingers trail behind it now)
    float free_say_[2]{};
    HandPose finger_pose_[2]{};
    float finger_weight_[2]{};
    bool hold_posed_ = false, hold_pointed_[2]{}; float hold_on_ = -1.0f; HandPose hold_pose_[2]{};      // (as the caller last gave them: a hand let go keeps its shape on the way down)
    glm::vec3 free_at_[2]{}; float free_drag_[2]{}; float free_t_[2]{ -9.0f, -9.0f };      // (and when it was last a free hand: time_)
  public:
    // THE POINT OF THE HAND THAT IS ON hold_grip (hold_shaped), for a body with other fingers (player_body.cpp body_push_pose): the grip, and the
    // weights of the palm, the pinch, the two fingertips and the index finger's (all 0: not held so)
    const float* shape_weights(int side) const { return shape_w_[side & 1]; }
    bool shape_on(int side) const { return shape_on_[side & 1] && hold_w_[side & 1] > 0.99f; }
    glm::vec3 shape_grip(int side) const { return hold_grip_[side & 1]; }
  private:
  public:
    glm::vec3 rest_wrist_before(int side) const { return rest_from_[side & 1]; }
    float rest_weight(int side) const { return rest_k_[side & 1]; }
  private:
    float hold_w_[2] = { 0.0f, 0.0f };
    float hold_again_[2] = { 1.0f, 1.0f };      // 0 .. 1: how far a hand that took hold again before it had let go is on its way to the new grip
    bool  hold_had_[2]{};
    float hold_tuck_[2]{};                      // (the caller's, as it was while the hand held)
    glm::vec3 hold_beyond_[2]{};
    // How far each hand is on what it carries (0 .. 1; tests, the renderer: an item follows the hand while it comes).
public:
    float hold_weight(int side) const { return hold_w_[side & 1]; }
    // How much each hand is held to a point this frame - a weapon's grip, what it carries, a counter (0 .. 1): a body of other
    // proportions bends its own arm to that point (engine/build_fit.h, player_body.cpp body_push_pose; 2026-12-08)
    // ... and how far that point is beyond the canonical arm that was bent to it (model space; hold_exact only): another body's longer arm goes on to it. Cut off at the
    // canonical arm's length a tall bowler swung the ball with his elbow bent by 60 degrees (2026-12-31).
    glm::vec3 hand_beyond(int side) const { return hold_beyond_[side & 1]; }
    // A posture is worked out on his own body already (stance_layer.cpp): how much of the legs and of the arms is, and how much the limb guard still has to do
    float own_legs() const; float own_arms() const; float guard_share() const; bool standing_so() const;
    const stance::Layer* stance_layer() const;
    float hand_pin(int side) const { return std::max(grip_pin_[side & 1], std::max(hold_w_[side & 1], rest_k_[side & 1])); }
public:
    // The fore-end the support fingers closed on this frame (anim/finger_wrap.h, model space) and how much (0: none): a body
    // of other finger lengths closes its own on it as drawn (engine/build_fit.h wrap_fingers; 2026-12-10, grip4)
    const wrap::Cyl& support_wrap() const { return wrap_cyl_; }
    float support_wrap_weight() const { return wrap_w_; }
    // How far each arm's elbow is to be put where the forearm lines up with the held hand (0: not; a rifle's hands), and how
    // high over the shoulder joint it may go (m): the drawn body does it again on its own arm (engine/build_fit.h inline_elbow).
    float arm_inline(int side) const { return inline_w_[side & 1]; }
    float right_clav_lift() const { return right_clav_lift_; }
    float elbow_clearance_weight() const { return elbow_weight_; }
    float arm_inline_top(int side) const { return inline_top_[side & 1]; }
private:
    float grip_pin_[2] = { 0.0f, 0.0f };      // (the hand on the held weapon / torch / tablet: character_animator.cpp)
    float right_clav_lift_ = -1.f;
    float elbow_weight_ = 0.0f; // fades both elbow constraints with the pose
    float inline_w_[2] = { 0.0f, 0.0f }, inline_top_[2] = { 0.0f, 0.0f };
    float stow_w_ = 0.0f, stow_v_ = 0.0f;     // (the weapon stowed, eased: in.stow)
    // THE GUN COMES DOWN AS IT WENT UP (2026-12-25): who gives the sight's aim only while he aims (an officer: npc_world.cpp) keeps the
    // last one here until the aim's weight is out - the whole upper body jumped 30 cm in the frame he stopped aiming.
    void  update_now(const CharacterAnimationInput& in);
    struct { bool on = false, point = false; float pitch = 0.0f, yaw = 0.0f; glm::vec3 at{ 0.0f }; } aimed_;
    float one_w_ = 0.0f;                      // (of that, the handgun in one hand: in.one_hand)
    float one_way_[2] = { 0.0f, 0.0f };        // (its ways, eased: 0 low in front, 1 up by the shoulder; what is left: along the leg)
    float one_t_ = 0.0f; int one_pick_ = 0; uint32_t one_n_ = 0;      // (the way it is held now, the seconds until another)
    void  one_hand(const CharacterAnimationInput& in, float speed, float dt);
    glm::mat4 one_hand_frame(const glm::vec3& shoulder, float arm, float palm, const CharacterAnimationInput& in) const;
    float l_roll_s_ = 0.0f, l_roll_v_ = 0.0f; bool l_roll_init_ = false; int l_roll_pick_ = -1;      // (the support hand's place round the fore-end, eased: arms())
    glm::vec3 gun_mov_s_{0.0f}, gun_mov_v_{0.0f}, gun_rot_s_{0.0f}, gun_rot_v_{0.0f}; bool gun_init_ = false;
    glm::vec3 gun_mov_t_{0.0f}, gun_rot_t_{0.0f}; float gun_free_ = 0.0f, gun_turnw_ = 0.0f;      // (the answer before the last kick, and the weights it was made with)
    // (the gun brought to the arms, eased: arms())
    glm::vec3 pole_prev_[2]{}; bool pole_prev_ok_[2] = { false, false };      // (each rifle arm's elbow side last frame: arm_pole's hint)
    std::vector<int> left_arm_;              // (the joints from the left collarbone down: given back to the clip while stowed)
    std::vector<int> right_arm_;             // (... and from the right collarbone down: a holstered gun's trigger arm, as the clip has it)
    float draw_u_ = 1.0f;                    // (WeaponDef::holster: 0 holstered .. 1 drawn)
public:
    float stow_weight() const { return stow_w_; }
    static constexpr float kOneHandAfter = 2.5f;      // seconds after a shot or an aim before the second hand lets go
    // The handgun in one hand: 0 along the leg, 1 low in front of the hip, 2 up by the shoulder; -1: both hands have it
    int   carry_hold() const { return one_w_ > 0.5f ? one_pick_ : -1; }
    // A holstered handgun (WeaponDef::holster): 0 in the holster, the hands free .. 1 drawn, both hands on it (eased over draw_time)
    float draw_weight() const { return draw_u_; }
    bool  reloading_now() const { return reload_t_ >= 0.0f; }
    // The running reload's phase and how far it is, 0 .. 1 of weapon.reload_time (None / 0 when none runs or it was
    // interrupted). The phase ends are the weapon's: reload_times(weapon) - to schedule sounds without polling.
    ReloadPhase reload_phase() const { return reload_t_ >= 0.0f ? reload_phase_at(weapon, reload_u_) : ReloadPhase::None; }
    const swim::State& swimming() const { return swim_; }      // (the stroke that began this frame, the hands: for the splash and its sound)
    float reload_progress() const { return reload_t_ >= 0.0f ? reload_u_ : 0.0f; }
    // (2026-12-13, agent "magpart") Whether the gun shows its magazine: not from the end of MagOut (the old one let go) to the
    // end of MagIn (the fresh one seated). An interrupted reload puts it back at once (the game's ammunition is its own).
    bool  magazine_on_gun() const {
        if (reload_t_ < 0.0f) return true;
        const ReloadTimes t = reload_times(weapon);
        return reload_u_ < t.mag_out || reload_u_ >= t.mag_in;
    }
private:
    wrap::Cyl wrap_cyl_{};
    float     wrap_w_ = 0.0f;
    void rotate_in_model(int joint, const glm::quat& q);              // turns a joint about model axes (local pose)
    glm::quat model_rotation(int joint) const;                        // from pose_, by walking the parents
    // soft > 0: the reach eases off over the last `soft` share of the limb's length (soft IK) instead of stopping dead at it
    void fit_limb(int a, int b, int c, glm::vec3 target, const glm::vec3* pole, bool from_rest = false, float soft = 0.0f);
    float ground_at(const CharacterAnimationInput& in, glm::vec3 model_point) const;   // metres above the model's origin plane

    const AnimationSet& set_;
    std::unique_ptr<EvalContext> ctx_;
    std::vector<Transform> pose_, src_, next_, scratch_, good_;
    std::vector<glm::mat4> model_, good_model_;
    Inertializer inert_;
    // (2026-12-02) Over the FINISHED pose: a change of the level of detail turns whole stages on or off - the
    // feet's fitting, the fingers, the life layers, the gestures - and each such change was a pop (people
    // round 12 m from the eye went from one level to the other and back). It is carried over here.
    Inertializer post_;
    int       post_lod_ = -1;                  // the level the last pose was made at (3: none was made)
    glm::vec3 warp_carry_{0.0f}, warp_last_{0.0f};   // action(): the hips' warp of the clip before, carried into the next clip's and let go
    bool      warp_had_ = false;
    bool      frame_jump_ = false;             // this update: the caller's frame moved (CharacterAnimationInput::frame_shift)
    std::vector<int> root_children_;
    int       last_mode_ = 0;                  // what made the last pose: 0 locomotion, 1 the seat, 2 an action, 3 the water
    swim::State swim_{};
    ClipId    action_clip_ = kNoClip;          // the action playing
    float     action_last_t_ = 0.0f;           // its time last frame (a jump back = it loops: blended)
    bool      action_hopped_ = false;          // the frame shown last came out of a hop in its time: how far it moved is no speed
    // (action_fade: the dance that is leaving - its clip, where in it, at what pace - and the seconds left of it)
    ClipId    fade_clip_ = kNoClip;
    bool      fade_mirror_ = false, dances_ = false;
    std::vector<Transform> fade_held_;         // (fade_clip_ none: out of this pose)
    float     fade_t_ = 0.0f, fade_rate_ = 1.0f, fade_left_ = 0.0f, fade_len_ = 1.0f, action_rate_ = 1.0f;
    bool      was_calm_ = false, rises_ = false;   // the clip before was one of somebody who stays; he gets up from it now (action())
    float     calm_blend_ = 0.0f;              // seconds left of a slow blend: somebody who stays changed what they do (an idle clip, its loop, back to the stand)
    glm::vec3 action_ref_hips_{0.0f};          // where that clip has the hips at its end (or start), model space
    MatcherState match_;
    float        pivot_turn_ = 0.0f, pivot_cool_ = 0.0f;      // a turn about's plant pivot: seconds left, seconds before another (gait4)
    glm::vec2    pivot_lag_v_{0.0f};                         // the world velocity eased over 0.3 s: a reversal is against it (gait5)
    glm::vec2    wide_off_[2] = { glm::vec2(0.0f), glm::vec2(0.0f) };      // each foot's stance-width offset (model xz), set in its swing (gait6)
    bool         level_ = true;                              // the ground 0.6 m around is level and no MotionBricks (lower_body; gait5/6)
    AirborneState air_;
    jump::State   jump_;                       // a plain jump seen from outside (jump_pose.h)
    MatcherOutput cur_;                   // what the lower body is playing
    bool   started_ = false, have_good_ = false;
    float  prev_yaw_ = 0.0f, yaw_rate_ = 0.0f;
    float  fold_[2][2] = {};             // the swinging shin's extra bend, radians, and how fast it changes (tuning.swing_fold)
    float  swung_ = 0.0f;                // metres the step's swing has the hips aside now (tuning.step_sway)
    glm::vec3 prev_vel_{0.0f}, accel_{0.0f}, accel_now_{0.0f};
    float  rate_ = 1.0f, stride_ = 1.0f, warp_ = 0.0f, warp_v_ = 0.0f, warp_want_ = 0.0f;
    float  hips_warp_ = 0.0f, foot_warp_ = 0.0f;   // the orientation warp split: the hips' share (<= max_hips_warp) and the feet's rest
    float  pelvis_ik_target_ = 0.0f;    // the hips' ground offset last asked for by a standing foot
    float  pelvis_drop_ = 0.0f;         // metres the hips were lowered for a crouch or a landing this frame (feet() keeps the feet on the ground)
    float  crouch_capture_ = 0.f, crouch_capture_v_ = 0.f; // how much of the crouch the sampled motion already supplies
    float  drive_ = 0.0f, drive_v_ = 0.0f;      // (shoulder_drive: how far the left foot is in front of the right, eased)
    float  pelvis_yaw_lp_ = 0.0f;       // (counter_rotation: the hips' slow yaw)
    float  chest_yaw_lp_ = 0.0f, swing_hh_ = 0.0f, swing_ch_ = 0.0f;   // (counter_rotation: chest slow yaw, running hips-hips / chest-hips swing moments)
    float  warp_rate_ = 0.0f;           // radians a second the legs are being turned by the orientation warp (a held foot lets go while they swing)
    float  aim_velocity_ = 0.f;
    float  aim_w_ = 1.0f;                // 1 = aiming, 0 = at the ready
    float  grid_w_ = 0.0f;               // the aim pose grid's weight this frame (upper_body)
    float  sight_w_ = 0.0f, sight_w_v_ = 0.0f;   // third person, aimed at a known point: 1 = the eye behind the sight (spring)
    float  eye_sight_ = 0.0f, butt_shoulder_ = 0.0f;   // ... the eye to the rear sight, the butt to the shoulder pocket (metres, this frame)
    float  eye_line_ = 0.0f, butt_joint_ = 0.0f;       // ... the eye off the line of sight, the butt to the shoulder joint itself
    float  eye_side_ = 0.0f, eye_up_ = 0.0f;           // ... the eye off the line: to the rifle's right, above it (metres)
    float  head_pitch_ = 0.0f, line_pitch_ = 0.0f;     // ... where the head looks (radians, + up; from its rest frame) and the line of sight's pitch
    glm::quat rest_head_q_{1.0f, 0.0f, 0.0f, 0.0f};    // the head's model rotation in the rest pose (for head_pitch_)
    bool   rest_head_ok_ = false;
    // posture seen from outside (posture.h): the joints' rest rotations in the model, the slow parts of the
    // head's and the chest's turns, the chest's swing this frame (the rifle at the ready takes it), the clip's slow lean
    std::vector<glm::quat> rest_model_q_;
    glm::quat head_lp_{1.0f, 0.0f, 0.0f, 0.0f}, chest_lp_{1.0f, 0.0f, 0.0f, 0.0f}, chest_swing_{1.0f, 0.0f, 0.0f, 0.0f};
    float  lean_lp_ = 0.0f;
    bool   posture_init_ = false;
    void   posture_steady(const CharacterAnimationInput& in);
    // on one knee (kneel_layer.cpp): how far down, where the feet and the knee stand in the world, where the feet came from
    struct Kneel {
        bool down = false; float u = 0.0f, low = 0.0f, low_v = 0.0f, yaw = 0.0f;
        glm::vec3 foot[2]{}, knee{}, from[2]{};
        float turn = -1.0f, old_yaw = 0.0f; glm::vec3 old_foot[2]{}, old_knee{};      // (turn >= 0: round to another way)
    } kneel_;
    void   kneel_layer(const CharacterAnimationInput& in, float speed);
    void   posture_layer(const CharacterAnimationInput& in, glm::vec2 v_local, float speed);      // leaning into the gun (posture_layer.cpp)
    float  fight_w_ = 0.0f, fight_wv_ = 0.0f, fight_turn_ = 0.0f, fight_turn_v_ = 0.0f, face_w_ = 0.0f;
    glm::vec2 stance_[2]{};              // (aim_stance: where each foot stands off the pose's, model right and back)
    float  kneel_squat_ = 0.0f;          // what he is crouched by (m) while he goes down on it and gets up
    float     kick_gain_ = 1.0f;         // how hard the last shot threw it: less when the one before was just fired
    glm::vec2 kick_left_{0.0f};          // what the shot before this one still had the gun up by
    glm::vec2 kick_now() const;
  public:
    glm::quat chest_swing() const { return chest_swing_; }     // (tests)
  private:
    float  level_s_ = 0.0f, level_v_ = 0.0f;           // the weapon brought level by a shot from the hip: a quick spring, no snap
    float  since_shot_ = 1e9f;           // seconds: a weapon fired from the hip stays level for a moment
    float  carry_w_ = 0.0f;              // the low carry, as it is now (eased)
    float  snap_axis_ = 0.0f;            // the captured direction (a multiple of 90 degrees) a diagonal request is turned onto
    bool   snap_on_ = false, strafe_run_ = false;
    LocomotionBalance balance_;
    PlayerMotion player_;
    GroundProfile terrain_{};
    float  lean_roll_ = 0.0f, lean_roll_v_ = 0.0f, lean_pitch_ = 0.0f, lean_pitch_v_ = 0.0f, bank_ = 0.0f, bank_v_ = 0.0f;
    float  dip_ = 0.0f, dip_v_ = 0.0f, pelvis_ik_ = 0.0f, pelvis_ik_v_ = 0.0f;
    float  air_blend_ = 0.0f, time_ = 0.0f, stand_hips_ = 0.0f;
    // (step >= 0: the foot is stepping to its place, 0 .. 1 of the step; step_from: its offset when it began)
    int support_pivot_=-1;
    float recovery_time_=0.f, effort_=0.f, breath_run_=0.f;      // (breath_run_: what being out of breath added to the breathing's clock)
    glm::vec2 settle_{0.0f}, settle_v_{0.0f};                   // (AnimTuning::settle: metres the mass is off its place, facing frame)
    float route_look_=0.f, route_time_=0.f, previous_turn_=0.f;
    struct {
        glm::vec3 step{}, rate{};        // leg separation, turn and braking
        glm::quat arm[2][4]{};           // before the hands are fitted to carried objects
        float high = 0.0f;               // degrees over the level a walker's chin may come: up to what he looks at
        float own[2]{};                  // how far each arm is its owner's own: nothing held, no pocket (ease_free_arms)
        float busy[2]{};                 // ... and at something of its own clip's (free_arm.h at_work), followed slowly
        float pace=-1.f, chest=0.f, chest_v=0.f;
        bool following=false;
        PedestrianMotion change;
        glm::vec2 feet{};
        float feet_speed=0.f;
        bool feet_valid=false, loop=false;
        WalkStyle walk=WalkStyle::Natural;
        float weight=0.f, support=0.f, support_v=0.f;
    } motion_;
    float wall_[2]{}, bump_=0.f, bump_v_=0.f, queue_=0.f;
    int recovery_side_=0;
    bool lost_support_=false;
    struct Lock { bool on = false, broken = false; glm::vec3 world{0.0f}, off{0.0f}, off_v{0.0f}; float ground = 0.0f, ground_v = 0.0f;
        glm::vec3 previous_target{}, previous_delta{};
        glm::vec3 carry{}, carry_v{};      // (AnimTuning::carry_accel_*)
        float free_w = 1.f, free_v = 0.f;  // (0 held .. 1 free: how the leg's reach is judged)
        float knee = 0.f, knee_v = 0.f, knee_off = 0.f, knee_off_v = 0.f; bool knee_on = false;      // (how far the knee is bent, as drawn, its speed, and what is left of what it did not follow)
        float ease_w = 0.f, ease_v = 0.f;  // (how much softer the leg's reach is while the foot comes off: grown into, not there at once)
        float interrupted=0.f;
        bool  carried=false;               // (previous_target is last frame's)
        bool from_rest=false;
        float surface_y=0.f, last_lift=0.f, landing_lift=0.f;
        bool surface_valid=false;
        float tread = 0.f, tread_v = 0.f;
                  float step = -1.0f; glm::vec3 step_from{0.0f}; bool quick = false;     // (quick: a recovery step while moving)
                  float pitch = 0.0f, pitch_v = 0.0f, roll = 0.0f, roll_v = 0.0f;
                  float stride_lift = 0.f;
                  float sole_far = 0.0f, sole_low = 0.0f; bool sole_had = false;      // (how far the ball of the foot was from the ankle seen from above last frame, the lowest the ankle has been in this stand: roll_over)
                  glm::vec3 drawn{0.0f}; bool have_drawn = false; } lock_[2];     // (where the foot was drawn last frame: touchdown)     // (the sole's tilt to the ground, eased)
    // turn in place: the legs' yaw from the facing (+ right), whether they are turning, seconds the body has been still
    float  legs_yaw_ = 0.0f, dyaw_ = 0.0f, still_t_ = 0.0f;
    bool   legs_turning_ = false;
    void   turn_in_place(const CharacterAnimationInput& in, float speed);
    // first-person weapon motion (fp_weapon_motion): look sway, inertia, bob, sprint, landing
    glm::mat4 fp_weapon_motion(const CharacterAnimationInput& in);
    float  prev_pitch_ = 0.0f, pitch_rate_ = 0.0f;
    glm::vec2 fp_sway_{0.0f}, fp_sway_v_{0.0f};
    glm::vec3 fp_lag_{0.0f}, fp_lag_v_{0.0f}, fp_hips_mean_{0.0f};
    void reset_view_motion();
    float  fp_air_ = 0.0f, fp_air_v_ = 0.0f, fp_land_ = 0.0f, fp_land_v_ = 0.0f;
    bool   fp_init_ = false;
    glm::vec4 cam_bob_{0.0f}, cam_bob_v_{0.0f};       // (view x right, y up, z back; w roll)
    bool   cam_contact_[2] = { false, false };
  public:
    // First person: where the camera is moved by the feet's plants (view space metres; w = roll, radians).
    glm::vec4 fp_camera_bob() const { return cam_bob_; }
    float  legs_yaw() const { return legs_yaw_; }          // (tests, debug)
    bool   stepping(int side) const { return lock_[side & 1].step >= 0.0f; }
    bool   lock_broken(int side) const { return lock_[side & 1].broken; }
  private:
    uint32_t shot_seq_ = 0, reload_seq_ = 0;
    float  recoil_t_ = 0.0f, reload_t_ = -1.0f, reload_u_ = 0.0f, reload_w_ = 0.0f, equip_t_ = 1.0f;
    HeldItem held_ = HeldItem::Rifle;
    glm::mat4 weapon_offset_{1.0f};
    glm::mat4 weapon_frame_{1.0f};
    glm::vec3 muzzle_pos_{0.0f}, muzzle_dir_{0.0f, 0.0f, -1.0f};
    glm::vec3 mag_pos_{0.0f};
    glm::mat4 weapon_fire_offset_{1.0f};
    // idle life: where the head looks, and the weight on the feet
    uint32_t  rng_ = 0x9E3779B9u;
    bool      rng_seeded_ = false;
    walkgaze::To walk_look_ = walkgaze::To::Ahead;      // (where the last look went, on foot: anim/walk_gaze.h)
    int       gaze_mode_ = 0;
    float     gaze_left_ = 0.0f;                       // seconds until the next choice
    float     gaze_yaw_t_ = 0.0f, gaze_pitch_t_ = 0.0f;   // what a glance looks at
    float     gaze_half_ = 0.45f;                      // how quickly this turn of the head is made (spring halflife, s)
    float     gaze_sweep_ = 0.0f;                      // a sweep: radians a second, toward gaze_sweep_to_
    float     gaze_sweep_to_ = 0.0f;
    float     gaze_yaw_ = 0.0f, gaze_yaw_v_ = 0.0f, gaze_pitch_ = 0.0f, gaze_pitch_v_ = 0.0f, gaze_w_ = 0.0f;
    float     nod_=0, nod_v_=0, tuck_=0, tuck_v_=0;
    float     shift_left_ = 3.0f, shift_t_ = 0.0f, shift_ = 0.0f, shift_v_ = 0.0f;
    float     rnd();                                   // 0 .. 1, this animator's own sequence
    // the face
    float     blink_left_ = 2.0f, blink_t_ = -1.0f, lid_ = 0.0f, gaze_was_ = 0.0f;
    int       blinks_ = 0;
    float     eye_yaw_ = 0.0f, eye_pitch_ = 0.0f, dart_yaw_ = 0.0f, dart_pitch_ = 0.0f, dart_left_ = 1.0f;
    float     jaw_ = 0.0f, jaw_v_ = 0.0f, brow_ = 0.0f, brow_v_ = 0.0f;
    float     face_lid_ = 0.0f, face_lid_v_ = 0.0f;
    float     gaze_want_yaw_ = 0.0f, gaze_want_pitch_ = 0.0f;     // where the head is being turned to (the eyes are there first)
    void      face_layer(const CharacterAnimationInput& in);
    bool      mag_visible_ = false;
    // the life layers
    PersonStyle style_{};
    uint32_t  style_of_ = 0;
    bool      action_mirror_ = false;
    ClipId    layer_clip_ = kNoClip;
    LayerMask layer_mask_ = LayerMask::UpperBody;
    float     layer_t_ = 0.0f, layer_w_ = 0.0f, layer_wv_ = 0.0f;
    Gesture   gest_ = Gesture::None;
    int       gest_side_ = 1;                          // 0 left, 1 right
    bool      gest_both_ = false;                      // the other hand does it too (somebody who speaks)
    bool      gestures_with(int k) const { return gest_side_ == k || gest_both_; }
    float     gest_t_ = 0.0f, gest_dur_ = 0.0f, gest_w_ = 0.0f, fidget_left_ = 6.0f;
    uint32_t  gesture_seq_ = 0, look_id_ = 0;
    float     gest_look_yaw_ = 0.0f, gest_look_pitch_ = 0.0f;     // where a gesture takes the head
    // the held look (CharacterAnimationInput::head_look_*): its weight and way as the head has them now, their speeds, and the
    // part the eyes take this frame (face layer: hlook_eye_*)
    float     hlook_w_ = 0.0f, hlook_wv_ = 0.0f, hlook_yaw_ = 0.0f, hlook_yaw_v_ = 0.0f, hlook_pitch_ = 0.0f, hlook_pitch_v_ = 0.0f;
    bool      hlook_set_ = false;
    float     hlook_eye_yaw_ = 0.0f, hlook_eye_pitch_ = 0.0f;
    // (a blend of two poses of a joint keeps the way round it chose when it began: see blend_kept)
    std::vector<glm::quat> layer_pa_, layer_pb_;
    glm::quat gest_pa_[2][4]{}, gest_pb_[2][4]{}, gest_to_[2][4]{}; float gest_touch_ = 0.0f;      // (touch: how far a hand is on his own head or neck)
    float     layer_prev_eff_ = 0.0f, gest_prev_w_ = 0.0f;
    float     seat_rest_w_ = -1.0f;      // how much of seat_rest_layer is in (-1: from the first frame)
    float     layer_eff_ = 0.0f;                       // the weight of the clip layer this frame (0: not there)
    float     hips_shift_ = 0.0f;                      // metres the layers moved the hips sideways this frame
    float     warp_carry_t_ = 0.0f;                    // seconds since the warp's carry began to be let go
    float     sit_w_ = -1.0f;                          // how much the weight's shift is a seated one (eased; -1: not yet)
    uint32_t  hit_seq_ = 0;
    float     struck_ = 0.0f;                  // s left of a hit: his knees give way as they will (feet())
    uint32_t  impact_seq_ = 0;
    HitReaction reaction_;
    struct JointResponse {
        int joint;
        glm::vec3 angle{0.f}, velocity{0.f};
    };
    std::vector<JointResponse> responses_;
    float     flinch_pitch_ = 0.0f, flinch_pitch_v_ = 0.0f, flinch_roll_ = 0.0f, flinch_roll_v_ = 0.0f;
    AnimDebug dbg_;
};

}  // namespace vibe::anim
