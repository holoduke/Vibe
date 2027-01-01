# Loading and streaming

[Architecture overview](../ARCHITECTURE.md)

## Streaming gardens and vehicle ground

Home packages that arrive during play append their plants through `garden_line`. The placement uses the same archetypes, transforms, wind and indoor flags as startup. `wv_insert_pool` reserves 2,048 inactive entries immediately before the streamed woods. Each addition marks its changed instances, bounds and shadows for upload. A full placement absorbs the additions and resets the reserve. If an entire planter cannot fit, the normal replant path picks it up. Each garden archetype has separate draw capacity for up to 512 plants in distant woodland cells.

The car samples a 128 × 128 height grid at 2 m intervals. The active car and the prefetch for the next car each track their own input in `vehicle_ground_patch.h`. A terrain edit touching the grid marks it for refresh. A package list change only triggers fresh samples if the local pads changed. Keep pads within 3.5 m of the grid edge, in source order, to preserve overlapping ramps and the kerb blend.

The installed grid stays under the wheels while a worker prepares its successor. If the source changes again before completion the stale result is discarded. The first physics step after a relocation and the 12 m safety margin at the grid edge still require valid ground.

At the hotel, `tower_tick` records geometry for the lift indicators, labels and button lights in one `GpuAsyncBatch`. The draw pass still selects the current floor and button states separately.

To repeat the travel check, start the held camera at (1310, 101, −470) and set `VIBE_TEST_ROUTE=220;135,35,1310,-470,1616,545,1500,830,1890,2440,1799,3960,1768,4096`, `VIBE_LOG_FRAME_TIMES=220` and `VIBE_LOG_CPU_STALL=1`. Run 2,620 frames through `tools/dev/run.sh` at 1280 × 720. Check the last frame statistics and compare the package names, parts and triangles on arrival.

Local run on 2026-12-18, 2,300 measured frames after warm-up. The same 67 scenery groups arrived with matching part and triangle counts. The slowest frame dropped from 1,062.2 to 16.7 ms and frames over 50 ms dropped from seven to zero. Median frame time was 8.55 ms before and 8.60 ms after. This test measures stalls along a specific route.

## Startup and measurement (2026-12-17)

From the Windows game directory run `python tools/perf/boot.py --exe build/vibe.exe`.
It runs 600 frames twice, first with an empty game cache and then with the same cache.
Settings are copied from `vibe_settings.cfg` or `--cfg PATH` for each run. Both runs use temporary
cache and region directories, with networking and LaFAN downloads disabled. The driver may already
have shaders cached. Add `--cold-driver` for a third run forcing fresh shader IDs with warm CPU assets.
Compare the same saved location, driver, resolution and graphics settings across builds.
Use `--compare-streaming` for two additional warm runs with eager and phased uploads. Use
`--compare-shaders` to force driver recompilation with all startup variants and then with only
the requested ones. A run that ends before background work settles reports that explicitly.

- `[boot]` measures the first submitted Playing frame and background settling separately.
  `[boot-step]` sorts main-thread stages by elapsed time, including waits. `[boot-cache]` counts
  derived CPU and geometry accesses. Check p95, p99 and frames over 50 ms for work shifted into play.
- Read display settings and saved location before building targets. Compile required shaders alongside
  world preparation. The final compose pass waits for HDR selection. Sun shafts and the foreground
  cloud pass may appear later. Pending LaFAN work uses the shipped animation database for this session.
- CPU preparation runs on 1–8 workers. At job boundaries the queue accounts for active shader
  compilers, background workers and available memory. It limits estimated scratch to 128–512 MiB.
  Retained assets and other pools use additional memory. A smaller job can pass a blocked request
  up to four times. The animation set starts before device creation and is joined before use.
- The player keeps full detail. Other characters start with their own adjacent levels and request
  high detail in the draw selector. Faces use the resident head level too. Release staging puts
  rigs and independently compressed mesh records in `cast.vsi` in each character folder.
  Development trees can still use loose files. Ray-traced bodies reuse decoded CPU geometry.
- Car registration, physics and network IDs stay synchronous. Traffic templates warm according
  to distance. An unexpected spawn can force the remaining uploads immediately. Hidden vehicle
  interiors get GPU resources on damage. Aircraft wreckage reuses intact vertex buffers and
  prepares a single index buffer at first breakup. Character and traffic uploads share a frame
  budget. `VIBE_FULL_CAST=1` and `VIBE_FULL_FLEET=1` restore eager uploads for comparison.
- World textures use groups of up to eight transfers, closed at 32 MiB. Retire completed groups
  by fence, waiting for the oldest when staging exceeds 768 MiB. Call `texture_upload_batch_sync`
  before sampling or destroying images during a batch. Launcher and rocket ray-tracing structures
  are built with world uploads while the rest of the vehicles load.
- The terrain distance prepass runs for its active consumers. Its small shader omits refinement
  and block shadows when both are disabled. The full variant handles either option. Compiler
  workers own single-use fragment modules during their builds, including decompression.
- Channel edits cache disjoint 128 by 128 sample rectangles. Each key covers the course, grid
  coordinates, sculpt and reference heights. Bump `channel-v1` when the carve algorithm changes.
- Prepare nearby places in full within 150 m. Elsewhere, show distant representations while streaming
  details nearest first, with reduced upload budgets for the first 90 frames. Fine detail may appear
  during play. `VIBE_FULL_PLACE_PRIME=1` restores the full entry radius. Collision remains a prerequisite.
- The release smoke run populates the optional startup ZIP. Extract alongside the main archives.
  Only selected CPU data ships. Driver pipelines and local animation cooks remain machine-specific.
  Cache producers must hash every input and bump their version on algorithm or layout changes.
  The fixed-size startup blobs validate key, size and checksum. Rebuild on any miss.
  Set `VIBE_NO_STARTUP_CACHE=1` to bypass these blobs. Geometry and driver caches are separate.

## The loading screen (2026-12-03)

Files: `engine/loader.h` (what the rest of the engine calls), `engine/load_progress.h` (the arithmetic, no engine headers; `tests/test_load_progress.cpp`, tag `[loader]`), `vk_engine/loader_early.cpp` (the thread that paints it), `vk_engine/loader_screen.cpp` (the stages, the words, the fade into the game), `tools/splash/` (the art).

