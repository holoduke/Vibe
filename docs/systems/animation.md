# Animation

[Architecture overview](../ARCHITECTURE.md)

## Gestures around town

The nearby character pass in `vk_engine/npc_world.cpp` uses each person's
current activity, gaze target and free hands. A shopper studying goods
within four metres brings a hand under the chin. Someone looking farther
away leans forward and scans the view. A person waiting can brush off
their shirt, and some customers in line check the time instead. At a till,
an idle cashier can invite a nearby customer forward. Seated office workers
roll their shoulders during a break. This runs before placing the wrists
so both hands stay supported. Speakers occasionally open a hand toward
their listener on the existing conversation clock.

`anim/ambient_gesture.h` staggers starts by person and activity. A short
window in each cycle changes the animation sequence once. Outside that
window the selected gesture remains set with a zero sequence so a late
arrival waits. `anim/life_layers.cpp` blends each movement into the current
pose. It fades the gesture early when an activity ends, the person starts
walking or the hand becomes occupied. A shorter fade keeps the hand on
the same time path. A shopping bag reserves its actual hand even when the
underlying clip is mirrored. No new scene queries or network messages
are needed.

The `anim` tests check timing, interruptions and both arms on real clips.
For close inspection use `VIBE_NPC_CAM=watch`, `desk` or `counter` with
`VIBE_LOG_NPC=1`. The existing `VIBE_NPC_GESTURE` override accepts 8 through
13 for the shirt brush, chin rest, scan, counter invitation, shoulder
roll and explanation in that order.

## Jump landings

The player controller calls `Traversal::launch` when it applies a jump impulse.
`Traversal::finish` counts the signed displacement below takeoff after the
terrain, steps and rocks resolve contact. An air jump keeps any height already
gained. A late air jump can arrest a fall and start a fresh descent. Holding
jump or pressing it with no air jumps left cannot reset the drop.

The captured jump handles normal landings. During a jump MotionBricks waits
until the player has fallen 2.4 m below takeoff before planning a landing.
The hands-down recovery needs at least 3.2 m of drop and downward speed over
10 m/s at contact. Walking off a ledge retains the ordinary fall rules.
The `[traversal]` tests run the controller over an obstacle at 60, 120 and
240 Hz and compare the landing on a trail with a four-metre drop.

## Hit reactions

The NPC hit test passes the struck body part and side through to the animator.
The same information selects the joint for a fall. A slow vehicle bump clears
the previous wound location and pushes the walker in the direction of contact.

`anim/hit_reaction.h` adds two responses to the immediate directional flinch.
The hips and trunk react first, then the chin tucks and free hands brace. A leg
hit shifts the hips towards the supporting side after the animator records both
ankle targets. The knee solver can then absorb the drop without twisting either
foot. An arm hit draws that side in more strongly. A hit to the abdomen produces
a deeper forward bend. The response fades as the crawl or fall takes over.

Each response follows a normalized squared-time exponential pulse. Repeated
impulses add to the current motion. The animator advances the pulses even when
hidden and clears them when the character slot changes owner. Weapon and prop
grips follow the shoulders. Bags and toolboxes follow the fitted hand as the
walker starts running.

The `[contact]` tests exercise overlapping impulses from 10 to 120 Hz, planted
feet, low-speed bumps and left and right arm reactions during a walk. To watch
the right shin test, use `VIBE_NPC_CAM=walk,3.3,27,1.02,.85` with
`VIBE_TEST_NPC_INJURY=300,-1,.52,13`. To repeat an upper arm hit, use
`VIBE_NPC_CAM=w-walk,3.2,-28,1,.95` with `VIBE_TEST_NPC_INJURY=300,314,.52,4`.

### Whole-body hit motions

`anim/hit_takes.h` lists 26 falls and 19 reactions of somebody who keeps his feet, from `assets/character/hit_motion.qanim`
(how they were made: `docs/animation/actions.md` "Hit motions"). The choice depends only on the kind of hit
(`reaction::Group`), the struck side, the walking speed and the person's id, so every machine of a network game picks the same.
A take made for the left side is mirrored for the right.

- **A fall** plays from the hit until the physics takes the body on the way down (`npc_dying_pose`). One person in five keeps the
  older take of `fall_reaction.h`; so does anybody who runs, sits or is low already. The body turns by at most 35 degrees to
  fall along the shot. `NpcDying::release` hands over early: a wall in the way of the travel, or a further bullet
  (`dying_bolt_hits`).
- **Keeping his feet** (`MpAvatar::reel*`): the clip plays in place and its own travel and turn move the drawn body off its place
  in the world, where the person waits (`NpcInjury::reeling`). Over the next 2.4 s of walking the offset fades. Travel is
  scaled down before a wall. Without a fitting clip the push of `anim/stagger.h` remains.
- **Muscles let go.** For 1.1 s after the hand-over the ragdoll's joints hold the pose the body fell in, with a torque that fades
  (`PhysicsWorld::ragdoll_tone`). Not after a head shot that bursts the head, a blast or a car.

## Character transitions

The animator samples the new clip at the current tick. `Inertializer::transition` uses
the elapsed time to estimate where that motion was when the previous pose was drawn.
It rotates the incoming angular velocity through the pose correction before comparing
it with the outgoing velocity. Repeated changes between equivalent moving clips then
preserve the stride even when the frame time changes.

A large jump in the action clock can trigger a blend within one clip. The seated hip
correction carries across that jump. Leaving an idle action for a run clears the slow
blend used during conversation.

The hips and spine share one estimate of the crouch already supplied by the capture.
The controller still owns eye height and movement. A standing adjustment lifts the toe
before transferring weight, and an interrupted step carries the remaining height into
the next stride. A trailing knee eases through extension as its foot leaves the ground.

The `[transitions]` tests exercise changes of swing axis, variable frame times, action
clock jumps, interrupted crouches and reversals. On the shipped rig at 120 Hz, peak
neck speed relative to the hips during the crouch change fell from 7.10 to 1.28 m/s.

## Player movement

`body_drive::fill` marks both local and remote players and passes their
sprint input to the animator. Scene control clears that input. The existing
network movement flags carry the request. The controller still owns the
player's position, facing and speed.

`anim/player_motion.h` tracks changes in horizontal speed and acceleration
across the body. The torso follows the push into a run and the last step
into a stop. A sideways cut loads the opposite hip while the shoulders turn
into the new direction. The animator applies the knee bend and hip shift
after computing the foot targets. On release the stride target is capped at
116% of the capture so a braking step stays compact as the controller slows.
In first person the forearms take the load
without adding camera movement.

The sprint pose builds with actual speed above a normal run. A stocked
weapon blends from the low ready position into a diagonal carry. Aiming,
firing and reloading release the carry. A spring preserves hand velocity
when the player cancels or resumes aiming. A camera change clears the old
first-person sway, landing and footfall offsets. Teleporting also resets
the speed history.

The `[player][momentum]` tests exercise the shipped skeleton, interrupted
aiming, sprint posture, foot placement and switching views. The body drive
tests compare local and remote input after a network round trip.

### Hills, drops and scrambles

`game/traversal.h` eases the slope along the way over a stride (`tilt`). From about
10 degrees a hill costs pace, two thirds are left at 43, and a steep bank down is
taken a little slower. The trunk leans into the climb: 8 degrees on the flat, 15 on
a 20-degree hill, 21 on a 40-degree one (`CharacterAnimator`, the hill's lean beside
`trunk_lean_target`). The hands come down only from 44 degrees and leave again under
40. A drop is braced with the hands from 4.4 m; less is taken in the knees and the
run goes on.

`vibe_animgait motion` and `lean` now load `player_motion.qanim` and the player's own
layers, as the game does; `--bare` measures without the layers. Known: on the shipped
set alone (no LaFAN1 cook) the stop after the 10-degree ramp slides 16 cm/s with them.

## Pedestrian changes of pace

Nearby unarmed NPCs use four short movements from `anim/pedestrian_motion.h`.
The first step loads the support leg. Acceleration into a run leans the chest
and folds the elbows. Leaving a run opens the arms to check momentum.
On arrival the walker braces and settles over the leading heel. A planned
stop can start the brace up to 0.32 s early. Separate speed thresholds for
entering and leaving each gait prevent repeated starts in a slow crowd.

Each movement drives spring targets for the torso and arms. An interruption
keeps the existing offsets and velocities. The motion matcher adjusts the
hips after fixing both foot targets. In-place walk clips keep their own lower
body. The hands stay available to the grip solver. Scripted actions, injuries,
seating, teleports and distant poses clear the movement. The NPC controller
still owns world position and speed.

At load time `AnimationSet` records 192 samples of fore-aft ankle separation
and relative height for each of the brisk, relaxed, pockets and phone loops.
On entry, `walk_phase` compares the last displayed step and its velocity
with these samples, reversing signs for a mirrored clip. Subsequent frames
advance the selected clock at the actual walking rate. The final pose blend
carries the foot correction across changes between matched and looped steps.
The slower idle blend remains available for stationary conversations.

Within 14 m, a walker eligible for an in-place loop samples the floor 43 cm
ahead and behind every 0.18 s. A step or steep grade hands the feet to
motion matching and ground placement. Changes in the walker's height also
reveal stairs when the collision surface is coarse. Three level samples
confirm a landing. The usual 0.5 s of straight walking then lets the loop
resume on the matching foot. The minimum dwell of 0.6 s still applies.

The `[pedestrian][transitions]` tests exercise both mirror states, a restart
during braking and full changes of pace on the shipped rig at 30, 60 and
120 Hz. They check that the hand and hip offsets settle to rest and that the
floor probes recognise stairs in both directions and clear on a landing.

## Pedestrian walks

Ordinary pedestrians have four extra walks selected by their persistent
identity. The choice lives in `person_style.h` alongside posture and breathing.
In `npc_world.cpp`, looks 0, 5, 6 and 7 use it. The brisk, relaxed, pockets
and phone loops keep their own poses. Player characters, escorts, injured
walkers, armed characters and people fleeing use their existing animations.

| Walk | Visible movement |
| --- | --- |
| Stroll | Slower cadence, longer strides and low hands that trail the shoulders |
| Purposeful | Shoulder drive, higher steps and more bend at the leading elbow |
| Compact | Shorter steps, softer knees and a smaller arm swing |
| Loose | More weight over the supporting hip, with a delayed forearm swing |

`anim/walk_style.h` defines the profiles. The matcher still picks the steps.
Playback rate and stride length change together so walkers stay on their
planned path. The effect eases through acceleration, corners and arrivals.
The foot solver adds clearance to the swinging leg, then shifts the pelvis
after both ankle targets are fixed. The upper body follows ankle separation
and contact, with the neck countering shoulder rotation. The existing hand
constraints and wall response still apply. The two nearest animation detail
levels evaluate the walks. No extra clip sampling or ground queries are needed.

Run the `[walkstyle]` tests for cadence, sway, arm travel, planted feet,
turns, stops and busy hands. In the game, use
`VIBE_NPC_CAM=walk5,3.15,-47,1.14,.95` with `VIBE_LOG_NPC=1` to see the
selected gait in the log.

## Relaxed movement

In `life_layers.cpp`, the character's smoothed pace blends standing weight shifts into walking. The chest follows the head into a glance. A person's breathing rhythm and posture persist as they start running.

For nearby unarmed walkers, `CharacterAnimator::free_motion` reads the distance between the ankles along the direction of travel, the turn rate and braking. The chest settles after the feet. Local rotations from shoulder to wrist follow with progressively longer response times. Each arm keeps its own history before the grip solver runs, so picking up a phone leaves the other arm swinging. Hand constraints run afterwards. A teleport or a switch to distant animation clears the history.

The `[follow]` test compares hand movement and foot positions with `AnimTuning::follow_through` on and off at 30, 60 and 120 Hz. The `[hold]` tests exercise grips, including raising and lowering a phone while walking.

**Free arms, hands and chin of walkers and runners** (2026-12-31, `anim/free_arm.h`, `AnimTuning::loose_arms`): kept inside what a loose body does - `docs/animation/hands.md`, "The arms of who walks and runs".

**The shoulder over a hanging arm** (2026-12-26, `CharacterAnimator::shoulder_up`, `AnimTuning::shoulder_up` 0.16 rad). The bodies were modelled with half raised arms and low collarbones; with the arm down their shoulders sloped from the neck. The collarbone is raised as far as the upper arm hangs, and the arm goes on hanging as the pose has it. It runs in `arms()` and over an action clip, there only for an arm that hangs all the way down (a hand on a table stays there) or carries a heavy bag. Not with a rifle in the hands, whose hold is fitted to the shoulders as they are, nor seen from inside. The right collarbone is no longer held 12 degrees under the left on every walk: only under a rifle's butt.

## Vehicle impacts on pedestrians

For a light bump, `TrafficStep` keeps the initial push in world space while the feet turn away. `traffic_layer` lets the shoulders lag behind the hips, then swings the arms out to balance the recovery step. A near miss keeps its own pose.

On a knockdown, `npc_world.cpp` samples the struck walker's previous and current pose around the animation jobs. `anim/vehicle_impact.h` measures each part relative to the hips, ignoring discontinuities. The launch in `people/ragdoll.cpp` recentres those speeds by mass before the bumper impulse. A low bumper sweeps the nearest shin first. A tall front uses the existing full-height response. Collision handling starts immediately.

A surviving pedestrian draws the near arm in and reaches with the other for up to 0.49 seconds. The reach follows the rotating chest and weakens at high relative speeds. Each impulse has an opposite impulse at the same point on the chest's rigid body. Recovery still waits for the physical landing and a clear road.

Run the `[impact]` animation cases and `[hit]` physics cases. To inspect the transition use `VIBE_NPC_CAM=walk,3.8,94,1.22,0.93 VIBE_NPC_CAM_STAY=1 VIBE_TEST_CAR_HIT=260,36 VIBE_LOG_RAG_FLY=1`. The handover log should show part velocities for a walking subject. `VIBE_TEST_CAR_RUN=255,36,3.8 VIBE_TEST_JEEP_ORBIT=1.96,-0.24,5.1,0,1` with that camera tests an actual vehicle.

## Character animation (`src/anim`, `docs/animation/`)

A library of its own (`vibe_anim`: glm + ozz-animation, no Vulkan), one `CharacterAnimator` per
character. It is told what the controller says (position, velocity, wish direction, view, ground
contact, stance, what is held, shot and reload counters) and returns joint matrices; it never
writes to the controller. `docs/animation/guide.md` is the working manual (API, cooking, tuning,
hooks, tests, known gaps), `architecture.md` the design and status, `performance.md` the numbers.

- **Ground**: motion matching on 100STYLE capture (`motion_matcher.cpp`), the path predicted with
  the controller's own movement model (`trajectory.cpp`).
