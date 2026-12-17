# Vibe architecture

Start with the [code map](systems/code-map.md) for the source tree, common changes and conventions. Each system page collects the design decisions and measurements for that area. Dated notes describe the build at that time.

Check [area ownership](OWNERS.md) before coordinating changes in the shared checkout. When moving a file, update the code map and the affected system page together.

For frame dependencies, terrain acceleration, adaptive ray budgets and
performance comparisons, see [Renderer acceleration](renderer_acceleration.md).
The scheduling rules live in `src/engine/render_graph.h`, the cloud and canopy
rules in `render_budget.h`, and the terrain grids in `terrain_acceleration.h`.


## Systems

- 2026-12-17. Sea cliffs use six displaced headland walls. Run Blender with `-b --python tools/rocks/make_formations.py -- --set headlands` to rebuild the paired meshes and BC5 texture layers. `rock_cliffs.cpp` fits them to the streamed coastal height field. `rock_bake.cpp` inserts their layers directly after the mountain cliffs. `sea_cliffs.glsl` carries the mineral colours and wet zone across both terrain and rock meshes.

- 2026-12-17. `aircraft_types.h` maps the original four jet stands and three new trainer bays to persistent aircraft IDs. `tools/aircraft/make_trainer.py` exports the biplane, cockpit and propeller. `flight_model.cpp` uses static thrust and the propeller power limit. The aircraft audio stream renders the radial engine in `trainer_sound.h`.

- 2026-12-17. `water_overlay.glsl` shares the exact frame and distance decoder with renderer tests. `rocket_vent.h` feeds the under-nose bleed ports into the idle smoke volume after vehicle effects. Distant shots and busy grids use wind-driven GPU puffs.

- 2026-12-17. [Player interest and social cues](systems/networking.md#player-interest-and-social-cues)
  share the same selection code in the game and server load test. NPC visibility searches
  use an index along the widest player axis. The renderer filters completed uploads
  before locking the pending list. Plot finishes share one rule across mesh levels,
  and flora uses the same exposure and moisture weights on the CPU and GPU.

- [Code map](systems/code-map.md)
- [Build and release](systems/build-and-release.md)
- [Loading and streaming](systems/loading-and-streaming.md)
- [Performance](systems/performance.md)
- [Networking](systems/networking.md)
- [Rendering](systems/rendering.md)
- [Terrain](systems/terrain.md)
- [Water and vegetation](systems/water-and-vegetation.md)
- [Places](systems/places.md)
- [Roads](systems/roads.md)
- [Vehicles](systems/vehicles.md) including [live powertrain audio](systems/vehicles.md#live-powertrain-audio-2026-12-16)
- [Crashes](systems/crashes.md)
- [Racing and flight](systems/racing-and-flight.md)
- [Traffic and navigation](systems/traffic-and-navigation.md)
- [Characters](systems/characters.md)
- [Animation](systems/animation.md)
- [Gameplay](systems/gameplay.md)
- [Interface and editor](systems/interface-and-editor.md)
- [Story](systems/story.md)
