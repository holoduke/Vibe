# Performance

[Architecture overview](../ARCHITECTURE.md)

**2026-12-23, is it slower than on 14 December?** Five held views, 3440 x 1369, DLSS at half size, the owner's settings, the same RTX 4080: GPU ms on 14 December / 22 December.
Station 11.1 / 14.9, forest 16.5 / 15.1, beach 9.5 / 12.0, airfield 9.2 / 10.9, from the air 14.1 / 13.8. In play the frame waits for the GPU (`present` in `[cpuprof]`; "record+submit" 14 - 19 ms is that wait).
- Mesh levels are not the cost: an allowed error of 4 px instead of 1 saves 0.05 ms at the station.
- The rocket's vapour kept the smoke grids stepping within 340 m of the pad: from 2026-12-23 only within 150 m, wind-driven puffs beyond. **Since 2027-01-02 it has ONE grid of 0.4 m cells of its own** (`SteadyPlume`, `engine/smoke_volume.h`; fed by `engine/rocket_vent.h` from `levels/city/code/rocket.cpp`): 59 MB instead of 176, 30 steps a second and 15 beyond 250 m, marched only in the patch of the picture the grid can be in (`picture_rect`), no step at all while it is out of the picture or behind a hill; the fluid's out to 700 m, puffs beyond and while a car's smoke has the grids (then the three are made again). GPU ms before / after: on the pad, vents out of view 0.55 / 0; looking up at them 0.75 / 0.21; beside the tower 1.66 / 1.12; from 330 m 0 (puffs) / 0.20. A burning engine likewise (`car_smoke.cpp`). Station 14.8 -> 14.15.
- In the club's cellar nothing that grows, no sea and no clouds are drawn (`party_sealed()`, state/party.h; `VIBE_NO_CELLAR_SKIP=1` to compare), its fog is marched at every second pixel: 19.9 -> 16.7. Since 2026-12-26 the ground's own depth picture is only cleared there, the plants' cull and the clouds' shadow left out too: the three stood at 1.1 ms in the list, the frame got 0.24 shorter (12.70 -> 12.46) - the card did them beside the build of the ray-tracing scene, which now shows its own time. The cellar counts as closed only when the building is all there (`package_whole`, state/package_whole.h): started inside it, its walls come some frames later, and without the ground one looked out over the land.

## Audio mixer cost

`VIBE_LOG_AUDIO_COST=1` logs mixer time and the number of blocks every
300 frames. The first interval includes loading. Compare subsequent
intervals with similar voice counts. Use the same recording settings for
both runs.

With `VIBE_AUDIO_RECORD=<file.wav>` the callback copies the limited mix
to a bounded queue. A writer drains it to a float WAV, preserving gaps
with silence if the disk falls behind. Shutdown waits for the last block
and writes the final length before fast exit. The WAV writer and F6
recorder use separate instances of `engine/audio_queue.h`. Normal play
allocates no WAV queue and starts no WAV thread.

The spatial mixer in `engine/sound_dsp.h` writes stereo samples directly
to the output while accumulating the meter. An ear can skip interpolation
when its current and requested delays are both zero. Both filters and the
delay history keep running when the sound moves across the listener.
Tracked voices that never send to the room use a single output bus.
Once the limiter gain has settled it can apply that gain to complete
frames below its threshold. During release it keeps processing every
channel of every frame.

On 22 December 2026 a single moving voice on one side with reverb took
1.82 to 1.85 microseconds per 480-frame stereo block, previously 2.36 to
2.39. These are medians of seven runs of 4,500 blocks per side at 48 kHz.
The comparison used identical input and controls. The measured samples
matched, including when both ears needed interpolation during a pan.
The `sound` tests compare stereo output with the multichannel path and
exercise the limiter across changes in block length and sample rate.

## Texture quality and streaming

On 22 December 2026 the mesh shaders began varying colour and roughness in
world space across nine material slots. Brick joints, grain and relief stay
aligned. Concrete and asphalt lose repeated broad stains at distance while
keeping fine detail until it falls below a pixel. Vertical slabs use wall
coordinates. Deferred road tops skip the ordinary material samples. Forecourt
repairs have staggered ends and seams filtered by their width on screen.

The streamer sizes demand tracking from the material count and uses the
shorter texture dimension for rectangular sheets. Mall granite, goods and
signs load finer levels on approach. If another upload arrives during a
fade, the new sampler carries forward the remaining blur. The emissive
screen atlas uses a one-pixel flat normal. When splitting normal and height
maps, keep the cutoff at slot 43 in sync with `ssdm_height.frag`.

### Measurements on 22 December 2026

One warmed run per build on an RTX 4080 at 1920 × 1080 with FSR 3 at 1.00
scale and frame generation off. Each view ran for 445 frames. Times are the
median of the last eight smoothed GPU reports per view, in milliseconds.

| View | World mesh before | World mesh after | GPU frame before | GPU frame after |
| --- | ---: | ---: | ---: | ---: |
| Under the forecourt canopy | 2.405 | 2.205 | 20.225 | 20.035 |
| Elevated forecourt | 1.810 | 1.630 | 19.650 | 19.520 |
| Asphalt and parking lines | 2.240 | 1.670 | 21.565 | 20.960 |
| Coastal highway | 1.255 | 1.205 | 18.510 | 18.740 |

With the same 1536 MiB budget, reported resident texture memory started
at 869 MiB (previously 994) and peaked at 966 MiB (previously 1103) across
these four views. Streamer reads through the highway view fell from 301 to
164 MiB. These counters cover streamed textures only. A separate mall run
after the fade adjustment confirmed that all three atlases reached mip zero.
The `texstream` and `texformat` tests cover material requests, chained uploads
and texture formats.

### Packed texture uploads

Startup and streaming use the same upload code in `engine/texture.cpp`.
A synchronous packed file or runtime cache hit goes straight into a mapped
Vulkan staging buffer. Each mip offset is computed once. The uploader flushes
the allocation before submission and retains it until its fence signals.
This keeps the existing texture formats, mip selection and sampling quality.

The CPU decoder still owns the bytes for jobs that start before the device
is ready. A cache entry being copied next to its source can also use those
bytes for both the upload and the file write. Paged release files decode
and check one page at a time in ordinary RAM before writing to staging.

With `VIBE_LOG_TEX_MEM=1`, the batch log reports how many packed files went
directly into staging, the total payload and the largest single payload.
The total measures copies avoided over the batch. Peak RAM usage also depends
on concurrent decodes and when the GPU releases staging buffers. Streamed
texture residency is reported separately by `[tex-stream]`.

In a 3440 × 1368 West Court run on 22 December 2026, 139 direct loads
avoided 947.72 MiB of intermediate copies. The largest was 128 MiB.
All 168 upload log entries up to the batch flush matched the previous
build by label, dimensions and reported format and mip count. Both runs
reported 925 MiB resident at the first view. For direct uploads the
per-texture timer now includes reading the payload from disk.

## Graphics presets and frame pacing, 20 December 2026

The **Maximum FPS** button selects DLSS Super Resolution or the available FSR
provider. It requests frame generation, quarter-resolution clouds and
motion-based terrain shading. DLSS starts at 50% per axis and FSR has a
67% floor. **Image quality** selects a fixed 75% scale, a 77% FSR floor,
half-resolution clouds, full-rate ground shading and Ray Reconstruction
where supported. Both presets keep the individual scene controls.
Frame generation may require a restart if its library was unloaded.

The performance target is 180 displayed FPS capped at the detected refresh
rate. The [controller](../../src/engine/performance_budget.h) converts measured
presents per rendered frame into the render budget. At 180 Hz, 2x gives
11.11 ms and 1x gives 5.56 ms. Old configurations keep their rendered FPS
target. The controller waits for measurements when available, pauses during
interactive focus loss and leaves time for fresh counters after returning.
It caps sun, ambient occlusion and indirect samples at 4/3/2 and then
2/2/1 under sustained pressure. Existing lower counts and disabled effects
stay intact. Resolution changes have a longer delay and a six-second cooldown.

