# Forest micromaps and motion

## Selecting a forest renderer

Open **Settings** on either the **Game** or **Graphics** tab. Under **Forest renderer (restart required)**, choose **Classic** or **Enhanced (OMMLOD)**. Choose **Apply on restart** to save the preference and keep playing. The line below shows the active renderer and the one that will load when you quit and reopen Vibe. **Cancel**, Escape or the controller's back button leaves the preference unchanged. Selecting the running renderer again withdraws a pending switch.

The engine selects one renderer when it creates the graphics device. The switch leaves the current world, tree buffers and ray structures in place. Both renderers use the same procedural trees and distant tree images. Classic skips progressive branch reduction, the extra wind buffers, coverage filtering and hardware leaf masks. Enhanced skips cluster setup on devices without the required micromap support. If the leaf mask bake fails, the worker uses the ordinary tree images and skips the two-sided surface bake.

After upload, the engine releases the CPU leaf sheet before preparing other materials and releases the tree colour atlas before uploading the normal atlas. For the island's 4096 × 2048 and 4608 × 4608 RGBA8 images, this shortens the lifetime of 32 MiB and 81 MiB of temporary data respectively.

New profiles and profiles without a saved renderer start with **Enhanced (OMMLOD)**. It adds progressive branch detail, distance-based motion and hardware leaf masks where supported. [The defaults](../../src/engine/forest_renderer.h) request all four [advanced options](#advanced-forest-options), as does the first switch from an untuned Classic profile. Open **Advanced forest options** to tune them. Returning to Classic keeps those choices for the next switch, even when you turned all four off. Density, draw distance and graphics presets remain independent.

Existing profiles retain their `forest_omm` and `forest_advanced` settings. The `forest_configured` flag distinguishes a deliberately empty option set from an old Classic profile with zeroes. The [selector](../../src/engine/vk_engine/ui/forest_settings.h) compares the saved choice with the options requested at startup, so hardware fallback does not trigger a restart prompt.

For comparison use `VIBE_FOREST_OMM` at launch. This overrides only the current run.

| Value | Wind and motion | Ray geometry |
| --- | --- | --- |
| 0 | Classic | Original tree meshes with shader alpha tests |
| 1 | Cached per visible plant, with distance and wind dependent detail | Hardware masks and whole-tree proxies on capable devices |
| 2 | Same as 1 | Original ray path, also the fallback for 1 |

Check `[forest]` in the game log for the selected mode and the actual number of masked shapes. The hardware path needs `VK_EXT_opacity_micromap`, the micromap feature and four-state subdivision level 7. A missing feature, invalid atlas, unavailable entry point or failed optional buffer allocation leaves the ordinary ray shapes in use. The setting is independent of the graphics preset and subgroup voting.

## Implementation plan and result

1. **Keep one procedural world.** Both modes consume the same archetypes, painted home zones, river shrubs, streamed slots, destruction flags and winter bank. The existing raster draws, collision and terrain masks stay in place. Zone repaint and initial setup both size the motion buffer to include streaming capacity.
2. **Bake once per species tile.** The [leaf worker](../../src/engine/vk_engine/places/world_textures.cpp) uses the combined 4 by 2 sheet, including the second-sheet fallback. The [coverage baker](../../src/engine/leaf_coverage.h) uses the [OMMLOD indexing functions](../../third_party/ommlod/micro_index.h) and the two triangle parameterizations of [the ray shader](../../shaders/leaf_rt.glsl). Vibe already stores the twig projection as a textured card. This path converts that projection directly to coverage and retains Vibe's shading. Intermediate branch geometry uses the [progressive simplifier](#progressive-branches-and-two-sided-crowns).
3. **Choose the ray representation.** Each tile supplies two masks to a single shared [Vulkan micromap](../../src/engine/vk_engine/nature/leaf_micromaps.h). The geometry selects the tile with a base triangle and a repeating pair of indices. An area sum over occupied blocks rules out fully empty regions with a filter margin. At levels 0 and 1 the remaining candidates still evaluate the filtered texture and any coloured transmission. At levels 2 and 3 hardware resolves the two unknown states as binary misses or hits using estimated mip-2 coverage. Faint edges and distant light transmission can therefore differ.
4. **Reduce distant geometry.** The final ray level for eligible outdoor trees uses three crossed views from the existing 64-view [tree bake](../../src/engine/vk_engine/nature/veg_impostor.cpp). Each has two triangles. Their planes use the original bake axes, centre and radius. [Fixed stochastic coverage](../../src/engine/forest_proxy.h) keeps partial texels stable as the camera moves. Invalid views fall back to ordinary meshes. Dead trees, planters and shrubs keep their mesh shapes. The winter bank for bare branches never consumes a map. Existing level hysteresis, instance masks, transformations, and shadow fade still apply.
5. **Share motion across passes.** The [GPU culler](../../shaders/veg_cull.comp) evaluates gusts for both animation clocks once per surviving moving plant. One packed word at the end of the fade buffer carries both strengths and the two [projected motion weights](../../shaders/forest_motion.glsl). The depth and colour passes read the same word, including during LOD overlap. Inside the local wind field both weights stay at full detail. Outside it the estimated displacement fades from full at one pixel to zero at 0.42 pixels, independently for leaf tumble and branch swing. Crown lean, nearby trampling and the original wind cutoff still apply. The leaf and branch weights use a stable gust envelope to avoid switching detail with every gust.
6. **Compare both implementations.** Build with `bash tools/dev/bld.sh vfwalk --tests=veglod`. Test with the same camera and settings in the same build. The standard quick run uses `--tests`. Validation and timing runs are separate. The profiling query for the early plant pass now finishes before that render pass ends.

The CPU atlas work runs before filtering and is joined before ray setup. The temporary input, index and scratch buffers live through all initial builds and copies. If the driver requires resident micromap data, the bank holds it until its last referencing structure is gone. Uploaded masks and tree geometry scale with the number of models. Motion uses four bytes per placement. Wind shadows add another four bytes per placement and a 144 KiB pose pool.

## Original measurements on 21 December 2026

Two ground-level views on the same RTX 4080 at 1280 × 720, summer at 14:00, render scale 1, frame generation off, yaw 0 and pitch −0.05. Each launch used 640 requested frames and the same settings, without validation or primitive counters. The table uses the median of the final six GPU samples for each view. Draw adds `d_veg` to `w_veg` before taking the median. Total is the `gpu-passes` sum across the frame. It includes other work and can vary with load.

| Camera X, Z | Mode | Draw, ms | Deferred lighting, ms | Total, ms |
| --- | --- | ---: | ---: | ---: |
| −120, −95 | Classic | 1.20 | 1.570 | 10.405 |
| −120, −95 | Motion and masks | 1.18 | 1.535 | 10.180 |
| 139.4, −3.2 | Classic | 1.32 | 1.375 | 9.515 |
| 139.4, −3.2 | Motion and masks | 1.31 | 1.300 | 9.225 |

These views took 2.2% and 3.0% less GPU time respectively. One additional ground-level comparison using the motion-only override showed little change. These measurements cover only the tested hardware, resolution and views.

The game reported 227,870 placements including streaming slots. The 16 shared leaf masks ruled out 132,494 of 262,144 microtriangles before shader testing. Another 186 masks covered 31 whole-tree variants whose last ray level previously contained 42,607 triangles in total. These counts refer to the reusable model set. There were 169 other masked shapes. The 280 tree ray structures used 75.55 MiB before compaction and 41.21 MiB after it on classic. The alternative used 93.28 MiB and 36.22 MiB respectively, plus a resident 831,744-byte map and about 0.87 MiB for motion. Startup needs additional headroom.

### Repeat the checks

Use a normal test profile with frame generation off and render scale 1. Set the player X and Z as above and use the same yaw and pitch. Run each camera twice with the two settings, reversing the order on the second camera. For example, with a matching `build/trshot/forest.cfg` run `bash tools/dev/run.sh forest 640 BUILD=vfwalk VIBE_TEST_HIDE=1 VIBE_TEST_GROUND=1 VIBE_SHOT_NO_BODY=1 VIBE_SHOT_NO_HUD=1 VIBE_FOREST_OMM=1`. Preserve the log before changing the final value to 0.

For image checks set `VIBE_TEST_ANIM_TIME=10`, omit the ground hook and hold the eye fixed. Use `vibe_texpack --compare-shots` on the two screenshots. The canopy view at (−120, 60, −95) with pitch −0.15 returned a mean absolute RGB difference of 0.605 on the 0–255 scale. At (139.4, 38.287, −3.2) with pitch −0.05 it was 1.076. The fractions of pixels with any channel changing by more than 16 levels were 0.104% and 0.755% respectively. The comparisons include temporal rendering noise.

A saved-setting run at the volcano had 38,838 live plants from 2,899 streamed cells. Synchronization validation covered the summer-to-winter transition and a separate winter run with ordinary atomics and plant counting. Both completed without validation errors. The test machine's Vulkan loader also logged an unrelated missing overlay manifest. The portable mode was forced on this GPU. Other vendors, live painting and a long-distance traversal still need field testing.

## Advanced forest options

With **Enhanced (OMMLOD)** selected, expand **Advanced forest options** and restart the game after changing the options. **Enable all forest features** restores the full set. The saved `forest_advanced` value is the sum of the bits below. For a single run set `VIBE_FOREST_OMM=1` and `VIBE_FOREST_ADVANCED` to that sum. Use 0 for the original experiment, 6 for clusters with adaptive ground, 8 for moving shadows alone, 14 to combine those three, or 15 for everything. Unsupported hardware components fall back separately. Check the log for actual activation.

| Bit | What changes | How to check |
| ---: | --- | --- |
| 1 | [Partitioned acceleration structure](https://docs.vulkan.org/refpages/latest/refpages/source/VK_NV_partitioned_acceleration_structure.html) shared by all ray queries | `[ptlas]` reports capacity. `VIBE_LOG_TLAS=1` adds GPU input sizes or CPU write counts. |
| 2 | [Cluster acceleration structures](https://docs.vulkan.org/refpages/latest/refpages/source/VK_NV_cluster_acceleration_structure.html) for the last ray detail level of leafy tree archetypes | `[clas]` reports crowns actually built. Requires the leaf micromap bake. |
| 4 | Screen-error refinement for the terrain depth mesh | Requires terrain patches and the terrain ray marcher. `VIBE_LOG_TERRAIN_PATCHES=1` reports the patch distribution. |
| 8 | **Nearby tree shadows follow wind** | Look for the number of extra ray shapes and active groups in `[forest]`. |

### Scene updates

1. Keep the existing scene list, slot ordering, custom IDs, visibility and hit-group offsets. Group plants by placement origin and mesh parts by the centre of their world bounds. This keeps models with identity transforms in the correct spatial cells. Bins hold at most 512 entries. Limit cell probes and reserve two fallback partitions per 512 slots for overflow and moving objects. `engine/scene_partitions.h` rewrites moving and terrain entries even when a refit kept the same address. It compares retained entries and retires the old tail on shrink. An unchanged slot still moves if its partition changes.
2. Stage one edit stream per frame in flight. Submit the in-place build at the graphics publication barrier after earlier ray readers and the compute work that updates poses. The classic path still builds a staged TLAS on compute and publishes a clone. Both pass the ray scene's device address in a uniform block as in [NVIDIA's Vulkan tutorial](https://github.com/nvpro-samples/vk_raytracing_tutorial_KHR/blob/v2/raytrace_tutorial/22_partition_tlas/README.md). This changes the descriptor layout and shader interface together. Rebuild and ship the shaders with the executable.
3. Preserve the distant binary decisions when using the partitioned backend. The ordinary force-two-state flag would select explicit bounding boxes in this API. A duplicate set of 16 masks stores the low bit of each two-bit state directly. Nearby material tests keep the original maps.

### Crown clusters and terrain

`nature/crown_clusters.h` builds one six-triangle cluster per distant tree model directly from the same three procedural projections and opacity masks. A second indirect build consumes the first build's cluster addresses. One startup readback returns the bottom-level addresses for the existing placement system. It skips building duplicate conventional structures for those levels. Clusters and maps live until the bank is retired. Near branches, rocks and winter variants retain their ordinary structures.

The [adaptive tessellation sample](https://github.com/nvpro-samples/vk_tessellated_clusters) uses a different geometry pipeline. Here the existing quadtree measures midpoint error on both axes and diagonals of its cached 5 by 5 ground samples. It projects that error with the camera focal length, targeting about 0.65 pixels. The estimate assumes smooth quadratic curvature. Distance limits, 10% hysteresis and the 1,024-patch budget bound changes. Borrowed boxes use distance until the worker returns the samples. The worker prefetch walk uses the same criterion. Skirts, the final terrain hit refinement, roads and planting masks are shared.

### Enhanced shrub rendering

The five woodland shrubs and six riverside willow and alder models share the outdoor trees' [procedural branch layout](../../src/engine/forest_lod.h). Enhanced maps bark along their stems and simplifies the wood at three mesh levels. Each transition draws the outgoing wood prefix and keeps all leaves on the incoming mesh. The [GPU culler](../../shaders/veg_cull.comp) and CPU triangle report use the same [stem width test](../../shaders/veg_stem_lod.glsl) for both draws. The first root transition, lower trunk and distant crown silhouettes remain specific to trees.

With moving shadows enabled, the 31 living tree models and 11 shrubs share the existing pool of 4,096 poses. The hardware path reports the shrub and garden subsets of the leafy ray shapes in the log. Expect 44 shrub shapes across four ray levels. Potted plants keep their own placement and wind rules. Grass, wildflowers and forest-floor plants use the shared [GPU plant lists](../../src/engine/vk_engine/nature/plant_gpu.cpp) in both modes. Use `VIBE_LOG_GRASS=1` for their counters and `VIBE_FOREST_OMM=2` to check the shader fallback.

Shrubs use outgoing wood buckets 1, 3 and 5. The [draw layout](../../src/engine/veg_lod.h) pairs the first two in one allocation. The last grows from the back of bucket 8 because a distant shrub never requests a branch transition. This reduces the extra storage from three visible IDs and fade words to one pair per shrub, including streamed capacity. In the same world the buffers fell from 28.47 to 26.74 MiB.

On 22 December 2026 the six matched 1280 × 720 views used 415 frames each. The combined vegetation depth and colour, scatter and plant culling passes averaged 1.19 ms against 1.20 ms before this change. The visible ID and fade buffers grew from 25.88 to 28.47 MiB and compacted vegetation ray structures from 59.42 to 61.67 MiB.

### Woodland undergrowth

The [shrub selector](../../src/engine/forest_stand.h) groups five growth forms into loose thickets using an 11 m noise field. Wet ground favours upright willow shoots. Birch saplings grow in young canopy gaps, with spreading brambles, hazel and low scrub elsewhere. In dense woodland 37% of shrubs keep their independent roll. The same choice runs on the home tile and in streamed cells. Painted sites and upland scrub keep their original selection rules. The [tree generator](../../src/engine/world_props_meshes.inl) also gives an existing pine a leaning, one-sided crown and a short broadleaf a low fork.

The [floor selector](../../shaders/forest_floor.glsl) replaces a share of leaf drifts with flowering wood sorrel under broadleaf trees and red-berried wintergreen, especially under conifers. In autumn more of the sorrel sites carry fallen leaves. Both use the existing placement candidates, root and slope limits, ground alignment and short-distance fade. The [meshes](../../src/engine/forest_floor.h) have three detail levels. Material numbers 48 to 50 identify leaves and stems, petals and fruit in the visible and shadow passes.

Run the `forest` and `plant_lists` tests for distribution, clearance, material boundaries and culling bounds. Set `VIBE_LOG_GRASS=1` to see the GPU counts for sorrel and wintergreen at each detail level.

Six matched 1280 × 720 views on 22 December 2026 used 415 frames each in Enhanced mode. The vegetation depth and colour passes, scatter draw and plant culling together averaged 1.17 ms before and 1.20 ms after, using the median of the final eight GPU reports per pass in each view. The mean reported GPU frame time changed from 8.75 to 8.73 ms in this single comparison. The packed plant buffer went from 13.0 to 13.4 MiB. A separate Classic run recorded up to 19 sorrel clusters and five wintergreen clusters in view together.

### Woodland variation

The home tile and streamed cells call [stand::grow](../../src/engine/forest_stand.h) in home coordinates. A 73 m noise field and slope exposure favour spruce in shade, pine on intermediate ground and open larch crowns in sunnier patches. Low ground near water favours willows. Birch tends to grow in young patches, while oak and maple dominate other broadleaf stands. The planter keeps a mix of neighbours, particularly for species with only one model. One ordinary conifer and one broadleaf slot now supply larch and willow at all four mesh levels.

Noise at 36 m and 14 m breaks the canopy into patches of shorter trees. Shrubs grow taller in these openings. The spacing test still uses the original size, so the sequence of accepted trunks stays fixed. Collision, root lift and distant tree selection use the final size. Painted vegetation skips these growth rules, as do veteran trees and standing dead trees.

On 22 December 2026, the five matched woodland views at 1280 × 720 in Enhanced mode averaged 0.590 ms before and 0.547 ms after for the vegetation depth and colour passes combined. Each view used the last eight smoothed GPU reports from 465 frames. One view rose from 0.70 to 0.73 ms. The home tile kept 10,300 conifers, 2,359 broadleaf trees and 24,604 bushes. Both renderers use the same planting data. The `forest`, `roots` and `veglod` tests cover the distribution and placement rules, tree geometry and distance selection.

### Standing dead trees

Both [home placement](../../src/engine/world_props.cpp) and [streamed cells](../../src/engine/vk_engine/nature/veg_stream.cpp) use the [same rule](../../src/engine/forest_stand.h) after choosing a site and species. In closed forest each ordinary tree has a 4.2% base chance of standing dead. A noise field sampled on a 32 m grid raises this to at most 20.2% in small patches. The probability falls to zero in open ground. Old-growth models, painted sites and garden plants are excluded. Bruna keeps its own rule for the fire-killed stands.

A second hash chooses a broken crown for 38% of the dead trees. The [tree generator](../../src/engine/eztree.cpp) sizes the tree before shortening the trunk or limbs. It keeps the original roots, seals the breaks and omits the twigs. Existing tree positions, rotation, spacing and stream ranks are preserved. The chosen model supplies the trunk collision height.

Use `VIBE_LOG_VEG=1` for example locations and totals on the home tile. Run `--tests=forest,roots` for distribution, repeatability and all four mesh levels.

### Tree shadow transitions

[Leaf shadow weights](../../shaders/leaf_shadow.glsl) depend on the distance from the camera to the surface receiving the shadow. **Exact sun shadows nearby** blends from individual leaves to solid cards over 52–88 m. **Adaptive canopy** uses 90–140 m for direct light and 26–46 m for the blocker search and short ambient occlusion rays. The exact and solid settings keep their respective endpoints. Trunk rays move away from the bark over 46–74 m.

[Sun visibility](../../shaders/dl_vis.glsl) records whether each ray crossed a leaf card. An open ray through a gap loses light once across the blend, even when it passes through several overlapping cards. A ray that misses the tree stays clear. As the sample budget falls, the extra rays lose weight and the surviving rays move to the next sampling pattern. The shader normalizes light and tint by the same weight.

[Terrain shadows](../../shaders/terrain_rm_sun.glsl) blend the soft and distant rays separately for direct light and sky fill. Only light transmitted by nearby leaves carries their tint. The ground cache stores the distant endpoint. In the overlap the terrain pass can trace a live cutout ray even when the cached value is available, so moving the camera changes the blend immediately.

[Vegetation tests](../../tests/test_veg_lod.cpp) exercise the curves and sample weights. To check motion, hold the sun and wind still and move the camera toward and away from a sunlit stand. Check gaps, trunks and the ground beneath them. The shadow fades are independent of the discrete geometry levels used for ray tracing.

### Moving crown shadows

Enable **Nearby tree shadows follow wind** for moving sun shadows, ambient occlusion and indirect light on nearby foliage. The option works with both implementations of the ray scene. In the log, `[forest] wind shadows` reports the number of placements and crown groups updated when `VIBE_LOG_TLAS=1` is set.

- At mesh upload, [branch_shadow.h](../../src/engine/branch_shadow.h) groups paired leaf triangles by their attachment point, on four sides and two heights of the crown. Crossed cards stay together. The extra index ranges reuse the original vertex buffer. Neither the raster order nor the regular ray model changes. The first foliage bank also builds and compacts a trunk and up to eight leaf groups per eligible archetype. The winter bank can retire independently.
- At scene update, select up to 24 trees and shrubs at the highest ray detail within 38 m. Estimate projected branch travel from each plant's scaled height times the wind envelope divided by distance. The changing gust phase stays out of the ranking. Keep their original material IDs, masks and atlas tags. Leave the trunk anchored. Use the same wind front, strength and branch phase as the raster shaders, sampled at the centre of each group. A shear makes the motion fall to zero at the root. This approximates groups of branches. Individual leaf rotation, local gust impulses and trampling stay in the raster animation.
- Ease movement down between 20 and 38 m. When either budget fills, fade motion from rest at the first excluded plant's score to full strength at 1.25 times that score. This lets two plants exchange slots at rest. A placement must fit in full after all regular scene slots have been assigned. At zero wind, on a bare winter tree, after destruction or outside the active set, the original scene list is sufficient. The cached placement records are never deformed, so the motion cannot accumulate across frames.

### Paired runs on 21 December 2026

On the RTX 4080, hold the camera and animation time fixed at 1280 × 720, render scale 1, 14:00, summer. Use `VIBE_FOREST_OMM=1`, `VIBE_NO_SUMMER_SHADER=1` to hold the terrain variant constant, `VIBE_TEST_ANIM_TIME=10`, `VIBE_SHOT_NO_BODY=1`, `VIBE_SHOT_NO_HUD=1`, `VIBE_LOG_TERRAIN_PATCHES=1` and `VIBE_LOG_TLAS=1`. Record 645 frames through `tools/dev/run.sh`. Compare the median of the final six GPU pass sums. These are isolated samples, with validation off for timing.

| View (X, Y, Z) | Original motion and masks | Clusters and adaptive ground (6) | Plus partitioned scene (7) | Patches before → after |
| --- | ---: | ---: | ---: | ---: |
| Ground (139.4, 38.287, −3.2) | 9.02 ms | 9.03 ms | 9.13 ms | 161 → 122 |
| Canopy (−120, 60, −95) | 10.00 ms | 9.94 ms | 10.18 ms | 160 → 119 |

The 31 clusters and their bottom levels used 59,392 bytes in addition to the shared mask bank. At the default 32,768 slots the partitioned structure occupied 11,650,176 bytes. Its 24 m cells reduced overlap compared with grouping by slot alone. The final logged updates wrote 231 of 15,205 slots on the ground and 389 of 14,859 at canopy height.

The first implementation gated the shared shadow and ambient occlusion pass on the classic scene handle. This disabled the pass for the partitioned backend. [light_port.cpp](../../src/engine/vk_engine/render/light_port.cpp) now checks the bound ray scene buffer. Verify that `light_vis` appears in the GPU timing log when enabled. Deferred lighting for mask 7 fell from 2.77 to 1.29 ms on the ground and 2.60 to 1.41 ms at canopy height. The original totals of 10.16 and 11.04 ms included this bug. The corrected partitioned scene still costs slightly more than mask 6 in both stationary views.

Compared with the original experiment, the fraction of screenshot pixels differing by more than 16 levels was 0.000% and 0.031% for mask 6, and 0.000% and 0.032% for mask 7. The two mask 7 results had previously been 1.415% and 1.002%. Testing identical leaf masks on the classic backend and moving everything to the global partition ruled out those two explanations.

Adding moving crown shadows to mask 7 brought the ground view to 9.21 ms. It moved 188 groups across 24 trees. The extra 265 shared shapes increased compacted geometry from 36.18 to 52.65 MiB. This view used a fixed wind clock for comparison. Separate validation runs with the clock advancing covered summer on the partitioned backend and winter on the conventional backend.

The focused `veglod` suite exercises slot reuse, overflow, removal, refits, projected error and hysteresis. The standard `--tests` run skips slow simulations. Hidden runs with `VIBE_VK_VALIDATION=sync` and `VIBE_CHECK_TLAS=1` covered classic, summer and winter scenes. Check the log for stale references, validation messages and device loss.

## Leaf relief and distant crown filtering

Both experimental modes use the same foliage shading, including the shader fallback on devices without micromaps. The classic option keeps the original atlas blits and cut curve. A restart is sufficient after rebuilding the shaders and executable. There is no new cache format or additional asset to cook.

- At close range, `cube.frag` uses the photo's colour and coverage to estimate relief across veins and around the edge of a leaf. Four offsets stay inside the current atlas cell. The effect fades out as the spray shrinks below about 77 pixels along its narrower projected dimension. Rest height in `veg.vert` and the reconstructed height on a baked tree give the crown a consistent colour gradient.
- [The worker filter](../../src/engine/forest_filter.h) runs after the ray proxies and the overhead stand are prepared. In individual views it decodes the octahedral normals before averaging their directions. It weights normals, depth and the fraction of leaves by coverage at each of the four sampled mip levels. The stand has its own premultiplied data and keeps ordinary averaging. The resulting RGBA8 upload has the same number of levels as the old GPU blit. The baked colour atlas stays unchanged.
- For each model, four bilinear samples per texel across 64 views give a coverage histogram at mip levels 2, 3 and 4. Each cutoff minimizes the difference from the area implied by the alpha values. Three five-bit cutoffs fit in the fraction of the existing block number. `veg.vert` moves that fraction to the flat kind varying. [The shared sampler](../../shaders/veg_leaf.glsl) interpolates the cutoffs using the actual mip in both the depth and colour passes. In the lighting pass, bark-dominated pixels on distant trees now receive solid shading.

### Checks on 21 December 2026

Build with `bash tools/dev/bld.sh vfwalk --tests=veglod`. The tests cover the normal fold, transparent neighbours, depth, leaf fraction, coverage bins, the packed curve, the stand boundary and the chain down to 1 × 1.

For the atlas check, set `VIBE_DUMP_IMPOSTORS` to a writable RGBA file path. Compare each model's total covered area from its 64 tiles against the sum of its original alpha values scaled to the mip. Integrate with a separate 4 × 4 grid of bilinear samples per texel, clamped within each tile. Sum the absolute differences over all 33 models and divide by their summed reference area. The baseline uses the old global cut at the raw footprint corresponding to each sharpened mip. This measures the uncompressed atlas before view blending, compression and temporal reconstruction.

| Baked tile size | Previous area error | Filtered area error |
| --- | ---: | ---: |
| 24 × 24 | 5.27% | 0.45% |
| 12 × 12 | 12.22% | 0.67% |
| 6 × 6 | 32.80% | 1.91% |

Using the paired-run settings above with mask 15, the hillside at (−200, 193, −180), yaw 2.1, pitch −0.38, 15:15 took 0.60 → 0.63 ms in the two vegetation passes and 10.49 → 10.59 ms for the sum of GPU passes. The close leaf check at (139.4, 38.287, −3.2), yaw 0, pitch −0.05, 14:00 took 1.24 → 1.30 ms for vegetation and 9.21 → 9.22 ms overall, before the final distant cutoff refinement. All figures are local samples, with the same held camera and animation time within each pair. The extra filtering on the startup worker took 67–130 ms on the final two runs. A separate winter run used synchronization validation, and mode 2 exercised shader cutouts on the same GPU.

## Forest reference audit

Checked 21 December 2026 against the [five techniques in the article](https://github.com/NVIDIA-RTX/Whitepapers/blob/main/blogs_demos/forest_blog/README.md), the [authors' slides](https://highperformancegraphics.org/2026/_assets/slides/Dietger_slides.pdf) and the [Vulkan source at 2c1831f8](https://github.com/nvpro-samples/vk_forest_ray_tracing/blob/2c1831f8f028f0319bb611658e59bcf6bd31ee90/IMPLEMENTATION_NOTES.md). This is a source comparison and a local game test. The sample's reported frame rate and memory savings do not transfer to this game.

The four advanced switches control separate experiments. Even if all four activate, the game still uses raster visibility for the main camera and ray queries for lighting. Confirm the actual device path in the startup log. An option being requested is insufficient evidence that the hardware feature ran.

| Feature | Game implementation | Difference from the sample |
| --- | --- | --- |
| Plant geometry and motion LOD | [Procedural branch meshes](../../src/engine/eztree.cpp), projected movement limits and a [bone merge schedule](../../src/engine/branch_shadow.h) from [OMMLOD](../../third_party/ommlod/ommlod_skeleton.cpp) | A two-level crown rig follows the card attachments. The progressive cuts operate on branch tubes inside the game's existing placement and thinning system. |
| Opacity and geometry reuse | [Shared hardware masks](../../src/engine/vk_engine/nature/leaf_micromaps.h), precomputed sample locations, [crown clusters](../../src/engine/vk_engine/nature/crown_clusters.h) and merged branch ranges | The moving ranges use conventional bottom-level structures. Each final crown uses one cluster when supported. |
| Distant groups and ground cover | [Spatial groups](../../src/engine/forest_groves.h) of six-triangle crowns, a [plant height and colour grid](../../shaders/tree_shadow.comp) and the existing [overhead canopy](../../src/engine/forest_canopy.h) | Groups require complete, unchanged sets of placements. The grid rebuilds on cache refresh and the terrain ray marcher applies its relief. |
| Adaptive ground | [Error-based patch refinement](../../src/engine/terrain_patch_nodes.h) on the terrain depth mesh | No [runtime instantiation of displaced terrain clusters](https://github.com/nvpro-samples/vk_forest_ray_tracing/blob/2c1831f8f028f0319bb611658e59bcf6bd31ee90/IMPLEMENTATION_NOTES.md#c-terrain-runtime-tessellation-clas-driven) or memory controller driven by last frame's tessellation vertex count. |
| Selective ray-scene rebuilds | [Persistent GPU poses](../../shaders/forest_poses.glsl), [hierarchical GPU culling](../../shaders/veg_groups.comp), [density-based partitions](../../src/engine/scene_partitions.h) and an [indirect build](../../src/engine/vk_engine/render/partitioned_scene.h) | The CPU still measures partition occupancy and prepares the edit stream. The game uses projected size and visibility for pose allocation. The sample also feeds back ray hits. |
| Animation and shadows | A local [3D wind field](../../shaders/wind_fluid.comp), [vertex motion](../../shaders/veg_wind.glsl) and [moving crown groups](../../src/engine/branch_shadow.h) on up to 24 nearby trees | The sample [evaluates parent bones and rigidity](https://github.com/nvpro-samples/vk_forest_ray_tracing/blob/2c1831f8f028f0319bb611658e59bcf6bd31ee90/shaders/forest/forest_6_write_instances.comp.glsl#L149-L195). Our ray geometry keeps the trunk fixed. |
| Ray-hit material data | [Source UVs, material, visibility, colour and normal](../../src/engine/forest_surface.h) plus [mesh materials and branch coordinates](../../shaders/forest_hit.glsl) | The CPU estimates occlusion from projected depth at three scales. The proxy combines the original atlas colours and the source textures. |
| Material textures | The [leaf sheet](../../src/engine/vk_engine/places/world_textures.cpp) extends neighbouring colour up to 24 pixels into transparent gaps before the ordinary colour mip chain. The distant surface filter separately weights depth, normals and leaf fraction. | The sample [loads plant textures with coverage-weighted colour mipmaps](https://github.com/nvpro-samples/vk_forest_ray_tracing/blob/2c1831f8f028f0319bb611658e59bcf6bd31ee90/src/forest/forest_vk_init.cpp#L409-L419). Our edge padding and surface filter address different artifacts. |

### Trunks, branches and leaves

The sample [classifies wood, leaves and needles](https://github.com/nvpro-samples/vk_forest_ray_tracing/blob/2c1831f8f028f0319bb611658e59bcf6bd31ee90/src/forest/forest_vk_init.cpp#L125-L143) and [constructs a UV tangent frame](https://github.com/nvpro-samples/vk_forest_ray_tracing/blob/2c1831f8f028f0319bb611658e59bcf6bd31ee90/shaders/forest/raytrace_forest_utils.h#L562-L588). The tree surface uses shared material functions. Its [leaf finish](https://github.com/nvpro-samples/vk_forest_ray_tracing/blob/2c1831f8f028f0319bb611658e59bcf6bd31ee90/shaders/forest/raytrace_forest_utils.h#L2016-L2024) uses an adjustable roughness and a metallic approximation. The primary hit adds fine normal variation. Bark [blends into the terrain](https://github.com/nvpro-samples/vk_forest_ray_tracing/blob/2c1831f8f028f0319bb611658e59bcf6bd31ee90/shaders/forest/raytrace_forest_utils.h#L2697-L2725) near its base.

- In modes 1 and 2, [forest_bark.h](../../src/engine/forest_bark.h) reads the original tapered tubes and writes their coordinates to the remapped GPU vertices. Azimuth and centreline distance occupy the previously unused lower half of material 8. The upper half remains reserved for the roots. [veg.vert](../../shaders/veg.vert) transports the angle as a circle so the shared seam needs no additional geometry. [cube.frag](../../shaders/cube.frag) differentiates that circle, then transforms the bark normal using the deformed tangent. Untagged wood and roots retain their projected texture, terrain contact and moss.
- Leaf cards and needles use different coverage-dependent roughness in the existing dielectric lighting model. The finish broadens as fewer pixels cover the spray. The two G-buffer paths share the calculation. The game retains photo-derived vein relief, [light transmission](../../shaders/deferred_lighting.frag) and stable filtered shading in place of the sample's animated coarse normal noise. No extra cuticle slider or metallic response is implied.
- The [vegetation tests](../../tests/test_veg_lod.cpp) cover a bend, taper, an independent limb, the angular wrap, the root and card boundaries, an unrelated triangle layout and the original stem priorities.

### Shader checks on 21 December 2026

Use the paired-run settings above with 535 frames and advanced mask 15. For the branch view, the engine reported 261,371 wood vertices mapped across the uploaded trees and detail levels, 16 shared leaf masks, 31 clustered crowns, 24 moving trees with 188 crown groups and 406 partition writes for 14,024 slots after the initial build. Adaptive terrain reported 101 patches. Those counts describe this scene and hardware.

| Camera and time | Vegetation before / after (ms) | GPU pass sum before / after (ms) |
| --- | ---: | ---: |
| Branch fork at (139.4, 39.7, −3.2), yaw 0, pitch 0.62, 14:00 | 1.320 / 1.310 | 7.580 / 7.615 |
| Needles at (−120, 39.7, −95), yaw 0, pitch 0.39, 15:15 | 1.380 / 1.375 | 9.860 / 9.745 |
| Leaves at (139.4, 38.287, −3.2), yaw 0, pitch −0.05, 14:00 | 1.280 / 1.280 | 9.260 / 9.260 |

Times are medians of the last six reported samples in each run. These small differences do not establish a performance gain.

The winter check enabled synchronization validation and all four advanced bits. It finished without a synchronization failure or device loss. A separate mode 2 run mapped the same 261,371 wood vertices with shader cutouts. The classic control skipped the mapping. In the matched classic control, the mean absolute pixel difference was 0.027 on a 0–255 scale. All three modes were exercised on one device.

## Secondary rays through trees

On 21 December 2026 the alternate renderer gained surface data for reflection and diffuse bounce hits. Enable textures and **True colour at bounce hits**. The lighting pass reads these data only for a committed surface. Sun blockers and shadow visibility still use the existing coverage tests. All modes also clear a mistaken self-illumination flag on vegetation and rocks so their reflections respond to scene lighting.

For the mesh levels, [the scene binding](../../src/engine/vk_engine/render/partitioned_scene.h) exposes the existing vegetation vertex and index buffers. The material record identifies the first vertex and the first traced solid triangle after omitted roots. [The shader](../../shaders/forest_hit.glsl) reads the material ID to separate solid leaf blades from bark. Traced branch tubes use the [same ring coordinates](../../shaders/forest_material.glsl) as the raster vertex shader. Unmapped wood keeps a projected texture. The tag also identifies mixed shapes and leaf-only wind groups, so each uses its own geometry index for the atlas. Leaf cards use the original triangle parity, photo, species tint and season. The texture sample stays inside the tile at coarser mip levels. This works in both modes 1 and 2.

For the last hardware level the three projections share the exact coverage decisions in [the opacity bake](../../src/engine/forest_proxy.h). Each covered microtriangle stores two words per side. One carries 15 bits of sRGB, a leaf bit and two 8-bit components of an octahedral normal. The other carries source texture coordinates, material and visibility. Each group of 32 adds a mask and the offset of its first sample. The [shared CPU and shader index](../../shaders/forest_surface_index.glsl) turns hit barycentrics into a row and triangle. Counting earlier set bits in its mask finds the sample. The shader transforms the normal with the inverse transpose and faces it towards the ray. Only leaf samples take on autumn colours. Missing samples and allocation failures keep the per-instance colour.

The [tests](../../tests/test_veg_lod.cpp) visit every microtriangle centre at four subdivision levels up to level 9 and check edge coordinates. They also compare opacity, sparse offsets, colour, material and packed normal bytes across all six triangles of a synthetic tree. Use `VIBE_LOG_TLAS=1` to see the mesh and proxy instance counts. These counters measure scene entries.

### Secondary ray checks

The 31 procedural tree models shared 454,500 covered samples over 3,047,424 microtriangles. The packed buffer used 2,579,872 bytes (2.46 MiB), including the header and masks. A dense buffer with the same four-byte samples would use 11.63 MiB. This comparison concerns the new surface data alone. The traversal masks and acceleration structures have their own storage.

The same branch and needle views as above ran at 1280 × 720 with the four advanced bits active on the same device. The medians below use the last six reports with the landscape pipeline ready. Each pair kept the camera, season, time of day and wind clock fixed.

| View | Mesh and proxy counts | Deferred lighting before / after (ms) | GPU pass sum before / after (ms) |
| --- | ---: | ---: | ---: |
| Branch fork | 5,432 / 865 | 1.135 / 1.145 | 7.615 / 7.610 |
| Pine needles | 5,572 / 606 | 1.600 / 1.625 | 9.745 / 9.860 |

The change is subtle under direct daylight. The mean absolute pixel differences were 0.323 and 0.128 levels on a 0–255 scale. These paired samples do not establish a general performance change.

A separate autumn run used `VIBE_VEG_FORCE_LOD=3`, `VIBE_CHECK_TLAS=1` and synchronization validation. It submitted 2,236 clustered proxy instances and finished without synchronization errors or device loss. Mode 2 at the branch fork reported 6,297 mesh instances and zero proxies. These are local runs on one GPU.

## Procedural forest pipeline

The following changes supersede the measurements and implementation details above where they differ. Use `VIBE_FOREST_OMM=1 VIBE_FOREST_ADVANCED=15 VIBE_LOG_TLAS=1` for the whole path. `VIBE_CHECK_TLAS=1` and `VIBE_VK_VALIDATION=sync` are useful for correctness checks. Keep validation off for profiling.

### Baking, motion and grouping

1. [Leaf coverage](../../src/engine/leaf_coverage.h) computes the microtriangle footprints once for the sheet. [Crown coverage](../../src/engine/forest_proxy.h) caches the traversal-to-raster lookup and the two sample locations for each tile size and subdivision. Rejected views roll back their geometry and masks together.
2. The [tree atlas worker](../../src/engine/vk_engine/nature/veg_impostor.cpp) records the frontmost and backmost covered subpixels for the three ray views. It interpolates leaf UVs and unwraps branch angles at the seam. Eight directions at three radii in the depth buffer estimate local visibility. The hardware path stores this in `trees-v5`, separate from the original atlas. Each occupied sample adds two 10-bit UVs, a 4-bit material code and 8 bits of visibility. The lighting pass uses the same lookup for individual and grouped rays.
3. [The scheduler](../../third_party/ommlod/ommlod_skeleton.cpp) works on a trunk with up to eight crown bones per model. The projected displacement error selects a reduced rig of at most three moving groups. The shader blends the signals over four metres. The ray shapes combine whole cards in the same order, with the original atlas and winding. A tree keeps its original shape if the moving set cannot fit.
4. [Group construction](../../src/engine/vk_engine/nature/forest_groups.h) recursively splits placed trees along the widest axis. Each bottom-level structure contains two to eight crowns across at most 36 metres on each horizontal axis. A single storage buffer backs these structures. An instance tag and geometry index recover the individual material, normal transform and seasonal seed. Only complete groups at the last ray detail level with matching visibility masks are eligible. Changed, removed, bare, scaled-down and newly streamed trees keep individual selection. If allocation fails the scene keeps its single-tree shapes.

### Ground and visibility

5. A 2048 × 2048 grid with 3.5 m cells uses 16 MiB. A 512 KiB occupancy mask skips empty filter footprints. [The compute pass](../../shaders/tree_shadow.comp) selects the tallest crown at each texel, retaining ground elevation, coverage and plant class. The existing tree cache tracks placement revisions and moves with the camera. [Sampling](../../shaders/tree_shadow.glsl) interpolates contributions and fades broadleaves in winter. The [terrain hit](../../shaders/terrain_rm_main_hit.glsl) takes a second sample and limits relief on grazing rays. [Ground colour](../../shaders/terrain_rm_main_light.glsl) accounts for roads and slope. This affects the rendered terrain only. The grid updates after sunset and with ray shadows disabled.
6. The [GPU culler](../../shaders/veg_groups.comp) can split 128 placements into four 32-plant tests. Dirty placement runs update their child bounds. With moving shadows enabled, [the pose pool](../../shaders/forest_poses.glsl) retains up to 4,096 owners and stores both animation clocks. The GPU scans a bitmap of all free slots before falling back to vertex wind. The CPU [partitions the ray scene](../../src/engine/scene_partitions.h) by testing the same density threshold at three successively smaller cell sizes. A hash collision can cause extra refinement. It cannot discard a plant.

### Local checks on 21 December 2026

At 1280 × 720 on one RTX 4080 the game built 31 merge schedules and 2,303 spatial groups for 12,346 candidates. The group buffers and transforms used 15.16 MiB. The sparse material table stored 454,500 of 3,047,424 microtriangles in 4,397,872 bytes. Use `VIBE_TEST_ANIM_TIME=10` to hold wind steady. The view and draw range affect the number of complete groups.

| View | Active groups | Ray-scene slots saved | Trees with moving shadows |
| --- | ---: | ---: | ---: |
| Summer, (134.77, 38.35, −12.24), yaw −0.56, pitch −0.52 | 7 | 26 | 24 |
| Winter, same location, pitch 0.05 | 3 | 12 | 13 |
| Autumn, (124.6, 380, −260), yaw −0.51, pitch −0.55, tree range 620 m | 237 | 1,136 | 0 |

The elevated test also ran with a conventional ray scene and sunlight shadows disabled. The forced portable path reported zero proxy instances. The validation runs reported no synchronization errors or device loss. The system loader reported a missing overlay manifest.

### Elevated view timings

In two separate runs of `eeb3e11f` with validation disabled, the same saved profile, wind clock and autumn camera were used. Both terrain pipelines finished compiling before the first timed sample. The table shows medians of the last five GPU reports (frames 243, 304, 365, 426 and 487). The early classic run used a different terrain pass while the hit shader compiled and was excluded.

| Mode | Ray-scene entries | Cull plants | Terrain hit | Ground shading | Whole GPU frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| Classic | 14,148 | 0.47 ms | 1.37 ms | 5.05 ms | 9.36 ms |
| All forest features | 13,012 | 0.41 ms | 1.58 ms | 5.24 ms | 9.76 ms |

Grouping removed 8.0% of the scene entries. The extra terrain work outweighed the culling saving in this view. The window was hidden and there were long fence waits between frames, so these numbers describe GPU work only. The comparison covers one camera and one GPU.

### Distant forest shading

Enhanced mode packs one bit per bilinear origin into [8 × 4 tiles](../../shaders/plant_coverage.glsl). Each plant marks the rectangle of origins that could touch its bounding box, including one texel to the left and below. A tile takes one atomic OR even across multiple rows. Overlapping crowns can only add coverage. The mask grew from 32 to 512 KiB. Classic allocates neither the grid nor the mask.

The reader checks the bit before loading four adjacent crown records. Explicit class weights let the terrain hit shader keep only height. Beyond both fade distances, all plant classes have full distance weight. Elevation rejection, winter attenuation, edge blending and the second height sample still apply. The ground pass skips crown tint where road or slope already reduces its influence to zero. Both modes use the existing forest elevation and slope band before the more expensive procedural terrain query outside the home texture.

On 21 December 2026 a temporary Vulkan compute harness compared the writer and sampler against `35eaaef7` on a 4080. It placed randomised crowns on a 1024 × 1024 lattice with occupancy probabilities of 1.5%, 18% and 80%. Each read dispatch sampled 1,048,576 positions. The table gives median microseconds over 31 alternating paired samples with 6.99 m between positions, 620 m tree range and winter weight 0.65. The height probe includes a second offset sample for nonzero relief.

| Synthetic cover | Origins passing the mask, before → after | Height, µs | Colour, µs |
| --- | ---: | ---: | ---: |
| Sparse | 588,629 → 165,335 | 34.18 → 22.02 | 32.90 → 19.97 |
| Mixed | 3,888,429 → 1,704,393 | 51.07 → 41.89 | 46.94 → 42.62 |
| Dense | 4,190,209 → 4,005,987 | 51.81 → 45.57 | 47.68 → 47.71 |

All valid origins were checked against the four underlying texels. No occupied footprint was rejected. The packed crown grids and sampled values matched, including a separate summer and winter check with the terrain relief formula and samples crossing the grid boundary. These timings isolate the sampler. Other GPU work was active, and the measurements exclude the rest of the terrain passes and frame.

## Progressive branches and two-sided crowns

### Geometry

[The intermediate tree meshes](../../src/engine/forest_lod.h) use the [OMMLOD simplifier](../../third_party/ommlod/ommlod_simplifier.cpp) and its collapse-recording meshoptimizer fork. The build gives the fork private symbols and uses the existing meshoptimizer for the rest of the game. Both alternate forest modes simplify healthy outdoor trees. A worker handles each model after the original index ranges and bark mapping are ready.

Each of the three base meshes in buckets 2, 4 and 6 shares one collapse history with its filtered descendants. The error limit follows the projected size at the bucket boundary, with a 7.5 cm cap. The bake halves the limit if the schedule would remove more than 60% of the branch triangles. Each cut carries the source triangle offset so the existing twig thinning still applies. An invalid cut or a mismatch with the filtered list leaves that draw unchanged. The packer visits the original storage order because the mixed root draw follows bucket 2 in memory.

The close mesh, mixed root draw, non-tube triangles and leaf pairs stay intact. The ray shapes reuse the compacted ranges, including the updated position of the first leaf triangle. On the local island, 93 schedules changed 213 ranges. Those ranges contain 224,843 branch triangles compared with 250,276 before. The counts cover a reusable bank of models. Individual frame savings depend on which trees and detail levels are visible.

### GPU work distribution

[Block culling](../../shaders/veg_groups.comp) reserves a dense run of 32-plant jobs per visible parent. A GPU counter stores the exact number of jobs. The indirect dispatch count rounds up to four jobs per workgroup. [The culler](../../shaders/veg_cull.comp) skips tail lanes and uses the original placement IDs for draw data, wind and motion. The same layout works on the graphics queue with depth tests and on the asynchronous compute queue with frustum tests.

[Pose retirement](../../shaders/forest_poses.glsl) rebuilds a 512-byte free bitmap each frame. A placement first reclaims its last active slot by checking the owner. It then searches for a free bit starting in a hashed word. Only a full pool needs the analytic wind fallback. Replanting clears stale references. The [GPU update path](#gpu-forest-scene-updates) now assigns partitions and prepares edits on supported hardware.

### Materials

The three crown views now resolve both the closest and farthest accepted source surfaces during the CPU bake. The second depth buffer measures depth towards the opposite side, so its local occlusion estimate samples the correct side. Both records share a coverage bit. [The lighting shader](../../shaders/forest_hit.glsl) transforms the ray direction into tree space before choosing the record using the stored projection axis. This also applies inside a grouped ray shape, including rotated and vertically stretched trees. The atlas cache key changes only for the hardware path.

On the test island, 454,427 of 454,500 samples have different UV, material or visibility data on the reverse side. The two-sided GPU table uses 8,033,920 bytes, up from 4,397,872 bytes. Shadow rays still use the same opacity masks.

### Follow-up checks

The updated branch passed 69 foliage tests and validation of 55 shader modules. The winter view ran with asynchronous culling. Its 13 moving trees produced 64 crown groups. Both the winter run and a woodland check on the graphics queue completed without synchronization errors or device loss.

The autumn camera used the same saved profile and wind clock as the earlier timing run. The updated median GPU frame took 9.87 ms, compared with 9.76 ms before this round. Plant culling took 0.42 ms, up from 0.41 ms. The five timed reports used the compiled terrain hit and shading passes. Both runs had 13,012 ray-scene entries after grouping. This view showed no frame-time gain from the branch reductions.

### GPU forest scene updates

With Enhanced forests and partitioned acceleration structures active, [the compute pipeline](../../src/engine/vk_engine/render/partition_compute.h) takes over the density histogram, spatial assignment and incremental writes. The CPU still selects resident models, assembles their transforms and materials, groups distant crowns and supplies world cells for mesh parts. The conventional ray scene is unchanged. Set `VIBE_FOREST_CPU_EDITS=1` before launch to compare with the previous partitioned implementation. Missing shader support or allocation failure during compute setup also keeps CPU edits.

The [upload](../../src/engine/partition_dispatch.h) contains a 64-byte instance per live slot and an extra eight bytes per mesh part. The shared GPU history advances at publication. A queued frame that never reaches publication does not become the reference for the next update. [Three dispatches](../../shaders/forest_partitions.comp) run before the in-place build on the graphics queue.

1. Clear the histogram, reclaim unused bins, initialise the indirect command and count visible vegetation at 96, 48 and 24 metres.
2. Choose the first level containing at most 96 plants, down to a final 12 m cell. Retain occupied bin fingerprints between builds and probe up to twelve bins. A hash collision can group unrelated cells. Every slot contributes to the capacity check.
3. Put exhausted probes and entire overfull bins into reserved pages of at most 512 slots. Compare the previous bytes and final partition, always rewrite moving and refitted geometry, and explicitly retire truncated slots. The GPU packs the edits and publishes their indirect count to the acceleration structure build. No count is read back during play.

At 32,768 slots and 3,072 spatial bins the GPU work buffer takes about 5.79 MiB. Each frame in flight now reserves 72 bytes per slot for inputs instead of 104 bytes plus a header for edits. Upload volume on a stationary scene can grow because all live records are sent.

A local Vulkan test on 21 December 2026 submitted 43 real partitioned builds with synthetic instances and synchronization validation enabled. It checked the output records, live IDs, masks, transforms, occupancy limits and retired slots through growth to 32,768, shrinkage to zero and repopulation. An unchanged 8,173-slot forest wrote zero edits. Moving one tree wrote one. No validation errors occurred in the final run.

For 31 paired updates of 13,012 slots, the median CPU edit collection took 407 µs. Packing the mapped input took 77 µs and the three GPU passes took 14 µs. Both methods emitted 313 edits. This test used a single shared box shape, other GPU work was active, and the timings exclude the acceleration structure build, tracing and frame presentation.

### Tree geometry transitions

Enhanced outdoor trees now blend between the four built meshes. [The culler](../../shaders/veg_cull.comp) keeps the existing main mesh, leaf detail, billboard threshold and wind identity. When the main mesh gets coarser at 50%, 22% or 9% detail, [a smooth curve](../../shaders/forest_transition.glsl) fades the previous wood over the next 12% of that threshold. The root change has its own transition over 16 to 13 projected pixels per metre or 70% to 61% detail, whichever reduces the root mesh first.

[Supplemental draws](../../src/engine/forest_lod.h) reuse the finer trunk and branch indices ahead of the leaf cards. For the near transition a separate index list contains only roots. Each affected instance adds one wood draw entry, with up to three paired visible and fade slots per outdoor tree placement including streaming capacity. The scene keeps its original ray shapes. Classic, forced levels, legacy bucket layouts and scenes above 2,097,152 placements keep their original selection.

The culler puts the outgoing wood share in bits 21 to 27 of the incoming draw's instance word. [The vertex shader](../../shaders/veg.vert) removes those bits before instance or pose lookup. During a billboard fade, the finer wood takes the first part of the existing mesh coverage and the coarser wood takes the rest. [The depth and colour passes](../../shaders/veg_leaf.glsl) apply the same pixel test. The original billboard overlap and whole-tree visibility still apply.

On 21 December 2026 a temporary Vulkan test ran both compiled culling variants over 4,096 synthetic tree positions with the split card list on and off and billboard thresholds of 7, 12, 24 and 64 pixels. Enabling transitions kept all primary mesh and billboard selections and their packed fade words unchanged. At 24 pixels, 276 trees needed an extra wood entry including 100 that also drew a billboard. The 7-pixel run exercised every mesh boundary. The vegetation tests cover both sides of each pixel cutoff, root extraction and draw offsets after changing populations. These checks cover draw selection and allocation. Actual frame cost and appearance in motion still need a game run.

### Forest memory use

[Draw layout](../../src/engine/veg_lod.h) gives two mutually exclusive draws one slot per placement between them. The lists grow from opposite ends using their existing counters. Mesh pairs are 0 and 1, 2 and 3, 4 and 5, 6 and 7, and 8 with the lower trunk. Rocks can blend two even levels, which always have separate storage. Flat and relief billboards share a range. Supplemental wood levels share three more ranges. Streaming quotas count towards each range. Clustered rocks only need their dedicated slot.

[The slot helper](../../shaders/veg_slots.glsl) converts logical instance indices to physical offsets for the culler and vertex shader. Reverse draws count up towards the largest signed instance index while their physical offsets count down. Keep the vertex inputs per vertex and recheck the pairs if a culler changes which commands can fire together. Startup logs the actual allocation for visible IDs and fades and the saving against separate lists. Wind and pose storage follows the new visible range.

After mesh upload and completion of the impostor worker, [plant storage](../../src/engine/veg_storage.h) releases the CPU vertex and index arrays. Replanting needs the metadata. Rock footprints still need their geometry. A standalone run of the procedural generator with seed 0xF0E57 released 70.33 MiB of vector capacity across 62 plant models and kept all eight rock models.

On 21 December 2026 a temporary Vulkan test compared both culling variants and indirect vertex reads across 128 cases. All 619,088 IDs and fade words matched the separate lists. For 4,096 Enhanced trees with both billboard types and all wood levels, visible IDs and fades occupied 288 KiB, down from 576 KiB. These measurements cover the individual allocations only.

## Reference and scope

This implements a subset of the [forest demo](https://github.com/NVIDIA-RTX/Whitepapers/tree/main/blogs_demos/forest_blog) in the existing hybrid renderer. The reference [Vulkan implementation](https://github.com/nvpro-samples/vk_forest_ray_tracing/blob/main/IMPLEMENTATION_NOTES.md) and [OMMLOD notes](https://github.com/nvpro-samples/vk_forest_ray_tracing/blob/main/libs/ommlod/INTEGRATION_NOTES.md) informed the build. The [HPG presentation](https://highperformancegraphics.org/2026/_assets/slides/Dietger_slides.pdf) describes the error-based motion model. The [paper](https://dl.acm.org/doi/10.1145/3820021) required access unavailable here. The authors' slides and sample source were used for the technical details.

Outside the nearby crown groups, rays use the baked poses. The existing distant canopy atlas stamps local species from above. Separate ground-cover stamps and a full path tracer remain outside this renderer. See also the [DirectX implementation](https://github.com/nvpro-samples/dx12_forest_ray_tracing) and [API overview](https://devblogs.microsoft.com/directx/clas-ptlas-preview/).

See [ray traversal](https://docs.vulkan.org/spec/latest/chapters/raytraversal.html) for the four-state and binary rules and [micromap build sizes](https://docs.vulkan.org/refpages/latest/refpages/source/VkMicromapBuildSizesInfoEXT.html) for storage lifetime.
