# LaFAN1 as the base of everybody's locomotion (2026-12-11, agent "lafan")

> (2026-12-12, agent "locodata") No longer the base of the unarmed locomotion: a clean backbone (plain walks, turns, runs and
> back-walks in soldier.qanim as `loco_*`, with 100STYLE's Neutral / StartStop) is, and LaFAN1's locomotion is searched as
> filler at a cost (`kTagFiller`, cook version 3). See docs/animation/locomotion_data.md. The rest of this page still holds.

The owner's decision: the LaFAN1 dataset (Ubisoft La Forge; 77 BVH takes, 30 fps, 5 performers: walking, running,
sprinting, jumping, aiming, obstacles, dancing, fighting, falling) is the BASE of the motion-matching database for the
player and the NPCs - walking, strafing, starts, stops, turns, jumps, aimed walking - and of the aim's upper body.
MotionBricks stays on top for the player where it already rules (vault, landings, stairs, sitting); the old clips stay
where LaFAN1 has nothing (crouching, sitting, talk, actions, the grip layer).

## Licence: why nothing cooked from it is in the repository or a release

LaFAN1 is **CC BY-NC-ND 4.0**. Vibe is non-commercial, so the NC part is met. The ND part: the licence grants the right
to "produce and reproduce, but not Share, Adapted Material for NonCommercial purposes" (section 2(a)(1)(B)). A database
retargeted to our skeleton is Adapted Material, so we may make it but not hand it to anybody. Therefore:

- **The repository** holds only code: `tools/anim/lafan_fetch.sh`, `src/anim/offline/lafan.{h,cpp}`,
  `src/engine/vk_engine/player/lafan_prep.{h,cpp}`. `assets/lafan/` is git-ignored. Never commit a `soldier_lafan_*.qanim`.
- **A release** ships `assets/lafan/lafan1.zip` UNMODIFIED (the licence allows sharing the material as it is, with
  attribution and the licence), with `license.txt` and `NOTICE.txt`, and a `CREDITS.txt` at the top
  (`tools/release/stage.sh`). When the staging tree has no zip, the release has none and the game downloads it.
- **The player's machine** does the retarget and the cook - the game itself at its first start, into
  `cache/anim/soldier_lafan_v<cook version>_<key>.qanim`. That file never leaves the machine.
- Credit (docs/credits.md, CREDITS.txt, NOTICE.txt): "LaFAN1 dataset (Ubisoft La Forge), CC BY-NC-ND 4.0, used
  unmodified; adapted locally at run time."

## What the game does at a start (player/lafan_prep.h)

1. `lafan_prep::begin` (right after the loading screen starts, `vk_engine.cpp init`) starts a thread:
   - `assets/lafan/lafan1.zip` there with the published size: used as it is. Missing: downloaded from the dataset's own
     GitHub repository at a pinned commit (`media.githubusercontent.com/.../94084601.../lafan1/lafan1.zip`, WinHTTP),
     checked against its SHA-256 (`ea9180...a977`), put in place, with `license.txt` and `NOTICE.txt` beside it.
   - The cache key: a 64-bit fingerprint of the zip and of the shipped `soldier.qanim` (`file_fingerprint`), with the
     cook's version (`kLafanCookVersion`). A cooked file of that key is there: done. Otherwise the cook runs
     (`build_lafan_asset`, all cores) and writes the file; older `soldier_lafan_*` files are deleted.
2. `init_player_body` asks `lafan_prep::asset_for_start()`: it waits for the cook with "Preparing animations: ...
   (NN %)" on the loading screen; a download is waited for at most 60 s - longer, the game starts on the shipped
   database and the download and the cook (2 threads, below normal priority) finish behind the game for the next start.
3. No network, a bad download, a failed cook: one `[lafan]` log line, the shipped database, a new try at the next start.

Hooks: `VIBE_NO_LAFAN=1` (none of it: the shipped database), `VIBE_NO_LAFAN_FETCH=1` (no download), `VIBE_CACHE_DIR`
(as for every cache: a first start can be tested in an empty folder). By hand: `vibe_animcook --lafan
assets/lafan/lafan1.zip assets/character/soldier.qanim <out.qanim> [--keep-base]`, and `bash tools/anim/lafan_fetch.sh`.

## The retarget (src/anim/offline/lafan.cpp)

- LaFAN1's BVH skeleton (22 joints, centimetres, Y up) has a zero pose that is no pose: every bone lies along its
  parent's x. The usual "rest = the file's zero pose" (100STYLE, CMU: a T pose) cannot be used, so `RetargetParams` got
  `calib` - per capture joint, the world rotation that counts as "our rest" - and `lafan_calibrate` makes it:
  - the standing frame: the frame of `walk1_subject1` (it begins standing) where the hips move least;
  - its facing taken off (the hip line turned onto the character's left);
  - hips, spine, neck, head, collarbones, feet, toes: the standing pose IS our rest (no direction fix: the collarbone
    keeps our modelled rest - matching it by direction shrugged the CMU shoulders, see retarget.cpp);
  - thighs, shins, upper arms, forearms: aimed exactly along our rest bones, and turned about the bone so that the
    knee's / the elbow's hinge (the mean axis of the capture's own knee and elbow bends over the whole take) is our
    knee's (bending back) and elbow's (bending forward) - no knee or elbow flips by construction;
  - the hands keep the standing pose's wrist against the forearm.
- Legs scaled to ours (thigh + shin), the ground at a low share of the lower ankle's heights, root = the hips' path
  on the ground smoothed, facing = the calibrated hips' (retarget_bvh as for every source).
- Takes (`lafan_takes`): walk1 (s1, s5), walk2 (s1, s3), run1 s2, run2 s1, sprint1 (s2, s4),
  jumps1 (s1, s2), aiming1 s1, aiming2 s2 - one or two performers of each script (the five did the same script, and
  each take is about four minutes).
- Each take is cut into pieces (`cut_take`): standing still (root under 0.18 m/s and hardly turning for 0.8 s or
  more: tagged idle) and moving; frames with the hips under 80 % of standing (crouching, kneeling, lying, getting up)
  are left out with 0.3 s round them, and so are frames bent over or walking hunched (`lafan_upright`, below: "Posture"). Jumps are cooked whole (kTagJump: the database finds the flights). The aimed
  takes carry `kTagArmed` (new): the animator excludes them unless the character aims a long gun. Then as every clip:
  pops eased, human joint ranges, strict contacts, validation, ozz compression.
- Names: `lafan_<take>_s<subject>_p<NN>` (moving), `_id<NN>` (standing), `lafan_jumps1_s1`, `lafan_aim_stand`.

## The database

`build_lafan_asset`: the shipped asset's clips all stay with their indices (actions, seats, talk, the crouch, the
generated takes); LaFAN's clips are appended. The motion database is rebuilt from the shipped one's own features
(de-normalised, `raw_features`) plus LaFAN's: the shipped STANDING locomotion and jump ranges (100STYLE Neutral /
Rushed / StartStop, CMU runs, generated runs, two-foot jumps) are left out - LaFAN replaces them; crouched locomotion
and every action range stay. (`--keep-base` keeps them searchable too, for a comparison.)

## The aim

