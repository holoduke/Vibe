# Vibe

**How far can you take a game if AI writes every line of code?**

Vibe is an open-world game for Windows with its own C++20 and Vulkan engine. The goal is to build a planet you can explore from street level to orbit, with the detail and real-time lighting of a modern AAA game.

**AI agents write all of Vibe’s own code**, from the renderer and physics to the gameplay, tools and tests. The agents run primarily on **Astra 6.3, Opus 5.6, Fable 5.2 and DeepSeek**. we also used some uncensored Gemma 4 models to create few things other models refused to create.

We play the game, describe what feels wrong and tell the agents in plain language what to try next. The agents also build locations, script Blender models, assemble animations and design sound. The [credits](#credits) list the libraries, recordings and assets the project builds on.

**[Download for Windows](https://github.com/holoduke/Vibe/releases/latest)** · [Engine](#inside-the-engine) · [Game](#on-the-island) · [What’s next](#where-vibe-is-heading) · [Requirements](#system-requirements) · [Install](#play-on-windows) · [Build](#build-from-source) · [Website](https://vibethegame.com/)

<a href="https://holoduke.github.io/Vibe/video/?play=1&amp;v=film48">
  <img src="docs/video/poster.png?v=film48" width="1080" alt="Play the trailer for Vibe, Chapter 1 — The Launch">
</a>

**[Watch Chapter 1 — The Launch](https://holoduke.github.io/Vibe/video/?play=1&v=film48)** · 6:08 · 1080p60 · [Open MP4](https://holoduke.github.io/Vibe/video/trailer.mp4?v=film48)

[1:12 From space][space] · [1:24 Island life][island] · [1:41 The cargo ship][ship] · [1:52 Speedboat][boat] · [2:01 The cliffs][coast] · [2:13 The balloon][balloon] · [2:22 Up the volcano][hike] · [2:38 The night][night] · [3:03 Boarding][morning] · [3:13 Through the mountain][tunnel] · [3:44 Neo City][neo] · [4:15 On the road][road] · [4:24 Crashes][crash] · [4:45 Two races][race] · [5:18 Flight and launch][flight] · [5:45 The megalodon][mega] · [5:52 The club][club]

[space]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=72.5
[island]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=84
[ship]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=101.5
[boat]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=112
[coast]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=121.5
[balloon]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=133.5
[hike]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=142.5
[night]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=158.5
[morning]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=183.5
[tunnel]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=193
[neo]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=224.5
[road]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=255.5
[crash]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=264
[race]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=285.5
[flight]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=318.5
[mega]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=345.5
[club]: https://holoduke.github.io/Vibe/video/?play=1&v=film48&t=352.1

## Inside the engine

Vibe has its own renderer, world simulation and asset pipeline. The renderer uses Vulkan 1.3 or newer, GLSL compute and graphics shaders, and hardware ray queries.

### Technical experiments and challenges

We use the island to test how much of a living world we can simulate in real time. We try different ways to draw and animate the same scene, then compare frame times, memory use and what changes when the camera moves.

- **Scale and precision.** Can we fly from orbit down to a road and still place a tyre accurately on the kerb? The challenge is keeping terrain, lighting and collisions aligned as the coordinate system moves with the player.
- **Detail in motion.** A forest can look convincing in a screenshot and still flicker on a drive through it. We experiment with how branches, leaf coverage and shadows change together as trees gain or lose detail.
- **Simulation at a distance.** A moored yacht needs to respond to waves and rope tension when you stand on deck. From a hill across the harbour, a slower wave calculation takes over. The hard part is switching between the two without a visible jump in the hull.
- **Frame time.** We [measure the same views across builds](docs/systems/performance.md). In one RTX 4080 test inside the basement club, skipping the outdoor scenery and sampling fog at half the pixel count cut GPU time from 19.9 to 16.7 ms per frame.

### From the road to orbit

<a href="docs/screenshots/highway_mountains.jpg"><img src="docs/screenshots/highway_mountains.jpg" width="49%" alt="A highway crossing the forest below the snow line"></a>
<a href="docs/screenshots/planet_clouds.jpg"><img src="docs/screenshots/planet_clouds.jpg" width="49%" alt="Clouds over the coastline and the curved horizon from orbit"></a>

- **Coordinates.** The [globe](src/engine/globe.h) has a radius of 6,360 km. The engine tracks positions on the sphere in double precision and runs local physics in metres around a nearby origin. On long journeys it moves that origin to keep small movements precise.
- **Terrain.** The [CPU terrain code](src/engine/terrain.cpp) and [GLSL world map](shaders/world_map.glsl) evaluate the same large landforms. The visible ground is a mesh: a quadtree picks [grid patches](src/engine/vk_engine/terrain/terrain_patches.cpp) by distance, out to about 6 km, and a [vertex shader](shaders/terrain_patch.vert) lifts them to the height field. They are drawn to a depth image only. A [full-screen shader](shaders/terrain_raymarch.frag) reads that depth and adds materials, fine relief and light. It marches rays against the height field only for ground the patches don’t cover, such as the far landscape. A [temporal reconstruction pass](shaders/terrain_rm_resolve.frag) lets the ground render at a lower resolution than the rest of the scene.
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

- **Water.** A [shallow-water solver](shaders/water_solver.comp) follows the camera on a 512 × 512 grid with 20 cm cells and a fixed 10 ms step. The [boat hull displaces water](src/engine/speedboat_wake.h) while the two propellers push it along their individual steering directions. The wake continues to spread after the boat slows down.
- **Vehicles.** The [car simulation](docs/vehicle_dynamics.md) models suspension geometry, tyre loads and a deformable chassis. The player’s car, race opponents and active crash partners use the detailed solver. Ordinary traffic runs a cheaper motion model until it needs that detail.
- **Movement.** The player controller predicts a path. [Motion matching](src/anim/motion_matcher.cpp) searches recorded poses for a step that fits it. [Inertialisation](src/anim/inertializer.cpp) smooths changes between clips, and predicted ground contact sets the timing of a landing.
- **Residents and traffic.** [Daily schedules](src/npc/daily_life.cpp) account for work, sleep, relationships and time off. A driver stuck behind a wreck can [search the road graph for a detour](docs/systems/traffic-and-navigation.md#detours-around-stopped-vehicles) that rejoins the original route farther ahead.
- **LAN multiplayer.** A [headless server](docs/systems/networking.md) advances the shared world at 20 Hz. It sends snapshots to clients and keeps records of broken props, craters and aircraft damage for players who join later. A player-hosted session also runs the full flight controller and local boat wakes.

[Architecture](docs/ARCHITECTURE.md) · [Source tree](docs/systems/code-map.md) · [Rendering notes](docs/systems/rendering.md) · [Performance measurements](docs/systems/performance.md) · [Screenshots](docs/screenshots/)

## On the island

- Walk, run and swim along the coast.
- Drive cars through town and up the switchbacks of Mount Bruna.
- Race Formula and GT cars at Northbank Park.
- Fly planes, jump out and parachute back to the island.
- Pilot speedboats out of Port Shoreside.
- Go bowling or dance at Afterglow.
- Explore the island with friends over LAN.

### NPC AI and daily life

Residents plan their days around shifts, sleep, meals and visits. They remember friendships and arguments. A tired resident might skip an outing, and a photographer is more likely to head for a viewpoint. When gunfire interrupts a shift, [escape planning](src/npc/escape_plan.h) weighs nearby cover and the routes other people have already taken, so a crowd can split up as it runs.

At West Court, tennis players trade shots across three courts. Anglers cast and reel in from the pier at Lake Bruna. In the harbour, the container ship [Marea](tools/harbor/README.md#marea-at-berth-02) rolls slowly against its moorings while the yachts beside it react to shorter waves.

### Animation experiments

We experiment with combining motion capture and procedural animation. What happens when a character changes direction halfway through a stride? We test how the hips shift, the shoulders turn and the next foot lands. We also try [small gestures tied to what people are doing](docs/systems/animation.md#gestures-around-town), like a customer checking the time in a queue or a cashier waving someone forward.

## Where Vibe is heading

The planet already extends well beyond the island. Most of the places worth visiting are still close to home. The long-term aim is to carry that density of roads, settlements and daily life farther across the globe while keeping the cost of each frame tied to what’s nearby and visible.

One test of progress is a trip back to a familiar street. If you leave after a crash and return hours later, what happened to the driver, the traffic and the people who were waiting for the bus? We want those stories to keep unfolding while you’re away. The challenge for the agents is to simulate those consequences without running full physics for every street on the planet.

## System requirements

- **Minimum** — 64-bit Windows (x64) and a graphics card with hardware ray tracing and Vulkan 1.3 or newer. The renderer requires [Vulkan ray queries](src/engine/vk_engine/core/setup.cpp).
- **Recommended GPU** — NVIDIA GeForce RTX 4080 or AMD Radeon RX 9070 XT, or a faster card.

## Play on Windows

1. Open the [latest release](https://github.com/holoduke/Vibe/releases/latest) and download **both** ZIPs ending in `-windows-x64.zip` and `-people.zip`.
2. Extract both ZIPs into the same empty folder. Merge the two `Vibe` folders so that `Vibe.cmd`, `assets` and `build` sit together.
3. Run **`Vibe\Vibe.cmd`**. The first launch can take a few minutes. You can play while the terrain shaders finish compiling.

If you only see basic character models, check that the People pack extracted to `Vibe\assets\people_mh`.

You can extract two optional packs into the same folder. **Startup** speeds up the first launch, and **MotionBricks** adds character animations.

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
