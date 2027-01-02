# Movement quality review

## Recommendation

Keep ozz-animation for clip playback, motion matching for ordinary movement and MotionBricks for selected actions. The shipped set already has 451 clips. The biggest visible discontinuities in the measured runs come from ground contact, abrupt changes of direction and overlapping pose layers. Changing the clip player alone would leave those systems in place.

Use AnimLab for interactive playback and the CPU gait report for repeatable comparisons. For authoring, use Blender to inspect the retargeted skeleton from the front and side, edit short transition clips and check planted feet against a reference floor. The current import path accepts BVH. Validate joint names, axes, rest pose and scale through the existing retargeter before adding clips. See [the animation guide](guide.md) and [locomotion data](locomotion_data.md).

## Run on a laptop

From the repository root, with CMake 3.24 or newer and a C++20 compiler, run the following. First configuration fetches GLM and ozz-animation. No Vulkan device is needed.

```sh
cmake -S . -B build-gait -DVIBE_GAIT_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-gait --target vibe_gait_report --config Release -j 6
build-gait/vibe_gait_report assets/character/soldier.qanim > movement.csv
build-gait/vibe_gait_report assets/character/soldier.qanim --only=hill --raw-contact > raw-hills.csv
build-gait/vibe_gait_report assets/character/soldier.qanim --only=pose
```

Multi-configuration generators put the executable in the Release subdirectory. Pass the locally cooked .qanim as the first argument to compare animation sets. The report writes clip availability to stderr. The optional switches `--blend=0.11` and `--pivot=0.15` override the base transition half-life and pivot duration in seconds. Use `--raw-contact` to disable both the slope and support changes in the harness. Other animator changes remain active.

## Player tester

After building the gait report, run these commands from the repository root.

```sh
python3 tools/anim/player_preview.py build-gait/vibe_gait_report build/player.html
open build/player.html
```

The generated file works offline in a WebGL 2 browser. Its 19 movements use the soldier mesh, head and atlas. The browser replays the runtime skinning matrices at 60 Hz. It uses simplified lighting, materials and ground guides. The camera follows the root. Drag to orbit, scroll to zoom, press Space to pause and use the arrow keys to step. Lock facing keeps the body oriented toward a fixed camera angle during turns. Use the skeleton overlay to compare both shoulders and inspect knee bends. The prop toggle hides the object without changing the pose.

Regenerate after changing animator code or assets. For a smaller file, pass `--only walk --only pose_level --only rotate360`. Use `--asset PATH` for another cook on the same rig. A URL ending in `?scene=pose_level&frame=90` pauses at frame 90. Use `--baseline` to disable the balance and pivot changes for a comparison.

### MotionBricks in the tester

The report can run NVIDIA's MotionBricks model as the game's player does (see [MotionBricks](motionbricks.md)). No Vulkan device is needed: the model runs on the CPU. Configure the report with the model, fetch the weights once (0.72 GB into `assets/mbricks`, needs `uv`) and add `--mbricks` to the tester.

```sh
cmake -S . -B build-gait -DVIBE_GAIT_ONLY=ON -DVIBE_GAIT_MBRICKS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-gait --target vibe_gait_report --config Release -j 6
bash tools/anim/mbricks_weights.sh build-gait
python3 tools/anim/player_preview.py build-gait/vibe_gait_report build/player.html --mbricks
```

Each movement then has up to two more entries under Animation. "MotionBricks · Selective" is the game's default policy and only appears where the policy hands the body to the model, which in the 19 movements is the stairs. "MotionBricks · Every move" gives the model every move on foot. The readout shows the model's weight per frame. The scene walks are left to the matcher.

The report itself takes `--mbricks[=DIR]` and `--mbricks-mode=1|2`, and its `--frames` file has the weight in the `mbricks` column. The planner runs without its worker thread here: every call is made inside the frame that asks for it, so a slow call never arrives late as it can in the game.

For a synchronized before and after skeleton view, run the following. Repeat the last option with additional scenario names and trace pairs to add more replays. The inventory lists entry frames, support counts and integrated heading per clip. Long takes can contain several turns that cancel in the total.

```sh
report=build-gait/vibe_gait_report
asset=assets/character/soldier.qanim
"$report" "$asset" --inventory > build/clips.csv
"$report" "$asset" --only=turn180 --tune=balance_walk:0 --frames=build/before.csv
"$report" "$asset" --only=turn180 --frames=build/after.csv
python3 tools/anim/compare_motion.py build/compare.html --pair turn180 build/before.csv build/after.csv
```

## Local capture comparison

This local evaluation uses the Ubisoft La Forge LaFAN1 data under CC BY-NC-ND 4.0. Keep the derived cache and any tester containing these poses local. See [the dataset notes](lafan.md) for attribution and restrictions.

```sh
cmake -S . -B build-gait -DVIBE_GAIT_ONLY=ON -DVIBE_GAIT_COOK=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-gait --target vibe_gait_report vibe_animcook -j 6
bash tools/anim/lafan_fetch.sh
mkdir -p cache/anim
capture=cache/anim/soldier_lafan_v6_preview.qanim
build-gait/vibe_animcook --lafan assets/lafan/lafan1.zip assets/character/soldier.qanim "$capture"
python3 tools/anim/player_preview.py build-gait/vibe_gait_report build/shipped.html
python3 tools/anim/player_preview.py build-gait/vibe_gait_report build/player.html --asset "$capture" --compare build/shipped.html
```

Press B or select Before to compare the same frame and camera angle. This recipe compares the two databases with the current animator. Supply a tester saved before a code change to include that change in the comparison. The shipped set has 451 clips. The local v6 set has 760 and includes four standing performances. Add `--performers` when generating the tester to compare them. Performer 3 is the player default. Older assets fall back to the original capture or the procedural pose. The runtime samples the interior of this pose in both directions to avoid a visible jump between its endpoints. The standing transition test checks both databases when available.

## Local Kimodo tests on Apple Silicon

