# Vibe

Vibe is an open-world game for Windows with its own C++20 and Vulkan engine. Race at Northbank Park, take a speedboat out of Port Shoreside or follow the switchbacks up Mount Bruna.

**[Download for Windows](https://github.com/holoduke/Vibe/releases/latest)** · [Install](#play-on-windows) · [Controls](#controls) · [Build from source](#build-from-source) · [Website](https://vibethegame.com/)

<a href="https://holoduke.github.io/Vibe/video/?play=1&amp;v=wake32">
  <picture>
    <source media="(prefers-reduced-motion: reduce)" srcset="docs/video/poster.png?v=wake32">
    <img src="docs/video/teaser.webp?v=wake32" width="1080" alt="Play the trailer for Vibe, Chapter 1 — The Launch">
  </picture>
</a>

**[Watch Chapter 1 — The Launch](https://holoduke.github.io/Vibe/video/?play=1&v=wake32)** · 3:23 · 1080p60 · [Open MP4](https://holoduke.github.io/Vibe/video/trailer.mp4?v=wake32)

[1:12 Island life][island] · [1:21 Tennis][tennis] · [1:33 Speedboat][boat] · [1:49 Mount Bruna][bruna] · [2:14 Bowling][bowling] · [2:18 Northbank Park][race] · [2:25 Crashes][crashes] · [2:40 Flight and launch][flight] · [3:13 After hours][club]

[island]: https://holoduke.github.io/Vibe/video/?play=1&v=wake32&t=72.5
[tennis]: https://holoduke.github.io/Vibe/video/?play=1&v=wake32&t=81.5
[boat]: https://holoduke.github.io/Vibe/video/?play=1&v=wake32&t=93
[bruna]: https://holoduke.github.io/Vibe/video/?play=1&v=wake32&t=109
[bowling]: https://holoduke.github.io/Vibe/video/?play=1&v=wake32&t=134
[race]: https://holoduke.github.io/Vibe/video/?play=1&v=wake32&t=138
[crashes]: https://holoduke.github.io/Vibe/video/?play=1&v=wake32&t=145
[flight]: https://holoduke.github.io/Vibe/video/?play=1&v=wake32&t=160.5
[club]: https://holoduke.github.io/Vibe/video/?play=1&v=wake32&t=193.5

## Play on Windows

You need **64-bit Windows** and a GPU with **Vulkan 1.3 or newer and hardware ray tracing**.

1. Open the [latest release](https://github.com/holoduke/Vibe/releases/latest) and download **both** ZIPs ending in `-windows-x64.zip` and `-people.zip`.
2. Extract both ZIPs into the same empty folder. Merge the two `Vibe` folders so that `Vibe.cmd`, `assets` and `build` sit together.
3. Run **`Vibe\Vibe.cmd`**. The first launch can take a few minutes. You can play while the terrain shaders finish compiling.

If you only see basic character models, check that the People pack extracted to `Vibe\assets\people_mh`.

You can extract two optional packs into the same folder. **Startup** speeds up the first launch, and **MotionBricks** adds character animations.

**Looking for Afterglow?** The bowling alley and nightclub in the trailer were [added to `main` after v0.32.2](https://github.com/holoduke/Vibe/compare/v0.32.2...main).

## Controls

| Default input | Action |
| --- | --- |
| WASD · Mouse | Move and look around |
| Space · Shift · Ctrl | Jump, sprint or crouch. In water, swim up, swim faster or dive. |
| E | Interact, enter a vehicle or get out |
| T | Switch between first and third person |
| M | Open the map |
| Esc | Open the menu, change key bindings or browse demos |
| Left click · Right click · R | Fire, aim or reload |
| Mouse wheel · 0 | Cycle weapons or holster the current weapon |
| V · H · F12 | Toggle free flight, return to the start or take a screenshot |

**Speedboats.** Head to the middle pontoon at Port Shoreside. Press E to board, use W/S for throttle and A/D to steer. Press C to switch between the helm and chase cameras.

**Parachuting.** Press E to leave the aircraft. In free fall, press E to open your parachute. Press E to release it, then E to redeploy if you have enough height. Steer with A/D and hold S to flare before landing.

**Multiplayer.** Use the same build on every PC for LAN play. See [LAN sessions and dedicated hosting](docs/systems/networking.md) for setup and the differences between a game host and a headless server.

## Gameplay clips

| [Into the breakers][surf-clip] | [Tennis at West Court][court-clip] |
| --- | --- |
| <a href="https://holoduke.github.io/Vibe/video/?demo=breakers&amp;play=1"><picture><source media="(prefers-reduced-motion: reduce)" srcset="docs/video/breakers.jpg"><img src="docs/video/breakers.webp" width="480" alt="Play the coastal surf clip"></picture></a> | <a href="https://holoduke.github.io/Vibe/video/?demo=tennis&amp;play=1"><picture><source media="(prefers-reduced-motion: reduce)" srcset="docs/video/tennis.jpg"><img src="docs/video/tennis.webp" width="480" alt="Play the tennis rally"></picture></a> |
| **[Northbank to the dirt track][cars-clip]** | **[Liftoff at dusk][launch-clip]** |
| <a href="https://holoduke.github.io/Vibe/video/?demo=cars&amp;play=1"><picture><source media="(prefers-reduced-motion: reduce)" srcset="docs/video/cars.jpg"><img src="docs/video/cars.webp" width="480" alt="Play the racing clip"></picture></a> | <a href="https://holoduke.github.io/Vibe/video/?demo=launch&amp;play=1"><picture><source media="(prefers-reduced-motion: reduce)" srcset="docs/video/launch.jpg"><img src="docs/video/launch.webp" width="480" alt="Play the rocket launch"></picture></a> |

[surf-clip]: https://holoduke.github.io/Vibe/video/?demo=breakers&play=1
[court-clip]: https://holoduke.github.io/Vibe/video/?demo=tennis&play=1
[cars-clip]: https://holoduke.github.io/Vibe/video/?demo=cars&play=1
[launch-clip]: https://holoduke.github.io/Vibe/video/?demo=launch&play=1

**[Browse all 32 clips](https://holoduke.github.io/Vibe/video/)** · [Screenshots](docs/screenshots/) · [In-game demos](docs/demo-mode.md)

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

## How Vibe is built

Gillis Haasnoot directs AI coding agents in plain language. The agents write engine code and generate game assets with scripts. For example, the [speedboat model](tools/harbor/make_speedboat.py) is built in Blender, while [the boat simulation](src/engine/speedboat.h) computes how the hull and propellers interact with the water.

| System | Where to start |
| --- | --- |
| Rendering | [Vulkan renderer](docs/systems/rendering.md), [ray-marched terrain](docs/systems/terrain.md) and [forest geometry](docs/systems/forest-micromaps.md) |
| World | [Water and vegetation](docs/systems/water-and-vegetation.md), [roads](docs/systems/roads.md) and [streamed locations](docs/systems/places.md) |
| People | [Motion matching](docs/systems/animation.md), [characters](docs/systems/characters.md) and [traffic and navigation](docs/systems/traffic-and-navigation.md) |
| Vehicles | [Vehicle dynamics](docs/vehicle_dynamics.md), [racing and flight](docs/systems/racing-and-flight.md) and [collisions](docs/systems/crashes.md) |

[Source tree](docs/systems/code-map.md) · [Architecture](docs/ARCHITECTURE.md) · [Performance](docs/systems/performance.md)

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