- **Air**: captured two-foot jumps scrubbed by vertical speed and predicted time to contact
  (`airborne.cpp`): no clip can run out, a landing never holds the player.
  Only a FLIGHT takes the body (`airborne.h is_flight`, 2026-12-13 "falls": a jump - up faster than 1 m/s -, a drop of over
  0.6 m, or 0.25 s off the ground); less is a step down and the walk goes on - a step off a 50 cm rock edge, or the grounded
  flag dropping for a few frames, showed a jump's flight pose and the player's MotionBricks landing (a knee bend held about a
  second). The log says `[body] airborne: ...` and `[body] landed ...` for each flight (trigger, grounded flags, drop, place).
  (2026-12-14, "hills": "when running on steep hills the character is constantly falling") The 0.25 s counts only where the
  ground under the feet is NOT known: with it known, a drop of over 0.6 m (or a jump) is the only flight. Up a hillside past
  the controller's walkable limit (game_loop.cpp: 56 degrees over a 2 m sample, no sticky snap) the capsule is pushed up the
  face and is "off the ground" 0.2 - 0.7 s at a time with its feet on it - harness `hill<deg>_<up|down|across>_<run|sprint>`
  (a rippled hillside under the game's terrain rule): 2 - 7 flights in 4 s before, none now. Down a 50 / 60-degree face the
  capsule really leaves the ground (drops of 1 - 3 m: still flights). Tests `[gait][airborne]`.
- **Every change of source** is hidden by inertialisation (`inertializer.cpp`).
- **Fitting to the game**: game speed mapped onto the pace the capture sustains in that direction,
  playback rate, stride (a foot beyond the leg's reach leaves the ground), legs turned to the
  travel direction (diagonals included), lean; feet locked in the world at every pace (was: below
  4 m/s) and following the ground; standing, the hips turn in place and the feet step round. `vibe_animbench <asset> slide` measures what is left of foot slide.
- **Weapon**: the weapon frame comes from the view; both arms are fitted to its grips last;
  recoil, reload and equip move the frame (`weapon_offset`, which `draw_viewmodel` uses too).
- **Data**: `assets/character/soldier.qanim`, cooked by `build/vibe_animcook.exe <100STYLE dir>
  assets/character/soldier_fp.qchar assets/character/soldier.qanim` (raw BVH not in the repo).
- **LaFAN1 is the base of the locomotion and the aim (2026-12-11, agent "lafan"; `docs/animation/lafan.md`)**. The LaFAN1
  dataset (Ubisoft La Forge, CC BY-NC-ND 4.0) is cooked ON THE PLAYER'S MACHINE, never in the repo or a release: the game
  (`engine/vk_engine/player/lafan_prep.{h,cpp}`: a thread from the loading screen's start) finds `assets/lafan/lafan1.zip`
  (shipped unmodified, or downloaded from the dataset's GitHub at a pinned commit and SHA-256-checked;
  `tools/anim/lafan_fetch.sh` does the same by hand), cooks it onto `soldier.qanim` (`anim/offline/lafan.{h,cpp}`
  `build_lafan_asset`: retarget with a calibration pose - LaFAN's zero pose has every bone along x, so `RetargetParams::calib`
  is new - takes cut into standing / moving pieces, the shipped standing locomotion and jumps replaced in the motion
  database, crouch, actions, seats and the generated sprints kept, every shipped clip at its index) into
  `cache/anim/soldier_lafan_v<n>_<key>.qanim` (key: fingerprints of the zip and of soldier.qanim), and `init_player_body`
  loads that instead. "Preparing animations" with progress on the loading screen; a download is waited for 60 s at most
  (then it and the cook finish behind the game for the next start); offline: one `[lafan]` line, the shipped database.
  `VIBE_NO_LAFAN=1` / `VIBE_NO_LAFAN_FETCH=1`; by hand `vibe_animcook --lafan <zip> <base.qanim> <out.qanim>`. The vibe_anim_offline
  library is linked into the game for this one job (miniz reads the zip). New clip tag `kTagArmed` (the aimed takes: only a
  character aiming a long gun is matched to them). The aim: `CharacterAnimator::aim_data_layer` puts the spine (in third person)
  and the collarbones in the captured aim `lafan_aim_stand` before arms() fits the hands to the grips (`AnimTuning::aim_data`,
  `aim_blade` 0.3 - the share of the performer's bladed chest kept; `VIBE_ANIM_TUNE=aim_data=0`). Without the zip / the clip:
  everything exactly as before. `vibe_animbench <a> video <b> <dir>` (two assets side by side through one script of keys:
  stick-figure frames + foot slide per part), `vibe_animbench <asset> aimfit` (shoulders, collarbones, butt to the pocket).
  Credits: `docs/credits.md`, THIRD_PARTY.md, a release's CREDITS.txt.
  (2026-12-12, agent "aimgrid") **THE AIM POSE GRID** (`anim/aim_grid.h` + generated `anim/aim_grid_data.inc`;
  docs/animation/aim_grid.md): nine authored upper-body poses of a shouldered rifle (pitch -60/0/+60 x yaw -60/0/+60), per
  joint (Spine .. Head, both collarbones) a model-space turn from the centre - additive, blended bilinearly, put on in
  `CharacterAnimator::upper_body` by the aim's own weight (`sight_aim`, third person, a rifle with a stock); the procedural
  spread keeps what the grid does not cover (the ready, the own view, beyond +-60). arms() still fits the rifle to the eye
  and the barrel to the aim point. Authored by script in Blender on the player's skeleton (`tools/anim/aim_grid.py`, no
  capture); `vibe_animaimgrid` (tools/anim/aimgrid_main.cpp) exports the skeleton for it and checks the result in numbers
  and stick figures; `AnimTuning::aim_grid` (`VIBE_ANIM_TUNE=aim_grid=0`); tests `[aimgrid]` (tests/anim/test_aim_grid.cpp).
  (2026-12-12, "aimgrid2"; aim_grid.md "The shoulder, the wrists and the lab's sweep") RULES: a collarbone turned by arms()
  or build_fit::clav_reach rises at most `AnimTuning::clav_lift_max` (10 degrees) over the pose's own (`girdle::turn`'s
  ceiling, `Limbs::clav_ceil`) - the shouldered pose takes the rest by bringing the face down onto the stock (arms() step
  b2, `stock_weld`: chest, neck and head pitched forward); a shouldered rifle arm's bones are rolled as the drawn body's are
  (`arm_swivel.h settle_rolls`, `arm_settle`: half the hand's turn in the forearm), so the joint limits no longer turn the
  support hand off its grip. Tunes `clav_lift`, `stock_weld`, `arm_settle`. The lab's aim sweeps ease into their start pitch.
  (aimgrid3) RULE: shouldered, the BORE goes through the aim point, not just the line of sight (arms() step h, `bore_to_point`:
  the rifle turned about its rear sight - a near point, the floor aiming down, was missed by 2 - 6 degrees); `stock_weld`
  scales the neck and head only (the chest leans its full share); since aimgrid4 0.3 (the head 11 degrees down on the chest, was
  19) with `WeaponDef::l_roll_twist` 2.1 (was 1.4: the support hand may go further round the fore-end - a higher rifle put
  the support wrist past 25 degrees on one cast body at 1.4; aim_grid.md "The head, solved"). The lab has two aim cameras (F5: 4 over the shoulder, 5 behind) and a
  capture writes a third strip, `_behind`.
  (aimgrid5) RULE: shouldered, the FACE looks no lower than the line of sight less `face_below_line` (15 degrees; arms(),
  after the head's turn onto the sight) - every step that put the eye on the sight did it by pitching the head down, and the
  drawn chin lay on the chest (the face 46 degrees under a level aim). `VIBE_LOG_AIMHEAD=1`: the head's pitch on the chest
  after each stage of the animator and as drawn (`[aimhead]` lines; AnimTuning::debug_head, AnimDebug::head_stage).
  (2026-12-13, agent "aimdown"; aim_grid.md "Aiming down") RULES: the arms are a continuous function of the aim - no step
  that switches on or off at a threshold (fade it), no best-of-N choice without hysteresis (`arm_swivel.h arm_pole` follows
  the valley the last frame's elbow lies in; the support hand's place round the fore-end keeps its place unless another,
  not a neighbour, is clearly better). Seen from outside the held gun's line goes down at most `aim_line_down` (80 degrees,
  eased in from 70 - `held_point`, `eased_view` in character_animator.cpp): the body follows the aim only to 70, and past it
  the arms went over the top. The bore turn (step h) is solved in one step, exactly. `anim/aim_sweep.h` sweeps a case from
  +60 to -90 in 0.5 degree steps and measures the arms' steps; `vibe_animaimgrid aimdown` prints every case (AIMDOWN_CASE=
  one case, step by step); the lab's `aim_down` scenario looks down to -88.
  (2026-12-13, agent "leanback"; lafan.md "Leaning back") RULES: on the ground the trunk leans back at most
  `AnimTuning::trunk_back_max` (4 degrees, hips -> neck against the rest; past it turned forward at the base of the spine) and
  the braking lean at most `max_lean_back` (3); the LaFAN1 cook (version 5) leaves out standing frames that look up more than
  `kLafanFaceUpMax` (11). `anim/lean_measure.h` measures a pose's lean and face; `vibe_animgait lean` per scenario.
  (2026-12-12, agent "gait"; "our player is drunk, the pose too crumbled") The cook keeps only an UPRIGHT gait:
  `lafan_takes` has no walk3 / walk4 / walk2 s4 (stylised walks); `cut_take` drops frames bent over or walking hunched
  (`lafan_upright`: `frame_posture` trunk lean against `lafan_max_trunk_lean(speed)`, a standing knee); the capture's knee
  bias is taken out (`RetargetParams::knee_unbend` 8 degrees, in `retarget_bvh`); cook version 2. MotionBricks' stairs probe
  is `mbricks_policy.h kStairsRise` 0.25 m (was 0.12: every hill). (2026-12-14, "hills2": the 0.25 m alone was every hill of 23 degrees and up - MotionBricks' steep-slope motion,
  trunk down and arms out, read as "constantly falling". `stairs_ahead` now samples the ground every 0.1 m to 1.2 m ahead
  on the wish: STAIRS = the 0.25 m rise in 0.6 m WITH a step pattern - 5 cm off the straight line between its ends (a flight
  7 - 10 cm, a hillside a few); a SCRAMBLE = past 38 degrees over both 0.6 and 1.2 m. Harness `hill20/30_*`: 17 - 100 % of
  frames to the model before, 0 now; 40 degrees up and down the model's; the lab's stairs 50 %. Tests `[mbricks]`, `[gait]`.) Measured with the new `vibe_animgait` (tools/anim/gait_main.cpp:
  `retarget` capture vs retarget per take and pace, `player` the controller's posture, clips played and stick figures of the
  capture's frame beside ours, `clips` every clip's lean); numbers in docs/animation/lafan.md "Posture".
  (2026-12-12, agent "gait2"; "still wonkey" - in MOTION) THE MOTION HARNESS `src/anim/gait_harness.{h,cpp}` drives the real
  path offline (the capsule at 120 Hz, tps.cpp's body frame, the human pace, CharacterAnimator at 60 Hz) through scripted
  scenarios - its own and the animation lab's flat ones (`lab_*`, game/animlab_script.h) - and measures them with
  `src/anim/gait_meter.h` (the lab's `gait_metrics.h` fed as animlab.cpp feeds it, plus a joint-TURN pop and the carrying
  knee): `vibe_animgait motion <asset> [--out=<prefix>] [--strafe] [--pace] [--nopush] [--tune.<x>=<v>] [scenario ...]`,
  `VIBE_GAIT_TRACE=<scenario>` per frame; tests `[gait]` (tests/anim/test_gait.cpp). Found and changed: the legs' IK was a
  dead stop at 0.998 of the leg (`fit_limb`): a held foot in the push-off drove the leg straight and the knee caught up in
  one frame at every step - now soft (`AnimTuning::leg_soft` 0.02); the prediction lacked the controller's slow-pace push
  (`TrajectoryInput::slow_push`); THE HUMAN PACE AND SOFT SYNC `src/anim/pace_sync.h` (third person on foot: the drawn
  body's request follows the keys by a spring, its root follows the capsule within 15 cm; `CharacterAnimationInput::pace*`,
  `TrajectoryInput::pace*`; player_body.cpp; settings `tps_pace` - OFF by default, measured worse on LaFAN1 -,
  `tps_pace_start` / `_stop` / `_turn`); THE BODY TURNS
  TO ITS TRAVEL unless aiming (`third_person_strafe` default off, settings version 4; `TpsState::faces_view`,
  `VulkanEngine::tps_faces_view`; the prediction: `CharacterAnimationInput::face_travel`, `view_yaw_rate`). MotionBricks'
  target windows also come from the `loco_` backbone (mbricks_planner.cpp `plain`). Numbers:
  docs/animation/lafan.md "Motion". Round 2 ("gait3"): the harness runs every lab scenario on the lab's floor
  (`Scenario::lab_floor`; ramps, stairs); player_body.cpp asks the animation for THE STICK'S PACE (the keys only, at their full
  pace, made a half-pushed stick's walk a slowed run) and tps.cpp counts a pushed stick as moving; `VIBE_ANIMLAB_SLIDE_LOG`;
  THE PLAYER'S OWN TUNING `src/anim/player_tuning.h` (player_body.cpp and the harness: the walk band `MatcherParams::
  walk_hold_lo / hi` 1.4 - 2.0 m/s not aiming, `lock_max_warp_rate` 12); `MotionQuery::min_left` / `MatcherParams::
  min_entry_left` (off: measured mixed) - docs/animation/lafan.md "Motion, round 2". Round 4 ("gait4"): the cook writes a steady
  piece's path features beyond its end (`offline/motion_build.h extend_end_futures`, LaFAN1 cook v4) - the mirror loops
  were those features stopping at the last frame; a turn about's plant pivot (`AnimTuning::turn_pivot_time`, on
  for the player with the LaFAN1 set: anim/player_tuning.h) and distance-matched stops (`AnimTuning::stop_match`, off: measured mixed) - lafan.md "Motion, round 4"; round 5 ("gait5"): the pivot only on level ground, not under MotionBricks, on a reversal with a
  foot down (`turn_pivot_flat` / `_air` / `_setoff`) - "Motion, round 5"; round 6 ("gait6"): the run's stance width
  (`AnimTuning::step_half_min`, 7.5 cm since gait7 for the player with LaFAN1) and the step-width measure (`gait_meter.h`) - "Motion, round 6". Round 7: the legs' widths and the chest's roll
  measured at a run, the harness's skeleton from behind (`VIBE_GAIT_STRIP_BEHIND`) - "Motion, round 7". (overlay), `VIBE_BODY_FRONT` / `_TURN` / `_WALK` / `_STRAFE` / `_AIR` /
  `_FIRE` / `_RELOAD`, `VIBE_ANIM_TUNE="name=value,..."`. R reloads (cosmetic; firing ends it).
- **The clean locomotion backbone (2026-12-12, agent "locodata"; `docs/animation/locomotion_data.md`)**. Plain walks, 90-degree
  walking turns, runs and back-walks from the Bandai-Namco-Research-Motiondataset 1 / 2 (CC BY-NC 4.0: cooked clips may be
  shipped, attributed in THIRD_PARTY.md / docs/credits.md / CREDITS.txt / each clip) are in `soldier.qanim` as the clips `loco_*`
  (116 clips, 10.6 min; `anim/offline/bandai.{h,cpp}`: `backbone_takes` picks the files, `backbone_normalise` takes off the still
  root and renames the joints, `backbone_calibrate` = lafan_calibrate on a standing take's first 0.4 s + a walk, the posture check
  `take_posture` against `lafan_upright`, `start_split`; `build_backbone_asset`; by hand `vibe_animcook --backbone <dataset dir>
  <base.qanim> <out.qanim>`). Appending clips to a cooked asset is one function now, `append_to_asset` (anim/offline/motion_build.h;
  build_lafan_asset uses it). With LaFAN1 on, the backbone (`loco_*`, 100STYLE `Neutral_*` / `StartStop_*`, the generated sprints)
  stays searchable (`lafan_keeps_base_range`) and LaFAN1's locomotion is FILLER: new tag `kTagFiller` (types.h, `lafan_range_tags`),
  every frame of it costs `MotionQuery::filler_cost` (1.0) more in `MotionDatabase::search` / `cost` / `search_reference`
  (motion_db.cpp `range_bias`); LaFAN cook version 3. Survey of a take set: `tools/anim/mocap_survey.pl`; per-kind posture and the
  capture's own stance slide: `vibe_animgait clips <asset> <prefix>`; new gait case `aimed_back`. Tests `[backbone]`.
- **The strafe set (2026-12-13, agent "strafe"; `docs/animation/locomotion_data.md` "The strafe set")**. Walking while aiming:
  58 generated (HY-Motion) rifle-ready walking loops, starts and stops in 8 directions, `loco_strafe_*` in `soldier.qanim`, tag
  `kTagStrafe` (types.h). Cook: `anim/offline/strafe_set.{h,cpp}` (`strafe_take` names, `turn_facing`, `find_strafe_loop`,
  `unroll_loop`, `mirror_clip`, `build_strafe_asset`), by hand `vibe_animcook --strafe <dir> <base.qanim> <out.qanim>`
  (`append_to_asset(..., extend_base)` / `extend_end_futures(b, first_range)`: the base's ranges untouched). Runtime:
  character_animator.cpp lower_body "THE STRAFE SET" (aiming a rifle, moving, under 1.4 x the set's pace: the search requires
  the tag - else excludes it; diagonal snap to eighths, no run on turned legs, `MotionDatabase::strafe_cruise`); motion_db.cpp
  `range_mirrors` (the set never searched mirrored), the features' normalisation and the plain cruise speeds leave it out,
  `MotionDatabase::has_tag`; mbricks_planner.cpp leaves it out. Tests `[strafe]` (tests/anim/test_strafe.cpp).
- (2026-12-07) Comparing text-to-motion generators on our body: `VIBE_ANIM_ASSET=<qanim>` loads a test cook beside the game's set;
  `VIBE_BODY_CLIP=<clips>` (with `VIBE_BODY_FRONT`) shows clips as cooked at even moments for picture strips (`tools/anim/strips.sh`);
  `tools/anim/soma_to_smplh.pl` (SOMA body -> the cook's SMPL-H input), `tools/anim/motion_metrics.pl` (slide, sinking, joint ranges, shake). docs/animation/actions.md "Comparing generators".
- **The NPC people's transitions (2026-12-02; the owner: "somebody sits down twice, erratic movements")**. Causes found with the transition log `VIBE_LOG_NPC_ANIM=1` (`vk_engine/npc_anim_log.h`: every change of pose / act / clip / layer / seat / level per body, SPIKE lines - a joint over 14 rad/s or the hips over walking speed + 2.2 m/s - with what changed in the last 0.3 s, RE-SIT lines, a census every 10 s): (1) half of all sit-downs were somebody getting up and the planner sending them straight back to the same seat - now a person at its seat decides to STAY (`npc.cpp` `stays_on`, a hash, not the world's dice) and the seat just left is held for 30 s while it plans (`think` -> `think_plan`); the stand-up starts on its standing spot in the same step (no 0.1 s of the seat pose); the bus seat is sat down on from the aisle (`bus_aisle`); somebody taken by fear while sitting first gets up at twice the pace (`rising`); `World::views` never blends a person across a change of act or seat. (2) The model's frame moves at act boundaries (standing spot <-> seat, lowered by its height): `npc_pose` tells the animator (`frame_shift`, the old frame in the new; `VIBE_NPC_NO_FRAME_SHIFT=1` turns it off) and the animator rebases its inertialiser history (`Inertializer::rebase`, the root folded into its children) and carries the hips' warp over the change of clip, so it is blended, not jumped. (3) A change of the level of detail is blended (`post_`, `AnimTuning::lod_halflife` 0.12 s) and the level 0/1 line has 2 m hysteresis. (4) The walking clip has hysteresis and dwell (on above 0.5 of the pace, off after 0.8 s below 0.38), standing loop clips wait until the person has stood 0.8 s. (5) Seated loop clips are held on the seat horizontally (their hips drifted by decimetres, so getting up began off the seat). Measured (test "nobody gets up to sit straight down again", 40 min, station + office): 2.84 -> 1.86 changes a person-minute, 474 -> 214 sit-downs, 236 -> 0 re-sits. In the game (`VIBE_NPC_CAM=table,9,35,2.6`): 7.37 -> 5.78 changes a person-minute, clip changes 0.093 -> 0.056 a person-second, stand-up start hips 13-32 -> 8-12 m/s for one frame (5-7 cm), sit-down end 27.7 -> 2.5 m/s. Second round, the limb flicks (each reproduced with the real asset, `tests/anim/test_animator.cpp` [hold]): the hand on a bar's counter was blended the short way round half a turn - a quaternion's two signs - and jumped k*2pi in a frame (`steady_mix` in `hold_layer.cpp`: the way round is chosen when a blend begins and kept; used for the counter and the hold's easing); the counter's elbow was put out its own way at any weight and let go 16 cm at k = 0.001 (the pole now blends from the clip's elbow by k); a hand that let go of what it held was eased toward the model's origin (the caller stops giving the grip: the animator keeps the last one, and follows a grip through a 0.05 s spring, so no caller can move a hand in one frame); a cup was at the mouth and at the waist on alternate frames (`npc_world.cpp`: the sip was cut at 1.0 m/s, now eased out over 0.7 - 1.2); getting up, the held foot straightened the leg and the knee's bend changed sides (a pole forward); the standing weight shift (2 cm of hips) switched on in one frame between the seat's clip and getting up (eased, `sit_w_`), and the warp's carry was let go at its fastest (now a critically damped spring from rest). Offline: bar hand 66 -> 8 rad/s (the clip's own), phone/cup hand 103 -> 9, knee getting up 111 -> 10, hips at the start of getting up 1.76 -> 0.12 m/s. In the game (same run, 190 s): RightHand 26 spikes (max 87) -> 2 (10), RightForeArm max 88 -> 26, LeftHand 22 -> 13, the worst stand-up start 44.7 -> 10 m/s, all spikes 130 -> 95. Left: toe spikes at 14 - 21 rad/s while walking at levels 1 - 2 (not reproduced offline: the toes stay under 8 at any rate and level, flat or bumpy ground), a knee at 1.8 s of getting up at level 1 in the game (25 - 33 rad/s; offline 10 - the game's ground probe under the feet is the difference left to look at), the hips at the start of getting up 8 - 10 m/s for a frame or two at levels 1 - 2. SPIKE lines name the hands held and the grip. Tests: `tests/test_npc.cpp` [transitions], `tests/anim/test_animator.cpp` ("a change of the level of detail", "carried over with no rate", "sitting down ends and the model is put on the seat", "a hand on a counter or on a phone, a knee getting up", "a grip moved in a jump").
- **Audit against a modern AAA animation system (2026-12-01)**, measured with `vibe_animbench <asset>
  slide` (steady gaits) and the new `vibe_animbench <asset> moves` (a change of input each: start,
  stop, reversal, strafe flip, sprint 180, turns in place of 30 / 90 / 180 degrees, jump, 20-degree
  ramp up / across / standing; peak joint rate after the change against before, planted-foot slide,
  foot height error on the ramp, start / stop response, stance twist at the end; `BENCH_TUNE=
  "lockmax=..,lockbreak=..,lockfast=..,release=..,turn=0|1,turnstart=..,turnrate=..,steptrig=..,
  steptime=..,halflife=.."` for comparisons). What the system has, and how it stands:
  - *Inertialisation*: every change of source (clip switch, air phase, seat, action, back to
    locomotion) is inertialised per joint (`inertializer.cpp`, 0.085 s). Smaller blends (aim, carry,
    reload, lean) are critically damped springs or first-order eases. No linear crossfades. OK.
  - *Motion matching*: exhaustive AVX2 search every 0.1 s (0.04 s on a change), trajectory predicted
    with the controller's own movement model, hysteresis, mirror; start response 0.18 s to half of
    the capture's pace, stop 0.02 s. Coverage is the weak part (G1: the capture tops out at 3.5 m/s
    forward, 1.4 sideways; the game walks at 8 and sprints at 12): rate x1.5 and stride x1.6 - 2.3
    make up the rest. No captured starts / stops / pivots with distance matching (G3), no turn clips.
  - *Stride / orientation warping*: both, plus a fast strafe as a run on legs turned to the side.
  - *Foot locking + two-bone leg IK + pelvis*: locks, ground probes, pelvis lowered to the lower foot,
    sole pitched to the slope - now also rolled across it, both eased. **Changed**: locks were off
    above 4 m/s, so at a walk (8) and a sprint (12) a planted foot slid 0.7 - 1.0 m/s (9 - 11 % of the
    speed). Now held at every pace (`foot_lock_max_speed` 20), let go sooner at speed
    (`foot_lock_break` 0.22 m below 2.5 m/s to `foot_lock_break_fast` 0.10 m at 5.5) and never while
    the orientation warp swings the legs (> 2 rad/s): planted slide 0 - 2 % of the speed in every
    direction (0.00 - 0.21 m/s), the fastest joint of a steady gait 26 - 36 rad/s (was 20 - 27; the
    `[asset]` bound 45 holds, sprint sideways 40). Reversal planted slide 1.10 -> 0.06 m/s, jump 2.82 ->
    1.85, sprint 180 4.87 -> 3.98.
  - *Turn in place*: **new** (`turn_in_place`, `AnimTuning::turn_*`, `step_*`). Before, a standing
    body turning kept its held feet where they were and the legs crossed (stance 95 degrees off the
    hips after a 90-degree turn) or, past 0.22 m, slid them back. Now the hips stay as they face in
    the world while the spine takes the twist; past 40 degrees (or a smaller twist held 0.5 s) they
    follow at 4.5 rad/s and each foot that falls behind is lifted and set down at its place, one at
    a time (0.26 s a step, up to 7 cm high). Stance after the turn 6 - 8 degrees (30 / 90 / 180),
    planted slide during a slow 180 0.27 -> 0.09 m/s, peak joint 12 - 13 rad/s. Works for the player
    (first and third person: the third-person turn at 65 degrees is smoothed by it), remote players
    and NPCs. Test: "standing, a turn of the facing is followed by the hips and the feet step round".
  - *Lean* into acceleration and travel; landing dip of the pelvis; airborne model with time to
    contact (legs reach down before landing). Jump anticipation is not possible without delaying the
    controller's jump, so there is none (by design: input is never delayed).
  - *Procedural layers*: breathing / weight shift / look / face / gestures (life layers), recoil,
    reload, hit flinch, bullet impacts, dying buckle. OK.
  - *Crouch*: a captured crouch walk. **Found, not fixed**: the crawl key lowers the eye to 0.4 m
    (`kEyeOffsetCrawl`), the animator lowers the hips to match, and the feet end up ~0.5 m under the
    ground (`vibe_animbench slide`, `SLIDE_TRACE="crawl key/forward"`: foot y -0.45 .. -0.52). It
    needs a prone / crawl capture (or a crouch that does not go that low).
  - *Swimming* (since 2026-12-26): posed in code, no capture - `anim/swim_pose.h` has the strokes as closed curves in the body's own axes (hands, elbows, palms, feet, roll, breath), `swim_layer.cpp` puts them on the skeleton and lays the body on the water by its head's height and the water's slope from feet to head; `[.swimdump]` prints a cycle. gameplay.md "Swimming".
    No ladders or vaults in the game.
  - *First person*: **new** `fp_weapon_motion`: the weapon (and the hands fitted to it) lags a turn of
    the view (both axes, critically damped, 0.07 s), lags the body's acceleration, bobs with the
    played gait's own hips (high-passed, so in step with the footfalls; gated by speed, so a hit or
    the idle's breathing does not move the sights), cants into a strafe, takes a sprint pose (turned
    in, muzzle down) above 9.5 m/s when not aiming / firing / reloading, sinks going up and rises
    coming down in the air, and drops with a landing. Aiming takes 80 % of it away. `fp_motion`
    scales it (0 = none). Not done: camera bob tied to footfalls (the view is the controller's; a
    bob there is a design decision), a captured reload / draw.
  - *Still open*: a 20-degree ramp at a walk shows 48 rad/s at the knee (flat: 30) - the ground
    probes at the stride's reach; distance-matched starts / stops / pivots; captured turn-in-place
    and pivot clips; a real sprint and back-pedal capture (G1); the crawl above.
  - *Round two (2026-12-01, later)* - the open gaps, in the coordinator's order:
    - **Human paces** (`game/player.h`: `kPlayerMove.max_walk_speed` 4.0, `kSprintMult` 1.7,
      `kCrawlMult` 0.4, `kAimMult` 0.45, `pace_mult()` - one rule for the controller, the body's
      request, the network's reconstruction, the bench and the tests): the movement key is a run of
      4.0 m/s (was 8), sprint 6.8 (was 12), crouched 1.6, aiming 1.8, a stick part way walks. Nothing
      in the docs gave a gameplay reason for 8 / 12 (the old "Quake feel" numbers); jump height,
      gravity, air control and every vehicle and aircraft are unchanged. The strafe-jump bonus now
      runs from the run to the sprint pace. There is no walk key: walking is aiming, crouching or a
      part-way stick.
    - **Running data**: 18 text-to-motion takes cooked into the motion database as locomotion
      (`vibe_animcook ... --loco C:/Users/gillis/dev/mocap/hy_loco`; prompts
      `hy-motion/vibe_prompts/loco.txt`; names `hy_*`): sprints (6.4 - 7.5 m/s), sprint and run starts
      and stops, run pivots, run turns left / right. Contacts labelled with the CMU runs' rule. The
      database's cruise pace per direction now counts a few seconds of a fast take
      (`motion_db.cpp kCruiseFrames`: forward 7.6 m/s), and requests are 1:1 up to 90 % of it
      (`character_animator.cpp`). Steady gaits now play at their own pace: the run (4.0) is CMU at
      rate 1.06, stride 1.00 (was rate 1.5, stride 1.63 at 8 m/s); the sprint (6.8) is `hy_sprint_s23`
      at rate 1.04, stride 1.00 (was CMU at 1.5 / 2.29); fastest joint 16 - 27 rad/s (was 26 - 36).
      Turning on the spot stays procedural (turn in place above): a turn clip would fight it, and the
      measured stance after a turn is 6 - 8 degrees. Not done: a captured walk (the generated walks were
      0.7 - 0.9 m/s), a fast back-pedal (the reversed CMU runs at 3.5 stand in).
    - **The crawl**: `kEyeOffsetCrawl` 0.12 (an eye 1.02 m up - 0.98 for the player since 2026-12-07, see "How tall everybody is": a deep crouch; was -0.5, a prone eye on a
      crouching body), and the hips' crouch drop and landing dip are taken by the knees
      (`pelvis_drop_`: feet() puts the feet back on the ground; never lower than hips 0.42 m up).
      Crouch walk: ankle within 0.4 cm (mean) / 1.3 cm (worst) of the ground (was 45 - 52 cm under it).
      Landing dip 0.14 m at most and slower (0.13 s) now that the knees take it. No prone crawl clip.
    - **Camera bob** (`CharacterAnimator::fp_camera_bob`, `AnimTuning::fp_camera_bob`,
      `VIBE_ANIM_TUNE=cam_bob=<0..2>`; applied in `world_render.cpp compute_frame_view`, first person
      on foot only): each foot plant of the played gait kicks the camera down, toward that foot and into
      0.2 degrees of roll; critically damped (0.12 s) back. 1.2 cm at the run, about 2 at the sprint;
      aiming 80 % less; nothing standing.
    - **The ramp knee**: the hips followed the lower of BOTH feet, so over a slope the swinging foot
      pulled them down and up 20 cm a step. Now only standing feet count. Up a 20-degree ramp: 21
      rad/s at the knee (48 at the old 8 m/s, 32 at 4 m/s before this fix).
    - Transitions with the new set (`vibe_animbench moves`): sprint start response 0.05 s, sprint stop
      0.13 s (decelerates through a stop take instead of 0.02 s to the idle). Shot: side view of the
      sprint (`VIBE_BODY_FRONT=3.2 VIBE_BODY_TURN=90 VIBE_BODY_WALK=6.8`).
    - **Foot contacts and foot skate, in the cook** (fixing the stop / reversal regression: 0.97 and
      1.35 m/s of planted slide): every cooked clip's contacts are recomputed from the foot's own motion
      (`relabel_contacts_strict`, raw_clip.h: the ankle or the ball of the foot within 4 cm of the ground
      under that step - its lowest within half a second - and under 0.45 m/s for 3 frames to plant;
      lifted above 7 cm or faster than 0.6 m/s for 2 frames; hysteresis). The generated takes are
      cleaned first (`clean_foot_skate`, `TakeSource::clean_skate`): each stance's foot pinned to one
      place with a two-frame blend and the leg solved by a two-bone fit that keeps the knee's plane and
      the foot's orientation. At run time (character_animator.cpp feet()): a held foot let go more
      than 0.20 m from where the pose has it takes a RECOVERY STEP (lifted over 0.16 s; it held its
      world place until it lifts) instead of being slid back by the release spring; locks are no longer
      dropped for a hard start or stop (`foot_lock_max_accel` 30 -> off) and only for an orientation
      warp swinging faster than 6 rad/s (`lock_max_warp_rate`, was 2); a lock given up while moving is
      taken up again at once; stopping, stride and rate return to 1 three times faster. Measured:
      planted slide at a stop 0.97 -> 0.07 m/s, at a reversal 1.35 -> 0.00, sprint stop 0.07; peak
      joint rate stop 18, reversal 22, start 29 rad/s (16 - 22 / 22 / 28 - 33 before) - no new spikes.
      Costs: the CMU runs' contacts went from 20 - 50 % (lenient rule) to 10 - 15 % a foot (one stance
      in a 1.1 s take; a few takes have none for one foot); 471 jumps found (was 490); sprinting
      backward (reversed CMU runs x1.5, no capture of its own) plays almost no stance. Bench:
      `BENCH_TUNE` keys `rmin`, `rtime`, `warpgate`, `lockaccel`; `MOVES_TRACE_MOVE=<move>` prints every
      planted frame (clip, speeds, locked / stepping / broken). Cook diagnosis:
      `VIBE_COOK_CONTACT_TRACE=1`.
- **Posture seen from outside (2026-12-02; the owner: "our posture while walking - it must really be AAA")**.
  Measured with the new `vibe_animbench <asset> posture` (the player's body as others see it - third person, rifle
  at the low ready, `sight_aim` - held 9 s on one input: trunk lean, hips / head bob, head turn rate, pelvis and
  chest yaw and their correlation, the rifle's yaw / bob, stride, cadence, planted slide, peak joint, clip
  switches; `POSTURE_TRACE=<gait>` + `POSTURE_TRACE_T=<s>` print frames; `BENCH_TUNE` keys `posture`,
  `handik`, `chestkeep`, `strafespeed`). Found and fixed (`anim/posture.h`, `CharacterAnimator::posture_steady`,
  the lean in `pelvis_and_warp`, the rifle in `arms`; `AnimTuning::posture_tp` .. `chest_swing_tau`; all of it
  off in first person): (1) the trunk's lean came from whichever take played (raw 9 - 48 degrees at the same
  pace) and 65 % of it was taken out, the speed lean with it - the run leaned 5.7, the sprint 18, the stick
  walk 7; now the slow part of the take's lean is moved onto `trunk_lean_target` (4 / 8.6 / 13 degrees at
  1.5 / 4 / 6.8 m/s, half of it sideways or backward) and the step-to-step rocking kept: 4.5 / 8.7 / 14.4. The
  acceleration lean is put on after that correction (it was mostly removed by it). (2) The head swung with
  the gait at 1.25 rad/s rms (run), 1.45 (sprint): its fast part (0.25 s high-pass) is 65 % taken out while
  moving - 0.45 / 0.72. (3) With a rifle in both hands the chest kept the free-armed capture's twist, 19 - 40
  degrees: 55 % of its yaw from the facing is taken out (Spine1 / Spine2) - 9.7 / 17.6. (4) The rifle at the
  ready hung fixed in the view's direction (0.0 degrees of yaw while the chest swung): it now takes 80 % of the
  chest's fast swing about its butt while it hangs at the ready or is carried low (none aimed, fired, through
  the sight) - 5.6 degrees at the run. (5) The aimed strafe (1.8 m/s) played 100STYLE's sideways run, which is
  a GALLOP (both feet off the ground each stride, hips 13.4 cm up and down): the cook drops the SR takes and
  cuts sideways flights out of the others (`raw_clip.h gallop_free_spans` / `sub_clip`; pieces `<take>_p<k>`;
  the transition takes and the rushed sidestep had them too) - now a sidestep, hips 6.7 cm, no flight;
  `strafe_run_speed` 3.2 -> 2.0 (the sidestep now tops out at 1.2 m/s), the strafe flip's planted slide
  1.95 -> 1.05 m/s with that. `soldier.qanim` re-cooked (225 -> 248 clips, 36.4 MB). Game hook:
  `VIBE_ANIM_TUNE=posture=0|1,head_steady=..,twist_damp=..,rifle_follow=..,strafe_run=..`. Tests:
  `tests/anim/test_posture.cpp`. Left: the aimed strafe at 1.8 m/s is a sidestep at rate 1.5 (a knee at
  40 - 42 rad/s once a few seconds, 0.09 m/s planted slide; `strafe_run=1.6` plays the forward walk on
  turned legs instead: 4.1 cm, 15 rad/s, but the hips 83 degrees off the chest); the strafe flip (1.05 m/s
  after, the old asset 0.57) and sprint 180 (1.51) slide; the run (CMU 35_21) turns its shoulders WITH the
  pelvis (correlation +0.90; the sprint -0.14) - no counter-rotation in that take; the stick walk at 1.6 m/s
  plays a jog start (StartStop_FR, 3.5 clip changes a second).
  ROUND 2 (2026-12-02, same day): (6) the strafe flip at a run let both feet go - the orientation warp swung
  the legs faster than `lock_max_warp_rate` (6 rad/s) and the locks were dropped and retaken frame after frame
  (1.13 m/s planted slide). Now: the hips take the warp up to `max_hips_warp` (60 degrees) and the FEET the
  rest (`foot_warp_`, their offsets turned in `feet()`); a held foot is let go when it is further from its hip
  than `lock_reach` (0.65 of the leg, across the ground - held past it the knee snapped round, 86 rad/s) rather
  than by the warp's rate alone; and through a PIVOT (the body accelerating
  harder than `pivot_accel`, 8 m/s2) the planted foot is held to `pivot_break` (0.45 m) and a lag of more than
  `pivot_step_min` (6 cm) is stepped out, not slid; the warp may swing the legs at `pivot_warp_rate` (9 rad/s, 6
  otherwise) before a held foot lets go - 9 everywhere snapped a steady diagonal sprint's knee (46 rad/s). Strafe flip 1.13 -> 0.50 m/s, sprint 180 1.51 -> 0.24 m/s,
  their peak joint rates 25 -> 22 and 33 -> 37 rad/s; nothing else in `vibe_animbench moves` changed.
  (7) The stick walk at 1.6 m/s played a jog start, 3.5 clip changes a second: start / stop / pivot / turn
  takes are tagged `kTagTransition` in the cook (100STYLE StartStop, CMU 16_08 / 16_57, hy_* takes named
  start / stop / pivot / turn), and the matcher (`MatcherParams::steady_time` / `steady_keep_ratio` /
  `steady_max_speed`) leaves them out of the search and keeps what plays more firmly once the request has
  held within `change_speed` of where it settled for 0.35 s in the walking band (under 2.5 m/s) - it now plays
  Neutral_FW, 1.17 changes a second (only below 2.5 m/s: applied to runs it put the sprint 180 at 3.75 m/s).
  (8) The controller: friction under `stop_speed` takes stop_speed x friction while the push is accel x
  wishspeed, so a wish under 1.5 m/s (a stick pushed a little, aiming at a slower pace) never got going -
  the body stood at 0.1 m/s. `update_player` pushes a slow pace as hard as stop_speed would; 2.5 m/s and up
  unchanged. (9) The aimed strafe's 40 - 42 rad/s knee is gone with (6) - (7): 16 rad/s, 0.04 m/s, 1.17 changes
  a second. Bench: `MOVES_PEAK=1` prints where a move's fastest joint is; `BENCH_TUNE` keys `hipswarp`,
  `pivotbreak`, `pivotaccel`, `pivotmin`, `lockreach`, `warpgate`, `steadykeep`, `steadytime`, `maxrate`.
  Tests: `tests/anim/test_posture.cpp` (a slow pace gets going; a steady walk plays a walk, no clip hopping).
  Tried and NOT kept (measured worse): aiming at 1.1 / 1.28 / 1.44 m/s instead of 1.8 - the captured sidestep
  (Neutral_SW, 0.5 m/s mean, 0.95 at most) still played at 1.5x and the forward aimed walk went from Rushed_FW
  at 0.83x to Neutral_FW at 1.5x hopping 6 times a second; a cap of the playback rate at 1.15 for steady
  walking paces - the planted slide went 0.04 -> 0.25 m/s (stride warping sideways cannot cover it).
  Left: the aimed strafe plays its sidestep at 1.5x (there is no captured sidestep faster than ~1.2 m/s -
  a new take is the fix); the strafe flip at 0.50 m/s (worst frame 2.6, at a lock taken up again) is not
  yet under 0.2; distance-matched starts and stops not done; the run (CMU 35_21) has no shoulder
  counter-rotation (correlation +0.90).
  ROUND 3 (2026-12-02/03): (10) TOUCHDOWN: a foot taken hold of is held where it was DRAWN the frame before
  (`Lock::drawn`), not where the pose has it now - the capture's foot often still moves on the frame it is
  set down (after a clip change, under the warp); at most `touchdown_share` (0.15) of what a held foot may lag
  at that pace (a whole frame at a sprint let the lock go: steady sprint 0.55 m/s; 0.3 bent a starting knee
  at 49 rad/s). (11) A FOOT NOT HELD STAYS WITHIN REACH (`reach_keep`): stepping back from a lag or easing
  back after a let-go, its offset keeps it within `lock_reach` of its hip, or no further than the pose has
  it - held in the world through the start of a recovery step while the body ran on, the leg was stretched to
  1.26 times its length and the knee snapped as the foot came back (44 - 49 rad/s through a start). Not for
  the let-go feet of a sprint (from 5 m/s; their stride is longer: a steady sprint slid 0.18 m/s). A long
  recovery step also takes longer (`recover_step_speed`, 3 m/s at most on average). (12) COUNTER-ROTATION
  (`counter_rotation`, 0.4, `posture_steady`): at a run (from 1.5 m/s, fully at 3) the chest is measured as
  it plays - beta, the share of the hips' fast yaw swing (high-passed over `chest_swing_tau`) it follows, a
  running regression over 0.6 s - and (beta + 0.4) of that swing is taken out of Spine1 / Spine2, which leaves
  the chest at -0.4 of the hips'; a take that already counters (the generated sprint) is barely touched.
  Run pelvis-chest correlation +0.90 -> -0.50 (chest yaw 9.7 -> 5.3 degrees), sprint -0.14 -> -0.61.
  Before / after round 3 (`vibe_animbench moves`, planted slide m/s and peak joint rad/s): strafe flip
  0.50 / 22 -> 0.08 / 23; start 0.12 / 26 -> 0.00 / 20; stop 0.07 / 18 -> 0.03 / 23; jump 0.27 / 28 ->
  0.14 / 27; sprint start 0.66 / 40 -> 0.52 / 33; sprint stop 0.15 / 31 -> 0.07 / 31; sprint 180 0.24 / 37
  -> 0.36 / 42 (WORSE: the one regression kept); posture bench steady sprint 0.00 -> 0.01. Bench keys
  `touchdown`, `tdshare`, `reachkeep`, `rspeed`, `counter`.
  Tried and NOT kept (measured worse): new generated sidesteps (HY-Motion, prompts
  `vibe_prompts/loco3.txt` / `loco4.txt` / `loco5.txt`, outputs `vibe_out_loco3..5`): `sidewalk_*` (1.2 - 1.4
  m/s, no flight) made the aimed strafe better (Neutral_SW -> hy_sidewalk_left_s11: slide 0.04 -> 0.00, head
  turn 0.69 -> 0.19 rad/s, 1.17 -> 0.50 clip changes a second; still played at 1.45 - 1.5x) but the strafe flip
  then picked a sprint start mid-flip and skated 3.07 m/s; `sidefast_*` / `sidehurry_*` / `sidebrisk_*` (1.6 -
  3.9 m/s) have flight phases (contacts under 50 %) or a 12 cm hips bob and 36 degree pelvis swing (a gallop);
  `side_*` (loco2, 2 - 4 m/s) gallop; `run_counter` / `jog_counter` were never picked (the run stays CMU 35_21)
  - hence the procedural counter-rotation. Also not kept: the warp waiting for a planted foot (at most 5.5
  rad/s while a foot is held: strafe flip fixed with the sidewalk takes but a sideways run's knee went 61 rad/s
  and the reverse slid 0.44 m/s), an eased lift for recovery steps (sin^2: slides up), a limit on how fast the
  knee pole turns and on how fast the hip-to-foot distance changes (no effect on the peaks).
  Left: the aimed strafe still plays Neutral_SW at 1.5x (a usable 1.6 - 2.0 m/s sidestep without flight did not
  come out of the generator); sprint 180 0.36 m/s; distance-matched starts and stops not built (the planted
  slide through a start / stop is 0.00 / 0.03 m/s already - the matcher's trajectory includes the deceleration
  and the rate fit plays by speed); turn in place is the existing step turn (90 degrees fast: 0.03 m/s, 12 rad/s).
  ROUND 4 (2026-12-03): (13) THE AIMED SIDESTEP, made from data we have: `stretch_stride` (raw_clip.h) takes the
  generated `sidewalk_*` takes (1.2 - 1.4 m/s, no flight, good feet) and makes each step longer at the take's own
  cadence - the root's travel scaled about the start, each ankle's path shifted with it from stance to stance (a
  planted foot stays planted; the stance is not widened), the hips lowered by one height for the whole take
  (3 - 8 cm: a foot within 0.97 of the leg in 90 % of the frames, never lower than the take had to be) and the legs
  re-solved by the two-bone fit of the skate cleanup. Cooked from `<loco dir>/stretch.txt` (lines "<file> <scale>",
  files under `stretch/` so they are not also cooked as they are), named `hy_<stem>_x<scale x 100>`; the four takes
  at 1.24 - 1.42 come out at 1.68 m/s. Aimed strafe at 1.8 m/s: Neutral_SW at 1.5x -> hy_sidewalk_left_s23_x142 at
  1.0 - 1.12x, stride 1.00, planted slide 0.04 -> 0.01 m/s, knee 16 -> 14 rad/s, hips bob 5.2 -> 4.7 cm, head turn
  0.69 -> lower, both feet down more than half the time (no flight). Tried first: scaling the ankles' paths as a
  whole (the stance widened 1.5x, the hips had to come down 12 - 15 cm) and lowering the hips frame by frame as each
  step needed (9.4 cm of bob). (14) The SPRINT 180 (0.36 -> 0.14 m/s): its worst frame was a recovery step's foot
  pulled in by the reach rule (11) while still on the ground - at a sprint the rule now acts on a stepping foot only
  once it is off the ground. Its peak joint rate went 42 -> 53 rad/s (a recovery step in the pivot take, which
  plays at rate 1.4 and stride 2.4 - 2.75 there); capping the stride at 1.5 - 2.2 made the slide 1.1 - 1.3 m/s.
  A proper plant-and-turn pivot is not built. (15) The NPC log (`VIBE_LOG_NPC_ANIM`) SPIKE lines now say how much of
  a joint's turn is its own (in the model's frame) and how fast the frame itself turns: in a walk-by run every
  spike was the joint's own (the frame 0.0) - the toe spikes (16.6 / 17 rad/s, two a minute, level 2 only) come from
  the animator, not the body's heading; the stand-up knee and hips were not caught (the test games were closed
  from outside after 10 s and 0.2 s). Bench key `maxstride`.
  (16) With the stretched sidesteps in the set the aimed stick walk (1.6 m/s, test "a steady walk plays a walk")
  settled on Neutral_TR1 and jumped inside it 2.3 times a second: the standing style's TR takes (changes of pace
  and way) are now tagged kTagTransition in the cook like StartStop (not Crouched_TR*: the crouch walk is one) -
  back to Neutral_FW at 1.17 a second, the aimed sidestep unchanged. The test prints the clips it played.

