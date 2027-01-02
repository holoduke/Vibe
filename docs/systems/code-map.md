# Code map

[Architecture overview](../ARCHITECTURE.md)

## Shape of the project

```
src/main.cpp                 command line, log, creates the engine
src/game/                    gameplay that knows nothing about Vulkan: the castle's level, the player's movement,
                             collision, the weapon spread, packed meshes
src/anim/                    character animation library (no Vulkan): docs/animation/guide.md
src/npc/                     people and traffic that live their own life (no engine types): npc.h is the door;
                             npc_impl.h says which npc_*.cpp holds what; commute, medic, security, taxi, works,
                             quarry, the brain (levels of simulation), the vehicle space, the traffic centre
src/nav/                     navigation: navmesh tiles (Recast & Detour), moving obstacles, cover, its own thread
                             answering paths - nav_world.h is the door; "Navigation" below (no engine types)
src/server/                  the world decided in one place, replication by distance (no engine types): server.h
src/engine/                  engine modules that are NOT the VulkanEngine class: terrain and its CPU twins, roads
                             (highway.cpp), places as data (world_places, place_package, site_store, sector, region_tile; every file by name: resource; far stand-ins: far_model), physics
                             (physics_world.cpp - its plain structs that other headers name: physics_types.h -, cage_car, tyre_brush, flight_model), sound (audio.cpp, world_sound,
                             sound_*.h, *_synth.h), textures and packs, jobs.h, frame_jobs.h, log.h
  net/                         LAN: discovery, snapshots, what is replicated (net_state.h; a player's state alone: player_state.h)
  voxel/                       the voxel tower's world
src/engine/vk_engine.h       the one big class: what the engine itself holds and does, and the doorway to its systems
src/engine/systems.h         how a system is made ("Systems" below); code_hot.h, shader_hot.h: changes taken in while the game runs
src/engine/vk_engine.cpp     init(), run() (the frame loop), shutdown()
src/engine/vk_engine/        the class's methods, one subject per file, in folders by subject (next section);
                             headers shared between those files lie at its top (internal.h, scene_ubo.h, ...)
  systems/*.h                  THE PARTS OF THE GAME, one header each: their functions and variables ("Systems" below)
  state/*.h                    private state of the subsystems, one header each ("Private state" below)
shaders/                     GLSL 4.60, flat; a file's first word is its family ("Shaders" below);
                             *.glsl = includes, compiled into the others
assets/<area>/               what the game reads at run time, one folder a place / kind of thing
tools/<area>/make_*.py       the Blender script that writes assets/<area>/*.mesh (one folder a model)
tools/dev/                   the working tools: bld.sh (build), run.sh (a test picture), lan_pair.sh (host + client),
                             hooks.pl (docs/HOOKS.md), AGENT_RULES.md (read first)
tools/perf/                  views.sh (the fixed views + pass times), bench.sh, pgo.sh, sweep_table.pl
tools/release/, deploy/      stage.sh (a release's folder and zip), second_pc.sh (the test machine)
tools/anim/, texpack/, mesh/, server/   the cook, the packers, the stand-alone server (built by CMake)
tools/split_shader.pl, split_cpp.pl     cut a grown file (line ranges -> files)
tests/                       unit tests (Catch2), one test_<subject>.cpp a subject; tests/anim/ for src/anim
docs/                        this file, HOOKS.md, design notes per subject (animation/, network/, perf/), screenshots
build/trshot/                NOT tracked: the work folder of test runs (locks, cfgs, pictures, logs)
```

Everything is in `namespace vibe`. Runtime files live in the project root:
`vibe_settings.cfg` (all settings + player pose, restored at start),
`vibe.log`, `screenshots/` (F12).

## `src/engine/vk_engine/` by folder (since 2026-12-04)

A file's name is unique within `vk_engine/` (but for `rock_formations.h`, also in `state/`; not in the whole tree: `game/level.cpp` and `server/level.cpp`, `engine/car_damage.cpp`
and `vk_engine/car_damage.cpp`, `quarry`, `race_track`, `works.h` ... have twins), so the rest of this document names most files without their folder: find one
with a search for its name. Includes do not change with a move: the headers stay at the top of `vk_engine/` and in
`state/`, and every include is written from `src/` (`"engine/vk_engine/internal.h"`).

