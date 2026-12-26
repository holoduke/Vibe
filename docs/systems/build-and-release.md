# Build and release

[Architecture overview](../ARCHITECTURE.md)

## Shared checkout workflow

- Use `bash tools/dev/bld.sh hotel --game-only` for a named game build while someone else edits tests. Choose a separate folder name per active build. Concurrent builders share available processors unless you set `VIBE_BUILD_JOBS` or `CMAKE_BUILD_PARALLEL_LEVEL`.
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

## Build setup: a daily build and a ship build; Vulkan 1.4 (2026-12-03)

The owner: "optimize compiling of our game. make sure we have best setup also used in large games ... are also using best GPU instructions" and "upgrade vulkan to latest version".

**What it was.** One configuration: Ninja + MSVC 14.44 (VS 2022 Build Tools), `Release` with `/O2 /Ob3 /Oi /Ot /GL /Gy /Gw /arch:AVX2 /Qpar /Zi`, link `/LTCG /DEBUG /OPT:REF,ICF`; `/MD`, exceptions and RTTI on, no precompiled header, no unity batches; every shader depended on every `.glsl`. The whole-program pass (`/GL` + `/LTCG`) meant that ANY change re-optimised the whole game at link time.

**What it is** (`CMakeLists.txt` top, `CMakePresets.json`, `build.ps1`):
- **dev** - `build/`, the default, what `build.ps1` and `build/trshot/bld.sh` make. `/O2 /Ob3 /Gy /Gw /arch:AVX2 /Zc:inline /Z7`, link `/DEBUG /OPT:REF /OPT:ICF /INCREMENTAL:NO`. No whole-program pass.
- **ship** - `build_ship/`, `./build.ps1 -Ship` (`-DVIBE_SHIP=ON`): dev + `/GL` + `/LTCG`. `tools/release/stage.sh` takes the exe and shaders from `build_ship/` when it exists (`VIBE_BUILD_DIR=<folder>` picks one).
- **ship + PGO** - `tools/perf/pgo.sh` (`-DVIBE_PGO=instrument`, three scripted scenes, `-DVIBE_PGO=use`); the profile switches are on the game's exe alone.
- **debug** - `build_debug/`. Each kind has its own folder: `build.ps1` no longer deletes `build/` when the kind changes (it did, and its default was Debug).
- `build.ps1` of the shared `build/` takes the build lock (`build/trshot/.buildlock`, the one `bld.sh` holds; `VIBE_BUILD_LOCK_HELD` or a `bld.sh` among its parents means "my caller has it"). Never run ninja in `build/` outside it. One test copy of the game on the machine: `build/trshot/run.sh` queues on `build/trshot/.runlock`; a script of your own that starts the exe (`tools/perf/pgo.sh` does) takes the same lock.

