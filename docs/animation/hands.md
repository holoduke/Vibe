# Finger motion and grips

The animator fits the wrists to the action and any object in the hands. Free fingers can follow optional motion generated from a finished body take. Weapon placement, trigger contact, steering, explicit gestures and interaction targets remain in the game.

## Local generation

Both tools run offline after setup. Run the commands from the repository root. An existing game build can build the `vibe_hand_source` target. This smaller configuration only needs the CPU animation dependencies and works without the Vulkan SDK. On a multi-configuration generator use the executable under `Release`.

```sh
cmake -S . -B build/hands/cpu -DCMAKE_BUILD_TYPE=Release -DVIBE_GAIT_ONLY=ON
cmake --build build/hands/cpu --target vibe_hand_source --config Release -j 3
source_tool=build/hands/cpu/vibe_hand_source
python3.11 -m venv build/hands/venv
py=build/hands/venv/bin/python
"$py" -m pip install numpy==2.3.5 scipy==1.17.1 torch==2.9.1 trimesh==5.2.5
```

### Free hands from body motion

[HandPrior](https://github.com/AIGAnimation/HandPrior/tree/afa946a20f8a375bbc37692cf3085f0007aa9c6b) takes body motion as input. For a new text prompt, generate and cook the body clip first. The same hand step works on Kimodo clips and our other cooked takes. The generator uses the upstream TorchScript model on CPU. The pinned checkout includes the weights and templates. The Python tool verifies their digests and the upstream Python inputs before loading them. Keep the checkout and generated tracks local pending clarification of redistribution rights.

```sh
git clone https://github.com/AIGAnimation/HandPrior.git build/hands/prior
git -C build/hands/prior checkout --detach afa946a20f8a375bbc37692cf3085f0007aa9c6b
"$source_tool" assets/character/live_motion.qanim list
"$py" tools/anim/handprior.py --source "$source_tool" --threads 2
```

The default writes `assets/character/soldier.qanim.hands` atomically. Restart the game to load it. Set `VIBE_NO_FINGER_TRACKS=1` before launch to compare with procedural fingers. A subset creates a new file and requires an explicit output path. Use this to test a take without replacing the installed table.

```sh
"$py" tools/anim/handprior.py --source "$source_tool" --threads 2 \
  --clips st_wave kimodo_live_talk_e kimodo_walk_easy --out build/hands/test.hands
```

- `vibe_hand_source` samples the game's compressed poses at 30 Hz, including the final key. The converter changes the body axes, units, rest arms and spine chain for Persona. Only local finger turns enter the game. The model's predicted wrist is discarded.
- `DEFAULT` in `tools/anim/handprior.py` selects gestures, conversation, seated poses and locomotion. `CYCLIC` covers the takes the NPC controller wraps even when the asset's loop bit is clear. Add new ambient takes there as appropriate and regenerate. Use `--packs` with the full set of desired input files to include other packs. The game must already load those takes.
- One shared `FNG1` table stores a rig ID, per-take name, compressed animation ID, duration, key count and two sets of 19 quantized turns per key. A checksum covers the entire file. A missing pack or changed take leaves the other matching tracks usable. A damaged table disables the optional layer. A local LaFAN cook can use matching tracks next to the shipped packs.
- Close characters interpolate the two keys around the active clip time and use an upper-body layer's own clock and arm mask when present. Mirroring swaps hands. LOD 2 and 3 skip learned tracks. The game runs no model inference and requires no Python installation.

### Grips on objects

[Handhold](https://github.com/Ozbrett/handhold/tree/3401ae6aff52ded1c08570676bfbb836872234c2) uses the skinned player and the item mesh. The batch command runs in a local headless browser. Use Node 22.12 or newer and Chrome. Set `E2E_CHANNEL` for another installed Playwright channel.

```sh
git clone https://github.com/Ozbrett/handhold.git build/hands/hold
git -C build/hands/hold checkout --detach 3401ae6aff52ded1c08570676bfbb836872234c2
(cd build/hands/hold && npm ci --ignore-scripts --no-audit --no-fund && npm run build)
"$py" tools/anim/handhold.py --source "$source_tool" --shots
"$py" tools/anim/cup_grip.py
diff -u src/anim/cup_grip_data.h build/hands/cup_grip_data.h
```

Inspect `build/hands/grips/summary.json` and the contact images. Handhold can move a hand to clear skin even with search travel and turn set to zero. Weapon results are diagnostic. Applying a displaced wrist would invalidate trigger contact and aiming. The game continues to use the weapon fits below.

The cup is the first shipped grip from this workflow. The converter projects a stable five-finger solution onto the Vibe joints. It solves five bends per body against the skinned mesh and tests the quantized result against the cup, sleeve and lid. Keep the dimensions in `handhold.py` and `carry::kCup` in sync. After changing the prop, rig or cast, regenerate and review the result. To accept it, copy the verified header into `src/anim/cup_grip_data.h` and rebuild. A hand closes before lifting. The object then follows the final drawn palm and returns to the authored path as it lands.

Run `vibe_anim_tests "[tracks],[cup],[freearms],[standarms]"` from the full test build. The cup tests use the actual skinned vertices after body fitting and joint limits. The distance checks sample specific poses and surfaces. They cannot guarantee clearance for every triangle throughout a transition.

## Where a hand goes

- `WeaponDef::grip_r`, `grip_l`: the point of the weapon the palm lies against, in the weapon frame (x right, y up, z towards the viewer). `r_fingers` / `l_fingers` and `r_palm` / `l_palm` give the hand's direction. The wrist is worked back from there and the arm is fitted to it.
- **The right hand** is fixed: each gun model is placed so that its pistol grip lands on `grip_r` (`props.cpp`, `load_gun`'s `place`).
- **The left hand goes under this gun's fore-end.** `load_gun` measures the model: the slice at `grip_l.z`, its lowest point, and the middle of what lies within 3 cm above it (`gun_fore_[0]` the laser, `[1]` the rifle; logged as `viewmodel: <file> fore-end at ...`). `update_player_body` writes it to the animator's `weapon.grip_l` for the gun in the hand. Before this both guns shared one point that lay inside the fore-end, and the hand stood in the gun.
- Not done: the other players' bodies and the NPCs still use the default `grip_l`.

## Fingers

`HandPose` (anim/hand_pose.h): for each of the four fingers the bend of its three joints, how far it is fanned from the middle finger's line, and three numbers for the thumb. `WeaponDef::pose_r` (pistol grip: three fingers wrapped, tighter towards the little finger, the index finger laid on the trigger) and `pose_l` (under the fore-end: fingers up round the far side, the thumb along the near side). A hand without a pose (torch, tablet, free arm) keeps the old rule: one bend for all four fingers.

## Where the weapon is held when not aiming

`WeaponDef::ready_shift_fp` (own view only). `VIBE_READY="x,y,z"` tries another place without a build; `VIBE_ADS` does the same for the aimed weapon.

## Looking at it

- `build/trshot/fp.sh <tag> <weapon 0|2>`: the own view with the gun brought up to the middle of the screen, and a crop of the hands (`VIBE_TEST_WEAPON` picks the gun).
- `VIBE_BODY_FRONT` stands the body in front of the camera but does not draw the gun in its hands: no use for this.
- In the own view most of both hands is hidden by the gun; what shows is the back of the left hand and its thumb. The fingers' bends were set by reasoning, and only what shows was checked in pictures.

- **Fingers on every gun (2026-12-23; the owner: "correct hand positions with all types of guns").** Three things were wrong with the hands of the scanned bodies, seen close up. (1) The little finger of the support hand passed under the fore-end's edge, touched nothing and rolled into a ball: a finger that finds nothing now closes as far as the finger beside it (`anim/character_animator.cpp` arms, `engine/build_fit.cpp` `wrap_fingers`). (2) The little finger of the trigger hand stood out under the grip: every finger was bent about the hand's one axis, so its splay at rest stayed in the fist. Each finger has its own bend axis now, and most of its splay goes as it closes (`AnimationSet::Hand::bf`, `splay`). (3) The index finger's tip was 5 cm beside the trigger, inside the receiver: `WeaponDef::trigger` is the trigger's place on each model (from `grip_r`), and `anim/finger_wrap.h` `point_at` bends and turns the finger so its tip lies there. `VIBE_LOG_GRIP=1` prints the tip's place. Tests: `[buildfit][grip]`.

- **The thumb is taken to what it touches (2026-12-24).** Its joints' bends alone leave it standing off to the side: in a drawing of the joints every fist and every pinch had it sticking
  out. `HandPose::touch` says where its end goes (the first finger's tip, the middle finger's, over a closed fist, beside the hand) and `oppose_thumb` (`anim/hand_wear.h`) turns it at its root
  to there. This skeleton's thumb is long (105 mm, root to tip): it meets a finger that is about half straight, not one bent into a hook. Used by the DJ's grasps and the dancers' hands.

- **Living hands (2026-12-24; the owner: "do finger animation improvements all over the place").** Each layer bent all four fingers alike and left them there: everybody on the street had one and
  the same still hand, and past the second level of detail a flat one. `anim/live_hands.h` holds the shapes and what a hand does that has nothing to do (`idle_hand`: everybody's own way of holding
  it, another every 5 - 10 s, now and then the thumb rubbing the first finger, a drum, a stretch), a hand that lies on a knee or a counter (`lying_hand`) and one round something (`closed_hand`: the
  little finger furthest, the thumb over them). `CharacterAnimator::free_hand_at` puts it on over an action clip and in locomotion, to level 2; the fingers trail behind a swinging arm and close
  loosely in a run. Each gesture has a hand of its own whose fingers move (talk opens and closes, a scratch rakes, a wave ripples). Test `[anim][hands]`.

- **Hands that fit what they do (2026-12-24; the owner: "add more hand animations. make it also relevant and realistic").** A free hand did something of its own whatever the arm was doing: arms crossed, on
  the hip, one hand in the other - the same half open hand. Two things now, both without anything remembered:
  - `anim/hand_sense.h`: the pose itself tells what a hand lies on - the other hand, the other arm, the hip, the belly, the chin, a thigh (seated) - and it takes the shape for that, its palm turned toward it
    (60 % of the way, half a radian at most); weights go smoothly with the distance, so it closes as it arrives. In the air, while its owner has the word (`CharacterAnimationInput::hands_say`, eased), it goes
    with the words: a new shape every phrase (0.8 - 1.7 s: open, eased, thumb to first finger, a flat edge, something held, a pointing finger), wider and the wrist giving on the stressed ones. By place, not by
    clip: a new clip needs nothing.
  - `npc/hand_habits.h`: what takes two hands and a contact, which no clip can give (they miss by a hand's breadth). Who speaks counts his points off on his fingers; who is cold (at night, in snow) rubs his
    palms. Told in the chest's frame, placed by the hold layer (`hold_posed`: the fingers are given, not a closed hand), within 28 m, only for calm people with free hands who stand or sit about.
  - **What idle hands do else is a posture (2027-01-01; the owner: "look at those hands and fingers. Look like zombies").** There were five more habits - a cuff, thumbs, nails, a forearm, fingertips laid
    together - told as points before the chest: nothing was there to touch, and the hands hung bent in the air. Now somebody whose arms hang takes his own wrist and draws the cuff straight, holds an elbow and
    rubs it, or lays his hands together with a thumb that strokes the other, six to nine seconds, on the same legs (`npc/stand_pick.h` `with_visits`, `visit_at`). Each is a row of the postures' table with other
    arms, so `anim/stance.h` lays the hand on THIS body's wrist or elbow, and `anim::stance::Stir` moves it along the arm it lies on. 5 - 18 % of the time; in uniform no elbows.
    To see them: `VIBE_TEST_POSTURE=<number of postures>` and up.
  `VIBE_OLD_HANDS=1`: without both; `VIBE_TEST_HABIT=<kind>` (0: each in turn): everybody does that one. Tests: `tests/test_hand_life.cpp`, `tests/anim/test_stance.cpp`.
    The hands are told in a frame along the TRUNK (`chest_frame`): level before the chest they were inside the belly of who leans back. Fingers that point up are held at the lower chest, not in the lap: there the wrists bent 90 degrees (the anim test allows 62). `VIBE_TEST_HABIT` shows them.

## A hand on a steering wheel

Every driver of a car, a truck, a bus or a speedboat (`CharacterAnimationInput::seat_wheel`; 2026-12-30). The rim lies across the roots of the fingers against the palm, each finger closes on it until it touches (`finger_wrap.h`), and the thumb lies up along the near side (`hand_wear.h` `rim_grip`). All the cars' rims are 32 - 36 mm thick, so this is worked out once per person and kept.

The hand is placed by its **knuckles**, not its wrist, with the palm, fingers, shoulder and arm of the body that is drawn (`own_hand`, `body_rest`): the hero's palm is 3 cm shorter than the canonical skeleton's, and placed by the wrist his fist closed beside every wheel. A trunk whose arms are too short leans in as far as it takes. `VIBE_LOG_GRIP=1` reports each wrist and middle finger from the point of the rim it holds. Test: `[animator]` "at the wheel the body is fitted to the car's seat".

## The arms of who walks and runs

(2026-12-31.) The crowd's ways of walking are clips; what made arms look wrong was the same few things in different ones: an elbow carried out to the side
instead of behind, an upper arm swung up in front as in a march, an elbow bent all the way round the swing, a palm turned to the front, a hand hanging off
its wrist, a chin 10 to 28 degrees over the level. `anim/free_arm.h` (pure functions of one arm) keeps each of them inside what a loose arm does. Inside its range a
value is left as the clip has it, beyond it a part of the excess stays: the swing, its time and who somebody is remain the clip's.

- `CharacterAnimator::ease_free_arms` (`life_layers.cpp`, the last of the walking layers, before the hands that hold something are solved) puts it on, from a slow walk
  up; `AnimTuning::loose_arms` is how much. Only an arm with nothing to do: not one that holds something, lies on a wall, is in a pocket or
  behind the back; one bent over 65 degrees at a walk is at something of its clip's own (`at_work`, followed slowly - a switch per frame made a forearm jump).
- The chin comes no higher than what somebody looks at (`motion_.high`, followed over 0.3 s).
- Fingers (`live_hands.h`): who walks lets the hand hang open, who runs closes it loosely (`kRun`), not to a fist. At rest these fingers stand 35 degrees
  off the hand's line already, so a small bend goes a long way.
- `tests/anim/test_free_arms.cpp` `[freearms]` measures ten ways of walking, five styles and runs of 2.2 to 6.5 m/s, and holds the limits; `VIBE_TEST_ARMS=1` prints the
  table, `VIBE_OLD_ARMS=1` (the game too) shows the clips as they are.
- Who stands, waits, talks or listens (`npc/stand_life.h`) needed none of it: measured the same day, no wrist over 42 degrees, no upper arm over 40 to the side. `[standarms]` holds that.
- `VIBE_NPC_CAM=jog,2.6,75,1.1,0.95` shows somebody who runs and is no soldier; `VIBE_TEST_BLAST=1650,575,380` with the player at (1618, 43.5, 540) makes the people of the service station run (a filmed run does not pass `VIBE_TEST_FIRE` on).

## Against the back of a seat (2026-12-31)

A guest in the diner's booth leaned through its back: the sitting clips hold the neck 19 to 33 cm behind the hips (made on a chair with a low, soft back), the booth's back stands
upright 12 cm behind the seat. Now the back of what somebody sits on is measured, and he leans against that.

- `systems/seat_back.h` (`people/seat_back.cpp`): three rays into the still solids behind the seat, at 20, 34 and 48 cm up. Inside a box (furniture whose solid is one block): an upright
  back 12 cm behind. Nothing there: 17 cm, about as the clips have it. In a vehicle: 20 cm, leaning. It looks again every 2 s while it finds nothing (a place's solids load later than its people).
- `anim/seat_rest.h` is the reckoning (`surface`, `over`, `turn`), `CharacterAnimator::seat_rest_layer` (`life_layers.cpp`, after the clips) turns the hips, the spine and the chest forward by no more
  than what is through the back, **each with that turn taken out again in what it carries**: turned as one piece he tipped 20 cm forward over the table. The face comes no lower than level, and hands that lay
  in the lap stay there.
- `tests/anim/test_free_arms.cpp` `[seatlean]`: every sitting clip against five backs (`VIBE_TEST_SEAT=1` prints the table). `VIBE_LOG_SEAT_BACK=1` says what each back was found to be, `VIBE_NO_SEAT_BACK=1` is as before.
