# Lighting performance audit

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

The existing **Distance-based lighting budget** setting controls these changes. With that setting enabled, `VIBE_LIGHT_BUDGET` selects individual changes at launch. Add the values together. The default is 7. A value of 0 restores the previous sample policy while retaining the storage and lookup improvements above. Exact leaf mode and seasonal transitions bypass the canopy shortcuts. In settled winter the ray scene excludes deciduous leaf cards, so adaptive sampling can run again.

| Value | Change | Guardrails |
|---:|---|---|
| 1 | Fewer blocker and sun samples on foliage in adaptive canopy mode | Keep at least one actual sun test and preserve lower user counts. Retain the previous leaf cutout, transmission and tint logic. |
| 2 | Distance-based indirect light on foliage and terrain, longer reuse of steady distant irradiance | Preserve close surfaces, moving-object handling and people. Keep the existing refresh rate on newly populated and unstable cells. |
| 4 | Reuse a previous empty search cone on distant foliage | Quarter-rate path only, past 100 m. Reject camera cuts, rapid sun changes, disocclusion, motion, changed normals, stale samples, partial shadows and finite blockers. Alternate eligibility each four-phase cycle. Always trace the final sun ray. |
| 8 | Experimental static lamp shadow reuse, off by default | Require an unchanged positive scene slot, one deterministic lamp, a distant solid surface, valid motion and depth, six accumulated samples and a fully blocked neighbourhood. Never use a cached result to grant another reuse. |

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
