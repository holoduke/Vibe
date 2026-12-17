# Forest performance and LOD audit

## 17 December 2026 · Tree visibility and terrain shadows

Tree thinning starts at about 585 m, previously 482 m. Half of a uniformly ranked stand reaches 855 m and the last 6% can reach the configured tree distance. At the 3,800 m preset the final fade starts at 3,268 m. Small or occluded trees can disappear earlier. The last-pixel test uses the camera projection at output resolution. The mesh budget still uses its calibrated reference lens. Range changes also invalidate the distant terrain colour bake.

The transition still draws both levels between 24 and 14.4 reference pixels at the default setting. The two masks overlap by up to ten percentage points on each side so the depth test can fill gaps between mismatched silhouettes. The baked views blend over a wider angle for large cards. The leaf normal now follows the wind, and fine relief uses the existing photo sample. At half detail the one-sided area of the leaf triangles went from 58.6% to 65.5% of full area for conifers and from 58.5% to 65.5% for broadleaf. This measure excludes texture alpha, viewing angle and overlap.

### Work estimate against 0ace3f20

`vibe_forest_lod` samples a flat, uniformly planted disc to 3,800 m at 5 m intervals, weighted by ring area. Each of the 31 living outdoor tree variants has unit scale and 256 rank samples per ring. The model uses the home planting rules, 1080p output, 90° horizontal camera at 16:9, 1.5 detail bias, one target triangle per reference pixel and a 24 px handoff. Visibility weights each tree by its fade. Both draws count during a blend. Projected card area uses the bounding disc. The model excludes frustum and occlusion culling, streaming delays, shading and shadows.

| Render scale | Fade-weighted trees | Triangles per planted tree | Cards per planted tree | Projected card pixels per planted tree |
|---|---:|---:|---:|---:|
| Native | 11.80% → 13.23% | 99.26 → 97.74 | 0.1237 → 0.1391 | 55.73 → 61.05 |
| Half | 11.68% → 13.23% | 56.97 → 55.85 | 0.1234 → 0.1391 | 55.73 → 61.05 |

Simpler distant collars, root cross sections and pine limb tubes bring total submitted triangles down by 1.5–2.0% in this model. The two closest physical meshes, branch paths and attachment points stay intact. The estimated area of tree cards rises 9.5%. Pixel cost and frame time need a game capture. The stream still has 180,000 slots. It frees departing instances before filling requests nearest first and retries failed allocations on the next scan.

### Sun projection

The nearest 7,000 vegetation and rock instances share the existing ray budget. Beyond its effective radius a compute pass projects resident tree crowns along the sun direction. Two grids share a 15.25 MiB buffer. Each texel stores depth and coverage. Terrain shaders compare depth before filtering and combine the result with traced shadow by maximum. This gives a soft approximation of a crown, with lighter bare trees in winter. Individual leaves and trunks are unresolved. A chart change, camera movement, changes to the light, season, lens, range or incoming trees refresh the cache. An idle view reuses the result.

The isolated Metal test on an M3 Pro covered four light directions, receivers above and below crowns, a camera overhead, both grid sizes, visibility and winter. All 156 checks passed. The full game requires Vulkan ray queries unavailable on this laptop. On a supported machine, compare both seasons with and without `VIBE_NO_TREE_SHADOW=1`. Record the `tree_shadow` interval on refresh frames, terrain shading, vegetation depth and colour, and total frame p50 and p99. Keep camera paths identical. Check the skyline during a slow pan, then fly above a ridge with the sun low and inspect shadow alignment through the handoff.

```sh
python tools/perf/castle_winter.py --out build/tree-sprint --size 1920x1080 --backend taau --scale 0.77 --views forest --motion sprint --sequence 8 --stride 4 --detail --timings
```

## 15 December 2026

Comparison against fb1d4707. Geometry counts use the game's generators. Current GPU frame time and visual quality in motion remain unverified. The local Mac lacks the Vulkan ray tracing features needed to run the full renderer.

## Where the frame goes