| Folder | What is in it |
|---|---|
| `core/` | Vulkan set-up, pipelines, descriptors and the scene block, helpers, settings, the quality rows, the game half of the loop, screenshots, memory and primitive counts, texture streaming's GPU side |
| `render/` | the frame's order and every pass that is not one subject's own: world draw, ray tracing structures, deferred lighting, the GI caches, denoisers, upscalers, post, sky / clouds / fog, weather, sun shadows, lights, glass, decals, the batched mesh parts, impostors of parts, people's occlusion and skin |
| `terrain/` | the ground's textures, bake, patches, editing, craters, regions (height tiles), what lies and moves on the ground (ground_fx, grass trail, wind, blast dirt) |
| `water/` | the water's simulation and solver, the sea grid, spray, wet shores, the water pass, what the water mirrors (`water_mirror`: the last picture, the land beyond it from `terrain/land_map.cpp`), the stream |
| `nature/` | trees and bushes, their impostors and streaming, the editor's zones, GPU-placed plants and stones, the rock kits, Bruna's rockfalls |
| `places/` | the hand-made and data-driven places and what stands in them: castle, props, doors, sites, the planet's charts, residential, works depot, the highway's fields, furniture, bridges, signals, gates, the voxel tower, landmarks and the power lines (what the city's own places do: `levels/city/code/`) |
| `vehicles/` | aircraft to fly, the patrol jets, the anti-aircraft vehicles. The cars since 2026-12-26 (cut out of `jeep.cpp`, 9000 lines, which keeps the driving itself: getting in and `jeep_tick`): `car_models` (reading them, where they stand at the start), `car_stream` (geometry coming and going, miniatures), `car_ground` (the ground under a car), `car_view` (drawn pose, camera, dials), `car_lights_fx` (lamps, tyre marks, dust, snow), `car_audio` (engines, tyres, sirens), `car_net`, `car_seats`, `car_colliders`, `car_taking` (getting into any car), `traffic_cars` (the traffic's cars), `car_crash` (cars striking cars), `police_cars`; what they share: `car_shared.h`, for those files only. The other `car_*.cpp` (damage, shots, lamps, entry) are still at the top of `vk_engine/` |
| `people/` | the engine's side of the NPC systems (medics, security, taxiing aircraft, road works, the vehicle space), blows on NPCs, sharks, ragdolls. `npc_world.cpp` follows when its work is committed |
| `player/` | the gun and its projectiles, the third-person camera, the flashlight. `player_body.cpp` and `fx.cpp` follow |
| `net/` | the game's side of LAN play and of the server module, the network audit |
| `ui/` | fonts and set-up, the HUD, the in-game HUD, the pause menu |
| (top) | shared headers; and until their work is committed: the cars, smoke and particles (`car_smoke.cpp`, `smoke_volume.cpp`, `gpu_particles_gpu.cpp`), `sound_env.cpp`, the loader (`loader_early.cpp`, `loader_screen.cpp`), `game_loop_test.cpp`, `npc_world.cpp`, `player_body.cpp`, `fx.cpp` |

A new file goes into the folder of its subject and into `CMakeLists.txt` with that path; a new folder gets a row here.

## `src/engine/vk_engine/` by topic

| Topic | Files |
|---|---|
| Frame: order of passes, submit, present | `frame.cpp`, `frame_upload.cpp` |
| Drawing the world (depth pre-pass + colour pass) | `world_render.cpp` |
| Vulkan setup, pipelines, descriptors, scene UBO | `setup.cpp`, `pipelines_setup.cpp`, `descriptors.cpp`, `helpers.cpp` |
| Ray-tracing buffers, terrain refits and static geometry | `rt_setup.cpp` |
| Per-frame ray-tracing scene, instance masks and capacity | `rt.cpp`, `tlas_parts.h` |
| What all streamers share: the way ahead, the frame's budget, the room left on the card | `engine/stream_director.h` (tests `[director]`), begun each frame in `vk_engine.cpp` |
| A place's model in blocks and tiers of detail, on disk | `engine/chunk_store.h/.cpp` (tests `[chunks]`), `places/package_stream.cpp` `pkg_tiers_tick`, `highway_furniture.cpp` (the roadside), `state/tier_pool.h` + `places/tier_pool.cpp` (the aircraft), `state/chunk_view.h` (which tier at which distance) |
| When a car kind's geometry is on the card, and in which version | `engine/vehicle_stream_rule.h` (tests `[vehicle_stream]`), `vehicles/car_stream.cpp` "THE CAR KINDS' GEOMETRY STREAMS", `engine/mesh_lod.h far_version` |
| Compacted ray-tracing structures of the mesh parts (a number per structure, a table to its copy) | `part_blas.cpp`, `../state/part_blas.h`, rule `engine/part_blas_rule.h` (tests `[part_blas]`) |
| Mesh visibility, shared geometry uploads and retirement | `mesh_part_cull.cpp`, `../state/mesh_part_cull.h` |
| Deferred lighting, GI caches, denoise | `deferred_lighting.cpp`, `radiance_cache.cpp`, `restir.cpp`, `svgf.cpp`, `rr_guides.cpp`; reflections in a pass of their own: `refl_trace.cpp` (`refl_list.comp`, `refl_trace.comp`), their filter without Ray Reconstruction `refl_denoise.cpp` |
| Upscaling / frame generation | `dlss.cpp`, `fsr2.cpp`, `fsr3.cpp`, `taa.cpp` |
| Post: bloom, exposure, compose | `bloom.cpp`, `post.cpp`; metering, AgX look, local tone mapping, glare, motion blur, depth of field, colour-blind view, smoke from the fog volume, tracks in snow: `post_fx.cpp` ("Post effects" below) |
| Sky, clouds, froxel fog (incl. lake mist) | `atmosphere.cpp` |
| Day / night, weather, rain, lightning | `environment.cpp`; what weather comes next: `engine/weather_forecast.h`; the planet's own weather, storms and what is felt where: `shaders/planet_weather.glsl` + `engine/planet_weather.h`, drawn by `shaders/clouds_orbit.glsl` |
| Sun shadows (16-bit depth maps: `engine/shadow_map_format.h`, tests `[shadow][format]`) | `sun_shadow.cpp`, `sun_horizon.cpp`, `clutter_shadow.cpp`, `terrain_shadow_bake.cpp`, `ground_sun.cpp` (far ground, cached), `far_object_shadow.cpp` (still objects' shadows past 620 m, in the tree grid's third square: `engine/tree_shadow.h`, `shaders/far_object_shadow.comp`, `tree_shadow.glsl`) |
| Terrain | `terrain_textures.cpp` (GPU textures, CLOD), `state/height_maps.h` + `height_maps.cpp` (how much of the two height maps is on the card), `terrain_edit.cpp` (sculpt, grass mask), `craters.cpp`, `engine/terrain_baseline.h` (the ground before an edit, kept only for tiles that were edited) |
| Trees and bushes (GPU culled) | `vegetation.cpp` |
| What lies wholly under the ground is not kept (tests `[buried]`) | `engine/buried.h`; counted by `places/buried.cpp` (`VIBE_LOG_BURIED=1`): performance.md, "nothing that lies wholly under the ground" |
| Stones on rocky ground (the stone carpet, GPU-placed round the eye) | rules + meshes `engine/stone_carpet.h` (tests `[stone_carpet]`), `shaders/stone_carpet.glsl`, `tuft_place.comp carpet_place`, `plant_gpu.cpp` kind 13 (species 37..44); drawn by `scatter.vert/.frag` part 40 ("round 7: the stone carpet"); the ground's fine heights they stand on: `terrain/fine_ground.cpp`; the shapes and photographs from scans: `tools/rocks/make_stones.py`, `engine/stone_shapes.inl`, `shaders/stone_scan.glsl` |
| Far trees as baked cards (octahedral impostors with depth, 64 views per tree type, baked at start-up) | `veg_impostor.cpp` (bake), `veg_leaf.glsl` `veg_imp_sample` (lookup), `veg_imp_cut` + `veg_draw.glsl` `veg_share` (taking over from the mesh), setting `tree_impostor_px` |
| World editor (item bar, painting, replant) | `veg_zones.cpp` (a developer's only since 2026-12-07: `dev_editor` / `VIBE_EDITOR=1`, "The world editor hidden" below) |
| Castle meshes, props, doors, lanterns, flags | `castle_mesh.cpp`, `props.cpp`, `world.cpp`, `world_textures.cpp` |
| **What the city does itself**: the race, the storyline, the bus station's boards, the recovery yard, the metal box, the hotel tower, the cargo ship, yachts, balloons and kites, the airfield, the power station with the quarry and the jukebox, the party centre, the space base, the beach bar's evening, the spotters' caravan, where its main roads run (`city_roads.cpp`; `engine/highway_net.h`) | `levels/city/code/` (`city.dll`; places.md "The level"). What the engine asks of each: `systems/<part>.h` |
| Another world from the menu (the city, the planet alone, another folder of `levels/`), the saves each keeps | `engine/level_swap.h`, `level_swap.cpp` (tests `[level_swap]`), the rows: `ui/ui_pause.cpp`; the library a level brings: `engine/level_code.h` |
| Launch site, rocket, its flight (orbit and back), launch button | `levels/city/code/rocket.cpp`, `engine/rocket_sim.cpp` (the flight, no engine dependencies), models: `tools/rocket/make_rocket.py` |
| Combat: gun, projectiles, airstrike, jets, AA | `combat.cpp`, `aa.cpp`, `fx.cpp`; the patrol aircraft (model, AI, break-up, fly-by sound): `spacejets.cpp` |
| Player body (soldier, hands on the gun) | `player_body.cpp`, `flashlight.cpp` |
| Character animation: skeleton + clips (ozz), motion matching, jumps, inertialisation, warps, foot / hand IK, weapon layers, levels of detail | `src/anim/` (library, tested by `tests/anim/`); asset `assets/character/soldier.qanim` cooked by `vibe_animcook` (`tools/anim/cook_main.cpp`); docs in `docs/animation/`; are every body's bones where its mesh is (overlay sheets, joint vs cross-section, hinges, seats): `vibe_skelaudit` (`tools/anim/skel_audit_main.cpp`) |
| MotionBricks for the player (NVIDIA's in-between motion model on the player's own MetaHuman body, motion matching under it as the fallback) | `src/anim/mbricks_planner.{h,cpp}` (the buffer, targets, worker), `mbricks_model.{h,cpp}` (motion-bricks.cpp's C API), `mbricks_table.{h,cpp}` + `mbricks_table_data.inc` (the fixed SOMA <-> canonical table), `mbricks_hook.{h,cpp}` (CharacterAnimationInput::base_override); engine glue `vk_engine/player/mbricks_player.{h,cpp}`; the body on a seat for every player, with or without the model: `vk_engine/player/seat_body.{h,cpp}` (tests `[seatbody]`) (hooks VIBE_NO_MBRICKS, VIBE_LOG_MBRICKS, VIBE_TEST_MBRICKS, VIBE_MBRICKS_THREADS); step 2 (2026-12-11): the landing asked for before touchdown, the vault's two keys, targets on the ground under them (stairs, slopes) - `Planner::request_landing`, `request_vault_key`, `ground_at`; every call puts the model's floor (y 0) under its context: `Planner::floor_at` (2026-12-11 check: without it the body tumbled down long flights); the VAULT itself `game/vault.h` (pure: when, the path; `Player::vault`, game/player.cpp; tests `[vault]`; VIBE_NO_VAULT; VIBE_LOG_VAULT: why one did not begin); the vault and hard-landing target clips `assets/character/mbricks_targets.qanim` (vibe_animcook with "-" as the 100STYLE dir); hooks VIBE_TEST_MBRICKS2 (scene `check` with VIBE_TEST_REALTIME=1: on the wall clock, for screen-recorded videos), VIBE_LOG_MBRICKS_HIPS; the runtime fetched by CMake (`third_party/motionbricks_cpp/README.md`: pins, licences); weights `assets/mbricks/` (git-ignored, `tools/anim/mbricks_weights.sh`, shipped by `tools/release/stage.sh`); table measured by `tools/anim/mbricks_table.py`; 2026-12-11 ("walks like a drunk", agent "mbfix"): WHICH MOVES ARE THE MODEL'S is one table, `src/anim/mbricks_policy.h` `kPolicy` (classifier + 0.6 s gate; settings `player_mbricks` 0 off / 1 selective, the default: vault, landing, stairs and steep slopes, walking up to a seat and sitting / 2 every move on foot) - plain walking, running, strafing, turning are motion matching's (on LaFAN1); target windows also from `lafan_*`, not `kTagArmed` (measured steadier: section 6d); a late call is crossfaded in (`Planner::splice`, `kXfade`), a hand-over keeps sampling the buffer while the weight goes out; test scene VIBE_TEST_MBRICKS2=<f>,walk; tests `[mbricks]`; docs `docs/animation/motionbricks.md` |
| The animation lab: the real game on a floor of its own (grid, ramps, stairs, dummies) for the player's walk, run, turns, strafe, aim and shoot - by hand or scripted, with live gait numbers, a CSV and picture strips | `vk_engine/player/animlab.{h,cpp}` (`--animlab`, VIBE_ANIMLAB); pure parts `game/animlab_layout.h`, `game/animlab_script.h`, `anim/gait_metrics.h` (tests `[animlab]`); `tools/anim/animlab.sh`; docs `docs/animation/animlab.md` |
| LAN multiplayer: discovery, host election, snapshots, interpolation | `src/engine/net/net.h`, `net.cpp` (ENet; no engine types); what is replicated, its wire form, buffering, events: `net_state.h`; what a player's body is driven by, own or another's - the hips' turn, the aim, the animator's input (2026-12-13): `src/engine/body_drive.h`; a state <-> that Drive and a remote player's animator input: `net_anim.h` (`drive_to_state`, `drive_from_state`, `remote_body_input`; the NPC world's people: `remote_animation_input`) |
| The server module: the world decided in one place (lights, booms, sharks, the vehicle space; steps the NPC systems), replication by distance to each client (2026-12-13: in bits, by motion, at a rate per client - "LAN: what each player is told"; `engine/net/car_interest.h`, `block_delta.h`), the client's replica | `src/server/` (no engine types; `server.h` says what it is), the game's side `server_world.cpp`; `VIBE_LOG_NET`: `net_audit.cpp`; alone: `tools/server/server_main.cpp` (`vibe_server`); the level in a file for it: `server/level.h`, `levels/city/world/home.server.level` |
| The brain: every NPC agent's level of simulation (FULL / MEDIUM / FAR, asleep sites), who is stepped when; what the NPC systems cost | `src/npc/brain.h` (the rules at its top), `brain.cpp`; in the world: `npc.cpp` "THE BRAIN", `cruise_far`, `show`; the commuters: `commute.cpp` `brain_place`, `far_drive`; the meter: `npc/cost.h` (`VIBE_LOG_NPC_COST`); the road's table: `npc/road_table.h`; tests `tests/test_npc_brain.cpp` |
| Multiplayer game side: other players (avatars), their shots, hits, health, HUD | `multiplayer.cpp` |
| A killed player falls as a physics ragdoll | `ragdoll.cpp`, `physics_world.cpp` (`add_ragdoll`) |
| What a blow does to a body: a bullet's momentum, a car that strikes somebody, a blast that throws | maths: `src/npc/hit_physics.h` (tests `[hit]`); who struck whom: `car_hits.cpp`; the guard's strike: `npc/vehicle_space.h` STRUCK; the body: `ragdoll.cpp` `corpse_spawn` ("Hit physics" below) |
| In-game HUD (health, cash, the weapon bar, the air strike's state, frame rate); fonts are loaded in `ui_setup.cpp`; the ONE look of every HUD drawer (colours, panel, text shadow, key prompt, message line) | `ui_gamehud.cpp`; `ui/hud_style.h` (section "The HUD's look (2026-12-07)") |
| The pause menu (Resume, Restart, Location, Settings, Quit): pages and keys; the picture, restart, travel to a spot; the level's spots | `src/game/menu_nav.h`, `src/game/travel_spots.h` (tests `[menu]`); `ui_pause.cpp`; `levels/city/world/home.travel`; the settings window itself: `ui_menu.cpp` |
| Aim assist on the controller (friction, pull, snap, bend; who is a target, line of sight) | rules: `src/game/aim_assist.h` (tests `[aimassist]`); `vk_engine/player/aim_assist.cpp` |
| Water effects (splashes, ripples) | `water_fx.cpp` |
| GPU particles: smoke, dust, sparks, debris, exhaust, flames, fires that burn on | emit: `engine/gpu_particles.h` (`gpup::emit`, `add_fire`); passes and draw: `gpu_particles_gpu.cpp`, `shaders/gpu_particles.*` ("GPU particles" below) |
| Pebbles off the wheels on loose ground: thrown, carried round in the wheel arch, bouncing and rolling to rest; their sound | the maths: `engine/pebbles.h` (tests `[pebbles]`); engine side: `vk_engine/vehicles/pebbles.cpp` (state `state/pebbles.h`), `shaders/pebbles.vert/.frag`; sounds `engine/pebble_synth.h` ("Pebbles off the wheels" at the end) |
| Car smoke: exhaust by engine events, tyre smoke by slip energy, the boost's afterfire; a race car's flames out of its own pipes (`race_flames`, 2026-12-29); a burning car's flames (burning gas in the smoke volume, `KFlame`, 2026-12-07) | rules: `engine/car_smoke.h`; engine side: `vk_engine/car_smoke.cpp`; the baked flipbook (`tools/smoke/make_flipbook.py` -> `assets/smoke/`) and the smoke volume (every car's tyre smoke as a simulated, ray-marched volume: three nested grids): `engine/smoke_volume.h`, `vk_engine/smoke_volume.cpp`, `shaders/smoke_fluid.comp`, `smoke_march.frag` ("Car smoke" below, five rounds; judge it with `VIBE_TEST_KEYS`, the player's own keys) |
| Blood that flows and pools on the ground | the flow: `engine/blood_fluid.h`; store, floor, draw: `vk_engine/render/blood_fluid_gpu.cpp`, `shaders/blood_fluid.*` ("Blood flows" below) |
| UI | `ui_setup.cpp`, `ui_textures.cpp` (new letters into the font atlas without a wait), `ui_hud.cpp` (HUD, crosshair), `ui_menu.cpp` (pause menu) |
| The minimap and the full map (M): the picture baked from the world, roads, points of interest, waypoint | rules `game/world_map.h` (tests `[map]`); `vk_engine/ui/ui_map.cpp` ("The map" below) |
| Settings: load / save / presets / types | `settings.cpp`, `settings_types.h` |
| Loading screen, screenshots | `loader_screen.cpp`, `loader_early.cpp` (its own thread), `engine/load_progress.h`, `screenshot.cpp` |
| Meshes kept small in RAM (cars, rocks), who holds the RAM | `engine/packed_mesh.h` (lossless, unpacked when used), `engine/big_alloc_log.cpp` (`VIBE_LOG_RAM_OWNERS`) |
| Movie recorder (F6 record / continue, F7 pause / save -> `videos/*.mp4`) | `engine/video_rec.h` + `engine/video_rec.cpp` (readback ring, writer thread, ffmpeg child); the rules in `engine/video_rec_logic.h` (tests `[video_rec]`); the copy in `render/frame.cpp record_compose_and_ui`. "Movie recorder" below |
| Voxel tower | `voxel.cpp`, `systems/voxel.h`, `../voxel/` |
| The planet's charts (which flat coordinates the engine is in, entering another, going home) | `places/charts.cpp`, `systems/charts.h`; the arithmetic `engine/globe.h` |
| The town's buses and stops as drawn | `vehicles/town_bus.cpp`; who drives them: `npc/npc_bus*.cpp` |
| What a place's kit is made of (its groups' colours, textures, tiles, glow, by name) | `place_materials.h`, `places/place_materials.cpp` |

## Shaders

| Shader | What it draws | Its includes |
|---|---|---|
| `people.frag` (+ `cube_skin.vert`) | whole, living people of the cast: `people` near, `people_far` small on the screen; the rest of the skinned bodies by `cube_gbuf_skin` |
| `cube.frag` (+ `cube.vert`) | every mesh: castle walls, towers, props, trees, mesh terrain. Built once for each kind of draw, so that none holds what only another needs: `cube_gbuf` (G-buffer, objects: `VIBE_OBJECT_ONLY`), `cube_gbuf_batch` (the same, its record read in place from the part list: `part_batch.glsl`; all but rock: `VIBE_ROCK_ELSEWHERE`), `cube_gbuf_rock_batch` (the rock of that list: `VIBE_ROCK_ONLY`), `cube_gbuf_skin` (people and sharks: `VIBE_SKIN_ONLY`), `cube_gbuf_terrain`, `veg_*_gbuf` (plants: `VIBE_VEG_ONLY`), and the forward one | `cube_surface_helpers.glsl`, `cube_noise_rays.glsl`, `cube_wall_relief.glsl`, `cube_main_terrain.glsl`, `cube_main_surfaces.glsl`, `cube_main_forward_lighting.glsl` |
| `terrain_raymarch.frag` | the raymarched ground AND the water (built twice, `VIBE_WATER`) | `terrain_rm_noise_road.glsl`, `terrain_rm_pebbles.glsl`, `terrain_rm_heightfield.glsl`, `terrain_rm_shading_helpers.glsl`, `terrain_rm_ground_relief.glsl` (+ `ground_relief_cells.glsl`, shared with `tuft_place.comp`), `terrain_rm_water.glsl` |
| `deferred_lighting.frag` | sun, shadows, AO, GI for everything in the G-buffer (the flat ambient only where light gets in: "A closed room is dark"); its `DL_PASSTHRU` variant `deferred_lighting_pass.frag` draws first: the sky and pre-lit pixels, and the mask the lighting is depth-tested against | |
| `grass_raymarch.frag` | the lawn (raymarched blades) | `grass_blades.glsl` |
| `scatter.vert/.frag` | small plants, flowers, water lilies; built twice more, as `scatter_blades` (grass, heath) and `scatter_stones` (loose stones) | `rock_sdf.glsl` |
| `veg_cull.comp` | tree culling + LOD on the GPU | |
| `froxel_fog.comp` | volumetric fog, lake mist | |
| `compose.frag` | sky fill, fog apply, tonemap, final image; `compose_plain.frag` is the same for most frames (`performance.md`, "The last pass as a plain picture") | |
| `compose_planet.glsl`, `planet_relief.glsl` | the planet past the real landscape: its land, rivers and sea from 10 km up to orbit (home's mountains on it: `src/engine/home_mountains.h`; map: `assets/planet/relief.png`, made by `tools/planet/`) | |
| `climate.glsl`, `climate_read.glsl`, `dry_ground.glsl` | how dry the country is, the dunes and red rock of the deserts, the ground's colour from green land to desert (the game's side: `src/engine/climate.cpp`; terrain.md, "Deserts and dry country") | |
| `scene_ubo.glsl` | the scene uniform block shared by all | |
| `corner_hash.glsl` | the hashes of a noise cell's corners, all at once: what every value noise is made of (build-and-release.md, "Shader size") | |
| `value_noise.glsl` | bilinear value noise (`tnoise`), for `cube.frag` and `veg.vert` | |

**Shaders by family.** The folder is flat on purpose (the build's glob, the hot reload, `#include` and the start-up
stamp check all take a file by its bare name); the first word of a name is its family, and a family's shared code is
its `.glsl` files. 212 files, 86 of them includes. The large families: `terrain_rm_*` (14: the ray-marched ground and
water, pieces of `terrain_raymarch.frag`), `water_*` (13: waves, surf, solver, grid, particles), `ssdm_*` (12: screen
space displacement), `cube_*` (11: every mesh), `terrain_*` (9), `veg_*`, `part_*`, `ground_*`, `grass_*`,
`gpu_particles*`, `gpu_decal_*` (6 each), `smoke_*`, `glass_*` (5), `rock_*` (4), `road_*` (6 includes). Shared by
all: `scene_ubo.glsl` (the scene block), `depth_conv.glsl` (reversed depth), `world_map.glsl` (the world's formula),
`light_list.glsl`, `irradiance_cache.glsl`, `tonemap.glsl`. A new shader takes its family's first word.

`*_main_*.glsl` files are pieces of one `main()` included in place: they share
its local variables and are not self-contained.

## "I want to change ..." -> open this

| Change | File(s) |
|---|---|
| Castle layout, wall sizes, stairs, tower colliders | `src/game/level.cpp` |
| The chapel (shape) | `tools/church/make_church.py` (run in Blender, writes `levels/city/church/church.mesh`); its materials + colliders: `append_church` in `level.cpp`; its site + ground pad: `world.cpp` (search `[church]`) |
| Stone relief on straight walls (depth, corners, edges) | `shaders/cube_wall_relief.glsl` (helpers), `shaders/cube_main_surfaces.glsl` (the march); which faces count as open: `compute_brush_face_masks` in `world_render.cpp` |
| Round towers' stonework | `shaders/cube_main_surfaces.glsl` (static-mesh branch) |
| Boulders and rock formations: which pieces, how they are made | `tools/rocks/scan_boulders.py` `KIT`, `make_scan_cliffs.py`; names and numbers in `engine/cliff_assets.h`; the file's reader `engine/rock_kit_file.h` |
| Grass, creepers and ferns that hang over the rock | the rule (where, which way, how long): `engine/rock_plants.h` / `.cpp` (tests `[rock_plants]`); brought round the camera: `nature/rock_plants.cpp`; shapes: `scatter_rock_meshes.inl`; bent over the edge: `shaders/rock_plants.glsl` (water-and-vegetation.md, "Plants that hang over the rock") |
| How rock meets the ground (soil, moss, stones and grass at its foot) | `shaders/ground_paste.glsl`, `cube.frag`; the ring of stones and long grass: `rock_formations_gpu.cpp rockf_tops_poll`, `tuft_place.comp` |
| Tree look (crown shading, leaf cards) | `shaders/cube.frag` (foliage block after the includes); tree shapes: `world_props_meshes.inl`; where trees stand: `world_props.cpp` |
| The leaves of trees and shrubs | `tools/foliage/make_leaf_sprays.py` -> cells 0 - 4, 6, 7, 10, 12 of `assets/foliage/leaf_atlas*.png`; the air between the boughs `shaders/veg_void.glsl`; many small sprays on one enlarged card `veg.vert` `sprays`; the sheets' smaller levels `tex_format.h` `Cover` (water-and-vegetation.md, "Leaves instead of blobs") |
| A flower / plant / water lily shape | `scatter_plant_meshes.inl`; its colours: `shaders/scatter.frag`; where it grows: `scatter.cpp` |
| Hollows and crests: what grows in a gully and what on a ridge, how green the ground is, where old snow lies, where loose rock gathers and a crest is bare | the numbers (`make`, `loose`): `engine/land_lie.h` (tests `[landlie]`); its picture 8 km each way: `vk_engine/terrain/land_map.cpp`, `shaders/land_map.glsl` (there too: the land's heights every 4, 16 and 64 m, for the water's mirror, the hills' own shadow and the search for the ground from the air); water-and-vegetation.md "The lie of the land" has the table of what uses it |
| Wild flowers, ferns, shrubs over the whole procedural world (the plant communities: coast, meadow, wet, woodland floor, hill heath, alpine, rare patches) | the rule: `shaders/flora_community.glsl` = `engine/flora_community.h` (KEEP IN STEP; tests `[flora]`); placed by `shaders/tuft_place.comp flora_place` (plant_gpu.cpp kind 14, the flora grid); its own plants (sea thrift, gorse, cushion, bramble): `scatter_flora_meshes.inl`; "The wild flora" below |
| Ground colour, pebbles, puddles, shore | `shaders/terrain_rm_shading_helpers.glsl`, `terrain_rm_pebbles.glsl`, tail of `terrain_raymarch.frag` |
| Water surface, foam, lake bed | `shaders/terrain_rm_water.glsl` + `terrain_rm_main_water.glsl` (the water part of main()) |
| Lawn grass | `shaders/grass_raymarch.frag` |
| Ground beside roads and between buildings (short turf, no mud, stones or heather), a road's verge | the rule: `engine/kept_ground.h` (tests `[kept]`); packed by `veg_stream.cpp`, read by `shaders/near_ground.glsl` (`near_kept`, `near_verge`); drawn in `terrain_rm_main_ground.glsl` / `_light.glsl` (`g_rm_tidy`, `hw_*`); terrain.md "Kept ground" |
| Plants with photographed leaves and flowers | `tools/foliage/make_plant_cards.py` -> `assets/foliage/plant_cards.png`, `engine/plant_cards.h`, `shaders/plant_cards_cut.glsl`; the shapes: `scatter_photo_meshes.inl` |
| No grass on a boardwalk, deck, pier, platform (a footprint) | `engine/ground_cover.h` (the rule and the registry); a model declares with a `deck` line in its `.col` (`tools/beach/beach_lib.py DECK`), a site with one in its `.site`; "No grass on a boardwalk" below |
| Fog / mist | `shaders/froxel_fog.comp`, `atmosphere.cpp` |
| Rain on the lens, heat shimmer, the moon's disc | `shaders/lens_fx.comp`, `lens_fx.cpp`, `compose.frag` (`atmo_moon`) |
| Weather, rain, thunder timing | `environment.cpp`; lightning bolt drawing: `ui_hud.cpp` |
| A new setting | `settings_types.h` (field + default), `settings.cpp` (`f("name", ...)` line + clamp), `ui_menu.cpp` (slider). The defaults are the owner's own `vibe_settings.cfg` as of 2026-11-27 (188 values copied, plus the graphics-quality row levels) and again of 2026-12-07 ("The defaults of a new installation" below; `VIBE_DUMP_DEFAULTS=<file>` writes them), except the session's state (player pose, time of day, the sun's angle, the weather preset, the terrain brush) and what belongs to the machine (render scale, upscaler, DLSS / frame generation, HDR, the render-resolution row) |
| A HUD element | `ui_hud.cpp`; it asks `hud_set()` whether this view shows it (`vk_engine/hud_mode.h`: one mode a frame - on foot, driving, riding, rocket view, full screen - picked in `hud_mode()`, `ui_hud.cpp`; each mode's set of panels in `hud_set_for`). Driving: no weapon panel / bay / crosshair; riding beside the driver keeps them (a passenger may shoot); rocket camera: the rocket's HUD alone, no own body or weapon. A new view adds a mode and its line. `VIBE_TEST_HUD_MODE=<0..4>` forces one |
| Editor items | `veg_zones.cpp` (`kItems`) |
| Gun, bullets, fire rate (laser and rifle) | `combat.cpp`; bolt glow: `fx.cpp`; gun models and where they sit: `props.cpp` `init_viewmodel` |
| Weapon spread: how accurate a shot is from the hip / aimed / in a held burst / moving, and how far the crosshair opens | Model and one table of numbers per weapon: `src/game/aim_spread.h` (`kRifleSpread`, `kLaserSpread`). `combat.cpp` `spread_tick` (each frame: the cone's angle, the cooling) and `spread_shot_dir` (the local player's shot, anywhere in the cone's disc; the shooter decides the direction and sends it as before, so nothing changed on the network). The crosshair's arms stand apart by that angle: `ui_hud.cpp`. `VIBE_LOG_SPREAD=1` logs the angle at every shot and, at the start, the model's figures for a few set bursts; `VIBE_TEST_AIM=1` holds the aim |
| The soldier's meshes: body without head, head with helmet, three levels of detail each | built by `tools/character/make_soldier.py`, exported by `tools/character/export_fp.py` into `assets/character/soldier_fp*.qchar`, `soldier_head*.qchar`, `soldier_atlas.jpg`; loaded and chosen in `player_body.cpp` (`load_skin_mesh`, `body_mesh_lod`) |
| The soldiers' shadows | Ray traced for the nearest six: `vk_engine/render/body_rt.cpp` (`record_body_rt`, called from `rebuild_tlas`), `shaders/skin_rt.comp`; the guns they hold: `render/gun_rt.cpp`. On the ground for all: `clutter_shadow.cpp` (`draw_skinned_shadows`), `shaders/skin_shadow.vert` |
| Order of a frame's first steps (camera, poses, TLAS) | `frame.cpp`: `pose_characters_for_frame` runs before `submit_tlas_build` because the TLAS build skins the soldiers' ray-tracing copies |
| What the animator is told about the local player; the bone palette; the animation debug overlay | `player_body.cpp`; the skinning itself: `shaders/cube_skin.vert` (pipelines in `pipelines_setup.cpp`, palette buffer = scene set binding 33 in `descriptors.cpp`) |
| How people stand: the postures, each hand on what it lies on, the change from one to the next, who takes which; a phone in the hand | `assets/character/stances.txt`, `src/anim/stance.{h,cpp}`, `src/anim/stance_layer.{h,cpp}`, `src/npc/stand_pick.h`, `vk_engine/people/stances.cpp`, `src/anim/phone_grip.h`, `vk_engine/people/phone_prop.h`; `docs/animation/standing.md`; tests `[stance]`, `[phone]` |
| A face besides its expression: left and right, habits, lips that speak; blinks; moods; the eye | `src/engine/face_person.h`, `src/engine/face_morph_data.cpp` (`emotion_weights`), `vk_engine/people/face_morph.cpp`; who chats and when: `src/npc/face_life.h`; blinks: `src/anim/character_animator.cpp`; the eye: `shaders/people.glsl` (`people_mh_eye`) |
| Light on people | `shaders/deferred_lighting.frag` ("A FACE IN THE SHADE", the bounce with `person`) |
| What idle hands do: a cuff, an elbow, hands together; counting on fingers, rubbed palms | `src/npc/stand_pick.h` (`with_visits`, `visit_at`), `anim::stance::Stir`; `src/npc/hand_habits.h` |
| The cast side by side, to look at (`VIBE_TEST_LINEUP`) | `vk_engine/people/cast_lineup.{h,cpp}` |
| How a pose is made (order of layers, warps, feet, arms, recoil, reload) | `src/anim/character_animator.cpp`; tuning: `AnimTuning` in its header |
| Which captured frame is played next | `src/anim/motion_matcher.cpp` (ground), `src/anim/airborne.cpp` (jumps, falls, landings) |
| Where the hands hold the weapon, recoil and reload timing | `WeaponDef` in `src/anim/character_animator.h` |
| The service pistol as held: its measures, the holster on the hip, the draw (the one WeaponDef the game, the tool and the tests share) | `src/anim/pistol_hold.h` (`anim::pistol::def`) |
| What a player's body is driven by - the animator's input for the own body and every other player's copy, one path | `src/engine/body_drive.h` (`body_drive::fill`, `tune_frame`, `scene` - a story scene's body); called from `player_body.cpp` and the network's body (`net/net_anim.h`) |
| The player out past a corner or up over a car while he aims | `game/peek.h` (the rule), `vk_engine/player/peek.cpp` (the world's answer), `vk_engine/systems/peek.h`; tests `[peek]` |
| The walk against recordings of real people: what was measured, how to measure again | `docs/animation/real_people.md`, `tools/anim/real_gait.py`, `VIBE_DUMP_BODIES`; `motion_db.h StepSway`; test `[people]` |
| Jumps, falls and landings: when the body is in the air at all (a flight, not a step down), which captured flight frame; the push-off, the knees drawn up and what the legs give, seen from outside | `src/anim/jump_pose.h`, `src/anim/airborne.h` (`is_flight`: a jump, a drop of over 0.6 m; 0.25 s off the ground only where the ground is not known - "hills"), `airborne.cpp`; the `[body] airborne` / `landed` log lines: `player_body.cpp` |
| The motion harness: the player's animation driven offline - the real capsule, the body frame, the pace, the lab's floor and scripts - and its numbers | `src/anim/gait_harness.{h,cpp}` (scenarios, `gait::run`), `src/anim/gait_meter.h` (slide, pops, flips, step width, leg spacing, chest roll, flights - over `gait_metrics.h`, the lab's own definitions); the tool `tools/anim/gait_main.cpp` (`vibe_animgait motion`), tests `tests/anim/test_gait.cpp` `[gait]`; docs/animation/lafan.md "Motion" |
| The animation lab in the game (scripted scenarios, the numbers, the strips) | `src/engine/vk_engine/player/animlab.cpp`; `animlab.h` is what `main.cpp` asks before the engine exists; scripts `game/animlab_script.h`, floor `game/animlab_layout.h`; docs/animation/animlab.md |
| The cooked locomotion besides the shipped set: LaFAN1 (cooked on the player's machine at the first start), the clean backbone (Bandai Namco), the aimed strafe set | `src/anim/offline/lafan.{h,cpp}` (and `vk_engine/player/lafan_prep.{h,cpp}`: the fetch and the cook at the first start, the loading screen), `src/anim/offline/bandai.{h,cpp}` (`loco_*` clips), `src/anim/offline/strafe_set.{h,cpp}` (`loco_strafe_*`, `kTagStrafe`); docs/animation/lafan.md, locomotion_data.md |
| What is replicated about a player | `src/engine/net/player_state.h` (`struct PlayerState` - the one network header `vk_engine.h` includes), packed and checked in `net_state.h` (bump `kProtocolVersion`) |
| What is replicated about a car, who simulates it | `net_state.h` "Cars", `vehicles/car_net.cpp` `jeep_net_send` / `jeep_net_receive` |
| Flying an aircraft (boarding at the airfield's stands, flight model, cockpit, HUD, network) | `engine/flight_model.h/.cpp` (lift, drag, thrust, stall, the gear on the ground, crashes; `tests/test_flight.cpp`), `vk_engine/vehicles/pilot.cpp` (the flyable aircraft as `SpacejetFlight`s in `JetMode::Player`, controls, camera, cockpit, HUD, `net::PlaneState`), `vk_engine/vehicles/air_combat.cpp` (gear, flaps, afterburner, gun, bombs, flares, damage, the AA's fire and missiles at it, the warnings; numbers in `engine/air_weapons.h`, `tests/test_air_weapons.cpp`), `airfield.cpp` `airfield_flyable_place` (the stands), the cockpit model `tools/aircraft/make_cockpit.py` -> `assets/aircraft/cockpit.mesh` |
| A car's engine breaking down (power, smoke, dying) | `vk_engine/car_damage.cpp` `car_engine_health` / `car_engine_power` (from the crush of the cage's front third), `jeep.cpp` (the throttle, the bonnet's smoke) |
| A car's lamps (sections, emissive, glare, indicators, hazard lights) / the view's shake on a blow / the blow between two cars | `engine/car_lamps.h` + `vk_engine/car_lamps.cpp` (tests `[lamps]`); `engine/cam_shake.h` + `world_render.cpp compute_frame_view` (tests `[shake]`); `engine/car_crash.h` + `jeep.cpp cars_collide` (tests `[crash]`). The lamp groups' names come from the cars' Blender scripts (`tools/<car>/make_<car>.py`) |
| A car's damage (dents, scratches, pieces that come off, the parts behind them), off-road springs, grip by the ground | `engine/car_damage.h` (the maths), `engine/car_inner_parts.h` (what is behind a piece), `engine/car_flap.h` (a loose piece swings, a torn one hangs by one mount), `engine/car_crash.h` + `npc/car_slide.h` (two cars meet: the blow, the struck car's braked slide), `vk_engine/car_damage.cpp` (blows, meshes, network), `jeep.cpp` "OFF-ROAD" / "THE GROUND UNDER EACH WHEEL"; section "Cars: off-road springs, grip by the ground; damage" |
| Cars striking cars, pushing them (a struck car on its tyres: `npc/car_slide.h`; the race cars: `race_game.cpp race_car_impulse`); the NPC traffic's following and overtaking; the police cars and their siren | `vehicles/car_crash.cpp` `cars_collide`, `vehicles/police_cars.cpp` `police_place`, `vehicles/car_audio.cpp` `siren_audio_tick`; the police car's model and livery: `tools/police/make_police.py` -> `assets/police` (`npc/car_kinds.h kPoliceCar`), the light bars' flashes as lights: `render/lights.cpp`; `npc/npc.cpp` "THE TRAFFIC"; `engine/siren_synth.h`; state `vk_engine/state/car_traffic.h` |
| Goals, relationships, what residents say of themselves | `npc/lives.h`, `npc/lives.cpp`; every evening from `npc/daily_life.cpp` `settle`; tests/test_lives.cpp |
| Where drivers go in their free hours, who works where | `npc/outings.h` (`Site`: the table of places); driven by `npc/commute.cpp` (`hop`, `outing`) |
| A place's car park and access road as data: lanes, walks, bays, hours, staff | `levels/city/places/<id>/<id>.traffic`, read by `engine/place_traffic.h` + `.cpp`, added in `engine/island_traffic.cpp`; tests `[placetraffic]` hold every file to its place |
| People who mind a player: a gun, being followed | `npc/unease.h`; applied: `npc/npc_crowd.cpp` `crowd_unease` |
| How a commuter turns into a parking bay and backs out of it | `src/npc/bay_turn.h`; used by `npc/commute.cpp` `choose_turns`, `npc/site_drive.cpp` |
| Who may turn, back out or go first in a car park, at pumps, at a mouth without lights; what the others are told | `src/npc/park_director.h` (rules at its top; tests `[parkdirector]`); the fuel station and the beach car park: `src/npc/site_drive.cpp` |
| Days or months of traffic without a window: who stood, who touched whom, visitors per place | `tools/server/traffic_sim.cpp` (`vibe_server --traffic`), many worlds at once: `tools/dev/traffic_months.sh` |
| Which parking bay a driver takes (near the door, the first good one, a quiet corner) | `src/npc/bay_pick.h`; used by `npc/commute.cpp` `pick_bay` |
| How somebody walks (hands in the pockets, on the phone, briskly ...): which clip is whose | `npc/walk_ways.h`; clips `tools/anim/kimodo_walks.py`; tests `[walk_ways]` |
| What people do at work, at exercise, round somebody hurt; what is in their hands with it | `npc/work_life.h`, how near they go to it `npc/work_reach.h`; clips `tools/anim/kimodo_act.py`, `acts_work.py`; tests `[work_life]` |
| How people walk: the curve (corners, speed), each his own line, side and pace | `npc/walk_path.h`, `npc/own_line.h`; applied: `npc/npc_people.cpp` `plan_walk`, the drivers on foot `npc/commute.cpp` `begin_walk` / `walk_on_clear`; measured with `VIBE_DUMP_WALK` (`vk_engine/npc_walk_trace.h`) and `tools/perf/walk_report.py` |
| The traffic's horns (when; the sound) / which crash people come to look at | `npc/horn.h`, `vehicles/car_horn.cpp`, `engine/horn_synth.h` / `npc/crash_sites.h` |
| People running from shots, hiding, gathering round a body (fear, its spread and decay, the ring) | rules: `npc/crowd.h` (tests `tests/test_npc.cpp` "crowd"); applied: `npc/npc.cpp` "THE CROWD", `npc/commute.cpp` `scare`; game: `vk_engine/npc_world.cpp` `npc_crowd_show`, threats from `combat.cpp` `fire_projectile`, `fx.cpp` `spawn_explosion`, `car_damage.cpp` (crash) - section "The crowd" |
| The security centre: where police and soldiers stand by, who is sent, what is said on the radio | `npc/security.h` (the centre), `npc/posts.h` + `npc/npc_posts.cpp` (posts), `npc/radio.h`; the city's posts: `levels/city/world/home.posts`; game: `vk_engine/people/security_world.cpp` - tests `[security]`, `[posts]`, `[radio]`; gameplay.md "The security centre" |
| Wanted stars, the police hunt, armed people who fire (guards, soldiers, officers): rules, perception, aim, fire rate, arrests | rules: `game/wanted.h` (tests `[wanted]`), `npc/squad.h` (they fight together: tests `[squad]`), `npc/tactics.h` (the way that is seen least, hiding places searched, each his part: tests `[tactics]`), `npc/armed.h` (`armed_now`, `Gun`, `hit_chance`; tests `[armed]`); game: `vk_engine/people/wanted_world.cpp`; the officer's chase: `npc_traffic.cpp step_officer`, `World::police_chase` / `add_police`; HUD: `ui_gamehud.cpp` - section "Wanted" |
| The hospital, the ambulances (dispatch, drives, paramedics, stretchers), the road graph they plan on | model: `tools/hospital/make_hospital.py`, `tools/ambulance/make_ambulance.py`; service: `npc/medic.h`, `npc/road_graph.h`; game: `vk_engine/people/medic_world.cpp` (state `vk_engine/state/medic.h`) - section "The hospital and the ambulances" |
| The colour far things fade into | `shaders/ground_haze.glsl` |
| Stored ground anywhere on the planet (height tiles), the address of a piece of the planet | `engine/sector.h`, `engine/region_tile.h`, `engine/region_make.h` (made from a shape or a picture), `vk_engine/terrain/regions.cpp`, `shaders/region_tiles.glsl` - section "Regions" |
| A place as data (a package: manifest, model, sidecar, materials, checksums), from any folder or a server; the one way files are read by name (`asset:`, `cache:`, `pkg:`) | `engine/place_package.h`, `engine/resource.h`, `vk_engine/places/place_packages.cpp`; the demo `tests/data/place_pkg/` (`tools/place_pkg/make_demo.pl`); tests `[package]` - section "The engine round" |
| A place's far stand-in made by rule (coarse levels merged by material) | `engine/far_model.h` (tests `[farmodel]`); used by `airfield.cpp`, `quarry.cpp`, `works_depot.cpp` (`far_parts`) |
| Where the ground is shaded coarsely | `shaders/terrain_vrs.frag`, `world_render.cpp` `tr_vrs_near_m` |
| Player speed, jump, crouch | `src/game/player.cpp` |
| Going over low things (step, vault, hop over a rail or a fence, or stop): the rule and the path; the test course | `src/game/vault.h`, the hops' numbers `src/game/climb.cpp`, a road's rails for a walker `places/highway_furniture.cpp` `hw_bars`, other people `npc/npc_hop.cpp` (tests `[hop]`), `src/engine/vk_engine/player/walk_course.h` |
| Swimming: depth, paces, climbing out; the strokes; weapon away, splashes and sounds | `src/game/swim.h`, `src/anim/swim_pose.h`, `src/anim/swim_layer.cpp`, `src/engine/vk_engine/player/swimming.cpp` |
| Stairs: step down, the eye eased over steps | `src/game/collision.cpp step_down`, `src/game/step_ease.h` ("Stairs: the eye over steps", 2026-12-08) |
| Anti-aircraft vehicles | `aa.cpp` |
| The streams and small rivers running into the big river (where they run, how wide and deep) | data: `levels/city/world/home.streams` (one `stream` block each: guide line, widths, depth, bends; a `river` block gives every point: "The station river", 2026-12-24); laid out by `engine/water_course.cpp build_streams`, GPU twin `shaders/water_course.glsl` ("Streams as data", 2026-12-10); which few segments matter round the eye: `engine/stream_near.h` |
| The AI air traffic: how often what flies, patrol routes (from the sea, along the coast, round the area), groups, the airfield's arrivals and departures | rules: `game/air_traffic.h` (tests `[air]`, `tests/test_air_traffic.cpp`); engine: `vehicles/spacejets.cpp` (the schedule, routes followed in `choose_next`), `levels/city/code/airfield.cpp airfield_jets_tick` (the movements on the runway); setting "Air traffic" ("Air traffic: a plane once in a while", 2026-12-08) |
| Aircraft that taxi (parked aircraft that start up, taxi to the hangar / fuel / another stand / the runway, fly a circuit) | sim: `npc/taxi.h/.cpp` (network, ways, steering, reservations, runway token, circuit; `tests/test_taxi.cpp` "[taxi]"); data + paint: `tools/airfield/make_taxi.py` -> `levels/city/airfield/taxi.net`, the section `taxi` of `levels/city/places/airfield/airfield.paint`; game: `vk_engine/people/taxi_world.cpp` (flights of `JetMode::Taxi`, the shared space, runway busy, lights, hooks `VIBE_*TAXI*`); wheels / exhaust / sound of them: `airfield.cpp airfield_jet_state`, `pilot.cpp pilot_audio_tick` |
| Who takes a bus: the line at the door, the way in, which seat, getting off | `npc/bus_ride.h` (the ways and measures), `npc/npc_bus_ride.cpp` (the riders; how long the bus waits: `npc_people.cpp bus_stands`, `npc_impl.h` "THE BUS"); the bus itself: `tools/bus/make_bus.py`, `vk_engine/vehicles/town_bus.cpp`; tests `tests/test_bus_ride.cpp` |
| Where the feet and hands go on the jet's stairs and in a bus (one foot to every tread, a hand on the rail, the pole, the seat backs) | the places and holds: `npc/handholds.h`; the feet's pattern: `anim/footholds.h`, on the body: `anim/footholds_layer.cpp` (the hands: `anim/hold_layer.cpp`); who is where: `vk_engine/people/hold_on.cpp`, `World::bus_aid`; the rails themselves: `tools/bus/make_bus.py`, `tools/airfield/make_regional.py`; tests `[handholds]`, `[treads]` (`vibe_anim_tests`) |
| Where the player's feet go on a stair, and how fast he climbs | which stair and which treads: `anim/stair_walk.h` (from the ground's height alone); on the body: `anim/footholds_layer.cpp`; who calls it: `vk_engine/player/stair_steps.cpp`, the pace: `PlayerInput::stair_pace`; tests `[stair_walk]` (`vibe_anim_tests`) |
| The cars on the road between two places (city - mill) | the road as one line and the driving: `npc/through.h`, `npc/npc_through.cpp`; from the loaded pieces: `vk_engine/places/through_traffic.cpp`, `package_stream.cpp pkg_road_pieces`; tests `tests/test_through.cpp` |
| The charter's three aircraft: how one flies, lands and taxies; who goes when; the player aboard; Neo City's airport, its lamps and flight boards | `npc/jet_body.*`, `npc/jet_pilot.*`, `npc/ground_way.*`, `npc/charter.*`; `vk_engine/places/charter_world.cpp`, `charter_draw.cpp`, `charter_field.cpp`; the airport's makers `tools/planet/neo_airport.py`, `neo_airhall.py`, its violet trees, lavender and heath `neo_purple.py`; tests `[charter]`; docs [charter.md](charter.md) |
| Neo City's train: its line, timetable and stations; the station under the airport, the tunnels | `tools/planet/neo_line.py`, `neo_metro.py`, `neo_train.py` -> `assets/sectors/neo-line`, `neo-viaduct`, `neo-rail`, `neo-metro`, `neo-mouth`; how a train goes `engine/sector_logic.*` (`Track`), who rides `npc/npc_train_ride.cpp`, you aboard `vk_engine/places/train_walk.cpp`; docs [highmill.md](highmill.md) "The train" |
| The satellite over the home tower | `tools/planet/satellite.py` -> `assets/sectors/satellite`; that a place hangs in space: `high` in `engine/sector_register.h`, `foot` in `engine/place_package.h` (docs [hosting-a-sector.md](hosting-a-sector.md)) |
| The lamps along the road from Neo City to its airport | `tools/planet/neo_way.py` -> `assets/sectors/neo-way` ([charter.md](charter.md#the-road-there)) |
| The GH-08 regional jet's passengers (off the jet, down its stairs, the shuttle, the departure hall, and back) | the service and both trips: `npc/regional.h`; a walk by the clock: `npc/timed_way.h`, with a seat at its ends: `npc/seat_trip.h`; into the people: `npc/npc.cpp set_regional`; the floor under a foot there: `Regional::floor`, `World::bus_step`, `View::mood` `kOwnFloor` (`npc/crowd.h`, `engine/npc_feet.h`); tests `tests/test_taxi.cpp` "[airfield]" |
| The shopping centre by the interchange, Kestrel Court (the mall, its shops and signs, the car park, parked cars, the pylon sign; its place, road, levels of detail; since 2026-12-10 its designed galleria and atrium, real shops, products, people) | a place package, `levels/city/places/mall/` (`place.pkg`: files, levels, materials, parked cars; `mall.places` its ground; `mall.roads` its two roads and its bus stop - since 2026-12-11 `mall/main` off the south highway at the depot's crossroads and `mall/west` off the coast road, the plot 50 m further south and turned to face south (section "Kestrel Court moved 50 m south ...") - what stands along them: `tools/mall/mall_roads.py`, section "Kestrel Court's entrances"; `mall.col`; `mall.paint` its markings - paint, in no model, section "Kestrel Court: marks, paint, the west gate"; `mall.shelf` + `mall.kit` its products - `shop_goods.cpp`; `mall.nav` its people - an NPC site; `tex/` its granite, atlas and brand atlas, slots 57 / 58 / 59); model: `tools/mall/make_mall.py` (+ `mall_inside.py`, `mall_shops.py`, `mall_geo.py`, `mall_atlas.py`, `make_mall_tex.py`, `make_mall_kit.py`, `mall_brand.py` + `make_brand_tex.py` - its logos, sources `tools/mall/brand_src/`); no code of its own - the loader of every streamed package is `vk_engine/places/package_stream.cpp`; tests `[pkglevels]` - sections "Kestrel Court" (with "Kestrel Court's brand") and "Places as data: the place package format" |
| Where parts of the world come from (a folder beside the game, a list of folders, a remote) | `engine/world_sources.h`, `world_sources.txt`; docs "Parts of the world from outside" |
| What stands in a sector of the planet: the register (who, where, at which address), the villages by rule, the look-over of a hosted place, `vibe_sectors` | `engine/sector_register.*`, `engine/settlements.*`, `engine/sector_check.*`, `vk_engine/places/sectors.cpp` (`systems/sectors.h`), `assets/sectors/`, `assets/kits/village/`, `tools/planet/`; docs "Sectors" (places.md), `hosting-a-sector.md` |
| The city of towers (Neo City, "Highmill" in the files): its designs, square, people; the glass walls (texture index -92 .. -95) | `assets/sectors/highmill/`, made by `tools/planet/make_highmill.py`; `engine/facade_glass.h`, `shaders/facade_glass.glsl` (what is behind the glass), `shaders/facade_sky.glsl` and `deferred_lighting.frag` "A CURTAIN WALL" (what it mirrors); docs `highmill.md` |
| What a place sounds like: its `sound` lines, loops near the player | `engine/place_package.h` (Sound), `vk_engine/places/place_sounds.cpp`; hosting-a-sector.md "Its sounds" |
| What happens in a place: rules in a file, events in, requests out | `engine/sector_logic.*`, `vk_engine/places/sector_events.cpp`; docs "Logic" (places.md) |
| The viewpoint on the sea cliffs, Raven Point (car park, kiosk, terrace, skywalk, its road) | package `levels/city/places/russet_point/`, made by `tools/clifftop/make_viewpoint.py`; its ground levels: `engine/russet_point.h` (tests `[russet]`) |
| The metal box in the old cabin | rules `game/strongbox.h`; `levels/city/code/strongbox.cpp`; model `tools/shed/make_box.py` |
| The cut rock beside a road that was dug into a hill: where, which faces, in how many steps | `rock_cliffs.cpp` rule 3b (`cut_blocks`, `cutting_block`), `engine/cut_roads.h` (the roads between places), `engine/cliff_assets.h kCut`, `tools/rocks/cut_faces.py`; docs terrain.md "Rock that was cut for a road" |
| The castle's stone staircase: its line, steps and stones; the land under it | `tools/castle/make_castle_stairs.py` -> `levels/city/places/castle_stairs`; `engine/stone_stairs.h` (the cut in the land, what keeps off it), `places/world.cpp`, moss `terrain/ground_fx.cpp` |
| Old blocks and slabs on level ground at a wall's foot and over its crest | `nature/rock_flats.cpp` (how many, how large, which pieces; at slopes' feet and on crests without a wall: `flats_by_land`), called by `rock_cliffs.cpp make_cell` rule 9 |
| The low dry-stone wall where the ground falls away beside a narrow road | `places/lane_edge.cpp` (where, how it is laid), `tools/rocks/lane_wall.py` (the kit from a photograph), test `[lanewall]`; docs places.md "The lane's dry-stone wall" |
| Where a river is narrow, a gravel flat or lined with blocks | `tools/dev/river_reaches.pl` (rivers, into `home.streams`), `water_course.cpp lay_course` (brooks), `shape_of`; the rock: `rock_cliffs.cpp`, `rock_formations.cpp place_river_blocks` |
| A river's level pools behind ledges, their rock, the green banks | `home.streams` `pools` (`tools/dev/river_reaches.pl`), `water_course.cpp river_pool`, `river_sill`; `rock_formations.cpp place_river_pools`; `green_valley` in `scene_ubo.glsl` and `river_bank.glsl` |
| Hikers' camps: where, the fire, who sits there | `tools/trails/make_trails.py camps()`, `engine/camps.h`, `vk_engine/places/camp_fire.cpp`, `npc/npc_people.cpp step_camper` |
| Fireflies: where, when, how one flashes | `engine/fireflies.h`, `vk_engine/places/fireflies.cpp`, `K_FIREFLY` in `shaders/gpu_particles.*` |
| Ducks: where a family lives, what frightens it | `engine/ducks.h`, `vk_engine/places/ducks.cpp`, `tools/outdoor/make_ducks.py` |
| Hikers: their trails, clothes, rucksacks | `npc/npc_people.cpp step_trail_hiker`; `people_mh/wear.txt` rows `hike`; `vk_engine/people/hiker_gear.cpp`, `tools/hiking/make_gear.py` |
| A place as data: the package format, the streamed loader, package roads, the per-package hooks | `state/package_whole.h` (is a place all there for the eye), `engine/place_package.h` (the manifest), `engine/package_levels.h` (levels by distance, bays), `engine/place_roads.h`, `vk_engine/places/package_stream.cpp`, `engine/lamp_strength.h` (how strong a sidecar's `light` is, by its height; tests `[lampstrength]`), `engine/place_frame.h` (a package in any chart: its frame, its rectangles, the ground shapes' windows), `engine/place_fetch.h` (fetched on demand: two steps, retries, the bounded cache), `highway.cpp build_package_roads` - section "Places as data: the place package format" |
| The nuclear power station (cooling towers, reactors, hall, switchyard, fences, the gate's lock; its place, road, steam, guards) | model: `tools/power/make_station.py` (+ `power_lib.py`); place: `engine/power_station.h` + `power_station` in `levels/city/world/home.places`; engine: `levels/city/code/power_station.cpp` (materials `kPMats`, streaming, `power_fx`); its road: `highway.cpp build_power_road`; its booms: `gates.cpp`; its people: `levels/city/power/station.nav` - section "The power station and the power lines" |
| A power line (where it runs, a new line, a substation); the towers' rule, spans, clearances; how wires are drawn | data: `levels/city/world/home.powerlines`; rules: `engine/power_line.h` (`parse`, `place`, `Catenary`, `rule_of`; tests `[power]`); towers, yards: `tools/power/make_pylons.py`; engine: `vk_engine/places/power_lines.cpp` (`power_lines_fx`), `engine/power_wire.h`, `vk_engine/fx.cpp`, `vk_engine/render/post_fx.cpp`, `shaders/power_wire.vert` and `.frag` |
| The airfield (runway, hangar, tower, operations building, gate, fence; its ground, people, based aircraft) | model: `tools/airfield/make_airfield.py`; place and ground: `engine/airfield.h` + `shaders/world_map.glsl wm_airfield` (keep in step); engine: `levels/city/code/airfield.cpp` - section "The airfield" |
| The plane spotters' viewpoint at the hill track's end (the food caravan, buying at its counter, the spotters, the parked cars) | a place PACKAGE: `levels/city/places/spotting/` (made by `tools/spotting/make_spotting.py`: model, sidecar, nav, level block); numbers both sides need: `engine/spotting.h` (tests `[spotting]`); behaviour: `levels/city/code/spotting.cpp` (E at the counter, the HUD, the one wallet `player_cash()` in `race_game.cpp`); people: `npc_world.cpp` (add_site of the package's nav), roles `Spotter` / `Vendor` and items `Binoculars` / `Camera` (`npc_people.cpp`, `npc_world.cpp` carry::); cars: `vehicles/car_models.cpp` "THE SPOTTERS' CARS" - section "The airfield round (2026-12-07)" |
| The signature tune (start / busted / back again; the sets, when each plays, a new tune) | rules `engine/jingle.h`, playing `engine/jingle.cpp`; files `assets/sounds/jingle/set_<n>/`; made by `tools/sound/make_jingle.sh`; tests `[jingle]` - section "The signature tune (2026-12-13)" |
| Story scenes / cutscenes (the intro: the road, the lizard, the bus, the drone, the tower, the flashback; letterbox, cards, fades, the scene's light, weather and lens; a standing player, cars, marks) | scenes: `levels/city/story/*.seq` (grammar and rules `game/story_seq.h`, the lizard `levels/city/code/story_lizard.h` + `story_lizard.cpp` (its step and pose), tests `[story]`); engine side `levels/city/code/story.cpp`, state `levels/city/code/story_state.h`; props `tools/story/make_lizard.py` -> `levels/city/story/lizard/`; music `AudioEngine::music_*` - sections "Story and cutscenes (2026-12-10)", "The intro, part 2: the tower, the flashback (2026-12-13)", "The intro, round 8", "The intro, round 9", "The intro, round 10", "The intro, round 11" |
| The player's outfit (Ritler's field uniform with his name tape) and a story actor's held head turn (`outfit`, `gaze`) | `VulkanEngine::player_outfit_set` / `player_outfit_now` (player_body.cpp), `mhp::find_outfit`, outfit "uniform" in `tools/character/garments/wardrobe.json` + `patterns/field_jacket.json`, `prints.py` (camo, text), the held look `CharacterAnimator::hold_look` (life_layers.cpp), `game/story_seq.h gaze_at` - section "The player's uniform; a held look (2026-12-11)" |
| Hair: its strands, its colour hair by hair, the light on it, a shorn head | the pictures: `tools/character/hair_tiles.py`; `shaders/people.glsl` (STRANDS, `people_hair_pigment`), `shaders/people_light.glsl` (`people_hair_spec`, `_env`, `_sun`); what grows on the skin: `tools/character/head_maps.py`; docs/systems/characters.md "Strands" |
| A slit in somebody's clothes, a seam that opens as he moves, skin through a shirt far away | the finished bodies: `tools/character/finish_clothes.sh` (close_holes.py, thin_clothes.cpp, covered_skin.py); docs/systems/characters.md "Clothes that stay outside" |
| A person's clothes missing at a distance (a garment lost at a level of detail) | the cook: `tools/character/make_mh_people.py collapse_kept` ("THE FAR RULE"), recook with `tools/character/recook_bodies.sh`; the check on the files `engine/mh_people.h worn_cover` / `far_missing`, tests `[farlegs]` - "MetaHuman people, stage 3", bullet "The far rule" |
| Talking to people (E at the beach-bar keeper: dialogue, film camera, subtitles, choices, the drink served) | words: `levels/city/world/*.dialog` (format and runner `game/dialog.h`, shots `game/film_shot.h`, tests `[dialog]`); voices and face curves `assets/voice/<who>/` (hers, the player's man `hero` and woman `heroine`; `tools/voice/make_voice.sh`, mouth shaping `engine/face_curve.h`, live face `engine/talk_calm.h`); engine side `vk_engine/people/talk.cpp`, state `state/talk.h`; the person's pose and face `npc_world.cpp` (`talk_person`), held by `npc::World::hold` - section "Talking to people (2026-12-07)" |
| The airfield's staff car park (commuters who live there park and walk to the operations building, the tower, the hangar) | layout: `engine/airfield.h` kStaff* + `make_airfield.py staff_car_park` (keep in step); lanes, bays, walks: `npc_world.cpp commute_setup`; a home's own car park: `npc/commute.cpp` "HOME'S OWN CAR PARK" (`CommuteSetup::Bay::home`, tests `[staff]`) |
| Loading screen | "The loading screen" below: `loader_screen.cpp`, `loader_early.cpp`, `engine/load_progress.h`; art in `assets/loader/` (`tools/splash/README.txt`) |
| Tree shapes (how trunk, limbs and twigs grow; thickness, forks, bends, the coarser meshes) | `engine/eztree.{h,cpp}` ("Habit growth", `TreeHabit`, `thin_rings`); the types: `world_props_meshes.inl` `build_pine` / `build_oak`, `engine/wild_trees.h` `spec()`, heights in `world_props.cpp` `build_veg_archetypes`; tests `[treelimbs]`, `[wildtrees]`; "Limbs that bend" in water-and-vegetation.md |
| Tree roots (the flare, the buttresses, roots that surface; how they are laid on the ground) | grown with the tree: `engine/tree_roots.{h,cpp}` (called from `engine/eztree.cpp`; the header has the rules the shader repeats: `ground_weight`, `ground_offset`, `kMaxDy`, `encode_lift`, `root_exposure`); laid on the drawn ground per vertex: `shaders/veg_roots.glsl` (from `veg.vert`); tests `[roots]`; "Tree roots: grown with the tree" below |
| The floor of a wood (leaves, needles, moss, the thinned grass, the litter close by) | the rule: `shaders/wood_floor.glsl`; the trees over a place: `near_ground.glsl near_trees`, `rm_trees` (`terrain_rm_heightfield.glsl`), written by `veg_stream.cpp wv_nf_poll` with `engine/near_ground.h`; the material: `terrain_rm_main_ground.glsl`; grass and pieces: `tuft_place.comp`, kinds in `nature/plant_gpu.cpp`; tests `[kept]`, `[plant_lists]`; "The floor of a wood" in water-and-vegetation.md |
| The open ground close up (hummocks, worn earth, dried mud, mole hills, outcrops) and the stones on rocky ground | relief and colour: `shaders/terrain_rm_ground_relief.glsl`; where each feature is: `shaders/ground_relief_cells.glsl` = `engine/ground_cells.h` (KEEP IN STEP; the outcrop meshes: `places/objects.cpp`); the stones: `engine/stone_carpet.h` = `shaders/stone_carpet.glsl`, placed in `shaders/tuft_place.comp` (`carpet_place`), their shade on the ground `shaders/ground_contact_ao.glsl`; the near-ground window's size: `engine/road_field_window.h`; the bake's levels by height and by resolution: `engine/bake_levels.h`; its two finest, kept only while the ground before the feet is looked at: `engine/foot_ground.h` ("From a picture after all" in `terrain.md`); tests `[ground_cells]`, `[stone_carpet]`; "The open ground close up" below |
| The driven car's own sound (start, shifts, limiter, pops, cabin / outside, the road under the tyres) | the rules: `engine/car_voice.h` (`OwnEngine`, `kind_of`); the live engine and its thread: `engine/live_engine.{h,cpp}`; the tyres' and the road's sound: `engine/road_synth.h`; who gets a live engine: `engine/world_sound.cpp` (`live_for`, `live_budget`, `live_ready`); the game side: `jeep.cpp car_audio_tick`; tests `[car_voice]` |
| Traffic lights' phases, a junction's lanes, the car parks' bays | phases per junction: `engine/signal_plan.h` (drawn and switched in `places/signals.cpp`); lanes from the baked roads: `engine/commute_lanes.h`; who gives way, bays, the commute: `npc/commute.cpp` (`pick_bay`, `commute_gives_way`); tests `[signals]`, `[mouth]`, `[roadfit]` |
| The hotel's junction (four lanes, eight gates) and its plaza | the numbers: `engine/gate_junction.h`; lanes `engine/gate_lanes.h`, paint `engine/gate_paint.h`, lights `signal_plan.h plan_lanes`, booms `places/gates.cpp`; model `tools/tower/make_gate_plaza.py` -> `levels/city/places/tower_gate`; tests `[hotel]`; docs/systems/roads.md "The hotel's junction and its gate plaza" |
| The airbase's junction, gate plaza and bus station | which places have such a junction: `engine/gate_sites.h`; the station's measures and the buses' lines: `engine/bus_station.h`; the bus line's stops, for game and server: `engine/bus_line.{h,cpp}`; how a bus uses a station: `npc/npc_bus_station.cpp`; its live boards: `levels/city/code/bus_boards.cpp` (`systems/bus_boards.h`), their font `tools/signal/make_board_font.py`; model `tools/airfield/make_air_gate.py` with `bus_station_kit.py` (roofs, columns, halls, booths, furniture) and `make_station_tex.py` (its pictures) -> `levels/city/places/airfield_gate`; tests `[hotel]`, `[busstation]`; docs/systems/places.md "The airbase's gate plaza and its bus station" |
| An arrest as it is seen: hands up, turned round, cuffed | `src/game/arrest_scene.h`, `src/engine/vk_engine/people/arrest_world.cpp` |
| What a police officer does about a wanted player, and what he says | the duty by wanted level (challenge, walk up, arrest, pistol out / holstered): `npc/officer_duty.h`, driven from `people/wanted_world.cpp`; the voices: rules, the bank of recordings and the wire's packing `npc/police_voice.h`, the sound and the moments `people/police_voice.{h,cpp}`, recordings `assets/voice/police/` (made by `tools/voice/make_police.sh`); tests `[duty]`, `[polvoice]`, `[wanted]` |
| Key bindings and the controller | `src/engine/window.cpp` (`Action`, `InputBindings`: reads keys, mouse and gamepad into one `InputFrame`; the controller's layout per mode - on foot, driving, flying - `game/pad_map.h`), `vk_engine.cpp` `run()` (acts on it), `ui_menu.cpp` Controls tab (rebinding; saved as `bind_key_*` / `bind_pad_*`) |

## Working on it

- Build: `./build.ps1 -Config Release`. Run from the project root: `build/vibe.exe`.
- Capture one frame: `build/vibe.exe --frames 260 --screenshot out.png --screenshot-after 230`
  (PNG if the path ends in `.png`). The pose comes from `vibe_settings.cfg`
  (`player_pos_*`, `player_yaw` and `player_pitch` in radians, `time_of_day`).
- Test hooks (environment variables): `VIBE_TEST_HOLD=1` pin the camera,
  `VIBE_TEST_CRAWL=1` crouch, `VIBE_TEST_SIZE=3440x1400` window size,
  `VIBE_TEST_EDIT=1` open the editor, `VIBE_TEST_ZONE=<preset>` paint a test
  patch, `VIBE_TEST_LIGHTNING=1`, `VIBE_TEST_FIRE=1`, `VIBE_TEST_MENU=1`.
- GPU cost per pass: the `gpu-passes ...` line in `vibe.log` (once a second).
- Validation run of real play (2026-12-01): first one normal run of the same exe (warms
  `vibe_pipeline.cache`), then `VIBE_VK_VALIDATION=1 VK_LAYER_GPUAV_SHADER_INSTRUMENTATION=0`
  (GPU-assisted checks of indirect draws, copies and acceleration structures stay on; without the
  second switch every pipeline is instrumented and the start takes ~9 minutes) with the car hooks
  (`VIBE_TEST_JEEP=0.6,9 VIBE_TEST_DRIVE=R1 VIBE_TEST_CAR_HITS=0,900`, ~1500 frames, ~3 min).
  Under the validation layer DLSS frame generation is not loaded (`dlss.cpp sl_init_early`;
  `VIBE_DLSS_FG=<n>` forces it): its pacer thread submits to the game's queue concurrently and waits
  on timeline values the layer cannot follow - the layer stalled a submit for 120 s ("timeout
  waiting for timeline semaphore") and all its other reports were inside its own command buffers.
  Reports left that are not ours: sync hazards inside the upscaler's own `nv.ngx.dlssd` work.
  `VIBE_CHECK_TLAS=1` (`helpers.cpp`, `rt.cpp rebuild_tlas`): every live acceleration structure's
  address is kept (the address query and destroy are wrapped) and every TLAS instance is checked
  before the build; a structure destroyed while a build of the last 4 frames referred to it is
  reported too ("[rt] TLAS check: ..."). It found nothing in a drive; the layer's
  `VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-12281` burst right after `VIBE_TEST_DRIVE` puts the
  car 1 km away (mesh parts whose BLAS builds had just finished, ~1 s, then silent) is not
  confirmed by it.
- Jitter rule: a pass BEFORE the temporal resolve / upscaler (the sky fill, `SKY_FILL` in
  `compose.frag`) builds its view rays from the jittered projection and writes motion; a pass
  AFTER it (compose: the stars `star_field`, haze, far field) uses the projection WITHOUT the
  jitter (`frame.cpp`, where `pc_data.inv_view_proj` is set) - the resolved picture stands
  still, and stars placed with the jittered matrix hopped a render pixel from frame to frame.
  `VIBE_TEST_SKY_JITTER=1` puts the jitter back to compare (two screenshots a frame apart).
  Measure at the played resolution (`VIBE_TEST_SIZE`), not the 1280x720 default.
- Anything added to the full terrain height function (`rm_ground_detail`) is
  paid on every terrain shadow / reflection step: add detail in the normal or
  the shading instead.
- Splitting a file that has grown too big: `tools/split_shader.pl` (GLSL line
  ranges -> includes) and `tools/split_cpp.pl` (a .cpp -> several). Per-file compile times of the last build:
  `build/.ninja_log` (start and end in ms per object file) - measure before deciding that a split buys build time.

## Conventions

- One topic per file; a file over ~1200 lines is a candidate for a split.
- New functions and variables go in a SYSTEM (below), not in `vk_engine.h`.
- Settings names are `snake_case` and identical in the cfg file, the struct
  field and the `f("...")` line.
- Shader includes are named `<owner>_<topic>.glsl`.
- Internal names keep the old `vibe` / `VIBE_` prefix (namespace, test
  hooks, the `vibe_engine` library); the product name is Vibe.

---

## Systems (2026-12-27)

Measured: a change of `vk_engine.h` compiles 215 files again, of a system's header only those that call it (doors 10, town_life 23,
car_ground, the most used one, 56). The frame costs the same: 6.27 ms of CPU against 6.07 in the town, and the difference is the ducks that
came in between (0.27 ms; without them the update is 0.65 ms, before 0.68).

A part of the game is a **system**: a struct with its functions and its variables in a header of its own, `src/engine/vk_engine/systems/<name>.h`, its code in the `.cpp` files of its subject. `vk_engine.h` does not name them: it has one doorway, `sys<KitesSys>()`. A function or a variable added to a system rebuilds the few files that include its header; one added to `vk_engine.h` rebuilds over 260. How it is made, with an example: `src/engine/systems.h`.

- In a system the engine is `eng`: `eng.rt_`, `eng.sys<PropsSys>().props_tick(dt)`. A system is a nested class of the engine, so it may use the engine's private parts - and every use of one without `eng.` is a compile error, never something else by accident.
- A call from the engine's own files: `sys<PropsSys>().props_tick(dt)`, with the system's header included.
- One of each is made with the engine, before anything runs, and lives as long as it does. What a system made on the graphics card it gives back in a destroy function of its own, called from the engine's shutdown.
- **A new part of the game**: write its header by the example, put its variables IN it (the older parts still have theirs behind pointers in `state/`), and call it from where it belongs in the frame. `vk_engine.h` is not touched.
- **An old part still in the engine**: `perl tools/dev/to_system.pl <Name> <files>`, then `perl tools/dev/to_system.pl --fix --build=build_<x>`: the compiler shows every place, the tool writes it. That is how the first 49 were moved (1100 functions). Still in the engine: `core/`, most of `render/`, `jeep.cpp`.
- **A merge conflict** because your branch has a file from before it became a system: take the version of `main`, put your own lines in again, run the `--fix` step on that file (`--files=<file>`); it adds the `eng.` and the `sys<..>()`.

## Private state (2026-11-22)

`vk_engine.h` used to declare every subsystem's variables, so touching one rebuilt all 61 engine files. The variables of 25 subsystems now live in `src/engine/vk_engine/state/<name>.h`, each as a nested struct (`struct VulkanEngine::BloomState { ... }`) that `vk_engine.h` only forward-declares and points to: `bloom_`, `fsr3_`, `env_`, `sun_`, `tr_`, `mp_`, `pg_`, `cl_`, `scl_`, `ssdm_`, `rr_`, `sl_`, `atmo_`, `fog_`, `svgf_`, `taa_`, `taau_`, `voxel_`, `fx_`, `clutter_`, `cloud_`, `compose_`, `spacejet_`, `dlss_`, `fsr2_`.

- A variable that was `bloom_extent_` is now `bloom_->extent`. A file that uses it includes `engine/vk_engine/state/bloom.h`; a change to that header rebuilds only those files (2 to 12 of them, by subsystem).
- The structs are created in the constructor and freed in the destructor (`private_state.cpp`, which lists them all - add a new one there).
- New subsystem state goes into a state header, not into `vk_engine.h`. Still in the big header: the vegetation, the terrain, the player's body, deferred lighting and everything without a clear prefix (about 600 variables).
- Member functions are still declared in `vk_engine.h`.

## Names (2026-11-22)

The code's namespace is `vibe`, the libraries `vibe_core` / `vibe_anim` / `vibe_engine`, and every environment variable and shader define starts with `VIBE_` (they were `qlike` / `QLIKE_`). Only the repository's folder is still called `quake-like`.

## Reorganising for maintainability: the survey and the plan (2026-12-04)

The owner's wish: future work stays fast and safe. Nothing here changes what the game does.

**The survey (numbers of 2026-12-04, tracked files).** 486 source files, 200,000 lines; 212 shader files, 45,800 lines.
- *Largest sources*: `vk_engine/jeep.cpp` 5384, `npc/npc.cpp` 4551, `engine/vk_engine.h` 4000, `npc/commute.cpp` 2966,
  `engine/physics_world.cpp` 2705, `vk_engine/npc_world.cpp` 2490, `anim/character_animator.cpp` 2118,
  `levels/city/code/rocket.cpp` 2049, `vk_engine/core/pipelines_setup.cpp` 1991. 36 sources are over the
  1200-line mark of "Conventions". Largest shaders: `terrain_rm_main_water.glsl` 2887, `deferred_lighting.frag` 2796,
  `compose.frag` 1928, `terrain_raymarch.frag` 1822.
- *Headers that rebuild the most* (files that include them directly): `vk_engine/internal.h` 125, `engine/log.h` 121,
  `engine/vk_engine.h` 120, `engine/globe.h` 59, `engine/vk_pipelines.h` 58, `engine/terrain.h` 49, `npc/npc.h` 33,
  `engine/highway.h` 33.
- *Mixed folders*: `src/engine/vk_engine/` holds 140 `.cpp` of every subject side by side (passes, places, vehicles,
  people, network, menus); `src/engine/` 190 more; `shaders/` 212 files flat; `tools/` 50 folders that are almost all
  one model's Blender script each (clear enough), plus loose `split_*.pl`, `diff_ppm.cpp`, `ppm2png.*`.
- *Project tools outside the repository*: `build/trshot/` (ignored by git) holds `bld.sh`, `run.sh`, `lan_pair.sh` and
  `AGENT_RULES.md` that every recipe in this file names, among 400 one-off edit scripts and thousands of pictures.
- *Test hooks*: 879 different `VIBE_*` names are read in `src/` (1123 `getenv` calls); this file names 827, not the same
  set. 36 are `*_OLD` / `VIBE_OLD_*` opt-outs of a path that was replaced.
- *Duplicated helpers*: `sstep` four times, `smooth01` three; no `.bak` or dead files are tracked.

**The plan, in this order, each step its own commit that builds and passes every unit test:**
1. The agent tools become tracked files in `tools/dev/` (`bld.sh`, `run.sh`, `lan_pair.sh`, `AGENT_RULES.md`); the
   old paths under `build/trshot/` stay as two-line forwarders, the locks, cfgs and pictures stay where they are.
2. One table of the `VIBE_*` hooks (`docs/HOOKS.md`: name, owner file, what the code says about it), written by
   `tools/dev/hooks.pl` and held true by a unit test.
3. `vk_engine/*.cpp` sorted into folders by subject (the headers stay: no include line changes).
4. `npc/npc.cpp` cut along its own section lines.
5. Obsolete `*_OLD` switches out where the new path has been the default for a release and nobody names the old one.
6. This file: a current map at the top, the dated rounds below it.

**What was done (same day), and the numbers.**
- *Tools*: `tools/dev/` holds `bld.sh`, `run.sh`, `lan_pair.sh`, `hooks.pl`, `AGENT_RULES.md`; `build/trshot/<name>`
  forwards (three lines each), so every older recipe in this file works as written. The scripts find the project
  root from their own place (no machine path in them).
- *Hooks*: `docs/HOOKS.md` - 875 hooks, each with the files that read it, the comment on the line that reads it (230
  have one) and the section of this file that first names it (all but 76). `tests/test_hooks.cpp` compares the names
  in `src/` with the table. **Rule: a new hook gets a comment on the line that reads it; `perl tools/dev/hooks.pl`
  before the commit.**
- *Folders*: 124 of the 140 `.cpp` of `vk_engine/` in 11 folders ("by folder" in part 1); 16 wait at the top for
  work in them to be committed. No line of code changed. Every build folder compiles the moved files once more (the
  compiler cache goes by path): 1 min 42 s for the 124 files with the tests, 16 threads.
- *`npc/npc.cpp`* (4551 lines, one struct with 108 functions written inside it) is `npc_impl.h` (760: the types, the
  struct's state, a declaration and its comment per function) and `npc.cpp` 940, `npc_people.cpp` 990,
  `npc_traffic.cpp` 1250, `npc_step.cpp` 534, `npc_crowd.cpp` 337. The section names older text gives
  (`npc.cpp` "THE TRAFFIC", "THE BUS", ...) are comment lines in `npc_impl.h` now: search the name in `src/npc/`.
  **What it does not buy: build time.** Measured (`build_org1/.ninja_log`): the whole file compiled in 3.4 s, each
  part now takes 2.0 - 2.9 s - a file's cost here is its headers, not its length. So the largest file left
  (4000-line `vk_engine.h`, included by 120 files that take 8 - 13 s each) is where build time is; file length is
  about finding and reading, not about seconds.
- *Switches taken out*: `VIBE_RIVER_BOULDERS_OLD`, `VIBE_GLASS_FLOOR_OLD`, `VIBE_TEST_SCALE_UI_OLD` (each from
  2026-11-28 or before and through every release since, C++ only, in no file somebody is working in). **Left in on
  purpose**: the other 33 `*_OLD` / `VIBE_OLD_*` switches - made on or after 2026-11-30, or reaching into a shader
  (taking the branch out recompiles the terrain / lighting pipelines for everybody), or in the cars' and smoke's
  files; `VIBE_LAMPS_OLD` is read in `fx.cpp` too, which has work in it.
- *Largest file* 5384 -> 5384 (`jeep.cpp`, not touched); second largest 4551 -> 4000 (`vk_engine.h`); the largest
  this round could touch: 4551 -> 1250.

**Next, in this order, when the files are free**: (1) (done on 2026-12-26) `jeep.cpp` along its own section lines into
`vk_engine/vehicles/` (drive, camera, network, marks and smoke, sound, the police) with the `car_*` files; (2)
`vk_engine.h`: the 600 variables without a state header ("Private state") into `state/` headers - this is the one
change that shortens every build; (3) the 16 files at the top of `vk_engine/` into their folders (the table in part 1
says where); (4) shaders into family folders only together with the build's glob, the hot reload and the stamp check.

**Deliberately not in this round** (another session and a second agent have work in them; a moved file would lose
it): `vk_engine/jeep.cpp`, the `car_*` files, the smoke / particle files, `vk_engine.h`, `npc_world.cpp`, the loader
files, `shaders/cube.frag`, `src/anim`, the player files. The shaders stay flat in `shaders/` for now: the build's
glob, the hot reload, the include paths and the stamp check all assume it, and two of the sets are being edited.
