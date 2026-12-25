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
