# The aim pose grid

(2026-12-12, agent "aimgrid"; the owner: "make the player's aiming and shooting pose read like a top third-person
shooter".) Nine authored poses of the upper body for a rifle at the shoulder, blended by the aim's pitch and yaw and put
on additively over whatever the legs do. Code: `src/anim/aim_grid.h`, `CharacterAnimator::upper_body`
(`character_animator.cpp`). Source of the poses: `tools/anim/aim_grid.py` (Blender). Checks: `tools/anim/aimgrid_main.cpp`
(`vibe_animaimgrid`), `tests/anim/test_aim_grid.cpp` (`[aimgrid]`).

## Why

Before it, an aim off the centre was spread over the body by fixed shares: all of the yaw on the three spine joints
(the chest turned the full 60 degrees on the hips - a statue on a turntable), 30 % of the pitch on the spine, 20 % on the
neck, 30 % on the head, and the collarbones as the locomotion had them. The shouldered pose in `arms()` then brought the
rifle to the eye and turned the right collarbone to the butt. At a steep aim the shares were wrong - the trunk hardly
leaned back aiming up or over aiming down, the shoulders did not go with the gun - and the fix-ups in `arms()` hit their
limits (the head turns at most 9 degrees onto the sight, the rifle slides at most 7 cm to the pocket).

## The poses

Pitch -60 / 0 / +60 degrees by yaw (from the hips) -60 / 0 / +60. Each pose is, for Spine, Spine1, Spine2, Neck, Head and
the two collarbones, the joint's turn in MODEL space from the centre pose; the centre is the identity. They are authored
by hand in `tools/anim/aim_grid.py` as an animator sets keys (a turn per bone in its parent's frame: yaw, pitch, side; the
collarbones forward / up) and evaluated in Blender on the player's own armature, built from the shipped skeleton. Nothing
comes from a capture (LaFAN1's licence forbids shipping a derivative; no MetaHuman or other third-party clip either).

The rules the poses follow:

- **Pitch.** The trunk leans back to aim up - a little at the lumbar joint, most at the chest: about 20 degrees at +60, inside
  a back's 30 - and folds over to aim down (about 22 at -60). Neck and head carry the rest so the face is on the stock,
  pitched some 10 degrees less than the line of sight (the cheek lies on the stock, the eye looks along it).
- **Yaw.** The trunk winds up from the waist (7 + 12 + 17 = 36 degrees at 60) and the neck and head take the rest (24).
- **Collarbones.** They go with the gun: aiming up both lift (the trigger side more: the butt rides up in the pocket);
  aiming down both come forward over the gun; aimed left the trigger shoulder comes forward and the support one back,
  aimed right the other way round (the support arm reaches across the body).
- **Corners.** Twist and lean a little less than their sum (a spine bent back twists less), and the trunk leans over
  toward the low side: up-right lifts the right shoulder, down-right drops it.
- **Arms are not in the grid.** The hands are fitted to the grips (`arms()`), the elbows go where the forearms line up
  with the hands (`arm_swivel.h`); the grid moves the shoulders they hang from.

To change a pose: edit `POSES` (the functions `edge_pitch`, `edge_yaw`, `corner`) in `tools/anim/aim_grid.py`, then

```bash
build_<name>/vibe_animaimgrid.exe skeleton assets/character/soldier.qanim $TEMP/player_skeleton.json
"/c/Program Files/Blender Foundation/Blender 5.3/blender.exe" -b --factory-startup --python tools/anim/aim_grid.py -- \
    $TEMP/player_skeleton.json src/anim/aim_grid_data.inc [$TEMP/aim_grid.blend]
build_<name>/vibe_animaimgrid.exe check assets/character/soldier.qanim build/trshot/aimgrid      # numbers + pictures
```

(the `.blend` holds the nine poses as frames 1 - 9, row by row from pitch -60, to look at or to key by hand - a pose keyed
there is not read back; the table in the script is the source).

## At run time

`CharacterAnimator::upper_body`, seen from outside with a rifle shouldered and aimed (`in.sight_aim`, not the own view):

1. weight `g` = `AnimTuning::aim_grid` (1) x the aim's own eased weight (`aim_w_`: up in about 0.2 s, down in 0.4) x drawn
   x not reloading x not stowed x not carried x alive; the grid is the weapon's CLASS's (`aimgrid::class_of(stock)`): the
   rifle's x `stock`, or the pistol's ("The pistol" below; until 2026-12-13 a gun without a stock had no grid);
2. the aim clamped to the grid (+-60) is looked up - bilinear over the four cells around it, per joint a normalised
   weighted sum of the turns (all within one hemisphere of the identity), taken `g` of the way from the identity - and put
   on joint by joint, parents first, each turned about the model's axes by what it adds to its parent (`aimgrid::increment`);
3. the procedural spread is left what the grid did not take: `aim - g x covered aim` - all of it at the ready, in the own
   view and with `aim_grid=0`; the part beyond +-60 degrees (the aim goes to -70 / +80 and the twist to the turn in place
   at 65) with the grid on;
4. then, as before: recoil on the chest, the head to the stock when not shouldered, the life layers, the hit flinch, and in
   `arms()` the shouldered fix-up (chest forward a little, the head onto the sight, the collarbone to the butt, the rifle
   into the pocket, the eye onto the line of sight) and the rifle turned about its butt until the bore goes through the
   aim point. Nothing procedural was removed: every part of it is still what the ready, the own view and the aim beyond
   the grid use, and the fix-ups are what puts the eye and the barrel exactly on the line.

`VIBE_ANIM_TUNE=aim_grid=0` switches the grid off; `CharacterAnimator::aim_grid_weight()` says how much is on.
A per-shot additive kick was not added: the shot already kicks the gun, the chest and (through the kicked butt) the
right collarbone, and it could not be judged without a game run.

## Measured

`vibe_animaimgrid check` on the shipped `soldier.qanim` (standing, the third-person weapon style, the aim point 30 m out;
without the LaFAN1 cook, so no captured aim under it). Trunk = Spine2 against the hips, head = Head against Spine2
(degrees; + up / + right); the player's stance leans the chest 20 degrees forward at the centre. Collarbone = the right
one's lift from rest in the chest's frame (arms() turns it to the butt).

| aim (pitch, yaw) | grid | trunk pitch / yaw | head on chest pitch / yaw | R collarbone lift | barrel off aim | butt to pocket | eye off sight line |
|---|---|---|---|---:|---:|---:|---:|
| 0, 0 | off / on | -20 / 0 | -16 / +4 | 33 | 0.18 deg | 2.0 cm | 3.3 cm |
| +60, 0 | off | -2 / 0 | +11 / +7 | 28 | 0.13 | 1.2 | 1.1 |
| +60, 0 | on | +12 / 0 | +2 / +2 | 25 | 0.17 | 0.1 | 2.3 |
| -60, 0 | off | -38 / 0 | -45 / +13 | 51 | 0.13 | 0.3 | 0.2 |
| -60, 0 | on | -52 / +1 | -37 / +8 | 44 | 0.16 | 1.8 | 1.0 |
| 0, +60 | off | -16 / +62 | -16 / +4 | 33 | 0.18 | 2.0 | 3.2 |
| 0, +60 | on | -18 / +41 | -17 / +22 | 30 | 0.19 | 2.0 | 3.9 |
| 0, -60 | off | -16 / -62 | -16 / +4 | 33 | 0.18 | 2.0 | 3.3 |
| 0, -60 | on | -18 / -41 | -16 / -15 | 32 | 0.17 | 1.7 | 2.3 |
| +60, +60 | on | +14 / +38 | +7 / +19 | 28 | 0.12 | 0.3 | 0.3 |
| -60, -60 | on | -49 / -41 | -42 / -11 | 51 | 0.13 | 0.0 | 0.0 |

What changes: the chest no longer turns the whole aim's yaw on the hips (62 -> 41 degrees; the head takes the rest), the
trunk leans back 14 degrees more aiming up and folds 14 more aiming down, and with that the trigger collarbone has to be
lifted less aiming down (51 -> 44 degrees). The barrel stays on the aim point (under 0.2 degrees everywhere: the last step
of arms() does it), the butt in the pocket (2 cm at most) and the eye within 4 cm of the line of sight (3.3 at the centre,
with or without the grid). The run-time joint limits change nothing on the trunk, neck and head (test below); the
wrists are another matter - see "Open".

Pictures (the same aim without the grid in light grey under each figure): `build/trshot/aimgrid_side.png`,
`aimgrid_front.png`, `aimgrid_over.png` (rows pitch +60, 0, -60; columns yaw -60, 0, +60), `aimgrid_before_*.png`
(without the grid), `aimgrid_between.png` (30/30, -30/-45, 45/-20, -45/50, and beyond the grid 75/0, -68/20; side, front,
over the shoulder).
The lab's strips: `build/trshot/aimgrid_lab_<scenario>_{side,shoulder}.png` / `.gif` (with the grid), `aimgrid_lab_before_<scenario>_*.gif`
(without).

In the animation lab (`tools/anim/animlab.sh <shot> aim_sweep,aim_sweep_walk,aim_walk,shoot BUILD=<build>`, the same exe
with `VIBE_ANIM_TUNE=aim_grid=0` for "off"):

| scenario | pose pop off -> on | barrel to crosshair, mean / worst (deg) off -> on |
|---|---|---|
| aim_sweep | 36.1 (LeftHand) -> 36.2 (LeftHand) | 0.16 / 2.42 -> 0.17 / 2.55 |
| aim_sweep_walk | 35.2 (LeftForeArm) -> 35.8 (LeftForeArm) | 0.17 / 2.72 -> 0.18 / 2.88 |
| aim_walk | 9.9 (RightLeg) -> 9.9 | 0.02 / 0.02 -> same |
| shoot | 12.1 (LeftLeg) -> 12.1 | 0.02 / 0.13 -> same |

The sweeps' 35 cm pop is there with or without the grid. Offline (`vibe_animaimgrid sweep`, the same sweep) it is the
script's own start: the view is put from 0 to -60 degrees of pitch in one frame - 43 cm on the support hand without the
grid, 48 with it; through tps.cpp's 0.035 s aim spring 7 cm, and every other frame of the sweep under 4 cm either way.

## The shoulder, the wrists and the lab's sweep (2026-12-12, agent "aimgrid2")

**The shrug.** Why the trigger collarbone was lifted 30 degrees at the centre and 45 - 48 aiming down: the shouldered pose
puts the rifle's sight at the eye (eye relief in front of it), so the butt is only the sight's height under the eye and the
shoulder joint 3 cm under the butt (`shoulder_pocket`) - about 10 cm under the eye. The skeleton, head upright, has its
eye 17 cm over the shoulder joint. Step d turned the collarbone up (up to 0.9 rad) to close all of that. Now:

- `AnimTuning::clav_lift_max` (0.18 rad, 10 degrees): a collarbone turned by arms() - to the butt (step d) or toward a far
  hand (the girdle) - rises at most that much over the pose's own elevation (`girdle::turn`'s new ceiling,
  `shoulder_girdle.h limit_rise`; the drawn body's `build_fit::clav_reach` has the same ceiling, `Limbs::clav_ceil`).
- step **b2 "down onto the stock"** (`AnimTuning::stock_weld`): what the collarbone may not give is taken by pitching the
  chest (share 0.30, at most 0.14 rad), the neck (0.35, 0.24) and the head (0.35, 0.20) forward, each by its own reach
  (the eye's drop against the shoulder per radian), two rounds. The cheek comes down onto the stock: the head on the chest
  is about 19 degrees further down at the centre (-16 -> -35) - hunched from behind in the lab (since aimgrid4 stock_weld 0.3: about 11 degrees, below).
- what neither reaches the rifle slides into the pocket (step e, at most 7 cm - the down corners); step g leans the head
  over to the stock up to 0.20 rad (was 0.13) and lets the rifle give 2 cm sideways as it did up and down.

**The wrists.** The joint-limit clamp's 42 - 82 degrees were the support hand's turn about its forearm, 110 - 150
degrees, all of it in the wrist: the arm IK turned each bone the shortest way from rest, so the forearm carried no
pronation. Shouldered (weighted by the sight's spring), arms() now rolls the arm's bones as the drawn body's
`build_fit::settle_arm` does (`arm_swivel.h settle_rolls`, `AnimTuning::arm_settle`): the upper arm's hinge in the arm's
plane, half the hand's turn in the forearm (fully from about 26 degrees of elbow bend, none under 6: no roll flips as an arm
straightens). At the ready and on the run it is off: there it rolled a sprinting forearm at 51 rad/s.

**The lab's sweep** (`src/game/animlab_script.h`): `aim_sweep` and `aim_sweep_walk` ease from 0 to -60 degrees of pitch
over their first half second instead of jumping there in one frame.

Measured offline (`vibe_animaimgrid check`, grid on; before = `clav_lift=-1,stock_weld=0,arm_settle=0`):

| aim (pitch, yaw) | trigger / support collarbone lift by arms() | joint-limit clamp would take | barrel off aim | butt to pocket | eye off sight line |
|---|---|---|---|---|---|
| 0, 0 | 30 / -1 -> 8 / -3 deg | 42 (wrist) -> 0 | 0.15 -> 0.18 deg | 2.8 -> 2.1 cm | 1.0 -> 2.7 cm |
| +60, 0 | 26 / 23 -> 10 / 10 | 76 (wrist) -> 0 | 0.14 -> 0.18 | 2.0 -> 2.4 | 0.3 -> 1.9 |
| -60, 0 | 45 / -3 -> 10 / -3 | 38 (wrist) -> 0 | 0.14 -> 0.18 | 2.1 -> 2.1 | 0.0 -> 2.4 |
| 0, +60 | 29 / 0 -> 5 / -3 | 42 (wrist) -> 0 | 0.16 -> 0.18 | 2.8 -> 2.0 | 1.7 -> 3.4 |
| +60, -60 | 29 / 22 -> 10 / 10 | 83 (wrist) -> 0 | 0.15 -> 0.19 | 2.1 -> 4.0 | 0.9 -> 2.4 |
| -60, -60 | 45 / -3 -> 10 / -6 | 42 (wrist) -> 2.2 (head) | 0.13 -> 0.14 | 0.0 -> 2.6 | 0.0 -> 0.5 |
| -60, +60 | 48 / -3 -> 10 / -3 | 38 (elbow) -> 0 | 0.14 -> 0.18 | 2.8 -> 6.3 | 1.0 -> 0.5 |

(The "before" eye column already has step g's wider lean; with the shipped one it was 3.3 cm at the centre.) The sweep,
offline (`vibe_animaimgrid sweep`, no aim spring, as the lab feeds it): the largest change of a joint's velocity 48 cm
with the old jump (55 with all of aimgrid2), 1.8 cm eased (2.8 with all of aimgrid2). Pictures: `build/trshot/aimgrid2_*.png`
(after) and `aimgrid2_before_*.png`.

## The barrel, the head and the lab's cameras (2026-12-12, agent "aimgrid3")

**The barrel.** The lab's 2.9 -> 3.9 degree worst barrel error was not a lag: the shouldered pose put the LINE OF SIGHT
through the aim point, and the bore runs parallel to it the sight's height under it (plus the pocket's and the lean's
give beside it). Far away that is nothing; but the lab's crosshair point is the floor when the view looks down - 1.8 m from
the eye at -60 - and there the bore passed it by 6.5 degrees (aimgrid2's lower face and sideways give made it a little
worse). arms() step h (`AnimTuning::bore_to_point`) now turns the rifle about its rear sight - the eye stays behind it -
until the bore goes through the point: fixed-point steps until a step is under 0.05 degrees (at most 12: each leaves about
|muzzle - sight| / |point - muzzle| of the error, 0.6 at the floor), never more than 20 degrees. Offline, the lab's sweep
through tps.cpp's aim spring, the crosshair's point on the floor or 30 m out (`vibe_animaimgrid sweep`): barrel to the point
**0.48 mean / 6.54 worst -> 0.01 / 0.15 degrees** (30 m out it was 0.18 / 0.19 before: the sight's height only). In the lab
(same exe, `VIBE_ANIM_TUNE=bore_to_point=0` against the default): aim_sweep 0.27 / 3.88 -> 0.01 / 0.08, aim_sweep_walk 0.28 / 3.77
-> 0.02 / 0.09, shoot 0.02 / 0.13 -> 0.02 / 0.08 degrees; the pops unchanged (6.0, 7.7, 16.9 cm).

**The head - a trade-off (aimgrid3; solved in aimgrid4, below).** `stock_weld` now scales only the neck's and the head's part (the chest leans its
full share). Offline, `stock_weld` 0.3 takes the head on the chest at the centre from -35 to -27 degrees (-16 before
aimgrid2; even with no weld it is -24: the head's turn onto the sight, step f, takes the face to the rifle), the eye within
2.9 cm of the line, the collarbones still at most 10 degrees over their own. But the rifle hangs from the eye (step c): a
face less low puts the rifle higher, and the support wrist of the cast's "asha" (machine gun, outside, aimed) bends 25.4 -
25.6 degrees at any weld from 0.2 to 0.5 - past the owner's 25 (tests/anim/test_animator.cpp [hold]). So the default stays 1
(19 degrees down) until the support hand's grip rules give a little; `VIBE_ANIM_TUNE=stock_weld=0.3` shows the middle value.

**The head, solved (2026-12-12, agent "aimgrid4").** The support wrist's 25.6 was the supination at its limit: the support hand's
place round the fore-end is chosen among 13 places within `WeaponDef::l_roll_twist` of the nominal one (the elbow put by
arm_swivel, the cost the wrist's bend plus the forearm's pronation and the upper arm's twist past their ranges); with the rifle
higher the best place lay further round than 1.4 rad allowed. `l_roll_twist` is now 2.1 and `stock_weld` 0.3. Tried and
dropped: sliding the hand back along the fore-end (searched with the places round it - the animator's estimate of the bend
and the drawn body's disagreed: the laser rifle got worse, 23.4 -> 26.9), the support elbow allowed higher
(`l_elbow_top`: not what limits it), a wider `l_along_max` (neither). `vibe_animaimgrid hold` (the hold test's bodies as
drawn, all guns and views) for it:

| | support wrist, laser / machine gun (worst of the cast) | rule |
|---|---|---|
| outside, aimed: `stock_weld` 1, `l_roll_twist` 1.4 (before) | 22.6 / 24.7 | 25 |
| outside, aimed: 0.3, 1.4 | 23.4 / **25.6** | 25 |
| outside, aimed: 0.3, 2.1 (now) | 22.6 / 24.7 | 25 |
| outside at the ready / own view aimed / own view at the ready (unchanged) | 14.4 / 13.9, 19.4 / 17.6, 18.1 / 16.6 | 15, 25, 19 |

With it (`vibe_animaimgrid check`): the head on the chest at the centre -27 degrees (-35 at weld 1, -16 before aimgrid2) -
11 degrees down; the eye at most 3.0 cm off the line of sight (centre 2.3); the barrel on the point (0.00 - 0.03); the
collarbones at most 10 degrees over their own; the joint limits change nothing.

**The lab's cameras** (`src/engine/vk_engine/player/animlab.cpp`): F5 has two more, 4 "aim, over the shoulder" (1.6 m
behind, 0.45 m right of the chest along the view, half its pitch, looking past the chest down the aim: head to hips - the first framing, 1.4 m and looking lower, cut the head off in the lab)
and 5 "behind, wider" (3.2 m back); a capture's strips are the side, the shoulder (camera 4 - it was the game's own, too
close to judge shoulders) and behind (camera 5): `<out>_<scenario>_{side,shoulder,behind}.png`.

## The face (2026-12-12, agent "aimgrid5")

The lab's aim_walk strip showed the chin on the chest and the back of the neck - much more than the 11 degrees measured
offline. Two reasons. Offline the numbers were the head ON THE CHEST; nobody had measured where the FACE points. And
offline ran the shipped asset; the game plays the LaFAN1 cook (`cache/anim/soldier_lafan_v3_*.qanim` - `vibe_animaimgrid
check <that asset>` runs it offline too), whose aiming idles hold the head 13 degrees down on a chest leaning forward.
`AnimTuning::debug_head` (`VIBE_LOG_AIMHEAD=1` in the game: `[aimhead]` lines) gives the head's pitch on the chest after
each stage; on the LaFAN1 cook at a level aim: the clip -13, + the captured aim -13, + the upper body (grid, spread, life
layers) -13, + the shouldered pose -32 - the face 46 degrees under the horizon, the chest 13. Every step that brings the
eye to the sight (b, b2, f) does it by pitching the head down; none of the other candidates (the look, the held look, the
speak layer, the drawn body's fit) adds anything at an aim.

Now (arms(), after the head's turn onto the sight, f): the face is kept no lower than
the line of sight less `AnimTuning::face_below_line` (0.26 rad, 15 degrees; aiming up the line counts as 20 degrees at most - a
head tips back only so far) - the head turned up about its own right axis.
The eye it lifts stays about 2 cm over the sight's line (an optic's height). Doing it before the rifle is placed from the
eye (c) lifted the rifle with it, and the support wrist went to 26.3 degrees on one body.

| LaFAN1 cook, aim (pitch / yaw) | face against the horizon, before -> after | eye off the line | butt to pocket |
|---|---|---|---|
| 0 / 0 | -46 -> -18 (the head on the chest -32 -> -6) | 1.1 -> 2.3 cm (2.3 over it) | 2.0 -> 2.8 cm |
| +60 / 0 | +18 -> +18 (the floor stops at +20 - 15) | 1.0 -> 1.0 | 2.0 -> 2.0 |
| -60 / 0 | -78 -> -78 (the floor at -75) | 0.9 -> 0.9 | 2.0 -> 2.0 |

The hold test's worst support wrist, outside aimed: 22.96 / 24.72 degrees (laser / machine gun), the trigger's 5.9 / 3.4.

In the lab (`VIBE_LOG_AIMHEAD=1`, aim_walk, `VIBE_ANIM_TUNE=face_below_line=-1` against the default; `[aimhead]` lines in
`build/trshot/aimgrid_lab_ag5{before,after}_aimhead.log`): the head on the chest after each stage, walking forward aimed -
clip -13, + captured aim -13, + upper body -13 .. -14, + shouldered **-35 -> -3**, as drawn the same (the drawn body's fit
adds nothing; the neck on the chest -24 both: the head carried forward, the chin no longer tucked). The barrel stays on
the crosshair (0.02 / 0.08 degrees mean / worst in the sweeps), the pops unchanged. Strips:
`build/trshot/aimgrid_lab_ag5after_aim_walk_shoulder.png` against `aimgrid_lab_ag5before_aim_walk_shoulder.png`.

## The pistol (2026-12-13, agent "pistol")

An officer's service pistol (`src/anim/pistol_hold.h pistol::def()`: the `WeaponDef` the game, the offline tool and the
tests share; it was `tps.cpp held_pistol_def`). Four things were missing; `vibe_animaimgrid pistol <asset> <prefix>`
measures all of them without the game and writes the sheets.

**1. The gun's arms over an action clip.** `update()` made the pose in one of three branches - the seat, an action clip,
locomotion - and the weapon chain (`upper_body`, `arms`) ran in the locomotion branch only. Under a walk or idle CLIP no
weapon frame was made and no hand fitted: the gun was drawn at a stale frame, the arms swung as the clip had them
(wrist to grip 1.2 - 2.1 m offline, 0.6 - 1.4 in the game). `CharacterAnimationInput::arms_over_clip` runs the same chain on
the clip's pose: `aim_spread(in, on_clip)` (the grid and the spread, cut out of `upper_body`; over a clip only as far as
the aim is up, no crouch fold) and then `arms()`. Off by default: the player's own action clips are as before. The NPC
world sets it for everybody armed (`npc_world.cpp`), and an armed person keeps his walk / idle loop.

**2. The pistol aim grid** (`aim_grid_pistol_data.inc`, `tools/anim/aim_grid.py ... --class pistol`: `PISTOL_CENTRE`,
`pistol_pitch`, `pistol_yaw`; `aimgrid::Class`). Additive like the rifle's, but its centre is not the identity: it is what
the two-hand stance adds to the stand - both collarbones 12 degrees forward, neck and head lifted 15 so the face is level
on a chest that leans 16 over the gun. Yaw: the chest takes 52 of 60 degrees (both arms reach to one point), neck and
head 8. Pitch up: the trunk straightens 18, neck and head 26 more, the shoulders lift; down: the trunk folds 18 more,
neck and head 18.
In `arms()` a gun without a stock is brought to the eye's own line: the head is not pitched down to it (step b x `stock`),
it does not slide to a shoulder "pocket" (e x `stock`); instead **e2**: it comes back along the line of sight by what the
shorter arm lacks (aiming up the hands stopped 20 cm short of it). `eye_relief` 0.54 (0.44: elbows at 113 degrees). The
pistol's support arm takes `settle_rolls` too (its elbow stood 10 - 30 degrees sideways). The barrel is put on the point
by step h as for the rifle.

| aim (pitch / yaw) | grid | barrel off aim | wrist to grip L / R | elbows L / R | trunk pitch / yaw | face | joint limits would take |
|---|---|---:|---|---|---|---:|---|
| 0 / 0 | off -> on | 0.03 -> 0.00 deg | 0.095 / 0.095 m | 134 / 129 -> 137 / 133 | -16 / 0 | -14 -> 0 | 0 |
| 0 / +60 | off -> on | 0.00 | 0.095 / 0.095 | 134 / 129 -> 136 / 124 | -12 / +61 -> -13 / +53 | -14 -> -1 | 0 |
| +60 / 0 | off -> on | 0.05 | 0.095 / 0.095 | 137 / 125 | +2 / 0 | +22 | 0 |
| +60 / +60 | on | 0.07 | 0.095 / 0.095 | 138 / 122 | +3 / +47 | +18 | 0 |
| -60 / 0 | off -> on | 0.04 | 0.095 / 0.095 | 150 / 143 -> 120 / 120 | -34 / 0 | -69 -> -53 | 0 |
| -60 / -60 | on | 0.03 | 0.095 / 0.095 | 125 / 116 | -30 / -51 | -51 | 0 |

(0.095 m is a palm exactly on its grip on the canonical skeleton - 0.8 of the palm back along the hand; the game's builds
have smaller palms: 0.07 in `VIBE_LOG_NPC_HOLD`. Wrist bends: trigger 7 - 17 degrees, support 20 - 35 level and up, 33 - 55
aiming down - inside the run-time limits, more than a rifle's 25.)

**3. The low ready** (the gun out, not aimed; `ready_shift` 0, -0.36, 0 - it was 0, -0.24, 0.13: both elbows folded to 80
degrees against the belly, 24 degrees past the joint limits): both hands on it in front of the belt, the muzzle 42 degrees
down, elbows 131 / 118, the limits take nothing; support wrist 46 degrees.

| over a clip (3 s, worst) | without arms_over_clip | at the ready | aimed | barrel off aim, aimed |
|---|---|---|---|---:|
| walk_brisk / walk_relaxed / walk_pockets | 1.18 - 1.50 m | 0.095 / 0.095 | 0.095 / 0.095 | 0.03 deg |
| look_around / look_hips / look_far / st_scared | 1.23 - 2.11 | 0.095 / 0.095 | 0.095 / 0.095 | 0.03 - 0.05 |

**4. Draw, holster, reload** (`WeaponDef::holster`, `holster_at`, `draw_time` 0.6 s, `reload_belt`, `mag_well`;
`CharacterAnimationInput::holstered`, `CharacterAnimator::draw_weight()`). The gun's frame while it is not drawn is the
holster's: on the right hip, carried by the pelvis, muzzle down, the grip back - where the NPC world draws the holster.
`draw_u_` 0 .. 1: to 0.35 the trigger hand goes to the holstered gun (the arm blended from the clip's), from 0.35 the gun
comes out and up in an arc to the stance, from 0.6 the support hand comes on. A gun that becomes what is held is drawn
from the holster; `holstered` runs it backward, and the caller keeps `held` until `draw_weight()` is 0 (the NPC world:
0.75 s). The reload (2.2 s; the officer's pause is 2.4): the support hand leaves the grip, drops from under the magazine
well, goes to the pouch on the left of the belt, comes back under the well and pushes up; the gun stays in the trigger
hand, down from the eye and canted. Offline: the palm reaches both places exactly, the hand's top speed 4.7 m/s; no hand
moves more than 4 cm a frame through draw and holster (the gun under 10).

Sheets: `build/trshot/pistol_{side,front,over}.png` (the grid; the same aim without it in grey), `pistol_before_*.png`,
`pistol_clip_<name>.png` (rows: no arms_over_clip / ready / aimed), `pistol_draw.png`, `pistol_reload.png`.
Tests: `[pistol]` (tests/anim/test_pistol.cpp).

Open: not on a client for the reload (the host knows it; `wanted_npc_reload`); the support wrist's bend aiming down
(up to 55 degrees); no magazine is drawn in the hand (`magazine_in_hand()` says when); crouched behind cover the aim
bends the clip's trunk as standing.

## Aiming down (2026-12-13, agent "aimdown")

The owner: "when aiming down, suddenly the arm position gets in a weird position". `vibe_animaimgrid aimdown <asset>`
(`anim/aim_sweep.h`) sweeps the view from +60 to -90 degrees in 0.5 degree steps - every gun (laser rifle, machine gun,
pistol), seen from outside and in the own view, standing (each step held 10 frames: the springs settle, so a jump is the
pose's) and walking (a frame a step, the arms in the chest's frame), aimed (yaw -60 / 0 / +60) and at the ready - and
prints per case the largest step of a wrist, an elbow or a palm, of an elbow's swivel, the barrel's error and what the
joint limits would take; `AIMDOWN_CASE=<case>` prints every step (positions, swivels, elbows, the support hand's place,
limits, grid weight, barrel), `AIMDOWN_DUMP=<pitch>` every joint that moved over 1 cm in that step.

**What jumped, seen from outside** (shipped asset; the crosshair's point is the floor when the view looks down):

| where | pitch | what | cause |
|---|---|---|---|
| both arms, the rifle, the head | -73 / -76 | 3 - 6 cm in a step | step h (bore to the point) ran its fixed-point steps away to the 20 degree cap (the floor under a metre from the muzzle) and then dropped the turn at once; the stock weld (b2) cut a joint off when its reach fell under 0.02 |
| the head and both arms sideways | -80 | 4 - 8 cm | step g leaned the head one way and, if worse, the other: with the neck nearly along the line the test flipped |
| the trigger elbow, both hands | -78 .. -87 | **20 - 32 cm**, the elbow round over the shoulder | the body follows the aim to 70 degrees; past it a gun kept on the crosshair turns in front of a still trunk - and the floor point passes UNDER the drawn eye (which leans out over the gun), the way to it turns round and the gun with it |
| the support hand | anywhere | 2 - 3 cm | its place round the fore-end, the best of 13, traded between two nearly as good |
| own view, the support elbow | -72 .. -77 | 10 - 16 cm, over the top (the joint limits then take 60 - 140 degrees) | "under the picture" (fp_elbow_under) is measured in the view: looking steeply down that is back toward the chest |

Not it: the grid's last row (-60: the weights are continuous, clamped - C0, no jump), the elbow pole as such (arm_pole had
two valleys, but followed now - below), the face floor.

**The fixes** (character_animator.cpp unless said):

- `AnimTuning::aim_line_down` (1.40 rad, 80 degrees) / `aim_line_knee` (0.17, from 70): seen from outside, the line the gun is held
  on goes no steeper than that - `held_point`: the pitch eased onto the floor, `knee - k (1 - e^((p - knee)/k))`,
  continuous with its slope; below the knee its heading goes over to the view's. The shouldered pose works in the view
  frame eased the same way (`eased_view`). Past the knee the drawn barrel points short of a near floor point (the shot is
  the game's own). `VIBE_ANIM_TUNE=aim_line_down=-1`: as before.
- step h solved in one step: the bore's point |T - sight| from the rear sight turned onto T (exact, any distance over twice
  the bore's offset); a turn over 20 degrees cut to 20, not dropped.
- the bore-to-point turn before the shouldered pose (the own view, the ready): faded out from 1 m to 0.5 m along the bore and
  between 20 and 30 degrees, not dropped at 0.5 m / 20 degrees.
- b2 (stock weld): each joint's share faded between a reach of 0.06 and 0.02.
- g (the head's lean): the roll from what a roll does to the eye, damped least squares (3 cm) - no try-and-flip.
- `arm_swivel.h arm_pole`: the valley the last frame's elbow lies in is followed (downhill from it), another taken only
  when 40 % cheaper and 40 under it.
- the support hand's place round the fore-end: kept unless another, not a neighbour, is 15 % and 10 cheaper. (Tried: the
  bottom of the parabola between places - smooth, but one cast body's support wrist went to 25.3 degrees, over the rule.)
- own view: the support elbow's "under the picture" in the eased view frame; the shoulder's place among its 11 flexions a
  soft minimum (1 cm wide), not the best one.

**Measured** (the largest step of a wrist, elbow or palm per 0.5 degrees, cm; `aimdown` before -> after):

| case | before | after |
|---|---|---|
| outside, aimed, standing (rifles, yaw -60 / 0 / +60) | 19.5 - 24.2 (the trigger elbow at -78 .. -87) | 1.4 - 3.3 (the support hand to its neighbour place) |
| outside, aimed, walking (rifles) | 8.7 - 31.9 | 0.6 - 2.0 |
| outside, pistol aimed, standing / walking | 6.1 - 18.5 | 0.8 - 3.1 |
| outside at the ready (all) | 0.6 - 1.9 | 0.6 - 1.95 |
| own view, aimed, standing (rifles) | 8.6 - 12.7 (-66 .. -73) | 0.7 - 8.9 (-72 .. -77; one case 17.4 at -87) |
| own view, at the ready, standing | 13.6 - 16.4 | 13.6 - 16.6 |
| own view, walking | 3.0 - 7.4 | 0.8 - 4.5 |

(2026-12-14, agent "crosshair"; the owner: "the aim mode is again not exactly following the crosshair") **Aimed down the sight in the
own view the bore converges on the crosshair's point.** Measured in the lab (AMD PC, new `VIBE_ANIMLAB_VIEW=fp`), barrel to the
crosshair's point mean / worst: third person 0.01 - 0.04 / 0.02 - 0.08 (aim_down's worst 3.8: the 80-degree held line, by
design); the own view aim_sweep 0.37 / 2.23, aim_sweep_walk 0.38 / 2.72, shoot 0.44 / 0.77, aim_down 2.21 / 3.68 - aimed, the
bore-to-point turn of the own view (`arms`, "ON THE AIM POINT") was left out (`1 - ads`): the gun parallel to the sight line,
its bore 4 - 8 cm under it, off any near point. Now it turns aimed too, about the REAR SIGHT (about the butt at the hip, eased by
the aim): offline (`vibe_animaimgrid aimdown`, the own view aimed, -60 .. +60) 2.5 - 3.75 -> 0.4 - 0.5 degrees (0.0 - 0.2 down to
-50; the game keeps the point 4 m out). `VIBE_FP_ADS_PARALLEL=1`: as before. Tests `[aimgrid]`: the barrel within 0.3 degrees of
the point in both views (third person to -55, the own view to -50).

(2026-12-14, agent "fpaim") **The own view down to -90.** Root cause of the support elbow over the top there: the own view
places the shoulder for an elbow one forearm behind the wrist along the hand, under the picture (`fp_elbow_under`, the
eased view) - a place that moves smoothly - and then `swivel::arm_pole` chose the elbow afresh round the shoulder-wrist
line with no upper-arm twist in its cost (`arm_a0` 0 in the own view): its two valleys traded places at -72 .. -82 and
the chooser followed the cheaper one. Now, from 45 down to 65 degrees of the view, the pole is blended onto that PLANNED
elbow (`character_animator.cpp`, after `arm_pole`; looking up and level the chooser's elbow is kept - the shoulder cannot
reach its planned place there and the planned pole bent the wrist 80 degrees). `vibe_animaimgrid aimdown`, pitch -60 ..
-90, the own view: the worst elbow step 8.5 - 16.4 cm -> under 1.2; the joint limits 74 - 147 -> 17 - 77 degrees (walking at
the ready the wrist stays at its range's end). Open: a single support-wrist step of 5.6 - 7.4 cm at full stretch in three
cases (the arm straight, the hand short of its grip: the MR-7 aimed at -72 / -87, walking aimed at -84); the trigger
elbow's 3.9 - 6.7 cm step at -3.5 .. -5 aimed and the support elbow's 5.7 cm at +47 at the ready are older (above -60,
unchanged). The barrel in the own view is the view's (2 - 5 degrees off the floor point down there, as before). Test
`[aimgrid]` "aiming down to the view's limit" has the own view now.

The smooth parts move 0.3 - 2 cm a step (the grid's bend, the elbows), the support hand's step to a neighbour place round
the fore-end up to 3.3 (eased over 0.2 s in the game), so the test takes 3.5 cm as a jump. The barrel stays on the crosshair's point down to -55 (0.03 degrees, rifles; 0.08 the pistol); the
hold test's worst support wrist outside aimed 24.43 degrees (was 24.72; the rule 25).

**In the lab** (AMD test PC, the new scenario `aim_down`: 0 .. -88 in 4 s, held, back; the third-person camera's
crosshair point; `aim_line_down` 1.31 then, `VIBE_ANIM_TUNE=aim_line_down=-1` for "without the limit" - every other fix in
both): pop 4.71 cm (RightLeg, the feet's own) both ways - in the game the camera's crosshair point lies ahead of the body,
so the floor point never passes under the eye there and the arms were already smooth with the other fixes; barrel to the
crosshair mean / worst 0.01 / 0.07 degrees without the limit, 1.29 / 18.9 with it (the limit's cost). So the limit is now
1.40 (80 degrees, eased in from 70; not run in the lab): it keeps the arms whole when the aim point comes close under
the body (the offline sweep's eye-based point - an NPC's or a camera pulled in close would do the same) and costs less of
the barrel. Strips: `build/trshot/aimdown_lab_{before,after}_{side,shoulder,behind}.png`.

**Open**: the own view below about -72. There the support elbow still swings round over the top in a few steps (rate-limited
to 6 rad/s, so in the game a quick swing rather than a snap) and the run-time joint limits take 60 - 140 degrees of the
elbow - also before this round. The own view's gun follows the camera (it cannot be held short as outside), the body stops
at 70 degrees, so the arms have to fold more than an arm does; tried here: the upper arm's twist range in the own view's
pole (it takes the joint limits to 20 - 50 degrees, but the trigger elbow then jumps 22 cm at the ready). Seen from
outside the pistol's trigger elbow has one 3.1 cm step at -34 (a valley change of the pole that is clearly better).

## Open

- Lab (2026-12-12, after aimgrid2): the sweeps' pop 4.6 -> 6.0 cm standing, barrel worst 2.9 -> 3.9 degrees - the bore beside the
  sight line at a near point; fixed in aimgrid3 (below).
- **The eye a little further off the line** (up to 3.4 cm, was up to 1.7 with the wider lean alone): the face is lower and
  the head's turn onto the sight (step f, 0.16 rad) and the lean (g, 0.20) are what put it back.
- **The butt off the pocket in the down corners** (6.3 cm at -60 / +60): the collarbone no longer rises there; the rifle's
  7 cm of slide takes it.
- Checked offline only (stick figures, numbers): not yet looked at in the game, on the mesh, while moving or in
  multiplayer (the other players' copies take it too: they aim with `sight_aim`).
- (The pistol has its own grid since 2026-12-13: "The pistol" above.)

## Tests (`[aimgrid]`, vibe_anim_tests)

- the blend weights are continuous, never negative, sum to one; the sampled pose is continuous over sweeps of pitch and
  yaw, the identity at the centre and at weight 0, and holds its edge beyond the grid;
- the poses aim where they say (the face within 12 degrees of the aim) with the trunk taking a real
  share, but not all of it;
- joint limits (`joint_limits.h`): the head on the chest inside the cook's ranges in every pose and blend; on the real
  asset, aimed across the grid, the run-time clamp would change the trunk, neck and head by less than 3 degrees;
- real asset: across the grid the barrel is within half a degree of the aim point, the butt within 7 cm of the pocket, the
  eye within 4 cm of the line of sight (not worse than 1 cm over without the grid), both collarbones lifted by arms() no
  more than `clav_lift_max` and the run-time joint limits changing less than 10 degrees anywhere (aimgrid2);
- real asset: the grid comes and goes with the aim without a pop (no trunk, neck or collar joint turns more than 6 degrees
  in a frame; the weight moves less than 0.35 a frame).
- real asset (aimdown): seen from outside, every gun, standing and walking, aimed (yaw -60 / 0 / +60) and at the ready, the
  view swept +60 .. -90 in 0.5 degree steps: no wrist, elbow or palm moves 3.5 cm or more in a step, and aimed the barrel
  is within half a degree of the crosshair's point down to -55.

## Upright behind a long gun (2026-12-24)

`AnimTuning::stock_weld` 0 (0.3): the neck leans 15 degrees (27), the trunk 4 (9). `WeaponDef::shoulder_pocket` (-0.08, 0.055, -0.09), third person `eye_relief` 0.12 (0.09). Of the pairs tried this is the one that keeps every body's wrists under 25 degrees and the aimed walk without a turn pop. At the ready the player's face is lifted to where they look (`ready_face`).

## The pistol in one hand (2026-12-25)

The owner: "pistol arm position is weird. arm is inside body. maybe when not aiming should wear pistol with just one hand. maybe few
variations". The two-hand low ready drew the upper arms into the chest of a real body. `CharacterAnimationInput::one_hand`
(the player, seen from outside; officers keep both hands on the gun): 0.9 s after an aim, 2.5 s after a shot
(`kOneHandAfter`), never while reloading, the gun is in the trigger hand alone and the other arm is the clip's. Three ways
(`CharacterAnimator::one_hand`, `one_hand_frame`, `carry_hold()`): along the leg in the hand the clip swings (always at a run), low
in front of the hip, up by the shoulder; another each time, and every 9 - 15 s standing. The two-hand ready lies 9 cm
further out (`pistol_hold.h ready_shift`).

THE GUN COMES DOWN AS IT WENT UP: who gives `sight_aim` only while he aims (officers) lost the aim grid and the sight pose in one frame when he
stopped: hands and gun jumped 30 cm. `update()` keeps the last aim until its weight is out and hands it to `update_now()`.
Tests: `[pistol]`. Pictures: `VIBE_TEST_STAGES=0,1300:4t150,2.2,0.2/4t60,2.2,0.2` (the orbit in degrees) with `VIBE_SHOT_SEQ=200,14`.

## The head on the crosshair (third person, not aiming)

In third person the head, neck, chest and eyes turn to the crosshair while the hips go their own way: up to 75 degrees to
either side, 43 up and 46 down (`anim/look_split.h` `kAimUp`, `kAimDown`). With the crosshair behind the back the head stays at
its limit on the side it had. It gives way as the sights come up, and to a seat, a clip, a swim, a fall, a parachute, a talk and
a story scene. The rule is `engine/body_drive.h` `step` (another player's copy of the body runs it too, nothing extra is sent);
the easing is `CharacterAnimator::hold_look`. Pictures: `VIBE_TEST_TPS_AIM=<pitch>,<yaw>,0` with `VIBE_TEST_TPS_ORBIT`.