In the [December 3 measurements](ARCHITECTURE.md#L396), the native 720p forest view took 17.2 ms. Trees and shrubs cost 2.6 ms for 3.2 million triangles, lighting 4.5 ms. The field took 15.2 ms, with 4.2 ms for trees and 3.05 ms for grass. Vegetation can be expensive in both views. The forest result also warrants profiling lighting and shadows. Those captures predate the current root meshes. A previous reduction from 3.44 to 3.22 million forest triangles changed pass times by less than 0.05 ms.

The CPU streams instances and packs shared mesh ranges. The compute shader rejects distant, out-of-view and occluded instances and writes indirect commands. Depth and colour both pay for visible geometry. Leaf cutouts and overlapping crowns also consume pixel work. Lighting and ray tracing are separate costs. Four physical meshes supply nine raster ranges and a tenth range holds two-triangle tree billboards. Bushes stay on meshes. The triangle budget guides the choice of range. Rounding up to a range, keeping structural geometry and enforcing minimum detail can all put actual submissions above that budget.

## Triangles by distance

Mean **submitted triangles per surviving instance in one pass** at 1080p native, 80° vertical reference FOV, detail bias 1.5, one target triangle per projected disc pixel and 24 px billboard threshold. Each entry gives the previous and revised counts. Distance is to the bounding sphere centre. Each living outdoor archetype has equal weight at unit scale across 64 evenly spaced LOD phases. Both submissions count during a blend. Visibility, streaming, density and shadows are outside this model.

| Distance | Conifers (15) | Broadleaf (16) | Shrubs (11) |
|---:|---:|---:|---:|
| 25 m | 17,454 → 17,454 | 25,303 → 25,303 | 4,092 → 4,092 |
| 50 m | 17,454 → 15,313 | 25,303 → 22,331 | 4,092 → 4,092 |
| 100 m | 17,365 → 11,156 | 24,728 → 16,966 | 3,944 → 3,944 |
| 150 m | 14,644 → 9,798 | 16,042 → 11,717 | 2,992 → 2,992 |
| 200 m | 11,149 → 7,731 | 9,853 → 7,769 | 1,610 → 1,607 |
| 300 m | 6,219 → 4,851 | 3,394 → 3,124 | 864 → 793 |
| 450 m | 1,861 → 1,760 | 1,024 → 884 | 516 → 387 |
| 600 m | 804 → 705 | 535 → 373 | 374 → 272 |

At 0.5 render scale with the same output, 100 m broadleaf goes from 14,856 to 10,889 and 300 m from 1,530 to 1,160. Large trees can still be on meshes at 600 m. The cheapest range alone overstates typical savings.

| Range | Conifer | Broadleaf | Shrub |
|---|---:|---:|---:|
| b0 | 17,454 | 25,303 | 4,092 |
| b1 | 11,156 | 17,086 | 3,891 |
| b2 | 6,575 | 9,182 | 2,063 |
| b3 | 4,757 | 6,488 | 1,703 |
| b4 | 2,229 | 3,224 | 1,138 |
| b5 | 1,794 | 2,429 | 761 |
| b6 | 755 | 1,083 | 469 |
| b7 | 631 | 867 | 363 |
| b8 | 518 | 678 | 190 |
| b9 | 2 | 2 | — |

## Changes and tradeoffs

- **Roots.** The previous b1 retained fully tessellated roots. Each ground-following vertex can sample six heights and a lawn mask per pass. For outdoor trees b1 now combines the complete b0 crown and trunk with b2 roots using existing vertices. Both collars fit the 16-sided trunk. A b0 tree can move to b1 once a scaled metre at the nearest sphere edge projects below 16 output pixels, staggered by instance. Existing b1 trees also use this range. The full crown can submit some extra collapsed leaves there. Ray tracing keeps its four original range choices, so check contact shadows at the root switch.
- **Distant wood.** The two coarsest outdoor meshes use fewer tube sides and skip isolated nearly straight limb rings. The first two physical meshes and leaf attachment points are unchanged. The coarser shapes are shared with ray tracing. Inspect trunk silhouettes against sky. Wind now exits before sampling gusts beyond the existing cutoff.
- **Fading.** The old growth ramp was as wide as minimum detail. At 3% detail, total broadleaf triangle area after leaf growth was 16.1% of its full-detail leaf area. Narrowing the ramp for persistent leaves raises that to 34.5% and conifers go from 14.5% to 31.1%. This proxy ignores alpha, overlap, viewing angle and winter. Extra leaf coverage can increase pixel cost. At 22% detail the area is unchanged. The culler also checks the packed fade so rounding to zero cannot draw both levels at full strength. The existing 24 to 14.4 px dither band stays in place. Abrupt changes can still come from the baked angle selection, the 300 m card depth switch or a streamed instance being removed. Check these separately during motion.
- **Terrain.** Eleven quadtree levels use 3.125 cm to 32 m spacing. The three finest levels are reserved for steep nearby relief. Each visible patch has 4,489 vertices and 8,712 triangles with skirts. Traversing six columns at a time keeps neighbouring rows close. A simulated 16-entry LRU cache misses 5,159 times per patch versus 8,844 in row order. Real GPU reuse varies. The 16-bit index buffer takes 52,272 bytes instead of 104,544. Coverage, diagonals, winding, patch density and reach stay fixed. [Earlier ground tests](ARCHITECTURE.md#L1471) on an RTX 4080 at 1080p and half scale measured patches at 0.3–0.5 ms, terrain hit at 0.4–0.8 ms and ground shading at 0.5–0.9 ms. High aerial views need separate far-march profiling.

## Reproduce

Build the optional CPU tool in a configured game build and run from the project root. Adjust the executable path for multi-configuration builds. The tool now compares the December 15 growth ramp with December 17 and prints the disc estimates after the per-species results.

```sh
cmake --build build --target vibe_forest_lod --config Release
VIBE_VEG_DENSE_ROOTS=1 VIBE_VEG_DENSE_TUBES=1 build/vibe_forest_lod
build/vibe_forest_lod
```

On the Windows Vulkan host, use the fixed views with one game copy and a warm shader cache. These switches isolate geometry in the same binary. Use fb1d4707 with its matching shaders for a complete baseline.

```sh
bash tools/perf/views.sh dense "forest field station" VIBE_VEG_DENSE_ROOTS=1 VIBE_VEG_DENSE_TUBES=1 VIBE_LOG_PRIMS=1
bash tools/perf/views.sh revised "forest field station" VIBE_LOG_PRIMS=1
bash tools/perf/views.sh detail "forest field station" VIBE_LOG_PRIMS=1 VIBE_LOG_GRASS=1 VIBE_LOG_VEGLOD=1 VIBE_LOG_TERRAIN_PATCHES=1
SWEEP=120 bash tools/perf/views.sh sweep "forest field"
```

Compare repeated runs without logging for timing. Record total frame time, CPU time, vegetation depth and colour, grass, terrain, shadows and lighting. The new `[veg-prims]` line breaks down `c_veg` by range after GPU culling with ordered draws. Avoid adding those subtotals to the total. `[veglod]` is a CPU estimate before occlusion. Use a slow forward and reverse walk through the same tree line, then a lateral pan at fixed distance. Compare normal playback and `VIBE_VEG_LOD_COLOURS=1`. Record frame-time spikes during streaming as well as steady-state medians.

## Tree filtering across seasons

Mesh leaves use the same explicit atlas gradients in the depth and colour passes. Both capture the footprint before the mesh and impostor dither. A narrow, angled twig keeps a smaller inset on its narrow axis. Intermediate footprints sample up to about a quarter mip finer. Impostors use up to 0.38 mip finer filtering during handoff and return to the original filter at mip 3.5. The triangle budget, transition distances and number of texture instructions are unchanged. Cache traffic can still change.

Compare the forest shots from `tools/perf/castle_winter.py --views forest` with the previous build, then repeat a slow pan with the usual upscaler and at native resolution. Check leaf tips against bright sky, thin branches, colour bleeding across species and flicker in the far distance. Use the existing LOD colours to distinguish mesh blur from the impostor handoff.