(See "Measured" below.) `CharacterAnimator::aim_data_layer`: aiming a long gun, the upper body is put in the pose of
`lafan_aim_stand` - the longest stretch of aiming1_subject1 where the performer stands still with both hands up in front
(the support hand 25 cm or more ahead of the chest), up to 2.5 s, played as a loop - before `arms()` fits the hands to
the grips as before. Spine in the root's frame with the capture's gun line (trigger hand to support hand) turned onto
the facing (a shooter's chest is bladed against the gun); collarbones, upper arms, forearms against the chest as
captured. Not the spine in first person. `VIBE_ANIM_TUNE=aim_data=0` switches it off.

## Measured (2026-12-11, RTX 4080 + 16-thread Ryzen, other agents building at the same time)

- **The cook at the first start**: 1.0 s (14 takes read and parsed on 8 threads 1.3 s of thread time, retarget + cut +
  compression 0.7 s, database 0.1 s), on its own thread while the loading screen goes on - it was done 20 s before
  `init_player_body` asked for it, so the start was not longer at all. A later start: the cache file is loaded instead
  of soldier.qanim (no cook). The download (144 MB) is the only slow part of a first start without the zip.
- **What it makes**: 14 takes -> 409 clips (94 756 frames, 17.5 MB compressed), `lafan_aim_stand` (aiming1 s1 frames
  954 - 1008); the calibration found 98 - 99 % of the knees' and elbows' bend about one hinge axis. The motion database
  121 838 -> 151 059 frames, 471 -> 287 jumps. Cruise forward / sideways / backward 7.63 (the generated sprints, kept) /
  2.63 (was 1.91) / 3.07 (was 3.65: the reversed CMU runs are out) m/s.
- **Memory**: clips 20.0 -> 37.6 MB, database 17.7 -> 21.9 MB: +21.8 MB of RAM, once (the set is shared by every
  character). Cache file 58.8 MB on disk.
- **Cost per character** (`vibe_animbench <asset> 2`, one thread, all at full detail): 1 - 256 characters 168 - 188 us
  before, 169 - 192 after; the game's mix of levels (8 / 24 / 64 / rest): 128 characters 65 -> 71 us, 512 17.3 -> 18.0,
  1000 11.2 -> 10.7. Searches still skip whole blocks. Within the budget.
- **Foot slide** (`vibe_animbench slide`, the real controller): planted slide 0.00 m/s at the run (4.0 m/s) in all four
  directions before and after (feet are locked at every pace); at a stroll of the NPC engine (1.35 m/s, `SLIDE_NPC`)
  0.21 - 0.24 m/s forward / diagonal before (16 - 18 % of the speed: a generated clip played at 0.17 m/s) -> 0.00 after
  (LaFAN walks). Fastest joint at the run 14 - 18 -> 20 - 21 rad/s, at the sprint 31 - 33 -> 23 - 39 (the `[asset]`
  bound is 45).
- **Side by side** (`vibe_animbench assets/character/soldier.qanim video <lafan>.qanim <dir>`: one script of keys, stick
  figures, `build/trshot/lafan_side_by_side_sticks.mp4`): planted slide per part before -> after: aimed walk 0 -> 0,
  run 0 -> 0, diagonal 0 -> 0, sideways 0 -> 0, aimed sidestep 0.02 -> 0.30, back-pedal 0 -> 0.04, quarter turns
  0 / 1.85 -> 0 / 0.01, a run arc 0 -> 0, stop-go 0 -> 0.02 - 0.16, running jump 0 -> 0, standing jump 0 -> 0, sprint
  0 -> 0.41, stops after a jump / the sprint 0 / 0 -> 0.29 / 0. (180-degree flicks: 1.6 -> 2.3, the view turned in one
  frame - the measure counts the turn.) Fastest joint 12 - 33 -> 18 - 38 rad/s.
- **The aim** (`vibe_animbench <lafan>.qanim aimfit`, seen from outside, standing, aimed): with the captured aim
  (aim_data 1, aim_blade 0.3) against the built pose (0): right shoulder joint +9.8 cm up / 5.8 cm back of its rest
  (built: +7.7 / 0.4 back), left +4.7 cm higher than the built pose's (-4.7 against -8.0); right collarbone 31 degrees
  up (built 27), left -19 (built -28, rest -9: the built pose dropped the support side's collarbone 18 degrees under
  rest, the capture 10); chest bladed 9 degrees against the gun (built 0; the performer's whole 30 bent the wrists
  26 - 32 degrees on the grips, hence aim_blade 0.3); butt to the shoulder pocket 0.6 cm (built 0.7), to the shoulder
  joint 10.6 cm (10.5). Pictures: `build/trshot/lafan_aim_front_after.png`, `_side_after`, `_fp_after`,
  `lafan_aim_before_after.png`.
- **Tests with the LaFAN asset in place of soldier.qanim** (not what CI runs - CI has no LaFAN): 165 of 168 pass. Left:
  aimed wrists on two bodies (asha 26.6 - 26.9, trey 25.1 degrees against the bound 25), at the ready one body (mikel)
  2.3 - 2.6 cm palm off the grip and 15.3 - 17.3 degrees wrist (bounds 2 cm, 15), a look 40 degrees aside 9.6 degrees
  off (bound 8; the LaFAN idle's head) and the first-person forearm 32 degrees off the line of sight (bound 38). With
  the shipped asset every test passes.

## Posture (2026-12-12, agent "gait")

The owner, playing 2c93d7a7: "the animations of our player are drunk ... our pose is too crumbled". Measured without the game
(`vibe_animgait`, tools/anim/gait_main.cpp; trunk = hips -> neck forward of vertical, knee = the carrying knee's bend,
hips = their height over the lower ankle in legs; the controller held 6 s on one input, third person, rifle at the ready):

| case | shipped clips (no LaFAN) | LaFAN cook v1 | LaFAN cook v2 |
|---|---|---|---|
| standing | Neutral_ID: trunk 1.5, knee 7.2, hips 1.008 | **sprint1_s2_id48 81 % + walk4_s1_id00**: trunk 22.5, chest 33.6, knee 32.4, hips 0.944 | sprint1_s4_id15: trunk 2.2, knee 10.1, hips 1.002 |
| walk 1.6 m/s | trunk 4.2, knee 13.8, head 41, hips 0.970 | **walk3_s4_p09 100 %**: trunk 4.6 (the lean of the pace puts the line right), head 51, knee 19.7, hips 0.932 | walk1_s5_p02: trunk 4.2, head 17, knee 16.1, hips 0.941 |
| run 4 m/s | knee 33.8, hips 0.889 | knee 35.8, hips 0.868 | knee 32.8, hips 0.851 |

Three causes, all in the data, none in the retarget's rotations (capture against retarget per take: trunk within 0.5 -
2 degrees, chest within 0.5, the knee's bend identical; the head line 8 - 9 degrees further forward on our joints, the
same in every take - joint placement, not a hunch):

1. **Bent-over pieces in the database.** The takes are four minutes of a script: between the runs the performer bends
   over with his hands on his knees, looks at the floor, picks things up. The cook cut out only frames with the hips
   low; bending at the waist keeps them high, so these pieces went in as idles and walks: 64 clips with a trunk p95 over
   50 degrees (walk2_s3_p27 101, sprint1_s4_id57 64 ...). Standing still the matcher played sprint1_s2_id48 (trunk 45
   mean) - the crumpled pose. Now `lafan_upright` drops a frame whose trunk leans more than `lafan_max_trunk_lean` (14
   degrees standing + 4 a m/s, 34 at most; 12 back) or that stands on a knee bent over 28 degrees.
2. **Stylised walk takes.** walk3 and walk4 are each performer's own style: walk4 s1 walks with the trunk 52 degrees
   forward, walk3 s5 51, walk3 s2 / s4 with the head bowed 36 - 39 (walk1: 21 - 27), walk2 s4 trunk 17 / head 49. The
   plain walk was 100 % walk3_s4_p09 - rounded back, head down, feet crossing in line. Out of `lafan_takes`; walk2 s1
   (clean: trunk 9, head 21) in.
3. **The capture's knees never straighten.** Over four minutes of walk1 the carrying knee's straightest 1 % of frames
   is still 9.6 - 10.2 degrees (run1 13.6, aiming1 6.6), standing 13 - 21 on average; a knee reaches 0 - 5 at each step.
   The soldier stood and walked on bent knees, the hips 3 - 4 % of the leg low. `RetargetParams::knee_unbend` (8 for
   LaFAN): each frame's bend b -> b - 8 (b / 2 under 16), the shin turned about the knee's own hinge, the foot's turn
   in the world kept.

Cook v2: 12 takes -> 371 clips, 60 455 frames (v1 409 / 94 756), database 116 758 frames (v1 151 059). Also: MotionBricks'
stairs probe (mbricks_policy.h `kStairsRise`) 0.12 -> 0.25 m in 0.6 m - 0.12 is an 11-degree slope, so on any hillside the
model walked (its trunk sways 1.5 - 3x the matcher's, the earlier "drunk"); 0.25 still takes a flight of stairs.

Pictures (`vibe_animgait player <asset> <zip> <prefix>`): build/trshot/gait_before_<case>.png and gait_after_<case>.png -
per case three moments, side and front, the capture's frame of the clip playing in grey (scaled to our legs) behind ours.

Open: on a straight walk or run the matcher jumps every step to the mirrored copy of the same step (1.8 - 2.8 switches a
second, each a mirror flip; the shipped set 1.2 at a walk, no flips) - LaFAN's walks curve, few straight strides match a
long straight path. Each switch is inertialised; not changed here. (Followed up in "Motion" below.)

## Motion (2026-12-12, agent "gait2")

The owner, playing d17a7e77 (with c23fe74c): "still wonkey" - the stills stand upright, the trouble is in the motion. Not
looked at in the game: measured offline with THE MOTION HARNESS (`src/anim/gait_harness.{h,cpp}`, `vibe_animgait motion
<asset> [--out=<prefix>] [--strafe] [--pace] [--nopush] [--tune.<x>=<v>] [scenario ...]`): the player's capsule at the
game's 120 Hz (`game::update_player`), tps.cpp's body frame (the body springs after the aim, or after its travel), the
real CharacterAnimator at 60 Hz, scripted keys - its own scenarios and the animation lab's flat ones (`lab_*`,
game/animlab_script.h; not the ramps and stairs, which need the lab's floor). Measured with `src/anim/gait_meter.h`: the
lab's numbers (`gait_metrics.h`, fed as animlab.cpp feeds them: planted slide cm/s, hips rms / peak to peak, switches and
mirror flips a second, position pop cm) plus a TURN pop (the largest change of a joint's per-frame rotation, degrees: it
sees a knee snapping about a still foot) and the carrying knee's mean bend (the upright posture must not be given away).
`VIBE_GAIT_TRACE=<scenario>` prints every frame (clip, switch, locks, the held foot's lag, each leg's extension).
`--out=<prefix>` draws 12 frames of the scenario's worst second (the most switches), side view over top view; a red bar is
a frame with a switch, a black dot a mirrored one. Asset: this machine's LaFAN1 cook v2 (the game's), unless said.

