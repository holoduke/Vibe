# Renderer acceleration and verification

## Frame order

The single-queue graph in `src/engine/render_graph.h` orders the five recording phases, the cloud dispatches and the tiled lighting dispatches. Each graph imports resources from earlier work and permits one writer per output. Missing inputs, duplicate writers and cycles fail during recording. The passes still own Vulkan barriers and image layouts. Allocation, submission and presentation remain outside the graph.

The cloud shadow pass now precedes vegetation and terrain. Cloud lighting and the sky view run after atmosphere lookup tables are available. See [Cloud Lab](../tools/cloud_lab/README.md) for asset generation and settings.

## Controls

| Saved setting | Enabled behavior | Reference |
| --- | --- | --- |
| `cloud_temporal` | Blend reprojected sky where lighting and opacity agree. Refresh light less often during slow movement. | Full updates |
| `terrain_extended` | Use patch depth up to 6,144 m and camera altitudes up to 4,800 m. | 1,500 m reach and 260 m altitude cutoff |
| `terrain_height_cache` | Guide airborne patch refinement and open-air strides with five levels of height ranges. | Procedural checks without the hierarchy |
| `terrain_water_grid` | Skip river or stream channel searches outside expanded segment bounds during terrain intersection. | Run the original searches |
| `foliage_ray_mode` | Mode 3 selects coarser ray geometry for small, distant crowns and simplifies distant leaf tests. | Mode 0 tests individual leaves |
| `adaptive_lighting` | Limit distant ambient occlusion, sun and blocker samples. | Configured sample counts |

The patch worker samples padded height ranges over a 4,096 m square. A missing child invalidates its parent. The ranges are approximate. They can reject an unreliable patch hint or increase an open-air step by at most 50%. The shader checks the procedural surface and falls back to marching for missing or unreliable depth. Check grazing angles and narrow ridges during flight. The water grid uses 64 m cells and falls back to the full search outside its domain. Ground material shading retains its original water searches.

The optional `VIBE_GROUND_SUN_CACHE=1` stores shadows from stationary objects, including trees, on distant ground. Changing canopy mode or entering or leaving winter invalidates it. It costs about 24 MiB and stays opt-in because the earlier measurements found no gain over a single hard shadow ray. Check the cost separately from the adaptive foliage mode.

## Lighting under trees

A lit pixel under a crown pays for the sun's blocker search and shadow rays, the occlusion rays and its bounce light. The ray budgets live in `shaders/lighting_budget.glsl`, which the ground's shader also includes. Rules for what a pixel may reuse instead of tracing live in `shaders/canopy_reuse.glsl`, which only the object lighting includes. Both files are compiled into `tests/test_light_vis_rule.cpp`.

The bounce-light cache stores places. A pixel whose motion vector differs from the camera's reprojection by more than 1.5 pixels is treated as an object passing through a place: it skips the cache and traces its own ray each frame. Vegetation is exempt (`cache_place`). A leaf that sways stays inside its own cell, so it reads and feeds that cell like a still leaf. Its history is still looked up where the motion vector points.

This exemption only matters for leaves that move more than 1.5 pixels a frame, which means close to the camera in strong wind or at a low frame rate. It was built and unit-tested on 19 December 2026. Its cost and picture were not measured because the test machine was unreachable that night.

Open proposals from the same review, none of them applied, each needing pictures of a moving view before it can go in:

- Make mode 3 of `foliage_ray_mode` the choice of the quality rows. The struct default is 3, `vibe_settings.cfg.default` ships 2 and the "Shadows through leaves" row writes 2, 1, 1, 1 and 0. Mode 3 tests exact leaf shapes nearer than modes 1 and 2 do and thins the ray counts with distance, so its cost against mode 1 has to be measured in a wood.
- One blocker ray instead of four near the camera on the paths without Ray Reconstruction. The sample seed is anchored to the world there, so a single ray gives each pixel a fixed, different penumbra width, which reads as grain that never averages out.
- A seed that changes every frame on those paths. The seed was frozen on purpose: at the quarter rate a pixel is traced once in four frames, and the upscaler alone did not merge the alternating samples.
- A centre-tap history blend for pixels that take a settled cache cell. The cache lookup picks its axis and its neighbour cell at random per pixel and frame, and the 13-tap gather is what smooths that.
- Nearest-depth visibility for thin foliage the quarter-rate join leaves empty. `light_vis_join.comp` already falls back to the sample nearest in depth; count the pixels that still trace in the lighting pass before adding more.

## Building and benchmarking

Use a Vulkan SDK with both `glslc` and `spirv-opt` available. The ground, summer, lite and water variants compact intermediate SPIR-V IDs between inlining and optimization. Shader cache misses and hot reload use the same recipe.

From the normal game working directory on a machine with Vulkan ray queries, warm up the game and run the following command with the actual executable path and a new output directory.

```sh
python scripts/render_benchmark.py path/to/vibe.exe render-results --pairs 2 --shots
```

The runner alternates order across pairs. Both configurations use Cumulus with 50% coverage and the same executable. The reference disables the six options above. Graph scheduling, tiled visibility compaction and shader build changes are shared. Use a separate baseline build to isolate those changes. Keep the same driver, display mode, upscaler and quality preset. A cold compiler taking more than 300 extra frames can leave a run incomplete. The runner reports this as an error.

Read `timings.csv` alongside the raw logs and per-frame traces. Wall-time percentiles discard the first quarter and final 25 frames of each view. GPU columns report the engine's moving averages at view end. Individual marks under 0.05 ms are omitted by the engine. Compare paired runs for the station, forest, river, three flight heights and dusk sky. Inspect screenshots for seams, river banks, foliage shading and sky edges. Also fly across patch boundaries, rotate quickly, change the season, pass through cloud base and resize the window with Vulkan validation enabled.

## Isolated cloud measurement

Before the full sky update change, on an M3 Pro via MoltenVK, a synthetic 640×360 static sky with a 512×512 sun shadow map gave these median GPU timestamp intervals over 16 measured frames after five warm-up frames. The intervals cover shadow, density, light, reprojection and view dispatches.

| Cumulus coverage | Full updates | Temporal updates | Mean absolute opacity difference |
| --- | ---: | ---: | ---: |
| 15% | 5.20 ms | 3.63 ms | 0.0017 |
| 50% | 7.83 ms | 5.93 ms | 0.0040 |

The final static shadow readbacks matched byte for byte. These measurements do not establish moving-scene quality, full-frame speed or terrain performance. The laptop lacks the ray queries needed for the complete renderer.