- **How tall everybody is** (2026-12-01; two numbers since 2026-12-07, game/player.h): the MODEL's eye
  `game::Player::kBodyEyeHeight` (1.66 m above the feet) and the player's own size against it,
  `kBodyScale` (0.964). The soldier's mesh, every NPC build (`body_scale_`, player_body.cpp) and the
  cooked animation (`vibe_animcook`, same rule) are scaled so the model's eye (its Head joint + 3.5 cm,
  1.771 model units; crown 1.891) is at kBodyEyeHeight: the model soldier is 1.77 m, men 1.71 - 1.83
  (`people_look` height x0.965 - 1.035), women about 1.65 - the NPC world keeps that size.
  **Changing kBodyEyeHeight means cooking `soldier.qanim` again** (the full line in
  `docs/animation/actions.md`) or the body is not drawn ("its skeleton is not the character mesh's").
  - (2026-12-09, "Animation round 5": kBodyScale 1.012 - the player a 1.80 m man, his eyes at 1.68 m - and the MetaHumans
    drawn on the same ruler, engine/mh_people.h drawn_scale. What follows is the round of 2026-12-07.)
  - **The player is smaller than the model** (2026-12-07, the owner: "our head position is too high, we
    should be roughly the same as the other npcs"). Measured with `VIBE_LOG_HEIGHTS=1` (it now also
    averages everybody on their feet within 25 m): the people standing about, posed, have their eyes at
    1.62 - 1.70 (men) and 1.45 - 1.55 (women: the bar's leaning guests and dancers dip), about 1.55 -
    1.62 all together; the player's camera was at 1.66. Now `kEyeOffsetStand` = kBodyEyeHeight x
    kBodyScale - 0.9 = an eye at 1.600 m (crouched: 1.02 x 0.964 = 0.98 m). The capsule is unchanged.
    The player's soldier - first person, third person, the copy the others see, getting into a car, in
    a seat, in a bed, as a ragdoll - is the same body at 0.964 (a 1.71 m soldier), so its eyes are where
    its camera is. HOW: the scale is in the body's MODEL MATRIX (`net::player_body_frame`, net_anim.h;
    a seat's is `player_body_frame(hip) * translate(-rest)`, the hips stay on the seat), so everything
    drawn or placed from it (mesh, shadow, ray-traced copy, wounds, ragdoll shapes - ragdoll.cpp takes
    the matrix's scale) follows. The animator works in the model's units: model-space inputs are
    divided by it (eye_local, aim point, torch), the world-space ones (position, velocities, gravity,
    the ground probe) by `pose_update_all` from `PoseJob::scale` (and back after the update); what it
    gives in the view's frame (weapon_offset, fire offset, the camera bob) is multiplied back
    (`net::held_offset_scaled`). `remote_animation_input(s, in, scale)`: players kBodyScale (the
    default), the NPC world 1. No re-cook, no wire change (the state is the capsule's middle; the eye is
    derived from it on each machine), so the protocol stayed 47.
  The view is `fov_horizontal_deg` (setting; degrees across 16:9, default 90 = 58.7
  vertical) - it was a vertical 80, 112 across at 16:9 and 128 on the owner's 3440 x 1400: people
  beside you were stretched at the screen's edge, which read as "we are much smaller". Aiming
  narrows the view to 0.72 of its height (world_render.cpp). `VIBE_LOG_HEIGHTS=1` logs the
  player's eye and the nearest drawn person's head joint, eye and crown every 4 s (tps.cpp).
- **Third person** (2026-12-01; `vk_engine/player/tps.cpp`, state `state/tps.h`; setting `third_person`,
  `third_person_left`; keys T and the middle mouse, bindable as "Third person" / "Third person:
  shoulder"): an over-the-shoulder camera 2.7 m back, 0.6 m to the side, 0.22 m over the eye (aiming:
  1.25 / 0.5 / 0.1 and the narrower view). On foot and swimming only (`hud_mode() == OnFoot`, not
  in fly mode); vehicles keep their cameras. Pulled in at once by the physics' bodies, the static
  colliders and the ground (five rays), eased back out over 0.3 s; nearer than 0.45 m the body is
  not drawn. The crosshair stays in the middle: `shot_aim` sends a shot from the body's eye toward
  the first thing the camera's ray meets beyond the body (game_loop.cpp). The body is the local
  animator posed as others see it (`first_person` off) and drawn through the other-player path
  (`draw_viewmodel` with `mp_->draw` = `TpsState::av`, `MpAvatar::own`: the gun in its hands, its
  own motion vectors); it faces the aim when aiming and for 1.5 s after a shot, else the way it
  moves (`tps_body_frame`); the keys move along the view. `player_eye_drawn_` is the player's own
  eye of the frame (`current_frame_view_.eye_pos` is the camera's). Nothing new on the network:
  others see the view's yaw. Hooks: `VIBE_TEST_TPS=1|0`, `VIBE_TEST_TPS_LEFT=1`, `VIBE_LOG_TPS=1`.
  **Aim offset** (same day, later): the aim (eye -> the crosshair's point, its depth eased as the
  log of the distance by a critically damped spring of 0.09 s, so a jump past a wall's edge is no
  pop) goes through critically damped springs (0.035 s); the animator is given the aim's yaw FROM
  THE HIPS (`CharacterAnimationInput::aim_yaw`) and its pitch, and spreads both over the three spine
  joints 20 / 35 / 45 % (`AnimTuning::spine_aim_weights`; the pitch's share plus neck and head as
  before; pitch followed from -70 to +80 degrees), the weapon frame turned with them. The hips stay
  until the twist passes 65 degrees, then turn in place to the aim (the motion matcher is told the
  facing turns); moving while aiming they follow the aim. `has_aim_point` / `aim_point`: the
  animator turns the rifle about its butt (three fixed-point steps) so its bore passes exactly
  through the point, as much as the rifle is up (aiming, a fresh shot - lowered at the ready
  otherwise); the arms are fitted to the turned rifle (two-bone fits onto both grips, as before).
  `WeaponDef::muzzle` is the drawn gun's (`held_muzzle`). Sent to the others (protocol 56, 2026-12-13): the aim itself -
  eye to the eased crosshair point, and its distance (`body_drive_local` -> `net::drive_to_state`); they turn the hips by
  the same rule (`body_drive::step`, where this paragraph's rule lives now - "One drive" above). Hook
  `VIBE_TEST_TPS_AIM=<pitch>,<yaw>` (degrees; the view held there, aiming, hips on the starting
  yaw); `VIBE_LOG_TPS=1` / that hook log the aim error at the muzzle twice a second ("[tps] aim:").
  **Face the view** (setting `third_person_strafe`, default on; off = the body faces the way it
  walks, as first built): the body is always on the aim - the hips follow the view (turn in place
  past 65 degrees, at once when moving: the motion matcher walks sideways and backwards), the
  spine twists and bends to the crosshair's point, and the rifle at the hip (the ready pose) is
  turned through that point too (`CharacterAnimationInput::aim_point_always`); right mouse raises
  it to the shoulder and brings the camera in. Hook `VIBE_TEST_TPS_WALK=<f|b|l|r...>[,<frame>]`
  holds movement keys from that frame (run without `VIBE_TEST_HOLD`); the "[tps] aim:" line then
  has the camera's yaw, the hips' yaw from it and the way the body moves.
  **Shouldered** (right mouse, third person; `CharacterAnimationInput::sight_aim`, set for the own
  body and for other players' copies - `aiming` is replicated - not for the NPC world). An upright
  tactical stance (the owner, 2026-12-01: "the head is too tilted"): the rifle comes UP to the eye.
  A chain in `CharacterAnimator::arms`: chest square, upper body ~8 degrees forward; head nearly
  upright (a fixed small tilt; `head_to_sights` is off for `sight_aim`); the rear sight
  (`WeaponDef::sight`, the drawn gun's rearmost lens: `held_sight`) `eye_relief` in front of the
  right eye on the line from the eye through the aim point (other players' copies: 60 m along their
  aim); the collarbone (up to 0.9 rad) raises the shoulder's pocket (`WeaponDef::shoulder_pocket`)
  to the KICKED butt (the shoulder takes the recoil, the head stays); what is left, at most 5 cm of
  the rifle toward the pocket; arms last, the right elbow down and out, the support elbow down.
  The shoulder pocket sits up toward the collarbone (`shoulder_pocket` y +3 cm); what the raised
  shoulder does not reach, the rifle slides to (at most 7 cm), then the head alone (at most 0.16 rad,
  after a fixed cant of about 7 degrees to the stock) turns the eye toward the line of sight. Measured
  with the rifle, one pose: head 13.5 degrees down from the line of sight, butt 0.9 cm off the pocket
  (`shoulder_pocket` x -8 cm: inside the joint, toward the collarbone), eye 10.1 cm from the rear
  sight and 2.6 cm off its line - all of it sideways (0.0 up). A last step (g) splits what is left by
  its direction in the rifle frame: sideways a roll at the neck base about the line (at most
  0.13 rad), up or down the rifle itself (at most 2 cm). The "[tps] sight:" line logs both parts. Blended from the hip pose by a
  critically damped spring (`AnimTuning::sight_halflife` 0.07 s, settled in about 0.2 s). Third
  person sets for the own body (player_body.cpp): a low ready (stock at the lower ribs, muzzle 30
  degrees down and across the body: `ready_shift`, `ready_pitch`, `ready_yaw`), `hip_fire_hold` 0.4 s
  (a shot from the hip snaps the rifle level - a 0.03 s spring on `level` - and onto the crosshair,
  then it sinks again), `recoil_duration` 0.12 s, `eye_relief` 9 cm. `VIBE_TEST_TPS_SHOT=<frame>`:
  one kick at that frame (no projectile), the sight line logged every frame for 12.
  `VIBE_TEST_TPS_ORBIT=<degrees>` turns the picture's camera round the head (to see a pose from the side). Not aiming, the third-person
  hip pose is lower (`weapon.ready_shift` 0.04 / -0.26 / 0.06, set in player_body.cpp only for the
  own body). `VIBE_TEST_TPS_AIM=<pitch>,<yaw>,0` gives the same view at the hip; the log's
  "[tps] sight:" line has the weight, the eye-to-sight and the butt-to-shoulder distances.
  **The rifle outside the body (2026-12-04; the owner: "the gun sticks inside the player's body; take a really
  good look").** Looked at in third person from the side, the front and above (`build/trshot/fix2_b2_*` the
  rifle, `fix2_b0_*` the laser gun: before; `fix2_a2_*`, `fix2_a0_*`, `fix2_x2_*`: after) and in the own view,
  standing, walking, running, crouched, aimed, looking 50 degrees up and down. Three faults, three roots:
  (1) *The low ready's place was inside the chest.* `tps_weapon_style` put the butt 23 cm under the right
  shoulder joint and 2 cm BEHIND it - the middle of the ribs: stock and receiver were in the body and only the
  barrel came out of the vest (`fix2_b2_hip_180.png`). Now 18 cm under the joint and 15 cm in front of it
  (`ready_shift` 0.00 / -0.20 / -0.08; `VIBE_READY_TP="x,y,z"` tries another): the butt lies on the front of
  the vest and the whole rifle is seen (`fix2_a2_hip_180.png`, `fix2_x2_hip_270.png`).
  (2) *The ready's shift turned with the view's pitch* (`CharacterAnimator::arms`: `mat3(V) * ready_shift`):
  with a look down "under the shoulder" became "behind the shoulder" - the rifle went through the chest and
  out of the back (`fix2_b0_down_90.png`: the gun's end behind the vest; `fix2_b2_down_180.png`: no rifle to
  see). The shift is taken in the body's level frame turned to the aim (`ready_frame`), also for the place a
  shot leaves from.
  (3) *The hanging rifle followed all of a look up or down*: 50 degrees down plus the ready's 30 stood it on
  its muzzle in the belly, 50 up put it in front of the face (`fix2_b2_up_180.png`). A rifle at the ready takes
  half of the look, between 52 degrees down and 14 up (`hang`); a shot from the hip still snaps it onto the
  crosshair (`level`). Crouched it hangs a fifth as much - it went between the thighs (`fix2_b2_crouch_180.png`).
  *The own view*: crouched, and with a look up, the support hand hung short of the fore-end, its fingers closed
  on air (`fix2_b2_fp_crouch.png`, `fix2_b2_fp_up.png`): crouched the body stands a quarter of a metre behind
  the eye and the arm is too short. What the arm cannot reach the shoulder joint itself goes to, in the own
  view only (`arms`, "what the arm still cannot reach").
  Hooks: `VIBE_TEST_TPS_ORBIT=<degrees>[,<metres>[,<drop>[,<higher>]]]` - the picture's camera that many metres
  from a point `drop` under the eye, level or `higher` and looking down (close-ups; 90 = his left side, 270
  his right, 180 his front); `VIBE_TEST_TPS_WALK` takes `c` (crouched) and `s` (sprint) besides f b l r.
  NOT changed / needs new data: the shouldered pose (looked at: `fix2_a2_aim_*`, as before); the own view's
  shadow is the own view's pose (a raised right elbow in the shadow when looking down, `fix2_b2_fp_down.png`:
  a second pose for the shadow pass would be needed); aimed in the own view the stock fills the bottom middle of
  the picture as a blurred dark block (`fix2_b2_fp_aim.png`: the model's stock ends 9 cm from the eye); crouched
  the hands still come from behind the camera's lower edge rather than from the shoulders (no captured crouch
  with a rifle); no captured aiming, firing or reload (G2): all of it is procedural.

- **The animation lab** (2026-12-12, agent "animlab"; `docs/animation/animlab.md`). `vibe.exe --animlab [all|<names>]` starts the real game on an 80 m floor over the sea (a metre grid, 10 and 20 degree ramps, stairs, dummies at 5 / 15 / 30 m) with the NPCs, place packages and other things the player's animation does not need switched off by existing `VIBE_NO_*` hooks (`animlab_preset_env`, main.cpp). Scenarios (`game/animlab_script.h`) drive the player's own input; after the pose `animlab_after_pose` measures foot slide, hip sway, matcher switches and mirror flips per second, the worst pose pop, MotionBricks' share and the barrel's angle to the crosshair (`anim/gait_metrics.h`: ONE definition for the game, offline harnesses and tests) and writes a CSV line and a log line a scenario; F5 side / top / orbit cameras (`animlab_view`, compute_frame_view), strips with VIBE_ANIMLAB_CAPTURE. Hooks into shared code are one line each (world.cpp, game_loop_test.cpp, player_body.cpp, world_render.cpp, vk_engine.cpp, settings.cpp). **Rule: the lab's start-up preset only uses switches that leave the ground and the roads as they are** (one that changes the ground rebuilds the region and road caches: a slower start).

## Ragdolls (`vk_engine/people/ragdoll.cpp`, `PhysicsWorld::add_ragdoll`)

A killed player's body goes to the physics: eleven capsules (pelvis, torso, head, upper arms,
forearms, thighs, shins) joined by cone joints and knee hinges, created in the pose and with the
velocity of the moment of death. The `Hit` network event carries where the shot struck and its
direction; the part it struck gets one bullet's momentum there, along the shot (2026-12-03: "Hit physics" below; it was a hand-picked knock and a shove for the whole body).
Each frame the capsules are read back into the skeleton and the mesh is skinned (until the
physics sleeps). Up to 6 bodies, 25 s each. The parts of one body do not collide with each other.
Each ragdoll has a floor slab of its own at the height the game's terrain function gives, so it
also works beyond the home tile. Test: `VIBE_TEST_RAGDOLL=<frame>` (+ `_Y` hit height, `_POWER`)
with `VIBE_BODY_FRONT`; `VIBE_RAGDOLL_DEBUG=1` logs positions.

- **A body that dies in a car stays in it (2026-12-01).** It fell through the car: a car's collision boxes are solid blocks (the cabin box holds the seats), so a ragdoll made in a seat started inside a box and was pushed out through the floor. Now a body whose pelvis is in a car's cabin gets the cabin's INSIDE as its car body (jeep.cpp `car_inside`, key bit `0x40000000` in `corpse_car_bodies`): floor, firewall, dashboard, the wheel's hub, both front seats (cushion and back), a rear bench where there is room, doors (sill-high on an open car), roof (if the car has one), back wall - 15 cm boxes in the car's frame from the car file's numbers (`hip_driver`, `steering_hub`, `floor_y`, `pedal_gas`, the collision boxes). It is a kinematic body moved with the car (`corpse_cars_set`), so the body goes with the car as it coasts to a stop (the NPC engine's driverless car) and slumps against the wheel, the door, the dash. The pelvis is held to the car (`PhysicsWorld::ragdoll_pin_to_corpse_car`, a distance joint with 12 cm slack - a seat belt), and the ragdoll is kept awake while the car moves. The car round a body is found where the pelvis IS now (was: where it fell). `VIBE_NO_CAR_PIN=1`: no seat belt. Log: `[ragdoll] a body died in a car ...`, `[ragdoll] the inside of <car>: ...`. Test: `VIBE_TEST_NPC_SHOOT=<frame>,1` shoots the nearest somebody in a car.
- **The player's run (2026-12-24).** Owner: "I don't like the running of our character, it looks a bit weird". The body stood
  upright and the chest and rifle stayed fixed while the legs ran. Now the trunk leans 10 degrees at a run and 17 at a sprint
  (`TrunkLean`), the shoulders turn against the legs and dip a little (`posture_steady` "THE SHOULDERS DRIVE THE RUN"), and the
  gun is carried across the chest (`player_motion.h run_tuck`, third person only). While aiming all of it eases out. Look at
  it in the animation lab, from the side and from behind.
- **Joints as a human's, ground as drawn (2026-12-01).** Owner: "people fall half into the ground at the bus stop; the limbs move to impossible positions". (1) Every joint's range is ANATOMICAL, from the table in `engine/ragdoll_joints.h` (tests `tests/test_ragdoll_joints.cpp`), in the body's frame (right, up, forward of the rest pose, turned with the parent bone as it is at death): spine, neck, shoulders and hips are Jolt swing-twist cones round a direction fixed in the parent (`RagdollPart::twist1/plane1`, fore/aft and sideways half-angles, a twist range from the child's own reference `twist2/plane2`; a hip flexes ~100 and extends ~20, a shoulder reaches 83 round down-out-forward); elbows (0..145) and knees (0..150) are one-way hinges whose axis is the rest axis turned with the upper arm / thigh, so its sign cannot flip. Was: a round cone round each limb as it happened to be (the forearm a cone: an elbow bent 69 degrees backwards; a thigh 51 behind the body) and the knee hinge about the thigh bone's own x axis. A pose at death past a limit widens just that joint (`[ragdoll] N joint limit(s) widened`). Joint friction per joint (2 - 20 N m), 16/4 solver passes for the joints. (2) A bus stop's paved strip and kerb are in `people_ground` (jeep.cpp; so in each body's height field) - it was in nothing the physics had, so a body lay on the land 14 cm under the paving; the shelter's bench, glass and bin are corpse props. Log at 3 s: `[ragdoll] lies with its <part> N cm over/INTO the ground drawn there ...` (WARN if more than 3 cm into it) and `[ragdoll] joints over the fall: ...` (a cone's worst, 1 = on its limit; a hinge's flexion range in degrees). (3) THE SHAPES FIT THE DRAWN FLESH: the capsules lay 1 cm into the ground but the drawn mesh 10 cm (its trunk's sides, the waist below the spine's joint, the foot past the ankle, the buttocks: flesh no shape held). Now, once, from the soldier's level-2 mesh the CPU keeps (`body_rt_rest_/skin_`, rest pose): each limb's radius is the 80th percentile of its flesh's distance from its line, and a box (rest axes, 8 mm inside the flesh) goes with the pelvis (its flesh), the trunk (its flesh: flat, wider than deep), the head, the hands and the feet (`RagdollPart::box*`, a Jolt compound with the capsule). Log `[ragdoll] shapes fitted to the flesh: ...`; at 3 s `[ragdoll] its drawn body's lowest point is N cm over/INTO the ground drawn there` (the mesh skinned on the CPU with the body's palette) and which bones' vertices are in. Bus stop: 10 cm into -> 0.2 cm over, no vertex more than 1 cm in.

**A dead person keeps their look (2026-11-27).** Owner: "when someone dies it becomes a soldier". The
body handed to the physics (`Corpse::av`) was a fresh avatar with `person` 0, so `draw_player_body`
drew it with `people_soldier_look()` - the soldier's kit, face and skin - whoever had died. Rule:
`corpse_spawn(..., from)` takes the avatar that was drawn alive (all three callers pass it: the death
clip's hand-over `npc_dying_pose`, the at-once fall in `npc_pose`, another player's body in
`multiplayer.cpp`) and the body keeps its `person` and `dress` (outfit, face, skin, hair, headgear -
`people_look`, from numbers that are the same on every machine, so the network needs nothing new),
its mesh level, and last frame's pose rows and place (the hand-over frame's motion vectors go on: no
pop). The person's build (taller / broader) is put into the pose at the hand-over, so the capsules
fit the body that is drawn; a body is therefore drawn without it (`draw_player_body`: `corpse`). A
player's own soldier is person 0, as before. What a person carried is not on the body (as before).
A body that lies on the coast road is an obstacle to the traffic (`jeep.cpp npc_feed_obstacles`).

## HY-Motion 1.0 was asked for and not installed (2026-11-25)

Tencent HY-Motion 1.0 (text to 3D human motion; github.com/Tencent-Hunyuan/HY-Motion-1.0). Two things stand in the way, read from its own files that day:
- **Licence** (`License.txt`, "Tencent HY-Motion 1.0 Community License"): it "does not apply in the European Union, United Kingdom and South Korea"; using the model OR ITS OUTPUT outside the licensed territory is "unlicensed and unauthorized" (section 5c). Animations made with it could not be used in, or shipped to, those places.
- **Hardware**: the README gives 26 GB of video memory as the minimum (24 GB for the Lite model); this PC's RTX 4080 has 16 GB. Community reports say it can run in less with the text encoder quantised or on the CPU - not tried.
Free data that covers part of the wish: the CMU database (already used for the runs) has sitting down on and getting up from stools and step stools (13_01..06, 14_27..36, 15_10); it has nothing for getting in and out of a car.

## Round of 2026-11-25, late: actions from text, the lane's end, the bridge-end strip, cliffs

- **Action clips** (text to motion with HY-Motion 1.0, played by name with inertialisation, hip warping and leg re-solving; the NPC engine's `Act`): see `docs/animation/actions.md`.
- **The strip running out from each bridge's end** (seen from the service station's bridge toward the sea): the baked road field stored "far" as +64 on both sides of a span; on the road's negative side the neighbouring texels read about -20, and the shader's bilinear read between them went through zero - a texel-wide strip of shelf and asphalt straight out from the span's end, on one side, as far as the field reaches. In a span the distance now keeps its sign (`highway.cpp bake`). Found by switching things off (`VIBE_NO_LANE`, `VIBE_NO_BRIDGES`) under a top-down capture.
- **The river's valley** (`wm_river`, both twins): one even side slope (the 1.3 beyond 40 m is gone) and a 12 m rounding where it meets the land. The cut used to END at 120 m from the channel - whatever stood higher there was sliced along that line; with the gentler side that became a wall with the mountain overhanging it. From 70 m out the side now climbs as the square of the distance, so the cut runs out into the land. (`far` and `near` are macros in Windows headers: not variable names.)
- **Cliffs are rock** (`terrain_rm_main_ground.glsl rm_cliff`, used in `terrain_rm_main_light.glsl`): on a steep face the colour is the scanned rock laid on the wall, with level beds and patches, instead of the flat palette (worked out from the ground plan: it smeared on a wall) with the scan as a tint.
- **The lane's end**: it comes up the little valley, turns west and runs its last 14 m straight and level through a gate in the car park's EAST side. (A loop round the knoll's north was drawn first; the least-radius rule flattened it and the lane arrived along the north side at 20 %, side-on to its gate.)
- **Plants and rocks on the lane**: everything that scatters asks "inside the road's bounds?" before "how far is the road" - and the bounds were the old castle road's. `Road::bb_*` now reach round the highways' lines in the home tile (`paved_bb_*` keeps the old road's own, for the shader); `Road::distance` reaches 22 m of a lane (it was 4.4 m); woods keep 7 m from a lane's middle.

## Round of 2026-11-25, night: what the continued checks found

- **The lane, looked at again after the bounds fix**: two stretches inside the home tile - no rock on the asphalt, trees stand back from it.
- **Getting into and out of a car, seen in captures** (a visitor's sports car in a bay, four moments each): in - standing, bending in, seated; out - seated, a foot out, stepping out, standing. Found on the way: with the hips warped a metre into the seat the "standing" foot stayed outside and the leg went through the door. A foot now goes with the body when the warp is large (over 0.18 .. 0.55 m), and stays put only when it is small (`CharacterAnimator::action`).
- **A car drove off across the country.** The rule for which bays a visiting car may use still had its old margin in `plan_visit` (the edit had landed in the other copy of the rule), a car was sent to a bay with no room for the turn, overshot, and with its target BEHIND it pure pursuit steers almost straight - for ever. Now: one constant (`kBayRunUp`) in both places; and a target behind the car means full lock toward it at a crawl (`drive`). Tests: no car is ever further than 6 m from the road outside the site.
- **Cars stood up to 35 degrees askew in their bays.** The way in is now a swing out, a quarter circle of 4.6 m and the rest straight; on a site the car looks less far ahead (follows its line closer); and over the last 7 m before it stands it also steers to lie ALONG the line (`drive(..., straighten)`). Test: within 12 degrees of the bay's line. On the real site: 7 degrees.
- The parked cars that never move stand only in bays visitors cannot turn into.

- **NPCs cast shadows (2026-11-25).** `npc_bodies_` join the same two paths the players use: within 40 m the nearest 6 bodies of everybody (10 since; 48 in a crowd) are in the ray-traced scene (`body_rt.cpp`: the sun's sharp shadow, reflections); to 90 m they are drawn into the small-object shadow map (`clutter_shadow.cpp`) - to 45 m one mesh level under the drawn one, beyond that the coarsest; further than 90 m none. Seen in a before / after capture: a person by a car now shades the door beside him.
- **The traced copies are updated, not built (2026-12-29, `body_rt.cpp copy_places`).** Each copy's structure was built from nothing in every frame. Now everybody keeps their place in the frame slot and the structure gets the new pose's positions (an update in place: the same triangles, so the same picture); every eighth time it is built anew, not all in the same frame, before a tree of boxes made for an old pose slows the rays. The compute queue's work for ten people goes from 0.3 - 1.7 to 0.2 - 1.2 ms, the frame gains 0.1 ms on average. The structures of a crowd (38 of the 48, 1.2 MB each with their build space and twice) are made when there is one, four a frame: 45 MB of video memory less everywhere else. `VIBE_BODY_RT_ANEW=1` builds every copy in every frame, to compare.

- **Start place, and lights at dusk (2026-11-25).** With no saved place a game starts at the service station (`world.cpp`: 1610, 521, looking south along the mart). `cars_need_lights()` (jeep.cpp): the clock's lantern factor over 0.1, or the sun under 12 degrees - NPC cars that drive have head and tail lights on from then (it was the sun under 7 degrees), with the lamps' glow drawn for them too (`jeep_fx`); the car the player drives puts its lights on once when dusk falls (L still switches them). NPC cars throw no beam on the road: the scene has one cone light, the driven car's. Seen at 18:35 and 20:30: a white glow and a red one up the road.

- **A sunken flat with grass hanging over it, between the station's wall and the highway bridge (2026-11-25).** The station's driveway rule (ground east of the plot = a ramp to the road's verge) ran on to z 587, past where the bridge's span begins (z 577). In a span the field's distance reads "far" (64): the shader built the ramp toward a road 64 m away; the CPU's ground returns the natural land in a span before it reaches the rule. Two grounds: grass, stones and physics on one, the picture on the other. The rule now ends at z 565..573 in both (`highway.cpp ground`, `rm_highway`), and the shader also skips it where the distance is "far". Rule for anything keyed to "distance to the road": say what happens in a span.

- **Still grass in the air there, and the player floating (same evening).** What was left was at the bridge's end itself: the CPU's ground switched from shelf to bare land on the exact line where the span begins; the shader reads "far" from the field's 4 m texels bilinearly and slides between the two over a texel. `highway::ground()` now reads the distance and the height AS THE SHADER DOES within 14 m of any span (the four texel centres, 4 k + 2 in home coordinates, bilinear). Outside home's chart the field is laid out in the chart's coordinates and the two can still differ at a bridge's end.

## People a hand above the ground (2026-12-04)

The owner: "i still see sometimes people floating a bit above the ground. like 10 or 20 cm. not sure why."

- **Measured first (`VIBE_LOG_NPC_FLOAT=1`, `npc_world.cpp`, rewritten).** Every 300 frames, for everybody shown within 120 m who stands or walks: the feet over what is under them - the higher of the ground people stand on (`people_ground`) and the top of a solid thing under the feet (a ray down through the physics world) - a line for each more than 4 cm off, then the count and the worst per class (`land` / `floor`, `home` / `away`). The close relief drawn over the land there is named in the line, apart. Result: on built floors everybody is within 4 cm. Who floated were PEOPLE OF A SITE FILE standing beside the site's floor: the five guards at the launch site's gate, 12 to 17 cm (`fix1_f3_before.log`).
- **Root: a height written down twice.** A site's `.nav` file gives every point a height, written by the script that made the model ("the ground beside the access road lies 0.10 m under the road"); the world puts the ground there 0.22 to 0.27 m under it. `npc.cpp` walks people from point to point and takes the height from the file.
- **The rule (`npc/foot_height.h`, `tests/test_foot_height.cpp`; `npc_world.cpp` `npc_feet_on_ground_impl`, right after the views are taken).** The simulation's height says WHICH LEVEL somebody is on; the feet's height is the top of what lies under them on that level: the higher of `people_ground` and a solid top under the feet, whenever that is within 0.5 m of the simulation's height (`foot_height`); further off - an upper floor without a solid, a seat - the simulation's height stands. With NOTHING SOLID found under the feet somebody is only lifted onto the ground, never lowered to it: part of the launch pavilion's terrace is a drawn deck 0.45 m over the land without a solid (`fix1_f4.png`, person 113) - the first version of the rule stood him in it. The drawn height follows a change at 1.6 m/s (`foot_follow`: a kerb is stepped on), a change of level at once. For everybody of the NPC world who stands, walks, works or runs within 150 m of the eye; hits, shades and bodies read the same views. `VIBE_NO_FOOT_GROUND=1`: as before, to compare.
- **Seen**: the gate's guards 12-17 cm over the verge before, on it after (`fix1_f3_before.png` / `fix1_f3.png`: the guard stands lower by that much; the hook's lines are gone in `fix1_f3.log`). The hook measures against the same two heights the rule uses, so "0 of 18 off" says the rule is applied everywhere, not more.
- **Not changed, and why**: people stand on the land WITHOUT its close relief (the rills and stones the ground draws 5 to 20 cm over it within 26 m of the eye), like the player, whose physics stands on the same land - on open soil feet are that much in the relief, for everybody alike. Somebody at a wrong height with nothing solid under him is not corrected (the rule cannot tell him from the man on the terrace's deck), and the hook lists that man as 0.45 m off: it does not know the deck either. A drawn floor without a solid that lies OVER a solid, less than 0.5 m, would be stood in: none was met at the gate, the pad or the car park, but not every site was walked.

## People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35)
- **Shot people still flew sometimes** (the owner: "people still fly sometimes when shot"; `npc/hit_physics.h` "THE LAST WAYS A SHOT BODY FLEW", `people/ragdoll.cpp` corpses_update "A SHOT BODY FALLS", `npc_world.cpp` the at-once path; tests in `[hit]`). The 2026-12-03 limits held a body handed over by a reaction clip, part by part, for one second, and not at all while any moving car was within 7 - 8 m. Left over: (1) a person shot on a seat, while sitting down or getting into a car (the hips carried by a warp) went to the physics at once with the animation's velocity as it was - a warp moves metres in a frame - on every part, and the hold allowed that speed + 6 m/s. Now `shot_start_velocity`: at most a sprint (7 m/s) along the ground and a step up or down; the car's speed only when he rides in one. (2) A body that starts inside a desk, a chair or a wall is pushed out by the physics at up to the fall's speed on every part - each within the limit, the whole body sliding metres. Now its middle is held too (`shot_hold_correction`: what it walked + 2.5 m/s, taken off every part alike so the fall in it is kept) for `kShotHold` = 1.5 s (car_hits.cpp lets a car strike a body from 1.5 s). (3) A car only lets the body go when the body is in its footprint or within 0.9 m of it (`car_at_body`), not anywhere within 8 m. A body in a car's cabin (`car_pin`) is not held: it goes with its car.
- **Empty hands** (`game/weapon_select.h`: `WeaponChoice`, `weapon_pick` / `weapon_toggle_away` / `weapon_cycle`, `PadTapHold`; tests `[weapon][holster]`). `holstered_` beside `weapon_`: `gun_in_hand()` / `tablet_in_hand()` are false with it, so nothing fires, aims, or calls a strike; the viewmodel is not drawn (`props.cpp`), the third-person and remote bodies take `HeldItem::None` (free arms: `tps.cpp`, `player_body.cpp`, `net_anim.h`), the HUD says HANDS. Keys (window.cpp `kActionInfo`, so the menu's Controls tab lists and rebinds them): 0 = away / back, 1 / 2 / 3 take that weapon, the mouse wheel goes round laser - tablet - rifle - empty hands (only while the cursor is captured), the controller's D-pad right: a tap is the next, a hold (0.4 s) puts it away - the common shooter's habit; weapon 3's old D-pad right default is dropped. Network: the weapon byte's value 3 is empty hands (protocol 35).
- **A HANDS tile in the weapon bay (2026-12-05)** (`ui_gamehud.cpp`, `assets/hud/weapon_icons.png`, `tools/hud/make_hands_icon.ps1`). The bottom-centre bay has five tiles: 1 LASER, 2 AIRSTRIKE, 3 RIFLE, 0 HANDS, F LIGHT - the ring's order (laser - tablet - rifle - empty hands) and the torch last, apart from the ring. Empty hands lights the HANDS tile (larger, framed, amber) as a weapon lights its own. The atlas is one 256 px cell per icon, white on transparency, tinted when drawn; a tile names its cell (`Slot::cell`), so the tile order is free of the atlas order: cells 0..3 are the original artwork (laser, airstrike, rifle, light), cell 4 the open hand, drawn by the script (System.Drawing, the same filled-silhouette style with details cut out; it keeps cells 0..3 and writes five, so it can be run again).
- **The controller per mode (2026-12-05)** (`game/pad_map.h`: the tables, the dead zones and curves, `car_pad` / `air_pad`; `engine/window.cpp` `consume_input(bindings, mode)`; tests `[pad]`). Root: the pad had ONE table, the walker's, and every vehicle reinterpreted it - the car took the left stick's y as its pedal (no triggers), A as the handbrake, the aircraft flew on the right stick and read the D-pad and L3 straight from GLFW (air_combat.cpp), and the walker's D-pad down (home), D-pad up (fly mode), LB / RB (weapons) still fired from the driver's seat. Now `vk_engine.cpp` hands `consume_input` the mode of the last frame (Menu / Pilot / Driver / Passenger / Foot) and in Driver and Pilot the walker's pad bindings are off: that mode's own table is the whole pad, and what it gives is written into the InputFrame fields the vehicle code already reads (the car: `move_x` wheel, `move_y` = throttle - brake, `jump` handbrake, `sprint` turbo, `vehicle_key`, `edit_key` out; the aircraft: `look_x / look_y` the stick, `move_x` rudder, `move_y` the throttle lever's rate, fire, alt_fire bomb, crawl flares, reload gear, cam_key, jump brakes, `edit_key` out) plus `in.car` / `in.air` for what has no field (lights, view, look back, flaps, afterburner). Keyboard and mouse: unchanged. All three tables are listed and rebindable in the menu's Controls tab (on foot / driving / flying; saved as `bind_pad_*`, `bind_car_*`, `bind_air_*`); the HUD's key hints in a car and an aircraft name the pad's buttons from the tables when the pad is in use. Start is the menu's in every mode (never bindable), Guide the system's. Analog: triggers with an 8 % dead zone, then linear; steering the left stick's x alone with the stick dead zone and a 1.35 curve; the flight stick round (diagonals stay diagonal) with a 1.6 curve; the walker's look stick as before.

  | mode | layout (was -> now) |
  |---|---|
  | on foot (and passenger) | A jump, B crouch, X reload, Y use, LB / RB weapon 1 / 2, LT aim, RT fire, L3 sprint, D-pad right next weapon (hold: away), D-pad down home, View rocket camera - as before. Changed: torch R3 -> D-pad up, fly mode D-pad up -> D-pad left, third person (none) -> R3, previous brush D-pad left -> none (X goes round them all). Keyboard-only: photo, wireframe, brush size, the shoulder. |
  | driving (every ground vehicle: cars, trucks, the works vehicles - all drive through jeep.cpp) | was: left stick up / down throttle-brake, left stick x steer, A handbrake, L3 turbo, Y out, no pad for lights / view / function. Now: RT throttle, LT brake / reverse (both analog), left stick steer, right stick look round (springs back), A handbrake, RB turbo, LB the vehicle's function (siren, tipper body), Y out (the button that got you in), View next camera, R3 look back (held), D-pad up head lights. |
  | flying | was: left stick throttle (y) and rudder (x), right stick pitch / roll, RT gun, LT bomb, B flares, X gear, A brakes, L3 afterburner, D-pad up / down flaps, D-pad left lights, Back view, Y out. Now: left stick pitch (back = nose up) and roll, LB / RB rudder, RT / LT throttle up / down (analog rate), A gun, B bomb, X flares, Y out, View camera, D-pad right gear, D-pad up / down flaps, D-pad left lights, L3 afterburner, R3 wheel brakes. |
  | menu | The pause menu's own keys (2026-12-06, `InputFrame::nav`): D-pad / left stick move, A choose, B back; Start opens it and leads back. On its Settings page the window's widgets are ImGui's pad navigation. |

  A changed walker default needs a row in `engine/settings_migrate.h` (settings version 3 drops `bind_pad_flashlight / fly / brush_prev / third_person` from an older file, so the new defaults reach it; every other choice is kept). Hooks: `VIBE_TEST_PAD="<frame>:<items>;..."` - a synthetic controller read through the mode's table like a real one (A B X Y LB RB BACK L3 R3 UP DOWN LEFT RIGHT, LX= LY= RX= RY= LT= RT=); with it `[pad]` lines say what the table made of the pad, what the car (`[pad] car: pedal, wheel, km/h, gear, lights, view, look-back`) and the aircraft (`[pad] aircraft: stick, rudder, throttle, gear, km/h, height, nose, bank`) did; `VIBE_LOG_PAD=1` the table's part with a real pad; `VIBE_TEST_PILOT=<frame>,3` starts the aircraft in the air (300 m over the runway, 90 m/s, gear up) with the controls the player's; `VIBE_TEST_MENU=cpad` the Controls tab scrolled to the driving table. NOT verified with a real pad in the hands (only the synthetic one).
- **Sleep in a bed** (`game/sleep.h` `SleepRun`, `sleep_wake_hour`; `vk_engine/player/sleep.cpp`; tests `[sleep]`). The beds are written by `tools/residential/make_shoreside.py` (`bed` lines in `assets/residential/house_?.col`: the mattress's middle, its head end, its width - 11 beds in the five house types) and registered by residential.cpp (`sleep_bed_add`). E looking at one within 2.3 m: he lies down on it (the body turned onto its back - `sleep_body`; the eye on the pillow looking up - `sleep_view`), the screen goes dark, the clock is set to 07:00 (8 hours on when 07:00 is under 2 or over 12 hours away), then he gets up beside it; E any time gets up at once without a jump. MULTIPLAYER: the authority (the host, or no network) moves the clock only when every player is in bed (`net::kFlagSleep` in the state flags) and the clock goes to every client the usual way (mp_sync_world); a client never sets it - it wakes when the host's clock jumps. The others are told "WAITING FOR THE OTHERS TO SLEEP n / m". Hooks: `VIBE_TEST_SLEEP=<frame>`, `VIBE_LOG_SLEEP=1`.
- **The officer at a scene** (the owner: "somebody steps out but walks to a point that doesn't make sense ... let it actively go to the place ... maybe check his phone"; `npc/officer_scene.h` `officer_goal` / `officer_beat`, `npc_traffic.cpp` step_officer; tests `[officer]`). The cause: his goal was a post fixed to his CAR (5.4 m ahead, 3 m right), and the car stops the incident's radius + 30 m short; only off the course, with the place 14 - 90 m off and clear, did he walk toward it, stopping 7 m short. Now the place itself is the goal: the line from his door (round the car's nose or tail when the place is across it) to the place, stopped 1.3 m short (+ the incident's radius: never in a crater - the radius now goes with the call: `police_send(..., radius)`, `SecOrder::radius`, `call_rad`), and at the last point he can walk to along it (ground steps under 1 m, nothing solid). There he goes through a 32 s round: looks round the place, kneels at it when it is a body (looks on at a crater or a wreck), talks into the phone (Item::Phone), points, looks round again - the crowd's manners, so the renderer needs nothing new (the crowd's reset now leaves officers alone). Back the same way when the scene is released. Seen in the game (`VIBE_TEST_INCIDENT_NEAR_POLICE=600,4,90,15,0 VIBE_SECURITY_CAM=8,34,42,88`: an incident 90 m ahead of the first police unit, the eye behind its car, a picture at each of those seconds): he leaves the car, walks up the verge to the place, is there while it is held, and walks back to the car when it is released.
- **Tyre tracks that stay** (2026-12-05, later; the owner: "there are no dirt marks when driving on dirt road"). THE CAUSE: the soil's wear is a HALF float (`track_stamp.comp` rg16f, `track_rim.comp` rgba16f) and was faded every frame by exp(-dt / 600) = 0.99999 - under the half float's spacing (1/2048 at 1); the GPU rounds toward zero when it writes one, so each frame took a whole step off and a rut was gone in about 12 s at 165 frames a second instead of 10 minutes. By the time a driver looked back nothing was left; the earlier test picture hid it because its made-up car (`VIBE_TEST_TRACKS=1`) went round every 7 s. Now the fade is gathered on the CPU and applied in steps of 6 s (`soil_tracks.h fade_step`, `PostFxState::trk_soil_acc`, post_fx.cpp) - 1 % a step, the factor exactly 1 between steps. RULE: never fade a half-float picture by a per-frame factor closer to 1 than its spacing - gather the time and step (the snow's refill in `post_fx_tracks` still fades per frame: with light snowfall its tau of 80 s / fall reaches the same limit - not changed here). Also: the marks' colour goes by the WEAR (`track_soil.glsl track_soil_mark` = `soil_tracks::mark`: one pass of a car 0.8 - 1, a walker 0.2), not by the depth a dirt road's packed body leaves (60 %; one pass darkened it by some 13 %) - packed earth 40 % darker and browner on any soft ground; and in grass the plants' trail is held down along the wheels' lines while the wear lasts (`grass_trail.frag` reads the tracks, binding 55 + 59; `soil_tracks::grass_down`), so tufts no longer stand up over the ruts in a second. Test hooks: `VIBE_TEST_DRIVE=track[:<laps>[:<m/s>]]`, `access[:<m/s>]`, `quarry[:<m/s>]` (jeep.cpp `dirt_route`: the player's car drives that dirt road at 12 m/s and stays standing at its end), `VIBE_TEST_TRACKS=3` (no made-up car; the soil's rut red, magenta where the ground counts as soft), `VIBE_LOG_TRACKS=1` (stamps and the nearest car's speed every 120 frames). Tests `[tracks]` (with a half-float round-toward-zero model of the old fade). Seen: the player's jeep down the race track's access road at 12 m/s, looked back at from the chase view 70 s after it stopped: two dark lines to the window's edge 28 m back (`build/trshot/marks_after_access.png`; before: nothing at the same place, `marks_dbg2.png`). NOT seen: grass held down in a field, the quarry road, the hill track, NPC cars' marks, the shared build. Cost: the trail pass reads 4 more texels for each of its 65,536 (not measured); the ground pass the same samples as before.
- **[marks2 2026-12-05] Tyre tracks in the world, not only round the camera** (the owner looks back down a track or drives a lap and expects the marks still there; they were lost 32 m behind, the fine window being 64 m round the eye). THE WAY: beside the fine window the soil's wear also lives in WORLD-ANCHORED TILES - 64 m of 256^2 texels of 25 cm, R16F, in a pool of 64 layers of one array picture (8 MB), found through a table of 64^2 entries (tile x, tile z, slot; 64 KB) by the tile's place mod 64 (`engine/soil_tracks.h` "THE MARKS IN THE WORLD", `TilePool`; `shaders/track_coarse.comp`; scene bindings 72 + 73, `descriptors.cpp`; `post_fx.cpp` `post_fx_tracks`). A tile gets a slot when a wheel first marks it (the slot is cleared then), keeps it while marked, and is freed `kTileLife` (40 min) after its last mark, or - the pool full - when it is the one marked longest ago; the table goes to the GPU only when it changed. Every wheel within 256 m (`kStampReach`, `grass_trail.cpp`) stamps the tiles, the nearest also the fine window (`trk_n_fine`: the fine window's stamps come first). The ground reads the fine window close by and the tiles beyond, blended at the window's edge (`terrain_rm_pebbles.glsl` `track_soil`, soil block out to 600 m in `terrain_rm_main_light.glsl`); the fine window takes what re-enters it from the tiles (`track_stamp.comp`, bindings 4 + 5). The tiles fade with the same 6 s steps as the fine window (one dispatch over all 64 layers each step). Why not a second, coarser window round the camera: tried first (512 m, stored wrapped) - a lap of the race track is ~380 m across, so whatever was more than 256 m from the moving car was cleared; tiles do not move with anyone. THE SNOW'S REFILL had the same half-float fault (80 s / snowfall: 0.9999985 a frame, ruts in falling snow gone in seconds): now `fade_folds` gathers dt / tau and fades in steps of 1 %. Cost: 8 MB + 64 KB; the trail/wind/tracks passes together 0.11 ms (gpu-passes `trail_wind`, as before). Tests: `test_road_decks.cpp` "tyre tracks in the world: the tiles' pool keeps a lap", "the snow's refill survives the half float too". Hook: `VIBE_TEST_JEEP_CAM_AT=<x>,<y>,<z>,<yaw>,<pitch>` (the view stands there once the test car stands), `VIBE_LOG_TRACKS` also logs the slots in use. Picture: after `VIBE_TEST_DRIVE=track:1:16`, `VIBE_TEST_JEEP_CAM_AT=1162,400,2330,0,-1.55 VIBE_TEST_TRACKS=3`: the whole loop's ruts from 400 m. OPEN: every car's wheels take tiles, asphalt too (the CPU does not know the ground) - by the highway the 64 slots were full within seconds of traffic; the lap's tiles survive because they are marked last, but much traffic near a track would push the oldest of its tiles out (128 slots = 16 MB, or no tile for a wheel on a road, if that matters). Not verified: a lap with the marks seen from the driving camera after the ten minutes' fade; snow refill in falling snow by eye.
- **[marks3 2026-12-05] Only wheels on soil claim a tile.** A car on a hard road - asphalt within 5.7 m of a road's line in its own measure (`highway::distance`: junctions, ramps, bays included), or a bridge's deck (`highway::deck`) - claims no tile of the tracks in the world; on a dirt road or the race track (`highway::on_dirt`), on grass, mud, sand or snow it does (`engine/soil_tracks.h` `claims_tile`, jeep.cpp's same 5.7 m rule for rubber or dust). `grass_trail.cpp` asks once a moving car a frame and the stamps carry it (par.w = 1); `post_fx.cpp` gives such stamps no tile and `track_coarse.comp` skips them (the fine window still takes them: on asphalt the ground shows no rut anyway). Before, the highway's traffic had all 64 slots in seconds and would push a lap's tiles out. Test: `test_road_decks.cpp` "a wheel on a hard road claims no tile" (ten minutes of highway traffic beside a lap: no tile claimed, the lap's tiles all kept; the same traffic without the rule pushes them out). `VIBE_LOG_TRACKS` also logs how many moving cars were on a hard road and the time the asking took. Not covered: paving that is not a road line (the station's terrace, the airfield's aprons, the launch pad) still counts as soil here: it takes slots (whether a mark shows there is the ground shader's own soil test, as before).
- **[ruts 2026-12-05] Ruts that are felt** (the owner: deeper ruts on loose ground, their shape seen from the seat and the chase view, the car feeling them). ONE FIELD ON THE CPU (`engine/soil_field.h` `soil_tracks::Field`; the rules in `engine/soil_tracks.h` "[ruts]"): the soil's wear as floats in world-anchored chunks of 8 m (128^2 texels of 6.25 cm; made where a wheel first presses, dropped 40 min after its last press or - at 768 chunks, 48 MB - the one pressed longest ago; the 6 s fade steps of before). Each frame `post_fx_tracks` stamps it with every soil-wearing stamp of the frame (`grass_trail.cpp`) and writes the window's texels that changed into a host-visible buffer of halves (2 MB, by world texel mod 1024) that `track_stamp.comp` reads (binding 4; the old re-fill from the tiles is gone: the CPU has it all). WHY THE CPU OWNS IT: the wheels need the rut in this physics step, not a read-back two frames late and only inside 64 m; and a GPU picture plus a CPU twin cannot agree - the GPU rounds to half on every write. THE SHAPE: the displacement can only raise the ground, so a rut is drawn and felt as a floor at the old ground with the pressed-out earth standing beside it: relief = 4.9 x max(blur(depth) - depth, 0), blur a Gaussian of sigma 25 cm (`kBermSigma`, 2 x 12 taps) - `track_stamp.comp` blurs across (stored as a half), `track_rim.comp` along and makes the relief, `Field::relief_texel` does the same sums from the same halves (drawn and felt 0.16 mm apart at most). HOW DEEP by where the wheel presses (`press_of`, `ground_kind`; `grass_trail.cpp press_at`: asphalt within 5.7 m of a road's line, a deck, the drive pads, the castle road's paving = hard, nothing; `highway::kDirtK` the haul roads = firm; the race track and the hill track = loose; anything else = field; mud x 1.6 the press, x 1.3 the most): pressed after 1 / 3 / 10 passes - race track 2.5 / 6.3 / 8.5 cm, haul road 1.0 / 2.8 / 3.0, field 1.6 / 3.5 / 3.5, mud first pass 3.8 to 11 cm; DRAWN (berm top to floor) loose 2.3 / 5.9 / 10.6 cm, firm 0.9 / 2.5 / 3.8, field 1.5 / 3.7 / 4.7. A pass adds once whatever the speed and frame rate: a texel takes a frame's capsule only between the line through the frame's start - the line the frame before ended with (`Field::stamp`, `ends_`) - and the line across its end, so the joints of a bent path neither skip nor double a texel (two machines' paths bend differently: without it they were 20 mm apart). SEEN: the ground shader's soil block (`terrain_rm_main_light.glsl`) puts the relief into the screen-space displacement divided by that pass's growth with distance (1 + 4 d / 100) so it is drawn as high as it is felt, the material's own bumps pressed flat in the rut; the walls in the normal to 80 m (step growing with distance: the tiles' 25 cm beyond the window); the rut's own shade - 4 steps toward the sun within 40 m; puddles lie in the ruts by themselves (the rain reads the displaced height). FELT: `PhysicsWorld::set_ground_relief` (the field, scaled to 0 under lying snow as the shader's mask) is asked by the cage car's wheel rays (`CageWorld::ray`) and by the rigid car's wheel tester (`ReliefTester` round Jolt's cylinder tester, physics_world.cpp): the hit is raised by the relief and its normal tilted by its slope (`relief_on_hit`; ground only, n.y >= 0.3; car bodies never touch it). A wheel 12 - 15 cm off the groove's middle (5 passes) is lifted 5 - 7 cm and pushed back toward the middle with 0.5 - 0.9 of its load: the ruts tug the steering, the berm bumps. MULTIPLAYER: nothing sent, no protocol change - every machine stamps every player car it knows (`body x wheel_pos`, any distance, not when airborne) and the NPC traffic by the same rule; tested: a machine at 60 fps seeing the other's car from 20 Hz snapshots, 3 mm noise, 3 laps - 5.9 mm apart at most, 0.14 mm on average. Cost: CPU stamping 1.3 us a frame (4 wheels), a wheel's height 8 us (0.03 ms a 120 Hz step of 4 wheels), window sync 6 - 20 us a frame in the game; memory 2 MB buffer + the chunks (in the game two laps of the race track's ~580 m, its run-offs and the traffic near it: 299 chunks, 18.7 MB; at most 48 MB); GPU (gpu-passes, 1280x720 on the race track) `trail_wind` 0.28 - 0.33 ms driving, 0.17 standing (the stamps' pass with the berm's two blurs over the 1024^2 window; 0.11 before), `w_terrain_ground` 0.63 ms, `w_ssdm` 0.10. Tests `[ruts]` (`tests/test_soil_ruts.cpp`: depth by kind, the drawn shape, speed / frame-rate invariance, drawn vs felt from the GPU's own sums, the tug, replication, the window sync, cost) and the `[tracks]` tests rewritten for the new rule. Hook: `VIBE_LOG_TRACKS` also logs `[ruts] field` (chunks, MB, stamps, texels written, us). Pictures (after `VIBE_TEST_JEEP=1,9 VIBE_TEST_DRIVE=track:<laps>:<m/s>`): `build/trshot/ruts_chase.png` (chase view on the second lap: the first lap's ruts ahead, berms and walls to some 60 m), `ruts_close.png` (two laps, the view standing 3 m over the track: grooves with lit and shaded walls from 2 m out), `ruts_far.png` (one lap, from 22 m up: the marks along the track to some 200 m - the tiles beyond the window). At 16 m/s the test drive leaves the track in the bend at (1030, 2265) - on the first lap too, before any rut: the route's speed, not the ruts; 14 m/s keeps it on. NOT verified: a two-machine game run; the rigid (Jolt) car's tester in a game (the jeep is the cage car); the band 32 - 48 m from the eye draws the tiles' depth, not the berm (the fine window is 64 m); `track_coarse.comp`'s tiles keep the old per-capsule rule (drawn far off only).
- **The desk seats' arms** (item checked 2026-12-05): already right since f5e6c479 (`npc.cpp` `desk_aim`, `kDeskReach`); the depot office's man has his hands on the desk.

## Shoulders, and no limb inside a body or what it touches (2026-12-07, agent "limbs")
The owner: "is it possible in our animations that limbs can never go inside another limb? ... also make sure that objects
around it are part of it. also do something about weird pose of shoulders of people. they are too wide or neck is weird".
- **The shoulders: a retarget fault, not the bodies** (`src/anim/offline/retarget.cpp` `cmu_params`, test `tests/anim/test_import.cpp`
  "[retarget]"). Measured on the cooked clips (collarbone = LeftShoulder -> LeftArm, its slope in the chest's frame; the body's rest
  slope is 9.4 degrees DOWN): 100STYLE -7 .. -10, the text-to-motion clips -27 .. +41 (arms up and down as they move), but every CMU
  clip +14.6 .. +36.5 - the shoulder joints 7 - 12 cm higher, up at the ears, the neck sunk between them, the shoulder line square.
  CMU's collar joint starts at the middle of the spine and its bone points 13 - 34 degrees up depending on the subject, and the
  retarget matched each bone by its DIRECTION; CMU hardly ever turns that joint, so ours was held up at CMU's slope in every frame.
  Those clips are what the people standing about play (`st_still`, `st_wait_strong`, `st_at_ease`, ...), the workers (`wk_*`), the
  drills (`ex_*`) and the CMU runs. Now the collarbone is matched by its TURN from rest (no direction fix): all CMU clips at -9.4.
  100STYLE and the SMPL-H bodies put the joint at the breastbone as ours, so for them the direction stays right and they are
  unchanged (the cook gives them byte for byte as before). `soldier.qanim` re-cooked with the full cook line
  (docs/animation/actions.md). The builds' own widths were measured too (shoulder joints 0.34 m women, 0.36 - 0.40 men; deltoid
  breadth in the A pose 0.47 - 0.48 / 0.51 - 0.54) and left: a little broad for the slim man (b1), but the look came from the shrug,
  and the people are to be remade on another skeleton - the fix sits in the retarget, where any body gets it.
  Pictures `limbs_before_*` / `limbs_afterA_*` (front, side; a man, a woman - hers plays a text-to-motion clip: unchanged).
- **The limb guard** (`src/anim/limb_guard.h/.cpp` - the rule, tested in `tests/anim/test_limb_guard.cpp` "[limbguard]";
  `vk_engine/people/limb_guard.cpp` - per build, per frame; `vk_engine/people/limb_world.h` - what is around).
  A body is a few simple shapes, each carried by one bone: capsules (limbs, neck, head) and slabs (pelvis, belly, chest - as wide
  as the flesh, as deep). WHICH shapes and which bones is data, `assets/character/limb_guard.txt` (bone names only). HOW BIG comes
  from each body's own mesh at load: `fit_body` takes the vertices whose strongest bone is the part's, the median distance from
  the core for a capsule, the 6 - 94 % spread across and deep for a slab, x 0.92 (inside the skin: limbs meet, not hover). The log
  says what it measured (`[limbguard] build k: chest w x d, ...`). Each frame, for the people near and on screen
  (`limb_guard_weight`: 1 to 25 m, fading out to 30 m, off screen 0), just before the palette is written (`body_push_pose`, on
  the build's own joints): legs first, then arms, twice over -
  - samples along the upper bone, the middle joint, the lower bone, the end joint and the hand / foot are tested against the
    other parts (minus the limb's own and `ignore` lines) and the World's shapes; per thing the deepest push, scaled by its lever;
  - the middle joint (elbow, knee) is swung round the root-to-end line (the hand or foot stays where it is), or the nearly
    straight limb turned at its root; the end is moved by a two-bone fit in the limb's own bend plane; the hand / foot keeps
    its turn; standing feet never move (only seated or lying ones: `World::free_feet`);
  - shapes that carry the body (a sunbed's mattress, a towel) first lift the whole body out of them.
  - an arm AT REST (`World::settle`, 2026-12-10: somebody lying - `engine/lying_pose.h`) has its hand let down (`World::down`) onto what is under it: its own belly or thigh, the bed. See "Lying: the hands rest".
  It is a smooth function of the pose (depths, not yes / no) - no state, no pops; a test sweeps a forearm through the chest and
  checks the hand never jumps. Hands on a rifle, a tablet or on what they carry are left (`World::skip_arms`), as is the
  player's own body in first person (the view's arms).
- **What is around** (`npc_world.cpp` before the poses are made, `limb_world.h`): boxes where the place says things are, in
  the pose's space (the look's height and width taken out): a bar stool's seat and post (feet tucked back on its ring are
  fine) and the counter (its top from the stool's aim, a front panel 0.22 m in under the overhang - the knees go under it); a table (the places do not say where its edge is: a
  diner's 0.75 m top, its edge 0.32 m before the seat, is taken); a desk under the keyboard; a sunbed's flat part and its 32
  degree back, a towel (they carry the body); a chair's seat; a car's cushion, its door (the side away from the other front seat,
  up to the window's sill - an arm out of the window is above it) and the wheel's rim (for the knees). The player's own body in a
  car (third person, beside a driver) gets the same car shapes (`player_body.cpp`); other players their body alone.
- **Cost** (`VIBE_LOG_LIMBS=1`: every 600 frames people a frame, ms, share corrected, the deepest and what it was in): 9 - 13 us a
  person, at the beach bar's dance floor 16 people 0.14 ms a frame (20 people about 0.18 ms), main thread, this PC.
- **A new body or skeleton** (the people are to be remade): write its `limb_guard.txt` with its bone names (parts with the bones
  whose flesh they are, the four limbs' parts and joints, what each limb grows out of as `ignore`), give `init_limb_guard` its mesh
  files (`people/limb_guard.cpp`: the barest outfit and a head) - nothing else; `[limbguard] build k:` in the log shows the sizes.
  The World shapes are the places', not the body's.
- **Hooks**: `VIBE_NO_LIMB_GUARD=1` (off, to compare), `VIBE_LOG_LIMBS=1`.
- **Not done / open**: no pass at cook time (the runtime pass covers every clip, blend and build near the camera; far people are
  not corrected); the table's edge is assumed, not read from the place; a capsule body is rounder than a real one (a hand on a
  flat belly rests a little in front of it); deep crossings (a forearm half through the chest) need more than the two passes
  and may end crossed the other way; two people touching each other (a hug, a dance partner) are not tested against each other;
  the collarbone does not rise when the arm goes over the head in the CMU clips (it never did: CMU does not turn it).

## Skeleton round (2026-12-08, agent "skel2"): seats, the women's arms, a shoulder, the ragdoll on its own joints, free arms

After the skeleton audit (`vibe_skelaudit`, `tools/anim/skel_audit_main.cpp`: every body's bones against its own mesh - the bones
are right; five things in OUR files were not). Rules that stay:

- **Seated bodies: the DRAWN hips on the seat** (`engine/build_fit.h seat_shift`, `foot_target`, `player_body.cpp pose_finish /
  body_push_pose`; tests "[buildfit]"). Two causes put a seated body in its seat. (1) `body_push_pose` carried a build's own hip
  height (a MetaHuman's hips are 0 - 8.5 cm under the soldier's: shorter legs at the same eye height) into every pose - right
  standing, wrong on a seat, which holds the buttocks. (2) THE ANSWER TO "before or after the scale": the hips are put on the
  seat in the pose's model space, and the person's look scale (`people_look` height: 0.88 - 1.035) is applied AFTERWARDS, in
  the draw matrix, about the model's origin - the floor under a seated clip (`action_warp_full`: stools, chairs: 0.55 m under
  the hips) and a point one rest hip height (1.0 m) under the hips for the seat pose (`sit()`: car seats, desks, sunbeds,
  plain chairs). So a person drawn at 0.885 sat another 6 cm (clip seats) or 11.5 cm (seat pose) lower, the MakeHuman women
  (0.93) 4 - 7 cm. THE RULE: when a pose is on a seat - `in.seated`, a seated loop, or by the warp's own weight while sitting
  down / getting up / through a car's door - the whole build is moved so that its drawn hips are where the pose's hips are
  (`clip_hips / drawn - build_hips`), the feet's targets are the world's (the clip's height over the soldier's rest ankle /
  drawn, the leg may move 25 cm instead of 8) and held hands' targets likewise. The drawn scale reaches the pose through
  `anim::limb::World::drawn` (`npc_world.cpp` sets it for anybody seated). Every build and the soldier's own body (a scaled
  person on build 0) get it. Measured offline (audit "Seated", all as drawn, before the limb guard, lowest pelvis / thigh skin
  against the soldier's in sit_idle): dominic -14.9 -> -5.5 cm, lani -10.8 -> -2.1, grace -10.9 -> -4.3, kelvin -10.8 -> -5.5,
  victor -9.3 -> -4.5, jorge -9.2 -> -1.6, omari -7.4 -> -1.1; the soles stay where they were (within 0.2 cm). What is left is
  flesh (thicker thighs than the soldier's): the limb guard's. `VIBE_NO_SEAT_RULE=1`: as before. Not done: a STANDING scaled
  person's held hands (a counter's top at 1.0 m is 5 cm low for somebody drawn at 0.95: the bartender's own rule handles hers).
- **The MakeHuman women's arms on the soldier's lines** (`tools/character/make_people.py make_build`). A build's joints are
  MPFB's rig fitted to that body; the women's forearms hang 6.4 - 7.5 degrees off the soldier's (upper arms 1.7), so the clips'
  elbow hinge was 7 degrees off their bones' bend plane and 2.7 / 2.1 off square. The export now turns a build's upper arm and
  forearm onto the soldier's directions at their own lengths (smallest arcs, the hand carried along; the clavicle stays) and
  the skin with them by its weights BEFORE the garments are fitted - when a build is more than 3 degrees off (the men: 0.3 -
  0.9, untouched: their files come out byte-identical). After: hinge 1.5 / 0.0 off square, 2 degrees off the bones' plane, rest
  bend 46 - the soldier's own numbers. The skin's own crease against the clip's hinge stays 13 - 21 degrees - the soldier's is
  20 - 22: that is the MakeHuman arm mesh, not the bones. **Their eye joints**: the soldier's stood 0.6 cm behind the cornea
  of the women's heads; a female build's are 0.6 cm further back - the eyeball's centre (1.2 cm behind the cornea). Re-exported:
  the 72 `people_body_*_b3 / _b4 / _b5*` files (`... make_people.py -- <mh_assets> <out> bodies`, 4 minutes).
- **A MetaHuman's shoulder pivot on the arm's own line** (`make_mh_people.py` "THE SHOULDER'S PIVOT"). Why three differed:
  Mateo's is the BODY (broad shoulders, slim arms: the creator's upper arm joint stands 2.4 cm above and outside the bare
  arm's centre line; everybody else 0.2 - 1.1 cm). Kelvin's and Asha's are their CLOTHES: the audit sees a sleeve as arm (it
  hangs under the arm), and their bare upper arms are not in the export at all. The cook now measures on the bare body only
  and moves the joint onto the line when it is more than 1.5 cm off (at most 4): Mateo, both sides (audit: 3.0 - 3.4 -> 0.9 cm,
  no flags; his upper arm's rest turn 6.0 -> 1.8 degrees). A body whose arm is under a garment is left as made and the cook
  log says so. `--no-shoulder-fix`: as made.
- **A ragdoll on the body's own joints** (`people/ragdoll.cpp corpse_spawn` "ON ITS OWN JOINTS", `ragdoll_joints.h box_shift`,
  test "[ragdoll]"). The parts were made between the SOLDIER's joints and the fallen pose carried onto the build afterwards:
  the drawn flesh was not where the parts held it up. Now the pose is carried onto the build's joints once, at the moment of
  death; the capsules run between its own joints, the joint ranges use its own rest directions, what the physics gives back
  is written without carrying (`body_push_pose(keep, build, on_build)`), and each box (pelvis, trunk, skull, hands, feet) is
  moved by where the limb guard measured this body's flesh against its own joint, minus the soldier's (the MetaHuman trunk:
  its spine runs through the middle, the soldier's along the back). `VIBE_RAG_SOLDIER_JOINTS=1`: as before.
- **A free arm round the body's own trunk** (`build_fit.h Trunk / clear_target`, in `fit_pose`; the trunks from the limb
  guard's pelvis / belly / chest slabs: `LimbGuardState::trunk`). An arm that is held to nothing is swung out - the elbow about
  the shoulder, then the wrist about the elbow - until each is as far outside this body's trunk, in the trunk's own measure, as
  the clip's is outside the soldier's, and never less than an arm's thickness outside its side; out only, near the trunk
  only, at most 8 cm a joint. Limb-in-body depth before the guard (`vibe_animbench builds_fit`, mean cm over 277 clips /
  clips over 1 cm): MetaHuman woman 6.15 / 236 -> 4.03 / 229, MetaHuman man 4.29 / 227 -> 3.44 / 222, curvy 3.07 / 183 -> 2.60 /
  172, heavy 2.82 / 173 -> 2.35 / 141, woman 2.67 -> 2.36, slender 2.61 -> 2.33, average man 2.21 -> 2.03, slim 1.94 -> 1.81.
  What is left is mostly not the trunk (an arm in a thigh, hands in each other) and the forearm's middle between the two
  joints: the limb guard's. `VIBE_NO_ARM_CLEAR=1`: without.

## The clip audit and the cook's clean-ups (2026-12-08, agent "animpol")
The owner: "make the animations perfect"; "when people take a seat they turn a full circle sometimes. same when they stand up".
Details, numbers and what is left: docs/animation/actions.md "The clip audit".
- **Measure a clip set**: `vibe_animbench <asset> audit [out.md] [filter]` - every clip ranked by `src/anim/clip_audit.h`
  (feet, joint ranges, pops, seams, shake, shrug, turn, limbs in the body of every build). Run it after a cook that adds takes;
  a new take is chosen by its row, not by eye alone. Tests `[audit]`.
- **The cook cleans action takes** (`tools/anim/cook_main.cpp action_source`, `offline/raw_clip.h`): `remove_spikes`,
  `clean_foot_skate` (not for an action that travels), and for a clip the game loops (`audit::played_once` is the list of the
  played-once names - keep it in step with what `npc_world.cpp` plays once) `close_loop_seam` + `lift_to_floor`.
- **BVH calibration frames** are dropped by the reader (`offline/bvh.cpp parse_bvh`: leading frames that are empty or in whole
  degrees with a 15 degree jump to the next) - every CMU take had one; the animator no longer skips CMU frames itself.
- **sit_down / stand_up** are takes of the second generator made with the heading held (no turn) - `C:/Users/gillis/dev/kimodo/vibe_seat.py`.
- Hook `VIBE_TEST_RESIT=<s>` (`npc/npc_people.cpp`): people on seats get up after <s> seconds and sit straight down again
  (captures of both); the `[npc] the eye goes to` log line names the person's id for `VIBE_NPC_CAM=id<n>`.

## Human joint ranges, pops, the head's look (2026-12-08, agent "anim2")
The owner: "do we have nice animations and not weird neck movements, impossible flexes etc?". Details and numbers:
docs/animation/actions.md "Human joint ranges".
- **One table** (`src/anim/joint_limits.h` `limits::Table`): knee / elbow hinge (backward 5 / 6 deg, sideways 12 / 25, elbow
  bend 150), wrist bend 78 / twist 68 (the forearm takes up to 60 of a twist first), neck + head against the chest (turn 78,
  up 55, down 60, tilt 36), chest against the hips (twist 42, side 32, bow 75, back 30). Measured exactly as the clip audit
  measures (every limit inside `audit::Limits`), so a clamped pose audits clean. Change a range there, nowhere else.
- **Soft and continuous** (`clamp_pose`): nothing changes up to `limit - width`, eased to the limit beyond; the excess goes
  where a body puts it - a head's turn to the spine (half of a nod / tilt), a sideways knee / elbow to the thigh's / upper
  arm's roll (nothing moves), a knee bent backward is turned over to bent forward with the ankle kept where it was, the foot /
  hand keeps its turn in the world. Yaw / roll fade out toward a pitch of 90 (their split jumps there). Rule: a change to
  `clamp_pose` must keep it a continuous function of the pose (`[limits]` sweep test) - a jump there is a pop in every clip.
- **Cook** (`offline/cook.cpp limit_and_log`, every clip of every source, last before the contacts; loops in `cook_main.cpp`):
  `spread_pops` (an isolated one-frame jump eased over +-3 frames - never the hips / thighs / shins: the feet would slide;
  never a step that has a big step beside it: a hit stays crisp; plus a 5-tap low-pass on the toes) then `limit_joints`.
  `vibe_animcook ... --no-limits` cooks without both (gives the 2026-12-08 asset before this byte for byte).
- **Run time** (`player_body.cpp body_push_pose`, after build_fit and the limb guard - the last step on every drawn pose, NPCs,
  players, ragdolls): `limits::runtime_table()` - every limit 2 deg past the cook's with a 2 deg soft zone, so a cooked pose is
  never touched again; trunk twist 64 (the aim's hips warp is 60 by design). 0.84 us per person mean (`vibe_animbench <asset>
  limits`: every 2nd frame of every clip on all 9 bodies), 2.5 % of poses changed. Hook `VIBE_NO_JOINT_LIMITS=1` switches it off.
- **A held hand is the last word** (2026-12-09, agent "grip"; the owner: "the hand is not holding the gun properly anymore.
  Both guns"). Cause: since the run-time limits (above, 2026-12-08) were made the LAST step, a hand the animator had fitted to
  a grip (the weapon's two grips, a wheel's rim, a carried thing, a counter: `CharacterAnimator::hand_pin`) was moved and
  turned again after the fit - a wrist eased into its range, an elbow turned into its plane, a chest brought back. Measured on
  the animator's pose of the soldier with the rifle: the trigger hand 3 cm off its grip standing level in the player's own
  view and turned 37 - 40 degrees with a look far down, the support hand turned 13 - 22 degrees walking with a look up; seen
  from outside up to 3 degrees and 1 cm. The weapon is drawn from the view / the aim (`weapon_offset`), never from a hand
  bone, so the gun stayed on the aim and the hands came off it. **Rule** (`engine/build_fit.h hold`, used in
  `body_push_pose` round the limits; test "[buildfit]" "a held hand goes back to its grip"): what is held does not move for
  the hand - a held hand's wrist and turn as they were before the limits are put back after them (the arm bent to the
  wrist as `reach`, the fingers carried rigidly, the forearm keeps the roll the limits gave it), by the hold's weight. Any
  later step added after the fit must do the same. Hooks: `VIBE_NO_HAND_HOLD=1` (as 2026-12-08), `VIBE_TEST_GRIP=<frame>`
  (the rule only from that frame on: before / after pictures in one run with `VIBE_SHOT_SEQ`).
- **The held weapon on the MetaHuman player: the support thumb, and the bore on the crosshair's point** (2026-12-10, agent
  "grip2"; the owner, since the player became the "hero" identity: "The hand is not holding the gun properly anymore. Both
  guns. The machine gun is also not pointed to where we shoot to"). Measured (`VIBE_LOG_GRIP`, below) on the hero in his own
  view and in third person, both guns: the fingers ARE curled as the grip poses say, the same as drawn on the MetaHuman's
  joints as the animator made them on the soldier's (support hand knuckle / middle / tip 30 / 69 / 40 degrees, trigger hand
  middle finger 58 / 76 / 46), the drawn weapon within 3 cm and 0.02 degrees of the one the hands were fitted to, the wrists
  on their targets in first person. What read as an open hand: the support hand's THUMB stood straight up beside the
  fore-end (the grip pose turns it about the hand's own axes from the skeleton's rest thumb, which stands well out of the
  palm) and the fingers were fanned - the soldier's glove hid both, the hero's bare hand shows them. Rules: (1) the support
  thumb's first bone is turned to lie along the fore-end toward the muzzle (`WeaponDef::l_thumb`, weapon frame; the
  smallest turn, at most 70 degrees; `CharacterAnimator::arms`), whatever the skeleton's rest thumb - every body (soldier,
  hero, woman) goes through it; (2) `pose_l`'s fan is less than half (0.05 / 0 / 0.03 / 0.07). THE BORE: in the player's own
  view the weapon was drawn parallel to the view, 23 - 25 cm right of and below the eye - on the screen its line ran to the
  crosshair (the vanishing point) but in the world it passed the point the shot goes to by that much at every distance, the
  tracer leaving the muzzle at an angle (0.5 degrees at 30 m, 3 at 5 m). Now the "on the aim point" turn that third person
  had is made in first person too: the bore through what the view ray meets first (`view_aim_point`: the physics, then the
  ground), kept 4 m out at least (a wall at the nose turns the gun by 3.5 degrees at most), not while aiming down the sight.
  Third person at the low ready the gun hangs by design (`aim_point_always` false: on the point only when fired from the
  hip). Hooks: `VIBE_NO_FP_CONVERGE=1` (parallel, as before), `VIBE_LOG_GRIP=1` (every 250 frames: drawn vs fitted weapon,
  bore vs the crosshair's point, each held hand's wrist and finger bends as made and as drawn),
  `VIBE_TEST_STAGES=<start>,<frames>:<weapon><f|t>[<orbit>]/..` (several views of the held weapon in ONE run - weapon,
  first / third person, the third-person picture camera as `VIBE_TEST_TPS_ORBIT`; with `VIBE_SHOT_SEQ` a picture per stage).
- **The support hand GRIPS the fore-end** (2026-12-10, agent "grip3"; the owner, after "grip2": "the hand is not holding the
  gun properly", then "fix the grip hand position as well"). Seen in the hero's own view: a big flat palm beside and under the
  gun, facing the eye, the fingers hardly round it. Causes: (1) the hand's frame on the weapon (`WeaponDef::l_fingers` /
  `l_palm`) pointed the hand straight ACROSS under the gun, palm up, its centre on the underside's middle - on a fore-end
  4.5 cm wide (rifle 3.5) the heel and half the palm stood 4 - 8 cm out to the left, facing the camera; (2) the fingers bent
  by a fixed pose whatever the gun's thickness; (3) the hero's arm (build_fit `reach`, its own lengths) stopped 7 - 12 cm short
  of the grip at the third-person low ready. Rules: `grip_l` is now the middle of the fore-end's UNDERSIDE and `fore_r` its half
  width, both measured per model (`props.cpp load_gun`: the slice at grip_l.z, `gun_fore_[].w`); the palm's centre is put ON
  the fore-end's surface where `l_palm` (from the palm to the axis: up and in, (0.62, 0.78, 0.06)) meets it, the hand pointing
  forward along the gun and across under it (`l_fingers` (0.55, -0.40, -0.73)) - the palm against the lower near side, turned
  from the eye (its normal's dot with the way to the eye 0.07 in first person at the ready, was about 0.55), the thumb along
  the near side (`l_thumb`, as grip2). The support FINGERS CLOSE ON THE FORE-END (`CharacterAnimator::arms`): per finger, knuckle
  to tip, each joint is bent until the bone after it lies `finger_r` (1.1 cm) off the surface - the first bend that reaches it
  from outside, else the nearest, within the joint's range; the middle and last joints start from a third of `pose_l`'s bend
  (a finger laid straight along the gun read as pointing) unless that already takes the end into the gun. Not while the hand
  is away for a reload or the gun is lowered. The support hand sits further forward (`grip_l.z` -0.47, was -0.43). What the
  soldier's arm (girdle included) still cannot reach slides the hand BACK along the fore-end, up to 6 cm - never off it into the
  air (the third-person low ready stopped 5 cm short of the moved grip in the second game run). THE REACH:
  `build_fit::clav_reach` - a held hand beyond a build's arm turns that side's collarbone (`Limbs::clav`, every joint below it
  carried) toward the grip, up to `clav_most` 0.5 rad, before the arm is bent to it; also before `hold` after the joint limits.
  Every body goes through the same code (the animator on the canonical skeleton, then build_fit on the build's joints).
  Tests: "[grip]" (vibe_anim_tests, the real skeleton: palm on the fore-end, every support finger's joints and tip on it, index
  and middle tips round on the far side, palm turned from the eye - first / third person, ready / aimed), "[buildfit]" "a held
  hand beyond a shorter arm is reached with the collarbone's help". Hooks: `VIBE_LOG_GRIP=1` now also logs the support hand as
  DRAWN on the body's own joints (palm centre off the fore-end, palm to the eye, each finger's joints and tip off the surface,
  the tip's side); `VIBE_TEST_STAGES=..:<stage>@<body>` switches the player's body per stage (settings player_mh).
- **The grip and the sleeve in the player's own view** (2026-12-10, agent "grip4"; the owner, after "grip3": "Fix the grip and
  sleeve"). Seen in the hero's own view: the support forearm came up from just under the camera, its olive sleeve filling the
  lower left of the picture, the hand only a bit of skin at its end; the support index finger lay straight along the gun
  ("pointing"); on the hero the support fingertips ended up to 2 cm inside the gun. Causes and rules:
  (1) THE ARM'S LINE. The first-person body stood 11 cm behind the eye (player_body.cpp `back`) and the fore-end is 40 - 45 cm
  out and right of the eye: the support arm was nearly straight from a shoulder level with the camera to the hand, so the
  forearm ran almost along the line of sight - seen end-on, its cuff in front of the hand. Now, in first person, looking level,
  the body stands 4 cm behind the eye (`VIBE_BODY_BACK_FP`, back to 11 as the look goes down, where the chest would come into
  the picture; third person and other players unchanged) and the weapon 2 cm higher (`ready_shift_fp.y` 0.05 -> 0.07): the
  arm bends, the elbow drops below the picture (screen y -1.9) and the forearm rises into it from the lower edge, 64 degrees
  off the line of sight (was about 50), the hand at (0.21, -0.49) of the half screen (was (0.30, -0.78)). The body's own eye
  is not the camera's (its head is not drawn in its own view; the canonical skeleton's eyes are 4 cm under and 6 cm in front
  of the camera at the ready) - not used. FOV (90 across) and the near plane (5 cm) unchanged. Test "[fpview]"
  (vibe_anim_tests: the real skeleton where the game puts it - the hand on the screen, the elbow below it, the forearm rising,
  at least 60 degrees off the line of sight).
  (2) THE SLEEVE. In first person only, each forearm's palette rows (a MetaHuman's twist joints on it too) are made thinner
  about the forearm's line (`build_fit::thin_row`) so that the body's forearm near the wrist is no thicker than 2.8 cm
  (`VIBE_FP_CUFF`): measured per body on its mesh at start (`build_fit::cuff_radius`, `limb_guard.cpp`: the 90th percentile
  of the forearm's vertices in the last 40 % before the wrist) - hero 4.1 cm (his sweater: thinned to 0.68), the woman 3.5
  (bare: 0.80), the soldier 5.8 (sleeve and glove: 0.6 at most). The hands keep their size; nobody else sees it.
  (3) THE FINGERS (`anim/finger_wrap.h`, one rule for the animator and the drawn body): each support finger curls as ONE
  movement - its three bends in the shares `WeaponDef::wrap_share` (1.1, 1.0, 0.5) scaled together - until its tip lies on
  the fore-end (`fore_r + finger_r` off the axis) or its middle / last joint rests on it (pressed to `fore_r + 0.3 finger_r`).
  Was each joint by itself, its bone laid on the surface: the index (nearest the muzzle, lowest on the fore-end) came out
  5 / 0 / 4 degrees, straight along the gun, the others bent at the knuckle only (77 - 85 degrees, then straight). The hand
  points more across the gun (`l_fingers` (0.70, -0.50, -0.50), was (0.55, -0.40, -0.73)): every fingertip ends round the
  far side (index 25 / 22 / 11 degrees on the canonical skeleton). (4) A BUILD'S OWN FINGERS: after the fit, the joint limits
  and the hold (`body_push_pose`), `build_fit::wrap_fingers` closes each support finger again by the same rule on the body's
  own joints (its own bone lengths, the tip scaled as its middle bone): a finger IN the gun is opened until it is not (or
  as little in as opening can make it), one standing off is closed, one touching is left. `VIBE_NO_FINGER_WRAP=1`: without.
  The animator tells the engine the fore-end it closed on (`CharacterAnimator::support_wrap`). Third person, the soldier:
  the slide-back rule of grip3 holds (the drawn palm centre 0.2 cm off the fore-end, the hand 1.2 - 1.6 cm short of its slid
  target along the fore-end). `VIBE_LOG_GRIP=1` adds the trigger index tip in the weapon frame and, in first person, the
  head, shoulder, elbow and wrist from the camera and on the screen. Tests: "[grip]" (every support finger's middle and last
  joint bent at least 8 degrees), "[fpview]", "[buildfit]" (a finger closed onto a cylinder and opened out of it; the cuff
  measured and thinned).
- **The support wrist straight** (2026-12-10, agent "grip5"; the owner on grip4's picture: "The hand in the last image is
  good, but the wrist is bent way too much. Lower arm is too high"). Measured on the real skeleton in the player's own view
  at the ready: the support wrist bent 63 degrees (forearm against the hand's wrist -> middle knuckle line, the skeleton's
  own 5 degrees at rest taken off), seen from outside 31. Cause: the elbow came from a FIXED pole ("down and out",
  `(-0.9, -1, 0.5)`), so the forearm rose steeply (42 degrees) into a hand that points across the fore-end and 30 degrees
  DOWN (`l_fingers` y -0.50) - no elbow could fix that alone: the arm is nearly straight there (the wrist 48 of 53 cm from
  the shoulder), the forearm's line can swing only about 27 degrees round the shoulder-wrist line, and the in-line side
  is with the elbow up at the side (a winged arm). Rules: (1) the support hand lies a little more UNDER the fore-end
  (`l_fingers` / `l_palm` turned 0.4 rad about the bore: (0.84, -0.19, -0.50) / (0.27, 0.96, 0.06); the palm centre still on
  the surface, the fingers closed round the far side by the same rule); (2) the support ELBOW goes round the shoulder-wrist
  line to where the forearm is most nearly in line with the hand, but no higher than the shoulder joint
  (`anim/arm_swivel.h inline_pole`, `WeaponDef::l_inline` 1, `l_elbow_top` 0 m; continuous - halving, no samples; a hand
  already on the line keeps the usual pole). A build's arm keeps the animator's elbow side (`build_fit::reach`), so every
  body follows. Result on the canonical skeleton: own view at the ready 22 degrees (was 63), the forearm rising 12 degrees
  instead of 35, the elbow level with the shoulder (was 6 cm under) and still under the picture; outside at the ready 9
  (was 31), the elbow 9 cm under the shoulder (was 14). Aiming down the sight in the own view stays about 39: the fore-end
  is up at the eye there and the elbow is kept under the shoulder. In the game (`VIBE_LOG_GRIP`, own view, at the ready): the
  support wrist 28 - 33 degrees on all three bodies, both guns (the game's camera and pitch are not the test's exactly); the
  forearm comes in from the lower left at a slant instead of straight up. Hooks: `VIBE_LOG_GRIP=1` adds "wrist bend (deg, animator
  / drawn)" for both hands. Tests: "[wrist]" (vibe_anim_tests: the support wrist under 25 degrees in the own view and
  outside, the elbow not over the shoulder, the hand on its target; `inline_pole` by itself), "[fpview]" (the forearm still
  rises into the picture, now flatter).
- **The look** (`life_layers.cpp look_layer`): the head's spring has a top speed (3.5 rad/s, 7 busy) and a top acceleration
  (30 rad/s^2) - `spring_to_limited` (types.h); past 0.55 rad the chest (Spine1 + Spine2) takes 35 % of the rest of a turn.
  `AnimTuning::look_speed_max / look_speed_busy / look_accel_max / look_chest_from / look_chest_share`.
- **The audit's shake** is now the 4th difference (frame-to-frame noise); the old high-pass counted the shot clips' falls hitting
  the ground as 12 - 18 mm of shake.

## Animation round 5 (2026-12-09, agent "anim5"): shot bodies thrown by their reaction clip, small people, arms in the air, the player's height

- **Shot people thrown through the air by their own reaction clip** (`npc_world.cpp kShotFront` / `kShotRun`,
  `npc_dying_pose`; `npc/hit_physics.h handover_velocity`; the owner: "people still fly through the air when hit by a gun.
  It's like the ragdoll is pushed hard"). Measured with `VIBE_LOG_RAG_FLY=1` (new: every frame of a body's first 0.6 s - the
  pelvis over the ground, its distance from where the person stood, its velocity, the body's middle's, the fastest part,
  the limp pull; and each hand-over's velocities) on six people shot at once (`VIBE_TEST_NPC_KILL`): the PHYSICS threw
  nobody - the bullet's 3.6 kg m/s, the limp pull (round 4: 0.1 - 1.6 s, at most 1.4 x the chest's weight), the parts'
  shapes; no pelvis ever rose after the hand-over. But three of the six came over 1.7 - 1.9 m from where they stood with
  EVERY part at the old 7 m/s cap of the hand-over velocity (5.4 m/s along the ground, 4.2 down). THE CAUSE is in two of
  the reaction takes (`vibe_animbench <asset> arms =<clip>`, new: the hips every 0.1 s):
  - `shot_front` - the chest from the front, three shots in four - stands and staggers for 1.2 s, then flings the hips
    2.2 m back in half a second (6.5 m/s) and drops them 0.85 m in a tenth: the physics took over at 1.63 s, in that
    flight. Now at **1.15 s**, while the body still staggers (hips 0.82 m up, 0.1 m back, under 1.5 m/s): it falls where it
    stands.
  - `shot_run` (shot at a run) begins with the hips **2.72 m** over the ground and travels 5.1 m in 0.6 s - a body dropping
    out of the air. Not played any more (`ShotClip::play`): the physics at once, with the runner's own speed (as a seated
    body; `shot_start_velocity`), tumbles him. A new take would be better.
  The other reactions were looked at the same way and hand over at 1 m/s or less. As a safety net the hand-over's velocity
  is worked out every frame of the reaction: a step longer than 20 cm in one frame (`kPoseJump`) is a jump of the pose and
  hands on the frame before's; every part is held to a buckling body's 4.5 m/s (`kHandSpeed`), upward to 1 m/s (`kHandUp`)
  - was 7 m/s, any way. Test "[hit]" "the hand-over from a reaction ...". `limp_topple` (round 4) is not the cause and is
  unchanged.
  Seen (one garden, the same six people shot in both runs): before, the three with `shot_front` came over 1.7 - 1.9 m
  from where they stood and lay 1.9 - 2.1 m off; after, they come over 0.11 - 0.15 m from it at about 1 m/s and lie
  0.6 - 0.9 m off; the other three unchanged (0.5 - 0.7 m). Pictures `build/trshot/anim5_ragdoll_before_f1560.png` /
  `_f1600.png` and `anim5_ragdoll_after_f1560.png` / `_f1600.png` (0.5 and 1.7 s after the shots). NOT seen: somebody shot
  at a run (no clip now - by the code), on a slope, against a wall.
- **People drawn on the player's ruler; every one an adult** (`engine/mh_people.h drawn_scale`, `player_body.cpp
  people_look`; the owner: "some very small people walking near the beach. We should only have adults" and "I find some
  people relative to us big. Is our head position good?"). A MetaHuman was drawn at its eye height as made / 1.73 of the
  soldier (whose eye is 1.66 m): the player's own body (the hero, made with his eyes at 1.79 m) was drawn with its eyes at the
  camera's 1.60 m - so everybody else stood 7.5 % taller than the player against him (a man made as tall as the hero: eyes
  at 1.72 m), and the cook's shortest woman (etta, eyes made at 1.46 m) was a 1.50 m woman beside 1.87 m men. Now: the
  player is a 1.80 m man - `game::Player::kBodyScale` 0.964 -> **1.012**, his eyes at **1.68 m** (crouched 1.03) - and a
  MetaHuman is drawn at its eye height against the player's identity's (`places player`; `kPlayerEyeMade` when its rig is not
  there) times the player's scale: one made as tall as the player is exactly as tall. Kept to an adult's height:
  its eyes 1.45 - 1.83 m (`kAdultEyeLo` / `kAdultEyeHi`, a person 1.55 - 1.95 m). The cast now: men 1.68 - 1.82 m (eyes 1.57 - 1.71),
  women 1.55 - 1.70 m (etta lifted to the floor; she was 1.50). The MakeHuman people (the soldier's size,
  eyes 1.60 - 1.72) are unchanged. `VIBE_MH_OLD_SIZE=1`: the old sizes. Test "[mhpeople]" "drawn on the player's ruler ...",
  "[net][player]" the eye at 1.68. No protocol change (the eye is derived from the capsule on each machine - two machines of
  different versions see each other's eyes 8 cm apart). `VIBE_LOG_HEIGHTS=1` now also names everybody on their feet whose
  eye is outside 1.45 - 1.83 m (build, identity, dress, outfit, scale, hips, the head joint at rest).
  Left: one MakeHuman man (the average build 6, in the jacket, scale 0.993) measured with his eyes at 1.44 m standing in a
  group - 21 cm under his build's 1.65 m at rest; his hips 0.77 m over the feet line (about 0.93 standing): he is POSED low
  (bent knees, or feet held under the drawn ground), not made small. Not found which (his clip, the feet's ground); not
  touched. His build at rest is the soldier's height (vibe_skelaudit: every MakeHuman build 1.77 - 1.79 m at scale 1).
- **No arms up in the air** (the owner: "many NPCs are waving with their arms or pointing in the air. Don't let them do
  that"). `vibe_animbench <soldier.qanim> arms [filter]` (new): every clip, the highest a wrist comes over its own shoulder
  and the share of the frames it is more than 5 cm over it. What the people played that raised an arm, and what was done:
  - the dance floor's takes (`engine/bar_crowd.h kDances`): seven out - `dance_wave_sway`, `dance_disco_point`,
    `dance_drink_bounce`, `dance_sprinkler`, `dance_arm_wave`, `dance_clap_overhead`, `dance_jump_hands` (a wrist 28 - 51 cm
    over the shoulder for most of the loop); fourteen are left, the peak's are the kick step and the shuffle. The made-up
    dance without clips (`engine/beach_party.h dance_phrase`) no longer has its "an arm up" and "both hands up" moves
    (the DJ keeps his hand up to the crowd one bar in eight).
  - `look_far` (a hand over the eyes, 30 cm over the shoulder for 79 % of it): only the lifeguard, the spotters and the gate's
    guard (style 4) still look far; the watchers at a window or a rail (style 7), the startled (Alert) and the ring round a
    body stand plainly with the look layer turning the head.
  - an arm that POINTS (`anim/life_layers.cpp`, Gesture::Point): never up - something higher than the shoulder is pointed
    at along the level, the hand a little under it (`kPointDown`). Half the people at a "wall" spot (the offices, the
    airfield) pointed at the wall's aim every 6.5 s: they look at it now (style 7; `npc_people.cpp spot_manner`).
  - kept, because they mean something: the drill's exercises (`ex_jacks`, `ex_warmup`, `ex_lift` - the squad and the
    volleyball court's warm-up), the marshal's `st_signals`, the reactions to a shot, getting out of a high cab, the bar's
    keeper at work. The talk code's clips (`grp_talk_a` / `_b`, `grp_listen`, `grp_laugh`) never raise a wrist over the
    shoulder (-12 cm at most): nothing there to change.
- **`VIBE_FACE_CAM` on a MetaHuman** (`npc_world.cpp`, the face cam; reported after the sway round: it framed the chest and
  sometimes missed the person with `VIBE_MH=2`): it carried the SOLDIER's rest eye and head joints through a build's palette
  rows - the rows map the build's own rest joints. Now it takes the build's joints, as `talk.cpp talk_head_of` (the talk
  scene's head) and the people's capsules always did; the NPC look-at aims at a fixed height over the agent and reads no rows.
  Seen: the beach bartender (`VIBE_NPC_CAM=bartender VIBE_FACE_CAM=0.6 VIBE_MH=2`) framed on her face, 1.36 - 1.48 m over her
  feet as she bends over her work; `[face]` says it every 5 s, and warns when the person has no posed body.
  Picture `build/trshot/anim5_face_cam_after.png`. Not proven that the sway round is what changed it (no run before it).
- **Test hooks**: `VIBE_SHOT_FRAMES=<f>,<f>,...` (a picture at each of those frames besides the last, `<shot>_f<f>.png`: a fall
  frame by frame in one run); `VIBE_NPC_CAM_STAY=1` (with `VIBE_NPC_CAM`: once that person is gone - shot - the eye stays
  where it was).

## Animation round 4 (2026-12-09, agent "anim4"): into and out of a high cab, a shot body that ended squatting

- **Getting into a high vehicle, the legs 0.7 m in the road; getting out, the head over the roof and then the hips under
  the road** (`car_in_high`, `car_out_high`: the SUV, the pickup, the van, the bus, the lorries; both bodies). The car code
  was right (seat height, the feet's place); both faults were in the CLIPS, and two different ones:
  1. *The ground of a take that climbs.* The retarget puts a take on the ground by the lower ankle's MIDDLE height over
     the take (`RetargetParams::ground_percentile` 0.5: right for takes that stand or walk). `car_in_high` stands on the
     road for two fifths of its time and up on the cab's step for the rest - the step became the ground, and the part on
     the road was cooked 83 cm under it. In the game the body came out of the walk (hips 0.77 m) and was blended down
     into that within the first 0.15 of the clip.
  2. *A generated root height that is nonsense.* `car_out_high` begins 1.4 m over where it ends and rises a metre more in
     its first fifth (hips at 2.2 - 3.2 - 0.9 m in the source file). The animator's warp takes the START's height to the
     seat and lets go on a smooth curve: the hump stayed (hips at 1.81 m, the head over the roof), and what followed lay
     as far under the road as the warp had lowered it.
  The fix is in the cook (`anim/offline/raw_clip.h fix_climb`, `TakeSource::climb`, set for these two names in
  `tools/anim/cook_main.cpp action_source`): the ground is where the take stands at its ground end (the lowest ankle of
  its first frames going up, of its last coming down). Coming down, the hips' height is also made again: from at most
  0.55 m over where they end, on the curve the animator's warp has (`smooth01` of the clip's share) - so warped to any
  seat the hips go from the seat to standing on one smooth path, whatever height the take began at; a foot that stood on
  the ground in the take stays there, one in the air goes with the hips, none goes under the ground (the legs solved to
  that with the cook's two-bone fit). Going up only the ground is put right: the take's own rise onto the step is real.
  Nothing in the animator, the warp or `car_entry.cpp` changed. Cooked with the whole line of docs/animation/actions.md
  (277 clips; only these two takes go through the new step: +82.8 cm and +92.0 cm onto their ground). Test "[audit]" "a
  climb's ground ...". Seen on the SUV with the MetaHuman player: in - the feet on the road, a foot up on the sill, the
  hips up a little over standing and down on the seat; out - from the seat down to standing, the head under the door's
  frame, the feet on the road. Pictures `build/trshot/anim4_enter_high_strip.png`, `anim4_exit_high_strip.png`. Left:
  `car_out_high` is still the generator's idea of climbing down - both hands over the head as on a ladder, the knees
  drawn up while the body comes down; a new take ("steps down out of a high cab, a hand on the door frame") would look
  better than any repair of this one. Not looked at: the soldier body after the fix (the same clip data), the lorries'
  cab (variant 4: the same clips, a higher seat).
- **A shot body that ended squatting or kneeling, the hips 0.3 - 0.55 m up** (`engine/ragdoll_joints.h limp_topple`,
  `limp_pull`; `people/ragdoll.cpp corpses_update`; the owner: "ragdoll very unrealistic, make ragdolls nicer"). THE
  CAUSE: the eleven parts have no ankles (a foot is a box on its shin) and their joints stop at their limits. A body that
  buckles straight down comes to rest ON those limits - the knees folded to their 150 degrees, the trunk leaning forward
  against the hips' flexion limit, two flat feet (a squat: hips 30 cm up, the trunk 50 degrees over the level) or two
  shins (a kneel: hips 56 cm up, the trunk bent forward to 30 degrees) under it - a frame as stiff as a stool with
  nothing sideways to bring it down. It was not the shapes' thickness, the friction, a motor (there is none) or the
  sleep threshold: the frame is at rest and stays there awake. And it is chance which body does it: of six bodies in the
  same pose, shot from six sides (`VIBE_TEST_RAGDOLL_N`, below), 0 to 5 squatted from one run to the next.
  A dead body has no muscle that holds it: while a body is held up - its trunk's axis more than 25 degrees over the level,
  or its pelvis more than 0.40 m over the ground (lying on its side a pelvis is 0.18 - 0.26 m up) - and is not flying
  (pelvis under 3 m/s, from 0.35 s after the hand-over), the trunk is pulled SIDEWAYS, the way it already leans: with the
  chest's and head's weight at first, three times that after a second of standing, for 1.6 s a body at most (one that
  lies over a bench or a bonnet is not dragged along it for good). The frame tips over its feet and the body lies on its
  side with its knees bent. Not for a body held in a car's seat. `VIBE_NO_LIMP_TOPPLE=1`: as before. The log says it
  with "fell within": "it was held up on its own folded legs for 0.22 s: pulled over sideways".
  Tried and dropped: a couple (the chest one way, the pelvis the other, a third of the weight: no push on the body as a
  whole) - the hips' cone has no room sideways at the end of its flexion, the frame stayed, 3 of 6 still squatted; the
  chest's weight alone, constant - one body stood 2.5 s under it; the trunk's angle alone as the sign - a kneel's trunk
  is nearly level.
  Seen (Shoreside, the paved garden behind the car park, the body buckling as a killed player's does): the MetaHuman
  player 8 of 8 lying on the side after 0.20 - 0.25 s of pull, the pelvis 21 cm up; the soldier 2 of 2 after 0.30 - 0.37 s,
  24 - 27 cm up (his kit is thicker). Before, on the same spot: 2 of 6 MetaHumans squatting (hips 30 cm), a soldier
  kneeling (56 cm). What the pull costs: the pelvis ends 0.8 - 0.9 m from where the body stood (0.3 m when it squatted,
  0.8 m when it fell over by itself, before), top speed 3.8 - 4.3 m/s (2.9). Pictures `build/trshot/
  anim4_ragdoll_before_soldier.png`, `anim4_ragdoll_strip_hero.png` / `_soldier.png` (every 8th frame, then at rest),
  `anim4_ragdoll_rest_hero.png` / `_soldier.png`. NOT seen: somebody of the NPC world shot on his feet (a reaction clip
  first, then this - the two crowds tried sat in a diner and in a bus), a body on a slope, on stairs, against a wall.
  Six soldiers 1.7 m apart fell onto each other (bodies meet bodies) and were pulled for the whole 1.6 s: the test's
  row is 2.6 m apart now.
- **`VIBE_TEST_RAGDOLL_N=<n>`** (`player_body.cpp`, with `VIBE_TEST_RAGDOLL`): up to six bodies in a row, 2.6 m apart, each
  shot from another side - one body in one run said nothing about a fault that comes and goes.
- **The 560 - 620 ms frame three seconds after a death** (`ragdoll.cpp`, "THE DRAWN BODY"): the measurement that skins
  the whole body on the CPU and asks the ground under every vertex ran in every test run (`--frames`), not in a game
  somebody plays - on a MetaHuman body it is 130 000 vertices. It was the test's own hitch, not the game's; now only
  with `VIBE_LOG_LIE=1` (with six bodies and that switch: one frame of 4.3 s). Without it the corpse step is 0.9 -
  1.5 ms a frame with six bodies falling; the frame a body is handed over costs about 12 ms (its height field of the
  ground, 64 x 64 heights) - as before, not touched.
- **Open** (not started this round): the bar group's talker whose elbow jumps every 2 s; the keeper's wrists 3 cm in her
  counter in `wk_mix` / `wk_slice`; `guard_pose` picking one way out per limb. Seen and left: with `VIBE_BODY_FRONT` on
  the pavilion's concrete the dying player's legs go 26 cm under the paving before the hand-over (the feet's ground there
  is not what people stand on; on Shoreside's paving the same pose squats on it as it should) - the ragdoll's raise
  covers it, the 23 frames before do not.

## Animation round 3 (2026-12-09, agent "anim3"): an arm that snapped under a table, shot people "flying", the player in a talk

- **The limb guard's correction is eased in time** (`anim/limb_guard.h ease_correction`, `people/limb_guard.cpp
  limb_guard_apply`, `LimbGuardState::kept`; the owner: "people sitting at a table now don't clip with the table ..., but
  now the arm goes below and up the table very quickly"). THE CAUSE: `guard_pose` is a function of ONE pose and not a
  smooth one everywhere - a sample that passes the middle of what it is in goes out the other way; of a limb's samples the
  DEEPEST decides the way for all of them; a nearly straight limb is turned another way than a bent one. Each answer is
  right for its pose and a jump between two frames. (It was not the "free arm round the trunk" rule of the round before:
  that one is smooth and only swings arms out from the body.) Measured on the beach bar (`VIBE_LOG_TABLE_HANDS=1`: the
  largest move of a DRAWN wrist in one frame, per 5 s): the keeper working over her counter 24.7 / 8.5 / 3.3 / 12.2 cm with
  the guard as it was, 1.6 cm with the guard off; a guest on a stool 12.1 cm. Now what the guard CHANGED - per joint its
  turn against the pose it was given, and the whole body's shift - goes from last frame's to this frame's with a time
  constant of 0.07 s, and the pose is made again from the eased turns, every bone carried by its parent (rigid). A
  correction that holds is reached exactly; one that flips arrives over a few frames. One small state per body, keyed by
  its animator (`pose_finish` sets it); a body not posed for more than 3 frames starts with the guard's own pose. After:
  the keeper 5.9 / 3.4 / 2.8 / 3.6 cm, the guest 3.3. `VIBE_NO_GUARD_EASE=1`: as before. Test "[limbguard]" "a correction
  that flips is eased ...".
- **A top is one-sided for an arm** (`anim/limb_guard.h kTop`, `limb_guard.cpp top_distance`). A table's, a counter's or a
  desk's top is a thin box (5 - 6 cm), and a box sends what is in it out through its NEAREST face: a wrist a centimetre
  over the board's middle went up onto it, a centimetre under the middle DOWN through the underside - a hand that rests
  at about the top's height crosses that middle as the body breathes. A shape flagged `kTop` (its `u[1]` is up) only ever
  lifts an ARM sample, onto its top face - every sample the same way: by its depth under the face plus its own radius,
  fading out over the top's edge and for what is well under the board's UNDERSIDE (`kTopFull` .. `kTopNone` = 5 .. 13 cm:
  a hand in the lap under a table is left alone). Legs meet the same shape as the plain box it is. Flagged: the diner /
  beach tables, the bar counters' tops, the desks (`npc_world.cpp` "THE LIMB GUARD"). Test "[limbguard]" "a hand at a table
  top's height lies on it and never snaps under it": a top rising 3 mm a frame through a resting forearm - as a top the
  wrist's largest step is under 1.2 cm and it is never under the face; as a plain box it snaps more than 4 cm.
  `VIBE_NO_TABLE_TOP=1`: a plain box again (to compare). The rule alone was not enough in the game (the keeper's wrists
  still jumped 6 - 16 cm over its edge and where it fades): the easing above is what took the jumps out.
- **The beach bar's keeper has her counter** (same place): standing at her work (`wk_mix`, `wk_slice`: clips made without a
  counter) she had nothing around her and her wrists dipped 1 - 4 cm into the top. She now gets the counter's top from
  its inner edge on (her spot's aim, `beach.nav`), as a top: her wrists were 9 - 15 cm over her feet's 1.08 m top in three
  of four samples and 3 cm under it in one (a moment of the easing) - mostly, not always, out of it.
- **Shot people "flying through the air"** (`npc_world.cpp npc_dying_pose`; the owner: "when shooting someone the person is
  flying through the air. Ragdoll very unrealistic"). THE CAUSE was not the physics: a shot person on his feet first plays a
  reaction clip (0.4 - 1.8 s) and only then becomes a ragdoll, and that reaction was posed with `pose_character` - on the
  SOLDIER's joints (build 0) - while it was drawn with the person's own mesh. On a build the skin hung off the wrong
  joints for the whole reaction, and a MetaHuman's own rows (twist joints, the spine's and neck's joints between) were
  never written: whatever lay in the palette there. Seen on the beach: the body stretched out flat a metre up in the air,
  the legs thin and long, for 1.2 s - then the ragdoll began from the right pose, kneeling. The reaction is now posed as
  the living body is (its build, the limb guard on). `VIBE_TEST_DYING_BUILD0=1`: as before, to show the fault. What the
  physics does was measured on the same six people before and after and is unchanged: each fell within 0.2 - 0.8 m of
  where it stood, pelvis top speed 2.7 - 7 m/s, the lowest part within 1 cm of the ground (a bullet is 3.6 kg m/s on the
  part it struck, the parts weigh 80 kg together, no part meets another of the same body, a shot body is held to a
  fall's speed for 1.5 s: `npc/hit_physics.h`, `people/ragdoll.cpp` - as they were). A soldier of the NPC world (build 0)
  never had the fault. Pictures `build/trshot/anim3_ragdoll_before.png` / `_after.png` (every 8th frame from the shot).
- **The player in a talk stands tall and looks at who he talks to** (`player_body.cpp update_player_body`,
  `anim/posture.h upright_turns`, `CharacterAnimationInput::presence`; the owner: "our player's posture when talking to an NPC
  ... He looks a bit down now. Make it also a stronger character."). Three causes: (1) seen from outside the body AIMS where
  the third-person camera's crosshair lies (`tps_body_frame`), and in a talk the camera is the film's - over a shoulder,
  on the counter: the trunk bent forward after whatever the shot framed. In a talk the aim is now the player's own view
  (which `talk.cpp` keeps on her head). (2) The head did the idle's looking about (the ground now and then) on a take that
  carries it low: it now goes to the view's line and stays there (`look_layer`, weight 4). (3) The idle takes stand a
  little round: `presence` 0 .. 1 puts a constant correction on whatever is played - the back straightened 3 + 4 + 4 degrees
  from the bottom up, the neck back 3.4, the head turned down again by all of that less 2.5 for the chin (the eyes stay
  level), the shoulder girdle 6 degrees back with the arms hanging as they did - eased in and out over 0.35 s with the
  talk. In the animator's posture layer, so every body (the soldier, the MetaHuman man and woman) gets the same; far
  inside the joint ranges. Nothing in `talk.cpp`, `talk_calm.h`, the cameras or the lip sync was touched.
  `VIBE_NO_TALK_PRESENCE=1`: as before. Test "[posture]" "standing tall ...". Pictures
  `build/trshot/anim3_talk_posture_before.png` / `_after.png` / `_after_woman.png` (the reverse shot of the answer).
- **Open**: the bar group's talker whose elbow jumps 25 - 50 degrees every 2 s was not found. Two things learned:
  `VIBE_LOG_TALK_ARMS` measures the ANIMATOR's pose (before the build's fit, the limb guard and the joint limits), so the
  jump is made inside the animator; and it did not show in two 25 s runs at 19:12 (the talkers in reach played `bar_talk` /
  `bar_idle`, one spike of 744 deg/s at a clip's start). A roll of the held arm's upper bone onto the elbow's plane was
  tried and taken out again: no measured change. Somebody whose hands rest ON a diner or beach table was not caught on
  camera (the diner's one sitter in view ate with her hands in the air): the numbers are the bar counter's. The guard's
  own flips are still there under the easing (it hides them over 0.2 s; 3 - 6 cm in a frame is left against 1.6 cm with
  the guard off): making `guard_pose` itself smooth - one way out per limb and obstacle instead of the deepest sample's -
  is the next step if arms still look restless at tables.

## Sway: loose cloth and long hair on spring bones (2026-12-09, agent "sway")
The owner: "the clothing of some people is not having physics - the women with these t-shirt dresses; they are not really
moving". Until now every garment and every hair card was skinned rigidly to the body's joints (a lengthened pony tail
stuck out when the head turned). Now what hangs loose - a skirt, a dress, an apron with its ties, a long T-shirt's hem, a
shirt worn out, long hair, a pony tail - hangs, lags, swings and settles on the people near the eye, takes the wind and
stays out of the person's own legs, neck and shoulders. Tight clothes are untouched.
- **Files**: `engine/sway.h/.cpp` (the solver and the file's parser: no Vulkan; `tests/test_sway.cpp`, tag `[sway]`),
  `vk_engine/people/sway_people.cpp` + `vk_engine/state/sway.h` (the engine's side), the cook `tools/character/
  make_mh_people.py` "SWAY". New cooked files in `assets/people_mh`: `mh_<who>_body.sway`, `mh_<who>_body_<outfit>.sway`,
  `mh_<who>_hair.sway` (text, 1 - 3 KB; only for who has something loose - a release ships the folder as it is).
- **The method: spring bones, and why.** The cook lays CHAINS of joints down each loose part (a ring of up to ten round
  a skirt, one every 45 degrees down long hair, two down a pony tail; a bone every 9 - 13 cm, three at most) and skins the
  part's free vertices to the chains' bones. The bones are ordinary palette rows: 96 .. 127 an outfit's, 128 .. 151 the
  hair's (`kSkinBones` 96 -> 152; `sway::kFirstRow`, `kHairRow`, `kRows`). So NO shader changed, the vertex format and the
  `.qchar` version did not change (a vertex still has four influences), and everything that reads the palette agrees by
  itself: the drawn mesh, last frame's rows for the motion vectors, the small shadow map (`skin_shadow.vert`) and the
  ray-traced copy (`skin_rt.comp`: the outfit's level-2 body file, skinned to the same chain bones - the hair is not in
  that copy, as before). The other shape that was weighed - a GPU pass over the free vertices with last frame's positions
  - needs a second vertex stream, a compute pass per person and level, its own copy for the shadow map and the ray
  tracer, and collision in the shader; chains cost microseconds and need none of that. What chains cannot do: folds and
  wrinkles that form and go (the cloth between two chains is a smooth blend).
- **A chain joint's TARGET** is where the body's own skinning would carry it: its rest place through the (up to four)
  joints the cloth around it rode on before - the cook stores them with the joint. With every joint ON its target the
  part is drawn as it always was (exactly so for hair, which rode on the head alone; within a chain's piecewise fit
  for cloth that blended several joints). That is the RIGID mode - VIBE_NO_SWAY, everybody beyond the near people,
  ragdolls, other players: a few blends and a row per bone, no state.
- **Near the eye** (`sway::step`) the joints below a chain's root are particles: a spring to the target (38 / s^2 a skirt,
  55 a hem, 28 hair: a swing of 0.85 - 1.2 s), damping against the TARGET's motion (ratio 0.26 - 0.35: it settles in about a
  swing and a half, and does not trail behind a steady walk), the wind's push, GRAVITY AS FAR AS THE BODY IS TILTED out of
  its rest attitude (`g - R g`, R the turn of the joint it rides on: upright the rest shape is its own balance - no sag,
  nothing to tune per garment; bent over or lying, hair and hems fall toward the ground), then the constraints, root to
  tip: the bone's own length from the joint above, OUTSIDE THE PERSON'S CAPSULES (`engine/people_caps.h`, the same
  eighteen the light uses, 12 % stouter; a skirt against hips, thighs and shins, a hem against hips, belly and thighs,
  hair against chest, shoulders, neck and head), and never further from the target than a limit that grows down the
  chain (22 cm at a skirt's hem, 9 cm a T-shirt's, 20 cm hair) - whatever the input, it cannot explode. `fit_clearance`
  (once, at load): where the rest pose already has a joint nearer a capsule's axis than the capsule is thick - a hem
  lying on the thigh, hair on the skull - the capsule counts that much thinner for it, so nothing is thrown off the
  body at rest.
- **Frame rate, jumps, levels.** A frame is cut into sub-steps of at most 1/90 s (six at most), the targets led from
  last frame's to this one's across them: the same swing at 30, 60 and 144 frames a second (tested: within 1.5 cm after
  1.5 s of a swaying walk in wind). A root that moved more than 1.2 m in a frame, a frame over 0.3 s, a first frame, or
  four frames without a pose: back on the targets, speed zero, and eased in again over 0.35 s. Simulated: NPCs at
  animation level 0 (`anim_lod.h`; within ~12 m) and the local player's own body; someone who leaves level 0 is eased
  back onto the targets over 0.35 s and then has no state; states not posed for 4 s are forgotten. Deterministic for a
  given pose sequence and clock, but each machine simulates its own view: sway is a look, not replicated - NO protocol
  change.
- **The wind** is the game's (`wind_vel_`, the flags'), x 0.5 (`VIBE_SWAY_WIND=<x>`), in gusts that travel along it and a
  little across, stronger down the chain. It does not know about walls (indoors it blows as outside - open).
- **Who says who it is**: `body_push_pose` works out the chains' rows right after a MetaHuman's extra joints
  (`sway_rows`). A caller that knows the person sets `sway_pending_` round it (`SwayCtx`: an id, the outfit worn, the
  drawn model matrix, the time step, near or not): `npc_world.cpp` (the NPCs), `player_body.cpp` (the player's own body),
  `ragdoll.cpp` (the outfit only: a fallen body is rigid). Without it: the first outfit, rigid.
- **The cook** ("SWAY" in `make_mh_people.py`; `--no-sway`: nothing of it; game.json `"sway": {"<part of a material
  name>": "skirt" | "hem" | "off"}`, `"hair_sway": false`). What hangs free is found by SHAPE, not by name (the bought
  garments' names say nothing):
  - a SKIRT (dress, skirt, apron, its ties): under the crotch the garment is ONE piece from leg to leg (cut there, by the
    mesh's own edges; trousers' and shorts' legs are two pieces). Free from 3 cm above the hip joints down.
  - a HEM: a top (not trousers; not a sweater, hoodie, jacket or vest: ribbed or stiff) whose lower edge hangs over the
    trousers and either stands 1.2 cm off what is under it (median over its lowest 6 cm) or hangs 10 cm and more over
    them - the long T-shirts the owner meant: the build fits them skin-tight, a real one is loose. Free for the lowest
    14 cm (a long one: from the hips). A tucked or cropped top, a fitted tank top: rigid.
  - HAIR: cards and the far helmet below the head joint (what lies on the neck, the shoulders, the back; the pony tail);
    chains shorter than 7 cm are not made, so short cuts and bobs stay rigid. Beards, brows: never.
  - the FREE WEIGHT of a vertex rises smoothly over the first 5 - 7 cm below the line it is held at (0 at the waistband,
    the seams above, the roots); arms' cloth (sleeves) is never free. A free vertex goes to the two chains it lies
    between by its angle round the hips / the head and to the two bones along each, times its free weight; the rest
    stays on its old joints; the four largest are kept. All three levels of detail are bound by the same rule from the
    chains made at the first, so the levels, the shadow and the ray-traced copy move alike.
  - a file's bone table is only made longer (rows `_sway<n>`) when its vertices use chain bones: every file of a person
    with nothing loose comes out BYTE FOR BYTE as before (checked on the hero: body and hair files identical), heads
    are never touched. A file WITH chain bones needs this engine (the old one refuses a table over 96 rows: "on another
    skeleton" - and the person is not a MetaHuman there); the new engine reads old files as before.
- **Hooks**: `VIBE_NO_SWAY=1` (rigid, to compare), `VIBE_SWAY_WIND=<x>`, `VIBE_LOG_SWAY=1` (every 300 frames: people
  simulated / carried, CPU ms), `VIBE_PLAYER_MH_OUTFIT=<k>` (the player's MetaHuman body in outfit k: pictures of an
  outfit on a body one can steer; with `VIBE_PLAYER_MH=<identity + 1>` any of the cast).
- **Cost** (measured 2026-12-09, this PC, `VIBE_LOG_SWAY`): the solver alone, ten people each with a skirt of ten chains x three
  bones against five capsules, a frame of 1/60 s: **0.094 ms a frame** (9.4 us a person; `vibe_tests "[.swaybench]"`,
  the owner's game running beside it). In the game at the beach bar (1280 x 720): one to two people simulated and
  one to two carried, 0.020 - 0.035 ms a frame all together - 10 - 17 us a simulated person with the capsules and the
  matrices, a carried one about a microsecond (the worst single frames 0.04 - 0.2 ms, one of 0.96 ms once). Ten near
  people IN THE GAME were not measured (the run was called off when the owner started playing).

  GPU: nothing new is drawn or dispatched; the palette is 56 rows longer a character (the buffer 0.66 -> 1.05 MB), a
  free vertex has the same four influences. Memory: a simulated person's state is three vectors a joint (under 2 KB).
- **Recooked in the trial copy** (`mh_raw/_cooked/people_mh_sway`; `assets/people_mh` in the repo is NOT changed by the
  patch): the cook was run on the cast's women, Nadia in both outfits and the hero. What
  came out swaying: **celeste** (the long T-shirt's hem, 8 bones; long loose hair, 8 chains / 22 bones), **asha** and
  **jelena** (the long T-shirt's hem), **woman** (a loose top's hem; her bob), **nadia** (the pony tail, 2 chains / 4
  bones; outfit `bar`: the apron and its ties 6 chains / 10 bones + the shirt's tail 8 / 10), **lena** (long hair),
  **etta**, **sanne** (bobs, one bone a chain), **harper_off** (a short pony tail). Rigid by the rules, files byte for
  byte as before: **hero** (a sweater), grace (her top is tucked in: game.json `tuck`), tessa, zuri, vivian, riley_off.
  Files that differ from the master: those people's `_body_lod{0,1,2}.qchar` / `_body_bar_lod*` / `_hair_lod{0,1,2}
  .qchar` and the new `.sway` files - nothing else (heads, `.qfm`, rigs, outfits lists, atlases, `cast.txt` are the
  master's; cook with `--no-face --no-pack` and the heads are not rewritten - the face step is what turns their
  normals). The bought cast has NO skirt or dress; the skirt kind was tried on round 1's sundress as an outfit of zuri
  in a second copy (`people_mh_sway_dress`: 10 chains / 30 bones; not for merging - it adds a wardrobe tile). A FULL
  recook is not needed for the engine (old files work), but only recooked people sway: the men and the uniforms were
  not run (open shirts, loose shorts' hems are not a kind yet - they would come out rigid).

- **One cloth, not ten strips (2026-12-22, the owner: "very realistic physics in the clothes", "make it work in a massive
  world")**. Neighbouring chains the cook finds to be one piece (edges of the mesh cross from one to the other: `ring <chain>
  <chain>` lines in the `.sway` file) are TIED (`sway::Tie`): their joints at the same height stay a cloth's width apart (at
  most 4 % wider, folded to no less than 45 %) and the MIDDLE of the cloth between them is kept off the hips, thighs and
  shins, so a knee that comes forward carries the front of the skirt. A wrap's opening has no such edges and opens. Files
  from before have no rings; a full ring of nine or more alike chains is closed at load (`close_old_skirts`: the sundresses).
  Test walk in 3 m/s of wind: the thigh came 2.5 cm through the middle of the cloth without the ties, 0 with them.
  - *New in the cook*: kind `leg` (game.json / `wardrobe.json` `"sway"`): wide trousers from under the knee, four chains round
    each shin; a skirt longer than 52 cm below the hips gets 8 chains x 4 bones instead of 10 x 3.
  - *Far from the world's middle*: the state is kept against an ANCHOR near the person (whole multiples of 16 m, moved with the
    state; the gusts' phase follows, so the move is not seen). At 40 km the cloth differs from the same walk at the middle by
    2.1 cm at worst (24 cm without the anchor), all of it from the person's own place, a float with a 4 mm grain there.
  - *Crowds*: at most `kPeopleMax` (40) simulated a frame, those already swinging first, the rest carried; at most 80 states;
    beyond 11 m two sub-steps a frame.
  - *Indoors*: under a place's roof (`shelters_`) the wind is half at the roof's edge and 6 % from 3 m in, eased at a door.
  - *Cost*: `[.swaybench]` (ten skirts, now tied) 0.139 ms a frame, 13.9 us a person (9.8 before the ties).

- **Not good yet**: (1) the swing is modest by design (the limit, the spring): a hem moves a few centimetres, a
  skirt's hem up to ~20; no fine folds form. (2) (2026-12-22: the middle between two chains is now kept off the legs too, above; a quarter of the
  way across is still a blend) and
  a hem's corner can pull to a point. (3) The rigid mode is the chains' piecewise fit of the old skinning, not the old
  skinning itself: for cloth that blended several joints it differs by millimetres to a centimetre (hair: identical).
  (4) Wide shorts' and trousers' hems, open shirts, long fringes, a high pony tail (above the head joint) are not
  found by the cook. (5) Indoors the wind blows as outside. (6) The limb guard's shapes leave chain-bound vertices out
  (`limb_guard.cpp`); `tools/anim/bench_main.cpp` still counts them as the head's. (7) A player's body sways only as
  the local player's own (other players' bodies, and every ragdoll, are rigid); a body that dies while its dress is
  mid-swing snaps to rigid. (8) The clips' "before" is this engine with VIBE_NO_SWAY on the recooked files, not the old
  files. (9) Seen in the clips only from behind (the scripted third-person camera); sitting and the bar's talk scenes
  were not looked at. (10) One test run of the game stood still for eight minutes while the textures loaded (20:16, a
  unit-test build was running beside it; not seen again in the runs after it; cause not found). (11) The last build - the limb guard leaving chain vertices
  out, the cook's final rules (tucked tops, the skirt particles' 3 cm) - was compiled and unit-tested but not run in the
  game: the owner began to play. The clips: `sway_dress_walk.mp4` (the sundress; the skirt particles still 1.2 cm),
  `sway_ponytail_turn.mp4` (Nadia, outfit `bar`), strips `sway_*_strip.png` (the long-hair one with the first, stiffer
  springs); left half rigid, right half sway. No clip of the long T-shirt's hem alone and none in wind only.

- **A garment lies on the body (2026-12-25).** On the club's floor the hems were torn: the cloth lagged so far behind a dancing leg that
  the leg came out through it. A joint of a garment chain may now stand off the body (`kStand`, more down the chain) but not get inside
  its own rest place, not ride up it (`kRise`) and not slide more than `kSide` round it (`sway.cpp lie_on_body`, before the capsules, and in
  the ties). It still swings outward and lags; what it no longer does is pass through the leg. Test: "a garment stays outside the leg it
  hangs on". `VIBE_NO_SWAY=1` shows the cloth without any swing: if a hem is torn there too, the cause is the mesh, not this.

## Shoulders at their height: the collarbones never sink to a held hand (2026-12-10, agent "shoulder")
The owner, on a guard at the low ready with the MR-7: "The shoulders of that soldier are way too low. You can see it at the
clothing: there is floating." Then: "With some NPCs the shoulders are too low as well. Not natural. Some of the older women."
- **WHY (held guns)**: three steps turn a collarbone (the Left/RightShoulder joint) so the shoulder joint comes toward a held
  hand, and each turned it STRAIGHT toward its target: the animator's girdle (`character_animator.cpp arms`: always 18 % of
  the way to the wrist, more for a far reach, up to 0.55 rad), its shouldered pose (step d: the shoulder to the butt, up to
  0.9 rad) and `build_fit::clav_reach` (a build's arm too short: up to 0.5 rad, run twice - in `fit_pose` and again after the
  joint limits; grip round 3). At the low ready both hands are well BELOW the shoulder, so the shoulder joints were swung
  down - on the canonical skeleton alone 6 - 8 degrees (test below), on a build whose arm is shorter the two clav_reach
  turns on top - while the jacket and vest, skinned mostly to the chest, stayed: the garment stood above the shoulder.
- **THE RULE** (`anim/shoulder_girdle.h`, header only): a real shoulder girdle reaches FORWARD (protraction) and may rise (a
  shrug to the butt); it hardly drops. `girdle::turn(d0, want, ang, floor)` turns the collarbone's direction (root -> shoulder
  joint) `ang` toward `want`, keeps the turn's forward and sideways part, and never lets its elevation (model y up) under
  the floor = the pose's own elevation before any reach less `kMaxDrop` (0.05 rad, about 3 degrees). The animator takes each
  side's elevation at the top of `arms()` (`AnimDebug::clav_e0`) and uses that floor for the girdle and the shouldered pose;
  `pose_finish` hands it to `body_push_pose`, which puts it on the build's own collarbone (its elevation now plus what the
  animator's reach turned the canonical one) as `build_fit::Limbs::clav_floor` for both clav_reach calls - so build_fit adds
  no drop of its own. What the hand still cannot reach is the arm's, the elbow's and the gun's (the support hand slides back
  on the fore-end, `hold` bends the arm). `AnimTuning::clav_drop_max` (0.05; < 0 = no floor, as before).
- **WHY (free hands)**: measured offline - `vibe_animbench <qanim> shoulders [clip]` (new): every identity of the cast on its
  own joints, the clip (stand_idle) and a standing person as the game poses one (24 people, individuality 1), shoulder
  joint under the neck at rest and drawn. Every identity alike: rest collarbone -9.4 degrees (the cook puts every build's
  bones on the soldier's directions), the clip drops it 3.8 degrees (about 1 cm) for everybody, the older women (etta,
  grace, vivian) no more than anybody. A standing person's lower shoulder: mean 0.3, worst 1.6 - 2.1 cm under rest. The
  worst came from the person's own posture (`anim/person_style.h`: `shoulders` +-0.07 rad and `shoulder_tilt` +-0.06 rad,
  so one shoulder down up to 0.13 rad = 7 degrees for some people): now a person's posture raises a shoulder or tilts the
  pair, never drops one more than `girdle::kStyleDrop` (0.02 rad) - `life_layers.cpp posture_layer`. After: mean 0.0,
  worst 0.3 - 0.4 cm for every identity.
- **Checks**: tests `[girdle]` - the turn alone (a low hand: forward, not down; up free; a level turn unchanged), the real
  skeleton at the ready and shouldered (drop under 3.5 degrees; it was 6.2 / 8.0 at the ready with no floor; shouldered the
  right collarbone RISES 30 degrees to the butt), `build_fit` with a low grip (straight: over 10 degrees down; with the
  floor: at most 3, the shoulder joint forward). `VIBE_LOG_GRIP=1` now also logs, every 250 frames for each body with a
  held hand, `[grip] shoulders ... collarbone drop left / right (animator)` in degrees against the pose before any reach.
- **Hooks**: `VIBE_TEST_SHOULDER=<frame>,<frame>..` (no floors - as before - until the first frame, floors until the next,
  ...: before / after in one run; posture and grip alike), `VIBE_NPC_CAM` selector `mh<k>` (somebody on foot drawn as the
  cast's identity k: etta 19, grace 14, vivian 16).
- **Seen in the game** (one run, `build/trshot/shoulder_*.png`, before / after by `VIBE_TEST_SHOULDER` in the same run; 3 stars
  wanted, so the guards and officers aim): the gate guard at the low ready from the side (`shoulder_guard_side_*`, crops
  `shoulder_crop_guard_*`: before, the vest stands up off the left shoulder; after, it lies on it), the guard aiming from the
  front, an officer aiming (`shoulder_officer_aim_*`), the hero in third person at the ready from the side and from behind
  (`shoulder_hero_*`: before, the near shoulder sunk under a hump of sweater and the left one sloping; after, square), two
  older women standing (`shoulder_etta_*`, `shoulder_grace_*`). The grip log over the run: bodies with a held hand, floors
  off 240 sides, mean 3.8, worst 31 degrees (the guards: left 20 - 28, right 9 - 10); on 212 sides, mean 0.2, the guards 2.9.
  Known: the log measures in model space, so a whole trunk bent forward reads as a drop on both sides (seen: 9.8 / 9.8 on
  two people with both hands held, floors on - not a collarbone turn).

### Code review 2026-12-10 (agent "review"): what was fixed

- **People's girth table** (`engine/people_caps.h g_mh_girth`): 32 long while the cast grew to 41 identities - `init_people` wrote
  past it and builds 39.. read "no girth". Now `kMhGirths` = `mhp::kMaxIds`, held by a `static_assert` in `player_body.cpp`.
- **A car's driver and the police look**: a car's view carries the CAR's look byte; `npc::is_police` on it called 8 of the 252
  car looks police. `people_look` asks the dress too; `npc_hits.cpp` asks `driver_look` for a car's view (the wanted charge).
- **The dying reaction** (`npc_world.cpp npc_dying_pose`) is posed with a sway context (key 0: carried, as `ragdoll.cpp`), so
  the loose cloth of the outfit worn is carried, not the identity's first outfit's.
- **A remote's package cached at an older version** (`engine/place_fetch.h drop_if_stale`, asked by `make_records` for the
  remote index's records): its `.complete` mark is taken away at start-up, so it is fetched again when wanted. Before, a
  package fetched once was never fetched again. `read_index` refuses a record whose folder name leads out of the places
  folder or whose lengths wrap (a remote's index is read from the network).
- **The bodies' cook** (`tools/character/recook_bodies.sh`): Blender is run with `--python-exit-code 9` - a cook that died
  with a Python exception returned 0 and was not listed as failed.

## Faces and glances of people with nothing to do (2026-12-24)

- **Faces** (`npc/face_life.h`): everybody has an own resting face; an expression passes over it at part strength every
  6 to 11 s. Laughing needs a reason. Two who stand or lie together chat: one speaks, the other listens, looks and nods, in turns
  (`npc_world.cpp` `chat_mate`). Sunbathers doze. Tests: `[faces]`.
- **Glances while walking** (`anim/walk_gaze.h`): each walker has one of five habits - straight on, the ground, looking about, one side, the dreamer -
  and the next look is drawn from it; somebody coming the other way gets a glance too (`npc_world.cpp`). Only for people with an individuality; the player's body is left alone. Test: `[gaze]`.
