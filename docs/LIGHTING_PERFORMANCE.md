# Lighting performance audit

## Terrain and lighting costs on 22 December 2026

The [heightfield search](../shaders/terrain_rm_heightfield.glsl) shares the terrain evaluator between refinement steps. Bisection and secant searches retain their own iteration counts and relief rules. The two initial bisections of a distant hit still precede four Illinois steps. The [hit shader](../shaders/terrain_rm_main_hit.glsl) loops over three bed samples. The [water shader](../shaders/terrain_rm_main_water.glsl) samples the centre alone where no surf gradient is required. Before building a wave set it tests the shallowest of all three slope samples against the outer limits in `su_at`. Keep that bound in step with `su_deep_k`, including its maximum of 1.3.

[Light tree links](../src/engine/light_tree.h) give each subtree a successor. Internal nodes store it in `kids.w`. Leaf nodes use the grid reference array, which is idle in tree mode. The CPU emits parents before children and the shaders visit the left child first. Accepting a cluster or rejecting a box follows its successor. The lighting and rain shaders retain their visit budgets and avoid local arrays of 32 and 24 integers respectively. Ship the executable and shaders together so both sides agree on those links.

[Deferred lighting](../shaders/deferred_lighting.frag) checks the sky before loading surface data. Its mask draw skips world position reconstruction for simple pre-lit pixels and keeps the water overlay. The preprocessor excludes the full lighting path from this module. With `VIBE_PROF_DETAIL=1`, add `deferred_lighting_mask` and `deferred_lighting_main` to compare with the combined timing at default settings.

The [sun horizon worker](../src/engine/sun_horizon.h) reuses the 1024 × 1024 ground samples between changes of light direction when all taps lie on the home tile and the published region set and chart are unchanged. Terrain edits, region publications and chart changes trigger a fresh bake even under a stationary sun. A periodic refresh also guards against missed terrain edits. Keeping the samples costs 4 MiB of resident CPU memory between bakes. The sweep computes interpolation taps once per direction and retains two lines of heights. The diagnostic `+horizon-heights` measures resampling within `+horizon-job`.

All 192 modules from the shader manifest passed `spirv-val --target-env vulkan1.3`. Total SPIR-V size went from 64,642,684 to 62,549,940 bytes. The hit shader went from 4,955,944 to 4,048,960 bytes and the water pass from 4,813,112 to 4,334,172. The mask is 102,632 bytes. Binary sizes measure storage and compiler input. Use GPU timestamps for runtime costs.

### Measured frame costs

One before and after run at 1920 × 1080 with render scale 1.0, frame generation off and graphics settings unchanged. The baseline was `6dbade5a`. Each view ran for 540 frames after warming the pipeline cache. Values are medians of the last eight smoothed GPU timestamp reports per view, in milliseconds. These are sums of profiled passes on one machine. Small differences can fall within run variation.

| View | GPU before | GPU after | Deferred lighting before | Deferred lighting after |
| --- | ---: | ---: | ---: | ---: |
| Forest | 13.885 | 13.865 | 1.840 | 1.810 |
| Coast looking out to sea | 14.735 | 14.290 | 0.360 | 0.350 |
| Highway at night | 19.245 | 18.950 | 3.090 | 3.005 |
| Shoreside by day | 15.175 | 15.085 | 1.720 | 1.715 |

The largest change was the coastal water pass, from 3.865 to 3.480 ms. On the highway it fell from 1.555 to 1.440 ms. Temporal reconstruction still took about 2.9 ms in every view. The median of seven CPU profiler reports for `+horizon-job` fell from 1.55 to 0.62 ms per frame. That work runs on a background thread and overlaps the graphics queue.

To repeat the camera sequence use `VIBE_TEST_VIEWS=540:-40.2,54,573.8,-0.25,0.04,14/1700,44,640,1.5708,-0.1,14/1648,44,640,0.3,-0.05,23.5/2112,52,2715,-1.5708,-0.05,14` with `VIBE_TEST_ANIM_TIME=10`, `VIBE_PROF_ALWAYS=1` and a horizontal field of view of 75 degrees. Exclude runs using fallback shaders during background compilation.

## Earlier lighting audit

15 December 2026, baseline 9ab2b497. The [forest audit](FOREST_PERFORMANCE.md) covers geometry. This pass targets temporary storage, visibility classification and repeated bounce-light lookups. Build the executable and shaders together because the scratch image dimensions and their addressing changed together.

## What changes

In quarter-rate mode the sun and ambient occlusion passes already trace a different pixel in each 2×2 block every frame. The join uses surface depth, normals and reprojected history. The lamp pass shares a light selection, then evaluates visibility at the receiving pixel. The new layout keeps all six history images at full internal resolution. Only the three raw sample images, lamp selection and sprite sum use half width and half height rounded up. Reprojection, temporal stamps, distance tests and lighting weights stay in full pixel coordinates.

| Internal render size | Five scratch images before | After | Saved |
|---|---:|---:|---:|
| 960×540 | 23.7 MiB | 5.9 MiB | 17.8 MiB |
| 1920×1080 | 94.9 MiB | 23.7 MiB | 71.2 MiB |
| 2560×1440 | 168.8 MiB | 42.2 MiB | 126.6 MiB |
| 3840×2160 | 379.7 MiB | 94.9 MiB | 284.8 MiB |

These are texel payloads at 48 bytes per sample, excluding allocation padding. For 1080p output at 0.5 render scale use the first row. Full-rate mode does not allocate these five images.

The tile classifier stops at its first eligible pixel. The ray pass already checks each sampled normal, leaf and skin before casting a shadow ray. This removes a normal texture read and the search for sun-facing surfaces across backlit tiles. The tile list allocation now follows the active tile size. Ray Reconstruction skips a world-space noise calculation whose result was immediately overwritten.