| scenario (LaFAN cook v2) | before d17a7e77: slide cm/s (worst) | hips p2p cm | switches / flips a s | pop cm | turn pop deg | knee deg | after | | | | | |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| walk 1.8 | 1.2 (25) | 2.0 | 0.67 / 0.33 | 7.7 | 18.8 | 16.3 | 1.3 (17) | 2.0 | 0.50 / 0.33 | 6.5 | 11.5 | 18.6 |
| run 4.0 | 0.0 | 2.0 | 2.50 / 2.50 | 7.1 | 18.0 | 32.9 | 0.0 | 2.0 | 2.50 / 2.50 | 5.6 | 10.1 | 33.8 |
| sprint 6.8 | 0.0 | 3.3 | 3.75 / 1.25 | 13.3 | 29.9 | 45.6 | 0.0 | 3.3 | 3.75 / 1.25 | 12.1 | 22.9 | 46.2 |
| start + stop (walk) | 1.4 (132) | 2.2 | 1.50 / 0.33 | 11.0 | 25.9 | 14.3 | 0.8 (78) | 4.0 | 1.33 / 0.50 | 8.7 | 11.7 | 18.6 |
| start + stop (run) | 0.7 (47) | 2.1 | 2.20 / 1.60 | 13.9 | 21.6 | 22.1 | 0.7 (47) | 2.1 | 2.20 / 1.60 | 13.9 | 16.7 | 24.9 |
| 90 deg turn walking | 1.6 (30) | 6.9 | 2.75 / 1.00 | 8.3 | 20.6 | 18.8 | 1.1 (16) | 5.7 | 2.00 / 0.75 | 7.0 | 12.8 | 21.8 |
| 180 deg turn walking | 0.7 (25) | 5.0 | 3.25 / 2.25 | 13.1 | 27.3 | 21.0 | 4.9 (239) | 6.7 | 2.00 / 0.25 | 9.1 | 25.4 | 20.8 |
| strafe walk L/R | 1.1 (206) | 2.6 | 2.83 / 0.17 | 8.6 | 20.6 | 38.6 | 2.6 (437) | 6.5 | 1.33 / 0.67 | 9.4 | 17.5 | 20.1 |
| strafe run L/R (keys) | 19.4 (529) | 15.8 | 3.17 / 2.67 | 18.2 | 32.5 | 39.7 | 8.8 (432) | 4.4 | 3.17 / 2.50 | 15.3 | 23.4 | 31.7 |
| aimed walk fwd / back | 3.5 (602) | 6.5 | 0.83 / 0.17 | 12.8 | 22.9 | 21.9 | 2.2 (340) | 3.9 | 0.50 / 0.33 | 9.1 | 18.8 | 24.1 |
| 8 deg slope | 2.3 (14) | 2.0 | 0.67 / 0.33 | 6.9 | 16.6 | 19.4 | 2.2 (12) | 2.0 | 0.50 / 0.33 | 4.3 | 10.3 | 20.7 |
| lab_start_stop | 1.3 (100) | 4.4 | 2.47 / 1.07 | 13.9 | 29.8 | 21.8 | 1.8 (136) | 3.8 | 2.47 / 1.13 | 13.9 | 22.5 | 23.3 |
| lab_turn90 (run) | 16.2 (452) | 9.4 | 3.59 / 2.56 | 19.0 | 39.4 | 33.5 | 2.2 (209) | 7.4 | 4.00 / 2.77 | 18.0 | 28.5 | 32.9 |
| lab_turn180 (run) | 0.2 (11) | 7.5 | 3.29 / 1.84 | 20.2 | 30.3 | 33.8 | 3.2 (318) | 4.8 | 3.95 / 2.11 | 21.1 | 24.0 | 34.5 |
| lab_strafe (run) | 22.7 (892) | 25.3 | 3.10 / 2.40 | 25.5 | 43.8 | 36.2 | 3.2 (344) | 6.5 | 3.20 / 2.30 | 15.1 | 23.4 | 30.7 |
| lab_backpedal | 1.8 (83) | 6.0 | 2.43 / 1.43 | 9.3 | 26.0 | 31.6 | 0.9 (17) | 2.0 | 1.86 / 1.43 | 9.5 | 17.5 | 24.7 |
| lab_aim_walk | 5.0 (422) | 6.4 | 2.00 / 0.82 | 11.9 | 23.9 | 30.5 | 2.9 (499) | 4.2 | 1.82 / 0.45 | 17.3 | 28.3 | 31.2 |