**Measured** (the tree at fe1112f in a copy, Ninja on 16 threads, 3-5 test copies of the game and other sessions' builds running on the machine the whole time - so read them as "about"):

| | before | dev | ship |
|---|---|---|---|
| build from nothing (955 steps, tests and tools included) | 430 - 450 s | 287 s | 838 s (the busiest moment) |
| one common `.cpp` touched (`world_render.cpp`) | 198 - 324 s (the link: 193 - 313 s) | 24 s (the link: 5 s) | as before |
| `vk_engine.h` touched (124 objects) | 236 - 361 s | 178 s | as before |
| `vibe.exe` / `vibe.pdb` | 15.1 MB / 85 MB | 14.6 MB / 84 MB | 15.1 MB |

**Not measured, postponed by the owner (2026-12-03):** the run-time comparison (CPU frame time of the build before / dev / ship) and the gain of a profile-guided build. Every attempt was cut short by other sessions' builds, and the owner then ruled one game copy on the machine and no timing runs for now. So what the whole-program pass is worth at run time is NOT known yet, and `tools/perf/pgo.sh` has never run to its end. To do it on a quiet machine: `./build.ps1 -Ship`, then the same view from both builds with `VIBE_PROF_ALWAYS=1` and compare the `[cpu] avg frame` and `[cpuprof]` lines of the two logs (`build/trshot/run.sh` takes `build/vibe.exe`; for the ship exe hold `build/trshot/.runlock` and start `build_ship/vibe.exe` with the same switches); then `bash tools/perf/pgo.sh` and the same comparison once more. Keep the profile recipe if it gives more than 3 - 5 % of the CPU frame.

**Why each thing** (and what was left out, with the reason):
- *No whole-program pass in the daily build.* It was 3 - 5 minutes of every build, including the test binaries (`vibe_anim_tests` 124 - 186 s, `vibe_animbench` 114 s). What it buys at run time is not measured yet (above); a release takes the ship build, so nothing shipped loses it.
- *Precompiled headers* (`src/engine/pch.h`, option `VIBE_PCH`; the tests have their own list): the standard library and glm. The front end of a typical engine file went from 1.1 - 2.6 s to 0.35 - 1.1 s. Rules, in the header: never one of the game's own headers; nothing that brings `<windows.h>` - the first version held `<vulkan/vulkan.h>` and broke a file another session had just written (`bool near`), so Windows' macros stay out of files that never asked for them; `NOMINMAX` is set because glm now comes BEFORE Windows in every file (until now glm's `_fixes.hpp` removed `min` / `max` again, by coming after it).
- */Z7 instead of /Zi*: debug information in the object file, not in one `.pdb` all compilers queue up for (and clash on, in a shared tree).
- */Zc:inline*: off by default on the command line; unreferenced inline functions leave nothing in the objects.
- */Qpar removed*: it hands loops to a hidden thread pool that competes with `jobs.h`.
- */fp:fast stays off*: it was bisected to a wrong per-frame uniform (a sky-coloured wash), and the server module must give the same numbers on every machine. The physics library compiles itself with it (its default; the game's own simulation in `vibe_core` / `src/server` does not).
- */GS stays on* (the game reads packets from the network; the cost is in the noise), */guard:cf stays off* (the default; 1 - 2 % in call-heavy code).
- */arch:AVX2* (AVX2 + FMA + BMI) stays the baseline: every CPU that sits next to a ray-tracing GPU has it. **`src/cpu_check.cpp`** (compiled for plain x64, first static initialiser of the exe) shows a message with the processor's name and what is missing instead of an illegal-instruction crash; `VIBE_TEST_CPU_CHECK=1` shows it on any machine (`VIBE_TEST_CPU_CHECK_QUIET=1`: on stderr only). Who uses the wide instructions: the physics library (`JPH_USE_AVX2`, `FMADD`, from `__AVX2__`), ozz (`OZZ_SIMD_AVX2`), the compiler's own vectoriser in the game's code. glm stays scalar: its SIMD paths only exist for its aligned types (16-byte `vec3`), which would change every packed struct shared with the GPU and the network, and `GLM_FORCE_INTRINSICS` breaks the `constexpr` vectors.
- *The physics library as a game ships it*: `DEBUG_RENDERER_IN_DEBUG_AND_RELEASE`, `PROFILER_IN_DEBUG_AND_RELEASE`, `FLOATING_POINT_EXCEPTIONS_ENABLED`, `ENABLE_OBJECT_STREAM` off (they were on: the library only drops them in its own "Distribution" configuration), and its warnings are no longer errors.
- *A dependency file per shader* (`glslc -MD -MF`, `DEPFILE`): editing one `.glsl` rebuilds the shaders that include it, not all 150. The terrain's nine builds are 40 - 100 s each (spirv-opt on 10 MB of SPIR-V), so this is the difference between seconds and minutes for any other shader's header.
- [Standalone shader builds and comparisons](../SHADERS.md) cover the game variants, Vulkan validation and size reporting.
- *Shader switches*: `--target-env=vulkan1.3 -O` (`VIBE_GLSLC_FLAGS`). `-O` is spirv-opt's performance preset and was on. `vulkan1.4` produces the same bytes (compose.frag compared), and the game still runs on 1.3 drivers, so 1.3 stays. The driver's compiled pipelines were already kept on disk (`vibe_pipeline.cache`, "First start: shaders compile while you play").
- *Unity batches*: a switch (`-DVIBE_UNITY=ON`), off. NOT tried: with several sessions adding files every hour, a batch that stops compiling because two files share a static name is everybody's broken build. For a build machine that only builds from nothing.
- *Not installed on this machine, so not measured*: clang-cl / lld-link, ccache / sccache, vcperf.
- */DEBUG:FASTLINK*: not used - the crash dumper reads the `.pdb` through DbgHelp, which needs a full one; the dev link is 5 s with the full one.
- *The slowest files* (`/d2cgsummary`; the optimiser, not the headers): `CharacterAnimator::arms` (`anim/character_animator.cpp`, 416 lines, 65 000 instructions after inlining) 60 - 90 s on its own; `VulkanEngine::render_fx` (`vk_engine/fx.cpp`, 1035 lines) 37 s; `npc_world.cpp` 36 - 56 s. They set the floor of every `vk_engine.h` rebuild (the 178 s above). Splitting those functions is the next step; nothing in the flags changes it (`/Ob1`, `/Ob2`: 60 - 73 s). `vk_engine.h` itself (3 900 lines, included by 124 files) was left alone: four sessions were editing it.

**Vulkan.** The SDK installed is 1.4.363.1, the latest LunarG release (checked 2026-12-03); vk-bootstrap 1.4.363 (it follows the headers) and VulkanMemoryAllocator 3.5.0 are the newest that go with it; glslc is shaderc 2026.4. `setup.cpp init_vulkan` now asks for **1.4 when the loader and the GPU's driver have it and 1.3 otherwise** (nothing of 1.4 is required: the second machine and older drivers run the same code), and the log says which: `[gpu] Vulkan 1.4 in use (GPU's driver offers 1.4.357, loader 1.4.357) - driver: NVIDIA 621.01`, then which 1.4 features the driver has. `VIBE_VK_13=1` asks for 1.3 on any machine. On the RTX 4080 (driver 621.01): 1.4, all listed features present. What 1.4 gave: no frame time - none of the extensions the game enables became core in 1.4 (acceleration structures, ray queries, shading rate, device fault, position fetch, memory budget stay extensions; `VK_KHR_dynamic_rendering`, `synchronization2` and `get_memory_requirements2` are still enabled by name because the FSR 3 library looks its functions up under the KHR names). Looked at and left:
  - *Host image copy for the texture streamer*: the upload is already off the frame - a job decodes into a staging buffer, the main thread records one copy that nobody waits for (`texture_stream_upload`). And this driver reports `identicalMemoryTypeRequirements = false`: an image that may be written from the CPU gets another kind of memory than a normal one.
  - *`VK_KHR_pipeline_binary`*: the driver says it does not prefer the application's cache over its own; the cold compile is the driver's compiler at work (1 - 2 minutes for the terrain), which a different container for the result does not shorten. The lite shader covers the wait.
  - *Push descriptors, maintenance5/6, local read, 8-bit indices*: nothing drawn today would use them.
  - Not done: `VmaAllocatorCreateInfo::vulkanApiVersion` is still unset (the allocator then never asks the driver whether an image wants its own block of memory). It changes where every image lives, so it wants its own measured round.

**Hooks**: `VIBE_VK_13`, `VIBE_TEST_CPU_CHECK`, `VIBE_TEST_CPU_CHECK_QUIET`, `VIBE_TEST_NO_CLOSE` (`window.cpp`: a close from outside is ignored - a measuring run that somebody's window-closing script must not end; `--frames` and the menu still end it).

## Build logs

`tools/dev/bld.sh` writes the full compiler output to `build/trshot/build.last-build.log`.
A named build uses its folder name, for example `build/trshot/build_pad.last-build.log`.
The build lock covers this file. Each new compile replaces the previous output for
that folder, including on a retry. The test reports stay in the build's `tests` folder.

## Build speed (2026-12-03, second round)

The owner: "think of something so our build time are much faster. maybe partial builds, caching. different build methods." Nine measures, all built and measured; what follows is what each is, what it measured, and whether it is on by default. It supersedes the lines "Unity batches: NOT tried" and "Not installed: clang-cl, sccache" of the section above.

**Measured** (this machine, Ninja on 16 threads, MSVC 14.44; "before" = the tree at 20febfc in a copy, "after" = the tree with everything below; other sessions were building on and off both times, so read them as "about"):

| | before | after, shared `build\` (precompiled headers) | after, a folder of one's own (`build_<name>\`, cache-first) |
|---|---|---|---|
| everything from nothing (game, tests, tools) | 165 - 200 s | 98 s (dependencies and shaders from the caches) | 16 s when nothing differs from what was compiled before; 62 s with one large file changed |
| nothing changed | 0.1 s | 0.1 s (`bld.sh`: 6 s, the compiler environment) | same |
| `main.cpp` touched (the link) | 4.6 s | 3.6 s | 3.5 s |
| `vk_engine/render/world_render.cpp` touched | 7.0 s | 5.2 s | 7.3 s |
| `vk_engine/fx.cpp` touched | about 45 s (the file alone: 39 - 51 s; not timed as a build) | 4.0 s | 5.5 s |
| `vk_engine/core/settings.cpp` touched | about 28 s (the file alone: 25 s; not timed as a build) | 2.7 s | 4.5 s |
| `npc/commute.cpp` touched | 6.4 s | 4.9 s | 5.2 s |
| `vk_engine.h` touched (129 objects) | 72 s | 56 s | 84 s for the first folder, seconds for the next ones |
| `log.h` touched (161 objects) | 69 s | 59 s | 85 s, same |
| `anim/types.h` touched | 90 s (154 objects) | 66 s (12 engine objects + the animation library) | 64 s |
| `npc/npc.h` touched | 81 s (`road_graph.h`; 145 objects) | 44 s (30 engine objects) | 50 s |
| the scene's uniform block, a field added | ~70 s (it was in `internal.h`: 121 objects) | 8 s (`scene_ubo.h`: 12 objects) | 11 s |
| `terrain_raymarch.frag` touched, text unchanged (9 builds) | 53 s | 0.3 s (the shader cache) | same |
| a shader edited, seen in the game | build + restart + the driver's compile | `VIBE_HOT=1`: 1 - 20 s without a restart (`compose.frag`, four builds: 8 s to compile, 11 s for the driver) | same |
| unit tests in every build | yes (111 CPU-seconds, two links) | only with `--tests`, or when a file under `tests/` changed | same |

The three header rows that stay long are ONE file each: every one of those rebuilds waits for `vk_engine/npc_world.cpp` (45 s, of which `npc_pose`, one function of 990 lines, is nearly all) or `anim/character_animator.cpp` (`CharacterAnimator::arms`, 60 - 109 s). Without those two files a `vk_engine.h` rebuild would be about 25 s (an estimate from the other files' times, not a measurement). See "Open".

**What is on by default**

1. **`vk_engine.h` is lighter, and the rule for keeping it so.** It no longer includes `anim/character_animator.h` (31 commits in two weeks) nor `npc/npc.h` (22): forward declarations, `anim::AnimationSet&` made in the constructor, `struct NpcDying` in `vk_engine/state/npc_dying.h`, `anim::SeatExtras` in `anim/seat_extras.h`, the agent limits in `npc/limits.h`. `struct SceneUBO` (357 lines, the reason `internal.h` changed 28 times) is `vk_engine/scene_ubo.h`, included by the 12 files that fill or read it. Objects that rebuild when the header changes: `character_animator.h` 140 -> 12 (+ the animation library's own), `anim/types.h` 154 -> 12, `npc.h` / `road_graph.h` / `crowd.h` 145 -> 30, the uniform block 121 -> 12. Unchanged, and why: `vk_engine.h` itself 129 (678 method declarations: every file of the class includes it), `physics_world.h` 131 and `net/net_state.h` 131 (their types are members by value and in signatures), `settings_types.h` 129, `log.h` 161.
   **THE RULE - where new things go:**
   - *New state of a subsystem*: a struct in a header of its own, `src/engine/vk_engine/state/<subsystem>.h`, held by `VulkanEngine` through a pointer or reference to a forward-declared type (`struct NpcDying;` + `std::vector<NpcDying>`, or the `fx_` / `compose_` / `taa_` pointers of `private_state.cpp`). A field added there rebuilds the subsystem's files, not 129.
   - *New functions of a subsystem*: file-`static` functions in its `.cpp`, or methods of its state struct declared as a nested type (`struct VulkanEngine::XState` has the class's access). A new `VulkanEngine::method` in `vk_engine.h` only when another file must call it.
   - *`vk_engine.h` includes no header that changes weekly.* A type used by pointer, reference, or as a parameter is forward-declared; small constants shared with it get a header of their own (`npc/limits.h`).
   - *A struct that many files fill by hand* (uniform blocks, packets) lives in its own header, included only where it is filled.
   - *A long function that is slow to compile* is cut with `vibe::fn_part` (`engine/fn_part.h`): `fn_part([&] { ... });` makes a stretch of it a function of its own. `render_fx` (1040 lines) in five parts: `fx.cpp` 39 s -> 3.7 s, the frame's `render-fx` scope 0.27 ms as before. No `return` / `break` / `continue` out of a part.
2. **Set-up files without the optimiser in the dev build** (`VIBE_ENGINE_COLD` in `CMakeLists.txt`, 17 files: settings, pipelines, set-up, menus, the loader's screen, logs; `/Od /Ob1`, an object library of its own because a precompiled header only serves files with ITS optimisation switches - warning C4653). `settings.cpp` 25 s -> 1.3 s. The frame's CPU scopes at the station are the same with it (`[cpuprof]`: poses 1.01 / 1.12, tlas 0.45 / 0.48, rec-world 1.33 / 1.32, render-fx 0.28 / 0.28 ms after / before). **Tried and dropped: the whole engine cold** - the build is 2.5 times cheaper (483 against 1186 CPU-seconds) and the game ten times slower (50 ms a frame against 5.3 at the station, start-up 62 s). `/O1` is no cheaper than `/O2` (`fx.cpp` 32.8 s against 31.5), `/O2 /Ob1` is dearer (57.5 s). So the list is short and a file goes on it only when it holds nothing that runs per vertex, instance, agent or texel. The ship build optimises every file.
3. **Hot reload.** `VIBE_HOT=1` (`engine/shader_hot.h`): a thread looks at the sources and include files of every shader twice a second (the list and each shader's own glslc command come from the build: `<build>/shaders/hot_manifest.txt`), compiles what changed, builds the pipelines again and swaps them between frames; the old pipeline is used until the new one is ready. A shader that does not compile keeps the old one; the compiler's message is in the log (`[hot] ... does not compile - the old shader stays in use:`) and stays on screen until the next good save. It works through three macros in `internal.h` (`vkCmdBindPipeline`, `vkDestroyPipeline`, `vkCreateComputePipelines`) and `vkpipe::build_graphics_pipeline`: no draw code knows of it, and with the switch off a bind costs one load of a flag. *The settings file* is read again when it is saved from outside the game (looked at twice a second; the game's own saves are told apart; the player's place is kept; `VIBE_NO_SETTINGS_RELOAD=1` turns it off). *Game code in a DLL: assessed, not built* - the engine reads the people's and cars' structs directly (110 uses of `npc_->`), the interface is C++ classes with standard containers and `std::function`, and the module's file-static state (the globe, the highway, the roads) would exist twice. It needs a C interface and a way to carry state over a reload: weeks, and neither small nor safe.
4. **Compiler cache** (sccache; `VIBE_CCACHE=off` turns it off; found on PATH, store in `%LOCALAPPDATA%\Mozilla\sccache`, 10 GB at most). MSVC compiles that use a precompiled header cannot be cached, which decides how it is used: the physics library is built without ITS precompiled header and with `/Z7` (its ~300 files never change: always hits), and a folder of one's own is built without precompiled headers at all (`build.ps1 -Name` passes `-DVIBE_PCH=OFF` when the cache is installed). Measured: a build from nothing with precompiled headers and a warm cache 129 s (286 hits of 288 cacheable compiles, 526 not cacheable); without precompiled headers 16.4 s (676 hits of 677). The price: the front end of every compile that misses - `vk_engine.h` changed is 84 s against 56 s for the folder that compiles it first. So the shared `build\` keeps its precompiled headers (alone it is the faster of the two) and the folders of one's own are cache-first: with two or more of them every change after the first folder's compile is a file copy for the others.
5. **Shader cache** (`tools/cmake/shader_cache.cmake`, `VIBE_SHADER_CACHE`; store `%LOCALAPPDATA%\vibe_build_cache\shaders`, 77 MB): a shader is preprocessed first (`glslc -E`, under a second); the text, the switches and the compiler's version are the key of the finished `.spv`. Every build folder shares it - the terrain's nine builds (30 - 60 s each) are made once. All shader builds go through one CMake function, `vibe_shader(<out> <src> [STAGE] [DEFS] [NOTE])`.
6. **A build folder for each agent** (`bash build/trshot/bld.sh <name>` -> `build_<name>\`, `run.sh ... BUILD=<name>`; `./build.ps1 -Name <name>`). Its own lock (`.buildlock_<name>`), so no queue and nobody's build closes another's test run; the dependencies' sources are read from `build/_deps` (not fetched again); compiles and shaders come from the two caches. An exe reads the shaders next to itself (`vkpipe::shader_dir()`), so every folder runs its own. One game copy at a time stays the rule (`run.sh`'s lock). Disk: 1.7 GB a folder (the shared `build\` is 23 GB, of which most is ~35 old renamed exes and their debug files); `bld.sh --list` shows them, `bld.sh --clean <name>` deletes one. Ninja is given `-l <threads>`: a second build started beside a running one does not start new compiles while the machine is full.
7. **The test cycle.** `bld.sh` builds the game alone; `--tests` builds and runs both test programs; the tests are built anyway when a file under `tests/` is newer than the test exe; `--all` is everything. *The pipeline cache* (350 MB) was written only at a clean exit - a run that was closed or killed threw its minutes of driver compiles away, and the next run paid again: it is now written as soon as the background builds are done (`pipeline_cache_checkpoint`). Its stamp was the shaders' write TIMES - any rebuild of unchanged shaders, or a second build folder, threw the whole cache away: it is now their content. What stays: the first run after a real terrain shader edit is the driver compiling it (about 90 s); with `VIBE_HOT=1` that happens in the running game instead.

**Opt-in, and why not the default**

8. **clang-cl + lld-link** (`./build.ps1 -Clang` -> `build_clang\`, preset `dev-clang`; LLVM 23.1 looked for on PATH, in `VIBE_LLVM`, in `dev\tools\llvm`). It builds, links and runs; the engine's compile is 339 CPU-seconds against 533, its slowest file 12.5 s against 45 s, the link 1.6 s. In the game its CPU scopes were lower than MSVC's in the one comparison made (rec-world 0.85 against 1.45 ms, poses 0.88 against 1.20; the owner's game was running beside both, so "at least as fast"). **Not the default: 3 of 474 unit tests fail in it** (`test_npc.cpp:1342` people flee the wrong way, `test_safe_call.cpp:31` `memory_to_spare` answers yes to 2^62 bytes, `test_mesh_lod.cpp:116` a prepared level differs) - behaviour that is not the same. The engine-sound simulator's headers do not compile with it (recorded loops in that build). For it, 18 conditions of the form `if (static T x = ...)` were written the standard way (`if (static T x = ...; x)`): keep to that.
9. **Unity batches** (`./build.ps1 -Unity` -> `build_unity\`, preset `dev-unity`; the engine and the animation library, batches of 8). It links, the tests pass, the game runs. The engine's compile: 297 CPU-seconds against 533. 41 of 172 files clash inside a batch (the same static name in two files, a macro left defined) and are listed in `tools/cmake/unity_alone.txt`; `tools/cmake/unity_fix.sh` builds, reads the errors and adds to the list until it links. A file changed in the working tree (`git status`) is compiled on its own. **Not the default**: a changed file that is not yet in `git status` at configure time rebuilds its whole batch (15 - 40 s against 5), and every new clash is a broken build until the script is run. For a machine that only builds from nothing.
10. **Distributed compile: prepared, NOT proven.** The second machine (192.168.2.74) did not answer on the evening of the work (ping: host unreachable; `tasklist /S`: the RPC server is unavailable), so nothing was compiled on it. What is known: CMake's FASTBuild generator configures and builds this tree on one machine (`cmake -G FASTBuild`, FBuild 1.19: the game in 157 s, the same as Ninja), so the route is: `FBuildWorker.exe -mode=idle` on the second machine (it works only while that machine is idle - a running game keeps it out), a shared brokerage folder, `FBuild -dist`. With the compiler cache giving 16 s builds, a second machine would help only the first compile of a changed common header (56 - 84 s).

**Checked how**: both unit-test programs after every step (474 + 105 cases; the unity build too); pictures at the launch site and the station against the build before - the difference is the run-to-run difference (station 0.6 / 255 mean between two runs of the same code; 2.4 against the picture of the tree before, where other cars happen to be parked); the hot reload in one run of the game: a tint written into `compose.frag` is in the picture 20 s later, a syntax error keeps the tinted picture and logs the compiler's message, the line put back gives the first picture again, and two values edited in the settings file change the last picture (`build/trshot/fast_hot_b*.png`).

**What another machine needs**: nothing new to build as before. For the cache: `winget install Mozilla.sccache`. For `-Clang`: an LLVM for Windows on PATH (or its `bin` folder in `VIBE_LLVM`).

**Open**
- `vk_engine/npc_world.cpp` `npc_pose` (one loop body of 700 lines; 45 s) and `anim/character_animator.cpp` `CharacterAnimator::arms` (60 - 109 s) are on the path of every common header's rebuild. Cut into parts (`fn_part`, or real functions) they would take a `vk_engine.h` rebuild from 56 s to about 25 s (estimated). Not done here: both files were being worked on by other sessions.
- `physics_world.h`, `net/net_state.h`, `settings_types.h` still reach ~130 objects each through `vk_engine.h`.
- The distributed compile, when the second machine is on.
- The shared `build\` folder: ~20 GB of old renamed exes and debug files to delete.

## Build speed, third round: where the time goes, measured (2026-12-13)

The owner: "make sure that for specific building of the game maybe we don't recompile the entire game again and again. can we optimize our build system. integrate what AAA games also integrate." Measured first, in a git worktree with a build folder of its own (`build_buildsys\`, cache-first, no precompiled headers), MSVC 14.44, Ninja; the machine was shared the whole day (other agents' builds, test copies of the game: load 30 - 100 %), so every time is "about" and the pairs before / after were not taken under the same load.

**What cost the time**

1. **Two functions.** `CharacterAnimator::arms` (`anim/character_animator.cpp`, 1000 lines): 784 of the file's 787 s. `VulkanEngine::npc_pose` (`vk_engine/npc_world.cpp`, 1740 lines): ~250 of 255 s. They had grown since round two (60 - 109 s and 45 s then): the optimiser's time is far from linear in a function's length. Not inlining: `/Ob1` 766 s, `/Ob2` 801 s; without the optimiser the file is 10 s. `npc_world.cpp` includes nearly every state header, so ANY of them changed was a 4 - 5 minute build (`state/environment.h`, 37 objects: 222 s, of which 211 waiting for that one file).
2. **A git worktree shared nothing.** The fetched dependencies were looked for in `<tree>/build/_deps` only: every worktree cloned all 17 (and `mb_ggml` / `motionbricks_cpp` were missing from the list, so every FOLDER cloned those). The shader cache's key held the tree's full path (`#line 1 "C:/.../shaders/x.glsl"` in the preprocessed text): every worktree compiled all 150 shaders again - the terrain's builds are 30 - 190 s each, ~550 CPU-seconds - and kept its own copies: the cache was 24 GB / 40 000 files and nothing ever left it. The compiler cache goes by full paths too (below). A new worktree's first build of game + tests: **1873 s** (31 minutes; three worktrees were compiling the same `character_animator.cpp` side by side at the time).
3. **The scripts round a small build.** Nothing to do: Ninja 0.1 s, `bld.sh` 6 s - `vcvars64.bat` (2 - 3 s, every time) and three PowerShell starts to ask whether a game copy runs from the folder.
4. **`vk_engine.h` reaches half the game.** 165 of the game's 343 objects include it, and through it 40 other headers (`net/net_state.h`, `physics_world.h`, `settings_types.h`, `scatter.h`, `airfield.h`, `car_kinds.h` ...) reach the same 165. It changed 131 times in the last 14 days; `net_state.h` 38, `settings_types.h` 29, `physics_world.h` 20. Each is one rebuild of the engine in every build folder (139 s now, 427 s before, on the loaded machine).
5. **NOT the cost**: parsing headers (front end of a typical engine file 1.8 s of 7 - 9: vulkan + windows 0.36, glm 0.36, the standard library ~1.0 - `<chrono>` 0.30, `<future>` 0.25, `<functional>` 0.14; the game's own headers together ~0.3), the link (1.6 s alone on warm files, the 749 MB `vibe_engine.lib` before it 1.1 s; under load 3 - 9 s for both), the dependency scan (no stamp or generated headers; a no-op is one glob check).

**What changed**

- **`VIBE_HUGE_FN_FILES`** (`CMakeLists.txt`; option `VIBE_DEV_HUGE_FN`, dev build + MSVC only): the two files above get `/d2ReducedOptimizeHugeFunctions` - the compiler's own switch for this: a function of more than 20 000 instructions gets the cheaper optimiser passes, the rest of the file is compiled as before. 787 -> 48 s and 255 -> 42 s (it works with the shared build's precompiled header: 55 s, no warning). Run time: `vibe_animbench` (64 characters, full level, best of three alternating runs) 12.44 -> 12.97 ms, +4 %; `npc_pose` has no bench and was not measured in the game. The ship build optimises both fully. The list is a stop-gap: both functions still take 40 s, and stay the floor of every wide rebuild until they are cut into real functions (or `vibe::fn_part` pieces) by whoever works in them - not done here: both files were being edited by other sessions (`npc_world.cpp` 24 commits in 3 days).
- **`vibe_dep(...)`** instead of `FetchContent_Declare(...)`: a build folder reads a dependency's sources from the pool - this tree's `build/_deps`, or, in a git worktree, the MAIN tree's (found through `git rev-parse --git-common-dir`) - when the pool's copy is at the tag / commit the tree declares; else it fetches its own. Looked at again at every configure. No list of names to keep up. With the paths the same everywhere, the compiler cache serves the dependencies' ~600 files to every worktree. `-DVIBE_OWN_DEPS=ON` fetches always.
- **The shader cache's key has no path in it** (`tools/cmake/shader_cache.cmake`: the source folder is taken out of the preprocessed text before it is hashed). Checked: the terrain's ground build asked for from a copy of `shaders/` in another folder is a hit in 0.17 s, the same bytes. **And it is cleaned**: at a configure, at most once a day, compiled shaders unused for `VIBE_SHADER_CACHE_DAYS` (4) days are deleted (17 761 of 40 687 on the first run).
- **`build.ps1` keeps what `vcvars64.bat` set** in `%LOCALAPPDATA%\vibe_build_cache\vcvars64_<key>.txt` (the key: the installed compiler and SDK versions, the PATH it starts from); `-FreshEnv` runs the batch file again. **`bld.sh`** asks `tasklist` first (0.1 s) and starts PowerShell only when some `vibe.exe` runs. A build with nothing to do: 6 s -> 2 s.
- **`perl tools/dev/build_times.pl [<build folder>] [<n>]`**: where the last build's time went, per library, and its slowest steps (from `.ninja_log`). How the two functions were found; run it when a build feels slow.

**Measured** (own folder; "before" = the tree at 06a9f199; every compile really made, `SCCACHE_RECACHE=1`; wall time):

| | before | after |
|---|---|---|
| a new worktree: game + tests from nothing | 1873 s | 476 s with EVERYTHING compiled (dependencies and all shaders too); the next worktree gets those two from the caches |
| nothing changed (Ninja / `bld.sh`) | 0.1 s / 6 s | 0.1 s / 2 - 3.6 s |
| `main.cpp` (the link) | 5.5 s | 5.9 s |
| engine: `render/world_render.cpp` | 16.2 s | 12.1 s |
| engine, cold: `core/settings.cpp` | 12.4 s | 5.9 s |
| npc: `npc/commute.cpp` (+ tests: 10.7 s) | 11.7 s | 9.7 s (+ tests: 9.7 s) |
| anim: `anim/life_layers.cpp` | 11.5 s | 3.3 s |
| game: `game/player.cpp` | 3.0 s | 3.6 s |
| one test file (`test_npc.cpp`) | 8.2 s | 7.6 s |
| `anim/character_animator.cpp` | 787 s | 48 s |
| `state/environment.h` (37 objects) | 222 s | 80 s |
| `npc/npc.h` (62 objects) | 300 s | 94 s |
| `vk_engine.h` (169 objects) | 427 s | 139 s |
| a shader touched, text unchanged | 0.3 s | 0.3 s |
| the link alone / the engine's library | 1.6 s / 1.1 s | unchanged |
| the unit tests alone (218 steps, 8 threads) | - | 149 s |
| the ship build of the game from nothing (`build_ship`, whole-program pass; its flags are untouched) | not measured | 1220 s |

The rows of one small `.cpp` did not change (their differences are the machine's load): they were already one compile and one link.

**Looked at and left, with the reason**

- *The compiler cache across worktrees* (sccache `basedirs`: the tree's root taken out of what is hashed). It works with MSVC when the roots are in the cache server's own environment - and is NOT safe: on a hit sccache replays the first tree's `/showIncludes` output, so Ninja records the OTHER worktree's headers as this object's dependencies; a header edited here then rebuilds nothing. (Tested with a private server and two roots; sccache 0.20.1 also ignores `SCCACHE_BASEDIRS` given per compile.) So a worktree compiles the game's own ~340 files once; after this round that is minutes, not half an hour. Worth another look when sccache rewrites the include notes.
- *Unity batches as the dev default*: no. One changed file would recompile its batch (15 - 40 s against 5 - 12), 41 files already need to stay out, and every new name clash is everybody's broken build. A full build is rare now (caches); the opt-in stays.
- *The engine as several static libraries* (render, npc, world ...): it would not save one compile - Ninja already rebuilds exactly the objects whose headers changed; what decides that is who includes what, not which library a file is in. NPC, anim, nav, server, core ARE libraries already. The gain would be the 1 s library step.
- *Faster link*: `/OPT:NOREF,NOICF` 1.4 - 2.9 s, `/DEBUG:FASTLINK` 1.1 - 1.8 s, lld-link 1.3 s, objects instead of the library 1.5 - 1.8 s, against 1.6 s as it is: all inside the noise. `/INCREMENTAL` needs the engine linked as objects and no `/OPT`: not for 1 s.
- *The tests' own files without the optimiser*: built, measured, taken out. It saves ~40 % of their compile (`test_story.cpp` 12 s -> 3.6 s) and makes the quick test run 89 s instead of 55 s on the same machine: a loss for the usual "change one thing, run the tests".
- *The tests compiling 19 engine files a second time*: true (about 60 CPU-seconds from nothing); sharing the objects means compiling them with the engine's switches and definitions for both. Left.
- *Precompiled headers per library in own folders*: a compile with one cannot be cached (round two). Unchanged: the shared `build\` has them, own folders do not.
- *C++20 modules*: no. MSVC + Ninja + CMake build them, but sccache cannot cache a module build, clang-cl (the opt-in second compiler) cannot consume MSVC's module files, and the gain is parse time - 1.8 s of a file here. The engine's cost is the optimiser and the reach of `vk_engine.h`.
- *Distributed compile*: one PC; the second machine is only on now and then (round two, item 10).
- *Include hygiene in `vk_engine.h`* (`<future>`, `<chrono>`, `<functional>`: ~0.6 s in each of 165 files in a folder without precompiled headers): left - the file changes ten times a day in other sessions.
- *Hot reload of tuning data*: candidates only - `anim::AnimTuning` (the bench tool already reads it from a text file), the car kinds' handling numbers, the traffic's timings (`npc/` constants). Shaders and the settings file reload already.

**Rules** (also in `CLAUDE.md`)
- A file over ~30 s to compile: find the function (`/d2cgsummary`), cut it. `VIBE_HUGE_FN_FILES` only until then.
- A new dependency: `vibe_dep(...)`.
- No full path, date or commit id in a header or a shader.
- `vk_engine.h`: nothing new that another file does not have to call (round two's rule). Every line added there is ten engine rebuilds a day for every folder.

**Open, in order of gain**
1. (`npc_pose`, `net_state.h` and `physics_world.h`: done the same day - "Build speed, fourth round"; `CharacterAnimator::arms` too, 2026-12-13 "armsplit": three out-of-line parts, the file 29 s at full optimisation and off `VIBE_HUGE_FN_FILES`, poses bit for bit the same - `tests/anim/test_pose_golden.cpp`.) Cut `CharacterAnimator::arms` and `VulkanEngine::npc_pose`: the two 40 s files are what every wide rebuild still waits for (without them `npc.h` would be about 25 s instead of 94 - an estimate from the other files, not a measurement).
2. `net/net_state.h` (38 changes in 14 days), `settings_types.h` (29), `physics_world.h` (20) out of `vk_engine.h` (members behind a pointer, as `fx_` / `compose_` are): each change is an engine rebuild today.
3. sccache across worktrees, when it is safe (above).

**What everybody does once after pulling**: nothing by hand - the next build configures itself again. It will (a) compile every shader once on this machine (the cache's key changed; the first build folder pays ~5 minutes, the others copy), (b) in a worktree that had fetched its own dependencies: switch to the main tree's and so compile everything once more (its own `_deps/*-src` folders are then unused and can be deleted), (c) recompile the two files of `VIBE_HUGE_FN_FILES`. Folders of the main tree keep their objects.

## Build speed, fourth round: functions in parts, a lighter `vk_engine.h` (2026-12-13)

The owner: "further improve build time as well by making files smaller, smarter, functions smaller etc". Behaviour-neutral changes only: lines added round stretches of code, structs and two function bodies moved as they are, includes moved. Measured as in the third round (own folder in a worktree; the machine shared; pairs not under the same load).

**What a file costs, and so what was worth doing.** One build of the whole game with `/d2cgsummary` on every file (158 s, no cache): the optimiser's time is a short list of FUNCTIONS, each compiled once - no inline function of a header is among the costly ones except the lizard's. After `arms` and `npc_pose`, a dozen functions of 7 - 10 s (`npc_cars_place`, `car_damage_tick`, `rbreak_tick`, `rebuild_tlas`, `works_place`, `lizard_pose`, `draw_viewmodel`, `update_scene_ubo` ...), then a flat tail under a second. The parse (front end) is 2 - 3.5 s of every engine file without precompiled headers, about 1 s with.

**What changed**

- **`tools/dev/fn_parts.pl <file.cpp> <function> [<min lines>] [--level=2] [--apply]`.** A compound statement (`if`, `for`, `while`, `{ }`, with its `else`s) scopes its own locals and can only be left by `return` / `goto` - inside a loop also by `break` / `continue`. The tool finds those of a function by indent, leaves the ones with a `return` that is not inside a same-line lambda (and those whose braces do not add up: code indented otherwise), and wraps the rest in `vibe::fn_part([&] { ... });` as they stand - two lines added, nothing moved. `--level=2` / `3` does the same inside the function's loops; a `break` / `continue` that would leave a piece does not compile in the lambda, and that piece is taken out again (it happened four times). A `return` inside a lambda that spans lines is the one thing to read by hand (`npc_cars_place`: checked, wrapped by hand).
  The optimiser's time per file, compiled alone, before -> after: `npc_world.cpp` 250 -> 13 s (`npc_pose`: 25 pieces; off `VIBE_HUGE_FN_FILES`, so at full optimisation again), `jeep.cpp` 15.5 -> 5.7, `car_damage.cpp` 13.4 -> 5.8, `roadside_break.cpp` 11.1 -> 2.0, `rt.cpp` 8.8 -> 4.3, `works_world.cpp` 8.7 -> 3.7, `descriptors.cpp` 8.1 -> 6.4, also `ragdoll`, `combat`, `props`, `multiplayer`, `wanted_world`, `race_game`, `quarry`, `spacejets`, `car_entry`. At run time a piece is one call (per person shown / per car, not per vertex).
- **`game/story_lizard.cpp`**: `lizard_step` and `lizard_pose` out of the header (8 s of the optimiser in `story.cpp` AND in `test_story.cpp`); the header keeps the declarations and the small helpers.
- **`vk_engine.h` without `physics_world.h`**: the four plain structs it names in declarations are in `engine/physics_types.h` (`PhysStaticBox`, `PhysOrientedBox`, `PhysCorpseCar`, `PhysVehicleState`; `PhysicsWorld::StaticBox` etc. are aliases of them, so no other code changed); the class is forward-declared; 23 files that call the physics include the header themselves. Objects that rebuild when `physics_world.h` changes: 168 -> 65.
- **`vk_engine.h` without `net/net.h`**: `net::PlayerState` - the one network type held by value (in every drawn body) - is `engine/net/player_state.h`; `Session`, `Event`, `NpcCarTaken` are forward-declared; `state/multiplayer.h` and 13 files include `net.h` themselves. `net_state.h`: 172 -> 58 objects (33 of its 39 changes in two weeks did not touch `PlayerState`), `net.h` 168 -> 54, `npc/car_kinds.h` 177 -> 66.
- **Precompiled headers in a worktree's own folder** (`build.ps1`: a tree whose `.git` is a file). The compiler cache goes by full paths, so a worktree gets nothing from another tree and leaving the precompiled headers out bought it nothing. `vk_engine.h` changed: 1564 CPU-seconds without, 969 with (93 -> 69 s); the engine from nothing 1477 -> 754 CPU-seconds. Folders of the MAIN tree stay cache-first (they do share).
- `build.ps1`: `VIBE_BUILD_JOBS=<n>` in the environment limits the compiles at once (half the cores while somebody plays).

**Measured** (own folder; "before" = after the third round, `84321754`; wall time; the last column's header rows still had `npc_world.cpp` at 25 - 34 s under load, before its second cut):

| | third round | now |
|---|---|---|
| the game from nothing, every compile made (16 threads) | 2481 CPU-seconds, 158 s | 1573 CPU-seconds (the engine 1477 -> 754), 196 s with other builds running beside it |
| `main.cpp` (the link) | 5.9 s | 3.6 s |
| `render/world_render.cpp` | 12.1 s | 5.9 s |
| `core/settings.cpp` (cold) | 5.9 s | 3.3 s |
| `npc/commute.cpp` | 9.7 s | 5.6 s |
| `anim/life_layers.cpp` | 3.3 s | 2.3 s |
| `game/player.cpp` | 3.6 s | 2.1 s |
| one test file | 7.6 s | 3.8 s |
| `vk_engine/npc_world.cpp` | 42 s (with the huge-function switch) | 20 s, then 13 s of optimiser after the second cut (no switch) |
| `vk_engine/jeep.cpp` | about 20 s | 9.7 s |
| `vk_engine/car_damage.cpp` | about 17 s | 6.5 s |
| `state/environment.h` (37 objects) | 80 s | 30 s |
| `npc/npc.h` (63 objects) | 94 s | 40 s |
| `net/net_state.h` | as `vk_engine.h`: 172 objects, 139 s | 58 objects, 38 s |
| `physics_world.h` | 168 objects, 139 s | 69 objects (tests and tools too), 51 s |
| `vk_engine.h` (170 objects) | 139 s, 2004 CPU-seconds | 66 s, 946 CPU-seconds |

(The small rows are faster mostly because the machine was quiet for them and the folder now has precompiled headers.)

**Looked at and left**

- *Splitting `jeep.cpp` (6 460 lines) and `npc_world.cpp` (3 970) into several files.* What a file cost was its two or three long functions; cut, `jeep.cpp` is 10 s and `npc_world.cpp` about 15 s. A file in three parts saves at most half of that on an edit and ADDS a parse per part to every full build; both files share file-local state between their halves (`g_carry_shown`, `g_npc_ride`, the car models' tables - one copy each must stay one copy), and both are changed seven times a day by other sessions (103 and 101 commits in two weeks). The gain does not carry the risk today. If wanted later, the clean seams are `jeep.cpp` from "the NPC cars" on (`npc_take_car` ... `siren_audio_tick`, ~1 950 lines) and `npc_world.cpp`'s `npc_pose` with the `carry` namespace.
- *`settings_types.h` out of `vk_engine.h`*: every engine file reads the settings (`rt_.`, `game_.`); only splitting the struct by subsystem would narrow it, and the file's contents are another session's.
- *The other by-value members of `vk_engine.h`* (`ScatterSet`, `Window`'s input, the terrain's data ...): each needs its member turned into a reference to a heap object, for headers that change 5 - 8 times in two weeks. The method is the one used for `anim::AnimationSet` (round two); the two headers that changed 38 and 20 times are done.
- *`CharacterAnimator::arms`* (48 s with the switch): the other session's own agent splits it; `fn_parts.pl --level=2` is the quick way there. Then `VIBE_HUGE_FN_FILES` is empty.
- *`car_wheel_m`* (35 lines, 4 s: a chain of `glm::translate * rotate * translate` the optimiser folds slowly), `update_scene_ubo` (6 s: its long blocks hold `return`s), `compute_frame_view`, `init_world`: not cut - by hand only, and none is on the path of a wide rebuild.
- *Include-what-you-use in the engine files*: with precompiled headers the parse is ~1 s of a file; nothing to win.
- *The tests' second compile of 19 engine files*: unchanged (third round).

**Rules** (also in `CLAUDE.md`)
- A file that calls `physics_->...` includes `engine/physics_world.h`; one that speaks to the network includes `engine/net/net.h`. `vk_engine.h` includes neither: a type it must name in a declaration goes in `physics_types.h` / `net/player_state.h` or is forward-declared.
- A function that takes seconds to optimise: `fn_parts.pl`, then build - what the compiler refuses is taken out again.
- A function body of more than a few lines does not belong in a header that several files include.

**What everybody does once after pulling**: nothing by hand. A worktree's own build folder is configured again for precompiled headers on its next build (one full compile of the game, about three minutes). A file of your own that calls the physics or the network and no longer compiles ("use of undefined type PhysicsWorld" / "net::Session") needs the include named above.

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
- `assets/office/tex/screens.png` (4096 x 6144, 40 MB in a release, decoded at every start to find its cached copy) and the ground's 14 normal JPGs (92 MB, 9 - 10 MB each where BC5 with mips is 5.6): shipping packed copies needs the `stbi_load` paths of `world_textures.cpp` to take a `.vtex` - about 75 MB of a release and a shorter start.
- The sounds as a compressed format (72 MB -> about 10): the engine loops must stay seamless and are read at start; a decoder path and a load-time measurement first.
- Tracked files nothing reads (the owner's or their makers' to remove; all are left out of a release already): `assets/tex/Bricks067`, `Bricks076A`, `PaintedPlaster017` and `assets/terrain_pbr/PavingStones131` (51 MB, named only in comments), 152 `preview_*.png` model pictures (156 MB), `rocket.blend1` / `graves.blend1` (12 MB), `rocket.blend` (8 MB).
- `docs/video/trailer.mp4` is 87 MB (over the host's 50 MB advice; another session's file) and the pack still holds 89 MB of its earlier version. Only rewriting the history gives the pack's 738 MB of old versions back - every clone and every open session would have to start again from the new history.
- Not looked into: the loader's clips (`assets/loader/splash_clips.bin`, 77 MB), `soldier.qanim` (38 MB), the tree impostors' colour (108 MB of video memory), the DLL set (192 MB: which of the frame-generation DLLs a release needs).

## The trailer

(2026-12-25.) `docs/video/trailer.mp4`, what the README and `docs/video/index.html` play, can be made again from the repository:

1. **The shots**: `tools/video/shots.txt`, filmed by `tools/video/capture.sh` (hidden, through the run lock, a 60th of a second a frame,
   at the normal speed of things). `VIDEO_SIZE=640x360` for a quick look; a sheet of each take lands in `build/trshot/video/look`.
2. **The film camera** (`src/engine/film_cam.h`, `src/engine/vk_engine/film_view.cpp`): `VIBE_FILM_CAM` holds one or more shots, each a
   few keys - the eye, what it looks at, the lens - flown through as one smooth, eased move. Keys are places of the world (`w`), heights
   over the ground (`g`), or seats round the player (`p`: right, up, ahead of the way he goes; also when he steers a boat),
   or round a police car on a call (`c`, with `VIBE_TEST_SIREN=1`) or a running soldier (`r`, with `VIBE_TEST_SQUAD=1`: twelve in one column).
   While it films, the world loads as in a story scene: twice as far, and round the next shot before the cut to it
   (loading-and-streaming.md "Cinematic scenes"). `capture.sh` sets `VIBE_TEST_CINEMA=1`, so the shots by the car's and the aircraft's cameras do too.
   `VIBE_FILM_WALK` walks the player along a line of places, so that one walk is filmed by several cameras in one run.
3. **The cut and the sound**: `tools/video/cut.py` (pieces, sounds, chapters), `python tools/video/film.py sheet | sound | film | times`.
   The film ends to the club's own music, not the score: `CLUB` and `BAR` in `cut.py` (its drop on the first picture of the dance floor, the
   cuts on its bars, the end on a beat with an echo). A file in the repository's host stays under 100 MiB, so the bitrate follows from the length.
4. **The closing card and the cover**: `python tools/video/cards.py title`, `python tools/video/cards.py poster <frame.png> <m:ss>`.

Then: a new `?v=` tag, the length and the chapters' seconds in `README.md` and `docs/video/index.html`.