Terrain and objects share irradiance cache code. The revised lookup computes the grid position once and skips retrying the same cell when jitter lands in the centre cell. It keeps the original fine, 4× and 16× search order and the early convergence and refresh rules. Stores reuse quantized values across all three scales.

## Evidence and limits

An isolated Vulkan compute comparison on Apple M3 Pro used 1,048,576 synthetic inputs, varying view distance, normals, jitter, leaf bias and coarse fallback. Both shader versions received identical synthetic cache responses keyed by the hash. There were zero mismatches in the selected results, failure reasons, coarse flags or store keys. Probe requests fell from 2,626,085 to 2,191,834. The actual hit distribution, hardware memory traffic and frame times depend on the scene. The full ray-tracing path and visual output still need testing on the target GPU.

The [previous visibility measurements](ARCHITECTURE.md#L5018) already showed substantial savings from quarter-rate tracing in forests. The [earlier static shadow cache experiment](ARCHITECTURE.md#L2325) found little gain as the sun moved. Keep the existing shadow resolution and ray budgets until the following tests identify a limiting pass.

## Next measurements

Run the same views on both builds with a warmed shader cache and only one game instance. Use distinct tags for the baseline and revised builds.

```sh
bash tools/perf/views.sh lighting "forest field station hwn"
SWEEP=120 bash tools/perf/views.sh rays "forest station hwn" VIBE_PROF_SWEEP_ONLY=light
SWEEP=120 bash tools/perf/views.sh bounce "forest field" VIBE_PROF_SWEEP_ONLY=cache
bash tools/perf/views.sh full "forest station" VIBE_LV_QUARTER=0 VIBE_LV_TILES=1
bash tools/perf/views.sh lamps "hwn station" VIBE_LV_LAMPS=0
```

Compare total GPU time, light_vis, deferred_lighting_main and ground time across repeated runs. Test a slow canopy pan, sudden sky changes and a moving vehicle at night. Check odd internal resolutions and mode switches. Compare Ray Reconstruction and FSR independently.

1. If forest visibility dominates, compare the existing adaptive canopy setting with exact leaf testing. Check winter branches and moving shadow edges before changing defaults.
2. If bounce rays dominate while travelling, inspect VIBE_GI_DEBUG=2 for leaf cache misses. Test coarser cells only where motion and lighting remain stable. Watch for light leaking through the canopy.
3. If nighttime lamps dominate, separate light selection from shadow-ray cost using the lamps run. Reusing the final shadow across moving headlights or thin occluders risks visible trails.

## Adaptive lighting follow-up

The existing **Distance-based lighting budget** setting controls these changes. With that setting enabled, `VIBE_LIGHT_BUDGET` selects individual changes at launch. Add the values together (32, 64 and 128 are the engine's own and are ignored there). The default is 263 (7 + 256, since 2026-12-20; 7 before). A value of 0 restores the previous sample policy while retaining the storage and lookup improvements above. Exact leaf mode and seasonal transitions bypass the canopy shortcuts. In settled winter the ray scene excludes deciduous leaf cards, so adaptive sampling can run again.

| Value | Change | Guardrails |
|---:|---|---|
| 1 | Fewer blocker and sun samples on foliage in adaptive canopy mode | Keep at least one actual sun test and preserve lower user counts. Retain the previous leaf cutout, transmission and tint logic. |
| 2 | Distance-based indirect light on foliage and terrain, longer reuse of steady distant irradiance | Preserve close surfaces, moving-object handling and people. Keep the existing refresh rate on newly populated and unstable cells. |
| 4 | Reuse a previous empty search cone on distant foliage | Quarter-rate path only, past 100 m. Reject camera cuts, rapid sun changes, disocclusion, motion, changed normals, stale samples, partial shadows and finite blockers. Alternate eligibility each four-phase cycle. Always trace the final sun ray. |
| 8 | Experimental static lamp shadow reuse, off by default | Require an unchanged positive scene slot, one deterministic lamp, a distant solid surface, valid motion and depth, six accumulated samples and a fully blocked neighbourhood. Never use a cached result to grant another reuse. |
| 256 | Carry the sun's blocker distance: on three visits in four a quarter-rate sample takes the distance its surface's last record holds instead of the blocker search (4 rays within 55 m without Ray Reconstruction) | Quarter-rate path, no Ray Reconstruction, not on people. The same history checks as bit 4 (`lv_stable_history`), a real recorded distance only (`blocker_reusable`: a sun test was made, a hit within 200 m; the 60 km "nothing found" and its joins are searched again). Each 8x8 block searches afresh every 16 frames (`blocker_reuse_turn`); held off for 16 frames after a camera cut or a sun move (`light_vis_rule.h settle_blocker_reuse`; bit 4 only for the one frame), so a record found under the old sun or view is never carried. The shadow rays themselves are always traced, and the carried distance sets only the penumbra: the rays keep the reach of an empty search (200 m), so a stale near blocker - a person who walked on - cannot shorten them past the building or crown behind it. |

Canopy distance uses metres multiplied by 1080 divided by internal height, clamped to 0.75–1.25. At internal 1080p the blocker search is capped at two above 40 m and one above 85 m. The final shadow test is capped at two above 55 m and one above 155 m. For example, with 18 requested sun samples, no Ray Reconstruction and adaptive foliage, a qualifying surface at 60 m goes from two blocker and nine direct rays to two and two. This counts rays for one traced sample. Existing one-ray paths stay at one direct ray.

Foliage indirect samples cap at four, two and one above 24, 32 and 40 scaled metres. The old object curve already reaches one at 50 m. Ground GI takes one hemisphere sample beyond 90 m when enabled. Calm cache cells with a configured interval of at least 65 frames use at least 97 frames beyond 100 m and 127 beyond 240 m. A changed cell returns to the 17-frame schedule once its samples disagree. Delayed response to local lighting changes and increased noise in newly exposed areas need visual checks.

The optional lamp path uses the existing filter buffers. A frame and slot tag shares the filter length channel. Only a fresh blocked ray can set it. It excludes candles, vehicle lights, effects, people, foliage, roads, multiple lights, and stochastic light picks. A moving blocker can uncover a surface during the single reused frame. Keep the feature opt-in pending door and character motion captures. Test on a wall farther than 18 m under one fixed lamp, including a lamp slot reorder. An unchanged view with many overlapping lamps may see no reuse.

Run the following from the repository root on the full renderer. Capture the same camera paths with each setting, including the forest in winter, a low sun and the first seconds after a camera cut. Compare both median and slow frames with the earlier runs.

```sh
bash tools/perf/views.sh budget_base "forest field station hwn" VIBE_LIGHT_BUDGET=0
bash tools/perf/views.sh canopy "forest field" VIBE_LIGHT_BUDGET=1
bash tools/perf/views.sh indirect "forest field" VIBE_LIGHT_BUDGET=2
bash tools/perf/views.sh history "forest field" VIBE_LIGHT_BUDGET=4
bash tools/perf/views.sh combined "forest field station hwn" VIBE_LIGHT_BUDGET=7
bash tools/perf/views.sh static_lamps "station hwn" VIBE_LIGHT_BUDGET=15 VIBE_LAMP_DN=1
```

Local checks included compiling the shader budget functions into the renderer tests and running an isolated M3 Pro compute comparison with 1,048,576 inputs. The latter checked shader lookup results and keys, lamp tags through unorm8 and float16, and the alternating search schedule. These checks do not measure in-game FPS or establish visual equivalence.

## Dense forest follow-up

With adaptive lighting and summer foliage ray mode 3, budget bit 1 reduces four contact AO taps to two in the final quarter of the contact fade. Far AO switches from four rays to two beyond a resolution-adjusted 75 m on foliage. Bit 4 allows an alternating quarter-rate sample to reuse fully open AO beyond 100 m and a resolution-adjusted 130 m. It requires the same motion, frame, depth and normal checks as the clear sun cone. Partial occlusion or a bent normal requires a new trace. A newly arrived occluder could take an extra sampling cycle to appear. The final sun visibility ray remains independent.

Deferred vegetation meshes use raster depth in both the depth prepass and the equal-depth material pass. The latter explicitly requests early fragment tests. Both passes keep the alpha and crown cuts, testing transparent texels first. Impostors retain their custom depth. Use `VIBE_VEG_NO_EARLY=1` to compare the original pipeline pair. Inspect overlapping leaves, holes in the canopy and the mesh-to-impostor blend in both depth conventions.

The ray scene keeps the 650 m selection radius and 7,000 instance cap. Adaptive mode adds a medium tree proxy past 95 m from the crown edge below 64 pixels of projected radius. It can persist to 80 m or 72 pixels. Disable this step with `VIBE_VEG_RT_NO_MEDIUM=1`. Recheck shadows when climbing, switching season, resizing, and crossing streamed cell boundaries. Slot history now follows instance identity and a stationary stream update with identical records can leave the vegetation revision unchanged.

The forest geometry audit uses 64 phases per archetype, unit scale, 1080p, full render scale, bias 1.5 and no prior level. These are rounded mean triangles in the referenced ray-tracing meshes per tree, excluding untraced roots. A shared mesh may be referenced many times. These counts do not measure memory savings, ray intersections or GPU time.

| Distance | Conifers before | Conifers after | Broadleaf before | Broadleaf after |
|---|---:|---:|---:|---:|
| 50 m | 13,112 | 13,112 | 18,558 | 18,558 |
| 100 m | 13,112 | 13,112 | 18,395 | 18,395 |
| 150 m | 9,511 | 8,128 | 9,829 | 9,198 |
| 200 m | 6,600 | 5,941 | 6,161 | 6,161 |
| 300 m | 4,027 | 3,270 | 2,311 | 2,311 |

For performance comparisons, isolate each change with the same forest traversal and collect GPU pass times plus median and 99th percentile frame times. Check motion captures for AO lag and abrupt changes in shadows.

## Vegetation streaming and ray selection

Ray selection keeps a compact list of live positions within 747 m. For the next 96 m of horizontal travel, the original 650 m search fits inside this list with 1 m of slack. Each pick still evaluates the exact squared distance and preserves source order before the 7,000 instance cap. Bulk changes invalidate the list. Streamed additions and removals invalidate it when they touch the buffered disc. Each normal update stages the final contents of dirty slots. It combines nearby runs, skips large gaps and shares a transfer with the reset of the draw commands.

An isolated Apple M3 Pro CPU test used 180,000 live instances distributed uniformly across a 6 km square, 400 picks 13 m apart and no scene edits. Across four runs the original scan averaged about 171 microseconds per pick and the buffered version averaged 49, including rebuilds. This covers candidate gathering only. Frequent edits near the camera force more rebuilds and reduce the benefit. The regression test compares ordered index and squared distance pairs against a full scan, including edge cases, removals, reused slots and teleports.

## GPU follow-up

Rebuild the executable and shaders together. The Hi-Z layout gained a storage image and vegetation culling gained an indirect dispatch list.

| Path | Default | Comparison |
|---|---|---|
| Vegetation groups | On | `VIBE_VEG_NO_GROUPS=1` dispatches over the full pool |
| Paired depth levels | On | `VIBE_HIZ_SINGLE=1` forces one level per dispatch |
| Subgroup allocation | On where supported | `VIBE_VEG_NO_VOTE=1` forces individual atomics |
| Specialized tree materials | Deferred, ordered draws with equal-depth testing | `VIBE_VEG_NO_EARLY=1` restores the shared material and depth pipelines |
| Lower direct lighting sample rate | Off | `VIBE_LIGHT_BUDGET=23` enables bit 16 alongside the default 7 |
| Asynchronous group culling | Off | `VIBE_VEG_ASYNC=1` requires a separate compute family and group culling |
| Terrain mesh shaders | Off | `VIBE_PATCH_MESH=1` requires EXT mesh shaders and the indirect terrain patch path |

The switches other than the numeric lighting budget are presence flags. Unset them to restore defaults. Compare the same camera paths with one change at a time using the views script above. Measure median and 99th percentile GPU frame times for forest, field and high terrain, including streaming and camera cuts.

### What changes

The CPU retains a conservative box for each group of 128 consecutive instance slots. Stream edits dirty the affected groups. These groups can span multiple spatial cells, which reduces culling efficiency for scattered slots. Compute rejects empty, out-of-range and offscreen groups, plus compact groups hidden by current terrain. The GPU dispatches detailed culling only for survivors. The original per-instance visibility, LOD and fade tests remain. Subgroups reserve consecutive slots with a single atomic when all active lanes target the same draw bucket. Mixed buckets use the previous allocation.

Async mode schedules only the independent box tests before the acceleration structure build. Per-frame buffers are shared across the two queue families and synchronized through the build semaphore. This mode skips group-level terrain occlusion because the current depth is produced later. The detailed cull still runs on the graphics queue with depth available. After a frame slot’s fence signals, its group list can be reused when the boxes, frustum planes, eye, range and group count match exactly. Compare both queues in a GPU capture before enabling by default.

The depth, terrain and shadow pyramids can produce the next mip in shared memory when both intermediate dimensions are even. Odd intermediate axes keep the original overlapping reduction. In an isolated Apple M3 Pro Vulkan compute check with synthetic samples, 307,605 base values and 23,256 paired values per depth convention agreed with the reference within relative tolerance 1e-6. This tested the reduction arithmetic and workgroup synchronization in isolation. It did not exercise game image bindings or queue synchronization.

Vegetation mesh and billboard draws specialize the same material source for their known push constants. The reversed-depth mesh variant fell from 1,057,424 to 849,188 SPIR-V bytes. The billboard variant is 821,800 bytes and retains baked depth. The extra pipeline increases total packaged shader storage.

Bit 16 requires bit 4. It makes an exception to the usual final sun trace on alternating visits beyond 180 m when all four previous samples agree on clear sun, neutral tint, open AO, depth and normal. The default still traces the final ray. Inspect newly arriving shadows, moving branches and disocclusions for lag. Seasonal transitions and exact leaf mode bypass it.

The experimental terrain depth path partitions each 66 by 66 quad grid including its skirt into 121 meshlets. Each workgroup emits 49 vertices and 72 triangles using the original height code. Shared edges cause duplicate height evaluations. The indexed draw remains available when this costs more than it saves. Compare depth silhouettes, skirt seams and terrain occlusion under motion before drawing conclusions about performance.

## Character light and shadow checks

The comparison baseline is `6fb50120`. Both sunlight paths now ask for eye visibility across the full red diffuse wrap. Fine occlusion uses the current camera projection and reconstructs the centre of each sampled depth texel. Its 9 cm radius uses 6, 9 or 12 samples depending on projected size, fading out below four pixels. Close sun contacts use up to 10 screen depth reads with closer spacing at the receiver. This does not raise the hardware shadow ray budget. Nearby glossy skin uses two neighbouring skin normals to broaden narrow highlights. Skin scattering and clothing shadow filters now skip repeated offsets for small projected kernels.

The external player pose joins the same nearest-body list as NPCs, within the existing limit of 12. The two foot segments supply floor contact on upward-facing surfaces. The stronger of this contact and the previous broad shade wins. The additional contact fades between 18 and 30 m. First-person body parts stay out of the capsule list.

An isolated Apple M3 Pro Vulkan compute check compared the new lamp rejection with the original angular overlap on 1,048,576 synthetic inputs. It rejected 454,296 before inverse trigonometry and missed zero positive overlaps. The input distribution is synthetic. In-game timing and appearance still require a ray-tracing GPU.

For a matched capture, use the same camera, lighting, internal resolution and poses on both builds. Check the bartender in direct sun and under a roof, a turning head under the diner lamps, the dance crowd, and a third-person walk on steps. Watch the eyes, highlight stability, collars, moving feet and the transition across the 16–20 m fade. Repeat with contact shadows and quarter-rate visibility toggled separately. Compare the lighting and skin blur GPU passes and slow frame times. Existing diagnostic views include `VIBE_PEOPLE_CAPS_DEBUG=4` for lamp occlusion and `VIBE_PEOPLE_CAPS_DEBUG=5` for fine occlusion.

## Winter and the castle

Run the same game build in clear weather at a fixed 14:00, with no other game running. Use a new directory for each run. Repeat with the previous build to measure the change in winter cost.

```sh
python tools/perf/castle_winter.py --exe build/vibe.exe --out build/castle-after
```

The script holds the camera at the gate, courtyard, roofs and forest. It waits for the full terrain pipeline, saves a screenshot and log per season, and writes the median of the final ten smoothed GPU reports to `results.json`. Positive deltas mean winter took longer. Passes under 0.05 ms are absent from individual reports and count as zero in the breakdown. The GPU sum includes them. Add `--timings` to include frame percentiles. Use `--views courtyard roofs` for a shorter check. See the [cross-build comparison](RENDER_REVIEW.md#comparing-builds) for automated checks of timing and image changes.

- Compare with `VIBE_NO_SHELTER_MAP=1` for the original mesh ray path in dry snow. This switch also disables ground shelter. Compare the cost of the shelter pass plus deferred lighting. Look for misplaced snow on floors, narrow battlements and near moving vehicles. The half-metre map refreshes over four frames. Each move refreshes newly exposed strips immediately. Crossing a height band, changing the world chart or moving beyond the map forces a full refresh. It can miss sub-texel openings. Mesh pixels within 5 m, uncertain spans, foliage and subjects with their own snow rules still trace directly.
- Check the startup log for winter branch memory. The extra acceleration structures share mesh buffers and remain allocated in summer. The ray scene switches shapes above a winter weight of 0.5. Adaptive sampling resumes at 0.999. Check both directions of the transition while stationary and while walking.
- Follow tracks toward the gate. Fine snow grain ends at 22 m, track normal detail fades from 32 to 40 m and extra height samples fade from 36 to 48 m. Cached terrain normals retain their longer reach. Compare the underlying snow contours against the original view.

## The upscaler paths and the forest's lighting (2026-12-20, "rcost")

The question: on the AMD test PC (RX 9070 XT, FSR 3, render scale floor `fsr_min_render_scale` 0.77, 1280x720) the forest view costs 22.9 ms of GPU time, of which `deferred_lighting_main` 9.6 and `light_vis` 3.3; on the RTX 4080 with DLSS at scale 0.5 the same view costs 6.7. The path the AMD PC takes: `upscaler_auto` picks FSR on a card without DLSS (`setup.cpp apply_vendor_upscaler_defaults`), which turns Ray Reconstruction off; the lighting then runs the "accumulating upscaler" ray caps (`descriptors.cpp`: `fsr_low` - 6 sun rays, 4 occlusion, 2 bounce) and none of the Ray Reconstruction shortcuts (one blocker ray, alternating shadow halves, `ic_direct` without the history gather). DLSS without Ray Reconstruction (`dlss_rr 0`, what the owner plays) takes exactly the same shader path at scale 0.5. So the only difference between the two on one card is the pixel count.

Forced on the RTX 4080 (`upscaler_auto 0`, `fsr_backend 1`, `fsr_min_render_scale 0.77`; the owner's settings with noon, clear weather, `auto_fps 0`, `adaptive_rays 0`, frame generation off; the five views of the render review, foliage mode 1 as in the owner's file; mean of the last 25 gpu-passes lines of the view):

| path | internal size | forest sum | deferred_lighting_main | light_vis |
|---|---|---:|---:|---:|
| DLSS 0.5, no RR, 1280x720 | 640x360 | 6.68 | 0.60 | 0.32 |
| FSR 3 0.77, 1280x720 | 986x554 | 8.67 | 1.15 | 0.59 |
| DLSS 0.5, no RR, 2560x1440 | 1280x711 | 11.89 | 1.68 | 0.81 |
| FSR 3 0.77, 2560x1440 | 1971x1094 | 17.41 | 3.49 | 1.81 |

The lighting scales with the internal pixels (x2.4 pixels: x1.9 lighting). The AMD PC's 9.6 + 3.3 ms against this card's 1.15 + 0.59 at the same size is the hardware (inline ray queries with alpha-tested leaf cards in a fragment shader), not a code path this card skips: it cannot be reproduced here beyond the pixel factor. A build without the upscaler SDKs (an agent worktree without `external/streamline` and `external/FidelityFX-SDK`) runs at native size with uncapped rays (`THIS BUILD HAS NO UPSCALER` in the log): forest `light_vis` 3.4 ms on this card - numbers from such a build say nothing about either path.

**Leaf ray modes** (`foliage_ray_mode`, FSR 0.77 720p, forest; pictures `build/trshot/rcost_modes_*`):

| mode | forest sum | deferred_lighting_main | light_vis | look |
|---|---:|---:|---:|---|
| 1 exact sun shadows within 70 m | 8.67 | 1.13 | 0.59 | reference |
| 2 solid leaf cards for every ray | 7.74 | 0.82 | 0.29 | heavier shade: the person and the bush lose the sun flecks |
| 3 adaptive canopy | 9.06 | 1.41 | 0.95 | as mode 1 |

Mode 3 is the most exact of the three near the camera (alpha-tested leaves in the blocker search within 36 m and in the shadow rays to 115 m, against 70 m in mode 1); its canopy savings only start beyond 40 - 85 m (resolution-scaled), where the forest view has little. Coast, meadow and high views: no difference between the modes. So mode 3 is NOT the cheaper trade in any measured view, and the presets and defaults were left as they are (graphics rows 2/1/1/1/0, shadow quality 2/1/1, `vibe_settings.cfg.default` 2).

**Budget bit 256** (the carried blocker distance, table above): forest `light_vis` 0.59 -> 0.54 ms at 720p, 1.81 -> 1.64 at 1440p (`deferred_lighting_main` 3.49 -> 3.33 there, the pass's own fallback traces); other views unchanged; no visible change in the penumbrae (`rcost_blocker_*`). A shorter history gather for settled cache cells (5 taps of 13) was measured at 0.01 - 0.02 ms and left out. After a review (2026-12-20) the carried distance no longer sets the shadow rays' reach (a person walking out of a far building's shadow left a sunlit trail: 20 m rays from the person's 1 m record) and the bit waits 16 frames after a cut or a sun move; DLSS 0.5 720p forest `light_vis` 0.18 (bit off) -> 0.17 ms, pictures `rcostfix_*` unchanged. Still frames cannot show the trail; a moving caster under a far shadow was not filmed.

**Not done, with the reasons:**
- *Rejecting sky and pre-lit pixels before the lighting shader*: those pixels are not free to skip - the pass writes a different image than the one it reads (`scene_color`), and the early path adds the flashlight beam, ground decals, the haze on self-lit panes and the coverage alpha. The floor this would save is at most the high-flight view's whole pass, 0.28 ms at 720p FSR and 0.79 ms at 1440p FSR; a clean form is a stencil bit written by the G-buffer pass for lit materials and a small second pipeline for the rest, which the passes do not have (no stencil attachment anywhere).
- *2x2 shading rate for the lighting pass*: the pass stores per-pixel history (`u_gi_hist*`, `u_gi_fast*`, the lamp and reflection filters) from the fragment; at a coarse rate one invocation runs per 2x2 block and three pixels of four lose their history. It needs the history writes moved out of the fragment shader first.
- *Purpose-built ray proxies for trees*: the ray scene uses the drawn LOD meshes (13,000 - 18,500 triangles near, `vegetation.cpp kRtLod`) with alpha-tested leaf cards. A design: per archetype an opaque proxy - the trunk and main branches as they are, the crown as a few hundred triangles of a shrink-wrapped hull with a baked per-texel coverage (a leaf-density value, used as partial transmission like `g_rq_T`, not as alpha test) - used from 25 m out where `canopy_level` already picks coarse levels. The risk is the one seen before: a ray shape that differs from the drawn one shades the near crown with its own hull (black patches), so near-field self-shadowing must keep the drawn mesh (the proxy only for rays whose origin is outside that tree's bounds). Estimate: 2 - 3 days (proxy bake in the vegetation build, a second BLAS per archetype, the instance pick, the transmission lookup in `leaf_rt.glsl`, pictures in all seasons). Not started: in the measured views the forest is not far above the others on this card.

## The owner's resolution: 3440 x 1440 on both upscaler paths (2026-12-20, "rplay")

RTX 4080, `VIBE_TEST_SIZE=3440x1440` (the window's client area is 3440 x 1421), the owner's settings with noon, clear weather, summer, `auto_fps 0`, `adaptive_rays 0` and frame generation off (`fg_enabled 0`: its work is not in the GPU marks); the five views of the render review; mean of the last 20 `gpu-passes` lines of a view (`build/trshot/rtab.pl`). DLSS at scale 0.5 draws 1720 x 711, FSR 3 forced (`upscaler_auto 0`, `fsr_backend 1`, `fsr_min_render_scale 0.77`) 2649 x 1094: 2.4 times the pixels.

| path | meadow | forest | coast | high flight |
|---|---:|---:|---:|---:|
| DLSS 0.5, GPU pass sum | 12.1 | 14.7 | 12.6 | 16.0 |
| FSR 3 0.77, GPU pass sum | 18.6 | 21.1 | 18.2 | 26.3 |

The passes ranked by their milliseconds over the four views (FSR 3 path; meadow / forest / coast / high):

| pass | total | per view | DLSS total |
|---|---:|---|---:|
| `w_terrain_ground` (the raymarched ground) | 24.3 | 6.95 / 3.37 / 2.45 / 11.49 | 11.9 |
| `terrain_hit` (the ground's height march) | 12.8 | 2.53 / 1.02 / 1.37 / 7.90 | 7.1 |
| `deferred_lighting_main` | 11.0 | 1.19 / 4.12 / 4.70 / 0.97 | 5.5 |
| `w_terrain_water` | 3.8 | 0.81 / - / 1.84 / 1.19 | 2.0 |
| `d_veg` | 3.1 | 0.59 / 2.30 / - / 0.19 | 2.2 |
| `light_vis` | 2.9 | 0.15 / 2.15 / 0.51 / 0.12 | 1.4 |
| `fsr_taau` (the upscaler itself, display size) | 2.6 | 0.63 each | 4.9 (DLSS: 1.21 each) |
| `w_veg` | 2.3 | 0.81 / 1.23 / - / 0.23 | 1.7 |
| `compose` (display size) | 2.0 | about 0.5 each | 2.3 |
| `cloud_view` (cloud layer, display-tied) | 1.9 | 0.70 / 0.06 / 0.69 / 0.48 | 1.7 |
| `w_scatter` | 1.9 | 0.12 / 1.75 / - / - | 1.7 |

What follows from it:
- **The ground is two thirds of the cost on open land and from the air** (high flight on FSR: 19.4 of 26.3 ms). It scales with the drawn pixels. Not touched in this round: the terrain march and its height formula belong to the Mount Bruna work going on in parallel, and `terrain_raymarch.frag` is at the shader compiler's limit. It is the first place to look for the owner's frame rate in the air.
- **The lighting pass** is first in the forest and at the coast. The coast's 4.7 ms is the polished steel truss in front of the camera (reflections 1.1 ms, bounce light 1.1, occlusion 0.6 in a `VIBE_PROF_SWEEP_ONLY=cost` sweep there), not the trees. Its sky and pre-lit pixels now skip the big shader (below).
- **The forest is not far above the other views** (21.1 against 26.3 in the air), and `light_vis` is 2.2 ms of it: the tree ray proxies (above) stay unstarted.
- **Display-size passes**: the upscaler's own pass (DLSS 1.21 ms, FSR 0.63), compose about 0.5, the cloud layer 0.5 - 0.7 (its size follows the display at `cloud_res`, a quarter of it each way at the default: 860 x 355), post glare / tone mapping / motion blur / bloom 0.1 - 0.16 each. The upscaler is the SDK's. Compose is the display-resolution tail with aerial perspective, sharpening and the sky split at silhouettes, which needs the display pixel. Running the cloud layer at fewer pixels is a softness trade on the clouds. None was changed.
- **Scatter / grass** (`w_scatter`): 1.41 ms in the forest at 1280 x 720 DLSS (640 x 360 drawn), 1.59 at 3440 x 1440 DLSS (5.3 times the pixels), 1.75 on FSR (12.6 times). It is bound by the geometry, not the pixels. Its levels of detail and fades are in metres (`plant_cull.comp`: `params.w` / `hiz.w` distances, `reach` fades; `world_render.cpp` `kPlantFarLod`), not in pixels, so the drawn size does not move them. Nothing to take here at the owner's resolution.

### Sky and pre-lit pixels skip the lighting shader

The pass is two draws now ([rendering](systems/rendering.md#sky-and-pre-lit-pixels-skip-the-lighting-shader-2026-12-20-rplay)): a small variant shades the sky and the pre-lit pixels and marks them in a 16-bit mask, the lighting pipeline runs after it with a depth test against the mask. `deferred_lighting_main` in ms (before -> after; the 1280 x 720 "before" is the same build with `VIBE_DL_ONE_DRAW=1`):

| path | meadow | forest | coast | high flight |
|---|---:|---:|---:|---:|
| FSR 3 0.77, 3440 x 1440 | 1.19 -> 0.90 | 4.12 -> 4.23 | 4.70 -> 4.05 | 0.97 -> 0.61 |
| DLSS 0.5, 3440 x 1440 | 0.58 -> 0.43 | 2.05 -> 2.06 | 2.38 -> 2.05 | 0.51 -> 0.33 |
| FSR 3 0.77, 1280 x 720 | 0.30 -> 0.22 | 1.15 -> 1.11 | 1.25 -> 1.15 | 0.29 -> 0.18 |
| DLSS 0.5, 1280 x 720 | 0.18 -> 0.14 | 0.61 -> 0.63 | 0.67 -> 0.61 | 0.18 -> 0.12 |

The forest, where nearly every pixel is lit, pays the extra full-screen draw (0 - 0.1 ms, within the run-to-run noise); every other view gains 0.3 - 0.65 ms on the owner's FSR path. The pictures are unchanged where the lighting is concerned (`build/trshot/rplay_fsr_uw_<view>_before.png` / `_after.png`, three-times crops `rplay_fsr_uw_*_x3_before_after.png`): two runs of the new build differ by 0.05 - 0.6 (mean, 8-bit), before against after by 0.4 - 1.7. The larger forest difference is texture detail, not light: the two "before" runs were the first of a new build folder, and their leaf and skin textures were still the half-size copies a cold start uploads first (blurred leaf veins, blotchy neck) - the same in the DLSS "before" run. The sky silhouettes (wires, pier, truss against sea and sky) are identical.

**2x2 shading rate for the lighting** (the other blocker wave 2 named): not done. The history writes (`u_gi_hist*`, `u_gi_fast*`) sit in the middle of the bounce-light code (the denoiser reads the history, mixes and writes it per pixel, about 300 lines), and the lamp / reflection filter records are written from the lit result. Moving them into a compute pass afterwards needs the pass's intermediate values (raw bounce light, sky visibility, motion test) stored per pixel - several new render-size images and a rewrite of the denoiser's path - for a saving that would come with a visible softening of the lighting. Far larger than this item.

## The lighting round of 26 December 2026
RTX 4080, 3440 x 1400, DLSS with Ray Reconstruction at 0.5, the owner's settings; ms of the whole GPU frame. The rule of the round: **the picture must not change and must not get noisier**. Checked with stills old / new and with seven pictures of one held view (`tools/perf/flicker.sh`: how much each pixel changes between them).

| step | club | service station |
|---|---:|---:|
| before | 14.23 | 16.34 |
| the corner shade under things traced once per four pixels, with the other visibility rays (it was traced twice) | 13.68 | 15.88 |
| reflections in a pass of their own ([rendering](systems/rendering.md#reflections-in-a-pass-of-their-own-2026-12-26)) | 13.36 | 15.16 |
| the card sorts the reflections' threads by the place their ray met (that pass: club 1.52 -> 0.88, station 0.33 -> 0.23) | 12.64 | 15.25 |

The same day, old and new one after the other: a drive on the coast road 16.15 -> 16.07, the forest 13.91 -> 13.88 (little there mirrors anything).

Noise after all three, whole screen in the club: mean change per pixel 1.105 (before: 1.098).

### Tried and left out
- **A reflection ray for every second or fourth pixel of a glossy surface** (the others take their neighbours' of the same frame): 0.5 ms less in the club, 0.1 at the station. A neon tube met by one ray in a hundred of a glossy floor became a speck of several pixels, which Ray Reconstruction keeps for a detail. Holding such samples back took light from the reflections; keeping them in their own pixel, scaled up, gave the right brightness but 60 % more flicker round the neon. Every pixel sends its own ray.
- **A smaller lighting program for plain solid surfaces** (a mark of their own in the pass-through mask, a second pipeline with the ground, people, plants, car paint and asphalt compiled out: 589 of 919 KB): 0.02 ms less in the club, 0.15 at the station, for about 7 s more of shader compiling on a first start. The ceiling measured before (every pixel by the small program) had said 0.2 and 0.6, but most of that was the asphalt's own work, which stays.
- **Remembering which lamps were visible per block of the screen** (settled blocks send a quarter of the lamps' shadow rays): the ceiling, with only a quarter of those rays sent anywhere, is 0.2 ms in the club and 0.1 at the station. A shadow of somebody who moves would be late by up to four frames for it. Not built.
- **The lamps' shadow rays apart from the shading** (the first point of the plan below, looked at the same evening): with every one of those rays taken out the frame is 0.46 ms shorter in the club and 0.51 at the station - that is all there is to win. All of them first, in a loop of their own inside the lighting program: 0.15 ms slower in the club, even at the station. In a pass of their own (measured in the join pass, which visits the same pixels, with the lamps' choice read from the pick): that pass 0.10 -> 1.14 ms in the club, 0.09 -> 0.85 at the station, twice what the lighting program would give back; the setting up without a ray is only 0.03 of it. A shadow ray only asks yes or no: there is nothing to light at its end that sorting could put in order, and beside the shading the card fits them in between other work.

### Sorting rays: what is in, and the plan
A card works on 32 threads at a time. Neighbouring pixels of a glossy floor send their rays to different corners of a room; lighting what they met, each reads other cells of the light cache, other lamps, other textures. Of the reflections' 1.52 ms in the club 0.46 was finding what the rays meet, 0.58 lighting it and 0.49 the shadow rays from there. With `VK_EXT_ray_tracing_invocation_reorder` the card regroups the threads between the two (`refl_trace.comp` with `RF_SORT`, a ray generation program; `reorderThreadEXT` with the place that was met as the key). Same rays, same light, no noise. A card without it (`VIBE_NO_REORDER=1` to try) runs the same text as compute.

| key (club, `refl_trace` ms) | |
|---|---:|
| not sorted, compute | 1.52 |
| the ray generation program, one key for all | 1.01 |
| the place, cells of 1 m (in use) | 0.89 |
| the place, cells of 0.5 / 2 / 4 m | 0.89 / 0.90 / 0.92 |
| the instance that was met | 0.92 |
| self-lit or not, then the place | 0.88 |
| the way it faces, then the place | 0.90 |

Next, in the order of what is to be won (each only if it measures and the picture stays):
1. **The bounce light's rays** where the light cache has no answer yet (after a cut, in fast motion): the same way, sorted like the reflections. It evens out the worst frames more than the mean.
2. **Cards that do not sort by themselves**: the hits written to a list and counted into bins by a compute pass. Costs a pass and memory; only if the AMD test PC shows the reflections high in its list.

## The shadow round of 28 December 2026
RTX 4080, the owner's settings, 1280 x 720 at full scale (about the pixels the game traces at the owner's resolution); ms of the whole GPU frame. Same rule: the picture must not change and must not get noisier.

**What shadows cost.** The sweep (`VIBE_PROF_SWEEP=80 VIBE_PROF_SWEEP_ONLY=shade`, `gfx_quality.cpp prof_sweep_tick`) takes one shadow at a time out of a held view. Every ray to the sun gone: 0 to 0.6 of about 10 ms by day. The ground's own shadow march 0.2 to 0.5, bounce light 0.2 to 0.5, the lamps' rays 0.3 to 0.4, the corner shade 0.1 to 0.3; the grass blades' and small plants' shadows at most 0.15, on the water nothing to speak of. There is no single dear shadow by day.

**No light in the sky, no shadows.** On a night without a moon (`moon_brightness` 0, a new moon, the moon under the horizon) the full set of rays, maps and marches went to a light at 0.0003 of noon. `sky_light::shade_share` ([sky_light.h](../src/engine/sky_light.h)) says how much of a shadow what is left of the light still casts: 0 at that floor, all of it from 0.002 of noon (a full moon gives 0.045), smooth between, so nothing jumps as the dusk ends. It goes into `scene.rt_params.w`, which every sun shadow asks already; with 0 the sun's two small-plant maps are not drawn either, the ground does not march, and a bounce hit or the fog asks for no ray (`SUN_BOUNCES`, `scene_ubo.glsl`). Lamps, torches and head lamps cast as before.

**The ground's own shadow first.** Where a hill already shades the ground fully, no ray, plant map or blade is asked as well (`terrain_rm_sun.glsl`, `terrain_rm_main_light.glsl`): they are joined by the darker of the two.

| view | before | after |
|---|---:|---:|
| the river, 23:00 | 10.49 | 9.46 |
| junction in the hills, 0:43 | 10.79 | 9.09 |
| road under the trees, 2:00 | 10.59 | 9.49 |
| service station, 22:00 | 12.88 | 11.78 |
| home street, 22:00 | 10.40 | 9.66 |
| the owner's saved spot, 0:43 | 8.53 | 8.14 |
| road under the trees, 18:00 | 10.73 | 10.20 |
| the river, 7:00 | 10.13 | 10.02 |
| home street 17:30, the river and the junction 13:00 | 10.35 / 10.16 / 8.80 | 10.38 / 10.09 / 8.74 |

Two runs of one build differ by up to 0.07 ms, so by day only the road under the trees gained. With a full moon the river at 22:00 and the junction at 2:00 went 10.61 -> 10.53 and 10.88 -> 10.79 (the moon keeps its shadows). Without one the river at 19:18, 19:42 and 20:06 is unchanged; at 20:30 the last glow is gone: 10.46 -> 9.35.

The pictures: mean difference per pixel, of 255, old against new 0.06 to 0.8; two runs of the old build differ by 0.01 to 0.6. The darkest night views come out up to 0.08 lighter. Moonlit and dusk views: 0.03 to 0.2.

**No shadow ray for a lamp too faint to see by day** (`faint_lamp`, `deferred_lighting.frag`): one that adds less than a 250th to what the sun and the sky already give a dull surface is left out with its ray. It saves 0.18 and 0.24 ms in the home street at 14:00, 0.08 at the service station, nothing in the open. Every lamp's ray gone would save 0.6 to 0.8. The pictures differ as two runs of one build do.
