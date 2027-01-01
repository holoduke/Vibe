# The game's people beside recorded people (2027-01-01)

The owner: "make animations better by looking at real-life data". Everything here is measured with one tool, `tools/anim/real_gait.py`, which
looks at 17 joints only - the same ones in a recording and in the game - and puts the two side by side.

## The recordings

| set | people used | licence | what it gives |
|---|---:|---|---|
| CMU Graphics Lab motion capture database | 14 subjects, 176 takes | free to use | plain walks, strolls, runs, sprints of very different people |
| 100STYLE, "Neutral" | 1 | CC BY 4.0 | slow walking |
| Bandai-Namco-Research-Motiondataset, "normal" | 1 | CC BY-NC 4.0 | plain walks |
| LaFAN1 | 5 | CC BY-NC-ND 4.0 | walks, runs, sprints, aiming, starts, stops, turns |

Only averages of them are kept, in this file. **No recorded motion is added to the repository by this work**, and nothing made from LaFAN1 may be
(docs/animation/lafan.md). Acted walks (a robot's, a drunk's) are left out; everybody weighs the same, however many takes there are of him.

## What recorded people do

Two seconds at a time where pace and way are even (1.3 s of a run), lengths for a leg of 0.86 m; 10 % / middle / 90 % of the windows, people in brackets.

| | stroll, 0.6 - 1.1 m/s (18) | walk, 1.1 - 1.6 (17) | brisk, 1.6 - 2.2 (7) | jog, 2.5 - 3.5 (7) | run, 3.5 - 5 (6) |
|---|---|---|---|---|---|
| steps a second | 1.3 / 1.6 / 1.7 | 1.7 / 1.8 / 2.0 | 1.8 / 2.0 / 2.3 | 2.4 / 2.6 / 2.8 | 2.4 / 2.7 / 3.1 |
| knee bent most, deg | 64 / 70 / 75 | 68 / 72 / 82 | 71 / 76 / 82 | 99 / 111 / 121 | 114 / 125 / 135 |
| knee under load, deg | 16 / 22 / 29 | 21 / 26 / 33 | 27 / 31 / 40 | 43 / 48 / 54 | 45 / 52 / 58 |
| heel lifted, cm | 15 / 18 / 20 | 15 / 20 / 22 | 16 / 21 / 22 | 27 / 36 / 46 | 39 / 48 / 61 |
| feet apart, cm | 9 / 11 / 18 | 8 / 11 / 16 | 10 / 15 / 19 | 4 / 11 / 16 | 3 / 12 / 16 |
| hips side to side, cm | 5.4 / 7.6 / 10.6 | 4.8 / 6.8 / 10.0 | 3.6 / 7.2 / 11.6 | 2.8 / 5.0 / 9.6 | 2.5 / 5.2 / 9.0 |
| pelvis drops, deg | 5 / 10 / 15 | 7 / 11 / 15 | 7 / 11 / 18 | 8 / 11 / 16 | 10 / 13 / 18 |
| shoulders against pelvis, deg | 8 / 13 / 22 | 14 / 18 / 32 | 18 / 29 / 42 | 28 / 36 / 47 | 31 / 40 / 57 |
| elbow bent, deg | 23 / 33 / 40 | 25 / 31 / 51 | 28 / 37 / 83 | 62 / 98 / 120 | 70 / 93 / 114 |
| trunk forward, deg | -6 / -3 / 5 | -8 / -1 / 7 | -6 / 8 / 16 | 7 / 12 / 18 | 10 / 16 / 26 |

Setting off, stopping and turning (five people): a walk is at its pace 1.2 s after standing still, a run 1.4 s, the trunk about 30 degrees forward
on the way; a walk stops in 1.1 s, a run in 1.5 s over one to three steps; a walker turning 60 - 135 degrees takes 0.9 s, slows to two thirds,
leans 9 degrees into it and his shoulders go 0.24 s before his path.

## What was wrong, and where it came from

Before, the player with empty hands at 1.4 m/s (passers-by gave nearly the same numbers in the game itself):

| | before | now | recorded |
|---|---:|---:|---|
| feet apart, cm | 19 | 13 | 8 - 11 - 16 |
| hips side to side, cm | 3.6 | 7.2 | 4.8 - 6.8 - 10 |
| knee bent most, deg | 61 | 69 | 68 - 72 - 82 |
| heel lifted, cm | 12 | 16 | 15 - 20 - 22 |
| shoulders against pelvis, deg | 36 | 23 | 14 - 18 - 32 |
| elbow, strolling, deg | 11 | 26 | 23 - 33 - 40 |
| a jogger's trailing knee, deg | 96 | 107 | 99 - 111 - 121 |

- **The weight did not go over the standing leg, and the pelvis hardly turned.** A clip's root follows the hips eased over 0.2 s (`offline/retarget.cpp`);
  at two steps a second that leaves HALF of each step's sway and turn in the root, and the game puts its own straight path in the root's place.
  `MotionDatabase::find_sway` works that half out for every frame at load (`StepSway`), and `CharacterAnimator::lower_body` gives it back to the
  hips where the root is dropped, before the blends. The walk loops of passers-by (`npc/walk_ways.h`) get theirs in `action` (`WalkCycle::sway`).
- **The hips twisted to and fro under the chest.** The orientation warp follows the way the clip travels, and that way swung with every step; it follows the
  steady way now (`StepSway::way_*`).
- **The feet came down wide.** The walks' performer is slighter than the game's people (hip joints 14 cm apart against 21); on the game's hips the same leg angles
  put the feet 19 - 21 cm apart. Each foot comes in by up to 4.2 cm in the swing, never nearer to the line of travel than 6 (`AnimTuning::step_in`).
- **The leg swung too straight.** The cook takes 8 degrees off every knee bend (`knee_unbend`: the standing knee was too soft); the swinging knee gets them back
  (`swing_fold`), a runner somewhat more.
- **A stroller's arms hung like sticks**: the slow takes' performer walks with straight elbows; 25 degrees at least (`stroll_elbow`).

Left as they are: the arms swing about a place 5 degrees before the body where recorded people have 9 behind it (the owner, 2026-12-31: arms too far behind look wrong);
the sprint (the recorded ones are speeding up in a small hall).

## Measuring again

```
build_<x>/vibe_animgait.exe motion <set.qanim> --bodies=out.csv scene09_empty scene14_empty scene30_empty      # seconds, without the game
VIBE_DUMP_BODIES=out.csv                                                                                       # the game: every body drawn
python tools/anim/real_gait.py real real.json --mocap=<folder of the recordings>
python tools/anim/real_gait.py game real.json out.csv
```

`VIBE_ANIM_TUNE=recorded=0` plays the walk as it was before. Test: `[people]`.
