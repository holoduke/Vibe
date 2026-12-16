# Renderer review, 16 December 2026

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

Streamed trees now stage the final value of each changed slot before GPU culling. Each frame slot tracks its own pending group bounds. The upload ring grows in reusable 2 MiB pages instead of writing directly to an in-use buffer on overflow. A burst can increase retained staging memory until shutdown. The frame-start dependency remains in place because it also protects shared render targets.

A standalone Vulkan transfer test exercised the upload code for 120 frames with two slots and 180,000 records, switching between no changes, sparse edits, repeated writes and dense replacements. All 691,200,000 bytes read back matched the CPU reference. Each slot reached three pages. This test isolated transfers and did not run the game's ray queries or synchronization validation.

For slow frames, compare `veg-stream` and `+frame-uploads` in the CPU profiler with `uploads_tlas` in the GPU log. The CPU figures measure preparation and recording. The GPU interval also includes other uploads and TLAS publication. Compare the same route with `VIBE_SERIAL_FRAMES=1` in a separate run. The benchmark records these overrides in `run.json`.

## Target GPU checks and next work

Run the same setup on both the baseline and the revised binary, each with matching shaders, warmed caches and frame generation off. Use the revised benchmark script on both. Change the output paths between runs. Confirm the selected backend and internal extent in the logs.

```sh
python tools/perf/castle_winter.py --out build/check-native --size 1920x1080 --backend taa --timings
python tools/perf/castle_winter.py --out build/check-forest --size 1920x1080 --backend taau --scale 0.77 --views forest --motion sprint --timings
python tools/perf/castle_winter.py --out build/check-face --size 1920x1080 --backend fsr3 --views gate --motion face --timings
python tools/perf/castle_winter.py --out build/check-4k --size 3840x2160 --backend dlss --views courtyard roofs --timings
```

Compare like seasons across builds. The script's `delta_ms` is winter minus summer within one build. Inspect total GPU time and frame p50/p99 separately. Compare the old `deferred_blit` interval against `skin_blur`, which now covers the remaining work in that interval. Include `deferred_lighting`, `light_vis`, `post_ltm`, `post_dof` and `post_mblur` where active. Repeat measurements to estimate noise. Use a separate run for validation layers.

1. **Forest.** Separate vegetation depth, colour and ray cost with [fixed forest views and primitive counts](FOREST_PERFORMANCE.md). Profile `light_vis_tiles.comp` separately from the tracing and join passes to see how much of the measured tile saving carries over to the game.
2. **Castle and high terrain.** Separate shelter, terrain intersection and ground shading. Compare `VIBE_NO_SHELTER_MAP=1` and `VIBE_RM_QUAD=0` independently at the same GI interval. Check winter against summer and include the roof view. See [lighting comparisons](LIGHTING_PERFORMANCE.md#winter-and-the-castle).
3. **Slow frames.** If p99 spikes while pass times are stable, correlate terrain and vegetation streaming with graphics timeline waits. The upload ring still starts with an all-commands dependency protecting shared resources. Changing it needs a resource-by-resource synchronization test under overlapping frames.
