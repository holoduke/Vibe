# Build and release

[Architecture overview](../ARCHITECTURE.md)

## Shared checkout workflow

- Use `bash tools/dev/bld.sh hotel --game-only` for a named game build while someone else edits tests. Choose a separate folder name per active build. Builds side by side share the processor by themselves ("Build speed").
- Use `--tests` for the short suite and `--tests=all` for all simulations.
- Run `tools/dev/monthly_cleanup.ps1` monthly to inventory cold output. Use `-Apply` while builds and games are idle. Default age is 30 days.
- Run `bash tools/release/release.sh 1.2.3 --check` to check staging syntax and assets. Omit `--check` in a clean checkout for a ship build, tests, staging, paired smoke captures, four archives, notes and a local annotated tag.
- Extract the windows-x64 and people downloads together. The MotionBricks model and startup cache archives are optional. Verify the downloads with SHA256SUMS.
- Staging automatically filters character PNGs when the default Python has NumPy. Set VIBE_ATLAS_PYTHON to select another interpreter such as Blender's bundled Python, or set it to an empty string to skip filtering. The packer compares all decoded channels with the source and only keeps smaller files.
- Graphics types live in settings_types.h and gameplay types in game_settings.h. Include only the settings used in an implementation file. The engine header forward declares both and owns snapshots through private state.

## Lossless release pass (2026-12-16)

The release script renders a baseline with temporary caches, runs `tools/release/compact.py`
on the staged copy and repeats the same view. The second launch populates the startup archive.
`stage.sh` alone also compacts by default. `VIBE_DEFER_COMPACT=1` leaves that step to the
release script. The pass needs Python 3 on PATH. FFmpeg enables audio packing and the Vulkan
SDK's spirv-opt and spirv-val enable validated debug stripping. Missing optional tools leave
those assets in their existing formats. Use a fresh staging directory and matching game and packers.

- `asset-sizes.json` lists the bytes before and after the final pass, excluding caches.
  These sizes precede ZIP compression. Place packages keep their own checksummed files.
- VZ01 stores the original byte count and a zlib stream. VRF1 references a same-directory
  copy by filename and checksum. Only one hop is allowed. The game recognizes both
  markers at read time. Formats include rock bakes, facial data, the base animation,
  character and rock VPK files and packed models. Multipart model headers retain their
  directly readable footer. Identical staged shaders may share a single module file.
- VTX2 keeps the 48-byte texture header and splits each mip into independently checked
  256 KiB pages. Each table entry holds the stored length and CRC32 of decoded bytes.
  Full-size pages with no savings stay raw. The reader seeks to the first requested mip.
  Residency remains per mip. No sparse image feature is needed. VTX1 remains readable.
- FLAC retains the existing audio path so authored references still work. Miniaudio
  detects the payload. The packer compares rate, channels, frame count and every PCM
  sample. Engine impulse responses remain WAV. No loader clips are recompressed.
- `vibe_texpack --verify-compact` reads staged candidates through the runtime decoder before
  replacement. The texture check compares full chains and the tail from 256 pixels down.
  `visual-check.txt` records the before and after screenshot comparison. A mean RGB
  difference above 2 levels or more than 2% of pixels changing by over 16 in any channel
  fails the smoke check. These thresholds allow scene motion. The asset checks are exact.
- In the game, only linear greyscale data with byte-identical RGB channels can use
  R8 or RG8. The image view repeats red into RGB and supplies opaque or original alpha.
  Immutable procedural fallbacks share images after material overrides. Live vegetation
  and road field slots retain independent ownership.

## Build dependencies

