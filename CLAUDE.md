# Vibe — build & run

**Start with `docs/ARCHITECTURE.md`**: the code map (which file does what, and which file to open for a given change). Keep it up to date when files are split or renamed.

## Build (build.ps1)

`build.ps1` sets up the compiler's environment itself, configures CMake (Ninja) on first run and
builds - from any PowerShell:

```powershell
cd C:\Users\gillis\dev\quake-like
./build.ps1                       # dev build -> build\        (daily work)
./build.ps1 -Name <x>             # the same in a folder of your own -> build_<x>\
./build.ps1 -Target vibe          # only that target           (-Test runs the tests after)
./build.ps1 -Ship                 # ship build -> build_ship\  (a release: whole-program optimisation, minutes)
./build.ps1 -Config Debug         # debug build -> build_debug\
```

From bash, with the lock, the tests and a short report: `bash tools/dev/bld.sh [<x>] [--tests]`.
All tests in parallel: `bash tools/dev/test.sh <x> --all`. How it works, what was measured and what was
tried: `docs/systems/build-and-release.md`, "Build setup" and "Build speed". In short:

- **Every build on the machine shares one pool of 16 compile slots**, at low priority: start a build
  without a thought for the others, and set no number of jobs.
- **All work folders share one compile cache** (`tools/dev/vibe_cc`): what one folder or worktree
  compiled, the others copy. Nothing to do for it. `VIBE_CC=off` builds without it.
- **Hot reload**: `VIBE_HOT=1` - a saved shader or `.cpp` is compiled and swapped in while the game runs, nothing
  is reset (`src/engine/code_hot.h`: what it takes; a changed struct still needs a build).

Rules that keep it fast:
- **New functions and variables go in a system** (`src/engine/vk_engine/systems/<name>.h`, reached with
  `sys<NameSys>()`; `src/engine/systems.h` shows how), not in `vk_engine.h` (over 260 files read it). `vk_engine.h` includes neither `physics_world.h` nor `net/net.h`: a file that
  calls the physics or the network includes the header itself.
- `src/engine/pch.h` holds only the standard library and glm: none of the game's headers, nothing that
  brings `<windows.h>`.
- **A file that takes over 20 s to compile** holds a function that is too long:
  `perl tools/dev/build_times.pl <build folder>` lists the slowest files, `perl tools/dev/fn_parts.pl <file>
  <function> [--level=2] [--apply]` cuts the function into parts as it stands.
- A file with per-frame work does not belong in `VIBE_ENGINE_COLD` (`CMakeLists.txt`: compiled without
  the optimiser in the dev build).
- A new dependency: `vibe_dep(...)`, not `FetchContent_Declare`. No full path, date or commit id in a
  header or a shader: it defeats the caches.
- A change of compiler flags or CMake options rebuilds everything for everyone: try it in a folder of
  your own first.
- The game needs a CPU with AVX2 + FMA; `src/cpu_check.cpp` says so in words on an older one.

If the final link fails with `LNK1104: cannot open file 'vibe.exe'`, a
previous instance is still running — kill it first:
`Get-Process vibe -ErrorAction SilentlyContinue | Stop-Process -Force`.

## Build (manual cmake)

From "Developer PowerShell for VS 2022" (env pre-loaded), or after sourcing
`vcvars64.bat` manually:

```powershell
cd C:\Users\gillis\dev\quake-like
cmake --preset dev               # or: ship, debug   (only needed on a fresh checkout or after adding files)
cmake --build build --target vibe
```

Build artifacts: `build\vibe.exe`, `build\shaders\*.spv` (auto-compiled
from `shaders/*.{vert,frag,tesc,tese,comp}` via CMake glob — new shader files
get picked up next `cmake -S . -B build`; a shader is rebuilt when a file it
really includes changes).

## Run

```powershell
cd C:\Users\gillis\dev\quake-like     # cwd MUST be project root or all textures load as gray placeholders
.\build\vibe.exe
```

Validation is OFF by default in Release builds (zero overhead). Only set
`VIBE_VK_VALIDATION=1` to enable Vulkan validation layers for debugging.

## CLI flags

- `--frames N` — run N frames then exit (-1 = forever, default)
- `--screenshot PATH` — capture one frame (PNG if PATH ends in .png, else PPM) and exit
- `--screenshot-after N` — wait N frames before the screenshot (default 5)
- `--log PATH` — log file path (default `vibe.log`)
- `--autodemo SECS` — synth walk+fire input for SECS, then exit

## Quick recipes

- Smoke test, exits cleanly after ~2 sec: `.\build\vibe.exe --frames 120`
- Take a screenshot: `.\build\vibe.exe --screenshot test.ppm --screenshot-after 60 --frames 90`
- Interactive normal launch: `.\build\vibe.exe`

## Gotchas

- `--screenshot PATH` alone runs **forever** until the frame is captured; it
  does not imply `--frames`. Pair with `--frames N` (N > screenshot-after) for a
  one-shot capture that exits.
- Screenshots are PPM (P6). Convert to PNG for viewing (no `magick`/`python` on
  this box — use a .NET `System.Drawing` snippet or any PPM viewer).
- Player pose (`player_pos_*`, `player_yaw`, `player_pitch`), sun angle, and all
  render toggles persist in `vibe_settings.cfg` (in the project root)
  and are **restored on launch** — they override the in-code spawn defaults.
  Edit that file (or delete it to reset) to control where you spawn for a test
  capture.
- Terrain has two renderers: mesh (CDLOD, drawn by `cube.frag`) and raymarched
  (`terrain_raymarch.frag`), toggled by `terrain_raymarch_enabled`. Inline-RT
  features wired into `cube.frag` (e.g. voxel-tower shadows on the ground) only
  show on the **mesh** terrain; the raymarch path has its own lighting.
