# Shader builds and comparisons

The game and the standalone build use the same source list, variant flags, dependency tracking and hot-reload commands in `tools/cmake/shaders.cmake`. With CMake 3.24+, glslc, spirv-opt and spirv-val on PATH, run from the project root.

```sh
cmake -S . -B build/shader-check -DVIBE_SHADERS_ONLY=ON
cmake --build build/shader-check --parallel 3
python3 tools/perf/shader_report.py build/shader-check/shaders
```

For the other depth convention, add `-DVIBE_STANDARD_DEPTH=ON` at configure time in a separate build directory. Use `-DVIBE_SHADER_CACHE=OFF` for a cold build. To compare sizes and binding slots, save the previous shaders directory including `hot_manifest.txt` before rebuilding, then run

```sh
python3 tools/perf/shader_report.py build/shader-check/shaders --baseline build/shader-baseline
```

The report runs Vulkan 1.3 validation on each listed module. It flags changes in variant names and numeric binding, location and specialization slots. Check buffer layouts and rendered frames separately. Compiled file sizes describe the SPIR-V sent to the driver. Measure frame times on the target GPU.

## First launch on the target GPU

From a Windows game directory run `python tools/perf/boot.py --exe build/vibe.exe --compare-shaders`.
The first two runs measure empty and warm game caches. Two more runs reuse the same
assets, disable the game pipeline cache, clear the temporary timing history and
change the SPIR-V generator word to encourage a driver rebuild. The first requests
all startup variants with `VIBE_STARTUP_ALL_PIPELINES=1`. The second requests only
the selected lighting and terrain variants. Both use the same scheduler. Some
drivers can still reuse internal data. Compare repeated runs on the same GPU.

The report shows time to first play, queued pipeline count, jobs still pending
when asset loading finished, the final shader wait, and early frame intervals.
Synchronous work and optional background jobs are outside the queue count.
Compare the same settings, including `--deferred 0` for a manual forward test.
Check HDR and SDR, terrain patches at half scale, switching to reduced terrain
without patches, and wireframe on mesh terrain. The first switch to an unused
variant can keep the full-size or solid pass visible until its pipeline is ready.

## What to preserve

- Terrain and water evaluate the same height taps in the same order. Keep the centre-only path for deep water and disabled surf. The loops avoid repeated inlining of the whole height function. Check sculpted slopes, snow, shallow coastlines and the transition to deep water.
- The two local tone-mapping passes share an 8 × 40 strip across each 8 × 8 workgroup. The original luma still controls the bilateral weights in both passes. Every lane must reach the barrier, even on partial tiles. Test both passes at dimensions smaller than eight and odd dimensions.
- The first depth reduction rounds dimensions up. Subsequent mip levels round down. Odd dimensions need overlapping samples on the correct side of each footprint. An axis of length one needs only one tap.
- Planet shading and spatial upscaling live in `compose_planet.glsl` and `compose_upscale.glsl`. G-buffer readers and writers share `octa_normal.glsl`.

## Checking depth reduction on macOS

With Metal, Swift and MoltenVKShaderConverter installed, run the compiled shader against an independent CPU calculation. The check covers all four input modes, single-pixel axes, odd dimensions and partial workgroups. It expects the converter to assign the destination to texture 0 and the sources to textures 1 and 2.

```sh
swiftc -O tools/perf/check_hiz.swift -o build/check_hiz
MoltenVKShaderConverter -si build/shader-check/shaders/hiz_build.comp.spv -mo build/hiz.metal
build/check_hiz build/hiz.metal reversed
```

For a standard-depth build, convert its SPIR-V and pass `standard` as the last argument.

## Checking motion and focus on macOS

Use the reversed-depth build at `8c8018af` as `build/shader-baseline` and the revised shaders in `build/shader-check/shaders`. Both tests use the converted entry point `main0` and the converter's texture order. Motion compares the original 8 × 8 tile dispatch to the new 4 × 2 tile dispatch. Both use 64 threads per group. Focus checks the near layer, sky coverage and auxiliary depth with flat depth inputs. See the [renderer review](RENDER_REVIEW.md) for measurements and target GPU checks.

```sh
swiftc -O tools/perf/check_post_fx.swift -o build/check_post_fx
for pass in mblur_tile dof_gather
do
  MoltenVKShaderConverter -si "build/shader-baseline/$pass.comp.spv" -mo "build/$pass-old.metal"
  MoltenVKShaderConverter -si "build/shader-check/shaders/$pass.comp.spv" -mo "build/$pass-new.metal"
done
build/check_post_fx motion build/mblur_tile-old.metal build/mblur_tile-new.metal
build/check_post_fx focus build/dof_gather-old.metal build/dof_gather-new.metal
```

## Measurement snapshot

With shaderc 2026.2 in reversed depth, the 163 modules went from 52,235,212 to 47,665,876 bytes compared with commit 9320b652. The local tone-mapping module grew by 752 bytes to share samples. In isolated Metal runs on an M3 Pro using MoltenVKShaderConverter and synthetic 1280 × 720 RGBA32F textures, the median time per tone-mapping pass dropped by roughly 60–70%. Both tone-mapping passes matched the earlier output bit for bit at six test sizes. The corrected depth reduction matched 3,009,920 CPU reference values per depth configuration within a relative tolerance of 0.000001. These comparisons do not cover the whole game or its production texture formats.

The small-plant cull finds the last species whose starting offset is at or below the instance index. Keep the table in ascending order, including empty species. In a synthetic M3 Pro test with occlusion disabled, 255,000 inputs produced the same 96,700 visible instances and detail levels before and after the change. Median GPU time over 41 measured runs fell from 0.160 ms to 0.095 ms. On Vulkan, use `VIBE_LOG_GRASS=1` to capture placement timings and sample the draw counts every 60 frames.

## Display sampling

After building the shader target above, compare the ordinary post copy with its spatial resolve variant on Metal.

```sh
for pass in post_copy post_copy_resolve; do
  MoltenVKShaderConverter -si "build/shader-check/shaders/$pass.comp.spv" -mo "build/$pass.metal"
done
swiftc -O tools/perf/check_display_sample.swift -o build/check_display_sample
build/check_display_sample build/post_copy.metal build/post_copy_resolve.metal
```

The check uses RGBA16F inputs with linear filtering. It compares native pixels and sky transmission against the original bilinear path, checks upsampled colours against local bounds and compares supersampled checkerboards to an independent CPU coverage integral. On an M3 Pro the 120 × 70 to 96 × 56 case reduced the mean absolute error from 0.045 to 0.00090 on the normalized red channel. This synthetic measurement covers the filter only. Use the [resolution review](RENDER_REVIEW.md#resolution-and-pass-order) for in-game checks.
