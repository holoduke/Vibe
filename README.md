# Vibe

**How far can you take a game if AI writes every line of code?**

Vibe is an open-world game for Windows with its own C++20 and Vulkan engine. The goal is to build a planet you can explore from street level to orbit, with the detail and real-time lighting of a modern AAA game.

**AI agents write all of Vibe’s own code**, from the renderer and physics to the gameplay, tools and tests. The agents run primarily on **Astra 6.3, Fable 5.2 and DeepSeek**.

We play the game, describe what feels wrong and tell the agents in plain language what to try next. The agents also build locations, script Blender models, assemble animations and design sound. The [credits](#credits) list the libraries, recordings and assets the project builds on.

Take the speedboat in the trailer. You can follow it from [the Blender script that builds the hull](tools/harbor/make_speedboat.py) to [the simulation of the twin outboards](src/engine/speedboat.h) and [the tests that check whether the wake follows a turn](tests/test_speedboat.cpp). The whole boat can be built and refined through a conversation, without opening a code or level editor.

**[Download for Windows](https://github.com/holoduke/Vibe/releases/latest)** · [Engine](#inside-the-engine) · [Game](#on-the-island) · [What’s next](#where-vibe-is-heading) · [Install](#play-on-windows) · [Controls](#controls) · [Build](#build-from-source) · [Website](https://vibethegame.com/)

<a href="https://holoduke.github.io/Vibe/video/?play=1&amp;v=film33">
  <img src="docs/video/poster.png?v=wake32" width="1080" alt="Play the trailer for Vibe, Chapter 1 — The Launch">
</a>

**[Watch Chapter 1 — The Launch](https://holoduke.github.io/Vibe/video/?play=1&v=film33)** · 3:23 · 1080p60 · [Open MP4](https://holoduke.github.io/Vibe/video/trailer.mp4?v=wake32)

[1:12 Island life][island] · [1:21 Tennis][tennis] · [1:33 Speedboat][boat] · [1:49 Mount Bruna][bruna] · [2:14 Bowling][bowling] · [2:18 Northbank Park][race] · [2:25 Crashes][crashes] · [2:40 Flight and launch][flight] · [3:13 After hours][club]

[island]: https://holoduke.github.io/Vibe/video/?play=1&v=film33&t=72.5
[tennis]: https://holoduke.github.io/Vibe/video/?play=1&v=film33&t=81.5
[boat]: https://holoduke.github.io/Vibe/video/?play=1&v=film33&t=93
[bruna]: https://holoduke.github.io/Vibe/video/?play=1&v=film33&t=109
[bowling]: https://holoduke.github.io/Vibe/video/?play=1&v=film33&t=134
[race]: https://holoduke.github.io/Vibe/video/?play=1&v=film33&t=138
[crashes]: https://holoduke.github.io/Vibe/video/?play=1&v=film33&t=145
[flight]: https://holoduke.github.io/Vibe/video/?play=1&v=film33&t=160.5
[club]: https://holoduke.github.io/Vibe/video/?play=1&v=film33&t=193.5

## Inside the engine

Vibe has its own renderer, world simulation and asset pipeline. The renderer uses Vulkan 1.3 or newer, GLSL compute and graphics shaders, and hardware ray queries. A driver needs to feel a kerb. A pilot needs to see the road winding up a mountain kilometres away. Both rely on the same description of the landscape.

### From the road to orbit

<a href="docs/screenshots/highway_mountains.jpg"><img src="docs/screenshots/highway_mountains.jpg" width="49%" alt="A highway crossing the forest below the snow line"></a>
<a href="docs/screenshots/planet_clouds.jpg"><img src="docs/screenshots/planet_clouds.jpg" width="49%" alt="Clouds over the coastline and the curved horizon from orbit"></a>

- **Coordinates.** The [globe](src/engine/globe.h) has a radius of 6,360 km. The engine tracks positions on the sphere in double precision and runs local physics in metres around a nearby origin. On long journeys it moves that origin to keep small movements precise.
- **Terrain.** The [CPU terrain code](src/engine/terrain.cpp) and [GLSL world map](shaders/world_map.glsl) evaluate the same large landforms. Near the player, a [fragment shader](shaders/terrain_raymarch.frag) marches rays against the height field. A [temporal reconstruction pass](shaders/terrain_rm_resolve.frag) lets the ground render at a lower resolution than the rest of the scene.
- **Horizon and weather.** Beyond the local terrain, rays intersect the [planet itself](shaders/compose_planet.glsl). The surface normal and sun direction determine which side is lit. The [cloud renderer](shaders/clouds.comp) uses the same moving weather field for the cloud deck overhead and the formations seen from orbit.

### Lighting and image reconstruction

| Technique | How Vibe uses it |
| --- | --- |
| [Inline ray queries](shaders/dl_rays.glsl) | Shaders trace into the scene’s acceleration structures. The distance to the object blocking the sun controls how soft its shadow becomes. |
| [Indirect light](shaders/irradiance_cache.glsl) | A world-space hash grid stores bounced light. Cell size grows with distance, so a nearby wall gets finer samples than a distant hillside. |
| [ReSTIR GI](src/engine/vk_engine/render/restir.cpp) | The forward renderer can reuse indirect light samples across frames with a reservoir per pixel. Deferred shading keeps its own history. |
| Denoising and upscaling | [SVGF](shaders/svgf_moments.frag) tracks how noisy each pixel is over time and guides an [edge-aware filter](shaders/svgf_atrous.frag). Supported GPUs can also use DLSS Ray Reconstruction. Upscaling options include DLSS and FSR. |
| [Atmosphere](shaders/atmosphere.comp) and [fog](shaders/froxel_fog.comp) | Lookup tables store how air scatters and absorbs light. A 3D grid aligned with the camera captures local fog and shafts of sunlight. |

### Forests, rocks and streamed buildings

The [vegetation compute shader](shaders/veg_cull.comp) tests plants against the camera frustum and a hierarchical depth buffer. It groups visible instances by species and level of detail, then writes indirect draw commands. A stand of trees can share a draw call.

The default [Enhanced forest renderer](docs/systems/forest-micromaps.md) reduces branch geometry progressively and spends less work on wind motion in the distance. On GPUs with opacity micromap support, the ray tracer can skip transparent parts of a leaf texture in hardware. Classic remains available for comparison.

[Mountain rocks](docs/systems/terrain.md#mountain-rock-transitions) blend between detail levels. [Buildings](docs/systems/places.md) can stream individual rooms separately. At Afterglow, you can see the building from the coast road. The renderer draws the basement nightclub only once you’re inside.

### Physics, animation and networking

- **Water.** A [shallow-water solver](shaders/water_solver.comp) follows the camera on a 512 × 512 grid with 20 cm cells and a fixed 10 ms step. The [boat hull displaces water](src/engine/speedboat_wake.h) while the two propellers push it along their individual steering directions. Cut the throttle in a turn and the wake continues to spread behind you.
- **Vehicles.** The [car simulation](docs/vehicle_dynamics.md) models suspension geometry, tyre loads and a deformable chassis. The player’s car, race opponents and active crash partners use the detailed solver. Ordinary traffic runs a cheaper motion model until it needs that detail.
- **Movement.** The player controller predicts a path. [Motion matching](src/anim/motion_matcher.cpp) searches recorded poses for a step that fits it. [Inertialisation](src/anim/inertializer.cpp) smooths changes between clips, and predicted ground contact sets the timing of a landing.
- **Residents and traffic.** [Daily schedules](src/npc/daily_life.cpp) account for work, sleep, relationships and time off. A driver stuck behind a wreck can [search the road graph for a detour](docs/systems/traffic-and-navigation.md#detours-around-stopped-vehicles) that rejoins the original route farther ahead.
- **LAN multiplayer.** A [headless server](docs/systems/networking.md) advances the shared world at 20 Hz. It sends snapshots to clients and keeps records of broken props, craters and aircraft damage for players who join later. A player-hosted session also runs the full flight controller and local boat wakes.

[Architecture](docs/ARCHITECTURE.md) · [Source tree](docs/systems/code-map.md) · [Rendering notes](docs/systems/rendering.md) · [Performance measurements](docs/systems/performance.md) · [Screenshots](docs/screenshots/)

## On the island

In story mode, [the opening scene](assets/story/intro.seq) follows a lizard on a rock, a bus on the coast road and a passenger named Ritler. When the story hands you control, you’re in an apartment on the 33rd floor. Take the lift down to the hotel entrance and the island is yours to explore.

- **Race at Northbank Park.** Select **Northbank Circuit** under Location. Press E in the yellow circle outside the garages, then pick the Formula car in garage 06 or the GT in 07. Your choice sets the class for all six drivers in the [two-lap Northbank Cup](docs/systems/racing-and-flight.md#northbank-cup).
- **Head out to sea.** Take a speedboat from Port Shoreside, weave past the moored yachts and look back at the wake as you turn. Back on the quay, watch the [container ship Marea](tools/harbor/README.md#marea-at-berth-02) rise and roll against its lines.
- **Climb Mount Bruna.** Follow the switchbacks up the seaward slope. Leave the car to cross the basalt and old lava flows on foot. Down at Lake Bruna, the fishing club has a pier where you can watch the anglers cast and reel in.
- **Take to the air.** Fly low along the coast, jump out over the island and steer a parachute back to shore. You can cut the canopy and deploy another one in free fall.
- **Spend an evening in town.** Watch a tennis rally at West Court, then drive to Afterglow for a game of bowling. Try lane 5, 6 or 10. Downstairs at Undertow, press E on the lit dance floor to join in and again to change moves.
- **Explore together.** Host a LAN game, find friends on the map and radar, and meet up on the road. Other drivers can take a detour around your wreck while emergency crews try to reach it.

**Release note.** The [latest Windows release](https://github.com/holoduke/Vibe/releases/latest) is v0.32.2. The bowling alley and nightclub at Afterglow are in [the newer source on `main`](https://github.com/holoduke/Vibe/compare/v0.32.2...main).

## Where Vibe is heading

The planet already extends well beyond the island. Most of the places worth visiting are still close to home. The long-term aim is to carry that density of roads, settlements and daily life farther across the globe while keeping the cost of each frame tied to what’s nearby and visible.

One test of progress is a trip back to a familiar street. If you leave after a crash and return hours later, what happened to the driver, the traffic and the people who were waiting for the bus? We want those stories to keep unfolding while you’re away. The challenge for the agents is to simulate those consequences without running full physics for every street on the planet.

## Play on Windows

You need **64-bit Windows** and a GPU with **Vulkan 1.3 or newer and hardware ray tracing**.

1. Open the [latest release](https://github.com/holoduke/Vibe/releases/latest) and download **both** ZIPs ending in `-windows-x64.zip` and `-people.zip`.
2. Extract both ZIPs into the same empty folder. Merge the two `Vibe` folders so that `Vibe.cmd`, `assets` and `build` sit together.
3. Run **`Vibe\Vibe.cmd`**. The first launch can take a few minutes. You can play while the terrain shaders finish compiling.

If you only see basic character models, check that the People pack extracted to `Vibe\assets\people_mh`.

You can extract two optional packs into the same folder. **Startup** speeds up the first launch, and **MotionBricks** adds character animations.

## Controls

| Default input | Action |
| --- | --- |
| WASD · Mouse | Move and look around |
| Space · Shift · Ctrl | Jump, sprint or crouch. In water, swim up, swim faster or dive. |
| E | Interact, enter a vehicle or get out |
| T | Switch between first and third person |
| M | Open the map |
| Esc | Open the menu, change key bindings or browse [in-game demos](docs/demo-mode.md) |
| Left click · Right click · R | Fire, aim or reload |
| Mouse wheel · 0 | Cycle weapons or holster the current weapon |
| V · H · F12 | Toggle free flight, return to the start or take a screenshot |

**Speedboats.** Head to the middle pontoon at Port Shoreside. Press E to board, use W/S for throttle and A/D to steer. Press C to switch between the helm and chase cameras.

**Parachuting.** Press E to leave the aircraft. In free fall, press E to open your parachute. Press E to release it, then E to redeploy if you have enough height. Steer with A/D and hold S to flare before landing.

**Multiplayer.** Use the same build on every PC for LAN play. See [LAN sessions and dedicated hosting](docs/systems/networking.md) for setup and the differences between a game host and a headless server.

## Build from source

The [PowerShell build script](build.ps1) expects Visual Studio 2022 Build Tools in its default location. Install the C++ workload, Git with Git LFS, CMake 3.24 or newer, Ninja and the Vulkan SDK.

```powershell
git lfs install
git clone --recurse-submodules `
  https://github.com/holoduke/Vibe
Set-Location Vibe
git lfs pull
.\build.ps1 -Config Release
.\build\vibe.exe
```

Run the game from the repository root so it can find `assets`. Add `-Test` to the build command to run the tests.

The submodules provide AMD FidelityFX. For NVIDIA DLSS, run [`.\scripts\fetch_streamline.ps1`](scripts/fetch_streamline.ps1) before `build.ps1`. See [build dependencies](docs/systems/build-and-release.md#build-dependencies).

## Credits

Vibe’s original code and shaders use the [MIT licence](LICENSE). Third-party assets and libraries retain their own licences. See the [motion capture credits](docs/credits.md) and [third-party notices](THIRD_PARTY.md) for attribution and usage restrictions.

<details>
<summary>Rendering, audio and character credits</summary>

- Clouds draw on [Cloud Lab](https://github.com/lovisdotio/cloud-lab) and [leoawen’s volumetric clouds](https://github.com/leoawen/volumetric_cloud_atmosphere_scattering), both MIT. See [cloud asset generation](tools/cloud_lab/README.md).
- Procedural trees use a C++ port of [dgreenheck’s ez-tree](https://github.com/dgreenheck/ez-tree) (MIT). The forest renderer also uses [OMMLOD](THIRD_PARTY.md).
- The sea wave function adapts [Seascape](https://www.shadertoy.com/view/Ms2SD1) by Alexander Alekseev (TDM), CC BY-NC-SA 3.0.
- [TechArtAlex](https://www.patreon.com/TechArtAlex/posts/screen-space-171617266) informed the first screen-space displacement implementation.
- Car engines use recordings from [Ange Yaghi’s engine-sim](https://github.com/ange-yaghi/engine-sim) (MIT).
- Character assets include [MakeHuman / MPFB](https://static.makehumancommunity.org/) community assets, MindFront’s tactical vest (CC BY) and MetaHumans made with Epic Games’ MetaHuman Creator.
- Motion data comes from [LaFAN1, 100STYLE, Bandai Namco Research and the CMU Graphics Lab](docs/credits.md). The [third-party notices](THIRD_PARTY.md) describe regional restrictions on Tencent HY-Motion 1.0 clips.
- The animation runtime uses [ozz-animation](https://github.com/guillaumeblanc/ozz-animation) by Guillaume Blanc (MIT). Other libraries include GLFW, GLM, Dear ImGui, VMA, vk-bootstrap, Jolt Physics, meshoptimizer, miniaudio and ENet.

</details>