The Windows build was verified with Visual Studio 2022, [Vulkan SDK 1.4.370.0](https://vulkan.lunarg.com/sdk/home#windows)
and vk-bootstrap 1.4.371. The game uses Vulkan 1.4 when available and supports
Vulkan 1.3. Shaders target 1.3. On Windows,
`build.ps1` looks for the tested SDK alongside an older versioned installation.
If found, it uses that SDK for the current process. The script keeps a newer
configured SDK and custom directory names. When the path changes it refreshes
the cached headers, import library, glslc, glslangValidator and spirv-opt together.

CMake pins the game libraries. TinyGLTF 3.1.0 and TinyEXR 3.5.0 use their C APIs.
The game, server and CPU animation importer share [miniz 3.1.2](https://github.com/richgel999/miniz/releases/tag/3.1.2)
through `tools/cmake/miniz.cmake`. The standalone importer no longer downloads TinyEXR.

For AMD upscaling, initialize the two submodules with `git submodule update --init --recursive`.
They supply FidelityFX-FSR2 2.2.1 and FidelityFX SDK 2.4.0. For NVIDIA upscaling,
run `scripts/fetch_streamline.ps1` before configuring. It verifies the Streamline
2.14.16 archive, which includes DLSS 310.9.16, even when reusing an older download cache.

## Library history (2026-11-24)

`CMakeLists.txt`, the `FetchContent` pins: glfw 3.4 -> 3.5.1, glm 1.0.1 -> 1.0.3, vk-bootstrap 1.3.295 -> 1.4.341, VulkanMemoryAllocator 3.1.0 -> 3.5.0, Catch2 3.7.1 -> 3.16.1, JoltPhysics 5.2.0 -> 5.7.0, imgui 1.91.5 -> 1.93.0, tinygltf 2.9.3 -> 2.9.7, tinyexr 1.0.8 -> 3.4.0, miniaudio 0.11.21 -> 0.11.26, meshoptimizer 1.0 -> 1.3. FastNoiseLite 1.1.1, enet 1.3.18 and ozz-animation 0.17.0 were the latest already.

- *vk-bootstrap* follows the Vulkan headers' version: 1.4.341 is the one for the installed SDK (1.4.341.1). A newer one wants a newer SDK.
- *tinygltf stays on 2.x.* 3.x is a rewrite with a C API (`tiny_gltf_v3.h`); `tiny_gltf.h` and the `stb_image.h` it carried - which `skybox.cpp`, `frame.cpp` and others include from its folder - moved to an `attic/`. Going to 3.x means rewriting `gltf_loader.cpp` and bringing stb in on its own.
- *imgui 1.92.4+*: the Vulkan backend's pipeline fields moved (`ui_setup.cpp`: `ii.PipelineInfoMain.MSAASamples`, `.PipelineRenderingCreateInfo`). Its `ImGui_ImplVulkan_AddTexture(sampler, view, layout)` now ignores the sampler (the HUD's weapon icons: looks the same).
- After trying a tag and going back (tinygltf 3.1 -> 2.9.7), `build/_deps/<lib>-build` kept the tests the abandoned version had registered and `build.ps1 -Test` stopped at the first of them ("Could not find executable ... tester_v3_c"): delete that folder.
- The vendor SDKs and the Vulkan SDK: the next section.

Checked: all 129 tests, a run of the close view (no errors in the log), the pause menu drawn.

## Vendor SDKs updated (2026-11-24)

- *NVIDIA Streamline 2.14.16 / DLSS 310.9.16, FidelityFX-FSR2 2.2.1*: the newest already (FSR2's own repository ended at 2.2.1). Not touched.
- *AMD FSR SDK 1.1.4 -> 2.4.0* (the `external/FidelityFX-SDK` submodule; the first 2.x with Vulkan on a par with DX12). What changed for us:
  - Layout: headers in `Kits/FidelityFX/{api,upscalers,framegeneration}/include` (included without the `ffx_api/` prefix; the swap chain's structs are in `vk/ffx_api_framegeneration_vk.h`), DLLs in `Kits/FidelityFX/signedbin`.
  - One DLL became three: `fsr3.cpp` loads `amd_fidelityfx_loader_vk.dll`, which picks `amd_fidelityfx_upscaler_vk.dll` / `amd_fidelityfx_framegeneration_vk.dll`. All three are copied next to the exe (`FFX_SDK_DLLS` in `CMakeLists.txt`); `build/amd_fidelityfx_vk.dll` is the old one and can go.
  - `ffxCreateBackendVKDesc`: device, physical device and proc-addr moved into `.deviceContext`.
  - `ffx_api_loader.h` resolves the entry points only with `_WINDOWS` defined (`fsr3.cpp` defines it).
  - `screenshot.cpp` took `stb_image_write.h` out of the old SDK's sample framework; it now takes tinygltf's copy, like `stb_image.h` everywhere else.
  - Checked on the NVIDIA card with `fsr_backend = 1`, `upscaler_auto = 0`: the upscaler context, the frame-generation context and the swap-chain proxy all come up, the picture is right, no errors. Not checked: on an AMD card (where the loader may pick FSR 4), and the frame times.
- *Vulkan SDK 1.4.341.1 -> 1.4.363.1*, vk-bootstrap v1.4.341 -> v1.4.363 to match. Installed beside the old one without admin rights (`vulkansdk-windows-X64-1.4.363.1.exe --root C:\VulkanSDK\1.4.363.1 --accept-licenses --default-answer --confirm-command install copy_only=1`), which sets no environment variable: the *user-level* `VULKAN_SDK` (and `VK_SDK_PATH`) point at it, and `build.ps1` now reads the user-level variable before the machine-level one. Back to the old SDK: delete the user-level variable, delete the `Vulkan_*` lines' values from `build/CMakeCache.txt` (or `-Clean`), vk-bootstrap back to v1.4.341. A changed `glslc` recompiles every shader: the first start after it is the long one.
- Checked after both: all 129 tests, the close view with DLSS + Ray Reconstruction and with FSR + frame generation (no errors, `vk_err=0`, pictures as before). Frame times not compared - another game was using the graphics card during the runs.

## A release ships packed assets (2026-12-01)

`tools/release/stage.sh <version> [--prev <dir>] [--zip]` stages a release from this tree with only what the game reads, in
compact forms; the tree itself keeps its sources and the game reads them as before. 0.8.1 staged this way: 4.4 GB -> 1.4 GB
installed, two zips of 2.15 GB -> one.
- **Textures (`.vtex`, `src/engine/tex_pack.h`)**: the maps that go through `engine/texture.cpp` (the castle's sets, their
  height maps, the stylized grass's normal + height, the rocky ground) as BC7 with every mip made offline, at most 4096 a
  side (`build/vibe_texpack.exe`, encoder `tools/third_party/bc7enc`, MIT). `<source>.vtex` is taken when the source is not
  there, or when the source's size and time are the ones it was made from - so running the packer next to a source in the
  tree gives a developer the same (a quarter of the video memory, no decode); `VIBE_NO_VTEX=1` ignores them. A map BC7 keeps
  worse than 35 dB in a channel (noisy normal maps) is not packed: its source ships. Not packed: maps the game works on with
  the CPU (terrain_pbr, the office's, the foliage's - `stbi_load` in `world_textures.cpp`) and the loading picture (a blit
  source). `VIBE_LOG_TEX_MEM=1`: the file textures' video memory at each upload batch.
- **Models (`.pmesh`, `src/game/mesh_pack.h`)**: a `.mesh` text as integers at the text's own precision, shared corners once,
  meshoptimizer's codecs - reads back as the text's very numbers (`build/vibe_meshpack.exe` checks it). `load_mesh_groups`,
  `append_church`, `append_graveyard` read the text when it is there, else the `.pmesh`.
- **Characters and rock kits (`.vpk`, `src/engine/seg_pack.h`)**: `.qchar` / `.rockf` cut into plain bytes, vertex arrays and
  index lists, the arrays through meshoptimizer's codecs; unpacks to the file byte for byte (`load_skin_mesh`, `rockf::load_kit`
  parse from memory).
- Left out of a release: `.qtc` caches, sources of packed maps, previews / metallic maps / thumbnails, texture sets named only
  in comments (`DROP_RE` in the script - keep it to files proven unused). Unit tests: `tests/test_asset_pack.cpp`.

## Build setup

How it works now. (The five rounds that led here, with every measurement: this file's history, `git log -p -- docs/systems/build-and-release.md`.)

| build | command | what it is |
|---|---|---|
| dev | `./build.ps1`, `bash tools/dev/bld.sh` | `build\`: full optimisation per file (`/O2 /Ob3 /Gy /Gw /arch:AVX2`), precompiled headers, no whole-program pass |
| a folder of one's own | `./build.ps1 -Name <x>`, `bash tools/dev/bld.sh <x>` | `build_<x>\`: the same build, its own lock |
| ship | `./build.ps1 -Ship` | `build_ship\`: dev + `/GL /LTCG`; a release is made from it (`tools/release/stage.sh`) |
| ship + profile | `tools/perf/pgo.sh` | the same, optimised by a recorded profile |
| debug | `./build.ps1 -Config Debug` | `build_debug\` |
| clang | `./build.ps1 -Clang` | `build_clang\`: a second compiler's opinion and its timing report; 3 unit tests differ in it, so never the default |

Why the flags are what they are (each was measured or bisected):
- `/Z7`: debug information in the object file. No `.pdb` that all compilers queue for, and an object can be cached.
- `/arch:AVX2` is the baseline of every CPU next to a ray-tracing GPU; `src/cpu_check.cpp` says so in words on an older one (`VIBE_TEST_CPU_CHECK=1` shows the message anywhere, `VIBE_TEST_CPU_CHECK_QUIET=1` on stderr only).
- `/fp:fast` off: it broke a per-frame uniform (a sky-coloured wash), and the server must give the same numbers everywhere. `/Qpar` off: its hidden thread pool competes with `jobs.h`. `/GS` on: the game reads packets. `/DEBUG:FASTLINK` off: the crash dumper needs the whole `.pdb`.
- `GLM_FORCE_INLINE` in the animation library and the ship build only: an animated person costs 169 us with it and 196 without, the cars' physics and the game's frame in the town (6.12 ms with, 6.16 without) are the same either way, and a file full of matrices compiles 2 - 12 times slower with it.
- The physics library as a game ships it: no debug renderer, profiler hooks, floating-point traps or serialisation.
- The set-up files of `VIBE_ENGINE_COLD` (`CMakeLists.txt`) are compiled without the optimiser in the dev build. Only files with nothing per frame in them: the whole engine that way is a game ten times slower.
- Shaders: `glslc --target-env=vulkan1.3 -O`, a dependency file each, so a `.glsl` rebuilds only what includes it.

**The city's library** (`levels/city/city.dll`, what it is: places.md "The level"): the target `vibe_city`, built with the game by `build.ps1` and `bld.sh`; by
hand it is `cmake --build build --target vibe vibe_city`. `tools/dev/level_exports.cpp` reads its object files and lets the exe export exactly the
functions they ask for, so nobody keeps a list. `tools/release/stage.sh` ships it with the city's data and stops when it is missing.

**Hooks**: `VIBE_TEST_NO_CLOSE` (`window.cpp`: a close from outside is ignored - a measuring run that a window-closing script must not end; `--frames` and the menu still end it), `VIBE_PROF_ALWAYS=1` (the GPU pass times once a second in every state).

## macOS (2026-12-29)

The game builds and runs on Apple silicon through MoltenVK, without ray tracing (Metal's is not in MoltenVK). `tools/mac/build.sh` builds
into `build_mac/` (its first lines say what to install), `tools/mac/play.sh` starts the game; the first start puts lighter settings in
`vibe_settings.cfg` (`tools/mac/light_settings.sh`) and keeps the old ones as `vibe_settings.cfg.before-light`.

- **Windows compiles none of it.** The Mac's own files are `src/platform/macos/`, `tools/cmake/macos.cmake` and `macos_targets.cmake`
  (included under `if(APPLE)`) and `shaders/taau_metal.glsl`. In a shared file a difference stands behind `__APPLE__`, `VIBE_NO_RT` or
  (shaders) `VIBE_METAL`: chosen by the compiler, never while the game runs.
- `vulkan_no_rt.cpp` answers the ray tracing calls with nothing and keeps destroyed objects for a second; the shaders' ray queries are
  defined as "meets nothing" (`macos.cmake`). `platform.cpp` sets the lighter defaults.
- TAAU is the upscaler: its own shader there, with the camera's jitter as for DLSS and FSR (`upscale_plan.h external`).
- Not there yet: the movie recorder and the films on Neo City's screens (`video_rec_off.cpp`, `video_play_off.cpp`).

## Build speed

**Four things make it fast.**

1. **One pool of compile slots for the whole machine.** Every `build.ps1`, in whatever folder or worktree, opens the same named semaphore (`vibe_build_slots`, one slot per thread) and hands it to Ninja as its jobserver. A build alone uses all 16 threads, two share them. The compilers run below normal priority, so a game that is being played goes first. With under 7 GB of memory free fewer run. `VIBE_BUILD_JOBS=<n>` sets a number by hand, outside the pool.
   Until 2026-12-27 this was `ninja -l 16`, and builds strangled themselves: Ninja's load figure sinks slowly, so after a burst it ran one compile at a time. In the logs of five folders between 22 and 79 % of the time of the big builds had two compiles running or fewer.
2. **A compile cache all work folders share**: `tools/dev/vibe_cc/vibe_cc.cpp`, a small program that stands in front of the compiler for the game's own files (`tools/cmake/vibe_cc.cmake` builds it and puts it there). What one folder compiled every other one takes: after a merge the first folder compiles, the others copy.
   - *A hit*: same compiler, same arguments, same source, and every header the compiler read then has the same content now (the tree's files by content, the SDKs and dependencies by size and time).
   - *Precompiled headers*: MSVC ties an object to the very precompiled header it was made with. So that header is made once for the machine, inside the cache, and every folder compiles against that one. sccache cannot do this.
   - *Paths*: stored with the tree's folder taken out and written back as the asking tree's, so Ninja watches the right headers. sccache replays the other tree's paths; an edited header then rebuilds nothing.
   - *When in doubt it compiles*: a header edited during the compile, `__DATE__` in it, a definition that names the tree (`VIBE_SOURCE_DIR`), a damaged file in the store.
   - `VIBE_CC=off` in the environment: without it. `VIBE_CC_RECACHE=1`: compile and store anew (for timing). `vibe_cc_<hash>.exe --stats` (in `%LOCALAPPDATA%\vibe_build_cache\bin`): how much it saved. It holds 25 GB at most, the longest unused goes first.
   - After a change of it: raise `kVersion`, run `tools/dev/vibe_cc/selftest.ps1 <exe>` (three seconds, two small trees).
   - *Known limit*: a new header that hides one found further down the include path is not noticed.
3. **No function the optimiser chokes on.** Its time grows far faster than a function's length, and every wide rebuild waits for the slowest file. `perl tools/dev/build_times.pl <folder>` lists the slowest; `/d2cgsummary` added to a compile names the function; `perl tools/dev/fn_parts.pl <file> <function> [--level=2] [--apply]` cuts it into `vibe::fn_part` pieces as it stands. This round: `npc_world.cpp` 122 -> 19 s, `car_crash.cpp` 59 -> 9, `cage_car.cpp` 44 -> 10, `character_animator.cpp` 41 -> 12, `party_centre.cpp` 35 -> 8. **A file over 20 s wants cutting.**
4. **Everything fetched or made once.** Dependencies are read from the main tree's `build\_deps` (declare with `vibe_dep(...)`), the vendors' SDKs from its `external\` (`vibe_external(...)`), compiled shaders from `%LOCALAPPDATA%\vibe_build_cache\shaders` (`tools/cmake/shader_cache.cmake`), the compiler's environment from a file beside it. sccache (`winget install Mozilla.sccache`) serves the dependencies' own files.

**Measured 2026-12-27** (8 cores / 16 threads, the game, both test programs and the animation bench; other work running on the machine now and then):

| what | time |
|---|---|
| nothing to do | 1 s |
| the game's own code from nothing, cache empty | 341 s with the old long functions and forced inlining, 219 - 236 s now |
| a brand-new worktree and folder, 1572 steps, the code known to the cache | 61 s (665 of 733 compiles copied) |
| `vk_engine.h` touched, 216 steps, another build beside it | 257 s with `-l 16`, 203 s with the pool, both before the long functions were cut |

**Rules**
- New functions and variables go in a system (`vk_engine/systems/`, [code map](code-map.md) "Systems"), never in `vk_engine.h`: over 260 files read it, and it changed 94 times in the week before the systems were made.
- `vk_engine.h` includes neither `physics_world.h` nor `net/net.h`: a type it must name goes in `physics_types.h` / `net/player_state.h` or is forward-declared.
- `src/engine/pch.h`: the standard library and glm, nothing of the game's, nothing that brings `<windows.h>`.
- No full path, date or commit id in a header or a shader: it defeats the caches.
- A function of more than a few lines does not belong in a header that several files include.
- Warnings are worth reading: the noisy ones are off, so what is printed is real. (The 9000 lines of before hid a variable read before it was set.)

**Without a build**: `VIBE_HOT=1`, and what is saved is taken in while the game runs; an error keeps the old version and shows on screen.
- *Shaders* (`engine/shader_hot.h`).
- *Code* (`engine/code_hot.h` says what it takes and what not; dev build only): a saved `.cpp` of the engine or of the city (`levels/city/code`) is compiled by the build's own command and loaded into the running game; variables keep their values. Its limits are said on screen: a changed struct needs a build. It reads `vibe.map`, the linker's list of names beside the exe (`city.map` beside `city.dll`), which only fits the exe of the same link; the dev build therefore does not fold equal functions into one (`/OPT:NOICF`).

 The settings file is read again when it is saved from outside the game (`VIBE_NO_SETTINGS_RELOAD=1`: not).

**Tried and not used**, so nobody has to again: unity batches (one changed file rebuilds eight, and every name clash is everybody's broken build), C++ modules (cannot be cached), other linkers and link switches (the link is 2 s), the engine as several libraries (Ninja already rebuilds only what changed), tests without the optimiser (quicker to build, slower to run), `/O1` or `/Ob1` (no cheaper), a second machine (it is rarely on).

## Shader size

A function in a shader is pasted in at every place that calls it; there are no calls on the card. The landscape's height formula is some 50,000 instructions, so every caller of it weighs that much: in the file, in the driver's memory and in the seconds a first start compiles. The round of 28 December 2026 took all compiled shaders from 71.6 to 52.4 MB without changing what they work out.

| shader | before | after | compiled on a first start, before | after |
|---|---:|---:|---:|---:|
| landscape, hit on the patches | 3.47 MB | 2.02 MB | 60, 55 s | 31, 31 s |
| the ground's texture bake | 3.95 | 2.59 | 61, 56 | 27, 27 |
| landscape, summer | 4.07 | 3.18 | 57, 50 | 46, 44 |
| water pass | 3.19 | 2.29 | 34, 30 | 28, 27 |
| objects (`cube_gbuf`, and its twin for whole lists) | 2.81, 2.56 | 1.49, 1.49 | 26 and 24, 25 and 23 | 11 and 12, twice |
| people and sharks (`cube_gbuf_skin`; was the objects' shader) | - | 0.72 | 26, 25 | 2, 2 |
| trees and rocks (`veg_gbuf`), leaves (`veg_mesh_gbuf`) | 1.20, 0.98 | 0.52, 0.48 | 6 and 4 | under 2 |
| the lighting | 0.93 | 0.70 | 9, 8 | 7, 7 |
| **all of them ready** | | | **145, 131** | **79, 78** |

RTX 4080 machine, a first start on demand (`VIBE_TEST_COLD_COMPILE=1 VIBE_NO_PIPELINE_CACHE=1`), two runs of each build in turn, several shaders compiling at once. The first picture comes as soon as before (after 36 s). Another build on the machine doubles these times: one pair came out the other way round (170 before, 208 after). Take several. The landscape and the lighting cost the same in a frame as before: the card already ran only the branch it needed. The objects' pass is a quarter shorter (next heading).

**To find what is big**: `perl tools/dev/shader_copies.pl <source> [-D...] [function]` lists what a shader (or one function of it) pastes in: instructions, copies, name (counted before the optimiser: what it lists may be cut later). The defines of each shader are in `tools/cmake/shaders.cmake`.

**What made the difference, and the rules that follow**
- *A big function is called in one place.* Several points to ask it for go through one loop marked `RM_ONE_COPY` (`[[dont_unroll]]`, or the compiler unrolls it and pastes again). The loop carries a small state: which point is next, what to do with the answer (`rm_patch_hit`, `raymarch_far_impl`, `rm_h3_fetch`, `wc_stream_at`, the asphalt in `road_mesh_surface`).
- *Two branches that end in the same big call* set its arguments and share the call after them (the paste into the ground in `cube.frag`).
- *The corners of a noise cell are hashed together* (`shaders/corner_hash.glsl`): asked one by one, each worked out the same halves again, and that was two fifths of the ground's and the water's shaders. A new value noise uses `ch_h21` / `ch_sin` / `ch_h3` with `ch_mix`; the noises on whole numbers have their own four at once (`cl_hash4`, `wm_hash4`).
- *A hash is `precise`.* Left free, the driver rounds the four corners each in its own way, a corner then differs between the two cells that share it, and every stain on a wall has a broken edge. Nothing but a picture shows it: compare the old build's and the new one's. And a noise that is already in the world keeps its rounding: `cs_noise` (concrete) kept its four separate hashes, because the joined one moved every crack and stain of the town's kerbs.
- *What is asked several times at one pixel is asked once and kept* (`rm_bay`, the sand under the pixel, was asked seven times).
- *An old route behind a switch is still compiled.* The decals' first version sat in the lighting shader three times, a fifth of it, and ran only with `VIBE_NO_GPU_DECALS=1`. It is gone; the switch now leaves the decal store out.

### Registers: why a smaller shader can be a slower one

The card gives every pixel of a shader the registers of its fullest line, in steps (this driver: 96, 128, 168, 255). The more each takes, the fewer are in flight at once. So one number held from the top of a shader to its end is paid for by every pixel, and a change that saves instructions but goes up a step loses. The objects' shader did: 168 before the round, 255 with the joined hashes (its pass 15 % slower), 128 now.

- **To see it**: `tools/dev/shader_regs.cpp`, a program of its own (built by `shader_regs.ps1` beside it): `shader_regs <shader folder> cube.vert+cube_gbuf.frag` prints the driver's registers, size in bytes and local memory in half a minute, without the game. `python tools/dev/shader_live.py` lists the fullest lines and what is held there, by the line that made it.
- *A build for each kind of draw* (`tools/cmake/shaders.cmake`): `VIBE_OBJECT_ONLY`, `VIBE_SKIN_ONLY`, `VIBE_VEG_ONLY`, `VIBE_TERRAIN_ONLY` set what that kind never has to a constant (`GPU_PLANT`, `KIT_BUILD`, `vVegInfo` in `cube.frag`), and the compiler drops the rest. It cannot see from a value in memory that a plant is never a wall. A new kind of material says there which builds carry it.
- *A record is read where it is needed.* `part_batch.glsl` copied the part's 40 numbers at the start and held them to the end; `pc` now reads them in place.
- *Local memory is not always a shortage*: the ground's 1168 bytes are tables of constants behind a check of the area.
- *Measured, and left alone*: the on/off test switches (`RMDBG`, the test views at the end of the lighting) cost 0 - 1 % of a shader's size and no registers. The lighting's fullest line (266 numbers, a lamp's ray through the blades of grass; 168 registers) is held by what the pixel still needs after its lamps: to get it under the next step a quarter of that would have to go.

What it gave, same pictures (RTX 4080, 1280 x 720 with the upscaler; old and new build): the objects' pass 0.79 -> 0.56 ms (a street at night), 0.90 -> 0.67 (the service station), 0.30 -> 0.22 (open country); the whole frame 0.02 to 0.5 ms shorter of 8 to 12, at each of fourteen places by day and by night.

## Build logs

`tools/dev/bld.sh` writes the compiler's whole output to `build/trshot/<folder>.last-build.log`, replaced by each build. The test reports stay in the build's `tests` folder.

## Vulkan 1.4 (2026-12-03)

The SDK installed is 1.4.363.1, the latest LunarG release (checked 2026-12-03); vk-bootstrap 1.4.363 (it follows the headers) and VulkanMemoryAllocator 3.5.0 are the newest that go with it; glslc is shaderc 2026.4. `setup.cpp init_vulkan` now asks for **1.4 when the loader and the GPU's driver have it and 1.3 otherwise** (nothing of 1.4 is required: the second machine and older drivers run the same code), and the log says which: `[gpu] Vulkan 1.4 in use (GPU's driver offers 1.4.357, loader 1.4.357) - driver: NVIDIA 621.01`, then which 1.4 features the driver has. `VIBE_VK_13=1` asks for 1.3 on any machine. On the RTX 4080 (driver 621.01): 1.4, all listed features present. What 1.4 gave: no frame time - none of the extensions the game enables became core in 1.4 (acceleration structures, ray queries, shading rate, device fault, position fetch, memory budget stay extensions; `VK_KHR_dynamic_rendering`, `synchronization2` and `get_memory_requirements2` are still enabled by name because the FSR 3 library looks its functions up under the KHR names). Looked at and left:
  - *Host image copy for the texture streamer*: the upload is already off the frame - a job decodes into a staging buffer, the main thread records one copy that nobody waits for (`texture_stream_upload`). And this driver reports `identicalMemoryTypeRequirements = false`: an image that may be written from the CPU gets another kind of memory than a normal one.
  - *`VK_KHR_pipeline_binary`*: the driver says it does not prefer the application's cache over its own; the cold compile is the driver's compiler at work (1 - 2 minutes for the terrain), which a different container for the result does not shorten. The lite shader covers the wait.
  - *Push descriptors, maintenance5/6, local read, 8-bit indices*: nothing drawn today would use them.
  - Not done: `VmaAllocatorCreateInfo::vulkanApiVersion` is still unset (the allocator then never asks the driver whether an image wants its own block of memory). It changes where every image lives, so it wants its own measured round.

## The second machine (AMD): revalidation and the checklist (2026-12-04)

The owner, after playing on the AMD machine (`garage430`, RX 9070 XT, the FSR path): "i dont see a road. just dirt. i also saw cars jumping over the bridge. also around the concrete block of fuelstation quite some artifacts. holes and grass in the air. do a revalidation." **The machine was off during this work** (no answer on the network all evening): nothing below was seen ON it. What was done is what can be done from here, at the root of each suspect.

- **Suspect 1, the copy itself (the likely one)**: it was made by hand while a build ran here. That day the scene block (`scene_ubo.glsl` <-> `scene_ubo.h`) grew twice IN ITS MIDDLE (`hw_jn` 8 -> 12 -> 20): an exe of one moment with compiled shaders of another reads everything after `hw_jn` from the wrong place - the lighting ports, the water, the stream, **the level's ground shapes (the station's terrace: `stamps`)**, where people stand - and nothing said so. Two things now make that impossible to miss: (a) **the exe checks its shaders folder at start-up** (`engine/spirv_layout.h`, `descriptors.cpp scene_layout_check`): the block's last member is `layout_end` and STAYS last (new members go before it; `static_assert` in `helpers.cpp`); the never-run shader `layout_probe.comp` reads it; the exe finds that member's byte offset in the probe's compiled file (`spirv_block_last_offset`: the highest `Offset` of the uniform block at set 0 / binding 0 - the optimiser drops names and unused members, never moves one) and compares it with its own. A difference, or no probe (an older folder): one log line `[shaders] The shaders folder ... does not belong to this vibe.exe ...`, a message box for somebody who plays, and the game stops (`VIBE_NO_LAYOUT_CHECK=1` goes on). Seen: the good case's line in every log (`[shaders] ... belongs to this exe (scene block 18080 bytes)`), the bad case by taking the probe away (`fix1_guard.log`). Test: `tests/test_spirv_layout.cpp`. (b) **`tools/deploy/second_pc.sh [<build name>] [--stop] [--fresh-cache]`** copies ONE finished build as a whole: waits for and holds that folder's build lock, refuses while the game runs there, exe + DLLs + shaders (mirrored) + assets (mirrored), reads back and compares, writes `deploy_stamp.txt`.
- **Suspect 2, holes**: bomb craters of earlier sessions and tests were in that machine's own `cache/regions` (see "Craters are the session's", same day). `--fresh-cache` empties it; the new exe writes none.
- **Suspect 3, what one driver forgives and another need not** - a run here on the FSR path with the validation layer (`VIBE_VK_VALIDATION=1`, settings `upscaler_auto=0; fsr_backend=1; dlss_rr=0; dlss_fg=0`; the log is kept as `build/trshot/fix1_amd_valid.log`; with GPU-assisted validation the start takes 13 minutes and a frame 0.4 s - stop it once the frames run). Errors found and FIXED: the upscaler SDK's compute shaders declare `SPV_KHR_compute_shader_derivatives` and the device did not ask for `VK_KHR_compute_shader_derivatives` (now asked for when there, `setup.cpp`, log `[gpu] compute shader derivatives ...` - this is on the AMD-only path: its ML upscaler's prepass); `gpu_particles.vert` read two storage buffers not marked `readonly` (needs a device feature that is not asked for; `GPUP_RO`). Errors found and NOT fixed (none of them explains a missing road; listed so the next look starts here): the particles' sets take three descriptors by COPY from the scene's set, whose pool is update-after-bind while theirs is not (`gpu_particles_gpu.cpp`; `VUID-VkCopyDescriptorSet-srcSet-01918`); the scene depth is bound to the particles as `DEPTH_READ_ONLY_OPTIMAL` while the image is in `SHADER_READ_ONLY_OPTIMAL`; two pipelines are made with `lineWidth` 0 (must be 1 without wide lines); one sampled image is still in `UNDEFINED` layout in the first frame (which one: the layer names only a handle - give images debug names); a layout change straight after a buffer-to-image copy without the copy in the barrier's source (`WRITE_AFTER_WRITE`); the frame-generation SDK's replacement back buffers presented in a layout its own command buffer does not expect (inside the SDK's proxy swap chain). No error at all from the terrain, the road field, the patch mesh, the grass placement or the bake.
- **"Cars jumping over the bridge"**: the ride model's deck fix is of 2026-12-03 (`car_ground` takes `highway::deck`); an exe copied before it does not have it. Same code on both machines: nothing AMD about it. Not seen again here (`fix1_amd_local_bridge.png`: the coast road's bridge on the FSR path, cars on the deck).
- **THE CHECKLIST for the second machine** (in this order; stop at the first that explains it):
  1. `ping 192.168.2.74`; `tasklist /S 192.168.2.74 /FI "IMAGENAME eq vibe.exe"` - if the owner plays there, wait.
  2. `bash tools/deploy/second_pc.sh <build> --fresh-cache` (never copy by hand, never while that folder builds).
  3. Start it (the `schtasks /Create /S ... /TN VibeRun /TR <cmd file> /SC ONCE /ST 23:59 /IT /RU gillis /F`, `/Run`, `/Delete` recipe; a `*Shot.cmd` there with `VIBE_CFG` for pictures), read `vibe.log` over the share: the `[shaders] ... belongs to this exe` line must be there; `[gpu]` lines say which Vulkan (1.4 there; `VIBE_VK_13=1` forces 1.3 - try it when a picture is wrong) and which extensions; `[devfault]` after a crash.
  4. Picture pairs, the same cfg on both machines with the FSR settings above here: the coast highway (1648, 44, 640, yaw 0.3), the river bridge, the station's slab from four sides (round 1615, 545), Shoreside (the south highway's mouth at 1735, 2577), the launch site (x 1500). A difference that is NOT there with the FSR settings here is the driver's: run the validation layer here first (item 3 above), then bisect on the machine with `VIBE_RM_SKIP` and the shading test.
  5. Shader rules that only bite there: no read of a variable that is not set on every path, no array index that can leave its range (clamp it), no `inversesqrt` / `normalize` / `pow` of what can be zero or negative, no storage buffer written (or not `readonly`) in a vertex stage, alignment of everything the specification gives an alignment for (the acceleration structures' scratch address, 2026-11-17).

- **[2026-12-06] The driver fell over on the AMD machine: what is known, and what now tells us next time** (agent "crash"; the owner: "On the other PC the AMD driver crashed"). After 35 minutes of play (flying, far-chart jumps, shooting, a car blown up) the device was lost with a page fault: a READ at `0x6036A6000`. The restarted game got a device in 11 s, then no swapchain for 11 s, and gave up. **The cause is not proven.** What was found and done:
  - *The address named* (`core/mem_log.cpp` "GPU address map", `vk_engine.cpp dump_device_fault`): the log had only the number. Every buffer, image and memory block the allocator makes is now kept by GPU address (block base = a buffer's device address less its offset), with the 8192 resources and 512 blocks let go last. On a device loss each address of the fault report is looked up and said in words (`[devfault]`: in a LIVE resource, in one LET GO n frames ago, in a block GIVEN BACK, or not known), then what was let go in the last 600 frames. Cost: a map insert per create. `VIBE_NO_GPU_MAP=1` off; `VIBE_TEST_GPU_MAP=<frame>` prints a self-test (a live and a destroyed buffer).
  - *The restart* (`crash_handler.h want_start_again / start_again`, `main.cpp`, `setup.cpp init_swapchain`, `log.cpp`): a start whose swapchain cannot be made is a driver that is not back yet - nothing on that device will work. The game ends and starts a new copy of itself after 4 / 8 / 15 / 30 s (four in a row at most; `VIBE_START_AGAIN=<n>` is set by the game for that copy, which writes on in the same log). `VIBE_TEST_SWAPCHAIN_FAIL=<n>`: the first n starts fail there.
  - *Validation on the FSR path* (the recipe above, idle at the reported place and a driven run): one new error, fixed - **binding 74** (the normal maps' own heights) is rewritten by the texture streamer like 3 / 4 / 12 but was not `UPDATE_AFTER_BIND` (`descriptors.cpp`): a set that frames in flight had bound was updated. The other errors are the known ones (bindings 29 / 11 depth layout, the particle set's copies, a write-after-write after an upload, one image in UNDEFINED) - none reads freed memory.
  - *"An invalid acceleration structure reference"* (VUID 12281) appears for a frame or two of a driven run when many places are given back at once. Checked from our side and judged a false report of the layer: the addresses it names are the trees' structures, made once at start-up and never freed, and parts in use for many frames. `VIBE_CHECK_TLAS=1` (`helpers.cpp`) now tests three things per instance - the structure lives, a build or copy was recorded for it, and its buffer lives (the address map) - and reports nothing in the same frames, nor in a 9000-frame flight round the places.
  - *Ruled out*: the plants' stop-depth pass (not in the build that fell), the deferred set holding an old streamed view (rewritten every frame), the streamer's and the bodies' free timing (reviewed), the batched arena's growth and eviction (reviewed).
  - *Still open, most likely first*: (1) something only the AMD driver trips over in the long FSR + frame generation session - the next loss names its address; (2) the session was a LAN client whose host ran another build: the road works' state was refused over 600 times (`[works] a damaged state from the host`), and it is again between today's main and the working tree - **two builds with the same protocol number disagree on a layout**; the works check caught it, other messages have no such check.
  - **Rule**: a device loss is read from `[devfault]` first. A resource "LET GO n frames ago" with n below `kFrameOverlap + 2` is ours; "LIVE" in a buffer is an index out of range in a shader; "not known" is the driver's own memory (the swapchain, the upscaler).

## File sizes and memory, third round (2026-12-06)

The owner: "Do another file sizes round. Optimize where needed." Measured first, then only what clearly helps (agent "sizes").

**What is how big** (the tree at `origin/main`, the 0.11.2 release, a 1280 x 720 run):

| | size | the biggest parts |
|---|---|---|
| the tree's tracked files | 2371 MB in 2313 files | jpg 617 MB (8K wall scans 435), png 527, `.mesh` text 470, `.bin` bakes 361, rock kits 101, the trailer 87, wav 72 |
| the repository's pack | 2.22 GiB | 738 MB of it are earlier versions of files no longer in the tree (characters 203, screenshots 100, an earlier trailer 89, rock bakes 86) |
| the release, installed | 1424 MB (zip 1130 MB) | `.bin` 361 MB (rock bakes 268, the loader's clips 77), `.vtex` 218, DLLs 192 (the upscalers), png 187, jpg 179 (the ground's scans 152), `.vpk` 94, wav 72, shaders 44 |
| `cache/tex` in the shared tree | 4.5 GB | 1.4 GB this cook's copies, 3.1 GB copies of cooks 0, 2 and 3 |
| video memory, the engine's | 3.7 - 4.1 GB | textures 1661 MB, geometry 967, storage images 456, acceleration structures 367, render targets 353, storage buffers 306 (service station) |

**Changed** (each measured; pictures in `build/trshot/sizes_*`):

- **The half-size rock kits in an array of their own** (`nature/rock_bake.cpp`, `state/rock_bake.h`, `shaders/rock_breaker.glsl rk_bake`, scene binding 76): the shore, cliff and river kits are baked at 512 (141 of the bake's 290 layers) and were doubled into the 1024 array - four times their bytes. They now go up as they are into a second array whose levels are the first array's from its second on (the 512's own 32-texel level is not taken), so a sample finds the texels it found before; `rk_bake` picks the array by the piece's number, and the other pieces' and the breaker's layers close up in the first array. Which pieces: `gfx.rock.y` from bit 4 the first, from bit 12 how many (the switches keep bits 0 - 3; no change of the block's layout). Only half-size kits that follow one another go there; any other is doubled as before. **Rock bake 387 MB -> 199 + 47 MB**; start-up no longer copies the growing array once per kit. `VIBE_ROCK_BAKE_ONE_ARRAY=1`: the one array, as before (the A/B of `sizes_rockc_one.png` / `sizes_rockc_two.png`, a river rock from 3 m).
- **The beach model: small edge breaks only along the long edges** (`tools/beach/beach_lib.py cbox`, `SOFT_R` / `SLAT_R`; `write_mesh` now through `tools/mesh/mesh_parts.py`): a box whose edge break is 6 mm or less (the planks of the deck, the walk, the stairway and the pier, small trim) is written as an eight-sided bar with flat ends - the four long breaks and all normals are the chamfered box's, the breaks round the two small end faces and the eight corner triangles go: 28 triangles for 44. A break of 4 mm or less (the sunbeds' slats, under their mattresses) is not modelled, only shaded: 12 triangles. **357 000 -> 274 000 triangles, the model's text 62.2 -> 47.7 MB** in two parts of 42.9 and 4.8 MB (no file over the host's 50 MB advice; in the pack 5.6 -> 4.6 MB), packed for a release 7.6 -> 6.1 MB. `beach.col` and `beach.nav` came out byte for byte the same. Larger breaks (beams, furniture, the bar) are modelled as they were. Tried first and taken back: no break modelled at all up to 6 mm (234 000 triangles) - the same from standing height, but from half a metre the deck's planks lost their rounded edges (`sizes_deckc_before.png` against `sizes_deckc_after.png` is the pair of what was kept). Not done: one sunbed / parasol / bottle drawn many times - the `.mesh` format has no instances, every copy is its own triangles.
- **Texture cache: an older cook's copies go after 3 unused days** (`engine/tex_cache.h parse_name / old_cook_copy_goes`, tests `[texformat]`): a cook-version change left every earlier copy in `cache/tex` for the 30 days of the unused-texture rule. A copy whose name carries an older cook's version goes when nobody used it for 72 h (only a build of that cook reads it, and using it renews its time); an unversioned one only when this cook has its own copy or marker of the same pixels (until then it is what the texture is drawn from). The clean-up logs what it freed (`[tex-cache] clean-up`).
- **A release leaves out Blender scenes** (`tools/release/stage.sh DROP_RE`, `\.blend$`): nothing in `src/` opens one; 0.11.2 shipped `assets/rocket/rocket.blend`, 8.4 MB.

**Before / after** (frame 2400 after `VIBE_TEST_MENU=go:<spot>`, the engine's own video memory; RAM in use moved between 3.5 and 4.4 GB from run to run both ways and says nothing here):

| place | before | after |
|---|---|---|
| the chapel | 3698 MB | 3552 MB |
| the service station | 4111 MB | 3966 MB |
| the beach (with the 234 000-triangle model that was taken back; the kept one was not measured there) | 3716 MB | 3536 MB |
| the castle car park | 3730 MB | 3584 MB |

Start to "init done": 13.6 s before, 13.1 s after (one run each).

**Checked and left as it is**: the beach and the pit bring no new texture, the heath cards are part of the plant atlas (cached in its block format), the weapon icons are 1280 x 256; the textures still held as RGBA8 are the ground's scan sets (first proposal below); the ground's scan sets ship only the two maps the game reads (colour, normal); the 270 sounds are mono 16 bit at 44.1 kHz (46 MB) and the five records at 24 kHz (25 MB); shaders are built with `-O` and without debug text; the pipeline cache is not in a release; no shipped file over 0.1 MB is unread except the `.blend` above.

**Proposed, not done** (bytes, and why not):
- The ground's scan sets' heights out of the normal maps' alpha (12 maps of 21.3 MB in RGBA8 -> BC5 + BC4, about 155 MB of video memory): every read in the terrain and road shaders has to go through `nm_height`; those files were being edited by others during this round.
- The two R32F height pictures of 4097 x 4097 (66 MB each, bindings 8 and 17): the delta as R16F would save 33 MB; needs a look at precision on the highest ground.
- `levels/city/office/tex/screens.png` (4096 x 6144, 40 MB in a release, decoded at every start to find its cached copy) and the ground's 14 normal JPGs (92 MB, 9 - 10 MB each where BC5 with mips is 5.6): shipping packed copies needs the `stbi_load` paths of `world_textures.cpp` to take a `.vtex` - about 75 MB of a release and a shorter start.
- The sounds as a compressed format (72 MB -> about 10): the engine loops must stay seamless and are read at start; a decoder path and a load-time measurement first.
- Tracked files nothing reads (the owner's or their makers' to remove; all are left out of a release already): `assets/tex/Bricks067`, `Bricks076A`, `PaintedPlaster017` and `assets/terrain_pbr/PavingStones131` (51 MB, named only in comments), 152 `preview_*.png` model pictures (156 MB), `rocket.blend1` / `graves.blend1` (12 MB), `rocket.blend` (8 MB).
- `docs/video/trailer.mp4` is 87 MB (over the host's 50 MB advice; another session's file) and the pack still holds 89 MB of its earlier version. Only rewriting the history gives the pack's 738 MB of old versions back - every clone and every open session would have to start again from the new history.
- Not looked into: the loader's clips (`assets/loader/splash_clips.bin`, 77 MB), `soldier.qanim` (38 MB), the tree impostors' colour (108 MB of video memory), the DLL set (192 MB: which of the frame-generation DLLs a release needs).

## The trailer

(2026-12-25.) `docs/video/trailer_av1.mp4` and `trailer.mp4`, what `docs/video/index.html` plays (the second where the first cannot be), can be made again from the repository:

1. **The shots**: the opening and the club in `tools/video/shots.txt`, everything between them one take (4 below); all filmed by `tools/video/capture.sh` (hidden, through the run lock, a 60th of a second a frame,
   at the normal speed of things). `VIDEO_SIZE=640x360` for a quick look; a sheet of each take lands in `build/trshot/video/look`.
2. **The film camera** (`src/engine/film_cam.h`, `src/engine/vk_engine/film_view.cpp`): `VIBE_FILM_CAM` holds one or more shots, each a
   few keys - the eye, what it looks at, the lens - flown through as one smooth, eased move. Keys are places of the world (`w`), heights
   over the ground (`g`), or seats round the player (`p`: right, up, ahead of the way he goes; also when he steers a boat),
   or round a police car on a call (`c`, with `VIBE_TEST_SIREN=1`) or a running soldier (`r`, with `VIBE_TEST_SQUAD=1`: twelve in one column).
   While it films, the world loads as in a story scene: twice as far, and round the next shot before the cut to it
   (loading-and-streaming.md "Cinematic scenes"). `capture.sh` sets `VIBE_TEST_CINEMA=1`, so the shots by the car's and the aircraft's cameras do too.
   `VIBE_FILM_WALK` walks the player along a line of places, so that one walk is filmed by several cameras in one run.
3. **Moves worked out beforehand** (2026-12-28, the owner: "real master camera work, as in films"; `tools/video/moves.py`, the moves themselves in
   `tools/video/moves_cut.py`, `src/engine/film_path.h`, `FilmSys`): one take that flies down a river, over a hill, into a field of racing cars and stays
   locked behind one of them. Two runs of the same: the first with `VIBE_FILM_TRACK=<file>` writes down where the driven car (or the flown aircraft) goes,
   a line a frame, and the cars near it; `python tools/video/moves.py <move> <track> <out.path>` lays the camera's way along it, a row a frame; the second
   flies it with `VIBE_FILM_PATH=<out.path>`. A move is made of rigs that go over into each other: `River` (down a river's course), `Fly`, `World`, `Watch` (from the
   ground, turning after the car), `Car` and `Orbit` (with the car, round it). A row says how far the camera is held to the car: the few centimetres by which the
   second run differs are given back to it, so nothing trembles. Test cars go a fixed 60th of a second a frame, so both runs are the same drive.
   Keep the camera clear of the ground: the second run's track file says at every frame (`e`) how high the ground under it lies.
   A path is written in home's coordinates wherever it goes (`film_view.cpp` carries it into the chart the camera is in), and the place it
   reaches 1500 rows further on is loaded ahead (the second eye).
   A crash is staged with two more (`vehicles/film_stunts.cpp`): `VIBE_FILM_CARS` puts players' cars where the scene wants them, `VIBE_FILM_THROW` sets the
   driven car down at a frame, as new, and sends it off at a speed, sideways or tipped over if asked. What happens then is the game's own crash.
   Its sound is made from the same two files: `python tools/video/drive_sound.py <take> <track> <path> <engine>` is what a microphone on the camera hears -
   every car's own engine at the revs its speed gives, near or far, left or right, falling in pitch as it goes by, echoing in a tunnel (`tunnel=<from>,<to>`), and
   the wind of the camera's flight. In `cut.py`: `'=<take> <dB>'`. `VIBE_TEST_CAR_PAINT=<car>:<r>,<g>,<b>` gives a car another colour for a take.
4. **One take** (2026-12-29, the owner: "the entire promo as one shot, with the camera quickly moving to new locations ... when the time of day needs to
   change we do that also sped up"; `tools/video/one_take.py`): everything between the opening and the name. `one_take_cut.py` lists the scenes - each a run of the
   game with something going on and a camera of its own - and the flights from one to the next: out, up, over the land and down (van Wijk and Nuij's way of
   zooming and panning, as fast as the eye can follow all the way), the sun running ahead meanwhile, landing on a beat of the score. The first and the last half
   second of a flight are filmed in the scenes' own runs, so a car drives on while the camera leaves it; between them it is a run of its own whose pictures are made of
   eight parts each (`# parts 8` in its path; the world's clock slowed as much), added up as light, which gives the blur of a shutter. A row of a path may say the
   hour and the world's clock: all the runs share one clock, so the clouds and the waves are the same where two of them are laid over each other. To make it:
   - `one_take.py scout` + `SHOTS=build/trshot/video/take/scout.shots capture.sh` (small): where the cars go (`VIBE_FILM_TRACK`) and what the game's own cameras
     do (`VIBE_FILM_EYE=<file>`: the eye of any run, a line a frame). Again only for a scene whose run is changed.
   - `one_take.py plan` (says of every flight how fast, how high and how close to the land, and which scene's camera is under it: a lower camera soon goes through a hill), `SHOTS=.../take.shots capture.sh $(one_take.py runs)`, `one_take.py film
     build/trshot/video/clips/take.mp4`, `one_take_sound.py` (the cars, and the air of the flights). `one_take.py plan a,b,c` for a few scenes; `TAKE=<folder>` puts it elsewhere.
   - **No picture goes dark in passing** (the owner: "in a few shots it got dark for a second and normal again"): a flight from the afternoon to the next morning
     ran a whole night in half a second, black in the middle. The sun goes back instead (`hours` below 0), or the night goes over where nobody sees it (the bowling
     alley has no windows: in at dusk, out in the morning); a roof is gone through between two pictures (`skip`), what hangs before the lens is passed (`nudge`), and
     the eye gets used to the tunnel sooner (`cfg:exposure_speed_up`). `python tools/video/film.py dips` lists every such moment that is left: look at each.
     The plan knows the land, the water and the roads, not the trees and the lamp posts: a dip or a jump in the middle of a scene is mostly one of those before the lens.
   - **A flight goes one way** (2026-12-31, the owner: "in a lot of cases the camera shortly moves backwards and then suddenly fast forwards to the new location ... move in one direction"): it leaves its
     scene the way the scene's camera is going, comes in the way the next one begins, and between the two is one smooth line (`flight()`), as fast as the eye can follow. What a flight may say: `s` (seconds), `high`
     (m), `via` (a place it goes over), `ka`, `kb` (how long it keeps the way it left and came in), `leave`, `come` (that way itself, "heading, pitch"), `look` (what it sees on its way, degrees above the
     horizon), `clear` (m over the land), `rim`, `hours`, `skip` (pictures left out: through a roof), `more`. So a scene's own camera must END on its way to the next place and BEGIN as it comes from the last: that is
     where a step back comes from, not from the flight. `fall=1` is the old way, out and up and down again (only down from space).
   - **Where it looks is one curve** (`steer()`; 2026-12-31, the owner: "the fast camera movements between locations are not super fluent. Contains too many weird corrections"). Turning out of the one
     scene, looking along the way, turning into the next, the lean and the look down were rules of their own, one on top of the other: in 26 flights they went back on themselves 45 times in yaw, 40 in pitch,
     54 in roll, and turned as abruptly as 800 degrees/s2 (95 %, on average). Now yaw, pitch, roll and lens are each the curve that turns least abruptly of all (`calm()`: the least sum of squared third
     differences), and it begins and ends INSIDE the scenes, for a scene that swings away on its last pictures spoils a flight before it starts. Where the camera is goes over from the one into the other the
     same way, .3 s either side. Of all the ways round, and all the strengths with which it minds its way, the one is taken that turns back least; looking backwards while it dashes on costs most.
     A flight may say `give`, `take` (how many of the pictures of the scene before and after it may have: more after a car that passes the lens), `aside` (how many degrees off its way it may look), `lean`,
     `fov`; a scene `stiff=1` (none of its pictures) and `trim` (so many pictures off its end). A hill in the way: the arc is thrown higher, not lifted over the hill. `plan` prints what each flight does
     (degrees round, degrees a second, times back). After it: 54 degrees/s2. What steering cannot mend is a scene that ends facing away from the next place: end it sooner (`trim`), let it turn, or give the flight time.
   - **Crashes, one after the other** (2026-12-29, the owner: "add more crash scenes ... at least 5, quick action shots"; 2026-12-31: "fly towards the crash scenes also between, create newer better ones"):
     `crash_cut.py` is a list of them, staged by the two hooks above, the crash itself the game's own. The camera never stops: it comes on behind the car, is there when it happens and goes on to the next, so they lie
     one after the other in one direction (the dirt track's south bend, its last bend, the alley between the gardens, the street, over the edge to the beach). `fine=2`: such a run has 120 pictures a second,
     and where it happens each is one of the film's: half as fast without a jerk. A car over an edge flies as the last bump under a wheel says, another way every run: `steady=<s>` keeps it level, and upright for a moment once it is down.
     Their sounds are named by the run's own time (`@t<60ths>` in `cut.py`), whatever the slow motion makes of it.
   - **Time that runs faster** for a while: a scene's `ramp` says how many of its run's pictures go into one of the film's, picture by picture (the kilometre and a half of
     tunnel in three seconds, its lamps streaks); its engine is heard as fast without a higher pitch. A drive's own speeds: a route file's fourth number (places.md).
     `VIBE_FILM_FLAMES="<frame>,<size>;..."` lets the race car's exhausts flame when the film needs it (in the game it is chance), and `bang=` gives each its crack.
     **The long road was made anew?** Then the film's drives lie beside it: `python tools/video/routes.py` lays them on it as it is now (`tunnel.route`: what the race car
     drives; `tunnel.road`: the camera's own way beyond the tunnel) and says where the tunnel's mouths are (`MOUTHS` in `moves_cut.py`); then the test drive.
   - **Neo City's part** (2026-12-30, the owner: "update promo video with new city"): out of the tunnel, along the road and over the crest before the city, round all of the city and
     through it (`neo_city`: every key of it was laid beside the boxes of all the buildings). Its trains go by the film's clock like everything else; `PHASE` in `tools/planet/neo_line.py` is the offset
     of their timetable that brings one under the camera at the lakes. As long as the pictures from `tunThrough` to `neoAir` stay as many, none of the other scenes has to be filmed again.
   - **The film of 2026-12-31** (the owner: "start from space, then a shot near a satellite, then our room, the football, low over the car park, the coast to the speedboat at speed, round the power
     station, the walker by the volcano, zoom out, the tunnel, Neo City, its airport, then at once the crashes, a few quick fly-overs"): the moves `space` (9000 km to the satellite of `tools/planet/satellite.py`,
     64 km up; class `Round`: once round a thing that hangs still), `car_park`, `boat` and `hike` (each all one way, never back and forth: from the walker it rises straight up and goes on over him), `power_round`, `neo_air`, `over_harbour` and the two after it.
     `neo_air` follows an aircraft of the charter: `VIBE_FILM_JET=1` lets the track, and the camera, go by the one `VIBE_TEST_CHARTER` names instead of by the player.
     A walker's or an aircraft's track has its place, but the walker's heading is worked out from where he goes (`hike`). `Orbit(level=<s>)` takes a boat's heaving out of the camera.
   - **Eight things better** (2026-12-31, evening, the owner's list). *The jet* turned like a car: `VIBE_TEST_PILOT_PATH=<m/s>,<rad/s>;...` now flies it as an aircraft flies (`src/engine/flown_path.h`: it rolls into 70 degrees
     of bank in about two seconds, turns by that bank, rolls out in time for the next leg, pulls up into a climb), and the camera (`jet_lake`, class `Chase`) goes the same way a little later, so it leans and swings wide
     behind it. *The boat* is the last scene: class `Sink` lets go of it, the way it has on runs out and it goes under; there comes the megalodon, 70 m off dead ahead of the *look* (`VIBE_TEST_MEGALODON`: it used to be placed by the
     player's heading, who sat with his back to it). *The road out of the tunnel* (class `Road`): a car's height over it at first, then 60 m up within seven seconds, the road rounded over 60 and then 220 m, so a bend that is
     seen is not flown; its speed is what it goes over the ground, not along the road. *Before the race* the river's gorge, 3.5 m over the water (`river_race`), and of the race only the seconds behind and beside the red car.
     Trees are not in the plan: one that hangs over the river is passed by a few metres to the side (a key's third number). The same goes for a scene that opens in a wood: when the woods
     were made taller (2026-12-31) the second and the third crash, the castle and the flight out of the bowling hall began inside a crown; their first keys, and the hall's `skip=`, now lie over the tops
     (`film.py flashes` on the laid film finds them: a picture or two of leaves). What a scene sets for its place, the flight into it must set too (`more=` in `FLIGHTS`): the beach bar stood empty and
     dark until eight pictures before its scene. `jump=(from, to, 0)` leaves pictures out without laying the two ends over each other.
   - **Eight more** (2026-12-31, late, the owner's list; film58). *The opening*: `space` begins 17 500 km off with the whole earth, goes round the satellite, and the flight after it falls nearly straight down
     (`FLIGHTS` options: `aside` where the bend lies, `pulls=(0,)` no pull of the look, `short=1` never the long way round); `apartment` stops 1200 m off the tower, so that it is seen from its foot to its mast, comes low
     toward it and goes up and in by the window in one long throw. *The mountain road* before the tunnel (class `Along`): a kilometre and a half of it behind the car, nearer and nearer. *The tunnel*: the car goes on as it does and the
     camera pulls out, passes it and is faster every moment (class `Road`; it starts with the car's own speed: with less, the car seemed to jump away). *The dive* (class `Sink`): one movement, never faster again and
     never still. *The megalodon* comes at 100 pictures after the camera lets go, so the eye is not alone in empty water for long; it bites with its mouth, not its nose (`npc/shark.h` `mouth`), and
     `VIBE_TEST_SHARK_EATS=2,0.3,0` lets the camera look on down its throat. The scene ends on the first black picture (`TRIM_END`). *The bus on the coast road* (`intro.seq`, shot 6): low behind it with the rock close on
     the right, into the sunrise.
   - **Every movement fluent** (2027-01-01, the owner: "really make sure all camera movements are fluent"). `tools/video/fluent.py` goes through the whole planned take, picture by picture, without filming, and lists with
     their time in the film: *jolts* (the head or the way changed all at once), turns that go *back* on themselves, and *stop and go*. Of film58's first plan it found 5 + 32 jolts and 61 corrections; now 0 + 12
     (most of them as hard as a flight grows anyway) and 1. What made the difference: `tools/video/even.py`, the last step of `one_take.py plan` (`EVEN=0`: without), draws the film's whole camera once more as the
     curve that changes least abruptly and stays within a hand's breadth of the plan (`tight`, `open` of a scene: how far it may leave it; where things are near, hardly); a flight takes longer by itself where its speed
     would grow more than e^3.4-fold a second (`long_enough`: out of the bar it was 500-fold), and finds out itself how long to hold on to the way it leaves and comes in (`flight`, `ka`, `kb`: where a
     scene begins the other way round it used to go a kilometre past it and back). `fluent.py eye <file>` does the same for the game's own camera (the story, the club).
     What numbers do not show, pictures do: out of the tunnel the camera cut the bends through the crowns beside the road (now it stays over the road until it is higher than the trees), it came to the beach bar
     past a black hillside (now from the sea, the bar's lamps in view), and at the story's cut to the coast road the bus was gone for one picture (its rails ended before the cut) and the rocks faded in (`rock_formations_gpu.cpp`: at once after a cut).
   - **One clock for a picture** (2026-12-31, the owner: "person is falling and legs are twisting"): what goes by the world's time (a bowler, the crane, the lava, wind and water) was read at the *end* of a
     picture, when the film's clock had already run on by what that picture took to draw; a slow one put everybody 0.2 s ahead and the next one back. `FilmSys::hold` holds the clock for the whole
     picture. And `character_animator.cpp` no longer takes one such hop for speed when it blends out of it (test `[bowler][hop]`: no foot off the ground by it).
   - **Behind the car, past it and out** (the owner: "when behind the car the camera should go faster, then the car go out of the tunnel, continue following the road quickly, then fly to the new city"): he goes
     down through the gears and is off, the camera pulls out, goes by him on the other lane and runs out into the light and along the road by itself (`Road`: as fast as the bends let it, higher and higher, till it
     flies). Everything at the speed it happens: a kilometre and a half of tunnel is too long for that, so `jump=(from, to)` leaves out the middle, where every ring looks like the last, the one laid over the other.
     The kick-down is heard: `drive_sound.py`'s `gear=<from>,<to>,<which>:..` says which gear it is in at which picture, `whine=` how loud its straight-cut gears sing, `pitch=` how high it is tuned. `near=`: how far off it is still half as loud.
     **The first runs too at the film's own size** (`VIDEO_SIZE=1920x1080` for `scout.shots`): a car drives a hair slower in a large picture than in a small one, 16 m after 40 s;
     two runs of one size are the same to the millimetre. A `waves` scene that was planned before is scouted along its planned path: the wind goes by the hour, and the waves by the wind.
   - `capture.sh` begins no run while less than 6 GB of memory is free (`VIDEO_FREE=<GB>`): other work on the machine goes first.
- **`one_take.py check`** after the filming: every driven scene writes down where its car really went (`<name>.got`) and is laid beside the plan; one that was more than 6 m off, or not filmed since it was planned, is named. The camera goes by pictures: a car that set off late is simply not in them. (It happened: put down on a mountain road before that had come in, the car hung wedged and left five seconds late. A `VIBE_TEST_DRIVE_GO` car is now put down again in the last 480 frames until it stands on its four wheels.) `VIBE_LOG_DRIVE_ROAD=1` also names what the driven car's body met from the side, frame by frame.
   - **What a scene needs to happen on time**: `VIBE_FILM_BALL=1` lets the camera follow the football of the match; `VIBE_TEST_PARTY_ROLL=<lane>,<clock>` begins a
     guest's throw at a second of the film's clock (`{clock:<picture>}` in a scene's `more` is worked out by the plan) and it is a strike; `VIBE_TEST_PARTY_HOUR=<h>`
     keeps the party centre open while the sky's clock runs a night; `VIBE_TEST_PILOT_PATH` takes a turn rate and a height a waypoint, for a jet that banks.
5. **The cut and the sound**: `tools/video/cut.py` (what is heard at each place, chapters), `python tools/video/film.py sheet | sound | film | times | dips | flashes` (`flashes`: what is before the lens for a picture or two, a tree flown through).
   The score is arranged to the scenes (`cut.py SCORE`: its parts by their bars; a part goes on where its chords allow it); Neo City's night has a piece of its own, made by
   `tools/video/neo_music.py` (dark synthesizers, the same 120 a minute, D minor to the score's D major). When the scenes' times change, look at both.
   The film ends to the club's own music, not the score: `CLUB` and `BAR` in `cut.py` (its break of eight bars under the name and the way down the stair, `clubWay`; its drop on the first
   picture of the dance floor, the cuts on its bars, the end on a beat with an echo). A file in the repository's host stays under 100 MiB, so the bitrate follows from the length: 2.3 Mbit/s for 5:34. At that rate 1080p in H.264 fell to blocks in the forests (VMAF 48 on eight pieces of the take); AV1 keeps it (71 and up), and the H.264 one is 720p (59).
6. **The closing card and the cover**: `python tools/video/cards.py title`, `python tools/video/cards.py poster <frame.png> <m:ss>`.

Then: a new `?v=` tag, the length and the chapters' seconds in `README.md` and `docs/video/index.html`.