The FSR SDK loader selects providers per context. Check the `[fsr]` lines
or the menu for versions. The swapchain provider may omit its name.
**Allow AMD driver pacing** requests immediate presentation on supported
Radeon surfaces at the next FSR swapchain creation. This can tear. FIFO is
the fallback. [AMD's pacing requirements](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/main/Kits/FidelityFX/docs/techniques/frame-interpolation-swap-chain.md)
include an RX 9000 or newer GPU, a 4.x or newer swapchain, driver 26.10.1
or later, full display coverage, VSync off and operation inside the VRR
range. The menu reports the requested presentation mode. Only the driver
knows whether assisted pacing engages. The [Vulkan Anti-Lag interface](https://docs.vulkan.org/features/latest/features/proposals/VK_AMD_anti_lag.html)
pairs input and present markers. Anti-Lag pauses on the FSR proxy because
it lacks the generated-frame labels described in [AMD's integration guide](https://gpuopen.com/learn/integrating-amd-radeon-anti-lag-2-sdk-in-your-game/).

### GPU experiments

Each experiment has a restart switch. Face animation and vegetation groups
can use a separate compute queue. The FP16 variants reduce precision for
ambient diffuse and cloud fill weights, retaining full precision for depth,
motion, ray traversal and HDR accumulation. Terrain VRS uses horizontal
speed and shading resolution so suspension movement alone cannot trigger
a rate change. The vegetation cull rejects distant instances before tree
growth or the six frustum planes when the existing fade guarantees zero
coverage. Shadow caster distance checks compare squared lengths.

The local RTX 4080 exposes invocation reordering. The renderer currently
uses inline ray queries. A future [Shader Execution Reordering experiment](https://docs.vulkan.org/samples/latest/samples/extensions/ray_tracing_invocation_reorder/README.html)
would move one divergent pass, such as glossy reflections, into a separate
ray tracing pipeline. Compare hit-object tracing and reordering against the
same shader without reordering, then against the inline path. Include
pipeline setup, memory costs and image stability before enabling it.

### Measurements on 20 December 2026

RTX 4080, driver 621.01, 3440 by 1369 at 180 Hz. The controlled foreground
run used a held view, 50% render scale, 25% cloud scale, Reflex and 2x
frame generation. With adaptation off, `VIBE_TEST_RR_SEQ=700:0,1300:1,1900:0`
switched modes twice each. The two columns of GPU times give medians
before and after the second switch. Counts exclude startup, switch
intervals and final screenshot stalls.

| Mode | First GPU time | Repeat GPU time | Displayed FPS |
| --- | ---: | ---: | ---: |
| Ray Reconstruction, model D | 11.11 ms | 11.06 ms | 147–148 |
| Super Resolution | 10.07 ms | 10.12 ms | 159–160 |

The separate Maximum FPS run measured 149–150 displayed FPS at 2x.
The 180 target was above this scene's throughput. The hidden Northbank
start reached the straight with live Apex V12 audio and the terrain rate
pass active. Background DLSS-G reported 1x, so that run cannot establish
foreground race FPS.

The same yaw pan with FSR generation off took a median 15.18 ms at
67% compared with 17.81 ms at 77% across seven reports per run.
The SDK selected 3.1.6 for upscale and frame generation on this NVIDIA
device. A separate FSR generation run reported 2x presents.

The static hidden DLSS SR baseline took 10.17 ms. FP16 took 10.14 ms
and the combined async and mesh path took 10.19 ms. These differences
were too small to justify enabling the experiments by default.
Local logs under `build/trshot` include `alGpuFrontAB`, `alGpuFront`,
`alGpuNorth`, `alGpuYaw67`, `alGpuYaw77`, `alGpuFsrAB`, `alFastBase`,
`alGpuHalfAB` and `alGpuMesh2`.

### RX 9070 XT, 20 December 2026

The remote PC ran an isolated build with its existing assets and a copy
of its settings. Driver 26.12.1 selected upscaler 4.1.2, frame generator
4.0.2 and swapchain 4.0.0. Anti-Lag 2 activated on the plain swapchain,
paused during generation and resumed after `VIBE_TEST_FG_TEARDOWN=1120`.

The two foreground runs used Maximum FPS, 2560 by 1080 borderless at
180 Hz, a held camera and a fixed time of day. The game rendered at
1715 by 724. Timings use frames 400 through 1119, excluding startup
and screenshot readback. The last column uses the SDK's present counter.

| Presentation | Mean rendered FPS | Median frame | 99th percentile | Displayed FPS |
| --- | ---: | ---: | ---: | ---: |
| Immediate | 85.81 | 11.61 ms | 15.92 ms | 170–173 |
| FIFO | 85.73 | 11.60 ms | 15.82 ms | 170–172 |

Both modes reached approximately two presentations per render. Neither
had a rendered frame over 20 ms during the sample. The timing trace
measures engine frames. It cannot establish the intervals between
interpolated images at the panel or whether the driver engaged assisted
pacing. No consistent advantage for immediate presentation appeared here.

In a separate fixed-step yaw pan through grass with generation off
and Anti-Lag enabled, the median GPU time fell from 12.12 ms at 77%
to 10.52 ms at 67% (19 reports each, 2560 by 1055). Both used the same
quarter-resolution clouds and the same camera path. Logs and frame
captures are in `build/trshot/alGpuRXYaw77.*` and `alGpuRXYaw67.*`.

Logs and timings are in `build/trshot/alGpuRXDisplay.*` and
`build/trshot/alGpuRXVSync.*`. For reproduction, use
`VIBE_TEST_BORDERLESS=1`, `VIBE_TEST_FOCUS_AT=90`,
`VIBE_TEST_REALTIME=1`, `VIBE_LOG_FRAME_MS=<path>` and 1230 frames.
Set `amd_driver_pacing` to 1 or 0 before launch.
The SDK counts update once per second. Normal play logs them every
three seconds and bounded runs log every sample.

## Terrain updates after large camera moves

The ground cache uses an 8 × 8 grid of tiles per level. Each level tracks
unfinished tiles with a 64-bit mask in `engine/bake_tiles.h`. Small edits
and exposed strips normally draw immediately. After a jump, the renderer
queues the largest changed regions first and keeps untouched tiles in place.
Wrapped rectangles use physical coordinates, so a second move during a
refill can update the same mask.

The renderer spends the remaining budget on coarse levels first. A frame
can fill up to sixteen tiles. The four finest levels and the first frame
of a large scroll allow eight tiles. In flight the limit is four.
Thin strips can exceed that budget to keep the surface under a moving
camera current. The terrain pass reads only complete levels. It evaluates
the material directly until enough levels are ready. Check
`VIBE_LOG_TERRAIN_BAKE=1` for updated texels and `VIBE_LOG_GPU_HITCH=2`
for GPU timing spikes. The unit test tag is `[bakelevels]`.

On 23 December 2026 a fixed five-view run at 3440 × 1369 with Ray
Reconstruction on an RTX 4080 moved the camera every 450 frames.
Across the four jumps the peak logged GPU frame fell from 76.3 to
49.9 ms and the peak logged ground update from 35.6 to 18.1 ms.
The finest cache level returned after 1.84 s on average, up from 1.37 s.
The four 450-frame intervals took 29.75 s in total, up from 29.15 s.
This measures stutters after large jumps. Normal driving performance
requires a separate comparison.

## DLSS startup and frame counts

The boot reader restores `upscaler_auto`, `dlss_fg`, the upscaler switch and
the saved backend before Vulkan starts. Automatic selection on NVIDIA can
request Frame Generation even if the last session used FSR. Streamline
confirms device support before the first render targets are sized. Manual
selection and a zero Frame Generation setting still take precedence.

Automatic fallback preserves the saved Ray Reconstruction choice.
The renderer uses it only when DLSS supplies the frame, the device supports
the denoiser and deferred lighting is active. Frame Generation pauses in
menus and resumes when gameplay supplies a valid frame.

Streamline uses a separate history of unjittered camera matrices. A camera
cut, skipped frame or denoiser model change resets reprojection on that
frame. Frame Generation requires valid scene inputs, a successful upscale
and a copy of the scene before the HUD is drawn, including on resume.
After a swapchain rebuild, present one real frame between turning Frame
Generation off and enabling it again. With DLSS-G loaded, Vulkan prefers
immediate presentation because Streamline treats mailbox as VSync on this
path. This can allow tearing. The swapchain log records the selected mode.

The HUD shows rendered FPS and a separate one-second measurement of
presents from Streamline. The first counter read after enabling the mode
or losing a sample is discarded. For a live check, look for `[fg] DLSS-G`
in `vibe.log` while playing with the window in front. Background windows
can report 1.00 even with 2x selected. GPU pass timings exclude the work
done by Frame Generation at present.

## Terrain and foliage culling

The terrain picker uses the nearest depth plane for either depth convention.
It bounds the skirt at the farthest corner using the same camera height as
the vertex shader. After whole-patch occlusion, the indexed path in
[`terrain_patch_cull.comp`](../../shaders/terrain_patch_cull.comp) tests nine tiles
against the current side planes. Each tile covers 22 by 22 quads, with a
base vertex into the original 67 by 67 grid. Only the outside edges have
skirts. The prefix sum preserves patch order in one indirect draw.
The mesh path keeps one record per patch with a nine-bit visibility mask.
Its 121 workgroups produce no geometry for 6 by 6 blocks that touch no
visible tile. Blocks straddling a boundary test every tile they touch.
The direct fallback still draws whole patches.
`VIBE_LOG_TERRAIN_PATCHES=1` identifies the units in its occlusion counts.

[`foliage_occlusion.glsl`](../../shaders/foliage_occlusion.glsl) projects
plant spheres for trees, shrubs, grass and ground cover. Previous depth
needs the entire motion-expanded rectangle on screen. Current terrain
depth can clip the rectangle to the screen and includes an extra half
metre of vertical movement. A sphere crossing the eye plane skips that
depth test. Nearby trees still ignore previous depth during mesh changes.

### Measurements on 19 December 2026

Medians of the last 12 profiler reports per held view at 14:00, 1920 by
1080 output, 960 by 540 internal, indexed terrain. GPU times are in
milliseconds. Vegetation counts are thousands of colour-pass triangles
for trees and shrubs (`c_veg`). Frame totals include other GPU work.

| View | Early terrain depth | Vegetation triangles (k) | GPU pass total |
| --- | ---: | ---: | ---: |
| Forest (139, 38, -3) | 0.458 → 0.316 | 3518 → 3283 | 9.735 → 9.515 |
| River (948, 40, 492) | 0.584 → 0.487 | 1238 → 1222 | 8.89 → 8.70 |
| Hills (829, 183, 1247) | 0.400 → 0.369 | 3092 → 3062 | 8.07 → 8.05 |

### Distant terrain and tree branches

The indexed terrain pass also tests each tile against the active depth
range (1,500 or 6,144 metres). It uses the closest horizontal point of
the tile, including the duplicated edge of the skirt. A metre of overlap
keeps the handover to the distant terrain pass conservative. The range
travels in the fourth component of the patch data alongside grid spacing.

[`veg_stem_lod.glsl`](../../shaders/veg_stem_lod.glsl) selects filtered
index lists for trees as well as shrubs. Tree buckets 3, 5, 7 and 8 omit
a branch triangle only if all three radii fit the list's threshold.
The cull shader checks that threshold against the actual camera distance
to the trunk base, plant scale and internal render height. It picks a
more complete list over the same vertices if a tube could still be
visible (0.12 pixels for pines, 0.45 for broadleaf trees). Leaf placement,
root geometry, continuous detail and ray tracing meshes stay unchanged.

Follow-up measurements on 19 December 2026 use the same three views and
resolution as above. Tile counts are medians of the last ten terrain
reports. Mesh times combine the vegetation depth and colour passes.

| View | Terrain tiles | Vegetation triangles (k) | Vegetation mesh (ms) | GPU pass total (ms) |
| --- | ---: | ---: | ---: | ---: |
| Forest | 702 → 688 | 3284 → 3179 | 1.124 → 1.106 | 9.60 → 9.53 |
| River | 1208 → 1190 | 1222 → 1175 | 0.417 → 0.409 | 8.77 → 8.71 |
| Hills | 935 → 904 | 3062 → 2632 | 0.934 → 0.827 | 8.07 → 7.97 |

The hilltop terrain depth pass stayed close to 0.36 ms across runs.
Frame times include unrelated GPU work and vary across runs.

## Multicore frame preparation

For frame work that borrows local data, declare `jobs::FrameJobs` from `engine/frame_jobs.h` after the borrowed variables. Submit to its `group` and wait before reading results. Leaving scope also joins any outstanding work. Traffic, hard-ground preparation, the sun visibility list and parallel loops use this pattern. Long-lived background work keeps its own `jobs::Group`.

`engine/jobs.cpp` publishes a parallel loop with one queue lock. The caller handles the first range and the remaining work is shared through a range counter. A batch has at most one queued helper per worker and up to four ranges per participant, each respecting the requested minimum grain. After a waiter finds no work from its own group, it checks the submission counter before searching the queue again. Streaming and long jobs retain their separate limits.

- `engine/npc_feet.h` collects only nearby walkers and standing people. Workers query the world between physics steps, with exclusive access to each person's position and contact history. Fewer than eight probes run inline.
- `render/mesh_part_cull.cpp` prepares sun visibility during camera culling on shadow frames with at least 1,024 parts. The worker owns the shadow slots and the second half of the mapped input. The frame thread joins before flushing either range.
- `render/rt.cpp` filters glass and unavailable structures, keeps the ordered refit hash and writes lamps on the frame thread. Workers fill disjoint instance, material and previous-transform slots in batches of at least 768. No worker grows a vector or issues Vulkan commands.

- `places/castle_mesh.cpp` `mesh_parts_now` groups the frame's parts in stretches of 512, a stretch per range: it is the frame's first look at most of them, and they lie far apart in memory. `vehicles/car_stream.cpp` looks through the 20,000 car parts in the same way.
- `render/mesh_part_cull.cpp` picks the camera's parts in three steps: workers decide what is in view and at which level, the frame thread takes the shared buffers' entries and the cross-fades' state in the list's order, workers write the records. Records are written whole: the memory is the card's.
- `vehicles/traffic_cars.cpp` decides where every car is on the frame thread and puts the parts of all of them there (`jeep_place`, a car's own parts only) on the workers afterwards.

### Who does what, and how to see it

| Threads | Work | Rule |
| --- | --- | --- |
| Frame thread | game rules, commands for the card, all Vulkan uploads | never waits for a file or for work that nobody needs this frame |
| 6 frame workers (two fewer than the cores' threads, 6 at most) | pieces of this frame: poses, culling, ray-tracing records, clothes, fluids, traffic | microseconds to a millisecond; joined before the frame ends |
| 2 long workers, low priority | the map, the ground's patches, craters, the sun behind far hills, sounds | may take many frames |
| 2 to 6 loading bodies, low priority (`jobs::Background`, three eighths of the threads) | files, roads, cliffs, solid boxes | nearest first |

`VIBE_LOG_JOBS=1` writes a line every 300 frames: what the frame thread itself ran for, what each kind of worker ran for, how long the frame stood waiting for its workers, and how many cores the whole game used.

**Work that made one frame long, and what became of it** (30 December 2026; a jump from home into Neo City and back, 1720 x 720):

| Was done by the frame thread in one go | Now |
| --- | --- |
| Paving of the roads of a chart sorted into cells, 11 ms | sorted on a loading body; the frame thread waits for it only if somebody stands on such a road |
| Cliffs and sandstone of the place that was left waited for | the job is marked stale and dropped when it ends |
| Lines of far planting read from text | read by the body that reads the file |
| The road map after a jump, 67 ms | rows shared by all workers, 20 ms (`highway::bake` `wide`: byte for byte the same) |
| Thousands of parts of the left place freed in one frame, 21 ms | 1 ms a frame |
| Shapes of the solid boxes round the feet, one after the other | side by side |

Frames of more than 25 ms in the seconds after a jump: 14 to 18 before, 2 to 4 now. After coming home: 11 before, 2 to 3 now; there it was the card (next paragraph).
Left: the ground under the player's car (10 ms once a jump, on all cores already), the exchange of the height map (11 ms, it waits for the card), and now and then a single model whose hand-over to the card takes 25 to 35 ms (`+pf-mesh`; not every time, cause not found).

**The ground's pictures are filled by the card's clock** (`bake_tiles.h` `Pace`): a tile beside a paved place costs 6 ms, in open land a tenth of that. Four tiles a frame made 24 frames of 25 to 38 ms after coming home. Now as many tiles are drawn as fit in 6 ms by the times of the last frames, one at least; until a level is whole the ground is worked out per pixel as ever, so the picture is the same.

**In busy places** (rush hour, 1280 x 536 so that the frame waits for the processor, old and new build in turn; median ms):

| View | Before | Now | Before, other programs busy | Now |
| --- | ---: | ---: | ---: | ---: |
| Shoreside | 5.71 | 5.37 | 10.68 | 9.87 |
| Hotel forecourt | 6.13 | 5.64 | 11.23 | 10.14 |
| Highway at (1302, 1534) | 5.29 | 5.15 | 9.74 | 8.87 |
| Castle area | 4.69 | 4.68 | 6.37 | 5.79 |
| Neo City at night | 6.08 | 5.84 | 5.21 | 5.70 |

One run of each, so read it as: a few per cent to a tenth less where many people and cars are, nothing certain at the castle and in Neo City (there the two pairs contradict each other).

At full resolution the card needs longer than the frame thread in all of these: there the gain is in the longest frames, not in the average.

### Shoreside measurement on 18 December 2026

Fixed view at (1903.5, 50.3, 2690.2) facing yaw -0.25, pitch -0.028 at 13:00. Eight cores, 16 logical processors and six frame workers. The 1280×720 test used 640×360 internal rendering to expose CPU work. Both runs used `VIBE_LOG_FRAME_TIMES=600 VIBE_LOG_PART_CULL=1 VIBE_LOG_TLAS=1`. Frame statistics cover frames 601–2351. Section times average the last five profiler reports and can overlap.

| Milliseconds | Before | After |
| --- | ---: | ---: |
| NPC foot placement | 0.262 | 0.084 |
| Ray-tracing instance writes | 0.460 | 0.146 |
| Mesh visibility | 0.318 | 0.296 |
| CPU build | 3.156 | 2.696 |
| GPU fence wait | 0.048 | 0.310 |
| Mean frame | 6.25 | 6.11 |
| Slowest 1% threshold | 8.05 | 7.85 |

Earlier CPU completion left more time waiting for the GPU. Whole-frame results are specific to this scene and small differences can vary between runs. A separate check with `VIBE_TLAS_MAX=11500 VIBE_CHECK_TLAS=1` exercised capacity selection. Keep the expensive reference checks out of timing runs.

On 19 December the [renderer refactor](rendering.md#ray-tracing-and-mesh-uploads) was checked with the same camera and a warm shader cache. The mean frame time was 6.19 ms compared with 6.11 ms above. The 99th percentile was 8.35 ms compared with 7.85 ms. None of the 1,750 measured frames exceeded 16.7 ms. This single comparison showed no speedup.

## Stone placement and local wind

In `tuft_place.comp`, each side plane combines with the top or bottom plane using nonnegative weights that cancel the Y component. This rejects an entire column before height, surface and stream queries. The margin covers the tilted sphere centre, its radius and the 2.2× riverbank enlargement. If the projection has no opposing plane the candidate stays. The existing per-stone frustum and occlusion tests still run.

The local wind grid starts clear. Until the first nearby mover, `wind_fluid.cpp` leaves it at rest. After the first force all simulation steps keep running, including when movers leave. In `wind_fluid.comp` the first of eight pressure steps computes velocity divergence. The other seven reuse its exact bits in three unused half-float channels of the pressure textures. The 11, 11 and 10 bit chunks are all integers small enough to store exactly. This saves 35 texture reads per cell per update with no additional buffer.

### GPU timings on 18 December 2026

Median milliseconds at 3440×1369 with a 1720×685 internal resolution on an RTX 4080. The comparison used 310 frames per view, a stopped clock, stationary clouds and the same settings. The first two samples in each view were excluded. The hotel camera faces a door frame, so it only tests a mostly occluded view. Moving traffic, vegetation and cache fills introduce variation, especially in the aerial view. Small changes in the total can be within run-to-run variation.

| View | Stone placement before | After | GPU frame before | After |
| --- | ---: | ---: | ---: | ---: |
| Quarry | 0.299 | 0.085 | 10.16 | 10.03 |
| Hotel doorway | 0.039 | 0.037 | 9.50 | 9.42 |
| Castle parking | 0.318 | 0.273 | 14.23 | 14.20 |
| Aerial | 0.182 | 0.077 | 13.80 | 13.56 |

To reproduce, use `tools/dev/run.sh` with `VIBE_PROF_ALWAYS=1`, `VIBE_PROF_DETAIL=1`, `VIBE_LOG_GRASS=1`, `VIBE_SHOT_WAIT_FULL=1` and `VIBE_TEST_VIEWS=310:-457.384,92.9,396.89,-1.96928,-0.069/1709,68,4075,1.52,0.07/113,46,335,-0.78,0.02/640,570,910,-0.62,-0.41`. Compare `c_place_stones` and `sum` in the GPU timing log after pipelines finish compiling. In a separate 630-frame test with `VIBE_TEST_WIND=4`, the combined trail and wind pass at castle parking went from 0.201 to 0.165 ms. GPU passes can overlap, so their savings do not add directly to the whole frame.

## Hotel frame measurements

The hidden 1280 by 720 forecourt run used the named Release build with three 500-frame views. Provisional budgets for the frame thread are 0.02 ms for identity preparation, 0.02 ms for hard-ground waits and 0.10 ms for traffic waits.

| Section | Observed ms per frame | Scope |
| --- | --- | --- |
| +np-cast | 0.01 | Batched identity and body type selection |
| +npc-pose | 0.25 to 0.39 | Whole NPC pose, including identity |
| +pl-hard | 0.02 to 0.04 | Hard-ground list computation |
| +pl-hard-wait | up to 0.01 | Wait before upload |
| +npc-sim | 0.11 to 0.15 | NPC simulation |
| +npc-sim-wait | 0.11 to 0.15 | Wait before beach party and replication reads |

The frame thread may help its own job group. Traffic still misses the budget. The windows are measurements of the new code only. They do not establish a speedup.

## Frame time: how to measure it, and the speed settings (state: 2026-11-21)

**Measure with `tools/perf/bench.sh`** (Git Bash, from anywhere in the repo): three fixed views (close ground on the sand road, a far view, the forest), 400 frames each at 3440x1400, on a copy of `vibe_settings.cfg` with time, weather and season pinned; it prints the main passes and the sum per view. `key=value` arguments override settings in that copy, so an A/B is two runs (`-n off terrain_rm_prepass=0`, `-n on`). It makes a throw-away run first: after a terrain shader change the driver compiles the full shader for a minute or two and the game shows the lite build meanwhile - numbers from that time are not a result. Nothing else may use the GPU (another `vibe.exe`, a session's `vibe_test.exe`, a game): the script warns, and the numbers swing by 2-4x. The second PC (garage430, Radeon) gives clean A/B numbers when this one is busy: `BenchTest.cmd` there, started with schtasks (memory note `reference_vibe_amd_test_pc`).

**Where the time goes** (RTX 4080, 3440x1400 at render scale 0.5, before this work): the frame is GPU-bound (the CPU's own work is ~2 ms). Open ground: the terrain raymarch (half the frame). Forest: the deferred lighting's rays. Wide views: vegetation. DLSS is a fixed ~2.6 ms.

**Terrain raymarch** (`terrain_raymarch.frag`, `terrain_rm_heightfield.glsl`; settings `terrain_rm_*`, Graphics > terrain > "Speed"; shaders read them from `scene.rm_perf`):
- *Low-resolution march first* (`terrain_rm_prepass`, block size `terrain_rm_prepass_div`): `terrain_march_lo.frag.spv` (the same source with `VIBE_MARCH_ONLY`) draws one ray per block of pixels into an RG32F target (`tr_march_image_`, binding 34) before the world pass (`frame.cpp` "Pass 0.6"): `.r` = the last distance at which the ray was clear of the ground by more than the block's width, `.g` = the same for a blade's height (the grass pass starts its march there). The full pass starts each pixel at the nearest of its four blocks (`raymarch(..., t_start)`); a pixel that turns out to start inside the ground marches from the eye. The block's ray stops at the farthest depth-pre-pass pixel under it (it must not march behind trees - that made the pass cost more than it saved).
- *Fast final approach* (`terrain_rm_converge`): close over the ground the step `kStep * h` shrinks with the clearance; two real-surface steps give the rate at which it is lost and the next step aims at where it runs out (capped), overshoot is caught by a three-step root find. 40-64 steps became 12-20.
- *Normal detail limit* (`terrain_rm_normal_px`) drops normal octaves finer than that many pixels; *simpler relief under dense grass* (`terrain_rm_relief_lite`).
- The sand's and the snow's own normals reuse the pixel's plain surface normal (`g_nrm_plain`, set in `calcNormal`) - they used to take four more taps of the whole landscape.
- *Sun shadows at low resolution* (`terrain_rm_shade_lo`, OFF): the two shadow terms worked out once per block in the low-resolution pass (second attachment `tr_shade_image_`, binding 35) and read back with a same-surface test. Measured: it costs that pass as much as it saves the main one (a loss on the Radeon). Kept as an option.
- *Ground shading rate* (`terrain_vrs`, OFF): VRS on the terrain pipeline in the world pass (rate image from `init_vrs_attachment`). -15 % / -24 % of the pass, but the 2x2 blocks show toward the screen edges.
- Profiling switches: `VIBE_RM_SKIP` bits (see `RMDBG`): 64 = the march alone, drawn as a step count; 128 = march without relief; 256 = green where low-resolution shadows were taken.

**Rays through foliage** (`foliage_ray_mode`, default 1; `deferred_lighting.frag` `g_rq_leaf_solid`, bits 2-3 of `scene.rt_flags.x`): a ray through a tree crown stops at every leaf card to ask the leaf texture. Bounce light, ambient occlusion, the shadow blocker search and sun shadows beyond 70 m now take the first card as solid (ray flag OPAQUE); sun shadows near the camera keep the exact leaf shapes. Forest lighting on the Radeon: 41 ms -> 17 ms. Not in winter (bare trees keep their cards in the BLAS). In the terrain shader only the single far shadow ray uses it: with solid cards the blocker search "finds a blocker" for nearly every pixel under a tree and the full set of shadow rays follows - slower.

**Bounce light on leaves** (`gi_leaf_lite`, default on; `deferred_lighting.frag` `gi_leaf1`, bit 4 of `scene.rt_flags.x`): a leaf pixel takes one bounce-light ray and no second-bounce ray (a fixed average stands in for it). Measured clean on the RX 9070 XT at 2560x1440 (2026-11-22), lighting pass off -> on: forest 13.15 -> 10.59 ms, far view 4.62 -> 4.05, close ground 3.04 -> 2.64. Two frames a frame apart differ no more with it than without. What the forest's 13.2 ms was: bounce light 5.1 (rays and its 13-tap history gather, on vegetation only - the ground takes none), sun shadows 2.2, ambient occlusion 1.4, the rest 4.5 with no rays at all (not yet looked into). *Tried and dropped:* bounce-light rays on alternate pixels in a chequerboard for pixels with a settled history - 0.2 to 0.8 ms, because under trees few pixels keep a history.

**Before trusting a number from the test PC, look for a game left running there** (`tasklist /S 192.168.2.74 | findstr vibe`): on 2026-11-22 an idle `vibe.exe` rendered at 78 fps beside every benchmark from 10:17 on and read as a 2 - 3 ms "regression" (and distorted the ablations). Clean sums that day, default settings: close 24.7, far 21.1, forest 31.2 ms before the leaf change; 24.4 / 20.6 / 28.7 after.

**FSR path** (non-NVIDIA): `fsr_min_render_scale` (0.77) is the least it renders at (`setup.cpp`), and the sky-fill pass runs for FSR 3 as it does for DLSS (`frame.cpp` "Pass 2.15", `compose.frag` `pc.tone.x > 15.5`) - without it objects kept a rim of the placeholder sky colour.

- **[2026-12-06] "Screen is very blocky" on the AMD machine: an exe without any upscaler** (agent "sharp"; `engine/upscale_plan.h`, `setup.cpp apply_vendor_upscaler_defaults`, tests `[upscale]`). *Cause*: the copy deployed there that morning was built in a work tree whose `external/` submodules were empty, so CMake left FSR 2 and FSR 3 out (`VIBE_HAVE_FSR3` undefined) - quietly: a STATUS line at configure, nothing at run time. The settings still asked for FSR (`fsr2_enabled`, `fsr_backend 1`), so the world was drawn at the FSR floor (77 % of the window), with the upscaler's whole-render-pixel jitter, and reached the screen through the plain TAA and a filtered enlargement: stair-stepped edges, crawling pixels, a green fringe on rails. The log shows it: no `[fsr3] upscaler context created` line, and the pass list has `taa` but no `fsr_taau`. The same settings with a proper build are sharp (pictures below). Nothing else on the list of suspects was at fault on that path: FSR jitters by itself whatever `taa_jitter_*` say (`world_render.cpp`, Halton, phase by the ratio), the texture bias is set (-1.38 at 0.77), FSR's own sharpening is off and compose's is the only one (0.916), compose reads FSR's output at the window's size, and the quarter-rate visibility pass and the 2 x 2 shared ground rays show no blocks there (`VIBE_LV_QUARTER=0` / `VIBE_RM_QUAD=0` beside the default: the same edges). Not given to FSR: reactive / transparency masks (as before).
  - *The rule*: what the settings ask for and what the exe can run are decided in one place, once, after the settings load (`upscale_plan::resolve`): FSR 3 that cannot run (not built in, or its loader DLL does not load) -> FSR 2 when built in; nothing at all -> the upscaler switch goes off for the run, the world is drawn at the window's size (`upscale_plan::render_scale`) and the log says `THIS BUILD HAS NO UPSCALER`. A DLL that fails to load is tried once, not every frame. `VIBE_TEST_NO_UPSCALER=1` shows that fallback.
  - *The copy and the release refuse such a build*: `tools/deploy/second_pc.sh` and `tools/release/stage.sh` stop when the build folder has no `amd_fidelityfx_loader_vk.dll` (CMake copies it only when the SDK is there). The deploy script also no longer asks ping whether the machine is on (that machine drops ICMP while its share works): the share answers or it does not. **A work tree needs `git submodule update --init` before it is built for another machine.**
  - *Measured on the RX 9070 XT* (2560 x 1055 window, the owner's own settings and place - the river bridge, every quality row at its highest; sum of the GPU passes): the exe without FSR 27.5 ms (blocky); with FSR 3 at the 0.77 floor 27.2 (the upscale 0.57 + sky fill 0.24); floor 0.67: 23.1, 0.85: 30.5, 1.0: 36.7. The floor stays 0.77: in stills 0.67 is hard to tell from it (`sharp_amd_r67_leaf.png` against `_r77_` / `_r100_`), and nothing in motion was compared - the 4 ms are there for whoever wants them ("FSR: least render scale" in the menu). Pictures (`build/trshot/`): `sharp_amd_before.png` / `sharp_amd_b1_base.png` (whole), `sharp_amd_before_leaf.png` / `_rail.png` against `sharp_amd_b1_base_leaf.png` / `_rail.png` (4 x crops).

- **[2026-12-06] The window a player gets: the whole monitor** (CHANGED THE SAME EVENING - the next bullet: a normal window, borderless by Alt+Enter; what is said here of the desktop and of test runs still holds) (agent "high"; `engine/window.h/.cpp`, `main.cpp`, `vk_engine.cpp` init). *Found*: every start made a 1280 x 720 window (`WindowConfig`'s default; nothing in the settings file, no full-screen code at all). On the main PC the owner maximised it by hand every time (the log shows the resize: `swapchain: 3440x1369`); on the AMD machine the game was played in that window as it came - `swapchain: 1280x720`, `render_extent: 986x554` for a whole 40-minute session - which is the "blocky" picture there. *Now*: a start nobody scripted (`Window::player_launch`: no `--frames`, `--screenshot`, `--autodemo`, `VIBE_TEST_SIZE`, `VIBE_TEST_HOLD`) opens a window without a frame over the primary monitor at the desktop's own resolution (a plain window, not an exclusive mode: Alt+Tab works); **Alt+Enter** switches to a framed 1280 x 720 window and back; `VIBE_WINDOWED=1` starts in the window. Test runs keep their window (`run.sh` sets `VIBE_TEST_SIZE`). The log's `window:` line names the monitor, its mode and scale and the window's pixels; a later resize is the next `swapchain:` line. The window's size is not in the settings file, so a test's size cannot stay behind in it.
  - *The AMD machine's desktop is 2560 x 1080* (the `window:` line there: `monitor ... 2560x1080 at 180 Hz, scale 1.25`), on a 3440 x 1440 panel (what `Win32_VideoController` reports is the signal, which the graphics card scales to). A window cannot be larger than the desktop: the game now runs there at 2560 x 1080, 1971 x 832 inside (FSR 3, floor 0.77) - 3 times the pixels of the 986 x 554 before. Native needs Windows' own display resolution set to 3440 x 1440 there (the owner's choice; the game does not change the display's mode).

- **[2026-12-06, evening] The game starts as a normal window** (the owner: "start the game in window mode. so we can make it smaller"; `engine/window_place.h` - the numbers, no GLFW, tests `[window]`; `engine/window.cpp`, `vk_engine.cpp` init, `core/settings.cpp`, `ui/ui_menu.cpp`). This replaces the start of the bullet above (borderless over the whole monitor). **What a player gets**: a window with a title bar and borders that is dragged, resized (down to 640 x 360) and maximised as any window. The first time: 80 % of the monitor's WORK AREA at 16:9, in its middle (`winplace::default_rect`: the desktop the system reports without the task bar - 1978 x 1112 on the main PC's 3440 x 1440, about 1466 x 824 on the AMD machine's 2560 x 1080 desktop; with its frame never larger than the work area). From then on as it was left: six keys of the settings file - `window_mode` (0 a window, 1 borderless), `window_x / y / w / h` (the WINDOW's content, also while it is borderless or maximised: where it goes back to), `window_maximized`. They are read BEFORE the window is made (`winplace::read_file`; `load_settings` runs much later and passes them by), written by `save_settings` after the registry's keys, and a moved / resized window is saved by the same debounce as a changed setting (`maybe_autosave_settings`). A saved place that is on no monitor any more, or larger than the desktop now, is put back on one (`winplace::fit`: a monitor unplugged, a smaller desktop resolution; a window that is a third in sight with its title bar in reach is left where the player put it).
  - **Borderless**: Alt+Enter, or Graphics > Resolution & Quality > "window" (Window / Borderless full screen). No frame, over the whole monitor the window stands on most (not always the primary), at the desktop's resolution; back to the window as it was (maximised again if it was). `VIBE_WINDOWED=1` starts as a window even when the game was left borderless.
  - **Alt+Enter is not the menu's Enter** (`Window::alt_enter_latch_`): the menu ignored Enter only while Alt was down, so letting Alt go first chose the entry under the cursor. Now that Enter is the window's until it is released.
  - **Resizing** (`vk_engine.cpp run`): every frame the window's framebuffer size is held against the swapchain's; a difference asks for `recreate_swapchain` (which makes the depth image, the upscalers' contexts and every render-size target again). Before, only the present call's "out of date" did - which a driver need not report for a size change, and then the picture is scaled to the window. A minimised window (0 x 0) waits in `recreate_swapchain` as before.
  - **Test runs are untouched**: `Window::player_launch` is false with `--frames`, `--screenshot`, `--autodemo`, `VIBE_TEST_SIZE`, `VIBE_TEST_HOLD`: a 1280 x 720 (or `VIBE_TEST_SIZE`) window where the system puts it, nothing read from the window keys, and a save from such a run writes back the keys the file had.
  - *Not done*: while a border is being dragged the game stands still and the system scales the last frame (GLFW's event loop is inside the drag; the picture is right from the moment the mouse is let go). No exclusive full screen and no list of resolutions: the desktop's is used.

- **[2026-12-06] "When flying higher and higher I see a lot of stuttering" - free flight to space, three causes** (agent "high"; the owner's own sessions on the AMD machine, `[hitch]` lines: `sim-trail` 0.1 - 3.5 s a frame, `regions` 774 ms; the session dropped off the network twice in it and was ended in it). Reproduced with `VIBE_TEST_FLY=45` (the player's own free flight, forward held, 45 degrees up: 70 m to 240 km in 20 s) and `VIBE_LOG_FRAME_MS=<file>` (every frame's time), on the RX 9070 XT, FSR 3:
  - **(1) The flier's "footprints"** (`grass_trail.cpp`, `soil_field.h stamp_one`). The player on foot stamps two foot prints a frame into the soil field, each a capsule back along the frame's move - also in free flight, where the speed is 40 m/s x height / 60: kilometres a second high up. `stamp_one` tested every texel (6 cm) of the BOX round the capsule: its length squared. Fine at 180 frames a second (a few metres); but one long frame (cause 2) made the next stamp hundreds of metres - 10^8 texels - which made the next frame longer still (the time step is capped at 0.25 s: a kilometre at 4 km/s): frames of 0.7 s growing to 4.5 s, for as long as the flight went on. *Now*: off the ground (free flight, a jump, a fall more than half a metre up) the player leaves no prints, and a stamp walks only the texels its capsule can reach in each row (a 300 m slanted stamp: 1 ms; test `[ruts]`).
  - **(2) A region tile leaving the set rebuilt home's whole ground** (`regions.cpp regions_ground_changed`). At about 10 km up the 2.4 km copy over home leaves the loaded set. A tile that is in the set is told by the box of its samples (none: nothing to do); one that had LEFT was told as a whole - an empty one too - and home's height texture, physics heightfield and ray-tracing mesh were made again: 0.7 s of the frame thread in every climb, the same coming down. *Now* the box told last is kept per tile and told when it leaves.
  - **(3) A "camera cut" every frame above 18 km** (`upscale_inputs.h camera_cut`, the three upscalers). The rule for starting the upscaler's history again was "over 40 m in a frame and over 12 km/s"; free flight is faster than that from 18 km up (6 km with the burst key), so the history was thrown away every frame there - the raw low-resolution picture, flickering. *Now* the move must also be a quarter of the eye's height (test `[upscale]`).
  - *Measured on the AMD machine* (1280 x 720 test window, the owner's settings there, the same climb; traces `build/trshot/high/amd_fly_before.ms` / `.log`, `amd_fly_after.ms`): **before** smooth (5.6 ms) for 12 s up to 10.5 km, then the tile's 736 ms and from there every frame 1.3 s rising to 4.5 s (30 frames took 77 s; the run was stopped); **after** 3539 frames in 19.7 s to 240 km: mean 5.58 ms, the worst 1 % 8.8 ms, no frame over 25 ms, the longest 17 ms.
  - *Not done*: a tile over home that HAS ground still makes home's grid again as a whole when it joins or leaves (`regions_refresh_home`, a box over 512 cells); the autosave (190 - 270 ms on the frame thread, `[hitch] autosave`) and `pose-corpses` (23 ms) showed in the same logs and are not flying's.

- **[2026-12-06] "White haze around objects, like a contour, mainly against the sky" - the sky's cloud laid over far objects** (agent "high"; `shaders/compose.frag` `CLOUDS_OVER`, `render/frame.cpp`). *Found* by taking the same held view (the hangar's end, a lamp post, a mast and a row of trees 150 m off against a clouded sky; 1280 x 720, FSR 3 at 986 x 554 on the RX 9070 XT) with one suspect off at a time and subtracting the pictures: sharpening off, bloom off and fog off each changed nothing at the outlines (stills and a 1 rad/s pan); on a cloudless sky there is no rim at all. With clouds the trees' outline, the post and the mast were washed pale. The cloud layer (`clouds.comp`) has half the picture's resolution; the pass that lays cloud in front of LAND (for a peak that stands up into the layer, or seen from above) ran on every pixel deeper than 0.9995 - which a tree 150 m away already is - and read the layer with a filter: next to the sky it read the sky's cloud and laid it over the object. A layer texel wide: 4 screen pixels in a 1280 x 720 window at half scale, 1 - 2 at 1440p, which is why only the small pictures showed it. *Now* the pass, from below the layer, leaves every pixel whose own height is under the cloud base alone - the rule `clouds.comp` itself uses for where land has cloud in front. Pictures: `build/trshot/high/C_fsr3_trees_before_after_x4.png`, the difference `C_fsr3_trees_diff.png` (up to 72 of 255 along the outlines; the post's core 148 -> 130).
  - *Tried and taken out*: letting the layer's texels at an object's edge hold the sky's cloud (so the sky beside an object loses none). Without the rule above it made the haze far worse (that is what showed the cause); with it there was no measurable gain.
  - *Not this*: in the path without an upscaler a soft box of light round a lit lamp's head is the lamp's own light in the fog grid's cell, not a rim.

- **[2026-12-11] Frame generation looked broken on both vendors' paths - what was wrong** (agent "fg"; `fsr3.cpp`, `dlss.cpp`, `frame.cpp`, `vk_engine.cpp`, `setup.cpp`). *FSR 3 (AMD)*: no generated frame had EVER reached the screen. The swapchain proxy generates only with a generation callback or a command list fetched from it each frame (SDK `FrameInterpolationSwapchainVK.cpp` queuePresent: `runInterpolation = enabled && (callback || command list)`); the game gave neither and dispatched generation itself into an image nothing read. Every present took the plain path, where the frame thread did the real swapchain's acquire and present itself with no time limit. Also wrong: the FG context's back-buffer format was always 8-bit BGRA (the AMD machine's swapchain is HDR10, A2B10G10R10) and the proxy was never told the display's peak; on a resize the FG context was destroyed first and the proxy's teardown then skipped "generation off"; AMD Anti-Lag 2 ran around the proxy's presents (its Vulkan swapchain does not mark generated frames); the low-frame-rate switch, on the loop's dt at 50 / 60 fps, turned generation off 10 - 20 s into every start there. All fixed as written under "FSR frame generation's proxy swapchain". Measured on garage430 (RX 9070 XT, the owner's settings file, 2560 x 1055 HDR10 window): **2.00 frames presented per rendered frame** (85 rendered, 170 shown; with the display switched off and with the session locked the same), the picture fine. Start-ups with generation on, `VIBE_HANG_DUMP=60`, 900 frames each: new build 2 normal + 6 display off + 20 screen locked, all clean (no hang, no skipped acquire, no long SDK wait); the old build 3 normal + 6 display off + 6 locked, also all clean - the "one start in eight" stall did not come back in these 15, so it is not shown that it is gone; what changed for it is that the frame thread no longer does the real acquire / present (the presenter thread does) and that waits now end or are logged. *DLSS-G (NVIDIA)* worked all along: it generates only while the game's window is the FOREGROUND window. The "1.00" lines came from test windows (they take no focus; also 1.00 when made topmost) and from the owner's own game while he was away from it (his play log: 2.00 while playing, 1.00 in 325 lines, none of them while the player moved). One run on the main PC (RTX 4080, his settings): 1.00 behind other windows, 2.00 from the moment `VIBE_TEST_FOCUS_AT` gave it the foreground (409 rendered, 272 shown). The log line now says where the window is. `VIBE_SL_LOG=1`: Streamline's own info lines in the log.
- **[2026-12-06] The frame's order round the upscaler, reviewed per path** (agent "order"; the owner: "are you sure on the AMD it's not in the wrong order - lighting later, other things earlier"). `frame.cpp` (`record_lighting_and_upscale`, `record_compose_and_ui`), `fsr3.cpp`, `fsr2.cpp`, `dlss.cpp`, `compose.frag`; the conventions the three dispatches share: `engine/upscale_inputs.h` (tests `[upscale]`).
  - **The order was right; what FSR was TOLD was wrong.** The engine's motion vector is current - previous (`cube.frag outMotion`). DLSS was given scale -1 (previous - current, what it wants). FSR wants the same direction (it looks its history up at `uv + motion x scale`, `ffx_fsr2_reproject.h`) and was given **+size** in the FSR 3 upscale, in frame generation's prepare pass and in FSR 2: every moving pixel's history was fetched from the wrong side, twice the motion away, and thrown out by FSR's own checks. Standing still the motion is zero, so every still test picture was sharp; with the camera turning or anything moving the picture fell back to the raw 77 % render: stair-stepped leaves and rails, the road's cracks gone - "blocky". Now `upscale_inputs::fsr_motion_scale` = -size for all three. `VIBE_FSR_OLD_MOTION=1` puts the old scale back, to compare. Pictures (`build/trshot/`, 1280 x 720, FSR 3 at 0.77, the camera turning at 0.5 rad/s over the coast highway, crops x 2; left old, right new): `order_cmp_pan_road.png` (asphalt), `order_cmp_pan_trees.png` (leaves, rail, lamp post against the sky), `order_cmp_pan_car.png` (a passing car behind a rail), `order_cmp_glass.png` (the service station's shop front: old / new / DLSS).
  - **FSR 2** (what FSR 3 falls to when its DLL does not load, and DLSS when it cannot run) had three more things of its own: the sub-pixel offset with the wrong sign (+; FSR 3 and DLSS had it right: -jitter x 0.5 x size), its own sharpening pass ON as well as compose's (sharpened twice), and no sky-fill pass before it (the sky rebuilt after the upscaler from the low-resolution depth: a blue rim round every leaf). All three fixed; it now runs as FSR 3 does. `order_cmp_fsr2_trees.png`, `order_cmp_fsr2_road.png` (old / new / DLSS for reference).
  - **A camera cut** (travel to another place, a respawn, another chart): none of the upscalers was told; they are now (`upscale_inputs::camera_cut`: no previous frame, or the eye more than 40 m further in one frame at over 12 km/s - the rocket in orbit does under 8) and start their history again instead of blending the old place in for a few frames.
  - **The order, every path** (R = render size, W = window size; what a pass reads -> writes):

    | # | pass | size | reads -> writes | paths |
    |---|---|---|---|---|
    | 1 | simulations, sun shadow map, depth pre-pass, small plants first | R | -> depth (reversed) | all |
    | 2 | terrain: march pre-pass, low-resolution terrain + its own temporal resolve, patches' depth | below R | joined into the world pass by depth (`terrain_raymarch_compose.frag`) | all |
    | 3 | world pass | R | -> scene colour (HDR, linear), motion (without the sub-pixel offset), G-buffer 0/1, depth | all |
    | 4 | GPU decals | R | depth -> G-buffer | all |
    | 5 | deferred lighting - inside it the visibility pass (quarter rate, joined by depth), the bounce cache, the lamps - then the skin's light | R | G-buffer, depth -> scene colour | all |
    | 6 | FX: burn decals, blood, glass (refraction from a copy of the frame), ribbons, particles (the big puffs at half size, joined by depth: `gpu_particles_up.frag`), smoke volume, spray, foam; the smoke's own motion | R | depth (read only) -> scene colour (blended), motion | all |
    | 7 | SVGF (off by default) | R | -> scene colour | all |
    | 8 | the engine's own TAA | R | scene colour, motion -> history | all: on the upscaler paths the history feeds only the bloom (never the upscaler - no double accumulation); without an upscaler it IS the picture |
    | 9 | sky fill: the real sky and its clouds into the sky's pixels, the sky's motion | R | -> scene colour, motion | DLSS, RR, FSR 3, FSR 2 (since this review); without an upscaler compose rebuilds the sky |
    | 10 | clouds in front of the land; sun shafts | R | -> scene colour | clouds: all; shafts: every upscaler (without one: in compose) |
    | 11 | RR only: the guides (albedo, specular albedo, normal + roughness) | R | G-buffer -> guides | RR |
    | 12 | **the upscaler**: scene colour as it is (HDR, before exposure and tone mapping, pre-exposure 1, its own auto-exposure), depth (reversed-depth flag), motion x scale (FSR: -R in pixels; DLSS: -1), offset -jitter x 0.5 x R, reset at a cut | R -> W | -> its output | DLSS SR, RR, FSR 3, FSR 2 |
    | 13 | the sights' lenses | W | -> the upscaler's output | every upscaler |
    | 14 | FSR frame generation's prepare (depth, motion - the same scale and offset as 12) | R | | FSR 3 + frame generation |
    | 15 | bloom (from the TAA history: steady, half of R and down), atmosphere tables, the fog volume, exposure metering, post effects (local tone mapping, depth of field, motion blur, glare) | bloom below R, the effects W | | all |
    | 16 | compose: the upscaler's output; sharpening (the ONLY sharpening on every path - FSR's own is off); the haze of distance and the fog volume, looked up per window pixel by the depth beside it (sky and object split, columns hidden by a nearer object left out); stars; bloom added; lens flare; exposure; tone mapping; grading; grain; encoding | W | -> the window | all |
    | 17 | the picture without HUD, copied for frame generation (FSR's proxy swapchain / DLSS-G) | W | | frame generation |
    | 18 | HUD and menus | W | -> the window | all |

  - **Right as it is, checked**: everything of the scene (lighting, decals, water, glass, particles, smoke, clouds, sky, shafts) is in the colour BEFORE the upscaler; the half- and quarter-rate terms are joined to render size by depth before it; exposure, bloom, tone mapping, grain and the HUD come after it at window size; the upscaler gets the HDR colour before tone mapping; the reversed-depth flags are set on all three; the texture bias (log2(render / window) - 1) is set whenever an upscaler is on; frame generation gets the picture without the HUD on both vendors' paths. DLSS SR, RR and FSR 3 give the same picture of the turning view apart from their own sharpness (`order_cmp_paths_trees.png`: FSR 3, DLSS, RR, no upscaler at half size).
  - **The one thing after the upscaler that belongs to the scene: the fog volume and the haze of distance** (compose, by the render-size depth). Measured rather than moved: two frames in a row of a standing view on the FSR path differ by 2.04 / 2.17 of 255 with the fog volume on and 2.05 / 2.16 with it off (traffic, leaves and grain are the difference) - the fog adds no crawl that can be measured by day. Not measured in thick fog at night; moving it before the upscaler means a pass of its own that keeps the sky's coverage in alpha - not done without a picture that shows the need.
  - **Reactive / transparency masks for FSR: still not supplied, on purpose.** With the motion right, tyre smoke over the road (`order_cmp_smoke.png`: FSR 3 left, DLSS right - different moments of the same burnout), the sea's foam (`order_cmp_sea.png`) and the shop's glass (`order_cmp_glass.png`) show no trails or smear next to DLSS, which gets no such mask either (still pictures of moving things; no film was watched). The FSR smoke has faint ripple bands in its densest part; whether a mask would take them out was not tried. What it would take: a copy of the colour before the FX pass every frame, FSR's own mask generation between the FX pass and the sky fill, one more render-size picture.
  - **Left alone, noted**: the bloom's source is the TAA history taken before the sky fill (the sky in it is the placeholder colour, so the sun and bright clouds bloom only through compose's own glare); `voxel.frag` writes its motion with the sub-pixel offset still in it (under a pixel, the broken towers' pieces only); FSR 3 is told the depth has no far plane while the projection ends at 30 km (3 % off at 1 km, only in FSR's own depth comparisons); without any upscaler a render scale under 1 is enlarged by filtering (the user's own choice there).
  - **Cost**: nothing added to the frame (a sign; on FSR 2 its sharpening pass less and the sky fill more). FSR 3, the same turning view, old scale against new, three readings each: the upscale pass 0.16 ms both, the pass sum 7.6 - 7.8 against 7.7 - 8.0 ms with the owner's game running beside (no difference outside the spread). Not checked on the AMD machine itself: the FSR code and its inputs are the same there, and a device-fault crash was being looked into on it by somebody else that hour.

**NaN and infinity told by their bits** (2026-12-05; the owner: "on the other PC (AMD, RX 9070 XT, FSR) many objects have a very bright glow around them, even during the day"). Every guard against a pixel that is not a finite number was `clamp(c, 0, cap)`, `min(bloom, 4)` or `any(isnan(c))` - and what clamp / min / max return for a NaN is left open by GLSL and SPIR-V, and a compiler that assumes finite maths may fold isnan() away: on one driver the guard works, on another the NaN goes through. In the bloom it turns into exactly the complaint: a NaN in the first mip is spread by the 13 taps and the upsample's tent over a disc many pixels wide, and compose's `min(bloom, 4)` hands it back as the cap - +0.9 a channel at the default strength, a bright glow round whatever made the NaN. Now `shaders/finite.glsl` (`non_finite`, `finite_clamp`: the exponent bits all ones) guards the bloom's taps (`bloom_down.frag`), the TAA's taps, its history and its result (`taa.frag`), and compose's bloom and final colour. **Not reproduced on the NVIDIA machine**: the FSR path forced there (`upscaler_auto = 0`, `fsr_backend = 1`, `dlss_rr = 0`, render scale at the FSR floor 0.77) at the station's forecourt, the station from the road with trees and lamp posts against the sky, and in the wood shows no glow next to Ray Reconstruction, and `VIBE_NAN_SHOW=1` (a non-finite pixel of the lit picture before the TAA, or of the bloom's source, shown red) shows none there - so whether the AMD's glow is this was not seen. To tell on the AMD: `VIBE_NAN_SHOW=1` (red = NaN, the glow's cause, now dropped), and `bloom_enabled = 0` (a glow that stays is not the bloom). (Since 2026-12-19 the TAA pass does not run with an SDK upscaler and bloom reads the upscaler's output: the hook shows a NaN of the lit picture only with `fsr2_enabled = 0`.)

**FSR frame generation's proxy swapchain** (`fsr3.cpp`, run() gate in `vk_engine.cpp`, the switch in `frame.cpp` "THE LOW-FRAME-RATE SWITCH"). **How a frame is generated** (since 2026-12-10): every frame the FG prepare pass (depth, motion) in the frame's command buffer and one FG configure before the present (`update_fsr3_fg_per_frame_config`: the frame's ID, the HUD-less copy, and `frameGenerationCallback` = `fg_generate_cb`); at the present the SDK's swapchain calls that callback to make the in-between frame and paces real and generated frames on its own presenter thread. **Every configure passes the same callbacks and queue choice** (`fill_fg_config`): a configure that differs from the last makes the SDK wait for all presents and restart its presenter thread. The FG context is made with the swapchain's own format (A2B10G10R10 + the HDR flag on an HDR10 display, 8-bit BGRA otherwise), `DEPTH_INFINITE` and `DEPTH_INVERTED` as the upscaler; on HDR10 the proxy is told the display's peak (`pOutSetHdrMetadataEXT`, `hdr_peak_nits`) - it maps PQ by it and starts at 0. **Teardown order**: generation off at the swapchain (`fsr3_fg_generation_off`, called by BOTH `destroy_fsr3_fg` and `destroy_fsr3_swapchain` - a resize destroys the FG context first), FG context, swapchain context, then the swapchain itself through the SDK's `pOutDestroySwapchainFFXAPI` (destroying the context alone leaves the real swapchain holding the window: every plain build then failed with `VK_ERROR_NATIVE_WINDOW_IN_USE_KHR` and the game ended, AMD 2026-11-27); a plain build that still fails is retried for 10 s. The proxy is torn down only when the switch / FSR / the backend change. **AMD Anti-Lag 2 is off while the proxy is in use** (`anti_lag_mark`): the SDK's Vulkan swapchain does not tell Anti-Lag which presents are generated (its DX12 one does). **The low-frame-rate switch** only switches generation in the configure call (the proxy stays): off when the scene's GPU cost (`gpu_timers_.scene_ms`, averaged) stays over 28.6 ms (35 fps) for 5 s, on again under 22 ms (45 fps) for 5 s, nothing decided in the first 20 s after the first frame or until 10 s after the background shader builds, 30 s at least between switches. Not the loop's dt: with generation on the loop is held to half the display's rate. **Waits**: the game's own acquire waits at most 0.5 s (`kAcquireTimeoutNs`), and an acquire or present that answers `VK_TIMEOUT` / `VK_NOT_READY` skips the frame (`swapchain_busy`, a log line at most every 5 s); inside the SDK the waits have no limit of their own, its wait callback (`fg_wait_cb`) logs `[fsr3 sc] the frame-generation swapchain has waited ...` after 2 s. **The log**: every 3 s in play `[fg] FSR <provider>: x frames presented per rendered frame (... generated ...)` (from `pOutGetLastPresentCountFFXAPI`) and `[fg] DLSS-G: ...` on the NVIDIA path, each with whether the window is in front. Hooks: `VIBE_TEST_FG_AUTO_OFF=<off>:<on>` (frames; generation off/on forced), `VIBE_TEST_FG_TEARDOWN=<off>:<on>` (the switch off/on: full teardown and a new proxy), `VIBE_TEST_FOCUS_AT=<frame>` (the window brought to the front then). Locally (NVIDIA) with `upscaler_auto = 0`, `fsr_backend = 1`, `dlss_rr = 0`, `dlss_fg = 0`, `VIBE_VK_VALIDATION=1`.

**Where the terrain pass's time goes now** (2026-11-22, same machine and size, `VIBE_RM_SKIP` and setting overrides one at a time; close view 13.6 ms / far view 7.9 ms): the march alone 5.6 / 3.1 (of which the close relief 2.0 in the close view - on the sand road every near step works out the sand drift); everything the close relief costs, march, normal and shadow steps together, 4.7 / 2.5; ray-traced object shadows 2.0 / 1.2; the ground's own sun shadow 1.6 / 0.9; bounce light 1.1 / 0.7 (plus 0.4 - 0.6 in the deferred pass); the finite-difference normal 0.9 / 1.2; stones in the normal 0.7 / 0.8. Close-up textures, grass blade shadows, the small plants' shadow map, ambient occlusion and the stones in the march: under 0.3 each. Shading, not marching, is the larger half: only shading fewer pixels moves it much (`terrain_raymarch_scale`, with `terrain_rm_temporal` to win back detail).

**Object shadows on the ground under Ray Reconstruction** (`terrain_raymarch.frag` `rm_rt_sun_shadow`): 1 or 2 blocker rays instead of 4 and half the shadow rays a frame, the rule `deferred_lighting.frag` already had. -0.6 ms in the forest, -0.2 on open ground (parallel rays are cheap: the first one pays for the traversal).

**Strategies to try** (Graphics > terrain): `terrain_rm_start_at_hit` (the low-resolution march goes on to the ground and each pixel starts just short of that hit: measured a small loss, the march is not the bottleneck) and `terrain_rm_temporal` (with the scale below 100 %: two low-resolution targets drawn in turn a quarter of a texel apart, `terrain_raymarch_compose.frag` puts this frame's together with last frame's, bindings 36/37; costs nothing measurable over the scale alone, softer than full resolution).

**Did not pay / not done**: `half_rate_shadows` has no effect with deferred lighting on; `terrain_raymarch_scale` 75 % helps open ground but costs in forest (the low-resolution terrain path does not stop at objects); trees switch to their impostor at 7 px because the impostor is a generic procedural silhouette - switching earlier needs baked multi-view impostors.

**Corrections to "Leaving the planet" above (checked against the code, 2026-11-21):** the planet's far field comes in between 100 and 220 m of altitude (`compose.frag` `planet_surface`: `smoothstep(0.10, 0.22, alt)`), not at 1 km or 300 - 450 m; its colour target then blends toward the full sky model over 220 - 700 m. The far march's range is `1500 + 100 x altitude` metres, 80 km from about 785 m up, drawing in again between 25 and 60 km. The water plane is cut where that range ends only from 220 m up, and the cut closes in from the horizon between 220 and 1200 m (`terrain_raymarch.frag`, `t_water_plane`). The sky passes use the rotation-only inverse view-projection at every height (the full one lost the view directions in float rounding well below 2 km: bands in the sky); compose keeps the full matrix only for the terrain brush ring and the underwater view. Water: style 2 ("lake") runs the river branch (`water_style >= 1`) - the lake branch below it is never reached; left so because the look in use was tuned that way.

## Where the frame goes on the RTX 4080 (2026-11-23)

Measured with the sweep (`VIBE_PROF_SWEEP=150`, `gfx_quality.cpp prof_sweep_tick`: one run, the camera held, ~60 experiments that each switch one thing off or down, the GPU time of every pass logged for each). 3440x1440, DLSS Ray Reconstruction, render scale 0.5, the settings as played. Full tables: `docs/perf/sweep_2026-11-23_*.txt`. Run-to-run noise is about +-0.5 ms.

| view | frame | terrain pass | its first pass | vegetation | grass | lighting | upscale |
|---|---|---|---|---|---|---|---|
| forest by the course (outside the home tile) | 28.1 | 11.8 | 1.3 | 9.0 | 1.0 | 0.3 | 2.6 |
| river valley by the bridge (outside) | 23.6 | 15.4 | 0.8 | 0.4 | 1.8 | 0.4 | 2.9 |
| close ground at home | 32.1 | 16.1 | 0.5 | 4.5 | 4.3 | 0.8 | 2.7 |

What moves it (ms saved, forest / river / close):
- **Shading the terrain, not finding it**: the march alone is 4.3 / 3.7 / 6.1 of the pass; shading is the other 7.5 / 11.6 / 10.0.
- **Close relief** (stones, sand ripples, small bumps: in the march, the normal and the shadows): 4.8 / 4.2 / 5.0.
- **Coarser shading toward the screen's edges** (`terrain_vrs` 1): 3.7 / 3.5 / 5.2. Level 2 adds little. (2026-12-31: every pipeline is made with
  `RENDERING_FRAGMENT_SHADING_RATE_ATTACHMENT` where the card has it - all that draw in the world pass must be, the checks said so; no other cost or saving on the NVIDIA card.)
- **Terrain at lower resolution** (`terrain_raymarch_scale`): 75 % 3.4 / 4.2 / 5.9; 50 % 7.8 / 9.9 / 11.3.
- **Tree detail distance** (`veg_lod_bias` 1.25 -> 0.6): 8.0 in the forest (vegetation 9.0 -> 0.5), nothing elsewhere.
- **Render scale** costs by the pixel, nearly all of the frame: 0.59 +5.9 / +5.7 / +7.1; 0.67 +11.9 / +11.0 / +15.1. Below 0.5 nothing changes (the upscaler's floor).
- The terrain's shadows together 1.8 / 2.3 / 4.8; its bounce light 0.8 / 1.1 / 2.4; grass 1.0 / 1.7 / about 4.
- Under 1 ms each, in every view: sun shadow rays, ambient occlusion, reflections, clouds, fog, bloom, water, step counts, octaves, plant and grass distances and densities. The first pass pays for itself (off: +1.8 / +2.9).

From reading the shader (not yet measured one by one): outside the home tile every height evaluation adds the continent's 21-29 noises to its own 32 hashes and has no baked height to skip along; the eye-in-ground test, the footprint bounds and the mean colours are the same for every pixel of a frame but worked out per pixel; the three normal taps recompute hashes, river and continent that they share; ground under dense grass is fully lit and then covered by the grass.

## Video memory and RAM: the report, BC7 at run time, the budget (2026-12-01)

- **Unused room in the memory blocks** (2026-12-23): 932 of 5385 MB, now about 520 of 4940. A block goes back only when it is empty.
  Blocks are 32 MB (`setup.cpp`), and what lives for a few frames - a ray-tracing structure that will be compacted, build scratch -
  is allocated in `partblas::build_pool`, not between the meshes' small buffers. The report says per kind of memory how much is
  unused, in how many holes, and how full the blocks are. 16 MB blocks gave a slower start for little more.
- **Tried and left out** (2026-12-23): a reflection ray at only a share of the pixels where it weighs under a tenth (walls, carpets).
  No measurable gain in the club: the time is in the polished surfaces.
- **Report** (`vk_engine/core/mem_log.cpp vram_report`): `VIBE_LOG_VRAM=<frame>` logs once at that frame the driver's use and
  budget, the engine's allocations by kind (from what each image / buffer was created for: textures, render targets,
  storage images, geometry, acceleration structures, storage buffers...), the biggest allocations with their names
  (`vmaSetAllocationName`; `VIBE_LOG_VRAM_TOP=<n>` rows), the batched parts' arena fill, and the process's RAM (working
  set, private committed, heaps against the rest, the largest private allocations). `VIBE_LOG_MEM=1` adds RAM after each
  start-up step. Name a new big allocation with `vmaSetAllocationName` so it shows by name.
- **Who holds the RAM**: `VIBE_LOG_RAM_OWNERS=1` with `VIBE_LOG_VRAM=<frame>` lists the live memory of the exe by the
  functions that asked for it (`[ram-owners]`). Read the RAM totals from the `[mem] frame 600` line, *before* the
  report: the report loads the debug symbols, which puts hundreds of megabytes on every later number.
- **RAM owners**: `VIBE_LOG_BIG_ALLOC=<MB>` (`src/engine/big_alloc_log.cpp`) logs every malloc / new of the exe's own code
  (and Jolt, stb, tinyexr) of that size with its callers; `VIBE_LOG_MEM=1` also logs the world's start-up steps that
  commit 40 MB or more (`[world-step]`) and the largest plain private blocks at each step. With `VIBE_LOG_VRAM` the
  allocator's images are tracked (`vram_track_functions`): the report lists every render target / storage image
  with size, format, layers. Found 2026-12-01: ~5.1 GB of the "private committed" memory is write-combined /
  uncached GPU-driver mappings that follow video memory 1:1 (VRAM -1.8 GB took it down by as much); our heaps hold
  ~1.1 GB; one ~950 MB plain block grows step by step through start-up and is not allocated by the exe's malloc
  (the GPU driver's own arena by every sign - not proven).
- **Budget**: `VK_EXT_memory_budget` is on (setup.cpp) and VMA reads the OS's budget once a frame
  (`vmaSetCurrentFrameIndex`) - it shrinks while other programs hold video memory.
- **Run-time BC7 (`src/engine/tex_cache.h/.cpp`)**: every RGBA8 texture that goes through `engine/texture.cpp`
  (`upload_texture_from_pixels`, `upload_texture_from_file`, `upload_decoded_pixels` - the office / station / shop / rocket
  sets, the terrain's PBR sets, atlases, tree impostors, file textures without a `.vtex`) is looked up by its pixels' hash in
  `cache/tex/`; found: the BC7 copy with all mips is uploaded (a quarter of the memory). Not found: uploaded as RGBA8 as
  before and its BC7 copy made on a background thread (bc7enc, now in `vibe_core`) for the next start. A map BC7 keeps
  worse than 35 dB in a channel (46 dB for height / displacement maps) stays RGBA8 (a `.keep` marker with its PSNR). A
  texture the game later writes into or blits from must pass `compress = false` (near_ground, road_field, the loading
  picture). Hooks: `VIBE_NO_TEX_CACHE=1`, `VIBE_LOG_TEX_CACHE=1`, `VIBE_TEX_CACHE_SYNC=1` (make missing copies at once).
  A file texture's copy is written next to the file as `<file>.vtex` (keyed by its size and time, the release's format),
  so later starts read it without decoding the JPG/PNG at all (no 8K decode, no `.qtc`).
- **Which block format (2026-12-05; `src/engine/tex_format.h/.cpp`, tests `[texformat]`, shader `shaders/normal_map.glsl`)**: one rule, `texfmt::cook`, for the run-time cache and the release packer (`vibe_texpack`, which now calls it): by what the texture IS, read from its pixels and its name. *A normal map* (linear, opaque, named `normal` / `_nor` / `_n`, blue near a unit normal's z): **BC5** - x and y of the texel made unit, each with its own 8-bit endpoints; the shaders rebuild z. *One channel* (linear, opaque, r = g = b: heights, displacement, SSDM maps): **BC4**, half of BC7; the image view repeats the channel into g and b, so no shader knows. *Opaque colour*: **BC1**, half of BC7, only where it passes its bar. Everything else, and whatever fails its bar: BC7, then RGBA8, as before. Encoder for BC1 / BC4 / BC5: rgbcx (`tools/third_party/bc7enc/rgbcx.*`, public domain / MIT, beside bc7enc).
  - *The bars* (largest level against the uncompressed pixels): BC5 35 dB in x and in y (the limit BC7 always had; the noisy scans BC7 kept at 23 - 38 dB come out of BC5 at 39 - 72); BC4 the label's limit (46 dB heights, else 35; measured 54 - 63); BC1 **40 dB in the worst channel and at most 1.0 levels RMS in the smooth blocks** (every channel within 12 levels across the block) when those are 2 % of the picture or more - BC1's 5:6:5 endpoints band slow gradients long before a busy picture's PSNR shows it, and BC7 itself measures 0.4 - 1.0 there. **Measured on the game's 74 opaque colour maps: 9 pass** (painted brick 48 dB / 0.58, the flat procedural colours); the photo scans do not - brick 38.8 dB / 1.67 rms, wood 38.9 / 1.64, rock 38.0 / 1.68, asphalt 33.7, the soldier atlas' colour 39.2 / 0.92, plain metal 45.0 but 1.28 rms - and stay BC7 (42 - 50 dB). Looked at as pictures too (`vibe_texpack --force 3 --decode x.png`): BC1 flattens the fine grain of plain metal and turns skin noise into blocks. So "BC1 for colour everywhere", as the reference ships, is not taken.
  - *z in the shaders*: `nm_unpack(texel.rgb)` (and `nm_full`, the texel with its blue put back) in `shaders/normal_map.glsl` - **every read of a normal out of `u_normal[]` goes through it** (`cube_main_surfaces.glsl` walls / meshes, `triplanar_normal`, `cube_main_terrain.glsl`, `road_at.glsl rm_at_normal`, `terrain_rm_main_ground.glsl`). A two-channel image samples blue as 0, which no stored normal has: that is the switch, so RGBA8 / BC7 maps (normal + height in alpha, a first run before the copy is made) read exactly as before. A reader that forgets the helper gets z = -1 from a BC5 map - the light on that surface turns inside out. Readers of x, y and alpha alone (the ground's scans, `rock_form.glsl`, `ground_paste.glsl`) need nothing: BC5 gives x, y and alpha 1.
  - *What stays RGBA8, and why* (the larger part of the memory): maps that carry a HEIGHT IN THE ALPHA of the normal (the office's and the station's `office/normal` sets, `rocket/normal`, the terrain's scan sets, the castle's roof tiles) - four unrelated channels, BC7 keeps them at 20 - 32 dB; they would need the height in a texture of its own (BC5 + BC4, and a height slot per material: `u_height` has 6). The tree impostors' colour (alpha coverage, 34.2 dB). Not done here.
  - *Versions*: `texpack::kCookVersion` (5) is in a packed file's header (`Header::cook`) and in the cache's file names (`cache/tex/<label>-<hash>-v5.vtex`). **Raise it whenever the rule or a bar changes.** An older cook's copy is never misread (it is what its header says) and never costs a run in RGBA8: the cache's old copy is used once more while the new one is made in the background; a `<source>.vtex` of an older cook next to a source that is there is shown as it is and made again by the worker, which reads the source itself (`texcache::recook_file`) and writes `<source>.next.vtex` - the next start puts it in place (`texpack::promote_next`; the running game may still be streaming levels out of the old file). A release has no sources: it plays the packed files it ships, whatever cook made them. A build from BEFORE this change does not know formats 3 - 5: it takes such a `<source>.vtex` for missing, reads the source and writes its own BC7 copy back - harmless, but the two builds then undo each other's file at every start, so rebuild every build folder.
  - *Measured* (2026-12-05, the 142 textures the game cooks at the office view, on disk = in video memory when whole): 1283 MB -> 1202 MB - BC7 650 -> 439, BC5 0 -> 90, BC4 0 -> 50, BC1 0 -> 14, RGBA8 633 -> 610. The saving is small because the big RGBA8 maps are the normal + height ones above; what the formats give is quality on the scans' normal maps (Ground054 29.6 dB in BC7, so RGBA8 -> 39.3 dB in BC5 at a quarter of the size; Bricks078 35.5 -> 44.4 dB, Tiles130 38.3 -> 47.5 dB at the same size) and half the size of the 6 height maps and 9 colour maps. Video memory at the office (`VIBE_LOG_VRAM`, streaming on): textures 1707 -> 1685 MB. Start-up: no change measured (16 s to the first frames both ways). Pictures before / after (office front, a soldier's face, the jeep, the castle's walls against the uncompressed maps): no difference; the castle's ROOF is softer than its uncompressed map in the old cook and the new alike - its normal + height map in BC7, see above. Hooks: `VIBE_NO_VTEX_WRITE=1` (a file's copy goes to the cache folder, not next to the source: with `VIBE_CACHE_DIR` a test leaves the tree alone); `VIBE_LOG_TEX_MEM=1` now lists the video memory by format.
- **Texture budget guard** (`texture.cpp texture_budget_cap`): past 85 % of the budget a texture of 1024 or more drops its
  largest mip, past 95 % two (logged `[vram] near the budget`). `VIBE_TEX_BUDGET_TEST=<0..1>` acts as if the budget were that
  full. The rocks' pictures come and go by need (loading-and-streaming.md, "Texture
  streaming").
- **Batched parts' arena** (`mesh_part_cull.cpp arena_grow`): an index buffer only since 2026-12-20 (package rmem3: the vertices are read from the parts' own buffers - "Video memory, December 2026"); starts at 2 M indices and grows (by a quarter
  since 2026-12-20, `range_grow_capacity`; it doubled before) when a part does not fit (old contents copied on the GPU, old buffer freed after the frames in flight), up to 16 M as before.
  `RangeAlloc::grow` (tests/test_range_alloc.cpp).
- Not done: render targets (343 MB at 1280 x 720) not resized or aliased; the part impostor atlas' RGBA16F aux layer; the
  rock bake array is already BC5 (some kits' layers are 512 bakes doubled to 1024 - a smaller array for them would save
  memory without loss); normal maps BC7 keeps under 35 dB stay RGBA8 (BC5 would need the shaders to rebuild z).
- Render targets (measured 2026-12-01, 1280 x 720 at render scale 0.5): of 578 MB of attachments and storage images,
  the screen-sized ones are ~110 MB; the rest are fixed-size maps - clutter shadow 80 MB (5 x 2048 D32), sun shadow
  64 MB (4096 D32, a setting), the ground bake (3 x 40 MB), the world-map cache 32 MB (RG32F, its precision is needed).
  Not changed: no safe win of size at this resolution.

## Video memory, December 2026

Package "rmem2" (2026-12-20). Measured at the forest view (139, 30, -3), 1280 x 720, `VIBE_LOG_VRAM=6800 VIBE_LOG_MEM=1250`, RTX 4080.

- **The report names its holders now** (`core/mem_log.cpp`, `big_alloc_log.cpp stack_owner`): with `VIBE_LOG_VRAM` every image and every buffer of 4 MB or more keeps the return addresses of its maker, and the report lists render targets / storage images down to 0.2 MB, sampled images of 16 MB and more and buffers of 4 MB and more with the three game functions that made each one. The "(no name)" rows are gone.
- **Breakdown after** (engine 4975 MB in 27 blocks, driver 6022 MB): textures 2396 MB, geometry 938, storage images 628, storage buffers 451, render targets 294, acceleration structures 269. **Before** (the same build with `VIBE_SHADOW_D32=1 VIBE_NO_BLAS_COMPACT=1 VIBE_TEX_COLD_FULL=1`): render targets 366, acceleration structures 324, the rest the same except the textures (below).
- **Holders over 50 MB, and what they are**:
  - the three people atlases (`people_mh` skin colour / normal, wardrobe colour; 8192 x 12288): 128 + 128 + 118 MB as BC7 - needed. (2026-12-24: their largest picture is there only while somebody stands near enough to show it.) Without their packed copy (a first start, a fresh worktree) they went up as RGBA8: 512 + 512 + 470 MB. **Fixed**: a texture of 4096 or more without its packed copy now goes up at half its size for that run (`texcache::cold_upload_cap`, `texture.cpp`); its copy is still made from the full pixels and the next start shows it whole. `VIBE_TEX_COLD_FULL=1`: the old way. A cold start measured 5.9 GB of textures before. The background queue of copies holds 768 MiB of pixels (the three atlases are 384 + 384 + ~448 MiB) and dropped what did not fit; it now always takes a job when it is empty (`texcache::queue_admits`), so each start makes at least one missing copy and every texture gets its copy in time - the third atlas on the second start. `VIBE_TEX_CACHE_SYNC=1` makes the copy at once and the texture is then taken whole from it in the same run.
  - rock bake array 199 MB (BC5, 149 layers) and its half-size kits 57 MB - needed (the doubled 512 bakes noted in December are still there).
  - tree impostors' colour and second atlas 108 + 108 MB as RGBA8 - **colour fixed**: its BC7 copy missed the 35 dB bar by a decibel or two; a label with "impostor" has a 32 dB bar (`texfmt::kMinPsnrImpostor`; measured 33.5 dB): 108 -> 28 MB. Its label changed to "tree impostor colour" so an old RGBA8 `.keep` is not taken again. **The second atlas stays RGBA8 (108 MB), uploaded uncompressed**: it is not only normals - blue is the view's depth (`veg_leaf.glsl` moves the pixel by (b - 0.5) x 2R), alpha the leaf mark (`terrain_canopy.glsl` reads `.ba`); in BC7 (34.3 dB) the depth was 30 - 40 cm off and the mips' blocks bled across the 96 px tiles. (The textures total above, 2396 MB, was measured with that atlas in BC7: with it RGBA8, about 80 MB more.)
  - the plants' packed instance list 101 MB (`plant_gpu.cpp init_plant_gpu`, vertex + storage): every (species, level) bucket gets room for every plant of the species plus its GPU-placed room, at all three levels - **oversized** by up to three times, but shrinking it needs the cull shader to share the room between levels (or measured peaks per bucket); not done. (Round 3: sized from what the lists hold and grown on demand, 100.7 -> 11.9 MB - "Video memory, round 3".)
  - the face shapes' deltas 96.6 MB (`face_morph.cpp`, 6.3 M deltas of 16 bytes): needed data; half floats would halve it but change `face_morph.comp` - left to the people's owners. (2026-12-24: they stream, the ten nearest people - loading-and-streaming.md, "People and effects stream too".)
  - the batched parts' vertex arena 95.4 MB + index arena 24.4 MB (`mesh_part_cull.cpp arena_grow`) - **oversized, fixed**: it doubled (to 128 + 32 MB for 2.3 M vertices / 5.3 M indices in use); it now grows by a quarter or twice the need (`range_grow_capacity`, tests `[range_alloc]`). It is also a **duplicate**: the parts keep their own vertex and index buffers for their ray-tracing structures and the hit shaders. Drawing from those buffers instead needs the batched draw rebuilt; not done. (Round 3: the vertices are read from the parts' own buffers, the vertex copy is gone.)
  - the part impostor atlas 85 MB (RGBA16F, 2 layers, 4 mips) + 43 MB: drawn into at run time, no block format; needed.
  - the two terrain height maps 66 MB each (R32F 4097 x 4097: the delta from the baseline, and the full heights). The delta as half floats was measured (`VIBE_LOG_VRAM` logs it): 297 841 texels not zero, largest 17.3 m, error worst 7.8 mm, mean 0.24 mm. **Not done**: rounding down by up to 8 mm puts the drawn ground under its ray-tracing base in places - the cause of the "black stains" of November - and the terrain shaders are at the compiler's limit.
  - the sky panorama 64 MB (RGBA16F) - needed.
  - the sun shadow map 64 MB and the small casters' maps 80 MB - **halved**: D16 instead of D32 (`engine/shadow_map_format.h`, tests `[shadow][format]`: each map's worst 16-bit error against the smallest bias its readers subtract - the sun map 1.5 cm against 5 cm, the 120 m clutter layers under a millimetre, the torch's and the lamps' maps over their reach). Pictures with `VIBE_SHADOW_D32=1` and without at two close views: mean difference 0.6 levels (the person's idle pose), no acne, no shadow come loose. `VIBE_SHADOW_D32=1`: the old maps.
- **Mesh parts' ray-tracing structures compacted** (`render/part_blas.cpp`, `state/part_blas.h`, rule `engine/part_blas_rule.h`, tests `[part_blas]`): the castle's, the places' and the packages' parts (not cars). The build allows compaction and writes each structure's compacted size into a query in the same command buffer; some frames later a copy of that size is made (a few dozen a frame, its own submit), the table maps the structure's number (`CastleMeshGpu::blas_id`) to the copy, the table's generation changes - it is in the TLAS signature, so the TLAS is built again with the copy - and the original is freed `kFrameOverlap + 6` frames later. Records are copied whole, so the number travels with them; `partblas::addr` / `pending` / `destroy` are the only readers of the structure fields of such a part. Kept only when a quarter and 8 KB come back; structures under 16 KB are not asked. Measured: 974 structures 114.8 -> 46.8 MiB at the meadow, 499 structures 93.4 -> 38.0 MiB in the forest; acceleration structures 324 -> 269 MB. `VIBE_NO_BLAS_COMPACT=1`: as built. Cars stayed as built: a dented car's structure is built again in place (`car_damage.cpp`) and a car takes its kind's structure field by field. (Round 3: the kinds' shared structures are compacted, their number copied with the fields; a dented car's own copies stay as built.)
- **Screen-sized targets** (1280 x 720, render extent up to the display size with dynamic resolution): the glossy reflection filter 3 x RGBA32UI (15 MB each, `refl_denoise.cpp`), the lamps' filter 1 x RGBA32UI + 2 x RGBA16F, the terrain hit picture RGBA32F (15 MB, written by `terrain_raymarch.frag`), six light-visibility RGBA16F histories (7.5 MB each) and two at half size, SVGF 2 x RGBA16F, TAA / upscaler targets 5 x RGBA16F + A2B10G10R10 + RG16F + RGBA8 + 2 x R16F, SSDM RGBA16F x2 + RGBA8 + R32UI, post 1 x RGBA16F, depth D32 x3 (depth, low-resolution terrain depth, water grid). Summed from the report: about 270 MB at 1280 x 720 (the run reached render scale 1.0 by dynamic resolution, so render- and display-sized are the same there); at 3440 x 1440 a render-sized target at the 0.77 floor (2649 x 1109) has 3.2 times the pixels and a display-sized one 5.4 times: 0.9 - 1.5 GB in all. No exact shrink was found within this package: the RGBA32UI records are bit-packed by `deferred_lighting.frag` and the terrain hit picture is written by the terrain shader, which is at the compiler's limit. Left as they are.
- **Not changed**: vertex format and index width (out of scope).

## Video memory, round 3 (2026-12-20, rmem3)

The items round 2 left open. Measured on the RTX 4080 at the forest view (139, 30, -3) with `VIBE_LOG_VRAM=6800`, the owner's settings with a fixed render scale of 0.5 (`auto_fps = 0`), no NPCs (`VIBE_NO_NPC=1`, so the before and after runs show the same scene), the same exe built without and with the change:

| | 1280 x 720 before | after | 3440 x 1440 before | after |
|---|---|---|---|---|
| geometry (vertex / index / AS input) | 879.0 MB | 729.1 MB | 920.2 MB | 736.0 MB |
| acceleration structures | 258.7 MB | 225.0 MB | 258.7 MB | 225.0 MB |
| render targets | 239.3 MB | 239.3 MB | 399.0 MB | 399.0 MB |
| storage images | 492.3 MB | 492.3 MB | 697.9 MB | 697.9 MB |
| engine allocations in all | 4312 MB | 4130 MB | 4808 MB | 4592 MB |

(Textures are left out: they depend on which packed copies the texture cache has, not on this change.) GPU pass sums at 1280 x 720, before -> after: meadow 5.14 -> 5.16 ms, forest 6.72 -> 6.77, coast 4.86 -> 4.81, high flight 6.54 -> 6.57; the passes the change touches (`cull_plants`, `w_castle`, `d_solid`) the same within 0.05 ms. At 3440 x 1440 the sums move by up to 1.7 ms both ways between runs of the same exe; the touched passes agree within that noise. Pictures `build/trshot/rmem3_forest_*`, `rmem3_coast_*` (before / after).

- **The plants' packed lists** (`plant_gpu.cpp`, rule `engine/plant_lists.h`, layout `shaders/plant_lists.glsl`, tests `[plant_lists]`): 100.7 -> 11.9 MB. Every (species, level) list had room for its worst case (every plant of the species plus the GPU-placed room) at all three levels. Measured over the five test views the lists held at most 3 473 / 2 947 / 4 540 records by level, against 1.04 M / 1.04 M / 1.22 M of room. A list now starts with a tenth of its worst case (at least 1 024 records). The cull shaders write each list's room after its command (`PL_CAP0`) and count the records that did not fit (`PL_MISS0`, `pl_full` in `plant_cull.comp` and the four writers of `tuft_place.comp`). Before this nothing could overflow `plant_cull.comp`, and `tuft_place.comp` only checked its kind's own room. The command buffer comes back every 30 frames; a list with misses grows to its need plus a quarter, at least by half, never past its worst case. The packed buffer is then made again (`[plants] packed lists: ... X -> Y MB`; since 2026-12-29 without a wait and before a list is full: "What stuttered in a drive" below). No view grew a list. `VIBE_PLANT_LISTS_FULL=1`: every list at its worst case, as before. `VIBE_LOG_PLANT_LISTS=1`: peaks against room by level every 600 frames, and the twelve fullest lists.
- **The batched parts' vertex copy is gone** (`mesh_part_cull.cpp`, `state/mesh_part_cull.h`, `shaders/part_batch.glsl`, `cube.vert`): 61 MB at 1280 x 720 (2.0 M vertices of room), 95 MB at 3440 x 1440 (3.1 M). The batched draw still needs one index buffer for its `vkCmdDrawIndexedIndirectCount`, so the index lists are still copied (the arena, 20 - 24 MB). The vertices are not copied: each part's record carries its own vertex buffer's device address (`PartInst::verts`, 208 -> 224 bytes), the draw's vertex offset is 0, and `cube_batch.vert` reads `gl_VertexIndex`'s vertex from that buffer (`part_batch_vertex`, 8 floats). The batched pipelines have no vertex input. Every part's vertex buffer already had `SHADER_DEVICE_ADDRESS` usage for its ray-tracing structure (`create_mesh_from_data`, `car_damage.cpp`). Indexed draws keep the post-transform cache. A part's buffers are freed through the parts' grave (`destroy_mesh_parts`, after the frames in flight), the rule the one-by-one draws already relied on.
- **The cars' shared ray-tracing structures are compacted** (`jeep.cpp` `upload_vehicle_parts` and the model load, `car_damage.cpp`): acceleration structures 258.7 -> 225.0 MB. In a scene with traffic (the same run with NPCs) the cars' kinds held 67.6 MB of structures as built, over the 30 MB bar, so they are now built with `compact = true`. The two places that copy a kind's structure field by field now copy its `blas_id` too (`resolve_vehicle_part`, `use_car_geometry`). A dented car's own sets get `blas_id = 0` (`car_mesh_write`): they are built again in place at every dent and stay as built. Measured with traffic: 778 of the kinds' structures compacted, 8.9 MB left as built (small ones not worth asking). The report line `[vram-report]   cars' ray-tracing structures: ...` gives the split.
- **Screen-sized targets at 3440 x 1440: nothing shrunk.** With the owner's settings (DLSS, scale 0.5) the render extent is 1720 x 711, so the screen-sized targets total about 420 MB, not the 0.9 - 1.5 GB estimated at the FSR floor of 0.77. Of that, the display-sized DLSS output and post target are 40 MB each; the glossy reflection records and history are 3 x 20 MB RGBA32UI; the terrain hit picture is 20 MB RGBA32F; the lamps' filter is 20 + 2 x 10 MB; the light-visibility histories are 6 x 10 MB plus the half-size ones; G-buffer, TAA and SSDM targets are 10 MB each. Checked for an exact shrink and not done:
  - Glossy reflection: the history is rgb + frame count as halves plus the view depth as a float. That is 96 bits and must be kept (no previous depth picture exists to recompute it from). The record is 7 halves (112 bits). Neither fits 64 bits. All three are alive in the same part of the frame, so they cannot be aliased.
  - Terrain hit picture: its RGBA32F channels carry distances and the water's shading. A smaller format is not exact, and the shader is at the compiler's limit.
  - The built-in TAA's two histories (2 x 10 MB here, 2 x 23 MB at scale 0.77) are never drawn on the DLSS / FSR paths. Freeing them would mean making them again, with their descriptor sets, bloom and TAAU, whenever the upscaler changes while playing. That is too much for 20 MB.
  - SVGF's two images are the forward GI history, used with `svgf_enabled = 0` too.

## Tree ray shapes in video memory

`nature/vegetation.cpp build_veg_blas` keeps the trees', bushes' and rocks' ray-tracing structures in two banks over the one vertex and index buffer. `vk_engine/state/veg_blas_bank.h` tells the TLAS build what state they are in.

- **The first bank is compacted.** Each archetype has four shapes (70 archetypes: 280 structures, about 1.3 M triangles). The driver sizes a structure for the worst case, so every build also writes its compacted size, and after the last build each structure that came out smaller is copied into one of its real size (`VK_COPY_ACCELERATION_STRUCTURE_MODE_COMPACT_KHR`) and the original is freed. This happens at start-up, before the first TLAS, so nothing can refer to an original. The log line `[veg] tree ray shapes: N structures, X MiB as built, Y MiB kept after compaction` gives the saving on that card and driver.
- **The winter bank exists only while the season can show it.** The broadleaves' bare-branch shapes (17.85 MiB as built) used to be made at start-up and held all year. `vegrt::winter_bank_wanted` (`engine/veg_rt_slots.h`, tested in `tests/test_veg_rt_slots.cpp`) asks for them when the winter weight reaches 0.30, before trees turn bare at 0.50, and gives them back under 0.20. The gap stops a hovering season from building and freeing them repeatedly.
- **Building it does not wait.** All winter builds go into one command buffer with one scratch buffer (`gpu_async_submit`, as the mesh parts do). Until its fence has signalled, `vegbank::winter_state()` is 1 and `rt.cpp` leaves a bare tree's slot empty, so a tree may cast no traced shadow for a few frames if winter is switched on at once from the settings. The bank's state is part of the TLAS change signature, so the structure is built again when the bank comes, becomes traceable or goes.
- **Giving it back waits for the frames in flight.** The structures go to a grave list and are freed once `kFrameOverlap + 2` frames have passed and their build is over, the rule the mesh parts' grave uses.

The mesh parts' structures are compacted too since 2026-12-20 (the places', the castle's and the packages' parts, and since round 3 the cars' shared kinds - see "Video memory, December 2026" and "Video memory, round 3"). The damaged cars' own structures are not: a dented car's structure is built again in place (`car_damage.cpp car_mesh_write`, which gives them number 0); a car takes its kind's structure field by field, its `blas_id` with it (`use_car_geometry`, `jeep.cpp resolve_vehicle_part`).

## Video memory and RAM, and loading stalls (2026-12-05)

The owner: "Make the game memory efficient. I noticed some serious slowdowns when loading assets during the game." Measured with `[hitch]` lines (CPU sections over 8 ms) and `VIBE_LOG_FRAME_TIMES=1` on a coast-road dolly at 61 m/s (`VIBE_TEST_JEEP`, `VIBE_NO_NPC=1`) and the station / office views.
- **[2026-12-05] The 0.1 - 1.9 s frames "in the player's pose"** (`engine/region_tile.cpp`, tests `[region][hitch]`): the loaded ground was an `std::atomic<std::shared_ptr<const ActiveSet>>`. MSVC makes that a spin lock with wait-on-address: every `region::ground_delta` (each `sample_terrain_height`, thousands a frame from the horizon bake, loaders, the pose code) took it, and a background reader preempted while holding it stalled the frame thread for as long as Windows let the low-priority thread sleep (worst seen 1.94 s, beside `+horizon-job 1955 ms`). Now readers load a plain `std::atomic<const ActiveSet*>` (no lock); `set_active` swaps under a mutex and keeps the old set alive 30 s (`retired_sets()`), longer than any read. Rule: **no `std::atomic<std::shared_ptr>` on a path a worker and the frame thread both read** - a raw pointer plus a retire list. The cause was not in the animation code.
- **[2026-12-05] Coast-road objects on a worker** (`places/highway_furniture.cpp` `hw_build_async`): a chunk's posts, signs and barriers (and their LODs, `build_mesh_lods_cached`) are built on a streaming job; the frame thread only commits the result (`+hw-commit`) when the chart and the break session are still the ones it was built for. The builders read `prop_break::session_read()` - a snapshot copy handed to the worker through `t_session_view` (the session itself is main-thread only). `VIBE_HW_SYNC=1`: the old synchronous path (A/B). Dolly, 4101 frames: worst frame 179.5 -> 40.6 ms, 1 % worst 42.6 -> 30.2 ms, frames over 50 ms 24 -> 0, `hw-objects` up to 12.0 -> 0.7 ms; 41 chunks built both ways.
- **[2026-12-05] Tyre walls put on the ground on a worker** (`places/tyre_walls.cpp`): when the region tiles changed, 516 stacks x 7 ground samples and a physics box removed and added one by one ran on the frame thread (10 - 12 ms frames when driving into new country). The samples are a streaming job (`SeatAsk` / `SeatResult`), the moves applied when it is done (`+tyre-seat`), new boxes in one `add_static_boxes` batch. Coast drive at 35 m/s: no tyre frames left; `hw-objects` at most 0.5 ms.
- **[2026-12-05] `jeep_tick` timed by step** (`+jeep-cars`, `+jeep-spawn`, `+jeep-feed`, `+jeep-patch-wait`, `+jeep-obst`) so the 30 - 100 ms `up-jeep` frames seen while driving can be named.
- **[2026-12-05] The height of a normal map in its own texture** (`vk_engine/nheight.h`, `shaders/nm_height.glsl`, `texfmt::split_normal_height`, tests `[texformat]`): the start-up surfaces (office / station / rooms / jeep `office/normal` sets, `rocket/normal`, `shop/normal`, timber) kept their height in the normal map's alpha - four unrelated channels, so many stayed RGBA8 (4 bytes a texel). Now the normal goes up opaque (the cook makes it BC5) and the height as a grey picture labelled `<folder>/relief` (BC4) in scene-set binding 74 (one per texture slot, a white texel for the others). Shaders read `nm_height(slot, normal.a, uv)` = min(alpha, binding 74's texel): a split slot's normal has alpha 1, an unsplit slot's height texel is 1, so no shader needs to know which slots are split. The only reader of those heights is `ssdm_height.frag`; the other `.a` reads are terrain / data slots. The heights are streamed with their normal map (`tex_stream_gpu.cpp` kind 3, wanted where the normal map is). **Label rule**: not "height" - that label asks 46 dB, which BC4 misses on these drawn bricks and boards (39 - 45 dB) and left them RGBA8 at full size; `relief` gets the normal map's 35 dB, what the alpha had in the BC7 copies. A map whose combined copy already passed BC7 (1 byte) now costs 1.5 (BC5 + BC4) but its normal is far better (BC5); one that stayed RGBA8 goes 4 -> 1.5. Same build, station view (`VIBE_NO_HEIGHT_SPLIT=1` against the default): textures 1764.5 -> 1747.6 MB, the streamed set whole 922 -> 869 MB, first view 583 -> 553 MB. Pictures: station brick wall mean difference 0.5 levels (0.01 % of pixels over 16), office front 1.1 levels (people walk). No release re-cook needed: these textures are made at start-up and cooked into the player's cache (new pixel hashes, so old copies are never misread). `VIBE_NO_HEIGHT_SPLIT=1`: the old single map.
- **[2027-01-01] The loose rocks' records: written once, never read back** (`render/mesh_part_cull.cpp`, the object fields' loop; timers `+pc-obj-see`, `+pc-obj-fill`): each object's record was made in place in the card's memory (sequential write, uncached) and read from it again for `rock(I)` and `flags |=` - 2.8 us an object. On the coast drive (1600 objects a frame) `+part-cull` 4.98 -> under 0.5 ms of the frame thread; the picture is the same. **Rule: build a record in a local and assign it whole; never read or `|=` through a mapped pointer made with HOST_ACCESS_SEQUENTIAL_WRITE.** To look for the next one: `VIBE_LOG_CPU_STALL=0.1` lists every section of every frame.
- **[2027-01-01] The ground's photo scans: height and roughness out of the alphas** (`places/world_textures.cpp load_terrain_pbr_overrides`, `shaders/nm_height.glsl nm_ground*`, tests `[texformat]`): the 18 ground sets kept their height in the normal map's alpha, the water bed's four their roughness in the colour's alpha - so they stayed RGBA8, 4 bytes a texel. Now: normal BC5, height BC4 (binding 74), for the bed sets height + roughness together as one BC5. **The ground's slots are read from binding 74 alone** (`nm_ground_h(slot, uv, lod)`: one fetch of a small texture where only a height is wanted - the marches through cobbles and soil; `nm_ground` / `nm_ground_grad`: normal + height) - a new read of a ground slot's `.a` gets 1. A set whose files are missing has a flat height. *Labels*: `_pair` (new, `texfmt::label_says_pair`) = two channels kept as they are; the ground reads a normal's x and y alone, and its scans are shorter than 1 (grass 0.74 on average): under `_normal` the cook divides by the length and the relief comes out steeper. Sets that meshes wear (roof, cobbles, bark, the lane's wall: `unit`) go in as `_normal`. *Also gone from a normal start*: the mesh terrain's rocky ground (30 MB; `load_mesh_terrain_textures`, when that renderer is first drawn) and the drawn grass set (decoded and multiplied at every start, then replaced by Grass004; `assets/stylized_grass` is read by nothing now and no longer ships). Measured: video memory in engine allocations 4439 -> 4266 MB; frame time the same at five views (field 13.42 / 13.35 ms, castle yard 10.93 / 11.02, highway 9.63 / 9.58, brook 17.54 / 17.54); pictures the same but for the exact line where two layers meet by height. Left in RGBA8: Moss001's colour (5.6 MB, misses BC7's bar).
- **[2026-12-05] Taking a car: its first ground patch by all workers** (`jeep.cpp jeep_feed_world`): the first patch (128 x 128 samples of the 9-octave ground, pads, decks) was made by one worker and waited for at once - an 84 ms frame (`+jeep-patch-wait` 74 ms) when a car was taken (`VIBE_TEST_ENTER=car,700,0.8,900`). Now `jobs::parallel_for` by rows: 18.7 ms, worst frame 26.5 ms, no frame over 50 ms. Later patches stay one background job. Left: start it while the player walks to the door (it would need a wait if he is faster than the job).
- **[2026-12-05] The sky panorama in half floats** (`engine/skybox.cpp`): the 4096 x 2048 EXR sky went up as RGBA32F - 128 MB, the second-largest texture, unnamed in the report. Now RGBA16F (64 MB), named "sky panorama (RGBA16F)": a half's 11-bit mantissa is finer than the RGBE files these skies come from, and its 65504 ceiling is above the sun disc's brightest texel (31774; clamped there). Only sampled, so no reader cares about the format.
- **[2026-12-05] What the video memory holds, by size (station view, 1280 x 720; the resolution audit)** - textures 1748 MB, geometry 796, storage images 451, AS 356, render targets 353, storage buffers 307. The biggest single textures and what could shrink them (not done unless said):
  - rock bake array 387 MB (BC5; some kits' 512 bakes are doubled to 1024 - a smaller array for them is free memory, noted 2026-12-01) - since then 107 + 99 MB, nothing is doubled any more (2027-01-01);
  - the ground's scan sets at 2048 a side in RGBA8 with the height in the alpha (~12 x 21.3 MB) - done 2027-01-01, below;
  - two R32F terrain heightmaps 4097 x 4097 (64 MB each, unnamed): binding 8 holds the DELTA from the baseline, binding 17 the full heights with the regions over home - one could be derived from the other, or the delta kept as R16F;
  - tree impostors' colour 108 MB (RGBA8: alpha coverage, 34.2 dB in BC7), part impostor atlas 85 + 43 MB (an RGBA16F layer);
  - the sky (done, above). The office / station / shop sets at 4096 are streamed by need and cost only what is near.
- **[2026-12-05] A sign or lamp knocked down: no 35 - 83 ms frame** (`places/highway_furniture.cpp` `hw_chunk_remake`, `g_hw_relod`): when a car took down a roadside thing its chunk was made again on the frame thread (`roadside_break.cpp` `R.remake`), and `make_mesh_part` simplified every mesh for its levels of detail - a new mesh, so the LOD cache missed. Sign cells are drawn whole (`lod_levels = 0`), so their levels were made and thrown away: they are no longer made at all (worker or frame thread). A stretch chunk (lamps, reflectors) made again after a break goes up at once without levels (the car is beside it) and is queued; when the worker is free it makes that chunk again with its levels and that one takes its place (dropped and queued again if the world moved on meanwhile). A stash is only left where `make_mesh_part` will take it (its own test: not swaying, not glass, `VIBE_NO_MESH_LOD` unset) - a stash nobody takes could match a later mesh at the same address. `hw_objects_poll` is timed by step (`+hw-break`, `+hw-free`, `+hw-stations`, `+hw-lane-make`, `+hw-signs-make`, `+hw-remake-build`, `+hw-remake-parts`, `+hw-remake-blas`). Found on a 10-minute drive (`VIBE_TEST_DRIVE=line:0:2000:12000:40/0:12000:2000:40` - the second leg without `line:`): the car left the road at the turn and snapped a sign.
- **[2026-12-05] Memory over that drive** (`VIBE_LOG_MEM=1800`, 60 000 frames, ~10 km then a crawl): video memory 5.07 - 5.33 GB (engine 3.89 - 4.30 GB), RAM in use 2.55 - 3.74 GB, committed 8.0 - 9.3 GB - it rises in new country and comes back down (2550 MB in use at the end against 3153 MB at frame 1800): no leak seen.
- **[2026-12-05] The `+npc-quarry` 210 ms / `+npc-works` 40 ms frames under `+pose-npc`** (`npc/quarry.cpp`, `npc/works.cpp`, `levels/city/code/quarry.cpp`, `people/works_world.cpp`): both sims put their lorries and people on the ground through `sample_terrain_height` -> `region::ground_delta` - the lock of the first bullet above. The only logs with those frames are from before that fix (15:12, forest test); in the 34 test runs since, the worst `+npc-quarry` frame is 6.9 ms and `+npc-works` 0.08 ms (1140 runs before the fix: 11 with one of them over 10 ms). Left in so the next one is named, not guessed: each quarry lorry step and each works team / tow step is timed, and one over 2 ms is logged with its lorry, phase and place (`[quarry] slow step: ...`, `[works] slow step: ...`); sub-scopes `+q-step`, `+q-sound-dust`, `+wk-scan`, `+wk-lanes`, `+wk-step`, `+wk-ground`. One real unbounded loop was found on the way: a quarry lorry held over 60 s looked for room along its whole drive in 4 m steps every frame - now at most 800 m ahead, and when nothing is free it looks again in 5 s.
- **[2026-12-05] Stalls while travelling: the leftovers, measured again** (agent "stall2"; `VIBE_LOG_CPU_STALL=<ms>`, `build/trshot/stall2_move.sh`): the `tlas` 33 - 60 ms, `+terrain-patches` 59 ms, `+uk-horizon` 60 ms and `shoreside` 90 ms frames of the earlier lists came from runs before the region-ground lock fix and the coast-road objects on a worker (above), or from `VIBE_HW_SYNC=1` (the old way on purpose). On the coast-road dolly (60 m/s, 4 400 frames) no `tlas`, `+terrain-patches` or `+uk-horizon` section reached 8 ms any more. What was still there, and what each became, below. New hook `VIBE_LOG_CPU_STALL=<ms>` (`engine/cpu_prof.cpp`): a frame is listed when one frame-thread section takes that long, whatever the whole frame took - with the GPU shared with another program every frame is slow and the hitch rule no longer picks out the frame thread's own stalls (waits for the GPU or the screen and workers' `...-job` sections do not count).
- **[2026-12-05] `tlas` named by step** (`render/rt.cpp`, `render/frame.cpp`): `+tlas-body` (the soldiers' BLAS), `+tlas-vegpick`, `+tlas-bake`, `+tlas-veg`, `+tlas-parts` (mesh parts: also the places stream, which runs in the first `mesh_parts_now()` of a frame, `+parts-list`), `+tlas-cmd`, `+tlas-submit`. The sun horizon bake: `+hz-take`, `+hz-start` (`render/sun_horizon.cpp`).
- **[2026-12-05] Places stream: a time budget next to the triangle budget** (`places/castle_mesh.cpp` `PlaceStreamState::tick`, `state/place_stream.h` `kFrameMs`, `engine/frame_budget.h`, tests `[stall][budget]`): 60 000 triangles a frame was 30 - 60 ms when they were many small parts (each part is allocations and an upload submit more than its triangles). Now also at most 2 ms a frame (`+place-load`), the first part always so it never stops; a place given back is freed 16 parts at a time within 1 ms a frame (`+place-free`), not all in the 12th frame after. `VIBE_PLACE_NO_TIME_BUDGET=1`: triangles only, as before.
- **[2026-12-05] Shoreside's levels of detail on its worker** (`places/residential.cpp` `r_make_lods`): the houses' and rooms' items were read on a worker but `make_mesh_part` made their LODs (`build_mesh_lods_cached`) on the frame thread - 5 - 8 ms frames for ~10 frames while it came in (`+resi-build`). Now the worker makes them and hands them over with `stash_mesh_lods`; the frame thread builds at most 6 items and 2 ms a frame (`+resi-build`, `+resi-rooms`), frees in `+resi-free`. `VIBE_RESI_FRAME_LODS=1`: the old way.
- **[2026-12-05] Patch terrain node boxes on a worker, asked for ahead** (`terrain/terrain_patches.cpp`, `engine/terrain_patch_nodes.h`, `state/terrain_patches.h`, tests `[stall][terrain_patch]`): a quadtree node's height box (5 x 5 ground samples, the 9-octave ground away from home) was sampled on the frame thread the first time the walk looked at it - after a near-chart shift (every 3.6 km) that was every node in view at once. Now a frame samples for at most 1 ms (top nodes always); a node not yet sampled borrows its parent's box (it holds the child's ground: tested) and is asked for; a worker samples up to 512 asked nodes nearest the eye a job. Every other frame the tree is also walked from where the camera will be in 2 s (speed-scaled, at most 700 m, no frustum test) to ask for nodes before they are seen. A pick over 8 ms logs `[terrain-patches] slow pick`. `VIBE_TP_SYNC_BOUNDS=1`: the old way.
- **[2026-12-05] A car's first ground patch begun while the player walks to it** (`jeep.cpp` `JeepState::prefetch_patch`, `patch_start` / `patch_rows`): on foot, every 8th frame, the nearest posed car within reach gets its first patch made on a background job; taking the car uses it when the centre, region revision, line and pads still match (else it is made as before by all workers). `VIBE_NO_PATCH_PREFETCH=1`: off.
- **[2026-12-05] A crater's grass rules copied in the frame, not with a blocking submit** (`nature/plant_gpu.cpp` `cull_plants`, `+pl-upload`; `render/frame.cpp` `+vc-*` name the cull step's parts): each bomb that fell changed the tuft rules picture (`craters.cpp` `++tuft_cap_gen`) and `upload_tuft_ground` sent the 4 MB again with `one_time_submit` - a 10 - 13 ms frame (`+veg-cull`) every time, seen twice on the low flight past the airfield. Now the copy is recorded in the frame's own command buffer before the placement reads it, the staging buffer freed when the slot has cycled (`retire_buffer`). `VIBE_TUFT_SYNC_UPLOAD=1`: the blocking upload, as before.
- **[2026-12-05] Before / after on the same runs** (`build/trshot/stall2_move.sh`, 1280 x 720, FSR3 without RR; old way = `VIBE_TP_SYNC_BOUNDS=1 VIBE_RESI_FRAME_LODS=1 VIBE_NO_PATCH_PREFETCH=1 VIBE_PLACE_NO_TIME_BUDGET=1`; frame-thread sections over 4 ms counted from frame 300): coast road A (60 m/s, 4 400 frames) mean 15.15 -> 15.05 ms, 1 % 28.45 -> 28.45, worst 61.2 -> 44.7, over 50 ms 1 -> 0, `shoreside` 5 frames up to 7.7 ms -> 1 frame 5.7; new country B in a near chart (60 m/s, 2 600 frames) worst 22.5 -> 24.1 (GPU), `+terrain-patches` 1 x 5.6 ms -> none; low flight C (80 m/s, 40 m up) `tlas` 5 frames up to 6.4 ms -> 1 x 4.0, `+place-load` 2 -> 0. The whole-frame numbers are the GPU's (another program shared it in some runs); the frame thread's own stalls over 8 ms are gone from all three except one-offs named in the report (`+glass` 8 - 10 ms when a pane breaks, `rec-light` 35 - 46 ms once, bird clips `+env-clips` 4.5 ms read on the frame thread).

## The engine round (2026-12-07): places from the formula to unload, places as packages, far stand-ins, the flight's bake, shared cars

The owner: (1) "make sure our large world engine is having this algorithmic procedural render correct ... custom sectors ...
objects are efficiently loaded, have levels of detail, grouping etc. ... review it. improve where needed." (2) "make sure
our custom non-procedural stuff can be loaded in the future from external resources, so we can have a massive world. also
make sure that distant objects are grouped, lod." (3) "do another round to improve fps. look at stuff that we forgot to
implement." (agent "engine"; patches engine_a .. engine_c.)

### 1. The path of a place, reviewed

From the formula to the place and back out, in the order the code runs:

| step | where | what was found |
|---|---|---|
| the formula's ground, woods, water | `world_map.glsl` / `terrain.cpp world_ground_height` | one function on both sides; nothing to change |
| a place's outline, claims, ground shapes | `levels/city/world/home.places` -> `places::home()` (`world_places.h`); the shader's copy `fill_gpu_grid` -> `wm_stamps` (a storage buffer: the shapes by cell round the camera) | read now through the resource layer, with every place package's blocks after home's (one parse). The CPU (`Registry::ground`, a grid) and the shader (the cell under the point: every shape within 26 km of the camera) agree; "Step H" below |
| stored ground (height tiles, sectors) | `region_tile.h`, `regions.cpp` | edges fade toward tiles that are not loaded, no step anywhere (tests walk every border); unchanged |
| a place's model | the places stream (`state/place_stream.h`): every mesh of `world_.meshes` whose middle lies in a registered outline - far version at start (coarsest level within 0.45 m), whole within 420 m, given back beyond 560 m | sound. Overlapping outlines: the SMALLEST that holds a part's middle takes it (a paving rect inside its place is a stream of its own - harmless). Outside home's chart every place is given back (the distance is taken as infinite), as its content is home's |
| ... or a loader of its own | airfield, quarry, works depot (`*_poll`), power station, Shoreside | **found: beyond its reach such a place was NOTHING** - the airfield's hangars, the quarry's plant, the depot's sheds were gone from the land seen from the air or across a valley (the power station and Shoreside have far models of their own). Fixed by rule: far stand-ins (section 3) |
| colliders | `world_.aabbs` (static cells) for the level's places; `airfield_colliders` / `quarry_colliders` / `works_colliders` / `resi_colliders` for the loaders' | **found: a BUG of the rule "collision before the picture"**: the loaders' boxes were given only while their MODEL was in. A car set down by the travel menu stood in the airfield's hangar for the second its model takes; the NPC systems that take colliders (the medics' and the guards' paths, `medic_world.cpp`, `security_world.cpp`) had no airfield or quarry while the player was far, other ones when he came near. Fixed: the boxes are given from start-up (they are read from the sidecar then); only a model found missing (a broken install) takes them away |
| lamps, roofs, walks | the level's lists; `cover::home()` | not streamed, as before; the loaders' lamps still follow their model (nothing to light from beyond its reach) |
| people | added sites of the NPC world (`*.nav`) | `npc::kMaxAgents` (330) sizes the network's tables: see the limits |
| unload | `give_back` (12 frames later, ~1 ms a frame), the loaders' `retired` | sound |

### 2. Limits that block a much larger world: lifted, or the plan

- **`highway::kJnMax` 16 -> 32** (lifted): the power station's road had taken the last junction record. The shaders' loops
  (`road_field.glsl`, `terrain_rm_noise_road.glsl`) now STOP AT THE FIRST EMPTY RECORD (records are packed from 0, kind 0 =
  none), so a larger list costs nothing where it is not used; the scene block grows by 1 KB (`hw_jn[128]`). The next limit
  is the block's own size (a uniform block of 64 KB on the NVIDIA and AMD cards we test; 23 KB now).
- **The shader's ground shapes, 32 / 96** (LIFTED 2026-12-09, "Step H: ground shapes by cell" below): `wm_stamps` walked
  a list in the scene constants at EVERY evaluation of the ground's height, so the list's length was a cost per height,
  and with more near shapes than fit the farthest were drawn flat. The shapes are in a storage buffer now, found
  through two windows of cells round the camera: a height walks the shapes of ONE cell, whatever the level holds.
- **`npc::kMaxAgents` 330** (not lifted: a network protocol change, and the person / car view numbers of the commuters
  follow it). **Plan**: an agent's number = (its sector, its index there) - `sector::Id` of its home site - with the
  server replicating by interest (`sector::cover`, ARCHITECTURE "Regions" section 7); the renderer's per-number state keyed
  by that pair instead of an array of kMaxViews.
- **One site at a time** (`sites.cpp`, one chart a site): the place packages are the general form now (section 3). **Plan**:
  a site's `<id>.site` kinds turned into a package by a converter, packages placed by sector in any chart.
- **The loaders written per place in C++** (airfield, quarry, works depot, power station, beach, Shoreside, the station's
  detail): what in them is DATA - a materials table, a model, a sidecar - is what a package holds. **Plan, in order**: the
  beach (its loader is a table and a sidecar), the works depot, the quarry; what stays code is behaviour (gates, steam, the
  bar's music, the quarry's lorries), hooked to a place by its id.
- **Everything read at start-up** (0.45 s for home's level): the places stream needs every part's far version at start, so
  a package's model is read then too. **Plan** for a package far away: its far stand-in written into the package
  (`far <file>`, made by `far_model::build` when the package is made) and the model read only within the stream's reach.
- **A package that arrives while the game runs** (a server's): `places::home()` is parsed once. **Plan**: a registry that
  takes a package's blocks later (`Registry::parse` of the whole text again), then `regions_ground_changed`-style news to
  the bake, the woods and the grass of its box (the ground shapes change there).

### 3. Places as packages, read through one resource layer

**THE RESOURCE LAYER** (`engine/resource.h`; tests `[package]`): every file of the world by a name, never a path that
assumes where it lies - `asset:<path>` (shipped: `assets/`, or `../assets/` from a build folder, or the source tree), `cache:`
(made or fetched), `pkg:<id>/<path>` (a mounted package's folder, wherever it is), `file:` (as it is). `read` and
`read_async` (a streaming job: `jobs::Background`, set by the engine through `res::set_worker_wrap`); `fnv1a64` is the
checksum. **How a server plugs in**: `res::set_fetch(fn)` - `fn` is told the URI of a file that is wanted and not there,
once; it fetches the file (any transport) into `cache:places/<id>/...` and the next look finds it. Nothing in the engine
downloads.

**A PLACE PACKAGE** (`engine/place_package.h`; its format at the top): a folder with `place.pkg` - `vibe-place <format>`
(a newer format is refused), `id`, `version` (of two copies of an id the higher wins; a tie goes to the cache's), `places`
(its blocks of the level file: outline, claims, ground, `at`), `model` (groups `<zone>.<material>`, a zone `d<m>_` is fine
detail), `col` (box / light / shelter / deck lines), `material <name> <slot> <rgb> [tile] [glow]`, and `file <path> <bytes>
<fnv1a64>` for every file: a package with `file` lines is SEALED - a file missing or changed refuses it whole (a half-fetched
place is worse than none); without them it is a working copy. Found in `asset:places/*`, `cache:places/*` and the folders of
`VIBE_PLACE_PACKAGES=<folder>[;...]`.

**In the game**: `places::home()` appends each package's blocks to home's (`world_places.cpp`); `place_packages()`
(`vk_engine/places/place_packages.cpp`, after the beach) reads the models on workers through `pkg:`, dresses them by the
manifest's materials and hands them to the level's meshes - **from there nothing is the package's own: the places stream
makes the far version and the levels of detail and streams the parts, the far cards (`part_impostor.cpp`) group what is far
by 64 m cell** - and its sidecars to the level's colliders, the lanterns' list, the roofs and the walks (no grass on a walk).
It logs the natural ground round its `at` for its author.

**The existing places through it**: home's level file is read through `asset:` (with the packages after it); the loaders of
the airfield, the quarry, the works depot, the power station and the beach name their files through `asset:` (`res::where`:
the same paths as before). They are not packages yet (the plan above).

**The proof**: the demo pavilion, a sealed package OUTSIDE assets/ - `tests/data/place_pkg/pavilion/` (made by
`tools/place_pkg/make_demo.pl`: a slab, columns, a roof, a kiosk, benches as fine detail, a timber walk with a rail, three
lamps; its paving sunk under the slab) at (-1800, 44.4, 400) by the west road. The unit test loads it, checks its seal,
reads its model through `pkg:` and joins its blocks to home's level; `VIBE_PLACE_PACKAGES=tests/data/place_pkg` places it in
the game (`build/trshot/engine_pkg_near.png`: 12 parts, 13 colliders, 3 lamps, a roof, a walk; 4 of its parts stream with a
far version, the 8 boxes are whole - nothing coarser saves a third). `.gitattributes`: `tests/data/place_pkg/** -text`
(a checkout must not change a byte of a sealed package).

**Far stand-ins by the pipeline** (`engine/far_model.h`; tests `[farmodel]`): any model -> of every group the coarsest level
within `max_error` (0.001 x the distance it is shown from: under half a pixel), only the corners that level uses, MERGED BY
MATERIAL; fine detail, glass, what sways and what is under about a pixel across (0.0015 x the distance) left out. The
airfield, the quarry and the works depot make theirs on a worker at the first frame and draw it whenever the model itself is
not in (`*_parts`; their far cards follow from there): airfield 25 000 of 62 000 triangles in 30 parts, quarry 22 000 of
71 000 in 39, depot 15 600 of 66 500 in 43 (their groups were one a material already, so the merge does not shrink the count
there - it does for a model cut in zones). `build/trshot/engine_af_far2_old.png` / `_new.png`: from 1 100 m up, 3.4 km south
of the field - before, the base was not there at all. `VIBE_NO_FAR_STANDIN=1`: as before.

### 4. Frame time

- **The bake was thrown away by the camera's height** (the open item 1 of the 2026-12-07 LOD round). The height factor of
  the formula's detail distances (`rm_air_lod_k_`, 1 at 80 m over the water, 41 at 350 m) was hashed into the bake's
  signature in 11 steps; every step made all ten levels again, the ground worked out per pixel meanwhile. But the factor
  reaches the pictures only through the octave counts each level is made with (each level is made at ONE distance, t0 x
  2^level, and there the pixel's own limit usually rules): `engine/bake_octaves.h` works those counts out per level
  (whole octaves, and the far-normal switch; tests `[bakeoct]`), the hash no longer has the factor, and a level whose count
  moved is drawn again IN PLACE, a sixteenth of it a frame, while it is read (`terrain_bake.cpp`, after the fill;
  `okey_*` in `state/terrain_bake.h`). With the owner's distances only the three far levels' normal can change, and only
  below ~100 m over the water. `VIBE_BAKE_K_STEPS=1`: as before.
- **Standing cars of one model share their geometry** (the open item 2): `jeep_load`'s parts are kept by model, piece,
  group and a sample of their corners (`car_part_key`); a later car of the model takes the first one's buffers, levels and
  ray-tracing structure with its own paint (the part's fields). A dent makes the car's own copy (as it always did:
  `car_damage.cpp`, `create`). `VIBE_CARS_UNSHARED=1`: as before.

Measured (RTX 4080, 1280 x 720 at 1:1, the owner's path: DLSS without ray reconstruction, 14:00 - the bar at 22:00 -,
`VIBE_NO_NPC=1`, the owner's own game running beside; one run each; "before" = the same build with
`VIBE_BAKE_K_STEPS=1 VIBE_CARS_UNSHARED=1 VIBE_NO_FAR_STANDIN=1`; the frame-time line of frames 301 .. end, the GPU sum the
median of the per-pass lines; frame 2001 of every run is the video-memory report itself, ~100 ms, left out of "worst"):

| scene | before: mean / 1 % worst / over 16.7 ms / GPU sum | after |
|---|---|---|
| Shoreside street (1905, 2682) | 8.20 / 9.45 / 1 / 8.14 ms | 8.15 / 9.70 / 2 / 8.10 |
| the beach bar at night (2030, 2700, 22:00) | 8.10 / 9.45 / 1 / 8.00 | 8.16 / 9.60 / 2 / 8.07 |
| the service station (1662, 500) | 7.64 / 8.80 / 1 / 7.55 | 7.64 / 8.85 / 1 / 7.56 |
| the densest wood (-120, -95) | 16.81 / 18.65 / 1 089 / 16.68 | 16.77 / 18.60 / 1 062 / 16.67 |
| the power station from 2 km (1705, -1700) | 8.59 / 10.10 / 1 / 8.52 | 8.62 / 9.95 / 1 / 8.56 |
| **low flight down the coast**, 150 m over the ground, 60 m/s, 5 600 frames | 9.70 / 16.45 / 48 (hitches 136) | **9.43 / 13.45 / 2 (hitches 18)** |
| the same, a second pair with the bake's log | 9.83 / 16.90 / 62 (hitches 139); 19 changes of the inputs = 19 times all ten levels | 9.41 / 13.55 / 2 (hitches 16); 1 change (the start); 0 levels redrawn - above ~100 m over the water the far levels' octaves no longer change |
| **a climb from 110 to 430 m**, 50 m/s, 8 m/s up | 10.12 / 14.90 / 9 (hitches 44) | **10.14 / 13.70 / 1 (hitches 2)** |

The held views are the same within noise (as they should: neither change touches a still view's frame). The flight's
1 % worst frame goes from 16.5 to 13.5 ms and the frames over 16.7 ms from 48 - 62 to 2: those were the bake thrown away
by the camera's height (the ground worked out per pixel for ~40 frames, then all ten levels drawn again). One frame of
43.8 ms early in the second "after" flight (frame 509, the places streaming in at the start) is not the bake.

**Memory** (`VIBE_LOG_TLAS`, `VIBE_LOG_VRAM`; any view): the standing cars' geometry **168.8 -> 86.4 MB** (2 465 -> 1 158
meshes for the same 2 921 parts; the NPC pool's copies always shared); at the service station the engine's video memory
4 106 -> 3 991 MB (geometry 932 -> 856, acceleration structures 355 -> 316 MB). The batched draws' arena is keyed by the
buffers, so it holds each shared model once too. The far stand-ins add 30 + 39 + 43 small parts (63 000 triangles,
about 3 MB with their levels and ray-tracing structures).

**Looked at, measured or read, NOT changed** (within noise or not worth the code):
- *The batched draws' shared buffers never shrink* (up to 134 + 64 MB): they grow only when full and then let go what was not
  seen for 600 frames first; with the cars shared they fill more slowly. Shrinking means copying every live range into a
  new buffer while frames read the old one - not worth it for a buffer that is reused, not leaked.
- *The wood* (16.7 ms: `light_vis` 3.7, `deferred_lighting` 2.9, the trees 2.4): the three "Woods" rounds' subject; no
  new cause found here.
- *The ground shapes' list* (`fill_gpu` sorts the shapes by distance every frame): 30 shapes, microseconds - the plan in
  section 2 is for the GPU side, not this.
- *Occlusion of mesh parts*: there is (Hi-Z in `mesh_part_cull.comp`, the woods' `hiz_sphere_hidden`); levels of detail on
  every mesh part (`mesh_lod.h`); no missing LOD found on the places' models - the loaders' far side was the gap (section 3).


### 5. Rules

- **RULE: a collider never waits for a model.** Boxes are read with the place's sidecar at start-up and given whether the
  model is on the card or not (`*_colliders`); only a model found missing takes them away.
- **RULE: a new hand-made place is a package** (`engine/place_package.h`) unless it needs behaviour in code; its files are
  read through `res::` names, never `"assets/..."` paths.
- **RULE: nothing that depends on the camera's height goes into the bake's hash** - its effect on each level (the octave
  counts, `engine/bake_octaves.h`) is followed level by level and redrawn in place.
- **RULE: a second copy of a model shares the first one's GPU geometry** until it is changed (cars: `car_part_key`; the NPC
  pool always did).

## Frame time round, 2026-12-08 (agent "fps1"): where a frame goes per scene, the trees, two kinds of hitch

The owner: "Is our ground shader maybe too heavy? Or do we have other long fps issues?", then "can we also optimize leaves of
foliage, trees mainly?". The ground's ray march itself was handed to agent "gperf" in the middle of this round (its notes there);
this round measured the scenes, the trees, and fixed the long frames of the frame thread.

**How it was measured.** The owner played on the main PC (his game took 45 - 70 % of the GPU: every pass time there doubled at
random), so the numbers are from the second PC (garage430, RX 9070 XT, FSR 3 at the 0.77 floor = 986 x 554 drawn, 1280 x 720
window), the owner's own settings file copied (frame generation off), 14:00, held views of 3000 frames, the median of each pass
over the run's `gpu-passes` lines. Scenes (x y z yaw pitch): station 1640 42 548 -1.45 -0.03 (the service station, 806 NPC agents
of whom 537 people); beach 2030 26 2700 1.57 -0.08; forest 139.4 30 -3.2 0 -0.05; drive = the coast highway dolly from
1660 45 300 at 30 m/s 2.2 m over the ground (`VIBE_TEST_DOLLY=3.7,0,29.8 VIBE_TEST_DOLLY_GROUND=2.2`); airfield 1300 70 -480
-1.57; flying 300 m (100 300 400), 700 m (1600 700 600), 1.5 km (1600 1500 600); flymove = 85 m/s at 320 m
(`VIBE_TEST_DOLLY=60,0,-60` from 400 320 800).

| scene | GPU sum | the largest passes (ms) |
|---|---|---|
| station (people) | 7.70 | deferred lighting 2.43, light_vis 0.86, w_castle 0.60, terrain patches 0.45, sky fill 0.31, ground 0.27, terrain_hit 0.24 |
| beach | 6.47 | deferred lighting 1.82, light_vis 0.62, ground 0.58, sky fill 0.49, patches 0.39, terrain_hit 0.31 |
| forest | 12.43 | deferred lighting 2.76, **w_veg 2.53**, light_vis 1.99, w_scatter 0.77, ground 0.75, **d_veg 0.69**, patches 0.38 |
| drive 30 m/s | 8.67 | light_vis 1.18, w_veg 1.18, deferred 0.86, water 0.69, w_scatter 0.65, ground 0.49, terrain_hit 0.42 |
| airfield | 5.75 | deferred 1.00, w_castle 0.74, light_vis 0.63, patches 0.47, terrain_hit 0.38 |
| fly 300 m | 6.27 | **terrain_hit 1.98**, ground 0.85, sky fill 0.47, water 0.41, deferred 0.39 |
| fly 700 m | 6.13 | **terrain_hit 1.83**, ground 1.12, sky fill 0.43 |
| fly 1.5 km | 4.63 | terrain_hit 1.21, ground 0.87 |

- **The ground shader**: on the ground it is not the heavy part (hit + ground 0.5 - 1.2 ms of 6 - 12; the patch terrain and the baked
  ground texture took that cost away). From the air it is: hit + ground are 45 - 50 % of the frame at 300 - 700 m - the far march
  for every pixel (it starts at the top of the landscape's slab and ends in 14 halvings). That is gperf's item now.
- **The trees** (forest): trees 2.53 (colour) + 0.69 (depth pre-pass) of 12.4 ms. Both passes draw the same 2.8 - 2.9 M triangles
  (`VIBE_LOG_PRIMS`): the colour pass's extra ~1.8 ms is per pixel (the leaf material at depth EQUAL). Their culling, levels (nine
  index ranges with a triangle budget), occlusion and baked far cards are already in place (2026-12-07 "Levels of detail ..."). The
  sweep (`VIBE_PROF_SWEEP_ONLY=trees` / `light`) shows what is left is the owner's own picture settings: leaf cards solid for the
  rays (foliage_ray_mode 2) -2.39 ms (the settings file has 0, every leaf tested); tree detail 0.45 instead of the file's 1.5 -1.56 ms;
  late impostors and the draw distance under 0.05 ms. Nothing is free there.
  - *Tried and not kept: baked far cards for the wild bushes too* (they had none: under the card size a bush drew its coarsest
    mesh, the log's estimate said 1.8 M triangles for 4 500 bushes). Built (bake rows for bushes, kind 3 evergreen, a bush card at
    0.6 of a tree's size): the real count fell only 2.83 -> 2.67 M (colour) and 2.87 -> 2.71 M (pre-pass) - the far bushes were
    already small - and w_veg did not move outside the spread (4.33 / 4.21 with, 4.38 / 4.16 without, under load). Taken out:
    a fifth more atlas (4608 x 6144) and 0.4 s more bake for nothing measurable.
- **CPU**: the frame thread does 3 - 4 ms of its own; every scene waits for the GPU (`fence-wait`). Workers: `+horizon-job` 1.5 - 2 ms
  a frame on average and 30 - 50 ms when it runs, `+flags-job` 0.7 - 0.9: both off the frame thread.

**Fix 1 - the map's pictures were uploaded with the whole GPU drained** (`ui/ui_map.cpp map_upload / map_swap_in`,
`texture.h upload_texture_from_pixels_async`, `mesh.h gpu_async_adopt`). The minimap's detail layer (1 m a pixel round the player)
is baked again every 230 m: in flight every second or so, driving every few seconds. Its upload did `vkDeviceWaitIdle` for the old
picture and a queue wait for the new one: `imgui 8 - 15 ms` in the `[hitch]` lines (15 times in 40 s of the 85 m/s flight). Now the
new picture is uploaded without a wait (its own fence, tracked by the async-submit list), shown once the GPU has written it, and
the old one freed 8 frames later. A layer that has a picture on its way bakes nothing new. The `+ui-*` / `+map-*` scopes say which
part of the UI a long `imgui` frame is.

**Fix 2 - a roadside stretch made in one submit** (`mesh.h GpuAsyncBatch`, `castle_mesh.cpp build_mesh_part_blas`,
`highway_furniture.cpp hw_chunk_remake`, the place streamer's `+place-load`). Putting a coast-road stretch in (`+hw-commit`) cost
the frame thread 4 - 22 ms: each of its few hundred parts made a command pool, a command buffer, a fence and a `vkQueueSubmit` for
its vertex upload, and again (with its own scratch buffer) for its BLAS. Now: while a `GpuAsyncBatch` lives on the thread, every
`gpu_async_submit` for that queue is recorded into ONE command buffer (each followed by the same barrier as before, so a BLAS build
sees the vertices copied just before it) and submitted once, with one fence, when the batch ends; the parts' BLAS builds are one
`vkCmdBuildAccelerationStructuresKHR` per 64 with one scratch buffer (each build its own 256-byte-aligned slice). All the handles are
pending until that fence (the TLAS leaves them out until then, as before). Switches: `VIBE_ASYNC_NO_BATCH=1`, `VIBE_BLAS_PER_PART=1`.

**Measured** (second PC, old = origin/main's build, new = this round's, run in turn):

| run | | mean | 1 % worst | 0.1 % worst | hitches | worst frame | the frame thread's part |
|---|---|---|---|---|---|---|---|
| drive 30 m/s, 2400 frames | old (two runs) | 9.59 / 9.61 | 17.5 / 17.3 | 22.2 / 20.9 | 23 / 19 | 30.4 / 32.6 | `+hw-commit` 8.2 - 8.6 ms (max 18.4) 7 times, `imgui` 9.6 - 9.8 6 - 7 times |
| | new (two runs) | 9.53 / 9.71 | 16.7 / 17.2 | 18.6 / 19.7 | 9 / 8 | 18.9 / 21.1 | `+hw-commit` 0.5 ms, no `imgui` |
| flight 85 m/s at 320 m | old | 5.63 | 9.40 | 13.9 | 21 | 17.4 | `imgui` 8.4 ms 15 times |
| | new | 5.56 | 7.25 | 9.15 | 2 | 10.3 | none |

- *The main PC* (the owner's path, DLSS + Ray Reconstruction; one build, the old ways by `VIBE_ASYNC_NO_BATCH=1 VIBE_BLAS_PER_PART=1
  VIBE_MAP_UPLOAD_WAIT=1`; other copies of the game were running beside it, so the frame times are not clean - the scopes are):
  the map's upload `+map-upload` 8.4 - 9 ms a time (9 - 240 ms while another game used the GPU: the drain waits for it too) ->
  2 - 8 ms, mostly 2 - 3 (what is left is the staging buffer and the image being allocated on the frame thread).
- *Not settled*: one run of the new build on the second PC had a single 2.95 s frame inside the HUD (`+ui-hud`) right after a detail
  upload; that PC was shared with another session's test runs then (frames of 0.4 - 1.3 s in physics and present in the same runs)
  and it did not show again (four more flights here and there); the `+map-*` scopes are there to name it if it does.
- Scripts (outside the tree, the session's scratch): a batch runner for the second PC (cfgs + a .cmd, schtasks, logs back).

## What culling does and what is left in it (2026-12-23)

GPU milliseconds at 3440 x 1369, with the occlusion test and without (`VIBE_NO_HIZ=1`): castle 21.3 / 22.4, club 27.4 / 28.1, coast 24.5 / 24.4, forest 24.8 / 26.2, ridge 23.1 / 24.1.

- **In place**: a two-frame depth pyramid for plants, grass, stones and mesh parts; clusters for the large static meshes; terrain tiles; coarser levels. At the castle 3335 parts are tested, 614 drawn, 2721 found hidden; 0.36 of 5.4 million triangles are left.
- **Sun shadow casters** (culled by what receives their shadow: 3 to 10 times in the literature's city scenes): the whole pass costs 0.05 - 0.17 ms here, since most shadows are traced. Not worth it.
- **Small far objects left out of the ray scene**: 0.5 - 0.7 ms at best, nothing in most places. Tried, taken out again.
- **Visible leaves were what was left** (up to 4.3 ms). Their triangle budget went from 1 to 0.15 a pixel: forest 24.1 -> 23.0, second forest 23.3 -> 22.4, castle 21.6 -> 20.7.

## 2026-12-24: where the frame goes now, and what was changed

Measured at 3440 x 1369 with DLSS Performance and Ray Reconstruction (`VIBE_TEST_GPU_FULL=1`, nothing else on the card):

| view | before | after | what did it |
|---|---|---|---|
| steep slope close by (-187, 93, -601) | 14.2 ms | 13.5 | a slope up to 60 degrees is read from the ground bake one level finer (`terrain_rm_bake.glsl` "A SLOPE IS READ A LEVEL FINER"); right before the eye it stays per pixel - read from the same level it was a smear |
| the cellar club | 15.2 | 14.6 | heavy material groups of a place cut into room-sized blocks (`package_stream.cpp` `p_cut_blocks`; 1572k -> 914k triangles, twice a frame) |
| from the air, 200 m, to the launch site | 15.2 | 14.0 | the far march begins where the patches end, not at the eye (`g_far_from`, `rm_distant_hit`) |
| over the race track | 15.0 | 13.2 | the same, and the mesh is the outline at the skyline - which also took the hooks and white slivers off the far hills |

- **Triangles are not what the frame waits for**: 1 - 2 million in the colour pass outdoors cost about 1 ms in all passes together. Do not spend detail on that.
- **Single stalls**: sounds first needed in the game were read and decoded on the frame (132 ms at the harbour, 45 ms at a tyre sound): `AudioEngine::load_clip` does it on a worker once the game runs. The boat's 45 parts are made a few a frame.
- **Video memory priorities** (`setup.cpp` "What stays on the card"): render targets and ray-tracing structures 1.0, the rest 0.5.
- **A scripted copy of the game** asks Windows for the idle GPU class (`gpu_yield.cpp`); timing runs need `VIBE_TEST_GPU_FULL=1`.
- **The first minutes after a shader change are slow**: until "the landscape - reduced" is compiled the full shader stands in, at three to five times the ground's cost. Leave such a run out of any timing.
- **Tried and dropped**: reflection rays on dull surfaces in a share of the frames only (0.27 ms in the club, dark specks on the floor); ground beyond 120 m left on the mesh without the formula (same picture, 0.15 ms: the formula is not what that pass costs).
- **After a jump** (fast travel, a camera cut) the ground bake fills for one to two seconds, coarsest level first. Its whole levels are read at once now
  (`TerrainBakeState::filling`, t0 arrives with 128 added): only ground nearer than the first whole level is worked out per pixel. `VIBE_BAKE_FILL_READ=0`: nothing is read until all are whole, as before.
- **The ground's texture from 20 m to 2 km** (`terrain_rm_main_ground.glsl` "... AND FURTHER OFF"): the scans' fine part laid over the baked picture per pixel, on the
  slope's own plane, and the picture's fall-line streaks read two levels up on slopes. About 0.1 ms. Its scans: rock 7, mossy rock 45 on slopes, silt 44 on level ground - not the soil (9), whose twigs became roots metres thick.
- **Reflection rays on dull surfaces** (`deferred_lighting.frag` "A DULL SURFACE TAKES NO RAY", `render_budget.z` bit 512, sweep row "a reflection ray for every dull surface"): under Ray
  Reconstruction every surface smoother than 0.85 cast a ray - dry asphalt, paving, walls. From roughness 0.38 - 0.52 up a non-metal, not seen at a slant, takes the sky (open) or the bounced light (closed in) instead.
  Car park beside the clubhouse 3.98 -> 2.88 ms, bowling hall 5.92 -> 4.73, cellar club 5.73 -> 4.53, launch site 2.12 -> 1.63. No randomness, so no specks (the earlier try cast it in a share of the frames).
- **Trees at 60 - 200 m** (`tree_impostor_px` 24 -> 56): the triangle budget left a mesh there 3 % of its leaf sprays, each blown up five times (`veg.vert` `comp`). The baked tree is sharper there and
  cheaper: lake view 0.55 -> 0.35 ms for depth and colour. More sprays instead (`VIBE_VEG_TRI_PX=0.6`) cost 0.16 ms and looked less like trees.
- **The ground bake while walking**: a level re-made for the eye's new height took four tiles a frame (4.6 ms for 16 frames at every jump or slope, indoors too); one now. After a jump the four finest levels fill at four tiles a frame, not eight.
- **Ground seen at a slant** (`terrain_rm_bake.glsl` "GROUND SEEN AT A SLANT", `terrain_rm_main_ground.glsl` "THE PIXEL'S OWN SHAPE"): the baked picture is read up to one level finer and averaged along the pixel's long
  side (one to three taps over two fifths of it; the whole length drew the ground out up and down), the scans' grain with `textureGrad`, and earth's grain has no gap between 9 and 20 m any more. About 0.1 - 0.25 ms. `VIBE_RM_SKIP=2`: without.

## 2026-12-25: the single stutter that waited for the traffic (`+npc-sim-wait`)

One car's step cost 9 - 13 ms every seven seconds: a commuter that was stuck asked the manoeuvre planner for a way out, and the square of ground round it was painted in one go (lanes 0.8, ground heights 3.5, walls and trees 2.6 - 4, distances 0.8 ms). The search itself is spread over frames and was never the cause.

- **Ground heights** are asked on the workers (`PlanLand::parallel`, given `jobs::parallel_for`): 3.5 -> 1 ms. The same square, cell for cell (`test_manoeuvre.cpp`).
- **The colliders by place** (`people/security_world.cpp` `solid_grid`) are four lists, each sorted again only when one of its own changed. It was one list of 58 000, sorted again for every bush that streamed in; the first sorting (3 ms) is done at the start.
- **The square again, 2026-12-31**: 5 ms of one step -> 2.6, the same squares and plans. The distance field's columns are two plain sweeps over whole rows instead of envelopes
  (`manoeuvre.cpp squares_to`, 1.0 -> 0.5 ms); the lanes know the ground every 24 of their points cover (`Lane::box`, 0.4 - 0.9 -> 0.1); a search begins in the step after its square
  was painted (`Manoeuvre::tick`, 0.9 ms). A test drive at 40 m/s down the middle of the road hits the traffic and stands there burning: look at a picture before believing its passes.
- Finding it: `VIBE_LOG_NPC_COST=1` gives each system's mean and worst step, `VIBE_LOG_PLAN=1` says what each square took to paint.

## What stuttered in a drive (2026-12-29)

A car at 30 m/s along the coast road in real time (`VIBE_TEST_REALTIME=1`, 3440 x 1400, no other people or cars), every frame's wall time, and for each frame over the
rest what it consisted of (`VIBE_LOG_CPU_STALL`, `VIBE_LOG_GPU_HITCH`). The steady cost was not the matter - half of all frames took 14.2 ms before and after -, single frames were:

| stretch | build | half under | 99 of 100 under | the worst | GPU hitches | CPU hitches |
|---|---|---|---|---|---|---|
| road metre 1500 - 4500 | before | 14.2 ms | 22.6 ms | over 30 | 161 | 22 |
| | after the first four | 14.3 | 17.1 | 25 | 2 | 6 |
| road metre 9000 - 14 000 | after the first four | 13.7 | 16.1 | 26.7 | 0 | 5 |
| | after all six | 13.6 | 15.9 | **17.2** | 0 | 0 |
| road metre 2150 - 6500 | after all six | 14.3 | 17.2 | **18.3** | 0 | 1 |

What they were, each cured at its cause:

1. **The far shadows' square was drawn again every 30 frames near a cliff**, standing still too (6.3 ms on the card): the set of casters was told by the address of each record,
   and streamed rocks move their records about. Now by what a caster is (`treesun::caster_id`: its box and its geometry), seen from where the square was drawn. And one
   thread drew a whole large triangle: those are drawn by the workgroup together, a row each (`far_object_shadow.comp`; the same texels).
2. **Every cliff cell that streamed in laid out the fixed rocks again** (3.5 ms, the ground asked for each): only when the fixed list, a place's ground or the chart changes (`rock_formations_gpu.cpp`).
3. **The map's picture was coded for HDR on the frame's thread** (5 - 8 ms): in the jobs that bake it (`ui_map.cpp`).
4. **The road window moving on, every 600 m** (24 - 31 ms on the card in two frames): the far strips it opens are drawn in slices of a frame's budget and read as they were until then
   (`bake_tiles.h slice_end`, `terrain_bake_redraw(.., later)`).
5. **New letters** (8 - 12 ms; a text size or a sign seen for the first time): the UI library's own upload waits for the whole queue. `ui/ui_textures.cpp` puts it into the frame's own commands.
   Tied to the library's version it was read from; with another one the library's way takes over.
6. **The plants' packed lists growing** (13 ms, one to three times a drive): new buffers and the second of two descriptor sets, the old ones freed when their frames are over - no wait. And a list
   grows when it is over 7/8 full, not first when plants have been dropped (`plant_lists::next_room`).
7. **A place's file coming in, seen from the air** (12 - 15 ms, a flight at 85 m/s and 320 m): not its uploads, which keep to their budget, but giving back what the worker had read - a few hundred
   meshes, freed on the frame's thread. On a worker now (`package_stream.cpp p_items_free`). The sections `+pkg-file`, `+pkg-side`, `+pkg-phys` and `+pkg-glass` name what is left of it.

8. **The home tile's full height map exchanged** (2026-12-31; 12 - 15 ms, on every way out of the tile and back): four descriptor sets name it, so all frames in flight were waited for. Their one
   binding is UPDATE_AFTER_BIND now, like the streamed textures': a frame that still runs may read the old map or the new, both are whole, and the old one is freed eight frames later
   (`terrain/height_maps.cpp tick`; the bindings: scene 17, deferred 21, plants 6, water solver 8).
9. **A rock group passed at speed** (2026-12-31; 20 ms, now and then): the walker's triangles are made on a worker one group after another, and one still missing within 14 m was made on the spot - at
   the wheel as well, where nobody walks. There the worker brings them; stepping out looks again at once (`rock_formations_gpu.cpp rockf_poll`).

(2026-12-31, metre 9000 - 14 000 again: the worst frame 31 ms before, 18.6 and 19.0 after in two drives of three; in the third a single frame of 53 ms, 40 of them recording the depth
pass, which no other drive has shown. The median 13.4 ms as before.)

To measure it again: a route `VIBE_TEST_DRIVE=line:<road>:<from m>:<to m>:<m/s>` **with `VIBE_TEST_JEEP=1,9`** (without it the car stands still), `VIBE_LOG_FRAME_MS=<file>`, and the card for this run alone - another program's
work on it shows in every compute pass at once (the upscaler 2.4 -> 5.6 ms) and goes away by itself.

## 2026-12-29: the ground patches' heights are kept, and what looked like a saving but was none

| view (1280 x 720, render scale 0.5) | ground patches before | after |
|---|---|---|
| highway by the retaining wall | 0.73 ms | 0.21 |
| highway, 12 m further | 0.77 | 0.23 |
| street | 0.73 | 0.21 |
| wood | 0.77 | 0.20 |
| valley road | 0.78 | 0.25 |

(`patch_heights` + `patch_draw` + `patch_pyramid`; how it works: rendering.md, "The heights are kept".) The whole frame gains 0.25 to 0.36 ms of 12 to 15: the plants' placement and the ray scene come to their turn sooner and wait a little
longer for the compute queue. The picture is the same: held still, old against new differs as much as old against old; at 30 m/s along the highway, twelve pictures of the same frames, kept against fresh (`VIBE_PATCH_FRESH=1`) 1.0 of 255, fresh against
fresh 1.6. How it was found, and what to know before looking again:

- **The first compute pass after a draw seems to cost 0.2 ms.** `patch_pyramid`, an empty dispatch in its place, the vertex pipeline in place of the mesh one: always 0.21. It is the tail of the draw before it, which the
  time stamp at the end of the draw does not wait for: with nothing drawn it is gone. Add the two marks together.
- **Passes without a barrier between them run at the same time, and their marks show who finishes last.** The far turf's placement (`c_place_turf_far`) read 0.38 ms at the highway and 0.03 - 0.10 elsewhere; made to do nothing it read 0.14,
  and the stones' pass behind it went from 0.13 to 0.33. Only the sum of the `c_place_*` marks says anything.
- **A changed descriptor layout makes every shader new to the driver.** The first run after it draws the ground the plain way while the landscape's shaders compile: its times and pictures are not those of the build. `warm.sh` first.
- **To find what a vertex costs, give it a cheap answer**: the same patches on the plain height map took 0.08 ms, so the formula was the rest. Testing each block of 6 x 6 quads against the view and the depth pyramid before
  its heights were worked out - the obvious way - gave 0.00 to 0.16.

**The sea's projected grid, the same day.** It covers the whole screen (864 x 352 cells at 1720 x 700), and its vertex shader asked the bed's height formula up to three times, the swell and the cascades for every corner of every triangle.
Now only the tiles where the sea can be seen, each point worked out once in a compute pass:

| view (render size 1720 x 700) | `water_grid` before | tiles only | tiles + points once | whole frame |
|---|---|---|---|---|
| service station, no sea in sight | 0.73 ms | 0.36 | 0.15 | 12.9 -> 12.9 |
| on the beach, the sea fills the picture | 1.76 | 1.83 | 0.48 | 19.2 -> 17.9 |
| coast road from 40 m up | 1.15 | 1.11 | 0.36 | 12.8 -> 11.8 |
| along the beach | 1.66 | 1.62 | 0.40 | 18.2 -> 17.4 |
| heath over the sea | 0.52 | 0.44 | 0.20 | 11.4 -> 11.0 |

An index list alone, in place of the strips, gave nothing: the card shares a point only within some 30 vertices and 32 triangles, so about one and a half times a point instead of twice. **Where a vertex is dear, work it out in a compute pass and let
the vertex shader read it** - the same lesson as the ground's patches above. Below the horizon the pictures differ as much as two runs of the same build (0.6 to 1.0 of 255).

**On a beach the search for the water cost three to five times what it costs inland** (`terrain_hit` 3.9 and 5.2 ms against 0.9). Two causes, both work whose answer was thrown away (`terrain_rm_main_hit.glsl`):

- Every pixel of the sand up to 2 m over the sea asked the height formula three times for the bed under the swash. `su_sheet_top` (water_surf.glsl) says how high the sheet can reach at this moment, and the ground baked round the camera says
  where the pixel stands: only where the two meet is the formula asked.
- The sea's hit within 150 m was refined with five looks at the surface, whatever the first said. The grid's cells are two pixels now: it stops at an eighth of a pixel, mostly after one or two.

Along the beach 3.91 -> 3.03 ms, looking down at it 5.21 -> 3.82, out to sea from the sand 3.01 -> 2.60. And the ground pass worked out the same bed up to 4 m over the sea for a wet band that ends at 1.5. Compared at three moments of the waves' cycle:
foam edges move by less than a pixel, nothing else.

**The surf's shading asked for the bed again** (`w_terrain_water` 6.4 ms with the sea filling the picture, 2.6 of them the surf). The hit pass works out the bed's height and its slope to move the surface; the shading then asked the height formula three
times for the same slope. The slope now travels in the water's record, in the place of the distance to the coast (`water_hit.glsl` `water_shore_pack`: 31 bits in a float that is never a NaN or a denormal, tested), and `su_place` leaves out the wave
before unless the soaked sand asks for it. The surf's share 2.59 -> 0.56 ms. The foam now sits on the front the surface was moved by: it was up to a metre or two off it, as a flat ray meets the still level and the raised water at different places.

All of the day's work on the sea together, 3440 x 1400, before -> after (ms, the whole frame):

| view | frame | `water_grid` | `w_terrain_water` | `terrain_hit` |
|---|---|---|---|---|
| along the beach | 18.37 -> 16.29 | 1.68 -> 0.41 | 1.34 -> 0.88 | 3.37 -> 3.10 |
| the sea from the sand | 19.33 -> 15.73 | 1.74 -> 0.49 | 6.44 -> 4.40 | 2.01 -> 1.76 |
| looking down at the beach | 20.55 -> 17.27 | 2.52 -> 0.59 | 1.60 -> 1.14 | 4.67 -> 3.92 |
| out to sea over the sand | 19.46 -> 16.81 | 2.08 -> 0.53 | 2.34 -> 1.76 | 3.30 -> 2.58 |

**The near ground's window is not made anew at every 64 m** (2026-12-29; `veg_stream.cpp` `wv_nf_poll`, `NearInputs`). Beyond the home tile the grass, the plants, the small stones and the ground's sun shadow stand on a bake of 1024 x 1024 m
round the eye. It is asked for again after 64 m, when a height tile comes in and when a place's footprints do: each time a million heights, 4 s of one core in 0.7 s on six threads. A metre keeps its texel now while nothing it was made from
changed: 27 - 68 ms while driving, 5 ms when only a footprint came. `VIBE_LOG_NF=1` says how many metres were made; `VIBE_TEST_NF_CHECK=1` makes every bake whole as well and compares.
**And after a jump it is made at the frame's own priority.** At the loaders', on a computer busy with something else, the player stood for 15 s in a wood without a blade of grass, on ground that cost 6.2 ms instead of 1.4 (its sun shadow fell back to the
height formula). A survey that finds one dear place: look at its picture first - and at the log's seconds, a held view need not have settled.

**The stones' march on a slope that fills the picture** (2026-12-29; `terrain_rm_heightfield.glsl` `rm_patch_hit`; a meadow hillside at 3440 x 1400: 3.76 -> 3.31 ms, the other way 2.20 -> 1.64, a meadow looking down 1.97 -> 1.76). Mole hills
and burrows were marched over their whole cell, 3.2 m wide, for a thing half a metre across, at up to 22 steps with the hummocks round it: now where the ray comes within their reach (`gr_heap_near`), fading out round it. A step asks only while
the ray is lower than that relief can stand (`g_gr_cap`). And whether one of the big cobbles - one cell in three to thirty has one - lies on the ray's way is asked once a pixel, not four cells at every step (`peb_cobble_near`).

No gain, left as they were: separate variants of the final pass (without the underwater code 6 % smaller, without the other upscalers' paths 22 %: the same 128 registers), an early depth test for the far turf, a bounding box round the
stream banks in the plants' placement.

## 2026-12-29: nothing that lies wholly under the ground

The owner: "It's really important that we don't have hidden objects under terrain. That's wasted cpu gpu right." The rule and its test
are one small header, `src/engine/buried.h`: a triangle is buried when its corners and its middle are all under the ground, a body when
every point of its surface is (asked from the highest point down: what shows is known after one or two). `VIBE_LOG_BURIED=1` counts it over
everything that stands still, place by place and rock by rock (`places/buried.cpp`; it slows the loading, so not for timings or pictures).

What was found and done:

| | before | after |
|---|---|---|
| Large rocks wholly under the ground (each with a collider, a place in the ray scene and its share of every frame) | 178 of 5205 | taken out where every rock gets its last word, `rock_formations.cpp place` (162; the rest shows by a hand's width of doubt) |
| Loose stones drawn, quarry | 21 700 | 16 800: over the last tenth of its reach a stone had sunk out of sight and was still placed, culled, drawn and put in the shadow map (`tuft_place.comp`, after `bury`) |
| Gravestones by the chapel | 249 000 triangles, three corners each | 178 000, corners shared: the foot under the turf is not made (`level.cpp append_graves`) |

The buildings, the roads and their furniture were fine: 0 to 7 % of their triangles, footings mostly. The loading and frame times do not
change measurably by this on the main PC; the stones' share is in lists of tiny triangles.

**The margin** (`kMargin`, 10 cm) is there because the drawn ground is not the CPU's to the centimetre. A new placer that lays things by a
rule of its own asks `buried::wholly` before it keeps one.

## 2026-12-30: small steps that ran whole every frame

Steps of 0.05 to 0.2 ms that run in every view, whether anything changed or not:

| step | what it does now | before | after |
|---|---|---|---|
| `cloud_shadow` (`clouds.comp shadow_map`) | a quarter of the near map a frame, was a half: the clouds go a metre in four frames, a texel is 16 m | 0.20 | 0.14 |
| `cloud_window` (`clouds_orbit.glsl window_bake`) | the window round the eye a quarter a frame; whole after a jump, a new chart and over 4 m a frame (an aircraft); its nearest texels are 470 m wide | 0.09 | 0.035 |
| `trail`, the tracks (`post_fx.cpp post_fx_tracks`) | the 64 m window moves half a metre at a time; between two moves, with no new print, no step of the fade and no new wear, both passes are left out | 0.15 | 0.05 standing or walking, as before beside moving cars |

**Flying, at the owner's settings** (2560x1440 at 0.5, clear noon; the frame's passes together 8 to 13 ms): 300 m over home 11.2, 700 m
over the town 11.6, 500 m over the hills before the ridge 11.9, 200 m over the coast 8.0. The search for the ground (`terrain_hit`) is 0.5 to
3.2 of that; the upscaler 1.8 and the clouds 0.8 to 1.6 wherever one flies.
- *Nothing that grows is placed from high up* (`plant_gpu.cpp` "FROM HIGH UP", `terrain_accel::Heights::top`): a kind is left out when the eye
  is further over the highest land near it than that kind's range (the shader drops every clump past it anyway), the hand-set plants likewise:
  700 m up `cull_plants` 0.57 -> 0.21; nothing in the picture changes. The highest land comes from the height ranges of `terrain_patches.cpp`
  (256 m cells, 2 km each way). Those were read from the wrong nodes till then (level 7 by a level 4 number: land eight times as far off), and the
  grass by the camera went with them on a mountain; with the right ones the march from the air (`terrain_hit`) is the same within 0.1 ms. `VIBE_NO_HIGH_SKIP=1`: as before.
- *Tried, no gain*: the last step onto the ground by the slope found instead of by a level ground (`raymarch_far_impl`, `kMesh`): 1.87 and 3.18
  before and after. The three looks do settle; what costs is the height itself, and of that the roads (0.75 over the town) and the shapes,
  river and streams (1.2) - each already left out by cell where there is none.

Left as they are: `cull_plants` (0.35: its share is the placement itself), `uploads_tlas` (0.3: the ray scene has moving things in every frame),
`patch_heights` (0.12: only the patches that changed are worked out already).

On pure sandstone the grey rock's own colour is no longer worked out (`terrain_rm_main_ground.glsl`; four noises and the strip by height).

## 2026-12-30, late: the seconds after an arrival

The settled picture is what the tables above measure; a player also stops by a bank after a run, gets out of a car, or is set down somewhere. `w_terrain_ground`
there (3440 x 1400, the owner's settings, first person, `gpu-passes` over time):

| place | on arrival | settled | the dear part lasted (at that frame rate) |
|---|---|---|---|
| flowering bank (-220, 500) | 6.5 - 7.5 ms | 0.55 | 7 s -> 4 |
| steep hillside (-187, -601) | 12.6 - 14.2 | 6.9 | 6 -> 4 |
| slope by the yard road (-930, 1530) | 3.2 - 11.5 | 0.35 | 4 -> 3 |

The ground's ten pictures are filled in 100 frames, then the two before the feet took 128 more at a tile a frame, whatever the ground cost in the meantime.
They get as many tiles now as make up a good half of what the ground costs, four at most (`bake_tiles.h Pace::near_tiles`). Same pictures. What stays:
faces steeper than 60 degrees right before the eye are per pixel for good (6.7 to 8.7 ms where one fills the view): read from a picture made from above they are a smear.
**So a survey must let a view settle for 250 frames, or it finds the fill and not the place.**

## 2026-12-30, late: the river's surface

By the falls of the station river (814, 410) a frame took 28 ms, the dearest place found so far. `terrain_hit` was 6 to 7 ms of it and 0.6 with the water off.
Where it went, and what it is now (3440 x 1400, the owner's settings, 1.7 m up; frame / `terrain_hit`):

| view | before | after |
|---|---|---|
| G814,1.7,410 yaw 0.5 | 28.2 / 7.0 | 24.9 / 4.5 |
| ... yaw 2.0 | 22.3 / 4.8 | 19.6 / 3.1 |
| G814,6,410 yaw 0.5 | 25.2 / 5.1 | 23.6 / 3.9 |
| G780,3,430 (a dry bank) | 16.3 / 2.5 | 15.4 / 1.8 |
| G800,1.7,380 yaw 3.0 | 16.5 / 2.1 | 15.2 / 1.4 |

- *Every pixel within 41 m of a stream looked the course up*, dry banks too: 24 segments and more, a root each, then the surface of the best three.
  `engine/stream_near.h` works out per cell of 8 m round the eye (32 x 32) how high the water can stand there and which few segments matter; dry ground is
  told at once, wet ground looks at three to six segments. `wc_near_cell` in `water_course.glsl`; exact, `tests/test_stream_near.cpp`. `VIBE_NO_STREAM_CELLS=1`: as before.
- *The relief asked all 64 stones round the eye* at every look: `water_work.h build_relief`, cells of 8 m by each stone's own reach (0.4 to 0.6 ms).
- *The eye's own place was looked up by every pixel*: the stream's surface there (THE LENS, only with the eye within 1.5 m of the water: 1.1 ms) and
  the river's level there (the start of `wl_plane`). Both are `scene.eye_water` now, asked once a frame on the processor.

And the river's near detail in the water pass (`w_terrain_water` 10.7 -> 9.2, 6.7 -> 5.9, 9.1 -> 7.5 in the first three views):

- *Stones in the current* (`wt_obstacles`): inside the solver's window its own flow draws their wakes and eddies, and theirs were worked out and then multiplied by
  nothing. There only the collar and the bent frame are asked for, of the stones that reach (1.4 ms -> 0). Outside it the two foam lines only within their width.
- *The ripples' slope* (`lakeWaterNormal`, every lake and river): the noise's own slope, one look an octave in place of four.
- The strands of white and the foam's patches only where there is white to break up.
- *The big river's level* (`wl_plane`): asked again until it stood still to the last bit, five times all along the river; now until it moves by less than 0.2 mm.

With the waters' clock stopped old and new are as like as two runs of the old. *Tried, no gain, taken out again*: fewer halvings in the search for the stream's surface, aiming
by the last two looks and stopping at an eighth of a pixel (most pixels need four to six looks as it is), and marking a block of water once instead of by every pixel.

The scene block is 60 KB of the 64 a card gives: the next large table needs a buffer of its own.

## The last pass as a plain picture (2027-01-01)

`compose.frag` runs once a pixel of the output, five million times in 3440 x 1440, and cost 0.60 ms in every view. Reading the upscaled picture is 0.06 of
that; the rest went to a program of 516 KB that holds 128 registers all the way for things most frames do not have. `compose_plain.frag` is the same source
built with `COMPOSE_PLAIN`: without the view under water and the water line, drops on the lens, rainbow, ice halo, and the planet and the air of
distance as seen from high up. `render/frame.cpp` takes it when the eye is under 98 m and `LensFxState::plain` says the rest is not there; each of these
gives exactly nothing then, so the picture is the same (five views with the clock stopped: old and new differ as much as two runs of the old).

| | before | after |
|---|---|---|
| open land by day, town by day, street at night | 0.60 | 0.36 |

- 0.08 of it came from the dry lens: its picture was read by every pixel, rain or not (`lens.x` is now 1 only while the glass is wet, 30 s after the last drop).
- The shimmer of hot air stays in (0.01 ms): on a summer's afternoon every road has it, and the whole program ran there again.
- Sharpening, the local contrast, the sky over far edges: 0.05 each or less, left as they are.
- The sky painted before the upscaler (`sky_fill`) has the planet in it as well; without it, no difference that can be measured.
- `VIBE_NO_PLAIN_COMPOSE=1`: the whole program for every frame.

*Anything new in compose that shows only in some frames* belongs behind `!kPlain`, with its condition in `LensFxState::plain` or in `frame.cpp`.

## Lamps by day (2027-01-01)

In the yard at (532, 1945) at one in the afternoon the lamps were 1.0 of the 2.6 ms of `deferred_lighting_main`. Painted by what each pixel does:

- *Thin edges choose for themselves.* Twigs, bars and blades that none of the four traced pixels round them is like walk the lights' whole tree. They are few
  but everywhere, and the card works in groups of 32 pixels: one of them makes its group wait. With up to 256 lights in the world (any day; some nights) the
  squares of 12 m round the eye now hold the short list of the lights that reach them (`engine/light_tree.h list_reach`, `light_list.glsl vl_square`): a few
  tests in place of a walk, and exact, where the walk draws one light for a far cluster. Every shader that asks the tree gains by it. More than 16 in a
  square, or a town at night: the tree, as before (since 2027-01-02 up to 64, and at night: below). 0.01 ms on the processor. `VIBE_NO_LIGHT_REACH=1`: as before.
- *Leaves and grass in the sun traced four shadow rays* to lamps that gave them nothing one can see. The rule walls have had (a lamp under 1/250 of the daylight on
  the spot is left out) holds for them too, at 1/80: among leaves no edge of it can show.

| `deferred_lighting_main` | before | after |
|---|---|---|
| yard with lamps, day (G532,2,1945) | 2.61 | 2.22 |
| by the castle's chapel, day (G60,1.7,135) | 1.66 | 1.50 |
| launch site at night, 906 lights | 1.55 | 1.55 |

*Tried, no gain:* marking only the squares no lamp reaches (most of a yard is in reach of one); writing down the strongest lamp beside the choice, to skip all at one look
(single grains that face a lamp keep every group at work).

## 2027-01-01: the waterfalls, and what the time there is

By the falls near the castle (G820,1.7,412, looking up) the search for the ground (`terrain_hit`) is 2.9 ms; elsewhere it is 0.5 to 0.9. Taken apart by leaving pieces
out of the shader: finding the brook's surface 0.9, the stones and the close relief 0.8 (the march itself 0.45, what it asks first 0.4), steep banks 0.7. All of it
is asked for by pixels that need it. *Tried, no gain, not kept:*

- a bank above the brook told dry from the height of the nearest pieces before its surface is worked out: 2.9 before and after (the 8 m cells of `stream_near.h` have
  turned those pixels away already);
- the walk along the castle road's sections left out altogether: 2.9 before and after - no use in making it shorter;
- small arrays kept in the shader's memory written out as single values, in the water and in the ground that is read ("Local Memory Size" in the driver's figures
  1232 -> 368 and 1264 -> 832 bytes): river 6.0 and ground 1.3 ms before and after. That figure says nothing about speed.

Looked at and left: `cull_plants` is 0.8 ms in a wood by now (stones 0.26, distant turf 0.21), cheapest questions first already; the clouds look at nothing behind trees or land.

## 2027-01-01: the river for half

`w_terrain_water` was 6.1 ms with the river over the whole picture (G810,2.5,495), the dearest part of that frame. Leaving the parts out one after another (the
water sweep) never said more than 0.6 for any of them: the price was the program itself, 2.3 MB long and holding more numbers at once than the card has registers for.
What made it long and wide, in the order of gain:

| what | instead | `w_terrain_water` |
|---|---|---|
| (before) | | 6.1 |
| noise by formula, written out at some 120 places | a picture of 512 x 512 numbers, one gather a call (`engine/noise_table.h`, `noise_table.glsl`) | 5.4 |
| the mirrored ground's colour and normal by the land's own formulas | the baked ground (`rm_bake_plain`) | 5.1 |
| the bed's height by the land's formula, with its shadow march and its material | the stored height put right by the drawn ground's depth (`wt_bed_stored`) | 3.6 |
| the old code-made river bed, drawn nowhere any more, kept for a switch | gone | (in the above) |
| the views of the water's terms: twenty numbers alive to the last line | only with `#define VIBE_WATER_VIEWS` | 3.0 |

The last line is worth remembering: a view for debugging costs nothing where it is asked, but what it shows must be KEPT from where it was worked out to where it is
shown. It was the step from 168 registers to 255 (`tools/dev/shader_regs.cpp`), and with it half as many pixels at work at once. How it was found: the program cut off
after each of its stages, and the registers of each piece looked at - all 168 but for the last stage.

The other waters: the beach (H1722,22.8,552) 4.3 -> 2.9, the falls (G820,1.7,412) 2.4 -> 1.5. In the lakes the mirrored hills now show their snow gullies and the
trees on the ridge, which the formula had not.

Real function calls for the noise (not written out) were slower: 7.2. Taking out the shadow march and the material alone made it slower too (5.5), only with the bed's
height formula gone as well does the driver find a better order: judge a cut with all its parts.

## 2027-01-02: streets of houses, and no light for helpers

In Shoreside's street (G1916,1.7,2700) the lighting pass took 2.8 ms, by day as at night. Left out one at a time: the lamps were 1.7 of it, though by day nobody sees them;
and not their shadow rays but the CHOICE of them. Five causes, each small:

| what | instead |
|---|---|
| **helpers**: the card shades blocks of 2 x 2; a pixel of a block that is not the draw's own - beside a leaf, a twig, an edge, a pixel of the other kind of surface - ran the whole lighting, rays and all, for nothing | nothing in the pass asks the pixels beside it any more (one slope of the road's mesh, taken at the top; two `texture()` without a level), and `gl_HelperInvocation` returns before the light |
| a house's lamp reached 34 m, through every wall of the street | 17 m, with a curve that is the same in the room (`lights.cpp lamp_light`) |
| a place with more than 16 lamps, or a world with more than 256, walked the lights' tree | lists of up to 64 a square of 12 m, at night too: half the work. 0.07 ms on the processor in the street, 0.18 in Neo City with its 1100 lamps |
| the one pixel in a hundred that no neighbour can lend a choice (a brick's edge, a twig) kept its group of 32 waiting | the mask draw sends it to the whole program, where such pixels wait for each other |
| a neighbour's choice was refused for a small difference in depth (leaves) or direction (a wall's picture) | only WHICH lamps is lent, and that changes over metres: leaves within some decimetres, walls up to 60 degrees. The light and the shadow are the pixel's own |

The views of the light's terms (VIBE_DEBUG_NEAR_OCC and the like) are in the whole program only, which then draws everything: 0.1 ms.

| whole frame, ms | before | after |
|---|---|---|
| Shoreside's street at noon | 13.0 | 11.3 |
| the same at night | 12.8 | 11.05 |
| Neo City's square at night (G-22560,1.7,-2120) | 11.0 | 10.3 |
| launch site at night (G1406,3,824) | 12.3 | 11.9 |
| castle yard at night | 11.05 | 10.8 |
| yard with lamps, day (G532,2,1945) | 11.5 | 11.1 |
| the woods, day, no lamp near (G300,1.7,900) | 11.25 | 11.1 |

**Worth remembering.** (1) A pass that is heavy for each pixel and is cut out by a depth test or a mask pays for helpers along every edge; one `dFdx`, or one `texture()` without
a level, is enough to keep them. Leaves cost half as much without. (2) The same trial gave 1.89 ms and then 1.14: a run measured while the card's driver still built its
program. Trials are run twice, in another order. (3) A cost of "code that is there" and a cost of "pixels that go there" are told apart by a condition the compiler cannot
see through and that is never true (`scene.viewport.x < 0.0`): here it was the pixels.

## 2027-01-02: the hills' shadow without the formula

From the air over the hills the reading of the ground took 1.6 ms. Measured one part left out a run (`VIBE_RM_SKIP`; not with `VIBE_PROF_SWEEP`: every switch has the baked ground drawn again and
spoils the next number): the land's own sun shadow was 0.84 of it at 14:00 and 1.25 of 2.0 with a low sun. Of that, 0.63 and 0.8 were the steps that worked the landscape out by its formula, four a ray at most,
beyond the baked kilometre. They now read a picture of heights (terrain.md "The land's shadow reads no formula any more").

| reading the ground (ms), 3440 x 1400 | before | after | the whole frame |
|---|---|---|---|
| over the hills, 120 m up, 14:00 | 1.59 | 1.06 | 11.64 -> 11.10 |
| the same at 18:00 | 1.96 | 1.21 | 12.04 -> 11.27 |
| over the mountain pass, 17:00 | 1.83 | 1.33 | 11.47 -> 10.87 |
| a meadow among hills, at eye height, 18:00 | 1.32 | 1.24 | 11.72 -> 11.51 |

The pictures before and after show the same shadows, near and far. The program that reads the ground is a sixth smaller. A flight at 300 m/s: the frame times as before (median 6.4 ms, 1 in 100 over 14).

## 2027-01-02: the ground from the air

After the shadow the search for the ground itself (`terrain_hit`) was the largest thing that still asked the landscape's formula per pixel: beyond the mesh patches each ray walked down to the land, 5 to 15
looks a pixel. It now walks by the stored heights and asks the formula once (terrain.md "The ground itself is found in the same pictures").

| 400 m over the hills, `terrain_hit` in ms | |
|---|---|
| as it was | 1.98 |
| no search at all (what there is to win) | 0.64 |
| stored heights down to 30 m over the land, then the formula | 1.73 |
| stored heights, and up to three looks at the formula inside the same loop | 1.63 |
| stored heights, and ONE look after the loop | 1.13 |
| stored heights alone (edges move, roads float) | 0.89 |

The last but one is what is built; with the patches' own points settled the same way:

| 3440 x 1400 | `terrain_hit` before | after | the whole frame |
|---|---|---|---|
| 120 m over the hills | 1.07 | 0.50 | 11.09 -> 10.60 |
| 400 m over the hills | 1.98 | 1.28 | 10.88 -> 10.21 |
| over the mountain pass | 1.78 | 1.38 | 10.46 -> 9.97 |
| 900 m, toward the far range | 1.44 | 0.77 | 8.71 -> 8.00 |
| 3000 m | 1.20 | 0.85 | 9.21 -> 9.02 |
| at eye height | 0.31, 0.80 | 0.31, 0.77 | the same |

**Worth remembering.** A heavy call inside a loop is run again for every group of pixels that reaches it at another step: three looks in the loop cost 0.5 ms more than one behind it, and not because of the
two extra looks. Walk with something cheap, leave the loop, then ask. And a correction needs the land's own fall there, not the ray's slant: with the slant alone the snow's edge on the far range curled.


## 2027-01-02: a crowd

112 of the cast standing in rows from 3 m on, 1920 x 1080, the runway at noon; `w_viewmodel` is what drawing everybody's body costs (`VIBE_TEST_LINEUP`, `VIBE_PROF_ALWAYS=1`):

| ms | rows from 3 m | from 8 m | from 15 m |
|---|---|---|---|
| the large program for everybody | 2.01 | 1.46 | 0.95 |
| as built: near and far, heads whole | 1.01 | 0.63 | 0.32 |
| the far build for everybody (what there is to win) | 0.69 | 0.43 | 0.29 |
| without the levels of detail of the meshes | 1.30 | | |

Against the game of the day before, which had at most 40 of the 112 out:

| ms | from 3 m, before (40 drawn) | now (112 drawn) | from 8 m, before (40) | now (112) |
|---|---|---|---|---|
| everybody's body | 1.30 | 1.02 | 1.06 | 0.62 |
| `deferred_lighting_main` | 3.20 | 2.49 | 1.57 | 1.56 |
| all passes | 14.45 | 13.53 | 12.78 | 12.36 |
| the processor: `npc-pose` | 1.17 | 2.84 | 1.21 | 2.92 |

The processor's part, the same day ("a ms is a ms"), the same 112 people from 8 m:

| ms on the main thread | before | now |
|---|---|---|
| `npc-pose` | 2.84 | 1.90 |
| of it `np-finish` | 1.36 | 0.53 |
| the frame built (`cpu-build`) | 4.81 | 3.84 |

- The poses are finished several at a time on the job threads, each in buffers of its own (`state/pose_job.h`, `BodySys::pose_finish_all`);
  loose cloth, long hair and the place in the palette stay in order on the main thread (`pose_take`). `VIBE_NPC_ONE_BY_ONE=1`: as before.
- `people_look` (who somebody is: face, colours, outfit, size) is remembered instead of worked out again at every question.
- The picture's pace is set by the card here, so the frame itself stays 12.2 ms; the gain is for a slower processor and for more people.

**Worth remembering.** The size of a program is a cost by itself. The large one (870 KB) and the near one (84 KB) do the same work for these pixels and give the same picture; the difference is the registers set aside for ways nobody
goes, and a depth written by the shader. A branch on the distance inside one program would have won nothing of it. Drawing the nearest people first was tried and is no faster (0.94).