- **What it shows** (2026-12-26; the owner: "not sure if I like the loading screen anymore"): real pictures of the game over the whole window, one at a time. Each is on for 6 s, closes in, draws back or drifts, and dissolves into the next (`load_progress::slide_at`, `slide_move`). The wordmark is small at the lower left, over the stage's words, a thin bar and the tip. Until then it was four drawn comic panels with clips in them (73 MB).
- **The pictures**: every `.jpg` in `assets/loader/pictures`, 2560 x 1440, no HUD, in a new order at every start. To add one, put it there. Keep what matters out of the lower left. `reader_loop()` in `loader_early.cpp` reads the one that is on and the next, and brings each to the window's size; `slide_rows()` cuts the moving part out of it on four threads, with fractions of a pixel.
- **Who draws it.** Start-up is one thread and many of its steps take seconds, so nothing that thread draws can move evenly. The screen is painted by a thread of its own (`loader_early.cpp`), with GDI, about 60 times a second, from the moment the window exists - seconds before the graphics device does - until the game's first frame is about to be presented (Vulkan presents nothing during start-up). It asks `loader::shown_now()` what to show. The main thread only reads the window's messages between its steps: `loader::pump()`, called from `tm()` in `init()`, `WTM()` in `init_world`, after a texture upload, a shader module, a pipeline, a car. A new long step needs no more than that call. `DisableProcessWindowsGhosting` keeps Windows from greying the window out during a step of several seconds.
- **The fade.** `loader_fade_draw_()` (in the game's ImGui frame, after `draw_compile_notice`) lays the painter's last picture (`loader::last_frame`, one texture) over the game's first frames and lets it go in 0.9 s, coming a little closer; without the painting thread it is `draw_loading()` (ImGui draw lists, the two pictures as textures). `struct Layout` in `loader_early.cpp` and `draw_loading()` hold the same numbers: change them together. On an HDR10 swapchain the pictures are re-coded to PQ once at upload (the vertex colours in the frame, as the UI pass does).
- **The bar** (`load_progress::Tracker`): eleven stages (`loader::Stage`, the table `kStages` with their words), each a share of the bar by the seconds it takes; `loader::stage(k)` in `init()` / `init_world` starts one, `loader::note("...")` changes the words inside one. Inside a stage the target creeps toward the stage's end by the time spent (never reaching it) or follows a count (the shader stage: modules read / last start's count); what is shown eases toward the target and only ever goes up. After a start from a filled shader cache the seconds each stage took are written to `vibe_load_times.txt` (next to the settings) and are the next start's weights, so the bar fits the machine; `kStages` holds the measured defaults. A first start (no shader cache) says so on the screen - shaders are prepared once - and gives the shader stages more room.
- **Without the painting thread** (`VIBE_LOADER_VULKAN=1`, and any system that is not Windows): `draw_loading()` is presented from the main thread at `loader::pump()`, 30 a second at most (with vertical sync a present sooner than a refresh after the last one waits for the display, which would be start-up time). This is why `init_imgui()` runs right after `init_dlss()`; when the saved settings change the swapchain's format (HDR), ImGui is made again. Measured: 33 frames in 13 s, the longest stretch without one 3.7 s (the vegetation) - the reason for the thread.
- **Measured** (RTX 4080, 1280 x 720, shader cache filled, other sessions building on the machine; the `[loader] start-up` log line): before - the window empty for 4.2 s (best of the day's logs; the device comes up in 3.7 s), then 9 frames in the whole start, none for 7.7 s during `init_world`, 18.4 s in all (best). After, panels still - the picture in the window after 0.02 s, a frame every 16 ms, the longest stretch without one 31 ms, 16.7 - 16.9 s in all. With the clips playing, and a second copy of the game running on the same card: clips from 0.12 s, the panels set 49 times a second, the longest stretch without a frame 63 - 98 ms, 19.3 - 19.8 s in all against 19.0 s with `VIBE_LOADER_STILL=1` in the same minute.
- Hooks: `VIBE_LOG_INIT=1` (each stage's seconds, with the steps'), `VIBE_TEST_LOADER_HOLD=1` (the screen stays over the game with made-up numbers - a first start at 62 % - for a picture with `--screenshot`), `VIBE_LOADER_VULKAN=1`, `VIBE_LOADER_FPS=<n>`, `VIBE_LOADER_FIRST=1` (as on a first start). `VIBE_LOADER_LINGER=<s>` (the screen stays that long after the work is done, to watch the clips' turns), `VIBE_LOADER_SEED=<n>`, `VIBE_LOG_LOADER=1` (each clip as it takes a panel), `VIBE_LOADER_SHOT=<file.ppm>` (the painter's last picture - what the window showed - to a file: pictures of the screen with its clips at any window size; `VIBE_TEST_LOADER_HOLD` now also holds that picture over the game).
- Not done: a banger driven into the tyre wall (tried: the car did not reach the wall before the held eye); no clip of the hospital or the forecourt full of people (the captures were stills, left out); a stale shader cache that `init_pipeline_cache` throws away is not announced as a first start; GDI painting after the swapchain exists was seen working on NVIDIA only.

## First start: shaders compile while you play

(2026-11-27: the terrain is now drawn in three passes - hit, ground, water - each a small program
that compiles in 5-12 s: "The terrain in passes" below. The text here was written for the one
~10 MB shader that took the driver two minutes; the lite build and the queue still work as described.)

The terrain shader is ~10 MB of SPIR-V; a driver needs a minute or more to compile it the first
time (afterwards it comes from `vibe_pipeline.cache` / the driver's cache). The game does not wait:

- `terrain_raymarch_lite.frag.spv` (`-DVIBE_LITE`): a small `main()` of its own, `shaders/terrain_rm_lite.glsl` (2026-12-25).
  The ground is where the full shader puts it (the patches' depth picture, else one walk along the ray); one colour by slope,
  height and snow, sun and sky, flat water, the volcano's own colours. Drawn until the full one is ready.
  **Size is compile time, and copies are size**: a driver pastes every call in, and the height formula is some 48 000
  instructions. The lite build used to run the full passes' five searches - 928 000 instructions, 4.7 MB, 116 s on an RTX 4080,
  while the game could not start. Now ONE call of `terrainM_lod` in one loop: 85 000 instructions, 0.5 MB, **2.2 s**; a cold
  start (`VIBE_TEST_COLD_COMPILE=1 VIBE_NO_PIPELINE_CACHE=1`) shows its first frame after 47 s, not 166. Never add a second call of it, or of `wc_stream_at`, there.
- The full pipeline and its two variants (summer, low-res) build in the background from
  `init_terrain_raymarch_pipeline`; `finish_terrain_raymarch_pipeline(0)` polls them every frame and
  the draw switches the moment the main one arrives. A HUD line says so meanwhile.
- The water-plane shader (mesh terrain only) also builds in the background and is never waited for.
- **One background build at a time** (2026-11-26; `vkpipe::build_graphics_pipeline_async`,
  `vk_pipelines.cpp`): the ground bake, full, low-res, summer, water - in that order, by priority.
  The driver's compiler takes 3-5 GB of RAM for one of these (measured on the RTX 4080: full shader
  +5 GB in use, low-res +4.6 GB, summer +3.4 GB); the five side by side took a first start to 15 GB
  in use / 21 GB committed. One at a time the peak is 6.6 GB in use / 11.6 GB committed, and the full
  shader is in no later (124 s alone against 148 s in the crowd; the ground bake, 14 s, goes first).
  The log says `[pipeline] background build <n> (priority <p>) took <s> s` for each. **The notice** (2026-11-27, `draw_compile_notice` in `loader_screen.cpp`, from `vkpipe::compile_status()`): a panel at the top while a batch of background builds runs longer than a second - what is happening in plain words, a bar by estimated time, "n of m", which one (the fragment shader's file name, a few said in words), the time left; "Shaders ready" then a fade. Nothing in it is a list: it is whatever the queue holds. Estimates: each build's last real compile time on this machine in `vibe_pipeline_times.txt` (next to `vibe_pipeline.cache`; key `<module>:<colour outputs>[v]`; only builds of 2 s or more are recorded), else 12.5 s per MB of SPIR-V (min 2 s). Log: `[pipeline] compiling <name> (<key>) - n of m, estimate s`, `... took s (estimate was s)`, `all n background builds done after s`. `VIBE_TEST_COMPILE_NOTICE=1` shows it with made-up numbers. The start-up wait (`finish_terrain_raymarch_pipeline`) shows the same n of m and time left. `VIBE_PIPELINE_COMPILE_JOBS=<n>` allows n at once. At shutdown
  the builds not yet started are dropped (`cancel_queued_builds`).
- **Three at a time again, with a memory guard** (2026-11-27, `vk_pipelines.cpp`): since the terrain is split into passes each build is small, so `compile_jobs()` defaults to 3. A second or third build starts only while the process's working set + 1.5 GB stays under `VIBE_PIPELINE_COMPILE_BUDGET_GB` (default 6); a build waiting for room looks again every 0.5 s (`memory_allows_another`, working set from `process_memory_mb`, `mem_log.cpp`). Measured cold (`VIBE_TEST_COLD_COMPILE=1 VIBE_NO_PIPELINE_CACHE=1`, RTX 4080, the owner's game running on the same PC; peak by `memwatch.ps1`): one at a time - all 5 builds done 119.5 s after the first started, the full ground shader in use after 101 s, peak working set 2.8 GB, private 8.4 GB; three at a time - all done after 62.2 s, the full ground in use after 62 s, peak working set 4.5 GB, private 10.1 GB. Meanwhile the game runs on the lite build (unchanged: the run's first frame came 31 s into the compile; the frame switches to each full build the frame it arrives).
- **A second landscape shader only where there is room** (2026-12-25, `shader_schedule.h` `starts_beside`, test `[startup]`
  "A second big shader build waits"): a shader of 2.8 MB and more (`is_big`) starts beside other big ones only with 3 GB free for each
  and 4 GB to spare; with that much free the budget above does not count. Sizes passed by hand (`FragmentFile::estimated_bytes`) must be
  the shader's real size. (Earlier that day each took 6 GB and a first start reached 17 GB: the copies below.)
- **One copy of the height formula per search** (2026-12-25; the owner: "building shaders take a long time. is that because of terrain?").
  A driver pastes every call in, so a pass's compile time goes by how often it CALLS the height (`terrainM_lod` and what calls it,
  48 - 56 000 instructions each) and the stream (`wc_stream_at`, 20 000), not by how often they run. Two calls become one in a
  loop marked `RM_ONE_COPY` that is asked for the next point (`raymarch_far`, `rm_patch_hit`, `rm_bed3_corner`, the stream's searches).
  Same points, same maths, same picture; compile times on the RTX 4080: hit 164 -> 55 s, bake 140 -> 80, water 195 -> 120, summer 133 -> 92.
  `terrain_hit_patches.frag` (`-DVIBE_PATCHES_ONLY`) is the hit pass without the march from the eye, bound while the patches draw the
  ground (`terrain_water_pass.cpp tp_hit`); the full one is built only after 60 frames without them. On the GPU it is the faster of the two.
  The ground shader the weather needs is compiled before the other one (`init_terrain_raymarch_pipeline`): the summer build, or with
  winter set the full one. A build now takes the driver 2 - 2.5 GB, so three run side by side where 13 GB are free. Cold start:
  first frame 46 s (was 166), the finished landscape 3.5 minutes after the launch (was 11), RAM at most 12.4 GB.
- **Smaller shaders, second round** (2026-12-25, evening): the same rule in the other big ones. Instructions with every call pasted in:
  `compose` 719 000 -> 101 000 (the planet the sky needs worked out once), lighting 228 000 -> 134 000 (`dl_rays.glsl`: one ray call in a loop),
  trees 277 000 -> 141 000 (`VIBE_VEG_MESH` / `VIBE_VEG_ONLY`: no roads, people, ships in a plant's shader), the ground's bake
  729 000 -> 567 000, the ground 893 000 -> 723 000. The ground also has a small build of its own that only reads the baked picture
  (terrain.md "Ground, read only"). The start no longer waits for the low-resolution march, which nothing used.
- **The water shader** (2026-12-26): 900 000 -> 408 000 instructions, 5.6 -> 2.8 MB, compiled in 29 s instead of 131 (first start, quiet PC: first frame 32.7 s, everything after 166 s - the two full ground builds, 79 and 92 s, were the longest then; with the next point 118 s, the ground 46). It worked the land out from its formula eight times
  (the hill in the mirror, the bed under a refracted ray, the bank, the flow's depth); those read stored heights now: `wt_stored_h` / `wt_stored_n`
  (terrain_rm_water.glsl: the home map, else the ground baked round the camera), and the stream's slope is one call in a loop.
- **The ground shader** (2026-12-26): summer 723 000 -> 526 000 instructions, with snow 787 000 -> 539 000. All the heights it asks of the
  formula (far normal, the snow's slopes, the bed under the surf) are worked out in one loop (`rm_h3_fetch`, terrain_rm_heightfield.glsl);
  the slope of a steep face comes with the hit record; the summer build holds nothing for pixels the reading build draws. A new
  height wanted per pixel: a bit in `want`, not a call of its own.
- **The build with snow is compiled when snow is coming** (`terrain_rm_request_variant(0)`, world_render.cpp: the first flakes, or a winter
  setting in; at start only in winter), not on every first start. Until it is there the summer ground is drawn.
- **The notice while shaders compile** (`loader_screen.cpp draw_compile_notice`): a small HUD card with a ring; `VIBE_TEST_COMPILE_NOTICE=1` shows its whole life in 24 s.
- **After a build: `bash tools/dev/warm.sh [<build>]`** compiles every shader into the tree's `vibe_pipeline.cache` with the player's settings, so nobody waits for them in the game.
- **The driver compiles again after EVERY start** (measured 2026-12-25, driver 621.01, RTX 4080): with every pipeline a hit in
  our cache (`VIBE_LOG_PIPELINES=1`), one of its threads is busy for the first four minutes or so in most runs, from the first
  drawn frame on, and the RAM in use goes up and down between 2.4 and 5.5 GB meanwhile; the game's own heaps stay at 1.2 GB.
  It is not a leak (four laps, `VIBE_LOG_MEM`). Without effect: the upscaler and frame generation off, the lite terrain, no
  pipeline cache of ours, an empty driver cache, `VK_PIPELINE_CREATE_DISABLE_OPTIMIZATION_BIT`. Compare RAM between runs only
  with `[mem-threads]` showing that thread idle in both.
- **Compiling without -O is worse**: the same shader as unoptimised SPIR-V (0.9 MB instead of 9.8 MB)
  took the driver past 14 GB for one build. Keep `-O`.
- Test hooks: `VIBE_TEST_COLD_COMPILE=1` (or `=<part of a file name>`) changes the SPIR-V header's
  generator word of every shader loaded, so no cache knows them - a first start on demand;
  `VIBE_NO_PIPELINE_CACHE=1` neither reads nor writes `vibe_pipeline.cache`;
  `VIBE_SHADER_OVERRIDE_DIR=<dir>` loads a shader of the same name from that folder instead.
  `VIBE_LOG_MEM=1` also logs the memory after each start-up step (`[mem] init ...`).
- `VIBE_LITE_TERRAIN=1` shows the lite build. When adding heavy code to the terrain shader, keep it
  after the lite blocks' `return` so the lite build stays small.

## Start-up: the timeline and what was done about it (2026-12-04)

The owner: "faster start-up/loading" and "the FIRST ever start takes very long". Measured before anything was changed; the numbers below are of the RTX 4080 machine at 1280 x 720 with other sessions building and the owner's game sometimes running beside it (+-1 s on a warm start, +-5 s on a first one).

- **How it is measured.** `[boot]` lines, always logged (`engine/boot_log.h`): seconds since WINDOWS CREATED THE PROCESS at `main`, `device`, `world`, `textures`, `start's shaders`, `init done`, `first frame`, and `everything loaded` (the first moment no streaming body runs and no shader build waits, held for two seconds), each with the working set. `VIBE_LOG_INIT=1` adds the steps inside (`[init-step]`, `[world-step]`, `[tex-step]`, `[jeep-step]`, `[veg-place]`). **A first-ever start on demand, without touching the player's caches**: `VIBE_CACHE_DIR=<empty folder>` (`engine/cache_dir.h`: every cache the game makes - `mesh/`, `tex/`, `lod_*`, `cluster_*`, `stream_*`, `sites/`, `regions/` - and the three `vibe_pipeline*` files go there) with `VIBE_REGION_DIR=<empty folder>` and `VIBE_TEST_COLD_COMPILE=1` (the driver's own cache knows nothing). **Rule: a new cache file is named through `cache_path()` / `cache_root()`, never a typed-in `"cache/..."`.**
- **What the time was (warm start, 19.5 s to the first frame).** Not the models: they have had binary copies since 2026-11-29 (the 60 MB `site.mesh` reads in 60 ms). Not audio (the clips are opened in under 50 ms before the device exists). The graphics device 3.8 s (the driver and the upscaler's plug-ins: not ours), **the forest's placement 3.9 s on one thread**, **textures 3.6 s**, the cars 1.3 s, everything else under 0.7 s a step.
- **The forest: tries judged on all cores** (`world_props.cpp place_vegetation`). 3 000 000 tree tries and 500 000 bush tries, each a question about the land alone (height, slope, water, roads, places, the forest map), were asked one after the other. A block of tries is now JUDGED on all cores (`judge_tree`, `judge_bush`) and the survivors TAKEN in the tries' own order for what depends on the plants before them (the occupancy grid, the caps); a taken tree draws its remaining random numbers from where the judging left its stream. 3.5 s -> 0.2 s, and the forest is the same to the last bit: `VIBE_LOG_INIT=1` logs `[veg-place] fingerprint` (2da902d75374b787 before and after). **Rule: nothing asked in `judge_*` may depend on `out`, `occ` or anything a taken plant changes.** `VIBE_VEG_PLACE_OLD=1`: one thread. `jobs::thread_is_low()` lets the helpers of the in-game replant stay at low priority.
- **Textures: begun before the device exists** (`world_textures.cpp early_texture_prep`). The 46 "procedural ground materials" were 5 kinds generated 46 times (the rock 28 times) - each kind is made once; they, the 14 scanned ground sets and the pictures the foliage step decodes are started on workers at the very start and only taken (uploaded) in `init_textures` (`g_tex_start_only`, `early_img_load`). The tree impostor bake (2.5 s on workers) starts when the placement ends instead of at `init_textures`, which waited for it - not earlier: begun before the placement the two fought for the cores. 3.6 s -> 1.0 s.
- **A first-ever start: 120 s -> 64 s to the first frame.** Where it was: 86 s of pipelines built one after the other on the main thread while fifteen cores did nothing (the main mesh shader 10 s, the lighting pass 6 s, the simple landscape 35 s, compose 14 s, the plants' 11 s), levels of detail and cluster hierarchies of 621 parts made in turn (11 s), the cars' (2.5 s), the models' text (3 s).
  - **The start's own builds, side by side** (`vkpipe::build_graphics_pipeline_startup`, `startup_builds_finish`; `vk_pipelines.h`): the 15 pipelines the first picture needs are asked for where they always were and built on the workers, up to 8 at once, ahead of every background build; `VulkanEngine::init()` waits for them at its end (the loading screen keeps moving) and sets the members. RULES in the header (main thread, the member stays put, nobody reads it before the finish). After the finish the call is the plain build. `VIBE_STARTUP_BUILDS_OLD=1`: as before. What now bounds a first start: the simple landscape shader is ONE compile of 36 s and can only be asked for once the pipeline layout exists (24 s in). **Next step if it must be shorter: make that layout before `init_world`, so its compile runs under the world's 20 s (about 64 -> 45 s); and a smaller first-start landscape shader.**
  - **Levels of detail for many meshes at once** (`prepare_mesh_lods_many`, `mesh_lod.h`; `init_castle_meshes`, the cars' `add_groups`) and the static parts' cluster builds side by side (`init_static_clusters`). All cores when the first one had to be MADE, six threads when it was read (more made a warm start slower: the impostor bake has the other cores).
  - **Can a filled cache ship in a release?** The driver's pipeline cache (32 MB after a first start) is only valid for the same GPU and driver version: shipping one helps nobody else. The models' cooked copies could ship (243 MB, saves 3 s of a first start); levels of detail and clusters 150 MB (saves about 5 s); the packed textures are 1.3 GB and stay made on the player's machine. Nothing of it is shipped today: **a release cooks on the first run** (`tools/release/stage.sh` is unchanged; it packs every `.mesh` part as its own `.pmesh`).
- **Cooked models: `.vmk`** (`game/mesh_pack.h` "cooked models", `meshcook::`; tests `[mesh_cook]` in `tests/test_asset_pack.cpp`). The binary copy of a model now has a format version and a header that is checked before the file is read: magic, version, the source's key (size and time of writing of every part), a table of groups (name, counts, bounds, offset), then the arrays - one read. Another version, another source, a cut file: refused, cooked again. Lives in `<cache>/mesh/<hash of the path>.vmk`; the `.vmc` of the format before is deleted when its model is cooked. `VIBE_LOG_MESH_COOK=1` (stdout): read or cooked, and the milliseconds. `VIBE_NO_MESH_CACHE=1` as before. NOT in the file: the levels of detail - they are made from a part AFTER its materials have scaled its uvs, so they stay in `lod_*.bin` by the part's hash.
- **A model's text in parts** (`meshcook::part_path`, `meshpack::read_any`): `x.mesh` may go on in `x.2.mesh`, `x.3.mesh`, each begun at a group's start once the part before it passed 40 MB. `assets/rocket/site.mesh` (60.5 MB) is now 42.0 + 18.5 MB and `levels/city/gasstation/gasstation.mesh` (53.0 MB) 43.6 + 9.4 MB - byte for byte the old file when joined; no file of the repository is over the host's 50 MB advice. The two Blender scripts write that way (`tools/mesh/mesh_parts.py`: also deletes parts a smaller write no longer needs - **a stale part would be read as more of the model**); an existing file is cut by `perl tools/mesh/split_mesh.pl <file>`. **Rule: a script whose model passes 40 MB writes through `MeshParts`.**
- **The first part says how many parts there are (2026-12-09, agent "floor"; the owner: "There is no floor in the bar at the sea. It's gone.")**. The cause was not the loader: commit 31fa8380 deleted `levels/city/places/beach/beach.2.mesh` as "an unused 30 MB beach model". It was the SECOND PART of `beach.mesh` (143 of its 390 groups, 172 018 of 421 164 triangles: the bar's deck boards, the pier, the stairway down the bluff, the boardwalk, the lifeguard's tower, the neon signs, the dressing, dunes and rocks). A missing part read as a shorter model, so nothing said a word: the game logged "main is in: 247 parts, 249146 triangles" and went on, and no test knew the file. The file is back (byte for byte the one of 31fa8380^; `beach.mesh` itself never changed). **So that it cannot happen silently again**: the first part's first line is `parts <n>` (`meshpack::read_text`; a packed copy carries it in its last 8 bytes, `PRT1` + the number - an older reader stops before it), written by both writers (`tools/mesh/mesh_parts.py`, `tools/mesh/split_mesh.pl`) and present in the three models in parts (the launch site, the service station, the beach). `meshcook::parts_whole` compares it with the files that are there; `load_mesh_groups` asks at EVERY load (also when the cooked copy is taken) and reports through `meshcook::report` - the game's log as `ERROR [mesh] ... names 2 parts and only 1 are there: THE MODEL IS INCOMPLETE - <file> is missing` (`main.cpp` points it at the log; tools print it), `vibe_meshpack` refuses such a model (a release cannot be staged from it), and `read_any` reads no more parts than named (a stale part is no longer "more of the model"). What is left of an incomplete model is still drawn. Tests (`[asset_pack]`): the count read from text and packed copy, a missing and a stale part, and **every `.mesh` under `assets/` has all its parts and no part file without a first part that counts it**. The packages' test (`[package]`, "every shipped package is whole") now reads every part of a model and also requires that **every group of every stream is drawn by some level or detail line**; the loader warns once per group for a group no line draws and for one without a material line (`[packages] ...`). **Rule: `x.2.mesh` is never a model of its own - before deleting a model file, look for `parts` in `x.mesh`.** Checked for the same class of loss in the other converted places, model files at 0a063924 against now (groups / triangles): airfield 68 / 191 863, its vehicles 7 / 2 664 and markings 1 / 1 177, mall 111 / 33 986 and its inside 66 / 48 281, power station 700 / 309 884, quarry 41 / 71 441, works depot 45 / 66 511, service station detail 146 / 80 900, the five house designs and their rooms: all the same; Shoreside's street 18 / 9 534 -> 82 / 11 142 (the house numbers of the deleted `digits.mesh` are in it now). Only the beach had lost anything. The "batched draws' shared buffers are full" line of the same log is not a loss: a part with no room in the shared buffers is drawn one by one that frame (it only misses the batch flag, `mesh_part_cull.cpp`), the buffers grow the next frame (they did: 4 M vertices, 8 M indices 1 s later). **Open, a fault of its own (not the lost part): the parasols' white gores are not drawn** - only their ribs and hanging edges show, the coloured gores are there; with `VIBE_NO_PART_LOD=1` the white ones are drawn (picture pair `floor_parasol` / `floor_parasol_nolod`), so a model level of the groups `beds<n>.f_white` (sunbed cushions and parasol cloth of a whole band in one group) has lost the thin cloth and is picked at close range. Not fixed here; to try: `nolod` on the cloth materials, or the level choice by the part's own distance.
- **Before / after** (seconds since the process was created; RAM = working set):

  | | before | after |
  |---|---|---|
  | warm start, first frame | 19.5 - 20.3 s | 13.7 - 14.4 s |
  | warm start, everything loaded | 19.9 s | 14.1 - 14.7 s |
  | first-ever start, first frame | 120.0 s | 64.1 - 67.1 s |
  | first-ever start, every shader in | 229 s (109 s after the first frame) | about 215 s (150 s after the first frame: the same compiles, the game playable meanwhile on the simple landscape) |
  | RAM at the first frame, warm | 3.45 GB | 3.36 GB |
  | RAM at the first frame, first-ever | 7.4 GB | 4.2 GB |
  | video memory at the first frame | 4.5 GB | 4.7 GB (run to run) |

- **Streaming hitch, driving** (`build/trshot/load1_drive.cfg`, a dolly at 29.8 m/s on the ground from the launch site past the station to the airfield and on, `VIBE_LOG_FRAME_TIMES=1`, frames 601 .. 5101, one run): 2 frames over 16.7 ms, none over 25; the worst 20.3 ms, all of it in `present`. The airfield's model (412 773 triangles) and the station's fine detail came in during the first 600 frames, which that counter leaves out.
- **NOT done - the larger half of the wish.** The level's own buildings (launch site, station shell, tower, hospital, pavilion, chapel: `world_.meshes`, 621 parts, 1.4 M triangles, with their ray-tracing structures) are still all made at start-up. The airfield, the quarry, Shoreside, the station's fine detail, rocks and plants already stream. On a warm start the buildings cost about 1.2 s (0.45 s reading and dressing, 0.35 - 0.7 s parts and clusters, the BLAS builds in `init_rt` 0.3 s) and roughly 1 GB of the working set at its peak; streaming them means moving each place's meshes, colliders-before-visuals, doors, glass, lamps and cluster parts behind one loader as `airfield.cpp` does - a round of its own, per place. Audio is not streamed (nothing to win at start-up: measured above). The remaining warm time: device 3.9 s, the world 5.9 s (cars 1.3 s: every kind of car is loaded and cut for damage at start - the next candidate for "on first use"), textures 1.1 s, shaders and effects 1.9 s, the first frame's own set-up 1.2 s.

## Places stream (2026-12-04, second round of the start-up work)

The owner: "every object has a simplified version loaded at start, replaced by higher detail through the streaming engine, and unloaded when not needed". State and rules at the top of `vk_engine/state/place_stream.h`; the code is the last part of `castle_mesh.cpp` (`PlaceStreamState::`).

- **Which meshes.** Every mesh a content function pushes into `world_.meshes` whose box's middle lies in the outline of a place of `levels/city/world/home.places` belongs to that place's stream (the smallest outline that holds it; not an outline of a square kilometre or more). **Nothing names a place in code: register the place, push its meshes into `world_.meshes`, and it streams.** Today: launch_site 343 parts / 375 000 triangles, service_station 32 / 291 000, tower 11 / 117 000, hospital 18 / 102 000, office 12 / 36 000, houses 10 / 9 000, castle 2 / 14 000 - 428 of the level's 621 parts, 944 000 of its 1 398 000 triangles. Resident as before: what stands in no place (the castle's own stone on the rock, bridges, lamp posts, gravestones), glass (the glass pass holds on to its part), what sways, plants, and a part with no coarser level worth having. A place with a loader of its own (airfield, quarry, Shoreside, the works depot, the station's fine detail) keeps that loader.
- **The far version.** At start-up a streamed part is only the coarsest of its levels of detail that stays within 0.45 m of its surface (`kFarError`), with only the corners that level uses, as a mesh part of its own with its own levels and ray-tracing structure - a far building still casts its shadow and is in the far cards. 214 000 triangles stand for the 944 000. Fine detail (`LevelMesh::show_m`) has no far version. From 90 m the station's far version differs from the whole one by a parasol and a few small things (`load1_stfar.png` against `load1_st.png`; `VIBE_PLACE_FAR_ONLY=1` shows it from close by).
- **Coming in, going out.** Within 420 m of the box round the place's parts their levels are read on a worker (`jobs::Background`), then the parts are made on the main thread, 60 000 triangles a frame; uploads and BLAS builds are not waited for (`mesh.h` "asynchronous uploads"), and a part stands in for its far version once its ray-tracing structure is built. Beyond 560 m the parts are given back (freed 12 frames later). The places within 420 m of where the player starts are whole before the first frame (`prime`, from `build_castle_mesh_blas`: 400 parts in 66 ms).
- **Collision before the picture - by construction.** Colliders (`world_.aabbs`, bodies by 128 m cell: `static_cells.h`), lamps, doors (`*.doors`: their own kit near the eye) and nav files never depended on a mesh being on the graphics card and are not streamed: a walker, a car, an NPC, the server module or a late joiner finds every place solid at any distance.
- **What had to know.** A part keeps its slot in `castle_meshes_` (one that is not in has no vertex buffer): `mesh_parts_now` and the far cards take `PlaceStreamState::shown(slot)` - the part, its far version, or nothing; `build_mesh_part_blas` and the loose objects' craters skip a slot without buffers; the static clusters keep their index lists (they are over the part's own corners and fit the part made again). **Rule: code that walks `castle_meshes_` itself must ask `shown()` or test `mesh.vertex_buffer`.**
- **Measured** (RTX 4080, 1280 x 720, other sessions at work). A dolly at 60 m/s from the airfield past the station and the launch site to the tower and the hospital and on (`build/trshot/load1_drv2.cfg`, 9000 frames, counted from frame 601), streaming on against `VIBE_NO_PLACE_STREAM=1`:

  | | places stream | everything whole (before) |
  |---|---|---|
  | a place in, from asked to whole | station 64 ms, launch site 135 ms, tower 41 ms, hospital 33 ms, office 28 ms, houses 12 ms | - |
  | frames over 16.7 ms / over 25 ms | 11 / 1 | 8 / 1 |
  | worst frame | 30.4 ms (frame 4167) | 30.2 ms (frame 4167: the same frame, not a place) |
  | engine's video memory, all places far | 3416 MB | 3543 MB |
  | engine's video memory, 600 frames in (airfield) | 3552 MB | 3743 MB |
  | working set at the first frame, start at the tower | 2.73 GB | 3.36 GB |

  No frame over 16.7 ms falls on a place coming in beyond what the same drive shows without streaming. The saving is about 130 - 190 MB of video memory: the parts are not large against the textures and the plants.
- Hooks: `VIBE_NO_PLACE_STREAM=1`, `VIBE_PLACE_IN=<m>` (out = 1.33 x) / `VIBE_PLACE_OUT=<m>`, `VIBE_LOG_PLACES=1`, `VIBE_PLACE_FAR_ONLY=1`.
- **Not done**: the CPU copy of every mesh stays in memory (glass, craters and the reload read it; it could be dropped and read again from the cooked `.vmk`); the level's meshes are still all READ and dressed at start (0.45 s) - reading a place's model only when it comes near needs each content function split in "colliders, lamps, doors" and "meshes"; a player who is set down far away (a teleport, a spawn) sees far versions for the tenth of a second the place takes; glass does not stream.

### The first-ever start, second round: 64 s -> 52 s (2026-12-04)
- **The early pass** (`vkpipe::set_early_pass`, `VulkanEngine::init` before `init_world`): `init_descriptors` makes only the scene set's LAYOUT (it needs nothing but the list of bindings), `init_pipeline` runs there (it needs that layout only), and `init_terrain_raymarch_pipeline` asks for the two first-start landscape builds - so the 28 - 36 s compile of the simple landscape and the 12 s of the mesh shaders run under the world's 20 s instead of after it. With a filled cache it costs nothing (warm start unchanged). `VIBE_NO_EARLY_SHADERS=1`: the old order. Measured: first frame 64 - 67 s -> 54 s (landscape early) -> 52 s (mesh shaders too). What bounds it now: the world itself takes 22 s on a first start with eight compiles beside it (models' text 3 s, cars 6.5 s, parts 8 s), then the lighting pass (12 s, asked for only after the textures) and compose.
- **Cars**: a kind's body cut for its pieces is kept while the car list is made (`g_body_cut_cache`, `jeep.cpp`) - the same cut for every colour of a kind, five of the seventeen cars: 1.3 s -> 1.05 s. **Not done: loading a kind on first use / on a worker** - every kind is in the traffic's pool from the first frame, and `jeep_load` makes GPU parts, damage models and physics shapes in one pass on the main thread; it has to be cut in a CPU half and a GPU half first.
- Checked with streamed places: `vibe_server.exe levels/city/world/home.server.level 10 3` (100 steps, sane); a host and a client at the station (`load1_lan`).

## Texture streaming and the optimisation round (2026-12-03)

### Texture streaming
- **What**: a streamed texture keeps in video memory only the mip levels somebody needs. The rule is `src/engine/tex_stream.h/.cpp`
  (no Vulkan; tests `tests/test_tex_stream.cpp`, tag `[texstream]`): NEED (a texture is raised to the level its nearest user asks
  for - `lod_for`: distance, a pixel's angle, the surface's texture repeats per metre `uv_per_m`, the sampler's bias and
  anisotropy), BUDGET (the resident sum never passes the budget; when everything asked for does not fit EVERY texture gives up
  the same number of levels - `pressure`), HYSTERESIS (a level is let go only after 6 s of not being needed by a clear margin, or
  at once to make room; pressure comes down only when the sharper state fits in 85 % of the budget), NO HITCH (two loads at a
  time; nothing waits).
- **The GPU side** (`vk_engine/core/tex_stream_gpu.cpp`, `tex_stream_tick` once a frame after the culls; file reading and uploading
  `engine/texture.cpp texture_stream_*`): a worker reads the wanted levels out of the packed file (`.vtex`, `engine/tex_pack.h`)
  into a staging buffer and creates the new image; the upload goes through `gpu_async_submit`; when the GPU is done the slot's
  descriptor is rewritten (bindings 3 / 4 / 12 are UPDATE_AFTER_BIND, so no wait) and the old image is freed some frames
  later. The sampler's lowest level is then eased in (a small pool of samplers with a clamped `minLod`, 5 levels a second):
  no pop. At start-up a streamed texture loads only its tail (levels of 256 texels a side and smaller), so nothing of the big
  levels is read before somebody needs it.
- **Which textures**: the fixed slots listed in `by_need_slot` (buildings, rooms, shop, station, vehicles' and people's sets,
  the wall relief heights) - what a mesh part, a brush or a moving object uses, so a need can be worked out. Pinned whole
  (not streamed): the ground's material arrays, leaf / bark / plant atlases, the baked pictures, anything nobody tracks.
  **Rule for a new slot**: add it to `by_need_slot` only when every user of it is a mesh part, a brush or a dynamic prop;
  a texture sampled by a shader on its own (a full-screen pass, the ground) must stay pinned.
- **The rocks' pictures** (2027-01-01; kinds 4, 5 and 6 of the GPU side): 124 baked pieces (form, height, shade; 3 layers each), 33 photographs and their
  fine normals were five array textures that lay whole in video memory wherever the eye was, 470 MB. They are a texture each now, read as tables of
  textures (`shaders/rock_pictures.glsl`, scene bindings 76, 85, 86). Who needs what: `rock_scans.cpp rock_pictures_near` goes over the rocks that stand
  round the eye (and round the next film shot's), `engine/rock_pictures.h photo_of` says which photograph a piece wears - **the twin of `rk_scan_place` in
  `rock_breaker.glsl`: change both** (`[rockpictures]` reads the shader's numbers). A rock asks for 1.5 levels more than its pixels need, so that the finer
  one is there before it is seen. The files are as they were (`RKB1`, `RKP1`: plain levels one after the other); `TextureStreamSource::at` is where in
  the file a picture's levels begin.
  Measured, 3440 x 1400: textures 2128 -> 1548 MB in the same six views, GPU times and pictures the same (what differs is what two runs of the old one
  differ by); on a jet flight and a drive no rock was seen coarser than a pixel once the walls stood. `VIBE_LOG_TEX_STREAM=1` counts that.
- **A building's own textures were put back whole** every frame after the start (the tick asked `by_need_slot`, which knows only the fixed slots, and so
  pinned every `place/...` texture from 2026-12-27 on). It asks the texture itself now (`Tex::by_need`): they leave when nobody is near.
- **Packed copies**: a texture streams only from a packed file with all its levels. The run-time cache (`engine/tex_cache`)
  now also keeps plain RGBA8 level files for the maps BC7 is refused for (normal maps under the quality bar, 1024 a side
  and more), in `cache/tex/` (the folder grew from about 0.7 to 1.3 GB; it is made on the player's machine, a release
  ships nothing of it). A texture seen for the first time loads whole and streams from the next start.
- **Settings**: `tex_stream` (on), `tex_stream_budget_mb` (1536; the engine also keeps to what the driver says is free),
  `tex_stream_bias` (levels coarser everywhere), in the graphics menu.
- **Hooks**: `VIBE_NO_TEX_STREAM=1` (everything whole, as before), `VIBE_LOG_TEX_STREAM=1` (every load and drop, a summary
  every few seconds, slow ticks), `VIBE_TEX_STREAM_BUDGET=<MB>`, `VIBE_TEX_STREAM_NO_FADE=1`, `VIBE_TEX_STREAM_TAIL=<px>`,
  `VIBE_TEST_DOLLY_GROUND=<m>` (the test dolly follows the ground at that height: a drive without a car).
- **Measured** (RTX-class card, 1280 x 720, coast highway drive past the station to Shoreside, on / off back to back, twice):
  sampled textures at start 1455 MB against 1975 MB; the 96 streamed textures 469 - 606 MB resident of 976 MB whole
  (most at Shoreside, inside the houses); the tick 0.1 - 0.25 ms; first frame 21 - 22 s either way (start-up is not the
  textures' reading). No slow frame of the drive had the streamer in it; the slow frames there are (water sim stalls of
  about 40 ms, spray, NPC steps) come in both runs and do not fall together with loads.

### People and effects stream too (2026-12-24)
The owner: "low memory footprint", "everything as a simple version far away, whole near, given back when far". What was loaded
whole at start and kept, and is not any more:
- **The people's two atlases** (slots 55 skin, 56 wardrobe; four pictures of 8192 x 12288, 417 MB): by the distance of the nearest
  person drawn, of any kind (`people_nearest_m`; the player's own arms count as 0.35 m). Texels a metre measured on the
  cast's meshes: skin 2600, hair and eyes about 9000, cloth 1000. Never under level 3 (2 MB each). **The shaders count in the
  atlas' WHOLE size** (`mh_atlas_size`, `hit_surface.glsl`): `textureSize` is the size of the levels that are in.
- **Face shapes** (`people/face_morph.cpp`, `FaceMorphState::Pack`): 97 MB on the card and a 260 MB peak at start for four moving
  faces. A person's shapes are read on a worker when they are among the ten nearest with a detailed head; the pack longest
  unused makes room. Until they are in, the face is moved by its bones, as from further away.
- **The car kinds' geometry** (2026-12-25; `jeep.cpp` "THE CAR KINDS' GEOMETRY STREAMS", the distances `engine/vehicle_stream_rule.h`,
  tests `[vehicle_stream]`): every model folder is read at start and kept packed in RAM; the card has a kind only while a car of
  it is around. Fetched from 480 m by a worker, uploaded within the frame's budget, drawn to 300 m, given back 20 s after the last
  one is beyond 600 m. **Two versions:** farther than 140 m (back beyond 190 m) the card holds the far one (`mesh_lod.h far_version`:
  the coarse levels within 4 cm, as a mesh of their own); the other is made beside it and takes over when the card has it. A car
  suddenly within 60 m gets the whole one in the same frame. All distances grow with a scope's zoom. **A car's record is a copy**:
  it is refreshed by `vehicle_gen` (`resolve_vehicle_part`), so never keep a kind's buffers anywhere else. A new model folder needs
  nothing: it gets a number of its own. Hooks `VIBE_LOG_CAR_STREAM`, `VIBE_CAR_KEEP_S`, `VIBE_CAR_NO_FAR`, `VIBE_FULL_FLEET`.
- **The cars' miniatures** (2026-12-25, the owner: "should we not draw further the cars? very simple variants"): beyond 300 m, to 2.5 km,
  a car is one or two small meshes (its painted skin, the rest; `mesh_lod.h miniature_mesh`, about 500 triangles each) in the colour it
  has now, always on the card. ALL of the traffic is shown so (`show_car_miniatures`), also the cars no model is lent to (from 120 m
  on): before, those could not be seen at all by day. They are made after the start on one worker, a kind at a time; no
  ray-tracing structure. `VIBE_NO_CAR_MINI=1`: none.
- **Smoke** (`smoke_volume.cpp`, `smoke_tracers.cpp`): three grids and the particle layer, 209 MB, made on a worker when something
  smokes and given back 30 s after the last of it. The first moment of a smoke is without its volume.
- **Tree pictures' normals**: without their largest level (162 -> 41 MB): the colour atlas and the light on a tree under 60 pixels do
  not show it. `VIBE_TREE_NORMAL_FULL=1`: whole.
- **The equipment atlas** (`terrain/kit_atlas.cpp`): BC7 (64 -> 16 MB), packed on the player's machine in the first run. `VIBE_KIT_RGBA8=1`: as before.
- **The ground's old sun-shadow map** (`render/terrain_shadow_bake.cpp`): one lit texel while nothing reads it (the ray-marched
  ground without raster grass); its worker and its copy of the heights are not made either. The game loop makes the real one when a
  setting asks for it. 33 MB on the card, 64 MB of RAM.
- **The driver's pipeline cache file** starts anew over 128 MB (was 400): it is held in RAM as a whole, more than once, and
  most of a big one is shaders of older builds.
- **Copies of meshes in main memory** (`engine/packed_mesh.h`, tests `[packed_mesh]`): what is on the card and needed again only now and
  then waits losslessly packed, about a third of its size, and is unpacked where it is asked for:
  - a car kind's parts (`state/car_damage.h` `Part::spare`): at the kind's first blow (by the binding worker) and at the first shot near one
    (`Model::sheets`, on the game thread, a few ms once a kind);
  - every level of the rock kits (`rock_formations.h` `Lod`; `whole()` unpacks): by the worker that prepares the level for the card, for
    the walker's triangles and the picture of the tops.
  The mesh that comes back is the same bit for bit: the caches that go by a mesh's contents still find it.
- **The ground's baseline heights** (`engine/terrain_baseline.h`, tests `[terrain][memory]`): only the tiles that were dug or drawn on are
  kept, not a second whole map (66 MB). **Whoever changes `terrain_data_.heights` calls `terrain_base_.before_edit(...)` first.**
- **Sounds** kept decoded are 16 bits a sample (`audio.cpp`); **the map's pictures** and **the bodies' ray-traced copies** are not kept
  beside the card's (of the bodies 28 bytes a vertex stay, for those on the ground: `RtBodyPoint`).

### One director for all streamers, and models in tiers of detail (2026-12-25)
Every streamer had its own distances, its own share of the frame and no eye for the others. What they share is now decided once,
in `engine/stream_director.h` (no Vulkan; tests `[director]`); a streamer still knows best what its things look like near and far.
- **Where the camera will be** (`Motion`): the evened speed, 5 s ahead, at most 900 m; nothing under 9 m/s. Places and packages
  measure to the way of those seconds (`swept_box`, `swept`), what is DRAWN still goes by where the eye is. A move of over 120 m in
  one frame is a jump and has no way ahead. (By the speed it was wrong: a short frame after a long one shows twice the speed, the
  way ahead was lost for a moment and the castle's grounds were loaded five times in three seconds.) What came in stays 8 s.
- **Whose turn it is** (`Turns`): one budget a frame for places, packages, roadside, cars and people: 3.5 ms, 2.5 after a frame over
  16.7 ms, 1.5 after one over 23. The most urgent piece first; nobody with work waits more than 6 frames.
- **Is there room** (`Room`): textures give way first. When less than 700 MB would be left for them the distances of places,
  packages and tiers shrink by a tenth a second, to 45 % at least; they grow back slowly once there is over 1100 MB.
  `VIBE_VRAM_LIMIT=<MB>` tries a small card out on a big one.
- **Models in tiers** (`engine/chunk_store.h`, tests `[chunks]`; `package_stream.cpp` `p_make_tiers`, `pkg_tiers_tick`): a place's
  model is cut into room-sized blocks, and a block is on the card whole, from its quarter level on, or from its sixteenth on, by the
  level that is drawn of it. The arrays come from one compressed file per model, `cache/chunks/<package>_<file>_<sum>.chunks`, made
  by the worker that first reads the model; nothing is kept in RAM. A finer tier is asked for at 0.7 of the distance it is first
  drawn at, given up only when it is not needed at half the distance either. The new one takes over when its ray-tracing
  structure is built, so there is no frame without the block or its shadow. Left whole: glass, cloth, lit parts, plots' designs (below),
  parked cars, the shooting range. A far group's card is known by `CastleMeshGpu::chunk_key`, not by the buffer, and stands
  through a change of tier.
- **Designs on plots come in one design at a time** (2026-12-30; `place_package.h` `Stream::kDesignNear`, `PlotRules::near_read`, tests
  `[plots]`): until then every tower of a quarter came in whole, with its shops and lobbies, from 5.4 km on, and nothing of the quarter was
  drawn before the last of them was there. Now `plots` is a quarter's FAR models (plain walls and boxes of all designs, a hundredth of
  the triangles; only those groups of a file are read: `mesh_pack.h` `read_some`). A design's shell and its props are two streams each, which go
  by the distance to the nearest of ITS plots: read 35 % (120 m at least) beyond what they are drawn to, given back a little further out.
  Four of a package are read at a time, whichever is needed soonest. A plot stands as its plain model until its shell is in, and
  fades over. Measured at Neo City (a jump from home, 1720 x 720, 30 December 2026): the own
  quarter drawn after 0.6 s, all its walls whole after 0.9 s and everything in after 1.4 s, where all of it came at once after 3.4 s;
  113 files with 2.21 million triangles instead of 23 with 3.12 million.
- **Solid boxes needed at once are made side by side** (`physics_world.cpp` `static_stream`): who lands in a city of a few thousand boxes has the
  cells round his feet before anything asks for them, their shapes made on the frame's workers instead of one after the other.
- **What keeps its distance whatever the memory:** the files a package's farthest level is drawn from. There is nothing behind
  them; at 45 % the tower and the hospital would drop off the skyline.
- **A block that cannot be read** has its model given back and read again (which makes the file again), twice at most.
- **Caches that go by a mesh's buffer** see a change of tier as another object: use `CastleMeshGpu::chunk_key` when it is not 0,
  and `lod_whole`, not `index_count`, for how heavy a mesh is.
- **Measured** (120 m/s at 60 m over the coast road, 4900 frames, two pairs in turns, off -> on): the places' geometry on the card
  274 / 272 -> 118 / 118 MB (what the distance needs: 56-60), all streamed geometry 429 -> 275 MB; mean frame 8.7 / 8.9 ->
  7.2 / 7.9 ms, worst 72 / 91 -> 34 / 39 ms, frames over 25 ms 8 / 14 -> 3 / 7. At 250 m/s: worst 27 ms, the castle's grounds loaded once.
  With `VIBE_VRAM_LIMIT=4600` the engine stays under 3.2 GB (4.3 without). The engine's PEAK is the same with and without tiers
  (4.26-4.28 GB, in town): what is there is not in tiers yet.
- **Also in tiers (the same day, second part):** the ROADSIDE (`highway_furniture.cpp`: a stretch is made again at other tiers and
  exchanged as a whole, 20-43 MB held instead of 53-79), the PARKED CARS of the places (a kind's model by its nearest car),
  the AIRCRAFT (`state/tier_pool.h`: templates drawn through copies, each copy says how far off it is; 12.6 -> 2-3 MB), and the level's
  heavy meshes that stand in no place - the bridges - which stream as a place of their own each (43 -> 32 MB on average). A structure that
  copies take field by field (parked cars, aircraft) is not compacted (`state/part_blas.h`). The plots' houses were measured: nothing to win.
- **Not in tiers:** the driven car kinds (two versions, whole within 140-190 m: `vehicle_stream_rule.h`), the largest rest.
- **The home tile's two height maps** (`state/height_maps.h`, 64 MB each when whole): the delta is a SPARSE image with memory only for the
  64 m blocks where something was dug or sculpted (17 of 1089: 1.1 MB); a block gets its memory with its first crater. The full
  heights are held at a quarter of the resolution (4 MB) while the camera is over 700 m from the tile, whole again from 450 m, exchanged without a wait
  (performance.md "What stuttered in a drive", 8). The shaders know nothing of it. Half floats were measured before and are not good enough (errors of 8 mm show as dark patches).
  `VIBE_HEIGHT_MAPS_WHOLE=1`: both whole.
- **The last stutters, looked into (2026-12-25, flights at 120 m/s):** (1) a change of the render resolution by "hold frame rate" costs about
  125 ms in two frames: frame generation off and the swapchain made again (20 ms), the targets (13), then about 60 ms in the light pass's record,
  most likely the denoiser starting anew (its maker's guide: no dynamic resolution). It cannot be made cheap, so it is
  made rare: more resolution only when the view stands still (or after 45 s of room), and straight to the size that fits
  (`performance_budget.h`, `upscale_plan.h`). (2) A building with much glass took 10-13 ms per glass part to match its panes with every
  building's colliders: now with the thin boxes near it (`glass.cpp` `glass_take`). Frames over 25 ms: 7 -> 1. Left: single waits of ~25 ms for
  the people's simulation (`+npc-sim-wait`), cause unknown.
- Switches: `VIBE_NO_DIRECTOR=1`, `VIBE_NO_CHUNK_TIERS=1`; `VIBE_LOG_PLACES=1` counts the blocks in each tier;
  `VIBE_LOG_GEOM=<n>` says every n frames, by source, how much geometry is held and how much this distance needs.

### Fast travel: loaded behind the black, not in view (2026-12-31)

A journey between two travel spots goes black for a moment (`menu_nav.h` `Travel`). The picture used to come back when the *level's*
places were in; the streamed packages were not looked at, so at Shoreside houses, fences and rooms came in over the first 0.7 s, in 31
frames of over 20 ms.

- `PackagesSys::pkg_near_waits(120 m)`: the black also waits for every package file within 120 m of the player (at most 4 s in all, as before).
- While it is black no frame is watched, so `director::the().unseen` (set by `menu_travel_tick`) gives the streamers 18 ms a frame
  instead of 6, bigger batches, and `jobs::background_rush` twice as many loading bodies.
- `p_cut_blocks` keeps the triangles in order while it halves a model, instead of sorting them again after: the same blocks to the byte
  (no new file in `cache/mesh`), reading the tower 514 -> 130 - 190 ms on its worker. That helps every arrival, by car too.

Four journeys, frames over 20 ms in the 12 s after the picture is back: Shoreside 31 -> 9, tower 2 -> 4, chapel 2 -> 1, hospital 3 -> 1. The
black lasts 0.66 - 1.1 s (was 0.53 - 0.69; 1.3 - 2.3 s before the cutting and the batches were made faster).

### Cinematic scenes: nothing comes up in view (2026-12-26)
A story scene and the film camera cut between places and use longer lenses than the player's eye, so what loads late is seen. While one has
the picture (`Director::cinema`, set every frame by whoever does):
- **Twice as far** (`Room::most` = `kFilm`): places, packages, tiers and roadside are asked for at half the distance they have. Only with over
  1100 MB to spare for the textures; it goes back at 700 MB, and at once when the scene ends. The wild plants stand twice as far too.
- **The next shot as well** (`director::Second`): from 3 s (story) or 4 s (film camera) before a cut of more than 25 m, every streamer - places,
  packages, roadside, cliffs, sandstone, loose stones, boulders, river plants, the service station - measures to the camera or to the next shot's
  lens, whichever is nearer: it loads round both and lets go of nothing near either. What is missing round the camera comes first.
  A new streamer that goes by the eye should ask `the().second.nearest(...)`. Not in it: the road field and the regions' height tiles, which are one window round the eye.
- In play neither costs anything. `VIBE_TEST_CINEMA=1` gives the first to any camera; `VIBE_NO_DIRECTOR=1` turns both off.

### The optimisation round: what the reference game does and what we do
Read from the reference game's shaders (`dev/cd-shaders` notes). Already here before this round: depth pre-pass, the
occlusion pyramid, GPU culling with indirect draws, the light grid, dynamic resolution, shadow maps drawn in turns, a
compact G-buffer, the block-compressed ground cache, tree impostors, the radiance cache (one pixel in sixteen traces).

| technique of the reference game | here | state |
|---|---|---|
| textures by need under a budget | was: everything whole | **done** (above): about 0.5 GB of video memory |
| clouds marched at a fraction of the picture | was: every sky pixel | **done**: `cloud_res` 0.5 (a quarter of the rays), sky fill 0.51 -> 0.28 ms with clouds in half the view, 0.34 -> 0.20 ms on a fair day; hook `VIBE_CLOUD_RES=<0.25..1>` |
| lighting rays at half or quarter rate, joined up by depth | **done 2026-12-05 for the sun's shadow and the occlusion** ("The visibility pass": one pixel of each 2 x 2 a frame, by tiles, `lv_quarter`) | forest -25 %, FSR path -20 to -54 % of the lighting; not done for the lamps. The BOUNCE light is bounded another way since the third look below: a fixed share of pixels feeds the cache in turn, 1.3 - 2.3 ms -> 0.1 - 0.4 ms |
| bounce light: a fixed share of pixels traces a frame, in a regular turn; stored light carries the rest | done 2026-12-03 (`gi_cache_blocks`, `gi_cache_feed1`, `gi_cache_calm`; default on) | lighting pass -25 to -38 % standing still, -25 % walking at night |
| local lights: a tree, one weighted pick, neighbours' picks, one shadow ray | already here (2026-11-30, `light_list.glsl`), at full resolution | 1.7 ms of the station's night; half resolution not done |
| shading rate from motion and contrast on the lighting pass | only the ground, by distance and speed (`terrain_vrs`) | not done: the lighting pass stores its histories, light reuse and cache feeds per pixel; at a coarse rate three pixels in four would get none. Every store must first be widened to the block |
| lighting by tile classes (sky / simple / full) | one shader, early outs | not done: needs the pass split in permutations; gain unknown |
| async compute for the sims | one queue | not done: the sims are 1 ms together; ordering risk |
| fog volume cut at the depth behind it | whole volume | not done: the whole fog costs under 0.2 ms |
| particles in screen tiles | per-particle draws | not done: no measured cost in these views |
| smaller scene colour copies (R11G11B10) | RGBA16F | not done: alpha carries the sky's coverage; no bandwidth problem measured |

**The frame today** (1280 x 720 rendered 1:1, GPU pass sum): spawn 28 ms (one run, plants 9 ms of it), station 10.0,
Shoreside street 11.1, forest 16.3; at the default half render scale 5.8 - 8.6 ms. No single pass stands out besides
the plants (another round's work) and the lighting pass; the station sweep (`VIBE_PROF_SWEEP`) gives bounce light 1.0 ms,
water 1.1 ms, everything else under 0.4 ms.

### The optimisation round, second look (2026-12-03, later): what was found, not yet fixed
- **The "water sim stalls" of the drive were the hitch log's own fault**: `engine/cpu_prof.cpp` held 96 sections; every
  `CPU_SCOPE` registered after the 96th was added into the last one, which happened to be `+sim-water` (20 - 40 ms "stalls"
  while its parent section showed 0.5 ms). The table holds 320 now. **Rule: a child section larger than its parent in a
  hitch line means the table is full again.** With the names right, the same drive's slow frames are: `present` (40 and
  130 ms - the wait for the GPU, with other copies of the game running), one `+glass` of 30 ms, one physics step
  (`up-simulate` 121 ms + `up-jeep` 48 ms), one frame with `+rockf-cols` 12 ms and `+npc-sim` 20 ms, and one frame of 217 ms
  in no section. None is the water sim, none the texture streamer. Not yet done: a drive with no other copy running, and
  the fixes in those systems.
- **The lighting pass, by `VIBE_PROF_SWEEP` step** (1280 x 720 at 1:1; two to four other copies ran, so +-30 %): bounce
  light is the largest part everywhere - station by day 1.0 - 1.3 of 3.1 - 4.0 ms, forest 1.5 of 3.6, Shoreside street at
  night 2.0 of 2.9, station at night 3.3 of 6.6. Sun shadows 0.4, ambient occlusion 0.3. With the radiance cache only one
  pixel in sixteen of a settled cell should trace, so this cost says many pixels do not find a settled cell (leaves, cells
  just come into view, cells under `kIcMinSamples`, at night more). **The next step is a picture of which pixels trace**
  (a debug colour for `ic_hit` / `ic_trace` in `deferred_lighting.frag`), then: accept a cell's value earlier where the
  history is steady, and a coarser cell for leaves. Half-rate rays for the whole pass stay behind that: the measured
  part to win is the bounce light, and the upscaler's ray reconstruction already takes one sample a pixel.
- **The upscaler** (1.5 - 2.3 ms) is the vendor's pass with ray reconstruction at 1:1: its cost is per output pixel, there is
  nothing of ours inside to skip. The lever is the render scale (the default 0.5 gives 5.8 - 8.6 ms frames).
- **From the air** (250 m over the station, four other copies running): 16 ms - `terrain_hit` 2.4, ground 2.0, water 1.25,
  `w_begin` 1.0, meshes 1.15, sky fill 0.85, lighting 0.35. The ground's hit pass is the heavy one from above; the ground's
  shading rate (`terrain_vrs`, off at the top quality levels) is the existing lever for it in motion.
- **The spawn view at 28 ms** was one run; plants (`w_veg`, `w_scatter`, `d_veg`, `clutter_shadow`) were 8.4 ms of it, the
  ground 2.7, lighting 3.3, meshes 1.45. It was not measured again without other copies running.

### The drive's hitches (2026-12-03)
The coast highway drive past the service station to Shoreside (`build/trshot/hitch_drive.sh <tag> [runs]`: 5200 frames at
29.8 m/s, cfg `opt_drive.cfg`, through the one-copy lock; the script notes the number of game copies before, during and
after each run). **Measured with nothing else running, the long frames of the earlier list were not there**: no physics
step of 121 ms, no `present` of 40 - 130 ms, no frame of 220 ms in no section - those were this copy waiting for the CPU
and the GPU while two to four other copies of the game ran (the old script started the game outside the lock;
`opt_driveab.sh` goes through `run.sh` now). What a single copy does show, and what was done:
- **How it is counted** (`VIBE_LOG_FRAME_TIMES=1`, `engine/frame_stats.h`, `cpu_prof.cpp`; `=<n>`: skip the first n frames
  instead of 600): the run's frames over 16.7 / 25 / 50 ms and the six worst with their numbers, logged every 600 frames
  and at the end (`[frame-times]`); every counted frame over 16.7 ms gets a `[hitch] #<frame>` line with its sections. A
  frame that wrote a screenshot is left out (200 ms of the test's own). The frame loop's stretches without a name have
  one: `fence-wait` (the wait for the GPU to finish the frame two back - the GPU is behind), `acquire`, `gpu-times`,
  `swapchain-gate`, `frame-prep`, `async-reap`, `rec-end`, `fg-config`, `loop-tail`, `autosave`, `globe`, the poses'
  parts (`+pose-mp`, `+pose-corpses` ...) and the compose pass's (`+cmp-post`, `+cmp-sunvis`, `+cmp-imgui`). No counted
  frame of the drive has more than 3 ms unaccounted.
- **The traffic looked along the whole course for vehicles that are nowhere near it** (25 of the 31 frames over 16.7 ms
  of a drive; `+npc-sim` 7 - 12 ms every 18th frame). `npc.cpp build_things` finds each vehicle of the players and of the
  other systems (lorries, ambulances, taxiing aircraft, commuters) on the course's road; one that was AWAY from the road
  was looked for along all of it again whenever it had moved 3 m - one that drives at 10 m/s somewhere else: every
  third step of the world. It cannot be within 30 m of the road before it has moved its distance from it less those
  30 m (and 10 m for the coarse look): until then nothing is looked for (`ObsAt::dist`). A world step on the drive:
  5 - 11 ms -> about 1 ms. `tests/test_npc_obstacles.cpp` (the looks are counted; one that comes from 400 m away onto
  the lane is still gone round).
- **A building's glass was looked at in one frame** (the service station: 491 sheets, 107 000 triangles of the building
  tried against 32 of them for mullions - 27 - 35 ms, frame 361 of every drive). `glass.cpp`: `GlassState::gather`
  copies the positions on the main thread, `GlassState::prep` finds sheets, bars and panes from the copy - on a worker
  (`jobs::Background`, one part at a time, the nearest first) for a part within 170 m; `glass_adopt` then makes the mesh
  and takes the colliders over (2 ms). A part within 45 m that is still not there, or one a bolt or a blast reaches
  first, is done on the spot as before. `VIBE_GLASS_PREP_OLD=1`: the old way (looked at 90 m out, on the main thread).
- **The walker's triangles of the rocks** (`+rockf-cols`, 12 ms in a frame of the earlier log) are made on a worker for
  formations within 48 m (`kWalkAhead`), in batches; within 14 m and still not there: on the spot, as before; freed
  beyond 64 m. A result of an older `walk_epoch` (a slot replaced, the colliders dropped meanwhile) is not taken.
  `VIBE_ROCK_WALK_OLD=1`: the old way.
- **Every new road field made all of the ground's pictures again** (the GPU's part: `fence-wait` 13 - 15 ms in two to
  four frames, three times a drive). The road field is rebaked 600 m from its middle and counts metres along a road from
  a reference of its own; the junction records in the scene block hold their metres from that reference, so they change
  with every field - by whole dash periods, with nothing on the ground changing. The baked ground texture hashed the
  records as they are (`terrain_bake_signature`), took it for a change of the material and drew all ten levels again:
  42 million texels over 33 frames. It hashes `highway::jn_bake_key` now (`engine/highway_jn_key.h`: those numbers modulo
  the 12 m dash period; `tests/test_highway_jn_key.cpp`). **Rule: what goes into that hash must not depend on where a
  streamed window happens to stand.** `VIBE_LOG_TERRAIN_BAKE=1` now also logs every change of the inputs and every frame
  that draws more than 150 000 texels, by level.
- **Before / after** (one copy of the game during every run; frames 121 .. 5100, the screenshot frame left out):

  | run | frames over 16.7 ms | over 25 ms | worst frame |
  |---|---|---|---|
  | before 1 | (not counted) | 1 | 35.6 ms (the glass; next 23.2) |
  | before 2 | (not counted) | 1 | 35.3 ms (the glass; next 18.5) |
  | before 3 | 31 | 1 | 32.5 ms (the glass; next 22.3) |
  | after 1 | 2 | 0 | 21.7 ms (every recording section slow at once: the machine; next 18.3, the UI's font atlas) |
  | after 2 | 1 | 0 | 19.5 ms (the UI's font atlas; next 15.5) |
  | after 3 | 3 | 0 | 18.9 ms (the UI's font atlas; 18.2 and 16.9: one-offs in recording, not in the other runs) |

  (before 1 and 2 were counted from frame 601 by the first version of the counter; their frame 361 is from the hitch
  line, which lists frames over 28 ms only. With the glass, rocks and traffic done and the ground's pictures not yet:
  6 / 6 / 5 frames over 16.7 ms.)
- **Still there**: frame 1366 of every drive, 18 - 19 ms, 8 - 9 of them in `+cmp-imgui`. The UI library rasterises a
  text size or a glyph the first time it is drawn and its Vulkan backend uploads the grown font atlas with a wait for the
  queue (its own FIXME) - which text it is at that frame was not found. And once in a run a frame of 22 - 29 ms in which
  EVERY section is three to eight times its usual length (the main thread did not get the CPU: a build or another
  session's copy starting) - not the game's.
- Not looked at again, because one copy does not show them: the physics step (`up-simulate`), `present`. If they come
  back in a single-copy run, the `[hitch] #` line names the section.

### The bounce-light cache: who traces, and why (2026-12-03, third look)
The lead of the second look was wrong, and the picture said so in one run. `VIBE_GI_DEBUG=1` colours every pixel of the
lighting pass by what its bounce light does (`deferred_lighting.frag` `g_gi_dbg`; count the colours of a picture with
`build/trshot/light_count.ps1`): green = takes its cell's value, no ray; blue = takes it and traces to keep the cell fed;
cyan / violet = a coarse cell's value (no ray / traces); red = traces, no entry; yellow = traces, too few samples;
magenta = traces, the entry is this frame's or was not fed for 4 s; orange = traces, the cache is not asked; grey = no
bounce rays (ground, sky, self-lit). `=2` leaves only, `=3` all but leaves.

- **What it showed.** Standing still, in all five views (forest, station by day and by night, Shoreside street at night,
  spawn) 99 - 100 % of the pixels that take bounce light FOUND a settled cell - leaves and night lamps included. Walking
  (0.8 m/s across the station forecourt) the same. There was no crowd of pixels without a cell. The misses that exist:
  (1) everything beyond 400 m - the cache was not asked there, so every pixel of a far wood traced every frame (3 % of the
  bounce pixels on the coast drive); (2) what moves through the world at speed - the gun in the hand at 30 m/s enters new
  half-metre cells every frame, so all of it traced, every frame of a drive (10 %); slowly (walking) it settles like a wall.
- **Where the time really went: the pixels that only FEED.** One pixel in sixteen of a settled cell traced "as before":
  two rays, each with a second bounce, lamp pick and shadow rays - and such a pixel scattered among fifteen idle ones
  costs about 3.5 times a ray of a pixel whose neighbours trace too (forest, 1280 x 720 at 1:1: all pixels tracing
  6.9 ms, one in sixteen 1.8 ms - not 0.43). The GPU shades pixels in groups; a group waits for its one tracing pixel.
- **What changed** (each a setting `gi_cache_*`, a menu row under the bounce-light rows, a bit of `VIBE_GI_OPT`, a step of
  `VIBE_PROF_SWEEP` with `VIBE_PROF_SWEEP_ONLY=cache`; the bits travel in `scene.lp_flags.x`, `light_port.cpp gi_cache_bits`):

| switch (`VIBE_GI_OPT` bit) | what | default |
|---|---|---|
| `gi_cache_blocks` (1), `gi_cache_block` = 2, `VIBE_GI_BLOCK` | the feeding pixels are whole blocks (32 x 32 pixels) taking turns - each block one frame in N, N odd so that a pixel meets all 32 ray-direction sets - not one pixel in sixteen at random. The share of a frame is fixed: the cost of feeding is bounded and steady | ON |
| `gi_cache_feed1` (2) | a pixel that traces only to feed a settled cell takes ONE ray: the cell counts samples, not rays, and the picture does not wait for it | ON |
| `gi_cache_calm` (32), `gi_cache_feed_period` = 65, `VIBE_GI_FEED` | `rc_resolve.comp` keeps the spread of a cell's samples (mean square in `res2.z`) and counts the fed frames in a row whose mean agreed with the cell (within 4 standard errors + 10 %; `res2.w` = firm + 2 x calm). A cell calm for 24 of them on 256 samples is fed one frame in 65; any other cell one in 17; the first frame that disagrees (a lamp switched on, a door, a cloud) puts it back | ON |
| `gi_cache_coarse` (4) | every sample also feeds the cell 4x and 16x the size; a pixel whose own cell has no value takes the coarse one and one such pixel in five traces - instead of all. This is what a fast-moving object (the gun, a car body) is lit by: a coarse world cell, as a probe | ON |
| `gi_cache_early` (8) | a cell whose samples agree (standard error under 12 % of the mean, from 8 samples) is used before the 32 samples every cell waited for | ON |
| `gi_cache_far` (64) | the cache is asked to 1600 m (cells there are 32 - 128 m a side) | ON (the walk's frame with and without it: 0.97 / 0.07 apart, as two runs are; its gain was not measured - only the 3 % of far-wood pixels on a drive) |
| `gi_cache_leaf_coarse` (16) | a leaf's cell one level coarser | off: nothing gained in the forest or at spawn (their cells are settled anyway) |

  `VIBE_GI_OPT=0` is the pass as it was. The rules that can be tested are written once more in C++
  (`src/engine/gi_cache_rule.h`: the block turn, the firm / calm rules; `tests/test_gi_cache_rule.cpp`, tag `[gicache]`) -
  **keep the two in step**.
- **Measured** (`build/trshot/light_sweep.sh`: `VIBE_PROF_SWEEP` steps in one run, so before and after share the run;
  1280 x 720; no other game copy inside the run lock in any of these runs; the lighting pass `deferred_lighting`, ms):

| view | 1:1 before | 1:1 after | | half scale before | after | | bounce light off (1:1) |
|---|---|---|---|---|---|---|---|
| forest | 3.98 | 2.62 | -34 % | 1.24 | 0.86 | -31 % | 2.18 |
| station, night | 5.80 | 3.84 | -34 % | 1.73 | 1.14 | -34 % | 3.55 |
| station, day | 3.15 | 1.95 | -38 % | 0.90 | 0.59 | -34 % | 1.83 |
| Shoreside street, night | 1.05 | 0.93 | -11 % | 0.37 | 0.31 | -16 % | 0.87 |
| spawn | 2.11 | 1.59 | -25 % | 0.76 | 0.58 | -24 % | 1.34 |

  ("after" = blocks + one ray + calm cells; the coarse cells, early use and the far range add nothing when standing
  still.) Bounce light itself went from 1.3 - 2.3 ms to 0.1 - 0.4 ms; what is left of the pass is not bounce light.
  By part, forest: one feeding ray -0.74 ms, blocks of 32 instead of scattered pixels -0.19, one frame in 65 instead of
  17 -0.43 (only -0.31 with the calm rule: swaying leaves are never calm). Station by night: blocks -0.87, one ray -1.16.
  Moving: a walk across the station forecourt (`light_move.sh`, the mean of the pass over the walk) by day 2.32 -> 1.72,
  by night 4.24 -> 3.18; the coast drive at 30 m/s 1.44 -> 1.23 (its worst second 5.45 -> 4.32; the "before" drive
  started with one other copy still up).
- **Pictures** (`build/trshot/light_<view>_off.png` against `light_<view>_on.png`; `light_diff.ps1` = mean difference of a
  channel of 255, and of 16-pixel blocks): station by day 0.91 / 0.38, Shoreside at night 0.08 / 0.05, station by night
  2.65 / 2.15 (two runs with the round on differ by 0.81 / 0.08, so about 2 of 255 of even brightness is the round's or the run's - the off picture is from a sweep run; by eye the two are the same), forest and spawn the same by eye (plants sway between two
  runs). A frame taken WHILE walking, off against on: day 1.02 / 0.12, night 0.54 / 0.07 - no smear, no ghost
  (`light_station_woff/won.png`, `light_nstation_woff/won.png`). Who traces with the round on: 0.7 - 1.8 % of the bounce
  pixels a frame, 0 - 0.5 % on a coarse cell, no red / yellow (`light_<view>_who.png`, `light_station_wwhoon.png`).
- **From the reference game** (notes in the shader survey, "Diffuse bounce light"): it bounds its bounce light by tracing
  a FIXED share of pixels in turn (a quarter of the half-resolution pixels a frame) and letting stored light carry the
  rest, and its probes blend faster toward darker samples. Taken: the fixed share in a regular turn (the blocks), cost
  that follows a budget and not the picture, a stored value standing in at once for a pixel without one (the coarse
  cells are our probes); the darker-faster blend was already here. Not taken: half-resolution tracing with reservoir
  reuse - with the feed bounded the bounce rays are 0.1 - 0.4 ms, there is nothing left there to halve.
- **Night against day.** Not the bounce light any more, and not a per-pixel loop over all lamps: the lamps have been one
  list with a tree since 2026-11-30 (one picked by weight, the nearest shaded exactly, one shadow ray each, 32 of last
  frame's picks tried - the reference game's method, at full resolution). At the station the pass without bounce light is
  3.55 ms by night against 1.83 by day: 1.7 ms is the lamps' direct light. Of the night pass (3.74 ms in that run): trying 32 of last frame's picks costs 0.53 ms (`VIBE_NO_LIGHT_REUSE=1`: 3.21 ms; what the picture loses without it was not looked at), shading the nearest lamps exactly costs nothing that can be measured (`VIBE_LIGHTS_EXACT=0`: 3.72 ms). The rest is the pick's shadow ray on every pixel a lamp reaches - the reference game pays it on half the pixels.
- **Sky and self-lit pixels** were already skipped before any ray (the first early-out of `dl_main`); the bounce rays were
  already short (`gi_radius` 24 m), leaf cards already solid for them (`foliage_ray_mode`), far small instances already out
  of their mask. Nothing to take there.
- **Not done / left**: the 1.3 - 3.5 ms of the pass that is not bounce light (sun shadows, occlusion, lamps, the
  material itself) - the next thing to measure with the `light:` steps; lamps at half resolution; the feed as a compute
  pass over a list (exactly N rays a frame, wholly coherent - blocks get most of it); the drive's moving frame was only
  looked at over the sea (the walk's frames are the ones compared); light that changes at once (a lamp switched on)
  was not filmed - the calm rule's answer to it is only unit-tested.

### Woods and fast travel (2026-12-05, "forest"): measured on the owner's path, then fixed where the time was

Asked: "inside places with a lot of trees fps can drop" and "sometimes when traveling fast the fps drops a lot". **Measure
on the path the owner plays**: `vibe_settings.cfg` has `dlss_rr 0`, `fsr_backend 1` (FSR3, no Ray Reconstruction) at render
scale 0.5 - the test cfg `jam2.cfg` has Ray Reconstruction on, and the two paths trace very different ray counts
(`descriptors.cpp` `rr_low` / `fsr_low`). 1280 x 720 at 1:1 stands for the owner's 2560 x 1440 at 0.5
(`build/trshot/forest_o.sh <name> <x> <z> <yaw> <frames> [key=value ...] [-- VAR=val ...]`; the densest 48 m cells of
trees: `VIBE_LOG_VEG=1` logs `[vegpos] dense cell at ...` - (-120, 408), (-120, -120), (168, 24) have 67 - 74 trees each).

- **What the woods cost** (the densest cell, (-120, -95) looking north, ms): frame 29.0 on the owner's path against 15.7
  under Ray Reconstruction. The difference is RAYS, not trees: the ground pass 11.0 (3.5), the visibility pass 5.2 (0.7),
  the lighting pass 3.9 (1.5); the trees' own passes are the same on both (`w_veg` 1.8, pre-pass 0.7, small plants 1.4).
  The sweep there: the ground's ray-traced object shadows off -9.3 ms, the ground's shadow rays 6 -> 2 -4.0 ms, leaf
  cards solid for the objects' rays -6.7 ms (visibility -4.2, lighting -2.6), mode 1 (solid cards for blocker search,
  occlusion and beyond 70 m) only -1.3. Every one of those rays crosses leaf cards that each stop it to ask the leaf
  texture (`leaf_card_hit`): under a canopy a ray is a dozen texture reads.
- **Fix 1 - the ground's sun-shadow and occlusion rays shared in 2 x 2 quads** (`terrain_raymarch.frag`
  `rm_quad_share_on`, `rm_sun_shadow_quad`, `rm_shadow_quarter`, `rm_blocker_ray`; `terrain_rm_main_light.glsl` the
  occlusion; setting `terrain_quad_share`, ON, menu "Sun shadow rays shared by 2 x 2 pixels"; `VIBE_RM_QUAD=0/1`;
  `scene.lp_flags.x` bit 33554432, `light_port.cpp quad_share_bit`, only where fragment shaders have ballot + quad
  subgroup operations). Without a temporal denoiser the ground traced 4 blocker rays and 6 - 8 shadow rays a pixel with a
  seed fixed to the ground, plus 8 occlusion rays. Now each pixel of a quad traces one quarter of the set (blocker ray q,
  shadow rays q, q+4 ..., occlusion rays q, q+4 ...) and the quarters are handed round with `subgroupQuadBroadcast`: every
  pixel still has the whole set's answer, from four places one pixel apart (the seed's cell is 2 - 4 pixels wide, so the
  four quarters are usually one set). A quarter from a pixel on another surface (view distance off by more than 20 %,
  normals more than 45 degrees apart for the occlusion) or one that wants no rays is traced by the pixel itself; a quad
  whose four lanes are not all there (ballot) traces as before. No history: no lag, nothing that trails a moving shadow.
  **Rule: a pass that must trace several rays a pixel without a denoiser shares them across the quad first.**
  Ground pass: densest cell 10.7 -> 6.2 ms, the dappled view at (-120, 385) 8.0 -> 4.4 ms (frame 24.6 -> 20.9); with all
  its rays off it is 1.9. Pictures off / on (`build/trshot/forest_q0_b.png`, `forest_q2_b.png`, crop
  `forest_cmp_b2.png`): 1.9 of 255 apart, less than two runs of one setting (2.0 - which tree level is traced moves the
  sun flecks between runs); no grain, no blocks seen enlarged 4 x. Under Ray Reconstruction nothing changes (1 + 1 rays,
  per-frame seed). The C++ side has no logic to test; the rule lives in the shader.
- `VIBE_LOG_GPU_HITCH=<ms>` (`setup.cpp prof_read_slot`): a frame whose GPU time is that much over the running sum
  (1 = 3 ms) logs `[gpu-hitch] frame N: GPU x ms against y: <pass> ms (+growth) ...` - the GPU's side of a hitch, which
  the CPU's `[hitch]` line shows only as `fence-wait` / `present`. `[frame-times]` now gives the mean, the 1 % and 0.1 %
  worst frame and the hitches (frames 4 ms over the running mean of the frames before them, `frame_stats.h`).

- **Fix 2 - fast travel: a pixel on a coarse cache cell feeds its own cell one frame in 17 with one ray**
  (`deferred_lighting.frag` and the ground's `terrain_rm_main_gi.glsl`, under the one-feeding-ray switch `gi_cache_feed1`
  / `VIBE_GI_OPT` bit 2; `gi_cache_rule.h`). Measured at 60 m/s through the wood north of the coast road (`forest_move.sh`
  dolly from (1660, 300)): the frames over 40 ms were the lighting pass at 20 - 30 ms against 4.6 ms standing on the same
  spot. Bounce light off (`gi_samples 0`): the pass at most 4 ms, the 1 % worst frame 45 -> 25 ms; leaf cards solid for
  its rays: at most 13.5. The cause: a cache cell's level follows its distance from the eye, so while the camera moves
  most cells round it are new; a pixel on a new cell shows the coarse cell's value and one 8 x 8 block in 5 traced the
  WHOLE ray set (2 rays, a second bounce, a sun ray from each hit) to feed it - with the blocks' pixels on settled cells
  idle in the same pixel groups that is a fifth of the screen's groups tracing everything. A cell is ~1/8 radian wide
  (thousands of pixels) and is used from its first fed frame on, so 1 in 17 still gives it hundreds of samples a fed
  frame; one ray is the estimator a settled cell is fed with anyway, so the value does not shift when it settles. A new
  cell shows the coarse value for up to 17 frames instead of 5 - while the camera moves. Without the store nothing
  settles and the pass is 50 ms (that is what the cache saves).
- **Fix 3 - scree chunks at most 1.5 ms a frame** (since 2026-12-28 there are none: loose stones are placed on the GPU, `terrain.md`).
- **Fix 4 - the near-field ground texture made at start-up** (`veg_stream.cpp wv_nf_poll`): it was made when the first
  bake landed, with a wait for the whole GPU, the first time the camera came within 260 m of the home tile's edge - a
  22 ms frame in fast flight. Now a blank one (no bake mark) is made at the first call, during loading, and every bake
  is copied into it with the frame's uploads (`record_nf_upload`), as later bakes always were.
- **Moving, before -> after** (1280 x 720, owner's path; mean / 1 % worst / 0.1 % worst ms, hitches = frames 4 ms over
  the running mean): walk in the wood at 6 m/s 17.3 / 32.6 / 35.9, 68 -> 14.7 / 26.6 / 29.3, 66; drive through it at
  25 m/s 13.4 / 31.2 / 36.8, 90 -> 12.1 / 26.7 / 29.9, 83; 60 m/s through the wood by the coast road 16.2 / 45.4 /
  51.4, 433 (9 frames over 50 ms) -> 14.0 / 30.8 / 38.7, 206 (none); low flight at 80 m/s 11.6 / 19.9 / 23.9 -> 11.5 /
  20.2 / 23.8 (its two 13 and 18 ms CPU frames gone).
- **What the frame thread still loads while moving** (the `[hitch]` lines' sections, for the loading work that follows):
  `hw-objects` 8 - 12 ms each time a coast-road stretch is made (`highway_furniture.cpp hw_objects_poll`: its furniture
  built and uploaded on the frame thread, one stretch a frame, every ~4 s at 60 m/s); `+horizon-job` 45 - 88 ms is a
  worker's, not the frame's. Texture, height-tile, object-field and car loads did not show above 1 ms on these runs; the
  GPU was the limit on every other slow frame (`fence-wait`).

### Woods, second round (2026-12-06, "forest2"): the owner's own path first

The owner plays DLSS WITHOUT Ray Reconstruction (`vibe_settings.cfg`: `upscaler_auto 1` -> `fsr_backend 2` on NVIDIA, `dlss_rr 0`).
That path traced the full ray counts (40 sun-shadow rays, 16 bounce rays a pixel): the reduced counts of the FSR path
(`descriptors.cpp fsr_low`) were gated on `fsr_backend == 1`. Measured with `build/trshot/forest2_view.sh <name> <view> own|rr|fsr`
(the owner's settings file as the base, 1280 x 720 at 1:1) and `forest2_sweep.sh` (a `VIBE_PROF_SWEEP` on one path).

- **Fix 1 - DLSS without Ray Reconstruction takes the FSR path's ray counts** (`descriptors.cpp dlss_sr_low`; setting
  `dlss_low_rays`, ON, menu "DLSS: fewer rays (it accumulates)" under the DLSS backend; sweep step "light: DLSS full ray
  counts"). DLSS Super Resolution accumulates over frames as FSR does. Densest wood (-120, -95): lighting (light_vis +
  deferred_lighting) 6.6 -> 3.1 ms, frame 19.9 -> 15.9; station by day 8.5 -> 7.8, by night 8.6 -> 7.8; a 2 rad/s pan in the
  wood 18.7 -> 15.1. Pictures off / on (`build/trshot/forest2_i1_<forest|day|night|pan|car>_<0|1>.png`, crop
  `forest2_i1_forest_crop.png`): forest 5.4 of 255 apart, two runs of ONE setting 5.0 - 5.8 (wind in the leaves); station
  day / night 0.8; no extra grain or shimmer seen in the pan or behind the driven jeep (stills only).
- **What the ground pass spends in the wood** (owner's path after fix 1, sweep `VIBE_PROF_SWEEP_ONLY=terrain`, ground 4.7 ms):
  its ray-traced object shadows 3.0 (bit 32 off) - of that the leaf-coloured sun 0.84 (`lp_leaf_tint` off), the shadow
  rays 6 -> 2 0.69, the occlusion rays 8 -> 4 0.30, the blocker search taking the first leaf found 0.37; the march, relief,
  stones, octaves, the first pass, VRS and resolution are each under 0.2. No single big part: the rays through the leaf
  cards are the cost, spread over four ray sets. The shadow rays' seed is fixed to the ground (no accumulation), so their
  count stays; the leaf tint is visible (off: the wood 7 % darker in green), so it stays.
- **Fix 2 - the ground's two cheap ray cuts** (ground 4.55 -> 4.11 ms, light_vis 1.2 -> 1.08, frame 15.6 -> 14.8; the
  picture's mean 25.6 -> 25.3 of 255 in green, crop `build/trshot/forest2_i2_crop.png`, no grain seen):
  - a ray through leaves is blocked at the SECOND leaf (`leaf_tint_candidate`, `terrain_raymarch.frag` and `dl_rays.glsl`:
    threshold 0.03 -> 0.07; at most 6 % of the light passes two leaves, it went on through the crown for a third);
  - the occlusion count 8 -> 4 on the accumulating paths (`descriptors.cpp ao_samples_eff` under `fsr_low`): the ground's
    occlusion seed changes every frame, so the upscaler averages it as it does the bounce rays. The objects' occlusion
    (`dl_vis.glsl`) has fixed taps and does not read the count.
- **Leaves in the objects' rays: tried, not taken.** Leaf cards solid for the objects' blocker search in every foliage
  mode (`dl_vis.glsl`; the shadow rays are traced whether a blocker is found or not) saved 0.6 ms (light_vis 1.08 -> 0.71,
  deferred 1.75 -> 1.52) with the same mean picture, but the bushes' sun patches came out visibly crisper (crop
  `build/trshot/forest2_i3_crop.png`, 7.6 of 255 apart against 4.3 between two runs): the first CARD a ray meets is nearer
  than the first leaf, so the penumbra is narrower. Reverted. That trade is the menu's "Foliage rays" middle setting
  (`foliage_ray_mode 1`, -1.1 ms here); the owner's settings have the exact one. Also measured on the owner's path: the
  blocker search taking the first leaf found (-0.37 ground; a wider, noisier penumbra), the leaf tint off (-1.35, 7 %
  darker shade).
- **Trees, their pre-pass, small plants: nothing to take.** The sweep's steps that save time all change what is drawn
  (`veg_lod_bias 0.45` -0.9 ms, grass density 0.6 -0.6, grass shadows off -0.4, grass off -0.5); draw distances,
  impostor size and plant distance are each under 0.1.
- **Measured at the end** (ms, 1280 x 720 at 1:1, the owner's settings file on each path; "before" = the shared build of
  01:00, "after" = this round; densest wood (-120, -95) looking north, the wood's edge from the meadow at (-120, 160)):

| view, path | frame | ground | light_vis | deferred lighting |
|---|---|---|---|---|
| wood, DLSS no RR (the owner's) | 19.2 -> 14.9 | 5.08 -> 4.14 | 3.08 -> 1.09 | 3.11 -> 1.74 |
| wood, DLSS + RR | 13.7 -> 13.6 | 2.94 -> 2.86 | 0.50 -> 0.47 | 1.34 -> 1.30 |
| wood, FSR | 15.9 -> 14.9 | 4.66 -> 4.11 | 1.22 -> 1.10 | 1.85 -> 1.75 |
| edge, DLSS no RR | 13.7 -> 11.8 | 2.31 -> 2.01 | 1.48 -> 0.55 | 1.57 -> 0.93 |
| edge, DLSS + RR | 12.3 -> 12.3 | 1.57 -> 1.56 | 0.30 -> 0.30 | 0.78 -> 0.80 |
| edge, FSR | 11.9 -> 12.0 | 2.16 -> 2.00 | 0.60 -> 0.57 | 0.96 -> 0.95 |

### Woods, third round (2026-12-06, "forest3"): the frame at render scale 0.5; the small plants go first; pixels that are not the ground's

Asked: the next round on the owner's path (DLSS without Ray Reconstruction, 2560 x 1440 at render scale 0.5), structurally.
Tools: `build/trshot/forest3_view.sh <name> <view> own|rr|fsr` (`RS=0.5` sets the render scale; medians of the pass times,
`forest3_med.pl` - the owner's game runs on the same GPU, a run whose untouched passes read double is thrown away),
`forest3_final.sh` (the end table and the sequences).

- **How the test sizes relate to the owner's.** The owner draws 1280 x 720 pixels and shows 2560 x 1440. A 1280 x 720 test
  window at 1:1 draws the SAME pixels: every pass that works at the drawn size reads as the owner's. What it does not show:
  the passes at the output's size are four times dearer for the owner (the upscaler 0.33 -> ~1.3 ms, compose, the HUD;
  frame generation is off in tests), and the trees' detail is counted at 1440 x 0.625 = 900 lines, not 720 (`veg_lod_res_scale`),
  so the owner draws somewhat more tree triangles than the test. The same window at render scale 0.5 draws a QUARTER of the
  owner's pixels: with the 1:1 run it splits each pass into a part per pixel and a fixed part, fixed = (4 x b - a) / 3.
- **What the frame is made of** (densest wood (-120, -95), owner's path, ms, before this round):

| pass | 1:1 (the owner's drawn pixels) | scale 0.5 (a quarter) | fixed part |
|---|---|---|---|
| ground (`w_terrain_ground`) | 4.11 | 1.51 | 0.64 |
| lighting (`deferred_lighting`) | 1.83 | 0.63 | 0.23 |
| trees (`w_veg`) | 1.74 | 0.93 | 0.66 |
| small plants and grass (`w_scatter`) | 1.16 | 1.06 | 1.03 |
| shadow + occlusion rays (`light_vis`) | 1.08 | 0.48 | 0.28 |
| the terrain's hit pass | 0.98 | 0.24 | 0 |
| trees' depth pre-pass (`d_veg`) | 0.69 | 0.35 | 0.24 |
| small plants' shadow map (`clutter_shadow`) | 0.49 | 0.51 | 0.5 |
| upscaler (output size; x 4 for the owner) | 0.33 | 0.31 | 0.3 |
| clouds 0.33, terrain patches 0.28, water solver 0.28, trail + wind 0.21, the rest ~0.8 | 2.2 | 2.0 | ~1.9 |
| sum | 15.25 | 8.34 | ~6.0 |

  So of the owner's 15 ms about 6 are fixed (geometry: 7.6 M triangles in the colour pass for 0.92 M drawn pixels - trees 3.67 M
  and again in their pre-pass, grass 2.71 M, plants 0.97 M, terrain patches 0.72 M; shadow map, simulations, output-size
  passes) and 9 are per pixel, the ground first.
- **Fix 1 - the small plants are drawn BEFORE the ground is shaded** (`state/plants_first.h`; `frame.cpp` "Pass 0.1";
  `world_render.cpp` `draw_small_plants`, the old block as a lambda; `VIBE_PLANTS_FIRST=0/1`). The ground's shading is the
  dearest thing a pixel can show and in a wood most of its pixels end under grass, ferns and flowers that were drawn after it.
  Now: depth pre-pass -> the small plants (plants, GPU grass) into the world pass's own four targets, in a pass
  of their own -> their depth copied to **scene binding 75, the stop depth** (`u_stop_depth`; `setup.cpp` makes it beside the
  pre-pass copy, `state/plants_first_gpu.h`) -> the terrain's hit pass stops at it -> the world pass LOADS the colour targets
  and draws the rest. Where the stop depth is nearer than the pre-pass a small plant is in front: the ground is looked for
  only 0.3 % + 4 cm past it (objects: 2 % + 0.3 m - but ground is always that near behind a blade of grass, so with the
  objects' rule nothing was saved). **Binding 27 stays without the plants**: the ground's contact shadows and the water's
  "object under the surface" read it and must not see grass. Plants hidden by a hill are now drawn and then covered by the
  ground (`w_scatter` +0.2 ms); the hit pass is 0.2 ms cheaper. When the plants do not go first (mesh terrain, low-resolution
  terrain, the split passes still compiling, the hook) the stop depth is filled with the pre-pass depth and nothing changes.
- **Fix 2 - a pixel that is not the ground's traces nothing and shades at the quad's distance** (`terrain_raymarch.frag`
  main, the ground build: `g_rm_dead`; `lp_flags.x` bit 67108864, `VIBE_RM_QUAD_LONE=0/1`, `light_port.cpp quad_share_bit`).
  **The finding of the round**: fix 1 alone made the ground pass SLOWER (4.10 -> 6.07 ms). The ground build `discard`ed a pixel
  that the record says is not ground - but in a 2 x 2 quad with any ground in it the GPU keeps a discarded pixel running as
  a helper (for the others' derivatives), and it ran the whole shader with the record's distance 0: the close-up material
  at the eye, and EVERY ray set of the lighting from there. Seen by nobody. Before, that was only the ground's outline
  against trunks and stones; with plants in front it is every quad a blade crosses. Now: a quad with no ground is discarded
  as before; in a quad with some, the pixel without is `demote`d (GL_EXT_demote_to_helper_invocation - the device feature
  was already on), takes the farthest ground distance of its quad (so it runs the same level of detail as its neighbours
  and their derivatives are taken against ground, not against the eye) and traces no ray (`rt_want`, `do_rt`). On every
  upscaler path - under Ray Reconstruction the helpers traced too.
  **Rule: a fragment shader that traces rays or marches must not `discard` and run on - demote, mark the pixel, skip the
  work.**
- **Fix 3 - a pixel whose quad is not whole traces its own quarter only** (`rm_quad_lone`, `rm_sun_shadow_lone`; in
  `rm_sun_shadow_quad` and the occlusion's quad loop `part` / `ao_part`). The quad sharing of 2026-12-05 let a pixel trace
  the quarters its neighbours could not lend - the whole set, four times a shared pixel's rays, for the pixels that show
  least of the ground. It now traces the quarter its place in the 2 x 2 gives it (folded into the set when the set has
  fewer rays than lanes, `plants_first::lone_quarter`); the seed's cell is 2 - 4 pixels wide, so neighbours trace
  different quarters of one set. A lane on ANOTHER surface in a whole quad is still stood in for, as before.
  Tests `[plantsfirst]` (`tests/test_plants_first.cpp`): when the plants go first, the quarters add up to the set, no
  lone pixel has an empty quarter, the plants' stop is tighter than the objects'.
- **Measured** (ms, 1280 x 720; before = `VIBE_PLANTS_FIRST=0 VIBE_RM_QUAD_LONE=0` on the same build; wood = (-120, -95)
  looking north, edge = the wood's edge from the meadow at (-120, 160); fix 1 + 3 alone gave 15.07 -> 14.23, fix 2 the rest):

| view, path | frame | ground | hit | small plants |
|---|---|---|---|---|
| wood, DLSS no RR (the owner's), 1:1 | 14.81 -> 12.58 | 4.13 -> 1.69 | 0.88 -> 0.70 | 1.10 -> 1.31 |
| wood, the owner's, scale 0.5 | 8.13 -> 7.23 | 1.51 -> 0.62 | | 0.97 -> 1.04 |
| wood, DLSS + RR | 13.74 -> 12.13 | 2.83 -> 1.46 | 0.87 -> 0.69 | 1.13 -> 1.22 |
| wood, FSR | 14.70 -> 12.11 | 4.11 -> 1.69 | 0.88 -> 0.68 | 1.09 -> 1.31 |
| edge, the owner's, 1:1 | 12.04 -> 11.32 | 2.01 -> 1.28 | 0.69 -> 0.59 | 1.15 -> 1.43 |
| edge, the owner's, scale 0.5 | 7.36 -> 7.06 | 0.74 -> 0.47 | | 1.11 -> 1.27 |
| edge, DLSS + RR | 12.20 -> 11.82 | 1.56 -> 1.18 | 0.69 -> 0.59 | 1.14 -> 1.43 |
| edge, FSR | 11.89 -> 11.19 | 2.01 -> 1.28 | 0.66 -> 0.59 | 1.15 -> 1.36 |

  Moving, the owner's path (mean / 1 % worst frame): a walk through the wood at 6 m/s 13.66 / 18.05 -> 11.88 / 14.70; a
  drive at 25 m/s out of it 9.42 / 17.30 -> 8.67 / 16.00.
- **Pictures** (`build/trshot/`): the wood before / after `forest3_fin_forest_own_1_<before|after>.png`, 5.1 of 255 apart
  (two runs of one setting: 4.7 - 5.8, the plants sway), crops enlarged 3 x `forest3_c2_near.png` (the ground between the
  blades at the feet) and `forest3_c2_mid.png` (the sun patches 15 - 30 m off); sequences of 8 stills 20 frames apart,
  `forest3_seq_<walk|drive>_<before|after>_s0..7.png`, sheets `forest3_seq_walk_sheet_<before|after>.png`,
  `forest3_seq_drive_sheet.png`: nothing pops, no grain seen on the ground between blades. Motion blur is on in the owner's
  settings and in these stills: a fine shimmer under it would not show.
- **Measured and NOT built: a cached canopy shadow.** The plan was a top-down map of the canopy's shade read by the ground,
  rays kept for what is near. Bound first: the ground's sun rays cut off at 6 m (everything a map would replace gone for
  free) saved 0.62 of the ground's 4.11 ms - a map with its lookups and its upkeep would have kept less than 0.3. The
  ground's rays cost by their NUMBER and by where they start, not by the crowns they cross. (The far-ground cache of
  2026-12-01 found the same.) The visibility pass's quarter rate for the ground: the quad sharing already traces a quarter
  of the set a pixel - the same rays a frame.
- **Trees and small plants at the drawn resolution: measured, left.** The trees' detail already follows the drawn size
  three quarters of the way (`veg_lod_res_scale`): at scale 0.5 they submit 2.50 M triangles against 3.67 M. All the way
  (tried with a hook, removed): 2.74 M against 3.59 M at 640 x 360, `w_veg` 0.87 -> 0.73 ms - and 600 fewer trees and bushes
  drawn, which is a different picture for 0.15 ms. The grass (2.71 M triangles) and the plants (0.97 M) do not follow the
  resolution at all and are bound by their vertices (`w_scatter` 1.16 -> 1.06 ms for a quarter of the pixels): thinning
  them by drawn size takes blades away. Left as they are.
- **Open**: the pixels of a quad that has ground still run the ground's material when a plant covers them (they are the
  others' derivatives); the trees' pre-pass and colour pass submit 3.7 M triangles each; the small plants' shadow map is
  0.5 ms at any resolution.

### The visibility pass (2026-12-05): shadow and occlusion rays before the lighting, by tiles, at the quarter rate

Asked: "make the non-bounce part of the lighting pass cheaper" - the sun's shadow rays, the occlusion rays and the lamps'
shadow rays were traced in every pixel of `deferred_lighting.frag`, every frame. The reference game traces its sun shadow
term for one pixel of each 2 x 2 a frame, in turn, and dispatches its shadow / occlusion passes over lists of screen tiles.

- **Where the rays are now** (`vk_engine/render/light_vis.cpp`; `shaders/light_vis_tiles.comp`, `light_vis.comp`,
  `light_vis_join.comp`, `light_vis_common.glsl`; rules in C++ `src/engine/light_vis_rule.h`, tests `[lightvis]`):
  a compute pass BEFORE the lighting pass traces the sun's shadow (blocker search, shadow rays, leaf tint, blocker distance)
  and the occlusion (short rays, far rays, the bent cone's turn) and leaves them in two pictures; the lighting pass reads
  them at its own pixel (`lv_fetch`). **The lighting pass itself still runs once a pixel** - that is the answer to "every
  per-pixel store must first be widened to the block" (the table below): the rate of the RAYS is taken apart from the rate
  of the shading, so the bounce history, the light reuse and the cache feeds are stored per pixel exactly as before. A
  pixel without a record (-1) traces in the lighting pass, as it always did.
- **One text for the rays.** The ray code was cut out of `deferred_lighting.frag` unchanged into `shaders/dl_rays.glsl`
  (the leaf cards' cut-out, `any_hit*`, `closest_hit*`, `pcg3d` / `rand`, `kVogel`) and `shaders/dl_vis.glsl`
  (`dl_surface`: ray origin, the surface's own normal, the grain's seed; `dl_sun_trace`; `dl_ao_trace`; `dl_bent_delta`).
  The lighting pass and `light_vis.comp` call the same functions. **A change to the sun's shadow or the occlusion goes
  there, once.** `lv_lit_material` (`light_vis_common.glsl`) is the one rule for "a pixel this pass lights".
- **The passes use the lighting pass's descriptor set and pipeline layout** (`deferred_lighting.cpp`: every binding is
  open to the compute stage; bindings 33..36 the two pairs of pictures the lighting reads, 37 / 38 / 42 this frame's
  samples at the quarter rate, 39 / 40 the key pictures, 41 the tile list). Pictures are `rgba16f`, layout GENERAL for
  life; their first layout and clear are recorded into the frame's own commands - **never a submit of its own from the
  render thread: the queue is shared with the upload thread** (a `one_time_submit` there lost the device once in four runs).
- **Step A, the tile list** (setting `lv_tiles`, menu "Shadow + occlusion rays: by screen tiles", `VIBE_LV_TILES=0/1`).
  `light_vis_tiles.comp`: one thread a tile (8 x 8 pixels; 16 x 16 at the quarter rate), class bits lit / sun; a work
  group of 8 x 8 tiles takes ONE run of the list for its tiles (the reference's cache-coherent cull: the rays of
  neighbouring work groups walk the same part of the scene). The list's head is the dispatch arguments (rows of 256
  work groups: more tiles than one dimension may hold). Sky, self-lit surfaces and the raymarched ground are never
  dispatched. The picture is the old one: two runs with the pass off differ by a mean of 0.731 of 255 (wind, noise), off
  against on by 0.732. **Mixed, so OFF by default on its own**: slower at the station (2.17 -> 2.36 ms: the lighting pass gave back 0.8 ms,
  the compute pass took 1.0), faster in the forest (2.85 -> 2.65; FSR path 10.58 -> 8.07) - rays traced by a work group
  whose every thread traces are cheaper than the same rays in pixels that also do everything else.
- **Step B, the quarter rate** (setting `lv_quarter`, **ON by default**, menu "... quarter rate", `VIBE_LV_QUARTER=0/1`;
  brings the tile list with it; `VIBE_LV_TILES=0` switches the whole pass off - the lighting as it was). `light_vis.comp` traces the pixel `tile * 16 + thread * 2 + lv_phase(frame)` - (0,0) (1,0) (0,1) (1,1)
  in turn. `light_vis_join.comp` then gives every pixel of the listed tiles a value:
  1. traced this frame: its own sample;
  2. else last frame's value at the place the surface was (the motion picture for what moves on its own, the previous
     view otherwise), accepted only if its stamp is last frame's, it has been carried fewer than 6 frames, and the view
     depth (3 % + 5 cm; half that on a moving object) and the normal (dot 0.9) kept with it are this surface's
     (`lv_history_ok`) - and then **held between the least and the most of this frame's four samples round the pixel**
     (`lv_clamp`). Where a shadow has left or arrived those samples agree, so the carried value cannot differ: a shadow
     cannot trail, whatever the reprojection did. This is the rule that answers "no lagging shadows";
  3. while the surface moves on the screen (0.75 .. 2.5 pixels a frame, `lv_carry_share`) the carried value gives way to
     the join of this frame's samples (weighted by depth and normal, `lv_join_w`): a carried edge is put back at the
     nearest pixel each frame and frays;
  4. else that join alone; else the sample nearest in depth; else no record (the lighting pass traces).
  Two pairs of pictures take turns (`kLvSet1`): this frame's is next frame's history.
- **Ray Reconstruction.** It expects one noisy sample a pixel. It gets: one fresh sample of each 2 x 2 a frame, the three
  others their own samples of the last three frames (standing still) or the join (moving). Not sparse, not blurred when
  still. The station by day and by night and the forest look the same as with the pass off in still pictures.
- **Measured** (lighting = `light_vis` + `deferred_lighting` marks, ms, 1280 x 720 at 1:1, one run each):

| view | off | quarter rate | |
|---|---|---|---|
| station forecourt, day (Ray Reconstruction) | 2.17 | 2.06 | -5 % |
| the same, a car driven over the forecourt | 1.44 | 1.30 | |
| the same, yaw pan 2 rad/s | 2.07 | 1.84 | |
| station at night, lamps | 3.99 | 3.93 | the lamps' rays are not in the pass |
| forest | 2.85 | 2.13 | -25 %; frame 14.5 -> 13.8 |
| station, FSR path (18 shadow rays, 12 bounce) | 2.98 | 2.39 | -20 % |
| forest, FSR path | 10.58 | 4.87 | -54 %; frame 24.9 -> 19.2 |

  The pass has a floor of about 0.4 ms (the tile list 0.1, the join 0.2 - 0.3): where the rays are cheap (one shadow ray
  and two occlusion rays a pixel under Ray Reconstruction, open ground) it gives little; where they are dear (leaf cards,
  the FSR path's ray counts) it gives most of them back.
- **Looked at** (pictures in `build/trshot/qlight_*`): a jeep driven over the station's forecourt with the view following
  (its shadow on the mesh asphalt), a yaw pan of 2 rad/s across the canopy's shadow edge (27 pixels a frame): no shadow
  behind the shadow, no lag in either, on both upscaler paths. Under Ray Reconstruction the edge is 1 - 2 pixels rougher
  than with the pass off while it moves (on the FSR path no difference was seen). Stills
  only - no film was taken, so a shimmer of slowly moving edges would not have shown.
- **NOT done: the lamps.** Their shadow rays (up to K + 1 a pixel) are still traced in the lighting pass - the night
  station's 4 ms. To move them, the pass must also make the pixel's light selection (`vl_select_ex`, the reuse) and hand
  the picked lights over; at the quarter rate the four pixels of a block would share one selection. Also not done:
  the ground's own shadow rays (`terrain_rm_main_light.glsl`, the sun cache), the contact-shadow march, the reflection ray.
- Hooks: `VIBE_LV_TILES`, `VIBE_LV_QUARTER`. Log line `[light-vis] quarter rate, WxH (16-pixel tiles)` when the pictures are made.
- **[lamps 2026-12-05, evening] The lamps' PICK moved into the pass, their shadow rays did not.** Measured first (station
  at night, Ray Reconstruction, 1280 x 720, lighting pass 4.2 ms): the whole local-light block costs 1.9 ms, but its
  shadow rays only **0.24** (`VIBE_TEST_NO_LAMP_SHADOW=1`: every light of the list without its shadow flag) and the
  neighbour reuse 0.56 (`VIBE_NO_LIGHT_REUSE=1`); the rest is the light tree's walk (`vl_select_ex`) and the shading.
  The line in "Night against day" above ("the rest is the pick's shadow ray") was wrong. So the rays stay in the
  lighting pass - every pixel, every frame, as before: no carried value for a lamp's shadow, nothing that can trail
  behind a car, a person or a moving headlight - and the CHOICE of lights goes to the quarter rate:
  - `shaders/light_vis_pick.comp` (dispatched over the same tile list right after `light_vis.comp`, quarter rate
    only): for the traced pixel of each 2 x 2, `vl_select_ex` + `vl_reuse` exactly as the lighting pass made them
    (same seeds), the pick of the rest's shadow ray for the reuse store (`vl_reuse_store_q`: the half-resolution entry
    of its 2 x 2, whichever pixel traced), and the result in two pictures (binding 43 `rgba32ui`: ids, head with the
    frame's stamp, the pick's weight x its target value; 44: the light sprites' sum).
  - `deferred_lighting.frag lv_sel_take`: a pixel takes the choice of the most alike of this frame's four traced
    pixels round it (`lv_sel_w`: the join's depth / normal weight >= 0.3, near before far; `engine/light_vis_rule.h
    sel_choose`), divides the pick's stored weight by the pick's target value at its own surface (as stored it was
    the traced pixel's - specks where the light is stronger), and joins the four samples' sprite sums, leaving out one
    far brighter than the others (`lv_spr_outlier`: the sum is drawn by cluster; one rare draw copied over a 2 x 2
    stood as a speck on the canopy's ceiling under Ray Reconstruction). None alike: it chooses for itself, as before
    (and stores its own pick at the even pixel, as before).
  - Measured (light_vis + deferred_lighting marks, ms, one run each, 6 samples): station night RR 4.84 -> 3.86, FSR
    path night 4.65 -> 3.45; by day RR 3.07 -> 2.90, FSR 2.50 -> 2.37 (no slower by day). Pan 2 rad/s at night RR
    3.91 -> 3.23, FSR 3.23 -> 2.40. The pick pass itself is ~0.3 ms of the light_vis mark at night.
  - Looked at, off against on (`build/trshot/lamps_*`): the night station (`lamps_ni_off/on.png`, crops
    `lamps_ni_pair_*.png`), the jeep with its lights on driving onto the forecourt toward the lit mart
    (`lamps_car_t1..t3_off/on.png`: the bollards' and posts' headlight shadows the same), a 2 rad/s pan at night on
    both paths (`lamps_ni_pan_*`, `lamps_ni_fsr_pan_*`). Stills only.
  - `VIBE_LV_LAMPS=0`: the pick back in every pixel of the lighting pass (the pass still runs). Tests `[lightvis]`
    (the record's packing, the choice of sample, the sprite outlier).

### The lamps' shadow filter (2026-12-10): one shadow ray a lamp, smoothed as a share
- **What it fixes.** The lighting pass gives each lamp of a pixel's choice ONE shadow ray a frame, to a random point of the
  lamp, and which lamps a pixel takes is itself a random pick (the light list, the visibility pass's pick for each 2 x 2).
  In a half shade, and wherever the picture had little time to settle (the camera moving, a surface just come into view),
  that was a stipple of lit and unlit on walls and ceilings that Ray Reconstruction kept (the mall's food court).
- **How** (`vk_engine/render/lamp_denoise.cpp`, `shaders/lamp_shadow_dn.comp`; `deferred_lighting.frag` "THE LAMPS' SHADOW,
  FILTERED"). The lighting pass leaves per pixel the shadowed lamps' diffuse light before their rays (U) and what the rays took
  (E), and the albedo x what haze and fog leave of it (binding 45, rgba32ui, cleared each frame; only where U > 0). A compute
  pass right after it, on the lit picture in place (binding 48 = the staging colour, now a storage image): E and U summed over
  the alike pixels of the 3 x 3 (same plane along the normal, same facing; 2 px apart while the history is short), blended
  with this point's own of last frame (reprojected, held where the view depth agrees; up to 1/10 new a frame; bindings 46/47
  by turn), f = E / U of the blends held within the 3 x 3's own range +- 0.2 (a shadow that moves comes at once), and the
  pixel gets albedo x (E - U x f) added: its lamp light becomes U x (1 - f).
- **Rules.** Only the shadow's SHARE is smoothed - the lamps' light, the albedo and the highlights stay the pixel's own (a ratio
  of averages: the random pick of lamps leaves no bias). People (their own blur: skin_blur.cpp) and mesh roads (their contrast
  curve) are left out. A new term added to the lamps' diffuse light must go into U / E the same way.
- **The highlight goes through it too (2026-12-13, "tower2").** Until then U / E were the DIFFUSE light only: a blocked ray
  dropped the pixel's highlight of that lamp outright, an open one kept all of it - one ray a pixel, never filtered. On a
  metal (no diffuse at all: the lift's steel, brass frames, the window posts at night) and on dark glossy stone (the lobby's
  core wall) the highlight IS most of a lamp's light, so every lamp-lit metal in a half shade was salt-and-pepper grain that
  FSR kept (Ray Reconstruction denoised it on NVIDIA, so it showed on the AMD path). Now U / E are the lamp's whole RADIANCE
  - diffuse x albedo plus the highlight - and the record's `d` is only what haze and fog leave (no albedo); the filter is
  unchanged (its share is now weighted by what is seen). Skin keeps its highlight out (the skin blur needs it apart). It
  holds for every metal and glossy surface in the game under shadowed lamps, not only the tower's.
- **Cost** (RTX, DLSS RR, 640 x 360 inside, the food court): 0.05 - 0.09 ms (`lamp_dn` in gpu-passes); the lighting pass
  unchanged (0.77 ms). `VIBE_LAMP_DN=0`: off.

### The glossy reflection's filter (2026-12-13, agent "render"): one reflection ray a pixel, denoised without RR
- **What it fixes.** The lighting pass traces ONE GGX-sampled glossy reflection ray a pixel ("Ray-traced glossy
  reflections"). Ray Reconstruction denoises it on its path; on the other paths (FSR on AMD, DLSS without RR) the upscaler
  kept it as grain on every polished metal, glossy stone and car paint - the tower's lift steel and brass, the lobby's dark
  wall and floor. The firefly hold and stratified samples of "tower2" only made it finer.
- **How** (`vk_engine/render/refl_denoise.cpp`, `shaders/refl_dn.comp`; `deferred_lighting.frag` "THE GLOSSY REFLECTION,
  FILTERED"). The lighting pass leaves per pixel what the ray brought (raw radiance), the roughness, and the reflection's
  weight in the picture k = rt_w x Fresnel (car paint: the coat's) x occlusion x the shade x what haze and fog leave
  (binding 49, rgba32ui, cleared each frame; not for mirrors under 0.06, skin, hair, eyes, cloth, the mouth, mesh asphalt,
  first-person people). A compute pass after the lamps' filter, on the lit picture in place (binding 48): the raw radiance
  of the alike pixels of a 3 x 3 (same plane, facing, roughness; 1 - 3 px apart by roughness), each weighted 1 / (1 + luma)
  so one bright sample does not make a blot; blended with this point's own of last frame (reprojected by the surface,
  bilinear over the taps whose view depth agrees; up to 1/16 new a frame on rough metal, 1/3 near a mirror; bindings 50/51 by
  turn, rgba32ui: rgb + frames as halves, view depth); the history clamped to the 3 x 3's mean +- 1.25 sigma (a change in
  what is mirrored - the camera moved, a car passed - is taken at once: no ghost) and its length cut to 3 when it was clamped
  hard. Back: lit += k x (filtered - raw).
- **Rules.** Only the reflection ray's radiance is smoothed; the env gradient, Fresnel and occlusion stay the pixel's own. A
  new factor applied to `spec_ambient` after the ray must go into `rf_k` too (or set it to 0 for that material). The pass
  does not run while Ray Reconstruction is on (`dlss_rr_active() && dlss_rr_low_samples` = the shader's `rr_q`): that path is
  unchanged. `VIBE_REFL_DN=0`: off.
- **Measured** (RX 9070 XT, FSR 3 + frame generation, 1280 x 720, the owner's settings): `refl_dn` 0.06 ms in the lobby by the
  lifts, the lighting pass +0.08 - 0.16 ms for the record (4.90 -> 4.98 third person, 5.65 -> 5.81 first person); frame
  sum +0.12 - 0.29 ms. Pictures
  `build/trshot/render_r1_off_day_0` / `_on_day_0` (lobby, still), `render_r1_mov_off_0` / `_mov_on_0` (moving camera:
  no ghost), `render_refl_*` (first person at the lift).

### The renderer round of 2026-12-04: measured first, then three fixes

Asked: "optimise the renderer further; see how the reference game does various parts." Measured first, with nothing
else on the GPU (`tools/perf/views.sh <tag> "<views>" [VAR=val ...]`: fixed views at 1280 x 720 rendered 1:1, the
`gpu-passes` and `[cpuprof]` lines per view into `build/trshot/views_<tag>.txt`, a picture each; `SWEEP=120` in front
runs `VIBE_PROF_SWEEP` once per view and prints it as a table with `tools/perf/sweep_table.pl`. **Never start a sweep
through `run.sh`: a sweep ends before the picture, and `run.sh` starts the game again, four times.**)

- **The frame, before** (ms; the passes over 0.5 ms):

| view | sum | the largest passes |
|---|---|---|
| station forecourt, day | 9.2 | lighting 2.1, upscaler 1.4, ground 0.6, meshes 0.6 |
| forest | 15.1 | ground 3.0, lighting 2.7, trees 1.9 + 0.7 pre-pass, upscaler 1.45, small plants 1.1, ground hit 0.6, plant shadow maps 0.5 |
| the bay at Shoreside | 10.7 | water 1.8, upscaler 1.4, trees 1.35, ground 1.1, lighting 1.0, sea grid 0.5 |
| launch site, tank farm | 10.9 | trees 1.6, lighting 1.5, upscaler 1.45, small plants 1.0, ground 0.9, ground hit 0.6 |
| coast road by the bridge, night, lamps | 13.6 | water 3.0, ground 2.0, upscaler 1.4, lighting 1.1, sea grid 1.05, ground hit 0.6 |
| burnout with the smoke volume | 12.8 -> 14.9 as it goes on | trees 1.9, small plants 1.6, upscaler 1.4, particles 0.2 -> 1.5, lighting 0.9, ground 0.8, sea grid 0.55, smoke simulation 0.45, smoke march 0.25 - 0.5 |

  The CPU's own work (all sections but the wait for the GPU) is 2.7 - 5.4 ms a frame in these views (station and coast
  road highest: recording the mesh draws 0.7 - 1.3, the people and cars 0.8 - 1.2, the acceleration structure 0.4 - 0.5):
  the GPU is what a frame waits for at this size.
- **The tyre smoke's cost was not what the smoke notes say.** They gave `smoke_sim` 3.5 - 6 ms, taken while another game
  copy ran. Alone on the GPU the simulation is 0.45 ms a frame at 110 frames a second (about 0.55 ms a step of one grid).
  The dear part was somewhere else: the `particles` mark, which grew through a burnout to 1.0 - 1.5 ms.
- **Fix 1 - hidden smoke particles are not drawn** (`gpu_particles.comp`, `gpu_particles.glsl sv_hidden_whole`,
  `engine/smoke_volume.h hidden_whole`, test `[smoke]`). The smoking car's own tyre-smoke particles are hidden inside the
  drawn volume (they only mark where its smoke goes), but each was still listed, sorted and rasterised as a large quad at
  half size - four to six flipbook taps a pixel, then thrown away. The simulation pass now leaves a particle out of the
  list when the ball round its quad (1.5 radii) lies wholly where the volume's share is 1. `particles` in the burnout:
  0.2 -> 1.5 ms before, under 0.05 ms all the way after; the same pixels are drawn. `VIBE_SMOKE_DRAW_HIDDEN=1`: as before.
- **Fix 2 - the pressure passes read one picture** (`smoke_fluid.comp` pass 10, `smoke_volume.cpp`; `VIBE_SMOKE_OPT=0`: as
  before). Each of the 12 pressure passes of a step worked out the air's divergence (six taps of the air picture) and the
  ground under the cell's six neighbours (the height lattice) again, though neither changes during the solve. A pass
  before them now writes both into the curl picture (free from the confinement pass to the next step): the divergence
  times the cell squared, and six bits for the neighbours in the ground; the pressure passes and the gradient read that one
  texel. `smoke_sim` 0.46 -> 0.35 ms (-22 %). The smoke is a turbulent flow: two runs with the same settings differ as
  much as before against after (mean difference of a picture 13 of 255 either way; looked at, four pictures).
- **Fix 3 - the ground's bounce light takes the cache** (`terrain_rm_main_gi.glsl`, `terrain_raymarch.frag`
  `RM_GI_CACHE`; scene bindings 69..71 = the cache's three buffers, written at the end of `init_radiance_cache`; setting
  `gi_cache_ground`, menu "Cache: the ground's bounce light too", `VIBE_GI_OPT` bit 128, `scene.lp_flags.x` bit 512).
  The objects' lighting pass has asked the world-space cache for its bounce light since 2026-11-24 and traces a fixed
  share of blocks in turn since 2026-12-03; the GROUND still traced a ray with up to three bounces and their shadow rays
  in every pixel near objects, every frame (`terrain: bounce light 0` in the forest's sweep: -1.2 ms). It now uses the
  same cells, the same turn of feeding blocks and the same calm rule, with a salt of its own (`IC_SALT 4513`: the
  ground's stored value is the mean light arriving and the share of rays that reached the sky, before the ground's own
  colour). Only the ground pass proper (`VIBE_GROUND`, not the first-start variant, the bake or the water passes).
  Ground pass: forest 3.0 -> 1.9 ms (-37 %), the bay 1.13 -> 0.94, coast road at night 1.96 -> 1.84, tank farm 0.9 ->
  0.85, station 0.6 as it was (little ground near objects there). Pictures: the tank farm's apron from close by, off
  against on, 0.89 / 0.08 of 255 (two runs of one setting: 0.73 / 0.07); a frame taken while the view moves sideways
  under a vessel 0.40 / 0.03 - no trail, no patch (`build/trshot/rend1_gb_goff3 / gon3 / xmoff / xmon.png`).
  **Rule: a pass that traces bounce rays per pixel asks the cache first** (include `irradiance_cache.glsl` with its own
  bindings and its own salt).
- **Tried, kept behind a switch: the sea grid as strips** (`VIBE_SEA_GRID_STRIP=1`, `water_grid.cpp`,
  `GraphicsPipelineConfig::triangle_strip`). The sea's projected grid is drawn without a vertex buffer as six vertices a
  cell, so its vertex shader - the bed's height formula up to three times, the swell, four cascades - runs six times a
  grid point: 0.4 - 1.05 ms wherever the coast is within reach, also when no sea is in sight. As one strip a row it
  runs twice: 0.50 -> 0.18 ms in the bay, 1.03 -> 0.37 on the coast road, 0.42 -> 0.15 at the station. The triangles are
  the same on paper, but the picture is not: on a beach the three ways draw the surf's white wash at three widths - the list
  (the default) none, the ray search without the grid (`VIBE_NO_SEA_GRID=1`) a narrow one, the strips the widest
  (three runs each, the same frame: `build/trshot/rend1_sea_sheet2.png`, `rend1_sea_sheet3.png`). Which of
  the three is right was not found, so the list stays the default. Open: find what differs, then switch it on.
  **2026-12-05: found, and the strips are the default** (`VIBE_SEA_GRID_STRIP=0`: the list). Nothing differed in the
  drawing: the surf moves with the ANIMATION CLOCK, which is the wall clock (`anim_time_ = glfwGetTime()`), not the
  frame count - the faster strips reached the test's frame 2500 a few seconds earlier, at another moment of the
  surf's cycle, every run. With the clock held (`VIBE_TEST_ANIM_TIME=100`) list and strips give the same picture:
  the bay 0.21 of 255, a beach from 10 m 0.39, the river-mouth bridge's pier 0.38, the offshore rocks 0.37 (no 16-px
  block more than 2.4 apart; `build/trshot/water_{sea,beach,pier,rock}_{l,s}.png`). **Rule: pictures of water, smoke
  or anything animated that are compared across builds or switches hold the clock (`VIBE_TEST_ANIM_TIME`)** -
  a switch that changes the frame rate changes the moment the picture is taken.
  (2026-12-29: replaced by tiles with an index list, drawn only where the sea can be seen: rendering.md, "The sea's projected grid".)
- **Looked at and left**: sun shadows and occlusion in the lighting pass (under Ray Reconstruction already one blocker
  ray and one shadow ray a pixel - the owner's 40 samples are the setting without it); the upscaler (the vendor's pass,
  1.4 ms at this size, by output pixel); the smoke's rest after 45 s (sleeping when the grid is empty needs a read-back
  and gains only in wind: in calm air the smoke is there that long); the smoke at a lower rate (the outer grid already
  steps every other step; fewer steps show as stepping).
- **What is left, largest first**: the water pass where a river or the sea fills the view (3.0 ms on the coast road at
  night, reflections only 0.36 of it: its parts have no sweep steps yet - add them, then look at what a dark river needs
  at night); the lighting pass's 2.1 - 2.7 ms that is not bounce light (lamps, shadows and material at full size: the
  reference game does these at half size and joins them by depth); trees and small plants (3 - 4 ms at the wood's edge);
  the ground's ray-traced object shadows and occlusion rays (`VIBE_RM_SKIP` 32 took 1.9 ms off the forest's ground pass before
  fix 3 - the switch gates the bounce light too; not measured again after it); recording the mesh draws on the CPU (1.3 ms at the station) once the GPU is
  no longer what a frame waits for.

## Loading and hiccups while moving, 2026-12-10 (agent "hitch")

The owner: "walking around has some hiccups. It might be because the computer is doing a lot of other stuff." Measured with a
scripted traverse (`VIBE_TEST_ROUTE`, below: a drive, walks, a fast drive and a low flight through the station, the interchange,
the shopping centre and inside it, the depot, the tow yard, Shoreside and the beach - two laps, 47 000 frames, the owner's
settings, `VIBE_LOG_FRAME_TIMES` + `VIBE_LOG_CPU_STALL=4`). **The machine was never quiet** (2 - 16 compilers ran beside every
run; the one-copy lock held), so whole-frame times are not a result; the frame thread's own sections are.
- **A thread that waits for its frame jobs keeps its core** (`engine/jobs.cpp wait`). It yielded after 64 empty turns - a few
  hundred nanoseconds - and then slept to the next timer tick. With every core taken by other programs the yield gives the
  frame thread's core away for a whole time slice: `jobs::parallel_for` of 1 ms of work cost 10 - 90 ms. Seen as `+pose-npc`
  (the people's animation, 8 animators a batch: new scope `+np-anim`) wherever people stand - 12 to 180 ms frames, the same on
  the second lap, so not loading. Now it spins (pause) for up to 2 ms since it last had a job, then yields, then sleeps; the
  frame workers run above normal priority (they only run short jobs and sleep between). Walk inside the shopping centre, 3 500
  frames, 6 - 8 compilers beside it: `+np-anim` 7 311 ms in 582 frames (worst 75) -> 52 ms in 16 frames (worst 18); frames over
  16.7 ms 305 -> 117, over 50 ms 36 -> 7, the 1 % worst frame 50.4 -> 26.6 ms. One after the other on the frame thread
  (`VIBE_ANIM_SERIAL=1`) the same animation is 223 ms in all: the work was never the cost. The workers' priority alone changed
  nothing (the traverse's second run). `VIBE_JOBS_OLD_WAIT=1`, `VIBE_JOBS_NORMAL_PRIORITY=1`: as before.
  **Rule: a frame-thread wait for short jobs spins before it yields; `yield` and `sleep` on the frame thread cost a time slice
  on a busy machine.**
- **A shop bin's level is merged on a worker** (`places/shop_goods.cpp shop_poll`, `ShopState::Built`): the products of a bin
  were put together and the merged mesh's index levels made (`build_mesh_lods_cached`: simplified the first time, then a hash
  and a file read) on the frame thread, a bin a frame - the shopping centre's supermarket: 198 frames, 10.1 s, worst 1 022 ms
  the first time; 50 frames, 292 ms, worst 25 ms once the levels are in the cache. Now a streaming job makes both and the
  frame thread uploads: 4 frames over 1 ms, 16 ms in all, worst 4.9 (first time, cache emptied); 1 frame the second lap.
  `VIBE_SHOP_SYNC=1`: as before.
- **A streamed package's parts in one submit a frame** (`places/package_stream.cpp`, `GpuAsyncBatch` as the home places and the
  roadside have it): second lap `place packages` 46 frames over 1 ms, 101 ms, worst 9.0 -> 13 frames, 30 ms, worst 5.6.
  `VIBE_PKG_NO_BATCH=1`: as before.
- New scopes in the people's step: `+npc-feet`, `+npc-hits`, `+npc-pose`, `+np-anim` (the animators on the workers),
  `+np-finish` (palettes, limb guard, sway, faces). `VIBE_TEST_ROUTE=<from frame>[,<laps>];<m/s>,<eye m>,x,z,x,z..;..`
  (`game_loop_test.cpp`): the held camera travels leg after leg, `[route]` lines name each leg's first frame.
- **Not loading, and left** (`tlas`, `+physics` and the traced trees: fixed below): `tlas` is 1.5 - 2.5 ms on most frames and 20 - 60 ms in a few dozen a lap (`+tlas-parts`,
  `+parts-list`); `+physics` 20 - 44 ms some 50 - 100 times a lap (the physics' own job threads - likely the same waiting under
  load, not looked at); `+hw-build` is a worker's and is listed by `VIBE_LOG_CPU_STALL` only because its name has no `-job`.
  Read by code, not measured as a stall on this route: a package sidecar with planting that arrives late asks for a whole
  replant (`package_stream.cpp` -> `veg_replant_request_` -> `finish_veg_replant` + `rebuild_scatter`, both wait for the
  device); every change of the packages' colliders makes the whole static group again (`static_set_group`); any wood cell that
  changes re-picks the traced trees and forces a whole TLAS build (`veg_stream.cpp` -> `veg_rt_valid_`); the road field is baked
  on the frame thread after it was dropped (`highway_field.cpp`); a power line's wire tubes get index levels nobody draws.
- Memory over the two laps (`VIBE_LOG_MEM`): video memory 9.56 - 9.88 GB, RAM in use 3.2 - 5.6 GB, the same at the same places
  on both laps - no growth. Each place's near model was read 4 times a lap (the route passes it four times, beyond its `free`
  between): by design, on workers.

### Frame hitches on a busy machine: `tlas`, `+physics`, the traced trees (2026-12-10, agent "hitch", second part)
The same traverse, one lap (24 300 frames), the owner's settings, compilers beside it; the same exe twice, the old behaviour by
its switches (`VIBE_FRAME_NORMAL_PRIORITY=1 VIBE_PHYS_THREADS=-1 VIBE_VEG_RT_OLD_PICK=1`) against the new.
`VIBE_LOG_OFF_CPU=<ms>` (`engine/thread_prio.h`) says, for a watched stretch that took that long, how much of it its thread ran.
- **`tlas` was not the work.** In its 20 - 108 ms stretches the frame thread ran 1 - 3 ms (78 stretches over 8 ms a lap: 1 902 ms
  wall, 126 ms run). The gather, the sort and the hash are 1.5 - 2.5 ms; the rest the thread was off its core - and whatever
  section is long is the one it is in when it is taken off (`+tlas-parts`, `+tp-write`, `+tlas-vegpick` up to 17 ms). **The frame
  thread now runs one step above normal priority** (`vk_engine.cpp run`; it waits for the screen and the GPU every frame, so it
  takes nothing from anybody). New sub-marks `+tp-pick`, `+tp-write`, `+tp-rest` in `+tlas-parts`.
- **`+physics` was a wait.** Its thread ran 0.1 ms of 9 - 75 ms (51 stretches, 1 362 ms): `PhysicsSystem::Update` waited for a
  job one of Jolt's 15 workers (one a core, normal priority) had taken and was not running. Now 3 workers (a step is 0.1 - 0.2 ms
  of work) at above normal priority (`physics_world.cpp Impl::Jobs`); `VIBE_PHYS_THREADS=<n>` / `-1` as before. New sub-marks
  `+ph-async`, `+ph-static`, `+ph-cage`, `+ph-jolt` - the body adds and removals of streaming packages (`+ph-async`,
  `+ph-static`) were never the slow part.
- **The traced trees keep their slots** (`engine/veg_rt_slots.h`, `tests/test_veg_rt_slots.cpp`): a pick (every 12 m, and on any
  wood cell change) changed the whole list and forced a full TLAS build; now a tree keeps its slot while it is in the set, only
  trees that come in or leave change a slot (hysteresis at the rim: in below shrink 56, out when the pick drops it), an emptied
  slot is an instance with mask 0, and only changed slots get a new record. Trees that came or left in a lap 9.6 M -> 193 k; a
  pick that changes nothing is a refit. `VIBE_VEG_RT_OLD_PICK=1`: as before.
- Together, the lap: frames over 16.7 ms 615 -> 151, over 25 ms 305 -> 23, over 50 ms 66 -> 0, 1 % worst 28.8 -> 15.7 ms;
  `tlas` over 8 ms 87 frames (2 079 ms) -> 0, `+physics` 52 frames (1 420 ms) -> 0 (the first frame aside).
  **Rule: a thread the frame waits for within a frame runs above normal priority and only runs short work.**
- **Left**: the TLAS is still built from nothing in about half the frames (`VIBE_LOG_TLAS`: 11 932 built, 12 669 refitted a lap)
  for reasons other than the trees (something else's references change); a GPU cost, not a frame-thread one.

## Models of their own that come and go (2026-12-25)

The owner: "make sure all new objects are part of the streaming system". What stands still belongs in a place package and streams with
it. A thing that moves by itself has its own loader, and that loader must also GIVE BACK:

- **The cargo ship** (`levels/city/code/cargo_ship.cpp cargo_ship_stream`, rules `engine/cargo_ship.h kBank`): two banks. The ship herself (138 parts)
  is read within 2600 m of the eye and given back past 3100 m; the fine things and fittings (202 parts, groups `d<metres>_` up to
  200 m) within 420 m, back past 620 m. Read on a worker, made into parts 2 ms a frame, freed when the frames that use them
  are done. Her textures go through the texture streaming, the jetty is part of the `harbor` package.
- **The speedboats** (`speedboat.cpp boat_load`, `boat_unload`): read near a boat as before, now given back past 1.5 x that distance.
- Log: `[ship] ... given back`, `[boat] the model given back`. Tests: `[cargo_ship]`.
- **The open air's own life** (`places/outdoor.cpp outdoor_model`, 2026-12-25; [what it is](../../tools/outdoor/README.md)): one loader for all of it, read on a worker, 2 ms a frame
  into parts, given back. Yachts read within 3500 m and given back past 3900, balloons 3600 / 4000, paragliders 2600 / 3000, kites 520 / 620, butterflies while
  flowers are near and 20 s after. Copies share the model's geometry. Log: `[outdoor] ... given back`.