On main's new backbone (9e489dd8: the clean `loco_*` walks / runs / back-walks, LaFAN1 as costed filler; this machine's
cook v3), the same harness, before (d17a7e77's behaviour: `--strafe --nopush --tune.leg_soft=0`) -> after:

| scenario | slide cm/s | hips p2p cm | switches / flips a s | pop cm | turn pop deg |
|---|---:|---:|---:|---:|---:|
| walk 1.8 | 1.1 -> 1.6 | 3.4 -> 2.8 | 0.67 / 0.17 -> 0.67 / 0.17 | 9.6 -> 7.1 | 23.8 -> 13.4 |
| run 4.0 | 0.2 -> 0.2 | 3.5 -> 3.5 | 1.25 / 0.75 -> same | 9.1 -> 7.8 | 17.9 -> 15.5 |
| walk start + stop | 0.6 -> 0.4 | 4.4 -> 2.0 | 1.83 / 1.50 -> 2.00 / 1.50 | 5.8 -> 6.3 | 14.0 -> 12.0 |
| 90 deg turn walking | 0.3 -> 0.6 | 5.6 -> 9.0 | 2.75 / 1.50 -> 2.75 / 1.00 | 8.4 -> 7.1 | 21.0 -> 13.4 |
| strafe run (keys) | 17.1 -> 9.4 | 16.6 -> 5.9 | 1.83 / 1.00 -> 1.83 / 0.83 | 16.0 -> 15.1 | 22.9 -> 23.2 |
| aimed walk fwd / back | 0.5 -> 1.3 | 3.8 -> 3.5 | 0.83 / 0.00 -> 1.50 / 1.00 | 11.8 -> 11.3 | 23.8 -> 32.5 |
| slope | 1.9 -> 2.3 | 3.4 -> 2.8 | same | 9.0 -> 4.8 | 22.2 -> 11.7 |
| lab_strafe | 7.1 -> 2.0 | 6.3 -> 5.8 | 1.80 / 0.90 -> 2.10 / 0.90 | 21.4 -> 18.4 | 53.9 -> 25.3 |
| lab_aim_walk | 6.9 -> 1.6 | 4.8 -> 3.1 | 1.91 / 0.36 -> 2.09 / 0.82 | 10.0 -> 17.3 | 21.7 -> 28.3 |
| lab_turn90 (run) | 0.1 -> 1.8 | 6.7 -> 6.0 | 2.77 / 1.23 -> 2.87 / 1.13 | 19.4 -> 24.9 | 31.6 -> 29.4 |
| lab_turn180 (run) | 4.2 -> 4.4 | 11.1 -> 3.7 | 2.63 / 1.18 -> 2.63 / 1.97 | 12.4 -> 20.2 | 22.9 -> 34.6 |
| lab_backpedal | 1.4 -> 2.9 | 4.2 -> 5.2 | 2.29 / 1.43 -> 1.57 / 1.00 | 8.7 -> 7.8 | 25.6 -> 18.7 |

The aimed back-walk's flips (`loco_back_masculinity_001`, `VIBE_GAIT_TRACE=aim_walk`): the clip ends 0.5 s after where the
search enters it, so every 0.4 s the end forces a jump - to the same step mirrored (4.77 s, then 5.30 -> 4.77 again): a
one-step loop, as LaFAN1's short run piece above. Forced by the end of the clip, not chosen: a longer or loop-closed
back-walk in the backbone is the cure.

IN THE GAME (the animation lab, `tools/anim/animlab.sh <shot> all BUILD=<name>`, two runs; build/trshot/gait2_lab_round1/
on 109e5641's data, gait2_lab_round2/ on 9e489dd8's): slide cm/s, hips p2p cm, switches / flips a s, pop cm -

| scenario | main d17a7e77 (animlab.md) | gait2 on 109e5641 | gait2 on 9e489dd8 |
|---|---|---|---|
| walk | 0.6, 3.1, 2.34 / 2.01, 7.6 | 0.7, 3.0, 2.34 / 2.17, 6.2 | 0.6, 3.9, 1.50 / 1.00, 7.5 |
| run | 0.8, 2.1, 3.01 / 2.67, 13.1 | 0.5, 2.3, 3.01 / 2.84, 13.9 | 1.8, 3.3, 1.67 / 1.00, 18.5 |
| strafe | **39.4, 30.8**, 3.31 / 2.20, 21.3 | **1.4, 7.2**, 3.51 / 2.90, 12.9 | **7.6, 8.0**, 2.90 / 1.90, 14.9 (main 9e489dd8: 46) |
| turn90 | 1.0, 6.5, 3.70 / 2.16, 15.5 | 7.7, 5.7, 4.11 / 1.95, 18.5 | 1.1, 4.4, 2.98 / 1.54, 18.4 |
| turn180 | 2.3, 8.1, 3.69 / 2.24, 18.0 | 6.4, 5.0, 4.09 / 2.51, 19.6 | **20.7 (one frame 11.5 m/s)**, 5.2, 3.16 / 1.71, 18.5 |
| backpedal | 1.2, 5.2, 1.58 / 0.86, 15.7 | 1.9, 4.8, 2.43 / 1.86, 9.7 | **14.4**, 5.3, 2.58 / 2.00, 7.9 |
| aim_walk | 5.1, 6.5, 2.55 / 0.73, 9.9 | 6.6, 5.8, 2.36 / 0.82, 17.6 | 3.5, 4.1, 2.82 / 1.55, 16.9 (main 9e489dd8: 2.82 / 1.36) |
| ramp10 | 2.0, 6.2, 2.93 / 2.74, 15.8 | 9.0, 5.1, 2.93 / 2.56, 14.8 | 7.7, 5.9, 1.95 / 0.98, 14.6 (main 9e489dd8: 11.3) |
| ramp20 | 12.2, 11.1, 3.02 / 2.55, 19.9 | 6.2, 6.3, 3.02 / 2.62, 14.1 | 22.3, 6.8, 2.62 / 1.74, 27.2 |
| stairs | 2.7, 8.8, 3.09 / 2.42, 18.4 | 16.2, 7.1, 3.03 / 2.36, 14.1 | 10.7, 8.8, 2.25 / 1.24, 18.4 |

Running sideways is fixed in the game too (the body runs where it goes). Worse in the game and not in the offline harness:
the run's turn about (one frame at 11.5 m/s - a foot let go far from its place) and the back-pedal (not aiming, S now
turns the body about and runs toward the camera: the turn's first steps slide), the ramps and stairs (not in the harness).
Not dug into: two runs were all this round had.

MotionBricks: 0 % of the frames in every scenario before and after (the selective policy gives plain locomotion, flat or
on an 8-degree slope, to the matcher - `mbricks_policy.h`; only the lab's 20-degree ramp and stairs reach it).

What was found, in plain words, and what was done:

1. **The legs' IK stopped dead at full length, and the held foot drove it there at every step** (the knee snap). The foot
   lock holds the ankle where it was set down until the capture says the foot is up - but the capture's ankle rolls
   forward over the toes for the last 0.1 s of that (the push-off), so the held foot fell up to 15 cm behind the pose's,
   the leg was pulled to the IK's stop (0.998 of its length, straight) for the whole stance, and when the hold let go the
   knee caught up with the capture's bend in a frame or two: 17 - 19 degrees in one frame at every step of a walk, 30 at a
   sprint. Since c23fe74c straightened the knees by 8 degrees there was no slack left for it. Now the IK is SOFT over the
   last 2 % of the leg (`AnimTuning::leg_soft` 0.02, `fit_limb(..., soft)`): turn pops about halved (walk 18.8 -> 11.6,
   run 18 -> 10, slope 16.6 -> 10.3), slide unchanged, the carrying knee 2 degrees more bent (16.3 -> 18.4 at the walk; 0.03
   halves the pops further but costs 4). Tried and dropped: letting the hold go as the heel rises (no gain - the
   capture's ankle hardly rises before the flag goes), capping the held foot's lag at 4 - 7 cm (slide 1.2 -> 6 cm/s).
2. **The prediction did not match the controller at slow paces.** game/player.cpp pushes a wish under stop_speed (2.5 m/s:
   the 1.8 m/s walk, every aimed walk) as hard as stop_speed would; trajectory.cpp did not, so an aimed walk's start was
   predicted three times slower than it ran and the search chased it. Now the same push (`TrajectoryInput::slow_push`):
   aimed walk switches 0.83 -> 0.50 a second, hips 6.5 -> 3.9 cm, slide 3.8 -> 2.2.
3. **Facing the view, plain walking was a strafe** (`third_person_strafe` on by default since it came): the body always
   faced the crosshair, so walking anywhere but ahead played sideways and backward captures warped up to 83 degrees, and
   the mouse's jitter went into the hips and the predicted turn. Now the body TURNS TO ITS TRAVEL unless the right mouse
   is held or a shot was fired in the last 1.5 s (tps.cpp; `third_person_strafe` off by default - settings version 4
   drops the old saved value once; on in the menu: as before). The prediction turns the facing toward the predicted travel
   by tps.cpp's own spring and the wish with the view's (smoothed) turn, not the body's (`CharacterAnimationInput::
   face_travel`, `view_yaw_rate`). Running sideways (the lab's strafe): slide 22.7 -> 3.2 cm/s, hips 25 -> 6.5 cm peak to
   peak, pop 25.5 -> 15.1 cm; a quarter turn at a run 16.2 -> 2.2 cm/s.
4. **The human pace and soft sync** (`src/anim/pace_sync.h`; the request follows the keys by a spring - 0.40 s to the full
   pace, 0.35 s to a stop, turned at most 7 rad/s - and the drawn root follows the capsule at 30 % of its speed, never more
   than 15 cm away): built, wired into player_body.cpp behind the setting `tps_pace` (+ `tps_pace_start / _stop / _turn`),
   and measured WORSE on this database: the walking strafe slid 2.6 -> 18 cm/s and popped 9 -> 26 cm, the aimed walk 2.2 ->
   11 cm/s, the walking turn about 4.9 -> 9.7, the lab's turn about popped 21 -> 28 cm (`--pace`; the request alone,
   `--pace --nosync`, and faster springs were no better). LaFAN1 has no start, stop or turn takes tagged as such, so a
   slower request finds no better clip, and the root's offset makes the warps work harder. OFF by default; worth a new
   try on a database with real starts and stops.
5. **Mirror flips at the run are the data**: `lafan_run2_s1_p11` is one stride long; at its end the matcher must jump, and
   the best continuation is the same stride mirrored - a one-stride mirrored loop, 2.5 jumps a second, each inertialised.
   A mirror penalty in the search (`keep` lowered for a mirrored best, tried at 0.6 and 0.4) changed nothing, because the
   jumps are forced by the end of the piece, not chosen; removed again. The sprint's 3.75 jumps a second are the same
   (two generated `hy_sprint` pieces). Longer straight pieces in the cook are the cure (not done here).
6. **Foot-lock heuristics** (step 5 of the request): without the pivot hold (`pivot_break` 0) the lab's run turn-about
   slides 3.2 -> 5.0 cm/s; without recovery steps the lab's strafe slides 3.2 -> 14.4; without the warp-rate release
   (`lock_max_warp_rate` 100) strafes slide less (3.2 -> 0.8) but the run turn-about more (3.2 -> 6.1); without touchdown
   little changes. None is clearly dead weight: all kept.

On the SHIPPED set (soldier.qanim, the fallback without LaFAN - what CI's tests load) the same changes: running sideways
45 -> 0 cm/s, the lab's strafe 10 -> 3.4, the turn about at a run 6.2 -> 1.9, the slope's and the sprint's turn pops
33 -> 25 and 32 -> 25; the walk picks another clip once the prediction has the slow-pace push (turn pop 13 -> 25 degrees,
the knee 29 -> 15 - that clip stands straighter), and the walking turn about pivots on a planted foot (17 cm/s, open).

Pictures (12 frames over the worst second, side over top): `build/trshot/gait2_before_<scenario>.png` (d17a7e77's
behaviour: `--strafe --nopush --tune.leg_soft=0`) and `gait2_after_<scenario>.png`. Tests `[gait]` (tests/anim/test_gait.cpp):
the pace spring and soft sync's own bounds, the prediction's pace / facing / push, and on the shipped set: no MotionBricks
on plain ground, guards on pops and slide in every scenario, running sideways not sidestepping, soft legs taking the snap
out without bending the knees.

Open: the walking turn about (the travel reverses under a planted foot: no turn takes to match); the run's and sprint's
one-stride pieces (above). (The ramps and stairs: in the harness since round 2, below.)

## Motion, round 2 (2026-12-12, agent "gait3")

The lab on 9e489dd8's data after b5754cf8 measured a run's turn about at 20.7 cm/s planted slide (one frame 11.5 m/s), the
back-pedal 14.4, the 20-degree ramp 22.3, the stairs 10.7, and the 1.78 m/s walk playing a run slowly; the offline harness
showed none of it. Now it runs EVERY lab scenario on the lab's own floor (`Scenario::lab_floor`: game/animlab_layout.h's
boxes are the capsule's world - the stairs by the controller's step-up -, its sloping pads floors as game_loop.cpp makes them,
the feet drawn from the eye's step-smoothed height, the animator's ground `floor_at`; from the scenario's spot and yaw), with
the lab's input as the lab gives it (the stick AND the keys over 5 % - `Keys::stick`), and `VIBE_GAIT_TRACE` also prints each
foot's planted slide this frame and the last search's best (frames left in its piece). In the game:
`VIBE_ANIMLAB_SLIDE_LOG=<cm/s>` logs every planted foot that slides faster than that in one frame, with the animator's state.

1. **A controller's stick was read as the keys' full pace.** player_body.cpp built the animation's wish (`desired_velocity`)
   from the four keys only - window.cpp sets them from the stick over 35 % (the lab from 5 %) - normalised to the FULL pace:
   the stick pushed half way walks the capsule at 1.8 m/s and the animation was asked for a 4 m/s run, so a run was played
   slowly (the lab's walk: `loco_run_normal_005`). Now the wish is the keys OR the stick, as far as it is pushed
   (`pace_wish`). tps.cpp's `moving` (does the body turn to its travel) also counts the stick now, for a push under 35 %.
   Offline (`--stickbug` = b5754cf8): the lab's walk plays `loco_walk_normal_017` (was the run).
2. **The ramps: feet let go while the legs' warp swings.** At the worst frames the clip has the foot down and the lock is off -
   released because the orientation warp swung faster than `lock_max_warp_rate` (6 rad/s) at the crest and through the turn,
   so the planted foot slid with the pose (5 - 7 m/s for a frame or two). For the player 12 rad/s (`anim/player_tuning.h`):
   ramp 10 8.7 -> 3.2, ramp 20 7.6 -> 2.1, the lab's strafe 2.0 -> 1.2, the running strafe 9.4 -> 4.9 cm/s; the stairs one
   frame of 745. 100 (never) slid a little less but popped more; the NPC world keeps 6 (not measured).
3. **The walk band.** The clean walks top out near 1.4 m/s: the player's request between 1.4 and 2.0 m/s is asked for at about
   1.46 m/s (`MatcherParams::walk_hold_lo / hi`, not while aiming - `anim/player_tuning.h`), the rate / stride warps play it at
   the real speed (1.8 m/s: rate 1.29 of 1.5). The walk: slide 1.6 -> 0.3 cm/s, flips 0.17 -> 0, the slope 2.3 -> 1.3; pops a
   little up (walk 7.1 -> 9.0 cm, turn 13 -> 17 degrees), a walk's start and stop slides more (0.4 -> 1.2 cm/s). Raising the
   default walk pace instead was not tried: a gameplay change.
4. **Short pieces' mirror loops.** The aimed back-walk's loop is not forced by a piece's end: the trace shows the piece 40
   frames from its end at the jump, 31 of them its tail - the performer slows there, the path no longer fits and the same step
   mirrored fits better. A "don't land fewer than N frames before the piece's tail" rule (`MotionQuery::min_left`,
   `MatcherParams::min_entry_left`, `--mp.min_entry_left=<s>`): 0.35 s ends that loop (aimed walk flips 1.0 -> 0) and halves
   the 20-degree ramp, but a quarter turn at a run slid 1.8 -> 11 cm/s and the fallback set's ramp 18 -> 24; 0.2 - 0.5 all
   mixed. Kept, OFF by default. The cure is in the data (the back-walk's tail trimmed or loop-closed).
5. **A plant-pivot for the turn about** was not built: the back-pedal is a turn and a walk at 1.1 cm/s offline.
6. **The shipped fallback's turn pop (13 -> 25 degrees, round 1)** is gone on 9e489dd8's soldier.qanim (the walk plays the
   clean `loco_walk_normal_007`, 12.8 degrees with or without the slow-pace push). Its walking turn about with the walk band:
   3.5 -> 11.7 cm/s (open: the fallback set only).

Offline, LaFAN1 cook v3 on 9e489dd8 (b5754cf8 = `--stickbug --noplayer`), planted slide cm/s / pop cm / turn pop degrees:

| scenario | b5754cf8 | gait3 |
|---|---|---|
| walk 1.8 (keys) | 1.6 / 7.1 / 13.4 | 0.3 / 9.0 / 16.6 |
| walk start + stop | 0.4 / 6.3 / 12.0 | 1.2 / 9.1 / 19.0 |
| turn about walking | 1.9 / 11.0 / 17.0 | 0.8 / 13.2 / 18.3 |
| strafe run (keys) | 9.4 / 15.1 / 23.2 | 4.9 / 15.1 / 23.2 |
| slope 8 deg | 2.3 / 4.8 / 11.7 | 1.3 / 6.7 / 11.5 |
| lab_walk (stick 45 %) | 0.0 / 4.6 / 12.6 (a slowed run) | 0.4 / 9.0 / 16.6 (a walk) |
| lab_turn180 | 4.4 / 20.2 / 34.6 | 4.4 / 20.2 / 32.8 |
| lab_strafe | 2.0 / 18.4 / 25.3 | 1.2 / 18.4 / 25.3 |
| lab_backpedal | 0.7 / 11.0 / 22.3 | 1.1 / 11.2 / 20.4 |
| lab_ramp10 | 8.7 / 14.6 / 34.8 | 3.2 / 17.8 / 34.8 |
| lab_ramp20 | 7.6 / 16.3 / 36.7 | 2.1 / 16.3 / 36.7 |
| lab_stairs (MotionBricks 50 %) | 11.3 / 21.7 / 30.1 | 7.3 / 16.8 / 30.1 |

IN THE GAME, the animation lab (`tools/anim/animlab.sh <shot> all BUILD=<name>`), main b5754cf8 against gait3 - planted slide
cm/s (worst frame), hips p2p cm, switches / flips a second, pop cm:

| scenario | main b5754cf8 | gait3 |
|---|---|---|
| walk | 0.6 (2), 3.9, 1.50 / 1.00, 7.5 - plays `loco_run_normal_005` | 2.7 (430), 3.6, 1.34 / 0.50, 10.8 - plays `loco_walk_normal_014` |
| run | 1.8 (97), 3.3, 1.67 / 1.00, 18.5 | 1.8 (100), 3.3, 1.67 / 1.00, 18.6 |
| sprint | 2.0 (88), 3.3, 3.68 / 1.34, 16.5 | the same |
| start_stop | 3.2 (333), 3.6, 2.00 / 1.27, 18.4 | 4.2 (333), 4.6, 2.00 / 1.07, 18.4 |
| turn90 | 1.1 (33), 4.4, 2.98 / 1.54, 18.4 | 2.6 (327), 4.4, 2.98 / 1.44, 16.8 |
| turn180 | 20.7 (1154), 5.2, 3.16 / 1.71, 18.5 | the same |
| strafe | 7.6 (437), 8.0, 2.90 / 1.90, 14.9 | 6.1 (437), 8.0, 2.90 / 1.90, 14.9 |
| backpedal | **14.4** (333), 5.3, 2.58 / 2.00, 7.9 | **0.9** (11), 4.9, 2.15 / 1.15, 10.8 |
| aim_walk | 3.5 (471), 4.1, 2.82 / 1.55, 16.9 | 2.9 (226), 4.1, 2.82 / 1.55, 16.9 |
| aim_sweep, aim_sweep_walk, shoot | 2.9 / 2.3 / 1.4 | the same |
| ramp10 | **7.7** (355), 5.9, 1.95 / 0.98, 14.6 | **1.4** (30), 5.9, 1.95 / 0.91, 14.6 |
| ramp20 | 22.3 (626), 6.8, 2.62 / 1.74, 27.2 | 20.6 (626), 6.8, 2.62 / 1.68, 23.2 |
| stairs (MotionBricks 52 %) | **10.7** (430), 8.8, 2.25 / 1.24, 18.4 | **4.3** (328), 8.1, 2.25 / 0.90, 18.4 |

What the lab's slide log (`VIBE_ANIMLAB_SLIDE_LOG=300`) says of what is left:
- the run's turn about (20.7, unchanged): at 2.47 - 2.52 s, the body round, the matcher plays a turning run
  (`lafan_run2_s1_p44`) at 2.1 m/s under a body going 4.1 (rate 1.49, stride 1.61 - both at their limits); the held foot falls
  17 cm behind, past the hold's limit at that pace, is let go with the clip's contact still down and slides 8 - 11.5 m/s for
  four frames. Not reproduced offline (4.4 there): open. A plant-pivot turn (plant, turn, go) is the cure; not built.
- the 20-degree ramp (20.6): the whole of it is the stop at the end, at the ramp's foot (`StartStop_FR` mirrored, speed 1.6 ->
  0.6, the held foot 34 cm behind and let go) - not the ramp. Open.
- the walk (2.7): its start (`Neutral_FR`, the inertialiser's offset 10, one frame of 430). It plays a walk now; before, a run
  at 1.8 m/s that slid less on paper.
- (each scenario's first frame logs a huge "slide": the lab's jump to the scenario's spot; the report leaves it out.)

Strips: `build/trshot/gait3_before_<scenario>.png` / `gait3_after_<scenario>.png` (offline); the lab's: `build/trshot/
gait3_lab_main/` and `gait3_lab_after/`. Tests `[gait]`: a stick pushed half way walks (not a run), the walk band's mapping
(monotone, no jump, off when aiming), MotionBricks only on the stairs, guards over every lab scenario.

## Motion, round 4 (2026-12-12, agent "gait4"; offline only - the lab was paused)

1. **The mirror loops were the cook's path features, not the performers.** The trace of the aimed back-walk's loop: the piece
   40 frames from its end, the jump chosen (not forced: current cost 6.7 against 3.3). A frame's path features look a second
   ahead and, within the last second of a piece, stopped at its last frame - as if the performer stopped there - so playing
   on into it the request "go on" fitted less and less, and the same step mirrored half a stride back won. Now
   `extend_end_futures` (offline/motion_build.h, run by `append_to_asset` - the backbone and LaFAN1 cooks) writes the last
   second's path of every steady locomotion piece (not idle, transition, jump, action, short take; median pace over 0.6 m/s)
   again, going on beyond the end at the pace and the way it ends with (the root path rebuilt from the frames' own
   velocities and turn rates). LaFAN1 cook version 4 (the game cooks again at its next start). Trimming the pieces' slowing
   tails was tried first: it found none on these pieces (they do not slow - their FEATURES did) and made the run's turn about
   worse (4.4 -> 13.4 cm/s) by cutting run ends; removed. Aimed walk forward / back: mirror flips 1.0 -> 0.17 a second,
   switches 1.5 -> 0.83, pop 14.4 -> 9.1 cm, turn pop 37.9 -> 14.6 degrees; the lab's aimed walk flips 0.82 -> 0.45, its run
   turn about 4.4 -> 2.0 cm/s.
2. **The plant pivot of a turn about** (`AnimTuning::turn_pivot_time / _angle / _speed`; `pivot_yaw_rate`): the travel or the
   wish more than 120 degrees off the facing at over 1 m/s, with the body turning to its travel (`face_travel` - never while
   aiming), holds the search off (the path-only fallback jumped every 0.05 - 0.1 s through a reversal, each jump a blend of 5 -
   7, and the held feet let go - the trace of the lab's 11.5 m/s frame shows this) and the planted foot as a pivot (held
   through any warp, let go far behind it steps), and the search re-enters after it. ON for the player with the LaFAN1 set, 0.15 s
   (`anim/player_tuning.h`; NPCs, and the shipped set alone - there it made the turn about worse, 0.6 -> 2.7 cm/s - keep 0). In the lab: the run's turn about 4.8 -> 1.1 cm/s, worst frame 449 -> 37 (main
   had 20.7, worst 1154: the 11.5 m/s frame is gone), the 20-degree ramp (its turn at the foot) 19.2 -> 2.9, worst 626 -> 252
   (the 34 cm lag); costs: the strafe 3.9 -> 6.7, back-pedal 1.7 -> 2.7, the stairs' pop 18 -> 34 cm. Offline the same shape
   (run turn about 2.0 -> 0.1; strafe 1.2 -> 3.6; stairs pop 17 -> 35); 0.2 - 0.3 s and 150 degrees no better. A pivot taken from
   capture (the backbone's 180 - 230-degree walking turns as a played transition) is the next step.
3. **Distance-matched stops** (`AnimTuning::stop_match`, `stop_match_end`, `stop_match_reach`): the keys let go, the stop the
   clip playing has ahead is played by the way left - the frame whose travel to its standstill is the controller's travel to
   its own (its friction stepped as game/player.cpp steps it); a stop with up to 1.2 m more way is skipped into (a blended
   jump); no search on the way. Measured MIXED, so OFF by default: in the lab (over the pivot) the start / stop 4.7 -> 2.9
   cm/s and the strafe 6.7 -> 2.7, but the aimed walk 2.8 -> 4.1 (worst 226 -> 471) and the ramp 2.9 -> 9.9; offline the
   run's start / stop 3.0 -> 1.1 but the lab's start / stop 2.6 -> 3.3, pops up 4 - 5 cm. The
   controller stops in a third of a second, the captured stops take a metre: most of a stop is skipped. (The 20-degree ramp's
   34 cm lag is the turn at its foot, not a stop: the pivot took it, see 2.)

Offline, LaFAN1 cook v3 (main 1fbf1101) against v4 - the cook alone, the pivot off; planted slide cm/s (worst), switches / flips a s, pop cm,
turn pop degrees:

| scenario | main | gait4 |
|---|---|---|
| walk | 0.3 (5), 1.17 / 0, 9.0, 16.6 | the same |
| sprint | 0.0, 3.75 / 1.25, 12.1, 22.9 | 0.0, 3.75 / 1.25, 12.8, 24.9 |
| turn about walking | 0.8 (30), 2.25 / 0.75, 13.2, 18.3 | 1.2 (38), 2.75 / 0.50, 13.2, 18.0 |
| strafe walk | 1.4 (190), 1.50 / 0.67, 8.4, 15.0 | 1.1 (231), 1.83 / 0.67, 10.6, 15.6 |
| aimed walk fwd / back | 1.3 (25), 1.50 / **1.00**, 14.4, **37.9** | 1.4 (183), 0.83 / **0.17**, 9.1, **14.6** |
| lab_turn90 | 1.8 (65), 2.87 / 1.13, 24.9, 29.4 | 1.5 (63), 2.87 / 1.13, 25.0, 30.1 |
| lab_turn180 | **4.4 (159)**, 2.63 / 1.97, 20.2, 32.8 | **2.0 (62)**, 2.76 / 1.05, 21.1, 31.6 |
| lab_aim_walk | 1.6 (209), 2.09 / 0.82, 17.3, 28.3 | 1.1 (192), 1.91 / 0.45, 17.3, 28.3 |
| lab_aim_sweep_walk | 1.6 (25), 1.23 / 0.46, 9.2, 15.3 | 1.3 (20), 1.38 / 0.31, 9.8, 19.6 |
| lab_ramp10 / 20, stairs, start_stop, backpedal, strafe | as main (3.2 / 2.1 / 7.3, 2.6, 1.1, 1.2) | the same (stairs 7.2) |

The lab (main 3ab8e013 with gait3, against gait4 as shipped: cook v4 + the pivot; then + distance stops) - planted slide cm/s
(worst), flips a s, pop cm. Pictures: `build/trshot/gait4_lab/`.

| scenario | main | gait4 | + stop_match |
|---|---|---|---|
| turn180 | **20.7 (1154)**, 1.71, 18.5 | **1.1 (37)**, 1.71, 14.8 | 1.0 (22) |
| ramp20 | **20.6 (626)**, 1.68, 23.2 | **2.9 (252)**, 1.68, 14.7 | 9.9 (463) |
| strafe | 6.1 (437), 1.90, 14.9 | 6.7 (399), 1.20, 18.2 | 2.7 (399) |
| aim_walk | 2.9 (226), **1.55**, 16.9 | 2.8 (226), **1.18**, 16.9 | 4.1 (471) |
| start_stop | 4.2 (333), 1.07, 18.4 | 4.7 (333), 1.27, 18.4 | 2.9 (333) |
| backpedal | 0.9 (11), 1.15, 10.8 | 2.7 (306), 1.15, 8.6 | 2.4 (144) |
| turn90 | 2.6 (327), 1.44, 16.8 | 1.0 (33), 1.44, 18.4 | 2.7 (327) |
| stairs | 4.3 (328), 0.90, 18.4 | 3.0 (122), 1.07, **33.7** | 2.7 (152) |
| walk, run, sprint, shoot, ramp10 | 2.7, 1.8, 2.0, 1.4, 1.4 | the same (ramp10 1.6) | |

## Motion, round 5 (2026-12-12, agent "gait5"): the plant pivot only where it helps

The round-4 pivot fired wherever the travel was more than 120 degrees off the facing. Traced, its costs had three causes,
each now a condition of `lower_body`'s pivot (`AnimTuning::turn_pivot_*`):

1. **Stairs pop (18 -> 34 cm).** A pivot on the stairs held a foot on one tread while the body went on to the next, then
   let go. Now: level ground only (the ground 0.6 m around within `turn_pivot_flat` = 4 cm), never under MotionBricks
   (`in.base_override`). A pivot already running ends when the ground stops being level.
2. **Back-pedal, and starts (0.9 -> 2.7 cm/s).** Offline, the back-pedal's start (from rest, the body turning round as
   it sets off) pivoted. Now it has to be a reversal: the body's velocity eased over 0.3 s (`pivot_lag_v_`) at a pace,
   the way it goes or is asked to go more than `turn_pivot_angle` from it, and the body still going the old way. In the lab
   the back-pedal never pivots (the pivot log below shows none): its 2.7 cm/s is a clip switch at its walk-to-run change
   (a blend of 7.7), carried in from the scenarios before it - the same with the pivot off. A teleport (the lab puts the
   body at each spot) resets the eased velocity.
3. **Strafe (6.1 -> 6.7 cm/s).** The run strafe's reversal pivoted with both feet in the air, so there was nothing to
   pivot on. The run played on through the reversal, and the search that came back after it jumped (path-only fallback,
   blend 8.8) to a 1.6 m/s clip under a 4 m/s body, and the held foot dragged. Now a foot has to be down when it starts
   (`turn_pivot_air` false). Offline strafe 3.6 -> 1.2 cm/s, the same as with no pivot. In the lab 6.7 -> 5.3.

**The set-off the other way** (`turn_pivot_setoff`, off): a stop, a 0.4 s turn in place and a run back. The round-4 pivot
took it, and that was the 20-degree ramp's gain (its turn at the far end: 19.2 -> 4.7 cm/s in the lab, the 34 cm lag). It
is the same move on the stairs' top landing, where it cost 4.3 -> 6.1 cm/s and 18 -> 24 cm pop. Level ground within
1.2 m does not tell the two apart. Off, so nothing is worse than main. `VIBE_ANIM_TUNE=turn_pivot_setoff=1` turns it on.

(2026-12-14, agent "ramppivot") **ON NOW.** The stairs' cost was mostly the meter (`anim/gait_metrics.h FootSlide`): a foot
swinging over the next tread up read as UNDER its ground, which reset its "lowest" and counted the step's travel as a
planted slide. Now a foot more than kPlantBand under the ground read for it is neither planted nor a new lowest, and a frame
pair counts only if the ground under the foot is the same at both ends (within 5 cm). Re-measured in the lab (AMD PC, the
same build, `VIBE_ANIM_TUNE=turn_pivot_setoff=0 / 1`), planted slide cm/s (worst), pop cm:

| scenario | setoff off | setoff on |
|---|---|---|
| ramp20 | **21.3 (625)**, 22.4 | **2.5 (52)**, 15.8 |
| ramp10 | 8.3 (313), 19.8 | 7.3 (239), 20.1 |
| stairs | 11.3 (452), 31.2 | 11.5 (452), 23.1 |
| turn180, turn90, start_stop, backpedal, strafe, walk, run | 1.1, 0.9, 2.4, 1.5, 2.9, 1.2, 2.9 | the same |

So the default is on. The stairs' 11 cm/s is the same either way (its worst, 452, is a start up the flight - open).
Unit test `[animlab]`: a foot stepping over a stair edge is not a planted slide, one dragged up a ramp is.

Not done: **the captured pivot** (the clean set's 180 - 230-degree walking turns as the pivot's motion instead of a held
search). **Duration** 0.15 s stays: 0.2 - 0.3 s move single fallback switches around and help one scenario while hurting
another.

The lab (`VIBE_ANIMLAB_SLIDE_LOG` now also logs each pivot start), main = gait3's lab run, gait4 = round 4 as shipped,
gait5 = as shipped, gait5 + setoff = `turn_pivot_setoff` on. Planted slide cm/s (worst), pop cm. Pictures:
`build/trshot/gait5_lab/`.

| scenario | main | gait4 | gait5 | gait5 + setoff |
|---|---|---|---|---|
| turn180 | 20.7 (1154), 18.5 | 1.1 (37), 14.8 | **1.1 (37), 14.8** | 1.1 (37) |
| turn90 | 2.6 (327), 16.8 | 1.0 (33), 18.4 | 1.0 (33), 18.4 | 1.0 (33) |
| strafe | 6.1 (437), 14.9 | 6.7 (399), 18.2 | **5.3 (280), 14.4** | 5.3 (280) |
| stairs | 4.3 (328), 18.4 | 3.0 (122), **33.7** | **4.3 (328), 18.4** | 6.1 (328), 24.2 |
| ramp20 | 20.6 (626), 23.2 | 2.9 (252), 14.7 | 19.2 (626), 19.0 | **4.7 (274)**, 23.2 |
| ramp10 | 1.4 (30), 14.6 | 1.6 (30), 16.0 | 1.4 (30), 15.5 | 1.6 (30), 16.0 |
| backpedal | 0.9 (11), 10.8 | 2.7 (306), 8.6 | 2.7 (306), 8.6 | 2.7 (306) |
| start_stop | 4.2 (333), 18.4 | 4.7 (333), 18.4 | 4.7 (333), 18.4 | 4.7 (333) |
| aim_walk (flips /s) | 2.9, 1.55 | 2.8, 1.18 | 2.8, 1.18 | 2.8, 1.18 |
| walk, run, sprint, shoot | 2.7, 1.8, 2.0, 1.4 | the same | the same | the same |

Offline (cook v4, the LaFAN1 set): lab_turn180 0.1 cm/s (pivot off: 2.0), lab_strafe 1.2, lab_backpedal 1.1, lab_stairs
7.2 / pop 16.8 - each the same as with the pivot off, except the turn about. Test `[gait]`: the pivot keeps off starts,
stairs and slopes (back-pedal, stairs, ramp: no worse slide or pop than with it off).

## Motion, round 6 (2026-12-12, agent "gait6"): the run's stance, and what the set-off pivot really costs

**Looked at by eye** (the lab's new behind and over-the-shoulder strips). From behind, the run puts its feet on one line,
one crossing in front of the other: a run on a tightrope. The walk stands wide (18 cm) and does not cross. Over the
shoulder, the run's chest rolls a few degrees from step to step (one frame in six leans right). The walk's two-handed carry
keeps the rifle low and steady, with no arm swing and no head bob to speak of. The harness now measures what the eye saw
(`gait_meter.h`: each planted foot's side offset from the hips, the step width, and the share of planted frames on the
wrong side - `vibe_animgait motion` prints it under each scenario). The captured runs set the feet 2 cm either side of
the hips (width 3.3 - 3.8 cm) and crossed in 9 - 18 % of the planted frames; with the leg IK off, 5 cm and 14 %, so the
clips themselves are narrow and the IK narrows them a little more.

**The run's stance width** (`AnimTuning::step_half_min`, on for the player with the LaFAN1 set: 6 cm, `anim/player_tuning.h`).
Each foot is kept at least that far out from the hips' line of travel, on its own side. It fades in from 2.2 m/s (full at
3), so the walk keeps its own stance, and it fades out while the body turns fast. Each foot's offset is set in its swing
and kept from touchdown to lift-off, and it is used on level ground only. Offline (LaFAN1): run width 3.8 -> 11.8 cm,
crossed 9 -> 0 %; lab_run 3.3 -> 11.8 cm, 18 -> 0 %; slide equal or lower in every scenario. Costs it had before its
gates: from 1.5 m/s the walking turn about slid 1.2 -> 3.5 cm/s (the sideways way swings with the turn); on the 10-degree
ramp 1.4 -> 2.1 in the lab. On the shipped set alone its ramp's stop slid 18 -> 32 cm/s, so it is off there, like the
pivot.

**Item 1, the set-off pivot vs the stairs landing.** There is no landing to tell apart. The stairs scenario runs 4 s at
4 m/s, over the whole stairs and onto the level floor past them, and its set-off pivot fires there (no riser within 1.2 m
for 1.5 s - a riser check, ground-height jumps of 8 cm or more between samples 0.1 m apart, found none). It is the same
move on the same ground as the ramp's. Its cost shows 4 s later, at the stop after the walk back over the stairs (offline
7.2 -> 8.6 cm/s: a free foot dragged into the idle). A stairs test cannot separate them, so `turn_pivot_setoff` stays off.
I also tried a step for a free planted foot instead of the release spring's drag (standing): no change in any number. The
meter counts a step on the ground as slide, and the frames are unchanged.

**Item 2, the back-pedal's walk-to-run switch.** In the lab it is one frame, 306 cm/s at 3.33 s: the switch into the run
clip (a blend of 7.7) while the right foot is held 15 cm off its place. Offline the back-pedal does not reach it (1.1
cm/s), and in the lab it depends on the state carried in from the scenarios before it. Not changed.

**Item 3, the captured pivot.** Not built. The clean set has three normal walking turn-arounds a side (180 - 230 degrees, at
1.0 - 1.15 m/s; three more are excluded as bent). The pivot is needed at a run (3.5 - 4 m/s), where these would be warped
to more than three times their pace. The held search already takes the run's turn about to 1.1 cm/s in the lab.

The lab (main = b5611138, gait5 as shipped; gait6 = the stance width on): planted slide cm/s (worst). Pictures:
`build/trshot/gait6_lab/` (`gait6_main_*` before, `gait6_c_*` after; the `_behind` strips show the stance).

| scenario | main | gait6 |
|---|---|---|
| run | 1.8 (100) | 1.7 (100) |
| sprint | 2.0 (88) | 1.4 (88) |
| strafe | 5.3 (280), pop 14.4 | 4.9 (280), pop 16.4 |
| turn90 / turn180 | 1.0 / 1.1 | 0.9 / 1.0 |
| backpedal | 2.7 (306) | 2.6 (306) |
| ramp10 | 1.4 (30), pop 15.5 | 1.3 (25), pop 17.9 |
| ramp20 / stairs | 19.2 / 4.3 | 19.1 / 4.2 |
| start_stop | 4.7 | 4.8 |
| walk, aim_walk, aim_sweep(_walk), shoot | 2.7, 2.8, 3.2, 2.4, 1.4 | the same |

By eye (`gait6_c_run_behind`): the planted foot sits about 6 cm further out, a few pixels at the behind camera's 3.2 m.
The feet no longer cross, but the knees still come together under the body, so the run reads only a little less narrow.
The roll of the chest over the shoulder is unchanged.

## Motion, round 7 (2026-12-13, agent "gait7"): the run from behind - data or pipeline

**Measured at each stage** (`gait_meter.h`, now also at a run: the side distance between the hip joints, the knees and the
ankles, and the chest's roll; `VIBE_GAIT_STRIP_BEHIND=1` draws the harness strips' skeleton from behind). The cooked LaFAN1
run with every layer of ours off (no IK, no foot lock, no width) has its knees as far apart as its hip joints: 21.6 cm
against 21.7, never closer than 17. The ankles are 12 cm apart. The retarget copies rotations onto our own skeleton, whose
hip joints sit a normal 21.7 cm apart, so it pulls nothing in. `knee_unbend` straightens a knee in its own plane and does
not change the spacing. Our leg IK narrows the knees by about 2 cm (21.6 -> 19.5); the stance width puts them back. So in
the joints the knees do not meet. Seen from behind, the clip's stance leg slants in so the planted foot lands near the
middle line, and its swing foot curls in as it comes through. With the trouser legs' width, that reads as legs together.

**Widened at the hips:** the run's stance half-width goes from 6 to 7.5 cm (`anim/player_tuning.h`). The thigh abducts
through the IK. Offline: feet 15 cm apart, knees 22.4 cm (about hip width), no crossings, slide and pop unchanged. A knee
pole turned out as well (tried at 0.2 and 0.4 of its forward) put the knees 30 - 36 cm apart and kinked the swinging knee
outward, so it reads bow-legged; not kept. 10 cm (feet 20 cm apart) moved the planted foot only 5 px further out from the
behind camera and raised two pops (ramp10 19.1 -> 25.2 cm, strafe 17.8 -> 20.2), so 7.5 cm was picked.

**By eye** (behind strips, `build/trshot/gait7_lab/`: `gait6_c_run_behind.png` before, `gait7_w75_run_behind.png` after,
`gait7_w10_run_behind.png` for comparison; the skeletons from behind `sk_raw_*`, `sk_now_*`, `sk_w75_*`). The legs now
stand about vertical under the hip joints, with the planted foot about 8 cm out from the middle line. What still reads as
"together" is the trouser legs touching from the crotch to the knee. Foot placement cannot change that; a slimmer leg
mesh or the hip joints set wider in the skeleton would.

**The chest's roll at a run:** 5.8 degrees peak to peak (sd 1.6), the same with our lean, IK and width off - it is the
capture's. Calming it would mean a counter-roll in the upper body (the aim layers' ground); not done.

The lab (main = 70bf5e58 with gait6 at 6 cm; gait7 = 7.5 cm): planted slide cm/s (worst), pop cm.

| scenario | main | gait7 |
|---|---|---|
| run / sprint | 1.7 / 1.4 | 1.9 / 2.1 |
| strafe | 4.9 (280), pop 16.4 | 4.9 (280), pop 17.8 |
| turn90 / turn180 | 0.9 / 1.0 | 0.9 / 1.2 |
| ramp10 | 1.3 (25), pop 17.9 | 1.3 (23), pop 19.1 |
| stairs | 4.2 (328) | 3.4 (142) |
| ramp20, backpedal, start_stop | 19.1, 2.6, 4.8 | 19.0, 2.7, 4.7 |
| walk, aim_walk, aim sweeps, shoot | 2.7, 2.8, 3.2, 2.4, 1.4 | the same |

## Motion, round 8 (2026-12-14, agent "legs"): the legs-together look is the mesh's - the thigh gap

The player's bodies, measured on the files (hip joints; the gap between the thighs as seen from behind at 2 and 8 cm below
the crotch, mid-thigh, 6 cm above the knee; legs straight under the hips / a stride of +30 / -15 degrees):

| body | hips apart | legs straight | stride |
|---|---|---|---|
| soldier (player_mh 0), unchanged | 23.3 cm | 0.6 / 2.1 / 3.9 / 6.2 | 1.5 / 3.0 / 5.5 / 8.3 |
| hero (player_mh 1, the default), before | 18.7 cm | 0.0 / 0.4 / 2.5 / 3.6 | 0.5 / 1.7 / 3.7 / 5.2 |
| hero, after (THE THIGH GAP, k 0.2) | 18.7 cm | 0.8 / 3.7 / 5.5 / 4.8 | 1.8 / 4.9 / 6.1 / 5.8 |

The hero's joints are a normal man's (hip joint centres ~17 - 19 cm), so the skeleton is not widened (it would move every
animation); the inner thighs are drawn in at the cook (`tools/character/leg_fit.py`; docs/ARCHITECTURE.md "THE THIGH GAP").
Thigh width (front view, mid-thigh, in the trousers) 15.2 -> 13.7 cm. The gait numbers cannot change (no joint moved):
`vibe_animgait motion` lab_run: slide 0.0, hips 0.9 / 4.4 cm, pop 8.0 cm, step width 14.5 cm, knees 22.9 cm apart; the
lab's run on the AMD PC before and after the same (slide 0.8 cm/s, pop 13.0 cm). Pictures: `build/trshot/legs_crop_*.png`
(before left, after right, behind, enlarged), `legs_before_run_behind.png`, `legs_after_run_behind.png`.

## Leaning back (2026-12-13, agent "leanback")

The owner, third person: "often the character is almost falling backwards. Head is also slightly pointing up sometimes".
`vibe_animgait lean <asset> [scenario ...] [--tune.<x>=<v>]` runs the harness's third-person scenarios and measures every
frame (`anim/lean_measure.h`, each less the skeleton's rest): the trunk (hips -> neck against the vertical, + back), the
face against the horizontal and against the chest (+ up), the hips over the feet; `LEAN_TRACE=<scenario>` prints every frame
with its clip and time.

The leads, checked:

1. **The camera's pitch** - not it, seen from outside: `body_drive.h step` scales the aim's pitch by the aim's weight, so
   not aiming (and no shot for 1.5 s) the camera's pitch never reaches the body (test below). After a shot from the hip the
   body is on the aim for `kShotHold` and the upper body does follow the camera then - deliberate, left.
2. **The data - yes.** On the LaFAN1 cook the stand after a stop was `lafan_walk2_s1_id02`: walk2 s1's performer standing,
   looking up at something - the face 28 degrees up at worst against the horizontal (40 against the chest) on a trunk 5
   back, chosen for the stand after every walk's stop (lab_start_stop, start_stop). Other look-up idles: sprint1 s4 id05
   (13). A generated sprint stop (`hy_sprint_stop_s37`, 3.4 s) leans 14 degrees back over feet behind the hips.
3. **The stop's braking lean - yes.** The acceleration lean (`accel_lean`, `max_lean` 0.22) leaned the trunk back up to 12.6
   degrees braking, on top of a stop frame that already leans back.
4. The slope lean, the scene floor, `face_below_line` - not reached here (walking on the flat, not aiming).

The fixes:

- the cook (`offline/lafan.cpp lafan_upright`, cook version 5): a STANDING frame (under 0.5 m/s) with the face more than
  `kLafanFaceUpMax` (11 degrees) up is not a gait frame - out, as the bent-over ones. (Moving frames as well: 15 and 8 degrees
  cut 30 - 50 % of LaFAN's clips and the run turn about's plant pivot test failed - 869 cm/s worst slide.) `frame_posture`
  measures `face` from the head to the mid-eyes against the horizontal, less the rest's.
- `AnimTuning::max_lean_back` (0.05 rad): the acceleration lean takes the trunk back at most 3 degrees.
- `AnimTuning::trunk_back_max` (0.07 rad): on the ground the trunk (hips -> neck, against its rest) leans back at most 4
  degrees; past it it is turned forward at the base of the spine, the legs keeping theirs (any data, any layer before it).

| `lean`, worst (degrees) | trunk back before -> after | face up before -> after |
|---|---|---|
| LaFAN1 cook: lab_start_stop | 10.4 -> 4.3 | 28.4 -> 1.5 |
| start_stop / run_start_stop | 6.5 / 8.0 -> 4.0 / 4.2 | 2.2 / 13.6 -> -7.1 / -0.8 |
| turn180 (walking) | 0.9 -> 2.4 | 21.9 -> 10.7 |
| walk / run / sprint | unchanged (-1.7 / 0.4 / -10.2 - leaning forward) | unchanged |

(before = the v4 cook, `--tune.max_lean_back=0.22 --tune.trunk_back_max=-1`). Test `[lean]` (tests/anim/test_gait.cpp): on
the shipped set and on a LaFAN1 cook of version 5 in cache/anim, standing, walking, stopping and turning about, the trunk under
5 degrees back and the face under 12 up; the cook's rule; the camera's pitch not reaching the body unaimed.
Not verified in the game: the cook version 5 makes every machine cook again at its next start (seconds).

## For the other animation work

- **MotionBricks targets** (`mbricks_planner.cpp`, its prefix list `Neutral_ / Crouched_ / cmu_ / hy_`): with LaFAN on, the
  database's standing locomotion is `lafan_*` (and `hy_sprint*`), so that list finds only crouched and sprint windows - it
  needs `lafan_` added (and `kTagArmed` ranges skipped or used as aimed targets). Not changed here (another agent's file).
- **NPC motion-matching queries**: the feature schema, the weights and the tags are unchanged; one new tag, `kTagArmed`
  (excluded unless `in.aiming && in.held == HeldItem::Rifle`). A trajectory fed into the query works the same on both sets.
- Clip indices of the shipped asset are unchanged in the LaFAN set (LaFAN's are appended); code that plays clips by name
  or index is unaffected. A test that loads `soldier.qanim` tests the shipped set, never LaFAN.

## Open

- Transitions slide a little more than with the shipped set in the side-by-side script (aimed sidestep 0.30, a stop after
  a jump 0.29, the sprint's start 0.41 m/s): LaFAN's contacts through the strict rule leave fewer frames locked. Not dug into.
- Starts, stops and turns are not tagged `kTagTransition` (the takes are cut only into standing / moving pieces).
- The cook is not cancelled by closing the game in the middle of a background download beyond the next chunk (a cook in
  progress finishes its takes first, about a second).
- The tests' hold bounds are met by the shipped set; with LaFAN a few bodies are 1 - 4 degrees over (see Measured).
- Watched in the game once (one recording, `build/trshot/lafan_game_after.mp4`); the "before" recording ran into a fence
  and shows little (`lafan_game_before.mp4`) - the side-by-side comparison is the stick-figure one.