The three experimental actions are generated on the CPU using sparse body keyframes. This path needs the NVIDIA motion checkpoint only. The optional text path also needs the local LLM2Vec adapters and an approved copy of Meta Llama 3 8B Instruct. See [Kimodo installation](https://github.com/nv-tlabs/kimodo/blob/main/docs/source/getting_started/installation.md). The generation script sets Hugging Face and Transformers to offline mode and disables remote text encoding. The optional `--text` flag adds the scripted descriptions to the keyframes after all the required weights are cached.

Both text modes use `tools/anim/kimodo_encoder.py` on CPU. It reads one Llama projection at a time from the cached safetensors, applies both LoRA updates to the activations, and keeps only the pooled prompt vectors for Kimodo. This avoids merging the full model into RAM. It reads roughly 15 GB per prompt, so keep the cache on fast local storage. The streamed path uses float32 calculations and may differ numerically from the upstream bfloat16 encoder. Use the pinned dependency versions below.

For a new environment, install the following from the repository root. This downloads dependencies and the motion checkpoint. The tested Kimodo revision was `e1c219c99b4b94ba48be1fb6a1cbc64ecee4c954`.

```sh
git clone https://github.com/nv-tlabs/kimodo.git build/kimodo
git -C build/kimodo checkout e1c219c99b4b94ba48be1fb6a1cbc64ecee4c954
uv venv --python 3.11 build/kimodo-env
uv pip install --python build/kimodo-env/bin/python torch==2.9.1 'numpy<2.4' scipy transformers==5.1.0 peft==0.18.1 hydra-core einops boto3 bvhio trimesh pillow pydantic
build/kimodo-env/bin/hf download nvidia/Kimodo-SOMA-RP-v1.2
```

For optional text conditioning, first obtain [access to the base model](https://huggingface.co/meta-llama/Meta-Llama-3-8B-Instruct). Sign in locally with a read token from that account. The downloads only need to run once.

```sh
build/kimodo-env/bin/hf auth login
build/kimodo-env/bin/hf download meta-llama/Meta-Llama-3-8B-Instruct --include '*.json' '*.safetensors' 'tokenizer*'
build/kimodo-env/bin/hf download McGill-NLP/LLM2Vec-Meta-Llama-3-8B-Instruct-mntp
build/kimodo-env/bin/hf download McGill-NLP/LLM2Vec-Meta-Llama-3-8B-Instruct-mntp-supervised
```

Append `--text` to the generation command below to use the cached encoder.

To generate a single three-second clip from a description without pose constraints, use a separate output directory. The script writes `kimodo_prompt.bvh` and its converted counterpart under `smplh/`. Reusing the directory replaces the previous prompt clip.

```sh
PYTHONPATH="$PWD/build/kimodo" OMP_NUM_THREADS=5 build/kimodo-env/bin/python tools/anim/kimodo_local.py build/kimodo-walk --prompt "A person walks forward and comes to a gentle stop."
```

With the v6 capture and the two CMake targets above, regenerate the tester locally. The script exports SOMA BVH, converts to the 22-joint skeleton and leaves the motion database untouched. The cooker writes a separate test asset.

```sh
PYTHONPATH="$PWD/build/kimodo" OMP_NUM_THREADS=5 build/kimodo-env/bin/python tools/anim/kimodo_local.py build/kimodo-takes
build-gait/vibe_animcook --kimodo build/kimodo-takes/smplh cache/anim/soldier_lafan_v6_preview.qanim build/kimodo.qanim
python3 tools/anim/player_preview.py build-gait/vibe_gait_report build/player.html --asset build/kimodo.qanim --kimodo --performers
```

Select Settle, Look around or Dip & recover. Generated body only shows the retargeted motion after joint limits and foot cleanup. The default preview adds the game's arm layer with a short smoothing pass on the fitted arm rotations. The preview contains 22 scenes. The game does not automatically select these experimental actions.

### Animation choices in the player

The Animation menu remembers a separate choice for each activity in the browser. The number beside each activity counts available choices. Before temporarily shows the comparison recording when one was packaged. The selections affect the preview only.

To reproduce the expanded editor, generate the walk above and run these commands after the three keyframe takes have been cooked. The filename of each converted take determines its preview ID.

```sh
export PYTHONPATH="$PWD/build/kimodo" OMP_NUM_THREADS=3
build/kimodo-env/bin/python tools/anim/kimodo_local.py build/kimodo-still --prompt "A person stands still and waves with their right hand."
build/kimodo-env/bin/python tools/anim/kimodo_local.py build/kimodo-aimwalk --prompt "A video game character walks steadily forward with short even steps, holding both arms up in a two-handed aiming pose and looking straight ahead throughout the walk."
mkdir -p build/kimodo-extra
cp build/kimodo-walk/smplh/kimodo_prompt.bvh build/kimodo-extra/kimodo_walk_stop.bvh
cp build/kimodo-still/smplh/kimodo_prompt.bvh build/kimodo-extra/kimodo_wave.bvh
cp build/kimodo-aimwalk/smplh/kimodo_prompt.bvh build/kimodo-extra/kimodo_aim_walk.bvh
build-gait/vibe_animcook --kimodo build/kimodo-extra build/kimodo.qanim build/kimodo-six.qanim
python3 tools/anim/player_preview.py build-gait/vibe_gait_report build/player.html --asset build/kimodo-six.qanim --kimodo --performers --prompts --library assets/character/soldier.qanim
```

Add `--compare build/player-v5.html` if you have the earlier recording. Walk and Start & stop both offer the generated stop. Idle includes the wave. Walk and Aim while walking both include the generated moving aim. For this take use Generated body only to inspect the retargeted motion without the game arm layer.

## What changed

- The controller checks the previous surface and the tangent before following a small descent. Steep slopes retain the existing walkability limit. The animator probes the capsule footprint and bridges brief support gaps independently of the camera position. Real takeoffs and sustained drops still release contact.
- Feet ease out of terrain correction over the final quarter of their reach. An abrupt change at the leg's reach limit used to move the target from 40 cm back to zero.
- Fast walking turns get a longer blend on level ground. A single longer blend everywhere made the running strafe reversal worse. Third-person pose changes retain velocity through interruptions. Captured spine rotations blend from the original locomotion pose for each joint.
- The harness now replays vertical camera movement. Older offline vertical sweep results did not exercise the requested pitch. Two new scenarios repeat and interrupt a third-person pose while stationary and walking.

## Measured on the bundled soldier

Physics ran at 120 Hz and animation at 60 Hz. Each row compares the relevant change against the same scenario. The two pose rows compare the original and revised transition easing on the new scripts.

| Measurement | Before | After |
|---|---:|---:|
| Flight entries across 36 hill runs | 17 | 0 |
| Time in airborne poses across those runs | 15.12 s | 0 s |
| Flight entries on 80 cm and 150 cm drops | 1 each | 1 each |
| Planted-foot slide on walking half-turn | 11.65 cm/s | 1.90 cm/s |
| Standing pose transition peak | 9.30 cm | 7.17 cm |
| Walking pose transition peak | 9.20 cm | 7.23 cm |

The pose peak is the largest frame-to-frame change in joint displacement, measured in model space. It is a proxy for abrupt movement. Compare it with the worst joint, rotational peaks, contact duration and visual playback. The controller's off-ground time can stay high on steep slopes even with zero flights. It reports walkability, which differs from visual contact.

The balance pass adds knee compression on braking, support-side weight shift, shoulder and neck compensation and swing clearance on rising ground. Walking reversals retain the planted foot longer. Running cuts with a steady view release the foot earlier. Against the preceding pass, walking half-turn slide fell from 8.43 to 1.90 cm/s. Running strafe reversal peak displacement change fell from 30.91 to 19.89 cm, with slide increasing from 0.002 to 0.09 cm/s. The slower strafe showed a higher peak angular change, from 16.74° to 19.89° per frame². Playback is important when assessing these tradeoffs.

## Remaining priorities

1. Inspect the 10° ramp reversal (17.36 cm/s planted slide), running strafe reversal (19.89 cm peak) and running half-turn (31.22 cm at the left foot). Capture dedicated left and right deceleration, plant, turn and push-off clips where the database lacks a clean match. Compare at the controller's actual speeds.
2. Replay the standing vertical sweep and interrupted poses from front and side. The standing sweep still showed a 24.47° peak change in left-hand rotation per frame. Check shoulders, wrists, head and torso together on each body build. Compare the shipped fallback with the local capture.
3. Compare the rendered player with the offline report in AnimLab. The CPU harness runs the real animator and a simulation of the controller. It estimates MotionBricks policy decisions without executing the learned planner. Record actual handoffs, contact changes and world-space foot drift in the game before changing the planner's scope. Check moving platforms, irregular rocks, diagonal descents and landing after a jump.

## Pose review and generated run

The preview records the animator's skinning matrices in `src/anim/gait_harness.cpp`. The renderer can subsequently fit other body proportions, apply joint limits and re-fit the arms in `src/engine/vk_engine/player_body.cpp`. Check the final character in game before accepting a change across body types.

Three reasons a smooth clip could still look wrong emerged in the shoulder review.

- The LaFAN choice supplies a standing upper body over the current gait. The original walk neck rotation, captured spine and authored grid can compound the tilt. The scripted walking test also requests a downward view of 0.35 radians. Compare a level walk with a level stand before drawing conclusions about posture.
- The generated action path skips the captured spine layer. A limit on additional shoulder lift cannot undo a shrug already in the source. In the generated run, the raw left upper arm joint came within about 1 cm of neck height. In the fitted version both joints stayed 7.9–9.3 cm below the neck. These are measurements on this rig, not universal targets.
- The performer test in `tests/anim/test_gait.cpp` checks smoothness during a standing hold and joint positions during two walking holds. It can skip when local clips are missing. It cannot certify mesh clearance, interrupted blends or generated actions. Compare the same take, frame and camera from front and side, inspect entry and exit, then check an entire cycle and its wrap. The tester now offers Before only for the selected take's own recording.

### Reproduce Run → Kimodo · Aim & run

Start from the six-take test asset described above. The three-second seed 23 source slows down. The loop script selects three steady strides at 30 Hz, overlaps nine frames of matching motion and preserves forward travel. Its frame indices are specific to this recording. Check them again if the model, prompt or seed changes.

```sh
export PYTHONPATH="$PWD/build/kimodo" OMP_NUM_THREADS=3 HF_HUB_OFFLINE=1
build/kimodo-env/bin/python -u tools/anim/kimodo_local.py build/kimodo-aimrun --prompt "A video game character is already running forward at a steady fast pace, holding both arms up in a two-handed aiming pose and looking straight ahead. The runner takes quick springy strides, alternating legs, and keeps running straight through the end."
build/kimodo-env/bin/python tools/anim/kimodo_run_loop.py build/kimodo-aimrun/smplh/kimodo_prompt.bvh build/kimodo-run-only/kimodo_aim_run.bvh
build/gait/vibe_animcook --kimodo build/kimodo-run-only build/kimodo-six.qanim build/kimodo-seven.qanim
python3 tools/anim/player_preview.py build/gait/vibe_gait_report build/player.html --asset build/kimodo-seven.qanim --kimodo --performers --prompts --aim-run --library assets/character/soldier.qanim
```

The packaged loop lasts 1.4 seconds at about 4.34 m/s. Generated body only shows the retargeted loop before the game arm layer. The full source remains in `build/kimodo-aimrun`. The cook reported uneven contact estimates (26% left, 9% right). Verify foot planting under controller movement before adopting this as gameplay locomotion.

## Gameplay integration

The third-person player uses the Kimodo walk and run on the spine and shoulders during forward aimed movement. The game still owns the hips, foot contacts, terrain adaptation and head direction. The animator measures thigh motion to correct the playback phase, fades between the two recordings with speed, and fades out for stops and direction changes. Standing poses retain the existing capture selection. First-person animation is unchanged. The shared movement rule now gives Shift plus aim a 4 m/s run in either camera mode, with aim alone walking at 1.8 m/s. Multiplayer peers should use the same build for consistent movement prediction.

The optional pack contains two moving aim clips, five traversal clips and their rig. It is appended after the shipped or local LaFAN database at load time. Explicit VIBE_ANIM_ASSET overrides use their own clips. Set VIBE_ANIM_TUNE=moving_aim=0 to disable the local player's new torso layer for comparison. No model or network access is needed for playback.

### Traversal and recovery

Tap the crouch binding (Left Ctrl by default) while moving forward above 3.45 m/s on the ground to slide. Momentum decays over 0.94 seconds. A wall, jump or loss of ground ends the slide. Holding the key keeps the player crouched after the slide. The standing collision hull stays in use.

After 2.4 m of descent the third-person pose prepares for impact. At least 4.4 m of descent and a downward speed over 12 m/s trigger a hands-down landing and automatic rise. It takes 1.06 seconds from there and up to 1.54 from 9.4 m; movement returns for the last 0.36 seconds, while the clip fades over the last 0.42. (2026-12-25: one clip giving way to another - falling, landing, getting up, walking - is carried over by the inertializer instead of dropping to nothing for a frame; the pose lies between two ticks of the world as the body does; crouching is a critically damped spring; the third-person camera keeps half of the falling speed at a landing and settles in a quarter of a second.) A single rise over 21 cm through 51 cm blends in a step. Sustained uphill travel above roughly 39 degrees slows the player and alternates hand plants on the sampled terrain. The existing collision rules determine what is traversable.

Rebuild from the converted takes above and a local Kimodo install with cached SOMA weights. The generator uses sparse pose constraints and a bounded model correction on CPU. To inspect the resulting motions, run the gait report below with high_drop, step_up, hill50_up_run, hill60_up_sprint or running_slide as the scenario.

```sh
PYTHONPATH="$PWD/build/kimodo" OMP_NUM_THREADS=3 HF_HUB_OFFLINE=1 build/kimodo-env/bin/python tools/anim/kimodo_traversal.py build/traversal
cp build/kimodo-run-only/kimodo_aim_run.bvh build/kimodo-extra/kimodo_aim_walk.bvh build/traversal/smplh/
build/gait/vibe_animcook --kimodo-pack build/traversal/smplh assets/character/soldier.qanim assets/character/player_motion.qanim
build/gait/vibe_gait_report assets/character/soldier.qanim --motion-pack=assets/character/player_motion.qanim --only=moving_aim --frames=build/gameplay.csv
```

In the tester choose Run → Game · Aim walk → run → stop. Before plays the same controller inputs without the moving torso layer. The separate Kimodo takes show the original generated strides. The eight-second controller replay measured 1.04 cm/s planted foot slide on the shipped set and 1.84 cm/s on local LaFAN v6, unchanged with the layer disabled. The offline replay does not run Vulkan's final body fitting.

## Thrown legs, dragged feet and a body with weight (2026-12-25)

Measured with `vibe_gait_report --details` before and after, on the shipped set (the player's tuning), the locally cooked LaFAN set and the NPC tuning (`--npc`, new). A pop is the largest change of a joint's step from one frame to the next in cm. The new column `pop_frames` counts the frames over 7 cm, since one worst frame says little about a run. `pop_s` says when the worst one was.

| set, all 105 scenarios | mean worst pop | highest pop | frames over 7 cm | mean slide cm/s | takes/s |
|---|---|---|---|---|---|
| shipped | 8.4 -> 6.4 | 22.4 -> 10.9 | 690 -> 190 | 0.73 -> 0.44 | 2.19 -> 1.61 |
| LaFAN | 8.2 -> 6.4 | 17.7 -> 12.7 | 635 -> 194 | 1.42 -> 1.25 | 2.07 -> 1.48 |
| NPC tuning | 8.4 -> 6.4 | 22.7 -> 11.1 | 685 -> 189 | 1.28 -> 0.49 | 2.22 -> 1.64 |

What was wrong, and what it is now (`AnimTuning`, `MatcherParams`):

- **A running turn about** has no captured take that fits, so each search went by the path alone and hopped four or five times in a third of a second to whatever leg came with it. On the shipped set the pose keeps half its say there (`fallback_pose_weight`). The LaFAN set has a run for nearly every way to go, so the player searches it by the path alone: holding on to the pose there kept takes that went the wrong way (its strafe slid 8 cm/s, a stop looked 15 degrees up).
- **The pivot take hardly travels**, so its little steps were stretched up to four times and its direction, near zero, swung the hips round. The stretch of a slow take is capped (`slow_clip_stride`) and the legs' turn is a spring with a top speed (`warp_halflife`, `warp_max_rate`).
- **A foot let go, or a new take,** moved the free foot in one frame. It now follows with a bounded acceleration and what is left dies away (`carry_*`). At touchdown the foot stands where it is drawn.
- **A steady sprint** changed between near-identical takes every quarter second. It keeps the one it is in (`sprint_keep_ratio`).
- **Downhill** the higher ground behind the body lifted the heel into the hip (`heel_ground`).
- **Coming to rest** over a foot still held far off, the leg stood stiff and the foot scraped. The hips come down to it (`sink_reach`, `sink_max`). A recovery step lands in the world and is lifted for the way it has to go at every moment (`step_clear`), at most 8 cm; before, its lift followed the clock and a foot pulled off its place crossed the ground low. A foot let go at 15 cm or more steps (was 20: at a run it was dragged first), and a step that a start cuts short is not begun again at once.
- **A running turn about on the LaFAN set** stands on its planted foot again: a foot still being carried lands where it is drawn, up to 10 cm further than what it carries (`carry_plant`).
- **A flight** started at the first frame of its take and hurried from there. It starts where the speed puts it.
- **Life:** the weight goes 3 cm over the standing leg (was 2.2), the head goes first into a turn (`turn_lead`), the body carries on about a centimetre at a stop and comes back once (`settle`, not for the player, who has `player_motion.h`), and breathing is quicker after effort.

The 15 worst before:

| scenario | pop | now | slide | now | turn | now | takes/s | now |
|---|---|---|---|---|---|---|---|---|
| lab_turn180 | 22.4 | 10.2 | 0.5 | 0.5 | 30.6 | 29.6 | 3.2 | 3.2 |
| lab_strafe | 20.6 | 8.5 | 0.8 | 0.2 | 23.9 | 21.1 | 3.2 | 3.1 |
| lab_ramp20 | 18.1 | 6.4 | 8.0 | 1.2 | 35.9 | 15.8 | 2.8 | 3.0 |
| lab_turn90 | 17.1 | 8.4 | 1.2 | 1.3 | 24.6 | 25.5 | 3.8 | 3.7 |
| hill20_down_sprint | 16.7 | 7.6 | 0.0 | 0.0 | 21.6 | 16.8 | 3.8 | 0.8 |
| lab_start_stop | 15.5 | 7.3 | 1.4 | 0.9 | 29.0 | 17.5 | 2.1 | 2.1 |
| lab_ramp10 | 15.2 | 8.6 | 4.8 | 3.2 | 24.4 | 20.3 | 2.9 | 2.9 |
| strafe_run | 14.5 | 5.8 | 0.1 | 0.0 | 19.7 | 11.3 | 2.8 | 2.7 |
| rock80_run | 14.2 | 10.2 | 0.6 | 0.0 | 21.9 | 21.5 | 2.5 | 2.5 |
| hill35_across_sprint | 13.7 | 8.6 | 0.0 | 0.0 | 17.9 | 18.7 | 3.8 | 0.8 |
| lab_backpedal | 13.6 | 6.2 | 1.4 | 0.8 | 28.3 | 16.3 | 1.6 | 1.6 |
| running_slide | 13.4 | 7.8 | 0.0 | 0.9 | 29.1 | 15.0 | 4.7 | 3.7 |
| lab_stairs | 13.4 | 9.1 | 2.6 | 3.2 | 25.7 | 23.6 | 2.4 | 2.5 |
| strafe | 12.7 | 6.3 | 0.6 | 0.3 | 19.5 | 16.0 | 1.7 | 1.8 |
| ledge150_run | 12.7 | 10.6 | 0.0 | 0.0 | 19.8 | 20.2 | 2.5 | 2.5 |

Worse than before (slide by over 0.5 cm/s, pop by over 1 cm or turn by over 3 degrees):

| scenario | pop | now | slide | now | turn | now | takes/s | now |
|---|---|---|---|---|---|---|---|---|
| sprint | 8.1 | 8.3 | 0.0 | 0.0 | 14.7 | 18.8 | 3.8 | 1.0 |
| downhill25 | 8.1 | 6.1 | 2.9 | 3.5 | 21.7 | 15.0 | 1.8 | 1.8 |
| running_slide | 13.4 | 7.8 | 0.0 | 0.9 | 29.1 | 15.0 | 4.7 | 3.7 |
| hill20_up_sprint | 9.3 | 10.0 | 0.0 | 0.0 | 19.4 | 23.3 | 3.8 | 0.8 |
| hill30_up_sprint | 8.3 | 10.2 | 0.0 | 0.0 | 15.0 | 23.7 | 3.8 | 0.8 |
| hill30_across_sprint | 9.1 | 8.6 | 0.0 | 1.2 | 16.4 | 18.6 | 3.8 | 0.8 |
| hill35_up_sprint | 8.3 | 10.1 | 0.0 | 0.0 | 15.3 | 23.3 | 3.8 | 0.8 |
| hill35_down_sprint | 8.9 | 8.7 | 0.0 | 0.0 | 16.8 | 20.9 | 3.8 | 0.8 |
| hill40_up_sprint | 8.3 | 9.8 | 0.0 | 0.0 | 14.7 | 22.7 | 3.8 | 0.8 |
| hill40_across_sprint | 11.4 | 8.7 | 0.0 | 0.0 | 15.5 | 18.7 | 3.8 | 0.8 |
| hill50_up_sprint | 8.4 | 9.7 | 0.0 | 0.0 | 15.1 | 22.4 | 3.8 | 0.8 |
| hill60_up_sprint | 8.3 | 9.7 | 0.0 | 0.0 | 14.8 | 22.5 | 3.8 | 0.8 |
| hill60_down_sprint | 8.3 | 8.3 | 0.0 | 0.0 | 14.7 | 18.8 | 3.8 | 0.8 |
| scene_turn_place | 2.9 | 4.0 | 0.5 | 0.1 | 7.3 | 10.3 | 0.0 | 0.0 |
| scene_aside14 | 2.7 | 5.5 | 1.9 | 0.6 | 8.5 | 14.6 | 2.3 | 2.3 |
| scene_aside14_fwd | 3.1 | 5.6 | 1.2 | 0.7 | 7.8 | 14.6 | 2.6 | 2.6 |
| lab_sprint | 8.1 | 8.3 | 0.0 | 0.0 | 14.7 | 18.8 | 3.7 | 0.8 |
| lab_stairs | 13.4 | 9.1 | 2.6 | 3.2 | 25.7 | 23.6 | 2.4 | 2.5 |

The LaFAN set, the one the player plays on a machine that has it. Its 15 worst before, then what is worse than before:

| scenario | pop | now | slide | now | turn | now | takes/s | now |
|---|---|---|---|---|---|---|---|---|
| lab_strafe | 17.7 | 7.9 | 0.4 | 0.0 | 25.4 | 20.5 | 1.9 | 1.9 |
| strafe | 16.8 | 6.7 | 2.3 | 0.6 | 31.2 | 15.5 | 1.0 | 1.0 |
| hill20_down_sprint | 16.7 | 7.6 | 0.0 | 0.0 | 21.6 | 16.8 | 3.8 | 0.8 |
| strafe_run | 16.5 | 5.1 | 1.8 | 0.0 | 27.6 | 20.5 | 2.3 | 2.3 |
| rock80_run | 15.8 | 10.2 | 0.0 | 0.0 | 23.2 | 19.5 | 1.2 | 1.2 |
| run_start_stop | 15.4 | 9.2 | 0.5 | 0.0 | 28.7 | 21.4 | 1.0 | 1.0 |
| lab_start_stop | 15.4 | 9.2 | 0.7 | 0.5 | 28.7 | 21.4 | 1.6 | 1.6 |
| hill35_across_sprint | 13.7 | 8.6 | 0.0 | 0.0 | 17.9 | 18.7 | 3.8 | 0.8 |
| running_slide | 13.4 | 7.9 | 0.0 | 1.7 | 29.1 | 16.1 | 4.7 | 2.7 |
| hill60_down_run | 12.7 | 8.0 | 0.0 | 0.0 | 33.4 | 21.3 | 1.8 | 1.8 |
| lab_stairs | 12.4 | 8.1 | 2.9 | 0.8 | 30.4 | 22.2 | 1.9 | 1.9 |
| lab_ramp20 | 12.4 | 6.1 | 2.7 | 3.5 | 25.4 | 20.1 | 2.5 | 2.5 |
| lab_ramp10 | 12.4 | 6.2 | 1.4 | 1.5 | 25.3 | 20.3 | 2.5 | 2.5 |
| hill50_across_run | 12.4 | 6.3 | 2.9 | 3.0 | 32.8 | 18.0 | 1.8 | 1.8 |
| hill30_down_sprint | 12.2 | 8.5 | 0.0 | 0.0 | 17.3 | 20.1 | 3.8 | 0.8 |

| scenario | pop | now | slide | now | turn | now | takes/s | now |
|---|---|---|---|---|---|---|---|---|
| sprint | 8.1 | 8.4 | 0.0 | 0.0 | 14.2 | 18.9 | 3.8 | 1.0 |
| turn180 | 10.1 | 12.2 | 1.0 | 0.7 | 18.3 | 18.2 | 2.5 | 2.5 |
| downhill25 | 7.6 | 5.0 | 2.6 | 3.5 | 21.5 | 17.0 | 2.5 | 2.5 |
| running_slide | 13.4 | 7.9 | 0.0 | 1.7 | 29.1 | 16.1 | 4.7 | 2.7 |
| moving_aim | 10.8 | 11.4 | 0.0 | 0.1 | 16.2 | 20.1 | 1.6 | 1.6 |
| hill30_up_sprint | 8.3 | 10.2 | 0.0 | 0.0 | 15.0 | 23.7 | 3.8 | 0.8 |
| hill30_down_run | 8.1 | 5.2 | 5.9 | 8.0 | 23.3 | 17.2 | 1.8 | 1.8 |
| hill30_across_run | 7.1 | 5.1 | 2.0 | 2.6 | 20.8 | 18.5 | 1.8 | 1.8 |
| hill30_across_sprint | 9.1 | 8.6 | 0.0 | 1.2 | 16.4 | 18.6 | 3.8 | 0.8 |
| hill35_up_sprint | 8.3 | 10.1 | 0.0 | 0.0 | 15.3 | 23.3 | 3.8 | 0.8 |
| hill35_down_sprint | 8.9 | 8.7 | 0.0 | 0.0 | 16.8 | 20.9 | 3.8 | 0.8 |
| hill35_across_run | 8.6 | 5.1 | 1.6 | 3.1 | 24.5 | 18.2 | 1.8 | 1.8 |
| hill40_up_sprint | 8.3 | 9.8 | 0.0 | 0.0 | 14.7 | 22.7 | 3.8 | 0.8 |
| hill40_across_sprint | 11.4 | 8.7 | 0.0 | 0.0 | 15.5 | 18.7 | 3.8 | 0.8 |
| hill50_up_sprint | 8.4 | 9.7 | 0.0 | 0.0 | 15.1 | 22.4 | 3.8 | 0.8 |
| hill60_up_sprint | 8.3 | 9.8 | 0.0 | 0.0 | 14.8 | 22.5 | 3.8 | 0.8 |
| hill60_down_sprint | 8.3 | 8.3 | 0.0 | 0.0 | 14.7 | 18.8 | 3.8 | 0.8 |
| hill60_across_run | 11.7 | 6.9 | 35.6 | 37.6 | 32.2 | 19.8 | 1.8 | 1.8 |
| scene_turn_place | 2.9 | 4.0 | 0.5 | 0.1 | 7.3 | 10.3 | 0.0 | 0.0 |
| scene_aside14 | 2.8 | 5.5 | 1.8 | 0.6 | 9.1 | 14.6 | 2.3 | 2.3 |
| lab_sprint | 8.1 | 8.4 | 0.0 | 0.0 | 14.2 | 18.9 | 3.7 | 0.8 |
| lab_turn90 | 10.4 | 12.7 | 0.7 | 2.0 | 21.6 | 28.4 | 3.0 | 3.0 |
| lab_ramp20 | 12.4 | 6.1 | 2.7 | 3.5 | 25.4 | 20.1 | 2.5 | 2.5 |

Why: a sprint now stays in one take (`hy_sprint_s37`), and the takes have a few frames in which the knee itself snaps by up to 25 degrees; the hopping happened to pass them by. They show most uphill. Cleaning those frames in the take is the real cure. (Done later the same day: "The sprint's knees" at the end.) The two step-asides of the scenes (`scene_aside14*`) lift the foot higher, still under 6 cm. The other slides are a frame or two. On the LaFAN set `turn180` and `lab_turn90` pop 2 cm more, one frame each as the turn's take comes in.

All scenarios:

| scenario | pop | now | slide | now | turn | now | takes/s | now |
|---|---|---|---|---|---|---|---|---|
| walk | 6.6 | 6.2 | 0.3 | 0.3 | 16.8 | 15.7 | 0.8 | 0.8 |
| run | 6.0 | 4.8 | 0.2 | 0.2 | 15.3 | 16.4 | 1.8 | 1.8 |
| sprint | 8.1 | 8.3 | 0.0 | 0.0 | 14.7 | 18.8 | 3.8 | 1.0 |
| start_stop | 9.7 | 6.2 | 0.7 | 0.8 | 20.3 | 16.0 | 1.3 | 1.3 |
| run_start_stop | 9.1 | 7.2 | 0.7 | 0.1 | 18.1 | 17.7 | 2.2 | 2.0 |
| turn90 | 7.5 | 6.1 | 0.9 | 0.7 | 17.2 | 15.4 | 2.5 | 2.5 |
| turn180 | 12.6 | 5.7 | 1.7 | 0.5 | 22.5 | 14.5 | 2.5 | 2.2 |
| strafe | 12.7 | 6.3 | 0.6 | 0.3 | 19.5 | 16.0 | 1.7 | 1.8 |
| strafe_run | 14.5 | 5.8 | 0.1 | 0.0 | 19.7 | 11.3 | 2.8 | 2.7 |
| aim_walk | 7.4 | 5.3 | 0.1 | 0.5 | 18.4 | 12.6 | 1.0 | 1.0 |
| slope | 6.5 | 5.7 | 1.2 | 1.2 | 16.7 | 14.6 | 0.8 | 0.8 |
| downhill20 | 6.3 | 4.2 | 1.8 | 1.7 | 10.5 | 10.7 | 0.8 | 0.8 |
| downhill25 | 8.1 | 6.1 | 2.9 | 3.5 | 21.7 | 15.0 | 1.8 | 1.8 |
| step_up | 9.9 | 5.7 | 0.0 | 0.0 | 28.4 | 16.4 | 1.0 | 1.0 |
| running_slide | 13.4 | 7.8 | 0.0 | 0.9 | 29.1 | 15.0 | 4.7 | 3.7 |
| idle | 0.0 | 0.0 | 0.0 | 0.0 | 0.1 | 0.1 | 0.3 | 0.3 |
| moving_aim | 8.9 | 7.8 | 1.9 | 0.2 | 17.1 | 14.7 | 2.2 | 2.2 |
| pose_level | 5.1 | 5.1 | 0.0 | 0.0 | 13.7 | 13.7 | 0.3 | 0.3 |
| rotate360 | 2.7 | 2.9 | 1.7 | 0.6 | 6.5 | 7.5 | 0.1 | 0.1 |
| pose_stand | 5.2 | 5.2 | 0.0 | 0.0 | 10.7 | 10.7 | 0.2 | 0.2 |
| pose_walk | 6.2 | 5.3 | 1.2 | 0.5 | 18.2 | 14.0 | 1.8 | 1.8 |
| hill20_up_run | 10.2 | 5.8 | 0.0 | 0.0 | 25.3 | 15.0 | 1.8 | 1.8 |
| hill20_up_sprint | 9.3 | 10.0 | 0.0 | 0.0 | 19.4 | 23.3 | 3.8 | 0.8 |
| hill20_down_run | 6.5 | 6.4 | 0.0 | 0.0 | 11.3 | 11.2 | 2.8 | 2.8 |
| hill20_down_sprint | 16.7 | 7.6 | 0.0 | 0.0 | 21.6 | 16.8 | 3.8 | 0.8 |
| hill20_across_run | 4.4 | 4.3 | 0.0 | 0.0 | 9.6 | 8.8 | 2.8 | 2.8 |
| hill20_across_sprint | 8.5 | 7.5 | 0.2 | 0.0 | 14.3 | 17.2 | 3.8 | 0.8 |
| hill30_up_run | 11.7 | 6.4 | 0.0 | 0.0 | 29.3 | 15.7 | 1.8 | 1.8 |
| hill30_up_sprint | 8.3 | 10.2 | 0.0 | 0.0 | 15.0 | 23.7 | 3.8 | 0.8 |
| hill30_down_run | 6.4 | 5.2 | 0.0 | 0.1 | 16.8 | 8.3 | 2.8 | 2.8 |
| hill30_down_sprint | 12.2 | 8.5 | 0.0 | 0.0 | 17.3 | 20.1 | 3.8 | 0.8 |
| hill30_across_run | 6.3 | 6.0 | 0.0 | 0.3 | 15.4 | 9.8 | 2.8 | 2.8 |
| hill30_across_sprint | 9.1 | 8.6 | 0.0 | 1.2 | 16.4 | 18.6 | 3.8 | 0.8 |
| hill35_up_run | 12.1 | 6.9 | 0.0 | 0.0 | 31.3 | 18.0 | 1.8 | 1.8 |
| hill35_up_sprint | 8.3 | 10.1 | 0.0 | 0.0 | 15.3 | 23.3 | 3.8 | 0.8 |
| hill35_down_run | 6.8 | 5.8 | 0.0 | 0.0 | 18.0 | 9.2 | 2.8 | 2.8 |
| hill35_down_sprint | 8.9 | 8.7 | 0.0 | 0.0 | 16.8 | 20.9 | 3.8 | 0.8 |
| hill35_across_run | 5.8 | 5.5 | 0.0 | 0.4 | 18.7 | 9.1 | 2.8 | 2.8 |
| hill35_across_sprint | 13.7 | 8.6 | 0.0 | 0.0 | 17.9 | 18.7 | 3.8 | 0.8 |
| hill40_up_run | 11.2 | 6.0 | 0.0 | 0.0 | 29.3 | 16.0 | 1.8 | 1.8 |
| hill40_up_sprint | 8.3 | 9.8 | 0.0 | 0.0 | 14.7 | 22.7 | 3.8 | 0.8 |
| hill40_down_run | 7.7 | 6.2 | 0.0 | 0.0 | 21.8 | 10.8 | 2.8 | 2.8 |
| hill40_down_sprint | 8.8 | 8.3 | 0.0 | 0.0 | 18.7 | 20.7 | 3.8 | 0.8 |
| hill40_across_run | 5.6 | 5.2 | 0.0 | 0.0 | 21.3 | 10.3 | 2.8 | 2.8 |
| hill40_across_sprint | 11.4 | 8.7 | 0.0 | 0.0 | 15.5 | 18.7 | 3.8 | 0.8 |
| hill50_up_run | 10.9 | 6.3 | 0.0 | 0.0 | 27.6 | 15.5 | 1.8 | 1.8 |
| hill50_up_sprint | 8.4 | 9.7 | 0.0 | 0.0 | 15.1 | 22.4 | 3.8 | 0.8 |
| hill50_down_run | 11.5 | 7.0 | 0.0 | 0.0 | 30.5 | 19.0 | 2.8 | 2.8 |
| hill50_down_sprint | 8.6 | 8.3 | 0.0 | 0.0 | 17.1 | 19.0 | 3.8 | 0.8 |
| hill50_across_run | 7.9 | 6.5 | 0.3 | 0.4 | 20.8 | 14.7 | 2.8 | 2.8 |
| hill50_across_sprint | 12.0 | 8.6 | 0.0 | 0.0 | 16.0 | 18.9 | 3.8 | 0.8 |
| hill60_up_run | 7.7 | 5.9 | 0.0 | 0.0 | 19.8 | 15.1 | 1.8 | 1.8 |
| hill60_up_sprint | 8.3 | 9.7 | 0.0 | 0.0 | 14.8 | 22.5 | 3.8 | 0.8 |
| hill60_down_run | 11.3 | 6.8 | 0.0 | 0.0 | 30.2 | 18.3 | 2.8 | 2.8 |
| hill60_down_sprint | 8.3 | 8.3 | 0.0 | 0.0 | 14.7 | 18.8 | 3.8 | 0.8 |
| hill60_across_run | 12.2 | 7.5 | 0.0 | 0.0 | 33.3 | 21.0 | 2.8 | 2.8 |
| hill60_across_sprint | 9.0 | 8.3 | 0.0 | 0.0 | 19.0 | 18.8 | 3.8 | 0.8 |
| kerb20_walk | 7.0 | 7.6 | 3.7 | 1.6 | 19.0 | 20.5 | 0.5 | 0.5 |
| kerb20_run | 6.4 | 5.3 | 0.3 | 0.5 | 18.8 | 16.4 | 1.5 | 1.5 |
| rock50_walk | 6.6 | 6.2 | 4.9 | 2.0 | 16.8 | 15.7 | 0.5 | 0.5 |
| rock50_run | 5.9 | 5.3 | 0.8 | 0.9 | 18.8 | 16.4 | 1.5 | 1.5 |
| rock80_run | 14.2 | 10.2 | 0.6 | 0.0 | 21.9 | 21.5 | 2.5 | 2.5 |
| ledge150_run | 12.7 | 10.6 | 0.0 | 0.0 | 19.8 | 20.2 | 2.5 | 2.5 |
| high_drop | 10.9 | 10.9 | 0.0 | 0.0 | 23.3 | 23.4 | 2.0 | 2.0 |
| scene09 | 1.4 | 1.7 | 1.6 | 1.2 | 5.1 | 5.3 | 3.2 | 3.2 |
| scene14 | 6.3 | 5.8 | 0.2 | 0.2 | 16.2 | 14.8 | 0.6 | 0.6 |
| scene09_tps | 1.4 | 1.7 | 1.6 | 1.2 | 5.1 | 5.3 | 3.2 | 3.2 |
| scene14_tps | 6.3 | 5.8 | 0.2 | 0.2 | 16.2 | 14.8 | 0.6 | 0.6 |
| scene09_view | 1.4 | 1.7 | 1.6 | 1.2 | 5.1 | 5.3 | 3.2 | 3.2 |
| scene14_view | 6.8 | 6.2 | 0.4 | 0.3 | 17.1 | 15.6 | 1.4 | 1.4 |
| scene_turn | 11.5 | 7.9 | 3.8 | 1.7 | 25.0 | 20.5 | 2.4 | 2.4 |
| scene_turn_place | 2.9 | 4.0 | 0.5 | 0.1 | 7.3 | 10.3 | 0.0 | 0.0 |
| scene_aside_old | 5.3 | 4.5 | 1.2 | 0.3 | 14.9 | 10.5 | 2.3 | 2.3 |
| scene_aside | 7.7 | 4.3 | 0.7 | 0.2 | 21.6 | 12.1 | 2.0 | 2.0 |
| scene_aside_fwd | 8.5 | 5.5 | 0.5 | 0.1 | 21.6 | 15.0 | 2.0 | 2.0 |
| scene_aside14 | 2.7 | 5.5 | 1.9 | 0.6 | 8.5 | 14.6 | 2.3 | 2.3 |
| scene_aside14_fwd | 3.1 | 5.6 | 1.2 | 0.7 | 7.8 | 14.6 | 2.6 | 2.6 |
| scene_step_turn | 6.6 | 4.8 | 3.6 | 0.8 | 14.5 | 13.4 | 1.4 | 1.4 |
| scene_turn_step | 7.0 | 5.8 | 1.9 | 1.0 | 16.4 | 12.4 | 1.4 | 1.4 |
| scene_aside14_old | 2.6 | 3.2 | 0.4 | 0.2 | 7.0 | 8.5 | 2.0 | 2.0 |
| scene_ride | 6.3 | 5.8 | 0.3 | 0.2 | 16.0 | 14.9 | 0.8 | 0.8 |
| scene_ride_floor | 6.3 | 5.8 | 0.3 | 0.2 | 16.0 | 14.9 | 0.8 | 0.8 |
| scene09_empty | 1.3 | 1.7 | 1.6 | 1.2 | 5.1 | 5.3 | 3.2 | 3.2 |
| scene14_empty | 6.3 | 5.8 | 0.2 | 0.2 | 16.2 | 14.8 | 0.6 | 0.6 |
| scene09_floor | 1.4 | 1.7 | 1.6 | 1.2 | 5.1 | 5.3 | 3.2 | 3.2 |
| scene14_floor | 6.3 | 5.8 | 0.2 | 0.2 | 16.2 | 14.8 | 0.6 | 0.6 |
| flicker1 | 6.6 | 6.2 | 0.3 | 0.3 | 16.8 | 15.7 | 0.8 | 0.8 |
| flicker3 | 6.6 | 6.2 | 0.3 | 0.3 | 16.8 | 15.7 | 0.8 | 0.8 |
| flicker5 | 6.6 | 6.2 | 0.3 | 0.3 | 16.8 | 15.7 | 0.8 | 0.8 |
| lab_walk | 6.6 | 6.2 | 0.4 | 0.4 | 16.8 | 15.7 | 0.8 | 0.8 |
| lab_run | 6.0 | 4.8 | 0.1 | 0.1 | 16.0 | 16.4 | 1.8 | 1.8 |
| lab_sprint | 8.1 | 8.3 | 0.0 | 0.0 | 14.7 | 18.8 | 3.7 | 0.8 |
| lab_start_stop | 15.5 | 7.3 | 1.4 | 0.9 | 29.0 | 17.5 | 2.1 | 2.1 |
| lab_turn90 | 17.1 | 8.4 | 1.2 | 1.3 | 24.6 | 25.5 | 3.8 | 3.7 |
| lab_turn180 | 22.4 | 10.2 | 0.5 | 0.5 | 30.6 | 29.6 | 3.2 | 3.2 |
| lab_strafe | 20.6 | 8.5 | 0.8 | 0.2 | 23.9 | 21.1 | 3.2 | 3.1 |
| lab_backpedal | 13.6 | 6.2 | 1.4 | 0.8 | 28.3 | 16.3 | 1.6 | 1.6 |
| lab_aim_walk | 10.0 | 7.5 | 0.7 | 0.3 | 25.4 | 27.3 | 1.0 | 1.1 |
| lab_aim_sweep | 2.4 | 2.8 | 0.5 | 0.2 | 24.3 | 24.3 | 0.3 | 0.3 |
| lab_aim_sweep_walk | 7.2 | 4.5 | 0.0 | 0.0 | 32.5 | 32.5 | 0.8 | 0.8 |
| lab_aim_down | 1.3 | 1.3 | 0.0 | 0.0 | 19.2 | 19.2 | 0.3 | 0.3 |
| lab_shoot | 8.2 | 5.0 | 0.1 | 0.1 | 26.6 | 26.7 | 0.6 | 0.6 |
| lab_ramp10 | 15.2 | 8.6 | 4.8 | 3.2 | 24.4 | 20.3 | 2.9 | 2.9 |
| lab_ramp20 | 18.1 | 6.4 | 8.0 | 1.2 | 35.9 | 15.8 | 2.8 | 3.0 |
| lab_stairs | 13.4 | 9.1 | 2.6 | 3.2 | 25.7 | 23.6 | 2.4 | 2.5 |

## The player's feet on a stair (2026-12-28)

The jet's stairs and the bus have their treads on a list. For the player any stair in the world will do: `anim/stair_walk.h`
finds it under his way from the ground's height alone (two risers of 8 to 32 cm the same way, 17 to 65 cm apart, alike) and puts
one place after another on it: every tread at a walk, every second one at a run. The body goes there as the passengers' does
(`anim/footholds.h`, `anim/footholds_layer.cpp`). `StairStepsSys` (`vk_engine/player/stair_steps.cpp`) calls it just before he is posed.

- A place is asked for from the tread before it (`ground(x, z, y)`). From the feet alone treads more than 45 cm up are out of
  reach of the lookup, and what lies under them came back: at a run it saw two places and no more.
- A run is `Footholds::down` 0.5: no moment with both feet on the ground. Three treads a step were tried for the sprint and
  threw the legs about (50 to 80 rad/s at the knee).
- The pace: nobody climbs at 4 m/s. `StairWalk::pace` leaves what 3 steps a second (walk), 4.3 (run) or 5.1 (sprint) make of
  the treads: on 30 cm ones 0.9, 2.6 and 3.1 m/s. The controller gets it as `PlayerInput::stair_pace`.
- The arms go with the legs (`Footholds::arms`), the right one with the left leg: the flat walk under it swings them at its own pace,
  half as fast. Not when he has something in his hands.
- It lets go when he stands still, turns off or walks backwards, and in first person (there are no feet to be seen; the pace stays).

| 40 treads of 30 x 17 cm, the game's own set | the walk as it was | now |
|---|---|---|
| walking: treads that get a foot (of 14) | 5 - 6 | all |
| feet that stand on an edge | 23 of 115 | 0 |
| a sole off its tread, at most | 14 - 18 cm | 2.4 cm (running down 3.7) |

**MotionBricks under it: tried, turned down (2026-12-28).** The model got a target pose for the next step that lands (hips from `footholds::hips`,
legs bent to their treads), and the feet went to the treads on top of it as they do now. Filmed three times over on the beach stairway - as it
was, with the treads, with the treads and the model: with the model his arms were up at a walk, his trunk turned aside and on the way down his
hands were before his face; the feet were the same. So the captured walk stays under the treads, for him and for the passengers, and
there is nothing to work out beforehand for them: a passenger's treads cost 1 - 3 us a frame.

`VIBE_NO_STAIR_FEET=1` leaves it out, `VIBE_LOG_STAIR_FEET=1` logs each step and what the looking costs. Tests: `[stair_walk]`
in `vibe_anim_tests`.

## The sprint's form (2027-01-01)

Filmed from the side and measured with a pose tracker, a runner's hips are at 0.90 legs over the ankle (0.83 - 0.97) and the free knee folds to
97 - 130 degrees. The generated takes: 0.79 - 0.85 and 77 - 90, the free foot a hand over the road - he lunged. `sprint_form`
(`src/anim/offline/sprint_form.cpp`), before `ease_knees`, from 4 m/s: the hips raised to one height per stretch of the take (at most 0.16
legs), the free ankle lifted to a runner's path by where it is under the hip, and where the leg ends the heel comes up and the foot tips over
its toes. Hips 6 - 14 cm up, the free ankle 5 - 21, a heel 5 - 9. In the game 0.88 and 96 - 116. Tried first on the finished pose in
the game: the standing foot slid 2.3 - 12 cm/s and the knee jumped 15 - 22 degrees, so it is in the takes (`--sprints`, below).

## The sprint's knees (2026-12-25)

The generated sprint takes push off onto a knee locked at 5 degrees for two frames of the take (30 a second) and have it 40 - 57 degrees
bent in the next one. `ease_knees` (`src/anim/offline/raw_clip.h`) makes each knee's bend over a take the smoothest curve near it, the
frames its foot stands in held 12 times as hard; the ankle goes along on its line from the hip and never lower than a standing one.
In the takes: the largest step from one frame to the next 57 -> 32 degrees (a real sprint's own pace), the largest change of that step
71 -> 27; an ankle moves at most 5.5 cm in the air, 0.4 standing.

`vibe_animcook --sprints <hy_loco dir> <base.qanim> <out.qanim>` makes only the seven `hy_sprint*` clips again; every other clip and
the search's database stay byte for byte (`--as-before` proves the sources still give the bytes in the base, `--trace` prints the
knees). `soldier.qanim` was changed with it, so the LaFAN set is cooked again at the next start (a few seconds).

| both sets, worst of a scenario | before | now |
|---|---|---|
| sprint: pop, turn in a frame | 8.4 cm, 18.9 deg | 6.2, 10.1 |
| uphill sprints: pop, turn | 9.2 - 10.2 cm, 21.9 - 23.7 deg | 6.1 - 6.4, 9.0 - 15.5 |
| downhill sprints: pop, turn | 7.6 - 8.7 cm, 16.8 - 20.9 deg | 6.4 - 8.6, 9.6 - 18.4 |
| mean of all 105: pop, turn | 6.4 cm, 16.4 deg | 6.0, 15.1 |

Nothing got worse by more than 0.1 cm. Test: `[sprint]` in `tests/anim/test_gait.cpp`.

## Looking for odd movements in the game itself (2027-01-02)

The owner: "No weird movements". `VIBE_LOG_ODD_MOVES=<metres>` (`vk_engine/people/odd_moves.h`) watches everybody within that distance as he is drawn, every picture: a joint that jumps (pop, cm), a foot that
slides while it stands, a body that spins, a hand that whips. It reports per clip and joint, worst first; `VIBE_LOG_ODD_EACH=<n>` prints the first n with what was going on in him. Run at the bar, the club,
the mall, the beach, the police station and the hospital. What it found, and the rule since:

- **One pose cut to another** (stool to standing: knees 37-47 cm in one picture). `AnimTuning::carry_cuts`: whenever what makes the pose changes, the pose as it was SHOWN is carried over (half of it gone
  in 0.16 s). Not with something in the hands, not in first person.
- **Somebody who set off spun round** (53 degrees at once): the direction his body faces is now an offset from his path that eases, at most 3.2 rad/s (`npc_world.cpp face_off`).
- **Sitting down and getting up** was a glide: he steps to the seat and back (`action_steps`). `VIBE_OLD_SIT=1`: as before. His place before the seat is at most 0.62 m from it.
- **Feet on the real floor** also while he sits down, gets up, picks up or puts down (`npc_feet.h`): shoppers hopped 10 cm.
- **Turning on the spot** has a least pace and ends where it should; who gets into a car turns to the door first; a barman's turn takes 0.8-1.3 s.
- **Forearms on a bar** (`hold_layer.cpp rest_layer`): a hand too far away was taken back in steps of 3 cm, one more or one less with every breath, and the elbow twitched. It goes back by what it is too far:
  26 twitches in 15 s at the service station's bar, now none.
- **An elbow past its range, empty hands** (`joint_limits.h free_elbow`): the upper arm is rolled instead of the elbow turned over.
- **The first picture after a clip** still had the clip's root in the model pose, so the turn of the trunk came one picture later, at once: a barman's head jumped 11.6 cm (`character_animator.cpp`, the
  chest_keep step; test `[cuts]`). A hand that is carried over a cut moves at most 1.3 m/s.
- **A sip ends at the mouth**: the cup stopped at the collarbone, 12 cm too low for everybody. Cup and cigarette now go to the lips of the head as it is drawn (the mouth lies 1.5 cm under the head joint and
  12 cm before it, measured on the 54 heads: `npc_world.cpp kCupAtLips`), up in 1.1 s and down in 1.3 s. To film one: `VIBE_NPC_CAM=cup,1.0,70,1.62,1.35`.
- **Somebody who looks at something** stands in one of the solved postures too, and a barman between two things turns (`partyplay::kTurn`) instead of taking up the pose of a guest who watches.

Tests: `[npc][smooth]` (twelve minutes at 60 pictures a second: nobody is shown turning faster than 6 rad/s or put higher at once), `[seatsteps]`, `[limits]`.
### Second round: the walk itself, and the hands

Two tests now play people without the game and report every joint that jumps (`tests/anim/test_no_jumps.cpp`, `[nojumps]`; `VIBE_TEST_JUMPS=1` prints the table): every walking and standing loop on eight people's own bodies, and
somebody who walks at 0.5 - 1.7 m/s straight on, round a bend, stopping and setting off, slower and quicker, in the five ways of walking. Jumps over 1.2 cm in those 40 minutes: 5366 -> about 560, the worst 6.2 -> 3.2 cm.

- **A stroll was caught in the end of a take.** At half a metre a second the pose most like the last picture of a sidestep's take is that same take's end: it was played again, seven times a second, the head thrown
  back 2.5 cm each time. Who walks is only sent to a piece with 0.6 s left in it (`MatcherParams::walk_entry_left`), never to a standing take, and not to one that goes sideways or backward (`kTagAside`, found as
  the database is loaded).
- **A foot that pushes off rolls over its ball** (`AnimTuning::roll_over`). It was held by the ankle, so the leg was dragged out straight and the knee snapped 20 degrees in the picture it was let go. Now the ankle goes
  forward over the ball: the ball slides a fifth less and the knee is bent 5 - 6 degrees more as the toes leave (20 at 1.35 m/s; recorded people have 35 - 40, so there is more to be had).
- **Off the ground and down on it gently**: the softer reach of a leg and the extra lift of a swing grow from the lift-off (they were there at once), a free foot's acceleration at a walk is at most 50 m/s2 on level ground
  (`carry_accel_walk`, 130 before and still on stairs), the last centimetres of a step are let down instead of dropped.
- **A walk's loop is no cut**: everybody froze for one picture each time a walk began again. **The knee** of a leg put on somebody's own body bends the way the knee faces (`build_fit::reach`): 6.1 -> 0.4 cm.
- **Hands**: what the drawn arm reaches past the skeleton's fades (a bowler's arm jumped 13.5 cm after the throw); a hand that takes hold again before it has let go travels there; the elbow keeps its tuck while a hand lets go;
  the limb guard's correction sets off softly, and starts from nothing on somebody it had left alone (a hand out of folded arms jumped 42 cm).
- **A new posture** out of one that is still changing counted that change twice: the head of who talks jumped 7 cm.

- **The chin** (`life_layers.cpp ease_free_arms`): who walks with nothing to look at looks a little down, at the ground ahead. A quarter of what was too much used to be let through and a stroller was hardly held:
  the face 7 - 11 degrees over the level in most ways of walking, now at most 2 (`[freearms]`, `VIBE_TEST_ARMS=1` prints the table).

- **The knee has a speed of its own** (`AnimTuning::knee_accel`, `character_animator.cpp` "THE KNEE HAS A SPEED OF ITS OWN"). Near its full length a leg turns a centimetre at the foot into five at the knee: it snapped back 3 - 7 cm in one
  picture. It follows as fast as a knee can, the foot up to 6 mm out of place meanwhile where it stands. Off while he is struck, on steep slopes and while aiming: there the feet come first.
- **Told to walk, and standing** (`npc/still_hold.h`, `[stillhold]`): somebody who is sent on for a few pictures at no speed at all (making way, a queue that closes up) kept leaving his posture and taking it up again.

Further than 13 m from the eye the feet are not held (`anim_lod`): the 2 - 4 cm the log shows there are a pixel or two.
Still to do: beach sand (not level: knees up to 4.6 cm), the knee at the toes' leaving, getting up from a stool, and eight recordings that twitch themselves (`[clip_twitch]` lists them).
