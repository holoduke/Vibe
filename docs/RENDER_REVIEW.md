# Renderer review, 16–17 December 2026

The [motion and streaming review](#motion-and-streaming-review) starts at `0ace3f20`. The [earlier follow-up](#17-december-follow-up) uses `f373009a` as its baseline. The [capture comparison](#comparing-builds) reports changes for individual views and seasons.

## 16 December review

The comparison starts at `8c8018af`. The two most useful places to measure in the game are **deferred lighting in snowy or heavily vegetated views** and **the full-resolution work after lighting**. The first depends on how much of the picture was shaded earlier. The second scales with pixel count. Draw distance, triangle budgets, texture resolution, ray settings and the 64-sample lens remain unchanged.

## Changes and trade-offs

| Area | Finding and change | What to check in motion |
| --- | --- | --- |
| HDR frame | Deferred lighting used to write an intermediate image and copy it over the original at identical size and format. The world now writes its pre-lit colour into the intermediate image. Lighting writes the final scene directly. The horizontal skin filter reuses the intermediate image after its last read. Forward rendering still draws directly to the scene. | Check terrain displacement, painted markings, decals, emissives, skin, clothing, glass, reflection filtering and the sky mask with deferred rendering on and off. |
| Winter and foliage | The deferred shader could evaluate wetness, snow shelter and vehicle data before returning an already lit pixel. It now exits earlier for pre-lit surfaces, retaining the ground tint, haze, beam and water overlay. Ordinary shaded leaf and mesh pixels still evaluate weather. | Compare snow under eaves, moving foliage, wet surfaces, grazing light and shores. The benefit varies by visible material. |
| Sun and bounce light | The two terrain switches shared bits 25 and 26 with the 7-bit cache period. With both enabled the default 65 became 71. A requested period could also turn a disabled switch on. The switches and the lamp selector now use separate bits in `render_budget.z`. | Check sun shadows near moving plants with sharing toggled. Correctly refreshing calm cells every 65 frames may cost slightly more than the accidental 71-frame setting. |
| Visibility and history | Traced pixels reuse their surface key. Empty light lists skip lamp selection. Moving people retain per-pixel fallback. The indirect-light filter reuses centre samples and skips wide motion taps once their effect has saturated. | Check camera cuts, running characters under lamps, occlusion at doorways and lamp transitions. |
| Surface detail | Depth reconstruction uses native depth in affected passes. Converting reversed depth through `1 - (1 - z)` lost small differences. Contact occlusion now takes material, depth and position from one texel. Surface normals use inward neighbours at screen edges. | Watch thin silhouettes, distant faces of buildings, grass, cloud contact with mountains and displacement along screen borders. |
| Ray reconstruction | Brushed steel was treated as pre-lit. Its packed tangent and finish now produce the same effective roughness as lighting. Hair, eyes and mouths share roughness constants with the lighting pass. | Inspect highlights on brushed metal and close-ups under DLSS Ray Reconstruction. |
| Post-processing | Motion tiles use eight parallel row searches and a deterministic reduction. The edge-aware tone mapper skips unused pyramid weights. The focus filter uses the active lens, fades near coverage to zero at focus and avoids passing unused depth and sky coverage through the lens. | Test focus transitions on a face and the scripted intro, including fog, high-contrast foliage and a camera stop. Check the legacy tone map via `VIBE_LTM_PLAIN=1`. |
| Resource lifetime | The optional screen march accepts only consecutive valid frames and releases history when render targets are recreated. Visibility and both lighting filters share one wait and one descriptor update when rebuilding. Rebuilding forces a rebind even if a driver recycles a handle. | Use Vulkan synchronization validation during a resize, a resolution change, a camera cut and repeated toggles of `VIBE_LP_SCREEN_MARCH` between runs. |

The removed RGBA16F copy read and wrote eight bytes each per **internal** pixel. That is 31.64 MiB per deferred frame at 1920 × 1080 or 126.56 MiB at 3840 × 2160. This estimates logical copy volume. Caching, tile memory and compression determine actual bandwidth. Both images still serve other passes. The optional screen-march history and glass refraction copies serve separate purposes.

## Measurements on the laptop

The M3 Pro Vulkan driver does not advertise the required `VK_KHR_ray_query` extension. The measurements below cover isolated compute dispatches after translating the compiled SPIR-V to Metal. Whole-frame Vulkan timings and visual comparisons remain open.

Median GPU time in microseconds for **motion tile selection only**, before → after. Each pair alternated dispatch order over 5 warm-ups and 31 timed runs per shader. Synthetic RG16F motion, R32F depth and RG16F output were used.

| Output | Stationary | Moving | Camera rotation | Equal speeds |
| --- | ---: | ---: | ---: | ---: |
| 1920 × 1080 | 177 → 154 | 153 → 134 | 178 → 151 | 166 → 139 |
| 3840 × 2160 | 748 → 597 | 765 → 634 | 763 → 633 | 744 → 576 |

All output bits matched across 20 cases, including 1 × 1, 107 × 71 and 511 × 313. The measured saving ranged from 0.019 to 0.027 ms at 1080p and from 0.130 to 0.168 ms at 4K. This pass only runs when motion blur is enabled. The profiler's `post_mblur` also includes the neighbour and gather dispatches.

The focus test ran 12 cases at 43 × 19 with and without auxiliary fields. A flat, exactly focused surface previously received 100% near-layer coverage at a maximum radius of 1 half-resolution pixel and 8.45% at 3.5. Both are now zero. Fully defocused foreground stayed at 100%. The colour-only and colour-plus-depth paths matched for the near layer. This isolates coverage, leaving real scenes with overlapping foreground and background for visual testing.

- 172 shader variants validated for Vulkan 1.3 in each depth convention. The reversed-depth comparison found no numeric binding, location or specialization slot changes. Compiled size grew by 9,124 bytes over 51,580,344 bytes (0.02%).
- `tools/perf/check_clarity.py` validated 80 builds across the two depth conventions, including its atlas, bloom and binding checks. These overlap the full shader list.
- 62 focused Catch2 cases passed with 667,820 assertions. All 11 changed C++ translation units passed syntax checking in both depth modes. The full game still needs linking and running on its target platform.
- See [shader checks](SHADERS.md#checking-motion-and-focus-on-macos) for the GPU harness.

## Follow-up to `5338793f`

After integrating upstream through `599c5102`, 104 focused tests passed with 4,806,147 assertions, including the tree, paving and clothing checks. All 172 shader variants passed Vulkan 1.3 validation in each depth convention and the clarity check passed 82 builds. The only numeric binding change since `5338793f` is the upstream foliage blur sampler at set 0, binding 6 of `mblur.comp`. Its descriptor and point sampler match `post_fx.cpp`.

### Visibility in mixed and dense views

The light tile pass still accepts the first qualifying pixel immediately. On a miss it examines four material IDs per gather. A block with a possible match still gets the full depth, albedo and material check. A cooperative scan was slower on densely occupied tiles, so the final shader keeps one thread per tile.

The two shaders matched an independent CPU calculation in all 60 synthetic cases, including partial tiles, zero albedo, sky depth and a single qualifying pixel at the last valid position. These are median **tile selection** times in microseconds on the M3 Pro, with 5 warm-ups and 31 timed dispatches per shader in alternating order. They exclude the rays, lighting and vegetation draws.

| Resolution and tile | Sky | Pre-lit terrain | Mixed | Dense | Last pixel | Random |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1080p, 8 × 8 | 273 → 120 | 557 → 93 | 206 → 72 | 30 → 28 | 557 → 120 | 33 → 36 |
| 1080p, 16 × 16 | 189 → 85 | 434 → 77 | 126 → 45 | 7 → 7 | 432 → 86 | 14 → 13 |
| 4K, 8 × 8 | 634 → 458 | 2959 → 439 | 882 → 316 | 129 → 128 | 2999 → 546 | 155 → 151 |
| 4K, 16 × 16 | 923 → 450 | 3222 → 442 | 424 → 127 | 29 → 30 | 3259 → 482 | 42 → 41 |

The largest savings apply to tiles with no qualifying pixels. Fully occupied tiles stayed within 2 µs of the original. The 1080p random case at full rate took 3 µs longer. A forest scene can contain both dense and empty tiles. Its total cost still needs a game capture.

To reproduce, use the reversed-depth build at `5338793f` in `build/shader-baseline` and the current build in `build/shader-check/shaders`. The [shader checks](SHADERS.md) describe the build steps. The Swift harness expects the texture order emitted by MoltenVKShaderConverter for those versions.

```sh
swiftc -O tools/perf/check_visibility.swift -o build/check_visibility
MoltenVKShaderConverter -si build/shader-baseline/light_vis_tiles.comp.spv -mo build/vis-before.metal
MoltenVKShaderConverter -si build/shader-check/shaders/light_vis_tiles.comp.spv -mo build/vis-after.metal
build/check_visibility build/vis-before.metal build/vis-after.metal
```

### Winter terrain

The CPU now packs the active footprints and computes their enclosing circle once per scene update. Four bounding boxes let the shader skip up to eight prints at a time. Snow displacement, normals and colour reuse the centre track sample. Surfaces with no visible soil ruts skip the corresponding lookup, except in the track debug view. **Rebuild and deploy the shaders and executable together.** The scene uniform grew by 80 bytes to 35,280 bytes. Both depth variants match the CPU layout.

An isolated GPU comparison of the footprint function covered 4,915,200 samples in five trails, including overlapping prints. Strict arithmetic matched exactly. With Metal fast math the coverage was identical and the largest depth difference was below 2 µm. This check covers the sole shape and depth. Check shading, track rims, slush and paving in the winter gate view using `VIBE_TEST_FOOTPRINTS=1` and `VIBE_TEST_TRACKS=1`, then clear the overrides for performance runs.

### Streaming and overlapping frames

Streamed trees now stage the final value of each changed slot before GPU culling. Each frame slot tracks its own pending group bounds. The upload ring grows in reusable 2 MiB pages instead of writing directly to an in-use buffer on overflow. A burst can increase retained staging memory until shutdown. Staged buffer copies wait for their previous readers. A separate dependency after the copies protects shared render targets.

A standalone Vulkan transfer test exercised the upload code for 120 frames with two slots and 180,000 records, switching between no changes, sparse edits, repeated writes and dense replacements. With indirect resets included, all 703,680,000 bytes read back matched the CPU reference. Each slot reached three pages. This test isolated transfers and did not run the game's ray queries or synchronization validation.

For slow frames, compare `veg-stream` and `+frame-uploads` in the CPU profiler with `frame_uploads` in the detailed GPU log. The CPU figures measure preparation and recording. The GPU interval `uploads_tlas` now measures publication after culling. Compare the same route with `VIBE_SERIAL_FRAMES=1` and `VIBE_SYNC_STRICT=1` in separate runs. The benchmark records these overrides in `run.json`.

## 17 December follow-up

**Deploy the executable and shaders together.** The shelter push constants grew from 32 to 48 bytes. Vegetation and mesh culling also use previously spare push constant fields. Older binaries and newer shaders can disagree on depth and draw lists.

| Area | Work removed or corrected | What to check in game |
|---|---|---|
| Forest depth | The depth pass skips the previous wind evaluation, motion projection and material tint. Distant cards can read coverage alone when neither depth relief nor winter leaf loss needs the second atlas. | Look through gaps in overlapping crowns against bright sky. Compare vegetation depth and colour times separately. |
| Distant trees | Baked depth relief and the card's front plane ease out together between 240 and 300 m. The projected width stays constant. Both passes share the depth calculation. | Walk both ways through this band. Look for holes, detached trunks and abrupt changes in sharpness. |
| Shadows and indirect light | The stationary canopy test reuses the centre projection and history values. A bounce sample reuses the lookup's original grid cell and normal axis even if a neighbour or coarser cell supplied light. | Check leaf shadows in motion, sunlight after a camera cut and indirect light under trees on either side of world zero. |
| Winter and shelter | The world-aligned 256 × 256 shelter image wraps in memory. Newly exposed strips refresh immediately, alongside a rotating 64-row band. A 16 m step along X traces 22,528 rays, down from 65,536. A stationary frame still traces 16,384. | Inspect snow and rain under the castle gate, during diagonal travel and over a height or world-chart change. Moving objects can take up to four frames to refresh. |
| Uploads and compute | Vegetation commands and changed instances share the frame upload. The transfer publishes counts and static fields to indirect draws. Optional async culling reuses an unchanged list in the same completed frame slot. The synchronous path still tests current terrain depth. | Compare with and without `VIBE_VEG_ASYNC=1` on separate queue families. Run synchronization validation during travel and camera cuts. |
| Temporal filtering | TAA and TAAU reject stale colour using the same variance test. Depth differences retain native precision. TAAU reuses the sky depth samples to reduce history across moving silhouettes. | Look for trails, loss of detail and extra noise on the weapon, branches, smoke and roof edges. TAAU has more arithmetic per moving pixel. |
| Texture residency | The planner caches mip byte sizes and counts pending drops once. A drop can prevent further evictions, but the memory becomes available for uploads only when the replacement lands. Re-enabling streaming restores the budget immediately. | Cross a busy area twice with a limited memory budget. Check texture recovery after pressure drops. |
| Shader builds | Terrain and lighting share the ray-query leaf sampler. Another 19 compute pipeline creation sites now use the existing driver cache. | Compare cold and warm starts separately on each target driver. |
| Building culling | Each active draw list reserves both halves of a fade together. Statistics atomics run only with `VIBE_LOG_PART_CULL`. A completely hidden list publishes its cleared draw count. | Compare the courtyard, skyline and a solid wall. Collect diagnostic counters separately from timing runs. |

### Isolated results on Apple M3 Pro

The Vulkan driver here lacks `VK_KHR_ray_query`. The following checks cover individual components. Full-frame performance, real scene quality and overlapping queues still need a compatible GPU.

- Both depth builds passed SPIR-V validation for all 172 modules. Reversed-depth output went from 51,732,012 to 51,670,628 bytes with unchanged descriptor, location and specialization slots. Byte size alone cannot predict runtime.
- A synthetic GPU test of the shared tree helpers covered 1,048,576 positions per depth convention, including the transition band. Colour and depth agreed on 564,960 hits per convention and 76,501 winter removals. The test used artificial atlas data.
- The two-slot Vulkan transfer test now includes 5,200 indirect commands per frame alongside 180,000 vegetation records. All 703,680,000 bytes read back correctly over 120 frames.
- With 256 stable BC7 textures, the CPU planner took about 1.4 µs per call at pressure levels 0, 1 and 3. The baseline took about 4.9, 7.6 and 13 µs. Each measurement used the median of nine batches of 2,000 calls without I/O.
- The building test matched all draw commands for 16,381 synthetic parts in mixed, hidden, visible, LOD-disabled and shadow passes. Counters agreed with diagnostics enabled. Timings varied between runs, especially for visible parts. This test exercises frustum rejection and draw emission with Hi-Z disabled.

For the building test, use the reversed-depth shaders from `f373009a` and the revised build. The harness expects the bindings produced by MoltenVKShaderConverter for those versions.

```sh
swiftc -O tools/perf/check_parts.swift -o build/check_parts
MoltenVKShaderConverter -si build/shader-baseline/mesh_part_cull.comp.spv -mo build/parts-before.metal
MoltenVKShaderConverter -si build/shader-check/shaders/mesh_part_cull.comp.spv -mo build/parts-after.metal
build/check_parts build/parts-before.metal build/parts-after.metal
```

## Motion and streaming review

The renderer keeps the same draw distances, texture resolutions, ray budgets and quality settings. The changes target work that repeats within a frame or across consecutive frames.

| Area | What changed | What to check in game |
|---|---|---|
| Forest | Leaf shading shares the coverage pass's cell and crown noise within the same fragment. Transparent impostor samples can skip the auxiliary atlas. Rock shading drops out of tree cards, terrain and batched parts. | Look for bright specks and silhouette differences between the depth and colour passes, especially in winter. |
| Tree movement | Card slopes ignore neighbours rejected by the fade. Motion follows the baked depth along the pixel ray as relief changes from 240 to 300 m. Fine crown noise fades from 75 to 90 m. | Walk sideways past a tree against a bright sky, stop and reverse. Watch the outer branches and gaps in the crown. |
| Lighting | With quarter-rate visibility, camera motion can validate indirect light against the previous frame's depth, normal and stamp. People and moving objects retain their separate motion path. | Compare `VIBE_LV_QUARTER=1` and `0` on a separate route through doorways and canopy shade. Check a camera cut and a resize. |
| Static shadows | Diagonal scrolling updates each exposed corner once. The sun map restores moving casters with disjoint tile runs, joining identical rows. Terrain edits invalidate affected caches. | The existing caches remain opt-in. Time `VIBE_SHADOW_CACHE=1` and `VIBE_GROUND_SUN_CACHE=1` individually. Watch doors, cars, terrain edits and map changes. |
| Terrain | Wrapped updates for movement, edits and scheduled refreshes share a list of disjoint rectangles per level. A contiguous 16-tile fill at the start of a level becomes one draw and one compression dispatch when compression is enabled. | Check `VIBE_LOG_TERRAIN_BAKE=1` while moving diagonally, crossing world zero and editing at a tile seam. |
| Texture streaming | Superseded reads stay in the job budget until ready. Unpublished uploads retire on GPU completion. Previously bound images keep the frames-in-flight guard. | Change seasons under load and watch `VIBE_LOG_TEX_STREAM=1`, p99 and GPU memory. |
| People | The nearest four eligible faces are selected across the full crowd. Reuse requires matching head, scale and both poses in the same frame slot. Skinning shares the bone and weight lookup for both poses. | Watch a face start and stop speaking, a blink, facial hair and transitions between head levels. |
| Compute | Only fragments consume the shelter map. The optional `VIBE_FACE_ASYNC=1` path uses the separate compute family and publishes new face deltas to vertex skinning through the frame semaphore. | Compare both queue paths under synchronization validation. The asynchronous path has no graphics-queue `face_morph` interval. Compare total frame times. |

### Local checks against 0ace3f20

Both depth conventions passed validation for all 172 shader modules. Reversed-depth SPIR-V went from 51,883,468 to 51,416,440 bytes. Standard depth went from 51,878,660 to 51,411,632 bytes. The two interface changes are intentional. The four deferred lighting fragment variants read the already allocated images at bindings 39 and 40. The terrain-only fragment shader dropped unused inputs 7 and 9. All remaining descriptor, location and specialization decorations matched the baseline. The strict `shader_report.py --baseline` check will flag those intentional differences across this revision.

The M3 Pro ran a synthetic tree coverage check over 1,048,576 positions per depth mode. The depth and colour paths agreed on 564,960 hits and 76,501 winter removals. The optimized leaf cut matched the old formula, and the two halves of the fade partitioned the pixels. The focused C++ runs passed 130 cases each, including the standard-depth run with address and undefined-behaviour sanitizers. The Python comparison tests cover synthetic motion, a trailing silhouette, a single-frame pop and invalid capture data. Whole-game performance, synchronization validation and image quality still need a Vulkan target with ray queries.

## River and banks

This pass starts at `fe58cf2f`. The hit shader used to walk up to 25 river segments for the camera and again on each of five surface iterations. The water shader could repeat the whole search. The hit record now carries the exact level for water with no swell or FFT weight, including inland rapids. Displaced sea pixels retain both weights. Streams retain their own height. The search stops early only when two successive levels are equal.

The terrain and surface now use the same bend, bridge pool and channel projection. The CPU supplies the 26 points, five padded boxes and 314 curvature samples through a 1,760-byte table. This avoids dynamically indexing large shader-local arrays. The scene block is now 39,424 bytes. Compose reads a copy uploaded once at byte 544 in its exposure buffer. Rebuild the executable and shaders together.

The terrain material, snow and wet band reuse the local level and stream lookup. Gravel can extend 6 m beyond the wet reach, while the water sinks away within 1.5 m. The existing stream grid covers a 41 m margin around each segment, including all 40 m candidates. Outside its bounds the full search still runs. Reflection, sun shadow, foam and terrain sampling budgets are unchanged.

### Trees on the banks

The VRAM budget can drop one or two top mip levels. The six-column tree atlas previously used the smaller dimensions with the original 96-pixel tiles, addressing other views. Depth and colour now compute the same coordinates in the original atlas and select the available mip in each texture independently. The overhead forest block also weights its colour in linear light by leaf coverage before filtering. The shadow lookup accounts for deciduous trees in winter and is skipped at night or with shadows disabled. Check forest and bridge captures with `VIBE_TEX_BUDGET_TEST` set to `0`, `0.90` and `0.98` in separate runs.

### Isolated Vulkan check on Apple M3 Pro

Compared the previous and current GLSL helpers using 1024 × 1024 compute dispatches. One grid covered the full river and eight tested rays over the lake, bridge, three rapids, estuary, underwater and a grazing view. The isolated test used a smooth estuary ramp in place of the continent sampler. All 9,437,184 positions matched for the sampled levels and, on ray grids, the hit distances. A separate set of nine grids also matched the sampled riverbed heights and current coordinates. A version with fixed, inlined groups and shader-local tables changed some grazing hits and was dropped.

| Rapid along the course | Previous surface lookup | Shared table and bounded search |
| --- | ---: | ---: |
| 700 m | 12.51 ms | 3.89 ms |
| 1,250 m | 10.43 ms | 4.52 ms |
| 1,800 m | 11.09 ms | 4.20 ms |

Each timing is the median of three runs of seven timed dispatches per version after three warm-ups. These timings cover only the ray-to-level function. This driver lacks the game's required `VK_KHR_ray_query`. Full frame times and the appearance of the banks in motion remain to be checked on supported hardware.

For a matched summer and winter capture on a ray-query GPU, use the same revised script with each executable. The regular castle and forest run keeps its original four views.

```sh
python tools/perf/castle_winter.py --exe build/before/vibe.exe --out build/river-before --views river_bridge river_rapids river_bank river_mouth --detail --timings --size 1920x1080 --backend taa
python tools/perf/castle_winter.py --exe build/after/vibe.exe --out build/river-after --views river_bridge river_rapids river_bank river_mouth --detail --timings --size 1920x1080 --backend taa
python tools/perf/compare_render.py build/river-before build/river-after --out build/river-diff.json
```

Compare `terrain_hit`, `terrain_grid` when active, `w_terrain_ground` and `w_terrain_water` separately. Inspect the waterline on the bridge piers, the foam on the rapid, the snow edge and the transition to sea swell. Check frame p50 and p99 alongside these stage times.

## Water reflections and forest shadows

Changes since `2c759598`. Rebuild shaders and the executable together. The scene block is 41,504 bytes. The last member starts at byte 41,488. The separate river table in compose is unchanged.

* The 64 wake sources keep their original order. Each 32 m cell stores two masks covering all possible influences up to 4.5 m/s, including the full foam tail. The original distance test runs on each candidate. Small lists, stronger currents and positions outside the 512 m window use the complete list.
* At full riverbed coverage the shader keeps the normal and skips the underlying land colour. Gravel uses the maximum possible strip height and slope before evaluating noise. Fine slopes drop out only at zero weight, with the original contribution to specular variance.
* Each full height upload, including region overlays and terrain edits, updates the 16×16 directional maxima. Reflection rays use one lookup to tighten their upper exit height. The maximum includes all bilinear neighbours in the forward quadrant. This applies only to the baked height texture. The procedural ground march retains its existing rules.
* The castle can block the water's direct sun before tracing another shadow ray. Partial visibility around the existing 0.05 threshold retains the original ordering. Object reflections still use live lighting.
* Forest blocker searches skip surface material IDs and triangle reconstruction. The point sun uses a single sample for identical directions. Soft shadow budgets are unchanged. Leaf atlas tags start at two because one identifies a person in lighting and weather. Check contact shadows and rain shelter under the first tree species in particular.

### Optional water history

The split water pass runs at full rate by default. `VIBE_WATER_HISTORY=1` alternates eligible 8×8 blocks for reflected terrain material, `2` enables terrain self-shadow history, and `3` enables both. The buffer takes 63.3 MiB at 1920×1080 and at most 96 MiB. Larger viewports store a subset of whole blocks. Blocks outside that subset shade at full rate. Without the option there is no history allocation.

Reuse lasts one frame. A change to the camera, projection, resolution, height upload, shadow softness or sun direction beyond the tolerance disables reuse. Hits, surface normals, moving objects, clouds and lighting stay live. At 40 m and beyond, calm water checks the new hit within a tenth of the estimated pixel footprint, capped at 2 cm, and requires the same packed normal. Closer water may reuse only fully lit or fully blocked terrain visibility within 8 mm. A trial that reused intersection distances could select a farther bank even when the previous crossing was still valid. That path was removed.

### Local checks and capture procedure

On the Apple M3 Pro, the isolated Vulkan obstacle shader matched the previous combined flow, foam and slope outputs across six 1024×1024 synthetic grids. Four more grids exercised the castle shadow gate and slope weights. Shadow values matched and the largest difference in the projected normal plus variance was 4.48e-8 or less. Eleven synthetic height and history scenarios using a 257×257 heightfield preserved every tested first-hit distance. They included stale records, cuts, changed rays and shadow/material mismatches. These checks cover arithmetic and record access. Full images and frame times still require a GPU supporting `VK_KHR_ray_query`.

The table shows isolated compute time in milliseconds per 1,048,576 positions. Each number is the median of five runs of seven timed batches after three warm-ups. Each batch used six dispatches per version for the obstacle and height tests, or 48 for the shorter normal test. The tests used synthetic piers and a bilinear height function. These timings exclude the optional history.

| Workload | Previous | Current |
| --- | ---: | ---: |
| 64 obstacles across a 512 m square | 1.291 | 0.502 |
| 64 obstacles across a central 64 m square | 2.206 | 1.864 |
| 64 obstacles at 5 m/s, full list | 4.032 | 4.019 |
| Elevated rays above the banks | 0.176 | 0.058 |
| Rays towards a bank with low relief | 2.665 | 2.839 |
| Fine slopes, 4–8 cm per pixel | 0.363 | 0.339 |
| Fine slopes, 27–33 cm per pixel | 0.332 | 0.084 |

Timings varied between runs. The high-current fallback and near slopes sometimes cost more, especially in short batches. The low-relief case above also regressed. Use the individual switches on a target GPU before extrapolating to a game frame.

For a history comparison use one build, the same backend and consecutive frames. Capture summer and winter with the camera held, then repeat with `--motion walk` on both runs. Check the bridge, exposed banks and the transition to rough water for alternating patches, lag or edge flicker. Review `w_terrain_water`, p50 and p99 separately.

```sh
python tools/perf/castle_winter.py --exe build/vibe.exe --out build/water-full --views river_bridge river_rapids river_bank river_mouth --sequence 12 --detail --timings --size 1920x1080 --backend taa
VIBE_WATER_HISTORY=1 python tools/perf/castle_winter.py --exe build/vibe.exe --out build/water-reuse --views river_bridge river_rapids river_bank river_mouth --sequence 12 --detail --timings --size 1920x1080 --backend taa
python tools/perf/compare_render.py build/water-full build/water-reuse --water-ab history --out build/water-comparison.json
```

The comparator checks the draw log for held views. During a walk the camera can invalidate every frame, so it checks allocation instead. Neither log measures the fraction of cache hits. To isolate the other changes use `VIBE_NO_PIER_GRID=1` with `--water-ab piers` or `VIBE_NO_REFLECTION_BOUNDS=1` with `--water-ab bounds`. Change one option per comparison.

## Comparing builds

Use the revised script for both captures. Keep the same GPU, driver, game assets and graphics options. Give each executable its own matching shader directory. Warm the caches first. The comparison needs Pillow 9.1 or later.

```sh
python tools/perf/castle_winter.py --exe build/before/vibe.exe --out build/scenes-before --size 1920x1080 --backend taa --timings
python tools/perf/castle_winter.py --exe build/after/vibe.exe --out build/scenes-after --size 1920x1080 --backend taa --timings
python tools/perf/compare_render.py build/scenes-before build/scenes-after --out build/render-diff.json
python -m unittest discover -s tools/perf -p test_compare_render.py
```

Explicit backend selection disables automatic vendor selection and frame generation. The script checks the effective compose source. Wind and water start at a shared animation time and advance with the simulation. The frame profiler uses wall time. Use `--timings` for frame p50 and p99 alongside the GPU pass sum.

The comparator checks settings, logs, internal and output resolutions, device, timing summaries and PNGs. Each summer or winter scene is compared with the same scene in the other build. Exit 0 means no flags, 1 means review the flagged changes, and 2 means invalid input. The JSON includes every logged pass delta in milliseconds.

By default the timing checks flag increases above both 5% and 0.2 ms for GPU sum and p50, or both 10% and 1 ms for p99. Image checks flag RGB mean absolute error over 3 on a 0–255 scale, over 3% of pixels changing by more than 16 in any channel, a local mean peak-channel change above 24 in a roughly 32 × 32 tile, or more than 8% loss of average adjacent luminance difference. Use `--help` for the individual thresholds. Repeat the baseline to estimate variation. Intentional visual changes can trigger review. The default capture saves one still per season and view.

### Motion and GPU stage measurements

For a moving comparison, use matching sequences in both builds. A stride of one captures consecutive frames. Use a larger stride to cover more of a transition. The final image uses the usual scene name. Earlier pictures use `_s0`, `_s1` and so on. The last shot is scheduled 100 frames before the frame limit, with at least 660 frames before the first shot. The logger accepts either normal game exit, after the screenshot or at the frame limit.

```sh
python tools/perf/castle_winter.py --exe build/before/vibe.exe --out build/moving-before --backend taa --views forest --motion sprint --sequence 16 --stride 2
python tools/perf/castle_winter.py --exe build/after/vibe.exe --out build/moving-after --backend taa --views forest --motion sprint --sequence 16 --stride 2
python tools/perf/compare_render.py build/moving-before build/moving-after --out build/moving.json
python tools/perf/castle_winter.py --exe build/after/vibe.exe --out build/stages --views gate forest --detail --timings
```

The report takes the maximum of each image metric across the sequence. It also compares the signed RGB changes in each adjacent pair between builds, using the largest absolute channel difference per pixel, capped at 255. Defaults flag a mean above 2 or a local mean above 20. Adjust `--motion-mae` and `--motion-tile` after measuring baseline repeatability. `worst_frame` gives the zero-based frame index for each maximum. For motion metrics it points to the second frame of the pair. Inspect those frames for trailing edges, flicker or popping. Timing or camera differences between runs can trigger the same flags.

Use separate single-shot runs for performance. PNG readbacks wait on a fence, so GPU pass medians use the last ten reports before the first saved screenshot. `--detail` enables `VIBE_PROF_DETAIL=1`. It splits frame uploads, vegetation mesh and card draws, sun-map work and the visibility tiles, trace, optional lamp and join stages. The enclosing pass label then measures only the remaining work. Extra timestamps can affect overlap. Compare total times again without them.

## Frame scheduling and lighting

Ship the game binary with its matching shader manifest. The deferred layout now uses storage buffer 8. The ground pass also has a separate `terrain_reduced.frag` build.

| Area | How it works | What to check on a ray-query GPU |
|---|---|---|
| Lighting ownership | The deferred pass owns lighting even with temporal GI selected. It retains its existing quarter sample budget and motion-compensated history. Forward shading uses the reservoir ring when enabled and supported. The half-size sun shadow producer and its consumer share one decision. | Switch between the two paths, toggle GI and shadows, then resize. Check the sun shadow binding and inline fallback. |
| GPU memory | Inactive reservoirs use a 48-byte descriptor target. Reflection history is released when shadows or reflections are off or the low-sample Ray Reconstruction path handles the ray. Unused terrain colour and motion targets shrink to one texel. | Compare allocations after warming each backend and after repeated switches. |
| Ground shading | Patches keep the hit, depth, water and motion at internal resolution. Low and medium shade ground at 50% per axis, high at 75%, ultra and insane at 100%. The depth-aware resolve sends poorly covered quads to native shading. FSR and DLSS can accumulate a four-phase pattern. The full pass remains available during pipeline compilation. | Compare paving, grass, cliff edges and shorelines at rest and in motion. Include odd sizes and 100% as a reference. Time `terrain_grid` together with `world_tail` and `terrain_hit`. |
| Variable rate shading | The native hit image selects near ground for 2×2 shading. Water, silhouettes and discontinuities keep full rate. The rate attachment covers the native target and only the shading pass uses it. Devices forcing 1×1 with depth writes skip the pass. | Inspect tile boundaries at speed. Compare `terrain_rate` and total ground cost with the same scale. |
| Lamp shadows and reflections | Lighting produces compact lists, indirect dispatch counts and per-pixel validity masks. Each filter visits occupied tiles. Previous masks reject stale records. The histories use object motion where it differs from camera reprojection, with shorter accumulation on moving surfaces. | Check moving faces, polished metal, a lamp going dark and an abrupt camera cut. Run separate comparisons with `VIBE_LAMP_DN=0` or `VIBE_REFL_DN=0`. |
| Depth and culling | Vegetation reads the previous final depth directly before the next prepass. A cut invalidates previous visibility. The prepass and plant snapshots only copy when consumed. | Check foliage behind low walls, approaching ridges and vegetation after teleporting. Compare `VIBE_NO_HIZ=1` and `VIBE_PLANTS_FIRST=0` separately. |
| Scheduling | The graph walks dependencies from the requested output. The filters reuse one HDR target, with a dependency on each version at its first reader. Camera culls precede TLAS publication. Empty compute submissions are skipped. Shared resources outside the filter graph retain explicit synchronization. | Compare frame p99 and synchronization validation during changes to geometry, vegetation and characters. |
| Profiling | With `VIBE_PROF_DETAIL=1`, `gpu-compute` reports face morphs, group bounds, skinning, BLAS, TLAS and the queue span. The benchmark keeps the compute medians separate from the graphics sum because the queues can overlap. | Compare against a run without detailed queries. Check both shared and dedicated queues where available. |

The reservoir ring uses 144 bytes per internal pixel, about 285 MiB at 1920 × 1080 and 1,139 MiB at 3840 × 2160. Removing one full D32 copy avoids reading and writing a combined 15.82 MiB per 1080p frame. With both filters active at that size, clearing flags and current masks writes 648,000 bytes instead of clearing two 33,177,600-byte images. These are allocation and logical traffic calculations. Actual timing depends on the device, scene, compression and cache behaviour.

The two depth builds each passed validation for 174 modules. The shader report checks that the reduced writer never samples the two attachments it writes. An isolated Vulkan test on an Apple M3 Pro ran a compute producer using the shared tile helpers and two indirect consumers. The CPU reference matched all 187,382,202 pixel results and dispatch counts over six sizes from 1 × 1 to 5001 × 3403, including empty frames, single pixels, sparse and dense inputs and a history reset. This exercises the work lists separately from the game's fragment shader, ray tracing and lighting quality.

## Target GPU checks and next work

Run the same setup on both the baseline and the revised binary, each with matching shaders, warmed caches and frame generation off. Use the revised benchmark script on both. Change the output paths between runs. Confirm the selected backend and internal extent in the logs.

```sh
python tools/perf/castle_winter.py --out build/check-native --size 1920x1080 --backend taa --timings
python tools/perf/castle_winter.py --out build/check-forest --size 1920x1080 --backend taau --scale 0.77 --views forest --motion sprint --timings
python tools/perf/castle_winter.py --out build/check-face --size 1920x1080 --backend fsr3 --views gate --motion face --timings
python tools/perf/castle_winter.py --out build/check-4k --size 3840x2160 --backend dlss --views courtyard roofs --timings
```

Compare like seasons across builds. The script's `delta_ms` is winter minus summer within one build. Inspect total GPU time and frame p50/p99 separately. Compare the old `deferred_blit` interval against `skin_blur`, which now covers the remaining work in that interval. Include `deferred_lighting`, `light_vis`, `post_ltm`, `post_dof` and `post_mblur` where active. Repeat measurements to estimate noise. Use a separate run for validation layers.

1. **Forest.** Separate vegetation depth, colour and ray cost with [fixed forest views and primitive counts](FOREST_PERFORMANCE.md). Use `--detail` to compare `visibility_tiles`, `visibility_trace`, `visibility_lamps` and `visibility_join` where active.
2. **Castle and high terrain.** Separate shelter, terrain intersection and ground shading. Compare `VIBE_NO_SHELTER_MAP=1` and `VIBE_RM_QUAD=0` independently at the same GI interval. Check winter against summer and include the roof view. See [lighting comparisons](LIGHTING_PERFORMANCE.md#winter-and-the-castle).
3. **Slow frames.** If p99 spikes while pass times are stable, correlate terrain and vegetation streaming with graphics timeline waits. Compare the staged upload path with the conservative synchronization setting. Include rapid streaming, camera cuts and resizes under synchronization validation.

## Resolution and pass order

Use the allocated scene size when choosing a shader or an SDK mode. The menu can hold an unapplied value. For example, on a 1920 × 1080 display a 50% request with the default FSR 3 floor produces a 1478 × 832 scene. Changing that request to 67% still produces 1478 × 832. The frame-rate controller skips those equivalent levels. A scene-only resize keeps presentation intact unless frame generation requires the full teardown.

| Stage | Pixel grid | Reason |
| --- | --- | --- |
| World geometry, depth, motion, lighting and TAA | Internal scene | Motion and projection jitter refer to these pixels. The patch terrain path can reduce material shading while keeping depth and water at scene resolution. |
| Bloom | Starts at half the scene dimensions | The first level samples pre-sky TAA. On external upscalers TAA supplies bloom only and can be skipped with bloom off. Moving the source to the final sky-filled image would change which highlights bloom. |
| DLSS, FSR or TAAU | Display output | Only a ready producer for this input size is selected. Above 100%, internal TAA keeps the extra samples. |
| Local tone mapping | One eighth of each display dimension, rounded up | The mip chain ends when its longest edge reaches one texel or the configured level limit is reached. |
| Depth of field, motion blur and glare | Half-size lens fields, 16 × 16 motion tiles and display-sized colour | The first display-sized colour writer resolves scaled internal TAA. Motion blur following the lens already has a display-sized image. |
| Compose, then interface | Display | Compose handles scaling when no post colour pass ran. Sharpening precedes haze and fog. Sky transmission uses the same bilinear filter as the depth mask. |

At 3840 × 2160 the two optional RGBA16F TAAU histories account for 126.6 MiB. The optional lens intermediates account for another 174.0 MiB across five half-size eight-byte textures, one full-size RGBA16F colour and one full-size R32F depth texture. These are image payloads before allocation padding. The first active dialogue or story camera can incur a one-time allocation. Enabling aim blur prewarms the group before aiming. It remains available until the display size changes or the renderer exits.

### Verification

The spatial resolver uses the existing EASU filter below display size and integrates the source footprint for supersampling. See [the GPU sampling check](SHADERS.md#display-sampling). The native motion blur, glare copy and lens combine binaries match the baseline in both depth configurations. The variants add work for scaled internal TAA and can cost more than a single bilinear fetch.

For a hardware run, keep a fixed view at the river and repeat in the castle forest. Use a disposable settings copy. Record the actual scene and output sizes from the log alongside GPU pass times and frame p99.

- Use `VIBE_TEST_SCALE_UI=180:0.50,360:0.67,540:0.77,720:1.00,900:1.25,1080:0.77` on FSR 3 with a 0.77 floor. The first three requests share one resolution. The 1.25 frame uses internal TAA. Repeat with DLSS, with TAAU, and with both temporal upscalers off.
- On the FSR 3 path combine `VIBE_TEST_FG_TEARDOWN=240:480` with an unapplied render scale. The plain swapchain should keep the old scene dimensions. Try a real window resize during the transition as well.
- At an odd window size repeat with `VIBE_TEST_SHIMMER=1`, lens blur, motion blur and glare. Check roof and foliage edges, water highlights, sky transmission, text and camera cuts. Run synchronization validation separately from timing.
