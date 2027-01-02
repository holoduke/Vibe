# The `VIBE_*` environment hooks

Written by `perl tools/dev/hooks.pl` from the code - do not edit by hand. A hook is an environment variable the game
reads (tests, measurements, opt-outs): `VIBE_X=1 build/vibe.exe`, or `VAR=val` among the extras of `tools/dev/run.sh`.
"What the code says" is the comment on the line that reads the hook; an empty cell means nobody wrote one - open the
file. The system pages in `docs/systems/` tell the story behind most of them (search the name there).
`tests/test_hooks.cpp` fails while this table and the code name different hooks.

1577 hooks.

| Hook | Read in (`src/`) | What the code says | Documented in `docs/systems/` under |
|---|---|---|---|
| `VIBE_AA_HUNT` | `engine/vk_engine/vehicles/air_combat.cpp` | VIBE_AA_HUNT=1: every players' aircraft in the air is the AA's target | The flown aircraft's systems, weapons and the AA's fire at it (2026-12-04) |
| `VIBE_ADS` | `engine/vk_engine/player_body.cpp` |  |  |
| `VIBE_AIM_FOV` | `engine/vk_engine/render/world_render.cpp` |  |  |
| `VIBE_AIRFIELD_JET_LAND` | `levels/city/code/airfield.cpp` |  | The airfield: a military airbase in the green valley north of the river (2026-11-27) |
| `VIBE_AIRFIELD_JET_SOON` | `levels/city/code/airfield.cpp` |  | The airfield: a military airbase in the green valley north of the river (2026-11-27) |
| `VIBE_AIRFIELD_ROLLOUT` | `levels/city/code/airfield.cpp` |  | The aircraft: exhaust and afterburner, wheels and struts, shadows (2026-11-27, night) |
| `VIBE_AIRFIELD_RUNUP` | `levels/city/code/airfield.cpp` | VIBE_AIRFIELD_RUNUP=1: an engine run-up on the brakes, held | The aircraft: exhaust and afterburner, wheels and struts, shadows (2026-11-27, night) |
| `VIBE_AIRFIELD_SEARCH` | `engine/vk_engine/places/world.cpp` | where the airfield could go: vk_engine/airfield.cpp | The airfield: a military airbase in the green valley north of the river (2026-11-27) |
| `VIBE_AIRFIELD_SHOT_ROLLOUT` | `levels/city/code/airfield.cpp` |  | The airfield: a military airbase in the green valley north of the river (2026-11-27) |
| `VIBE_AIR_BAKE` | `engine/vk_engine/terrain/terrain_bake.cpp` | VIBE_AIR_BAKE=0: not from the air, as before | Step H: ground shapes by cell - no list in the shader (2026-12-09, agent "shapes") |
| `VIBE_AIR_CHASE` | `engine/vk_engine/game_loop_test.cpp`, `engine/vk_engine/vehicles/spacejets.cpp` | VIBE_TEST_RACE=run/quick/results/wreck/armed: a race at the dirt track run by hooks (levels/city/code/race_game.cpp); the camera's hold is off with it (and o... | Air traffic: a plane once in a while (2026-12-08) |
| `VIBE_AIR_SEED` | `engine/vk_engine/vehicles/spacejets.cpp` | VIBE_AIR_SEED=<n>: the air traffic's schedule from this seed (alone; a session always uses the shared one) | Air traffic: a plane once in a while (2026-12-08) |
| `VIBE_AIR_SOON` | `engine/vk_engine/vehicles/spacejets.cpp` | VIBE_AIR_SOON=<n>: a patrol of n aircraft (1..4) at once, 5 s in (a test of the routes and the formation) | Air traffic: a plane once in a while (2026-12-08) |
| `VIBE_AI_DEBUG` | `engine/vk_engine/ui/pedestrian_debug.h` |  | Pedestrian decisions and simulation budgets |
| `VIBE_ANIMLAB` | `engine/vk_engine/player/animlab.cpp`, `main.cpp`, `engine/vk_engine/core/settings.cpp` | VIBE_ANIMLAB=1 / all / <scenario>,...: start in the animation lab (as --animlab); with names: run those scenarios one after the other, then end a timed run | `src/engine/vk_engine/` by topic |
| `VIBE_ANIMLAB_AT` | `engine/vk_engine/player/animlab.cpp` | VIBE_ANIMLAB_AT=<x>,<y>,<z>: the lab's floor (its top middle) there instead |  |
| `VIBE_ANIMLAB_CAPTURE` | `engine/vk_engine/player/animlab.cpp` | VIBE_ANIMLAB_CAPTURE=1: each scenario also writes two strips of 12 frames over a second, from the side and over the shoulder (and the frames themselves) | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_ANIMLAB_OUT` | `engine/vk_engine/player/animlab.cpp` | VIBE_ANIMLAB_OUT=<path prefix>: where the lab writes <prefix>.csv and its strips <prefix>_<scenario>_<view>.png (build/trshot/animlab) |  |
| `VIBE_ANIMLAB_SLIDE_LOG` | `engine/vk_engine/player/animlab.cpp` | VIBE_ANIMLAB_SLIDE_LOG=<cm/s>: every planted foot that slides faster than that in one frame, with the animator's state (gait3) | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_ANIMLAB_VIEW` | `engine/vk_engine/player/animlab.cpp` | VIBE_ANIMLAB_VIEW=fp: the lab in the player's own view (2026-12-14, "crosshair": the barrel to the crosshair there too) |  |
| `VIBE_ANIM_ASSET` | `engine/vk_engine/player_body.cpp` | VIBE_ANIM_ASSET=<path.qanim>: this cooked set instead of soldier.qanim (a test cook with extra clips beside the game's own) | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_ANIM_DEBUG` | `engine/vk_engine/player_body.cpp` |  |  |
| `VIBE_ANIM_LOD` | `engine/vk_engine/net/multiplayer.cpp` |  |  |
| `VIBE_ANIM_LOG` | `engine/vk_engine/net/multiplayer.cpp` | read once: this runs every frame |  |
| `VIBE_ANIM_SERIAL` | `engine/vk_engine/player_body.cpp` | A/B: one after the other | Loading and hiccups while moving, 2026-12-10 (agent "hitch") |
| `VIBE_ANIM_TUNE` | `engine/vk_engine/player_body.cpp` |  | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_ASYNC_NO_BATCH` | `engine/mesh.cpp` | VIBE_ASYNC_NO_BATCH=1: one submit per upload / build, as before | Frame time round, 2026-12-08 (agent "fps1"): where a frame goes per scene, the trees, two kinds of hitch |
| `VIBE_AUDIO_RECORD` | `engine/audio.cpp` | VIBE_AUDIO_RECORD=<file.wav>: the game's whole mix is written to that file too (a video's soundtrack) | Weapon sounds: gunshots by distance and surroundings, bullets going past (2026-12-11, agent "gunsfx") |
| `VIBE_BAKE_FILL_READ` | `engine/vk_engine/terrain/terrain_bake.cpp` | it, for two seconds at twice the frame's cost). VIBE_BAKE_FILL_READ=0: as before. | 2026-12-24: where the frame goes now, and what was changed |
| `VIBE_BAKE_FIRST` | `engine/vk_engine/terrain/terrain_bake.cpp` |  |  |
| `VIBE_BAKE_FLY_RATE` | `engine/vk_engine/terrain/terrain_bake.cpp` | VIBE_BAKE_FLY_RATE=<texels a second>: what the baked ground's strips may cost in the air (0: every level kept, as before 2026-12-11) | Defects of the picture tour, second half (2026-12-10, agent "tourB") |
| `VIBE_BAKE_K_STEPS` | `engine/vk_engine/terrain/terrain_bake.cpp` | VIBE_BAKE_K_STEPS=1: the camera's height factor in the hash in 11 steps, every step all ten levels made again (before 2026-12-07) | 4. Frame time |
| `VIBE_BAKE_LATER` | `engine/vk_engine/terrain/terrain_bake.cpp` | VIBE_BAKE_LATER=0: far ground that changed is drawn at once, as near ground is |  |
| `VIBE_BAKE_TILES` | `engine/bake_tiles.h` |  |  |
| `VIBE_BAKE_WHOLE` | `engine/vk_engine/terrain/terrain_bake.cpp` |  |  |
| `VIBE_BAR_COUNTER_BOARD` | `engine/vk_engine/npc_world.cpp` | VIBE_BAR_COUNTER_BOARD=1: the bar keeper's counter is a 6 cm board for the limb guard, as before 2026-12-10 (to compare) | Leftovers: the bartender's brows and smile, long sleeves, out of a high cab, a talker's elbow, the keeper's wrists (2026-12-10, agent "left") |
| `VIBE_BENCH_PLACES` | `engine/place_index.h` | VIBE_BENCH_PLACES=<n>[,<km>]: n made-up place packages scattered over a square of <km> km (60) round home - index records, slots and ground shapes without mo... | Step 2: nothing far away costs at start-up; packages are found by coordinates |
| `VIBE_BLAS_PER_PART` | `engine/vk_engine/places/castle_mesh.cpp` | VIBE_BLAS_PER_PART=1: one submit per part, as before (to compare). | Frame time round, 2026-12-08 (agent "fps1"): where a frame goes per scene, the trees, two kinds of hitch |
| `VIBE_BLOOD_FLUID` | `engine/vk_engine/render/blood_fluid_gpu.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_BODY_AIR` | `engine/vk_engine/player_body.cpp` |  |  |
| `VIBE_BODY_BACK` | `engine/vk_engine/player_body.cpp` |  |  |
| `VIBE_BODY_BACK_DOWN` | `engine/vk_engine/player_body.cpp` |  |  |
| `VIBE_BODY_BACK_FP` | `engine/vk_engine/player_body.cpp` | VIBE_BODY_BACK_FP=<m>: in first person, looking level, the eye this far in front of the body (0.04; 0.11 as before 2026-12-10) | Human joint ranges, pops, the head's look (2026-12-08, agent "anim2") |
| `VIBE_BODY_CARRY` | `engine/vk_engine/player_body.cpp` | VIBE_BODY_CARRY=1 (with VIBE_BODY_FRONT): the rifle carried low, as somebody else running with it is seen (net_anim.h) | Weapons, deaths, aircraft, the rocket on the network (2026-11-27) |
| `VIBE_BODY_CLIP` | `engine/vk_engine/player_body.cpp` | VIBE_BODY_CLIP="<clip>,...": the body in front shows each action clip as cooked, POSES moments each (picture strips) | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_BODY_CLIP_FROM` | `engine/vk_engine/player_body.cpp` | VIBE_BODY_CLIP_HOLD=<frames> each moment is held (30), VIBE_BODY_CLIP_FROM=<frame> the first begins |  |
| `VIBE_BODY_CLIP_HOLD` | `engine/vk_engine/player_body.cpp` | VIBE_BODY_CLIP_HOLD=<frames> each moment is held (30), VIBE_BODY_CLIP_FROM=<frame> the first begins |  |
| `VIBE_BODY_CLIP_POSES` | `engine/vk_engine/player_body.cpp` | VIBE_BODY_CLIP_POSES=<n>: moments shown per clip (6) |  |
| `VIBE_BODY_CROWD` | `engine/vk_engine/player_body.cpp` |  |  |
| `VIBE_BODY_DEBUG` | `engine/vk_engine/player_body.cpp` |  |  |
| `VIBE_BODY_FIRE` | `engine/vk_engine/player_body.cpp` |  |  |
| `VIBE_BODY_FRONT` | `engine/vk_engine/player_body.cpp` | looked at from outside by the test hook or in third person: as others see it | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_BODY_RELOAD` | `engine/vk_engine/player_body.cpp` |  |  |
| `VIBE_BODY_REST` | `engine/vk_engine/player_body.cpp` |  |  |
| `VIBE_BODY_RT_ANEW` | `engine/vk_engine/render/body_rt.cpp` | a new build in every frame, to compare | Round of 2026-11-25, night: what the continued checks found |
| `VIBE_BODY_RT_INSET` | `engine/vk_engine/render/body_rt.cpp` |  |  |
| `VIBE_BODY_RT_ONE` | `engine/vk_engine/player_body.cpp` | VIBE_BODY_RT_ONE=1: everybody's ray-traced copy is the soldier in his kit, as before 2026-12-06 (to compare) | People: the plate at the neck, flickering skin, lying down (2026-12-06, night) |
| `VIBE_BODY_RT_TEST` | `engine/vk_engine/render/body_rt.cpp` | Test hook: VIBE_BODY_RT_TEST=<n> adds n copies of the nearest soldier, a metre apart (the cost of n more). |  |
| `VIBE_BODY_STRAFE` | `engine/vk_engine/player_body.cpp` |  |  |
| `VIBE_BODY_TURN` | `engine/vk_engine/player_body.cpp` |  | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_BODY_WALK` | `engine/vk_engine/player_body.cpp` |  | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_BODY_WALKBACK` | `engine/vk_engine/player_body.cpp` | VIBE_BODY_WALKBACK=<m/s>: backward at that speed |  |
| `VIBE_BOX_RAIN` | `engine/vk_engine/core/game_loop.cpp` | VIBE_BOX_RAIN=1 brings it back.) | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_CACHE_DIR` | `engine/cache_dir.h` |  | Start-up: the timeline and what was done about it (2026-12-04) |
| `VIBE_CANOPY_LAMP` | `engine/vk_engine/core/descriptors.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_CARS_UNSHARED` | `engine/vk_engine/vehicles/car_models.cpp` | VIBE_CARS_UNSHARED=1: every players' car its own meshes, as before 2026-12-07 (a second car of a model shares the first one's) | 4. Frame time |
| `VIBE_CAR_ABS` | `engine/cage_car.cpp` |  | The brush tyre and the stability helper (2026-12-04; the default since round 4) |
| `VIBE_CAR_BEAM_DAY` | `engine/vk_engine/vehicles/car_lights_fx.cpp` | dusk it comes up to full. VIBE_CAR_BEAM_DAY=1: as before (full strength by day too). | Cars, 2026-11-27: burnout, speed in the view, the seat view, the chase view in a roll, handling, NPC cars on the ground, snow, head lights by day |
| `VIBE_CAR_CAGE` | `engine/vk_engine/vehicles/car_models.cpp` |  | The brush tyre and the stability helper (2026-12-04; the default since round 4) |
| `VIBE_CAR_CAM_LOW` | `engine/vk_engine/vehicles/car_view.cpp` | VIBE_CAR_CAM_LOW=1: as it was.) | World sound and live engines (2026-11-30) |
| `VIBE_CAR_CAM_OLD` | `engine/vk_engine/vehicles/car_view.cpp` | tests: the chase view as before 2026-11-27 - no easing in a roll, the origin as pivot | Cars, 2026-11-27: burnout, speed in the view, the seat view, the chase view in a roll, handling, NPC cars on the ground, snow, head lights by day |
| `VIBE_CAR_CORE` | `engine/cage_car.cpp` | VIBE_CAR_CORE=0: no hidden core mass in the driven car (all on the shell, as before 2026-12-04) | The car in a hit: crush, kerbs, walls (2026-12-04) |
| `VIBE_CAR_CRUSH` | `engine/cage_car.cpp` |  | The car in a hit: crush, kerbs, walls (2026-12-04) |
| `VIBE_CAR_FOV_BOOST` | `engine/vk_engine/vehicles/car_view.cpp` |  | Cars, 2026-11-27: burnout, speed in the view, the seat view, the chase view in a roll, handling, NPC cars on the ground, snow, head lights by day |
| `VIBE_CAR_FOV_SPEED` | `engine/vk_engine/vehicles/car_view.cpp` |  | Cars, 2026-11-27: burnout, speed in the view, the seat view, the chase view in a roll, handling, NPC cars on the ground, snow, head lights by day |
| `VIBE_CAR_KEEP_S` | `engine/vk_engine/vehicles/car_stream.cpp` | VIBE_CAR_KEEP_S=<s>: how long a car kind's geometry stays on the card unused (20) | People and effects stream too (2026-12-24) |
| `VIBE_CAR_LANDING` | `engine/car_landing.h` | 0: the landing rule off - every body contact a blow at its speed, the speed lost a crash, the arms bent from 7 m/s | Landings: what a jump costs (2026-12-05) |
| `VIBE_CAR_MINI_FROM` | `engine/vk_engine/vehicles/car_stream.cpp` | VIBE_CAR_MINI_FROM=<m>: cars as their miniatures from this distance on, instead of 300 m (to look at them) |  |
| `VIBE_CAR_NO_FAR` | `engine/vk_engine/vehicles/car_stream.cpp` | VIBE_CAR_NO_FAR=1: a car kind's geometry always whole, however far its cars (to compare) | People and effects stream too (2026-12-24) |
| `VIBE_CAR_OFFROAD` | `engine/vk_engine/jeep.cpp`, `engine/vk_engine/vehicles/car_models.cpp` |  | Cars: off-road springs, grip by the ground; damage - scratches, pieces that come off, dents (2026-11-27) |
| `VIBE_CAR_PIVOT` | `engine/cage_car.cpp` | VIBE_CAR_PIVOT=0: a kerb stops the wheel's foot sideways only (the car turned about its middle and hopped, as before 2026-12-04 round 3) | The car in a hit: crush, kerbs, walls (2026-12-04) |
| `VIBE_CAR_RAY_WHEELS` | `engine/vk_engine/jeep.cpp` | VIBE_CAR_RAY_WHEELS=1: wheels without a tyre's give or a weight, dampers without valves (to compare) |  |
| `VIBE_CAR_SHOVE` | `engine/cage_car.cpp` |  | The car in a hit: crush, kerbs, walls (2026-12-04) |
| `VIBE_CAR_SHOW_OLD` | `npc/npc_step.cpp` | VIBE_CAR_SHOW_OLD=1: cars shown as before 2026-12-13 (behind the car, over its interval, cut at the coarse levels) - to compare | Cars shown where they are, evenly, at every level of simulation (2026-12-13, agent "carshow") |
| `VIBE_CAR_SOUND_GAIN` | `engine/vk_engine/vehicles/car_audio.cpp` |  | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_CAR_STAB` | `engine/tyre_brush.cpp` |  | The brush tyre and the stability helper (2026-12-04; the default since round 4) |
| `VIBE_CAR_TRIP` | `engine/cage_car.cpp` |  | The car in a hit: crush, kerbs, walls (2026-12-04) |
| `VIBE_CAR_TUNE` | `engine/vk_engine/vehicles/car_models.cpp` | VIBE_TEST_JEEP_PERF (docs/ARCHITECTURE.md "Handling, 2026-11-27"). VIBE_CAR_TUNE=old: as before. | Cars, 2026-11-27: burnout, speed in the view, the seat view, the chase view in a roll, handling, NPC cars on the ground, snow, head lights by day |
| `VIBE_CFG` | `engine/vk_engine/internal.h`, `engine/vk_engine.cpp`, `engine/vk_engine/core/live_world.cpp` +3 | the player's place is the level's he is in | The second machine (AMD): revalidation and the checklist (2026-12-04) |
| `VIBE_CHECK_QUEUE_THREAD` | `engine/queue_thread.h` | VIBE_CHECK_QUEUE_THREAD=1: a queue submit from another thread than the frame thread is logged (a debug build always checks, and stops) | Frame safety rules |
| `VIBE_CHECK_TLAS` | `engine/vk_engine/core/helpers.cpp` |  | The second machine (AMD): revalidation and the checklist (2026-12-04) |
| `VIBE_CIRRUS` | `engine/vk_engine/render/atmosphere.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_CLIFF_SLOPE` | `engine/vk_engine/nature/rock_cliffs.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_CLOUD_RES` | `engine/vk_engine/render/atmosphere.cpp` | VIBE_CLOUD_RES=<0.25..1> retains its explicit internal-resolution override. | The optimisation round: what the reference game does and what we do |
| `VIBE_COCKPIT_EYE` | `engine/vk_engine/vehicles/car_view.cpp` |  | Cars, 2026-11-27: burnout, speed in the view, the seat view, the chase view in a roll, handling, NPC cars on the ground, snow, head lights by day |
| `VIBE_COCKPIT_LEVEL` | `engine/vk_engine/vehicles/car_view.cpp` |  | Cars, 2026-11-27: burnout, speed in the view, the seat view, the chase view in a roll, handling, NPC cars on the ground, snow, head lights by day |
| `VIBE_COCKPIT_RAW` | `engine/vk_engine/vehicles/car_view.cpp` | driver has a neck: engine/driver_head.h. VIBE_COCKPIT_RAW=1: the body's own movement, as a comparison) | The view from the driver's seat (2026-12-26) |
| `VIBE_COMMUTERS` | `engine/island_traffic.cpp`, `engine/vk_engine/places/residential.cpp` | Total including site staff. Default 294 with both coastal roads available. Zero disables commuting. | The commuters: cars that drive to the tower, park, and go in (2026-12-01) |
| `VIBE_COOK_CONTACT_TRACE` | `anim/offline/raw_clip.cpp` | diagnosis: what the rule saw in this foot | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_CRASH_CAGE7` | `engine/vk_engine/vehicles/car_crash.cpp` | VIBE_CRASH_CAGE7=1: a struck car folds by a beam cage of its own (crashes round 7); off by default since round 9 - its drawn crush is the footprint's (exact)... | Crashes round 7: front structures, struck cars with cages of their own, what rolls a car, damage from bent mounts (2026-12-14, agent "crash6") |
| `VIBE_CRASH_RAMP` | `engine/cage_car.cpp` | VIBE_CRASH_RAMP=<x>: how steep the ramp of crushed metal gets (tan of its angle; 0 none) - crashes round 4; round 6: 0.6 (31 degrees) the default, 1 before -... | Crashes round 4: the struck car is a body of finite mass, the crush takes time (2026-12-14, agent "crash4") |
| `VIBE_CRASH_SOFT` | `engine/cage_car.cpp` | VIBE_CRASH_SOFT=1: no hard contact and no crush in the nodes - round 7's crumple contact alone (the overlap still measured) | Crashes round 8: cars never end up in each other (2026-12-15, agent "crash6") |
| `VIBE_CROWD_CAM` | `engine/vk_engine/npc_world.cpp` | VIBE_CROWD_CAM | The crowd: running from shots, hiding, gathering round a body (2026-12-01) |
| `VIBE_DEBRIS_OLD` | `engine/vk_engine/nature/plant_gpu.cpp` |  | Walking, glass, debris, the control house's path (2026-11-27) |
| `VIBE_DEBUG_MBRICKS` | `anim/mbricks_planner.cpp` | VIBE_DEBUG_MBRICKS=1: every call of the player's MotionBricks planner on stderr (wish, the target window picked) |  |
| `VIBE_DEBUG_NEAR_OCC` | `engine/vk_engine/core/descriptors.cpp`, `engine/vk_engine/render/deferred_lighting.cpp` | VIBE_DEBUG_NEAR_OCC=<2..4>); a view of VIBE_TEST_VIEWS sets it too (game_loop_test.cpp | Close up: brows, lashes, eyes, sockets, foreheads, yarn (2027-01-02) |
| `VIBE_DEBUG_REFL_CAUSTICS` | `engine/vk_engine/water/water_sim.cpp` |  | The water after the reference game, second round: one set of wave functions (2026-11-26, evening) |
| `VIBE_DEBUG_SOLVER` | `engine/vk_engine/water/water_solver.cpp` |  | The local shallow-water solver, its foam particles, spray (2026-11-26, evening) |
| `VIBE_DEBUG_STREAM_EDGE` | `engine/vk_engine/water/terrain_water_pass.cpp`, `engine/vk_engine/water/water_wet.cpp` | its colours are in the full build only | Terrain round of 2026-11-27: bolts on all ground, the far woods, sandy stones, plant roots, the river re-dug |
| `VIBE_DEBUG_SURF` | `engine/vk_engine/water/water_wet.cpp` |  | Water after the reference game: wind, swell, surf, caustics, the river's current (2026-11-26) |
| `VIBE_DEBUG_WATER_OVER` | `engine/vk_engine/water/water_sim.cpp` | VIBE_DEBUG_WATER_OVER=1: y 3 - the deferred pass paints where it laid the water over an object, magenta | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_DLSS_FG` | `engine/vk_engine/render/dlss.cpp` |  | Working on it |
| `VIBE_DLSS_RR_PRESET` | `engine/vk_engine/render/dlss.cpp` |  | Graphics quality rows (2026-11-23) |
| `VIBE_DL_ONE_DRAW` | `engine/vk_engine/render/deferred_lighting.cpp` |  | Sky and pre-lit pixels skip the lighting shader (2026-12-20, "rplay") |
| `VIBE_DL_ONE_PROGRAM` | `engine/vk_engine/render/deferred_lighting.cpp` |  | One program a kind of surface (2027-01-01) |
| `VIBE_DOF_DEBUG` | `engine/vk_engine/render/post_fx.cpp` | VIBE_DOF_DEBUG=1: the depth of field's circles as colours (dof_comb.comp) | Story and cutscenes (2026-12-10, agent "intro") |
| `VIBE_DRAPE` | `engine/vk_engine/people/drape_people.cpp` | VIBE_DRAPE=<spring 1/s2>,<drag 1/s>,<squeeze 0..1>,<bend 0..1>,<rounds>: the simulated cloth's numbers (90,7,0.35,0.1,8) | Cloth that is simulated (2027-01-02) |
| `VIBE_DUMP_BODIES` | `engine/vk_engine/npc_walk_trace.h` |  | "I want to change ..." -> open this |
| `VIBE_DUMP_DEFAULTS` | `engine/vk_engine/core/settings.cpp` | VIBE_DUMP_DEFAULTS=<file>: writes what a new installation starts with (the code's defaults, before any settings file is read) | "I want to change ..." -> open this |
| `VIBE_DUMP_DELTA` | `engine/vk_engine/terrain/terrain_textures.cpp` | VIBE_DUMP_DELTA=<x>,<z>: the land's height above its baseline round that place, 3 m apart (cm), to the log. | Grass mask: the slope is never the saved one (2026-11-25) |
| `VIBE_DUMP_GRASS` | `engine/vk_engine/terrain/terrain_textures.cpp` | VIBE_DUMP_GRASS=<x>,<z>: the grass mask's presence round that place, 3 m apart (0..255), to the log. | Grass mask: the slope is never the saved one (2026-11-25) |
| `VIBE_DUMP_HEIGHTS` | `engine/vk_engine/game_loop_test.cpp` |  | Leaving the planet (state: 2026-11-18) |
| `VIBE_DUMP_HIKER_POSE` | `engine/vk_engine/people/hiker_gear.cpp` | VIBE_DUMP_HIKER_POSE=<file>: the hikers' mean pose as they walk, every bone against the upper spine - what make_gear.py lays the straps over | Hikers keep to the trails, in hiking clothes (2026-12-25) |
| `VIBE_DUMP_HOME_GROUND` | `engine/vk_engine/places/world.cpp` |  | The stone staircase from the castle's car park to the stone bridge (2027-01-01) |
| `VIBE_DUMP_IMPOSTORS` | `engine/vk_engine/places/world_textures.cpp` | test hook: the colour atlas as a raw RGBA file | Checks on 21 December 2026 |
| `VIBE_DUMP_LEVEL` | `engine/vk_engine/net/net_audit.cpp` |  | Round 2 (2026-12-03, protocols 27 to 29): seen with two instances, more in the server module, the level in a file |
| `VIBE_DUMP_MAP` | `engine/vk_engine/places/power_lines.cpp`, `engine/vk_engine/places/world.cpp` |  | The castle lane: one lane of asphalt along the river, its bridge, rocks and car park (2026-11-25) |
| `VIBE_DUMP_PLAN` | `npc/commute.cpp` |  | Roads, second look: turning round, police on every road, people hit, aircraft are solid (2026-12-03) |
| `VIBE_DUMP_SOLIDS` | `engine/vk_engine/game_loop_test.cpp` |  | Step P: the places that were built in code at every start are packages (2026-12-13, agent "pkg2") |
| `VIBE_DUMP_STREAMS` | `engine/vk_engine/places/world.cpp` |  | Walking trails (2026-12-24) |
| `VIBE_DUMP_WALK` | `engine/vk_engine/npc_walk_trace.h` |  | "I want to change ..." -> open this |
| `VIBE_DUSK_SKY` | `engine/vk_engine/render/environment.cpp` | 2 - 5 degrees under, gone at 9 (where the night's own sky takes over). VIBE_DUSK_SKY=<x>. | World sound and live engines (2026-11-30) |
| `VIBE_DUST_SPRITES` | `engine/vk_engine/car_smoke.cpp` | VIBE_DUST_SPRITES=1: every wheel's dust as GPU particles (the way before 2026-12-04), not into the volume | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_DYING` | `engine/vk_engine/net/multiplayer.cpp` |  |  |
| `VIBE_EDITOR` | `engine/vk_engine/game_settings.h` | VIBE_EDITOR=1: the world editor (E, "Terrain Edit" tab) for a developer | `src/engine/vk_engine/` by topic |
| `VIBE_EVENING_FILL` | `engine/vk_engine/core/descriptors.cpp` | VIBE_EVENING_FILL=<k>: how much lighter the shade is with a low sun (engine/sky_light.h low_sun_fill; 1.2, 0 = as before 2026-12-30) | One sky light (2026-12-20, "rsky") |
| `VIBE_FACE_ASYNC` | `engine/vk_engine/people/face_morph.cpp` | VIBE_FACE_ASYNC=1 runs face shapes on the separate compute queue when available |  |
| `VIBE_FACE_CAM` | `engine/vk_engine/npc_world.cpp` | VIBE_FACE_CAM=<m>[,<deg>[,<up>]]: with VIBE_NPC_CAM, the eye face-on before that person's face, no collision | Animation round 5 (2026-12-09, agent "anim5"): shot bodies thrown by their reaction clip, small people, arms in the air, the player's height |
| `VIBE_FACE_CAM_TURN` | `engine/vk_engine/npc_world.cpp` | VIBE_FACE_CAM_TURN=<deg>,<frames>[,<from frame>]: the face cam steps that far round the head every <frames> frames (one run, every side: the hair sheets) | MetaHuman people, stage 3d: hair in several groups, the bartender "nadia" (2026-12-08, agent "mh7") |
| `VIBE_FACE_CURVE` | `engine/vk_engine/people/face_morph.cpp` | VIBE_FACE_CURVE=<file.face>[,<from frame>]: the nearest shaped face plays a recorded line's face curve (assets/voice/...), round and round, 0.5 s apart, from... | MetaHuman people, stage 4: faces that talk, blink and emote (2026-12-08, agent "mh4f") |
| `VIBE_FACE_TALK` | `engine/vk_engine/people/face_morph.cpp` | VIBE_FACE_TALK=1 / "<viseme>:<s> ...": the nearest shaped face speaks a line of visemes, round and round (people/face_morph.cpp) | People who look like people; what people carry (2026-11-27) |
| `VIBE_FACE_TEST` | `engine/vk_engine/people/face_morph.cpp` | VIBE_FACE_TEST=<face unit/viseme/pose>[:<w>][+...] / cycle[:<frames>] / seq:<frames>:<a>,<b>,...: the nearest shaped face held in that shape (people/face_mor... | People who look like people; what people carry (2026-11-27) |
| `VIBE_FAR_PEOPLE_PX` | `engine/vk_engine/player_body.cpp` | VIBE_FAR_PEOPLE_PX=<px a metre>: who is drawn by the simpler one (90) | Many people: levels of detail, programs of their own, seen from further off (2027-01-02) |
| `VIBE_FEET_AT` | `engine/vk_engine/game_loop_test.cpp` |  | Stairs: the eye over steps, the ground under the way down (2026-12-08) |
| `VIBE_FEET_PADS` | `engine/vk_engine/game_loop_test.cpp` |  | The hospital and the ambulances (2026-12-01) |
| `VIBE_FFMPEG` | `engine/video_rec.cpp` | VIBE_FFMPEG=<path to ffmpeg.exe>: the movie recorder's encoder program (else next to vibe.exe, tools/ffmpeg/, PATH) | Movie recorder (F6 / F7, 2026-12-14, agent "rec") |
| `VIBE_FIELD_LIM_VIEW` | `engine/vk_engine/core/descriptors.cpp` | VIBE_FIELD_LIM_VIEW=1: the meadow's limit for the ground by the frame's field of view, as before 2026-12-07 (to compare: the baked ground is then made again ... | Levels of detail, grouping, streaming and the woods' culling: measured, one cause fixed (2026-12-07) |
| `VIBE_FILM_BALL` | `engine/vk_engine/film_view.cpp`, `engine/vk_engine/render/world_render.cpp` | VIBE_FILM_BALL=1: who is filmed (VIBE_FILM_TRACK, VIBE_FILM_PATH) is the ball of the match on the big pitch, not the player | The trailer |
| `VIBE_FILM_CAM` | `engine/vk_engine/film_view.cpp`, `engine/vk_engine/game_loop_test.cpp`, `engine/vk_engine/render/world_render.cpp` | VIBE_FILM_CAM="<frame>:<seconds>:<w/g/p/c/r/j>[e<ease>][s<cm>]:<ex,ey,ez,lx,ly,lz[,fov]>/...;...": the film camera's shots (engine/film_cam.h) | The trailer |
| `VIBE_FILM_CARS` | `engine/vk_engine/vehicles/film_stunts.cpp` | VIBE_FILM_CARS="<car>:<x>,<z>,<heading>;...": a film's cars, each where the scene wants it (degrees, 0 north, 90 east) | The trailer |
| `VIBE_FILM_EYE` | `engine/vk_engine/film_view.cpp`, `engine/vk_engine/render/world_render.cpp` | VIBE_FILM_EYE=<file>: where the camera is, whoever's it is, a line a frame: eye, ahead, up, lens (degrees across), hour, clock (tools/video/one_take.py) | The trailer |
| `VIBE_FILM_FLAMES` | `engine/vk_engine/car_smoke.cpp` | VIBE_FILM_FLAMES="<frame>,<size 0..1>;...": the driven race car's flames at those pictures and no others (over .75: with a yellow tip) | The trailer |
| `VIBE_FILM_JET` | `engine/vk_engine/film_view.cpp`, `engine/vk_engine/render/world_render.cpp` | VIBE_FILM_JET=1: who is filmed is the charter's aircraft that VIBE_TEST_CHARTER names | The trailer |
| `VIBE_FILM_PATH` | `engine/vk_engine/film_view.cpp`, `engine/vk_engine/game_loop_test.cpp` | VIBE_FILM_PATH=<file>: the film camera flies the file's rows, one a frame (tools/video/moves.py) | The trailer |
| `VIBE_FILM_PUSH` | `engine/vk_engine/vehicles/film_stunts.cpp` | VIBE_FILM_PUSH=<file>: lines "<x> <z> <x2> <z2> <m/s2> <km/h>": between the two places the driven car gains (less than 0: loses) that much more, till it goes... |  |
| `VIBE_FILM_THROW` | `engine/vk_engine/vehicles/film_stunts.cpp` | VIBE_FILM_THROW="<frame>:<x>,<z>,<heading>,<km/h>[,<m>[,<slide>[,<roll>[,<lift>]]]];...": the driven car set down there as new and driven that way for so man... | The trailer |
| `VIBE_FILM_TRACK` | `engine/vk_engine/film_view.cpp` | VIBE_FILM_TRACK=<file>: where the driven car or flown aircraft goes, a line a frame; "o": the other cars that move (tools/video/moves.py reads it) | The trailer |
| `VIBE_FILM_WALK` | `engine/vk_engine/film_view.cpp`, `engine/vk_engine/game_loop_test.cpp` | VIBE_FILM_WALK="<frame>:<walk/run/0..1>:<x>,<z>/<x>,<z>/...": the player walks through those places (film captures) | The trailer |
| `VIBE_FIND_FLORA` | `engine/vk_engine/nature/plant_gpu.cpp` | VIBE_FIND_FLORA=<x>,<z>,<radius>: log the purest spot of each wild-flora community round (x, z) (coast, meadow, wet, wood, hill, alpine, rare) | The wild flora: plant communities over the procedural world (2026-12-13, agent "flora") |
| `VIBE_FIND_STONY` | `engine/vk_engine/nature/plant_gpu.cpp` | VIBE_FIND_STONY=<x>,<z>,<radius>: log the stoniest scree / rock / level spots round (x, z) by the stone carpet's rule (test pictures) | Recording under load |
| `VIBE_FIRE_SPRITES` | `engine/vk_engine/car_smoke.cpp` |  | Crash spectacle: wheels off, glass, sparks, engine fires (2026-12-05) |
| `VIBE_FOAM_SPLAT` | `engine/vk_engine/water/water_solver.cpp` | VIBE_FOAM_SPLAT=<k>: the cover one particle a cell gives, 1 - e^(-k N) (default 0.15; 0 = off) | The local shallow-water solver, its foam particles, spray (2026-11-26, evening) |
| `VIBE_FOG_LIGHTS` | `engine/vk_engine/render/atmosphere.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_FOG_LIGHTS_NO_SHADOW` | `engine/vk_engine/render/atmosphere.cpp` | test: the lights in the air without their shadow rays | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_FOG_NO_CLOUD_SHADOW` | `engine/vk_engine/render/atmosphere.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_FOG_NO_HISTORY` | `engine/vk_engine/render/atmosphere.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_FOG_PLAIN_UPSAMPLE` | `engine/vk_engine/render/lens_fx.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_FORCE_VENDOR` | `engine/vk_engine/core/setup.cpp` |  |  |
| `VIBE_FOREST_ADVANCED` | `engine/vk_engine/core/setup.cpp` | VIBE_FOREST_ADVANCED=15: bits 1 partitioned scene, 2 cluster BLAS, 4 adaptive terrain, 8 moving crown shadows with forest OMM. | Advanced forest options |
| `VIBE_FOREST_CPU_EDITS` | `engine/vk_engine/render/partition_compute.h` | Force CPU partition edits for comparisons. | GPU forest scene updates |
| `VIBE_FOREST_OMM` | `engine/vk_engine/core/setup.cpp` | VIBE_FOREST_OMM=0/1/2: classic / projected motion plus hardware leaf masks / motion alone. | Selecting a forest renderer |
| `VIBE_FP_ADS_PARALLEL` | `anim/character_animator.cpp` | VIBE_FP_ADS_PARALLEL=1: aimed in the own view, the bore parallel to the sight line (as before 2026-12-14) |  |
| `VIBE_FP_CUFF` | `engine/vk_engine/player_body.cpp` | VIBE_FP_CUFF=<m>: in first person the own forearms are made no thicker than this near the wrist (0: as made - the default since 2026-12-10; 0.028 as before) | Human joint ranges, pops, the head's look (2026-12-08, agent "anim2") |
| `VIBE_FRAME_NORMAL_PRIORITY` | `engine/vk_engine.cpp` | VIBE_FRAME_NORMAL_PRIORITY=1: the frame thread at normal priority, as before 2026-12-10 (to compare) | Frame hitches on a busy machine: `tlas`, `+physics`, the traced trees (2026-12-10, agent "hitch", second part) |
| `VIBE_FSR3_NO_PREPARE` | `engine/vk_engine/render/frame.cpp` | dispatch_fsr3_fg_prepare; VIBE_FSR3_NO_PREPARE=1 leaves it out, as it was) |  |
| `VIBE_FSR_MASK_K` | `engine/vk_engine/render/fsr3.cpp` | VIBE_FSR_MASK_K=<scale>,<cap>,<water>: FSR 3's masks - the reactive scale and cap, the water's strength (upscale_mask.glsl) | Anti-aliasing, bloom source, exposure and grade |
| `VIBE_FSR_OLD_MOTION` | `engine/vk_engine/render/fsr3.cpp` | VIBE_FSR_OLD_MOTION=1: the scale as it was before 2026-12-06 (positive: the history looked up on the wrong side), to compare. | Frame time: how to measure it, and the speed settings (state: 2026-11-21) |
| `VIBE_FULL_CAST` | `engine/vk_engine/player_body.cpp` | VIBE_FULL_CAST=1: upload every character detail during startup for comparison. | Startup and measurement (2026-12-17) |
| `VIBE_FULL_FLEET` | `engine/vk_engine/vehicles/car_models.cpp` | VIBE_FULL_FLEET=1: upload all traffic and hidden damage meshes before play. | Startup and measurement (2026-12-17) |
| `VIBE_FULL_PLACE_PRIME` | `engine/vk_engine/places/castle_mesh.cpp` |  | Startup and measurement (2026-12-17) |
| `VIBE_FULL_SHUTDOWN` | `engine/vk_engine.cpp` | leave now. (VIBE_FULL_SHUTDOWN=1 runs the complete teardown, for leak checks.) |  |
| `VIBE_GAIT_TRACE` | `anim/gait_harness.cpp` | VIBE_GAIT_TRACE=<scenario/*>: every frame of the harness's run on stdout | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_GI_BLOCK` | `engine/vk_engine/render/light_port.cpp` | bits 6-7: the block's side, 8 << n pixels; VIBE_GI_BLOCK=<0..3> | The bounce-light cache: who traces, and why (2026-12-03, third look) |
| `VIBE_GI_DEBUG` | `engine/vk_engine/render/deferred_lighting.cpp`, `engine/vk_engine/render/light_port.cpp` |  | The bounce-light cache: who traces, and why (2026-12-03, third look) |
| `VIBE_GI_FEED` | `engine/vk_engine/render/light_port.cpp` | bits 24..30: the feeding period; VIBE_GI_FEED=<n>. Odd: no common factor with the 32 frames of the ray directions | The bounce-light cache: who traces, and why (2026-12-03, third look) |
| `VIBE_GI_OPT` | `engine/vk_engine/render/light_port.cpp` |  | The bounce-light cache: who traces, and why (2026-12-03, third look) |
| `VIBE_GLASS_INDOOR` | `engine/vk_engine/fx.cpp` |  | Walking, glass, debris, the control house's path (2026-11-27) |
| `VIBE_GLASS_PREP_OLD` | `engine/vk_engine/render/glass.cpp` | the old way: looked at on the main thread, 90 m out | The drive's hitches (2026-12-03) |
| `VIBE_GORE_CAM` | `engine/vk_engine/people/gore.cpp` |  | What a shot takes off |
| `VIBE_GRASS_FAR` | `engine/veg_lod.h` | VIBE_GRASS_FAR=<m>: the far turf to that range instead of the grass distance setting (0: none, as before 2026-12-05) | Levels of detail and shader builds |
| `VIBE_GRASS_MIN_PX` | `engine/veg_lod.h` |  | World sound and live engines (2026-11-30) |
| `VIBE_GRASS_OLD_PICK` | `engine/veg_lod.h` | VIBE_GRASS_OLD_PICK=1: the GPU grass placed and picked as before 2026-12-05 (the rows; A/B in one build) | Levels of detail and shader builds |
| `VIBE_GRASS_OLD_TURF` | `engine/veg_lod.h` | VIBE_GRASS_OLD_TURF=1: the turf's distance scheme as before 2026-12-05 (A/B in one build) | Levels of detail and shader builds |
| `VIBE_GRASS_POP` | `engine/veg_lod.h` | VIBE_GRASS_POP=1: GPU grass pops at the size cut / thinning as before 2026-12-05 (no fade) | Levels of detail and shader builds |
| `VIBE_GRASS_SHADOW` | `engine/vk_engine/render/clutter_shadow.cpp` | VIBE_NO_GRASS_SHADOW=1: none; VIBE_GRASS_SHADOW=1: the long tufts only, 2: the near map only. | Levels of detail and shader builds |
| `VIBE_GRASS_SPRITES` | `engine/vk_engine/render/world_render.cpp` |  |  |
| `VIBE_GRASS_WIND_MOTION` | `engine/vk_engine/render/world_render.cpp` |  | Anti-aliasing, bloom source, exposure and grade |
| `VIBE_GROUND_SUN_CACHE` | `engine/vk_engine/render/ground_sun.cpp` |  | The sun's shadows: where the rays' time is (2026-11-24) |
| `VIBE_GROUND_SUN_DEG` | `engine/vk_engine/render/ground_sun.cpp` |  | The sun's shadows: where the rays' time is (2026-11-24) |
| `VIBE_GROUND_VT_RAW` | `engine/vk_engine/terrain/terrain_bake.cpp` |  | Levels of detail and shader builds |
| `VIBE_GUARD_NO_WATCH` | `engine/vk_engine/npc_world.cpp` | VIBE_GUARD_NO_WATCH=1: guards keep their post's way when the player comes near (side views of the low ready) |  |
| `VIBE_GUNFX_OLD` | `engine/vk_engine/player/gun_fx.cpp` | VIBE_GUNFX_OLD=1: the gunfire's look as it was before 2026-12-13 (cube flash, one light at the eye, no casings) | Gunfire's look and reloading (2026-12-13, agent "gunfx") |
| `VIBE_GUNFX_SHADOW` | `engine/vk_engine/player/gun_fx.cpp` | VIBE_GUNFX_SHADOW=<n>: the nearest n muzzle lights cast a shadow ray (default 0) | Gunfire's look and reloading (2026-12-13, agent "gunfx") |
| `VIBE_HANG_DUMP` | `engine/crash_handler.cpp` | VIBE_HANG_DUMP=<s>: a run still going after <s> seconds logs every thread's stack and ends | Defects of the picture tour, second half (2026-12-10, agent "tourB") |
| `VIBE_HEIGHT_MAPS_WHOLE` | `engine/vk_engine/terrain/height_maps.cpp` | VIBE_HEIGHT_MAPS_WHOLE=1: the home tile's two height maps whole on the card, as before | One director for all streamers, and models in tiers of detail (2026-12-25) |
| `VIBE_HIZ_OLD` | `engine/vk_engine/nature/vegetation.cpp`, `engine/vk_engine/terrain/terrain_patches.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_HIZ_SINGLE` | `engine/vk_engine/nature/vegetation.cpp`, `engine/vk_engine/render/mesh_part_cull.cpp` | Build one depth level per dispatch. |  |
| `VIBE_HOME` | `levels/city/code/tower.cpp` |  | The player's uniform; a held look (2026-12-11, agent "uniform"; protocol 54) |
| `VIBE_HOT` | `engine/code_hot.cpp`, `engine/shader_hot.cpp` |  | Build speed |
| `VIBE_HW_SYNC` | `engine/vk_engine/places/highway_furniture.cpp` | VIBE_HW_SYNC=1: chunks made on the frame thread as before (A/B of the stall) | Video memory and RAM, and loading stalls (2026-12-05) |
| `VIBE_INDOOR_LAMP` | `engine/vk_engine/core/descriptors.cpp` |  |  |
| `VIBE_JAM_AT` | `engine/vk_engine/people/vehicle_space_world.cpp` |  | Traffic lights at the airfield's mouth (item 20) |
| `VIBE_JAM_CAM` | `engine/vk_engine/people/vehicle_space_world.cpp` |  | The jam ladder: nobody waits for ever at a hole (2026-12-05) |
| `VIBE_JET_RECORDED` | `engine/vk_engine/vehicles/spacejets.cpp`, `engine/vk_engine/vehicles/pilot.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_JINGLE_FORCE` | `engine/jingle.cpp` | VIBE_JINGLE_FORCE=1: the signature tune also in a scripted / test run (to check that it plays: the log's [jingle] lines) | The signature tune: start, busted, back again (2026-12-13, agent "jingle") |
| `VIBE_JOBS_NORMAL_PRIORITY` | `engine/jobs.cpp` | VIBE_JOBS_NORMAL_PRIORITY=1: the frame's job workers at normal priority, as before 2026-12-10 (to compare) | Loading and hiccups while moving, 2026-12-10 (agent "hitch") |
| `VIBE_JOBS_OLD_WAIT` | `engine/jobs.cpp` | VIBE_JOBS_OLD_WAIT=1: a thread that waits for its frame jobs yields after 64 turns, as before 2026-12-10 (to compare) | Loading and hiccups while moving, 2026-12-10 (agent "hitch") |
| `VIBE_JOIN_SHOTS` | `engine/vk_engine/places/join_shots.cpp` | VIBE_JOIN_SHOTS=<light>[:<prefix>[:<only>[:<views>]]]: the road joins' pictures and numbers (the top of join_shots.cpp; tools/dev/joins.sh) | Road joins, fifth look: measured (2026-12-04) |
| `VIBE_KIT_RGBA8` | `engine/vk_engine/terrain/kit_atlas.cpp` |  | People and effects stream too (2026-12-24) |
| `VIBE_LAMPS_OLD` | `engine/vk_engine/core/descriptors.cpp`, `engine/vk_engine/fx.cpp` | the nearest few lamps lit it). VIBE_LAMPS_OLD=1: as it was (8 from 220 m), to compare. | Reorganising for maintainability: the survey and the plan (2026-12-04) |
| `VIBE_LAMP_DN` | `engine/vk_engine/render/lamp_denoise.cpp` | VIBE_LAMP_DN=0: the lamps' shadow filter off (the lighting as before) | The lamps' shadow filter (2026-12-10): one shadow ray a lamp, smoothed as a share |
| `VIBE_LANDMARK_AT` | `engine/vk_engine/places/landmarks.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LANDMARK_TEST` | `engine/vk_engine/places/landmarks.cpp` | part of the level: the test tower is made only when asked for, VIBE_LANDMARK_TEST=1) |  |
| `VIBE_LASER_BOLT` | `engine/vk_engine/player/combat.cpp` | segment from the muzzle to where it stopped. The rifle keeps its ballistics. VIBE_LASER_BOLT=1: the old bolt. | Small things (2026-11-22) |
| `VIBE_LAWN_RM` | `engine/vk_engine/nature/plant_gpu.cpp` |  | Levels of detail and shader builds |
| `VIBE_LEAF_SHADE_OLD` | `engine/vk_engine/render/light_port.cpp` |  | Shores: bank strip, shore kit, calm margins; shaded grass; the stream's seam (2026-11-26, night 2) |
| `VIBE_LENS_LOWRES` | `engine/vk_engine/render/glass.cpp` |  | Breakable glass, and the lenses of the sights (2026-11-26) |
| `VIBE_LEVEL` | `engine/level_swap.cpp`, `engine/world_sources.cpp` | VIBE_LEVEL=<folder>/none: where the hand-made level (the city) is, or none: the planet alone (engine/resource.h THE LEVEL) | The level: the city as a part of its own (2026-12-27) |
| `VIBE_LIGHTS_EXACT` | `engine/vk_engine/render/lights.cpp` |  | The bounce-light cache: who traces, and why (2026-12-03, third look) |
| `VIBE_LIGHTS_NO_CARS` | `engine/vk_engine/render/lights.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_LIGHTS_NO_PAD` | `engine/vk_engine/render/lights.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_LIGHTS_NO_WINDOWS` | `engine/vk_engine/render/lights.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_LIGHT_BUDGET` | `engine/vk_engine/core/descriptors.cpp` |  |  |
| `VIBE_LIGHT_SPRITE_FAR` | `engine/vk_engine/render/lights.cpp` | the band where a light turns into a sprite as seen from the eye (VIBE_LIGHT_SPRITE_FAR=m: its far edge) | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_LITE_TERRAIN` | `engine/vk_engine/render/frame.cpp`, `engine/vk_engine/render/world_render.cpp` | VIBE_LITE_TERRAIN=1: look at the first-start build | First start: shaders compile while you play |
| `VIBE_LIVE_BUDGET` | `engine/world_sound.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LIVE_DUMP` | `engine/live_engine.cpp` |  | The driven car's voice: cabin, shifts, limiter, pops, start and stop, the road, the echo (2026-12-12, agent "carsnd") |
| `VIBE_LIVE_ENGINES` | `engine/world_sound.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LIVE_OLD_SYNTH` | `engine/live_engine.cpp` | VIBE_LIVE_OLD_SYNTH=1: live engines through the simulator's own synthesiser thread (before 2026-12-12), to compare cost and gaps | The driven car's voice: cabin, shifts, limiter, pops, start and stop, the road, the echo (2026-12-12, agent "carsnd") |
| `VIBE_LOADER_FIRST` | `engine/vk_engine/loader_screen.cpp` |  | The loading screen (2026-12-03) |
| `VIBE_LOADER_FPS` | `engine/vk_engine/loader_screen.cpp` |  | The loading screen (2026-12-03) |
| `VIBE_LOADER_LINGER` | `engine/vk_engine/loader_screen.cpp` | VIBE_LOADER_LINGER=<seconds>: the loading screen stays that long after the work is done (to watch the clips take turns) | The loading screen (2026-12-03) |
| `VIBE_LOADER_SEED` | `engine/vk_engine/loader_early.cpp` | VIBE_LOADER_SEED=<n>: the pictures in a fixed order (else a new shuffle every start) | The loading screen (2026-12-03) |
| `VIBE_LOADER_SEQ` | `engine/vk_engine/loader_early.cpp` | VIBE_LOADER_SEQ=<prefix>: every painted picture to <prefix>.NNNNN.ppm, its time (s) on a line of <prefix>.txt (trailer captures) |  |
| `VIBE_LOADER_SHOT` | `engine/vk_engine/loader_screen.cpp` | VIBE_LOADER_SHOT=<file.ppm>: the loading screen's last picture to a file | The loading screen (2026-12-03) |
| `VIBE_LOADER_STILL` | `engine/vk_engine/loader_early.cpp` | The first picture is painted at once; the others are read behind it. VIBE_LOADER_STILL=1: only the first, standing still. | The loading screen (2026-12-03) |
| `VIBE_LOADER_VULKAN` | `engine/vk_engine.cpp`, `engine/vk_engine/loader_early.cpp` |  | The loading screen (2026-12-03) |
| `VIBE_LOD_ERROR_ONLY` | `engine/vk_engine/part_lod.h` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOD_QUALITY` | `engine/vk_engine/part_lod.h` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOG_AA` | `engine/vk_engine/vehicles/aa.cpp` | VIBE_LOG_AA=1: every burst (how far, the lead's time of flight) and every hit. | Weapons, deaths, aircraft, the rocket on the network (2026-11-27) |
| `VIBE_LOG_AIMHEAD` | `engine/vk_engine/player_body.cpp` | [aimhead] lines: body_push_pose | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_LOG_AIR` | `engine/vk_engine/vehicles/air_combat.cpp` | VIBE_LOG_AIR=1: the gun, bombs, flares, missiles, damage, the AA sites | The flown aircraft's systems, weapons and the AA's fire at it (2026-12-04) |
| `VIBE_LOG_AIRFIELD` | `levels/city/code/airfield.cpp` |  | The airfield: a military airbase in the green valley north of the river (2026-11-27) |
| `VIBE_LOG_AMBIENT` | `engine/vk_engine/sound_env.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOG_AUDIO_COST` | `engine/vk_engine/vehicles/car_audio.cpp` |  | Audio mixer cost |
| `VIBE_LOG_BAR_HANDS` | `engine/vk_engine/npc_world.cpp` |  | Nadia speaks as a MetaHuman (2026-12-08, agent "nadia") |
| `VIBE_LOG_BAYS` | `npc/commute.cpp` | VIBE_LOG_BAYS=1: every half minute a line per row of every car park - its bays along the aisle, taken (#), free (.) or nobody's (-) | Lives of their own: goals, people, outings (2026-12-26) |
| `VIBE_LOG_BEACH` | `levels/city/code/beach.cpp`, `engine/vk_engine/npc_world.cpp`, `levels/city/code/beach_music.cpp` | what was placed; with the NPC world: who is on the beach and what they do | Second pass (2026-12-06, evening): cars, lying down, music, the night, detail |
| `VIBE_LOG_BIG_ALLOC` | `engine/big_alloc_log.cpp` |  | Video memory and RAM: the report, BC7 at run time, the budget (2026-12-01) |
| `VIBE_LOG_BLAST` | `engine/vk_engine/terrain/blast_dirt.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOG_BLOOD` | `engine/vk_engine/render/blood_fluid_gpu.cpp`, `engine/vk_engine/people/npc_hits.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_LOG_BOAT` | `engine/vk_engine/vehicles/speedboat.cpp` |  |  |
| `VIBE_LOG_BOLT` | `engine/vk_engine/player/combat.cpp`, `engine/vk_engine/car_shot.cpp` |  | Bullet impacts |
| `VIBE_LOG_BOMB` | `engine/vk_engine/fx.cpp` | VIBE_LOG_BOMB=1: a bomb stopped by a building's shell (where) | Sparks of a shot, a bomb on a roof, a crater in paving (2026-12-04) |
| `VIBE_LOG_BRAKE` | `engine/vk_engine/vehicles/traffic_cars.cpp` |  | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_LOG_BREAK` | `engine/vk_engine/places/roadside_break.cpp` | VIBE_LOG_BREAK=1: every break, the car's loss, the piece's way to rest | Vehicle impacts on structures |
| `VIBE_LOG_BURIED` | `engine/vk_engine/places/buried.cpp` | VIBE_LOG_BURIED=1: how many triangles of what stands still lie under the ground | `src/engine/vk_engine/` by topic |
| `VIBE_LOG_BUS` | `engine/vk_engine/vehicles/town_bus.cpp` |  | GH-08 regional jet |
| `VIBE_LOG_CAGE` | `engine/physics_world.cpp` |  | Cars driven by the cage (2026-11-27, plan F) |
| `VIBE_LOG_CAMP` | `engine/vk_engine/places/camp_fire.cpp` | VIBE_LOG_CAMP=1: the nearest camp once a second (places/camp_fire.cpp) | Walking trails (2026-12-24) |
| `VIBE_LOG_CARRY` | `engine/vk_engine/vehicles/car_colliders.cpp` |  | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_LOG_CARS` | `engine/vk_engine/vehicles/car_crash.cpp` |  | Cars strike cars; traffic that follows and overtakes; the military police (2026-11-25, night) |
| `VIBE_LOG_CAR_DAMAGE` | `engine/vk_engine/car_damage.cpp`, `engine/vk_engine/car_shot.cpp` |  | Crashes that crumple and stick: bounce by speed, braked slides, buckled panels, bent inner parts (2026-12-12) |
| `VIBE_LOG_CAR_RIDE` | `engine/vk_engine/vehicles/car_view.cpp` |  | People, roads and traffic of a place from outside (2026-12-28) |
| `VIBE_LOG_CAR_SHOW` | `engine/vk_engine/npc_world.cpp` |  | Cars shown where they are, evenly, at every level of simulation (2026-12-13, agent "carshow") |
| `VIBE_LOG_CAR_SOUND` | `engine/vk_engine/vehicles/car_audio.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_LOG_CAR_STREAM` | `engine/vk_engine/vehicles/car_stream.cpp` | VIBE_LOG_CAR_STREAM=1: the car kinds' geometry coming and going | People and effects stream too (2026-12-24) |
| `VIBE_LOG_CAR_SURFACE` | `engine/vk_engine/jeep.cpp` |  | Cars: off-road springs, grip by the ground; damage - scratches, pieces that come off, dents (2026-11-27) |
| `VIBE_LOG_CAR_TRUTH` | `engine/net/net.cpp`, `engine/vk_engine/net/multiplayer.cpp`, `engine/vk_engine/vehicles/car_net.cpp` | VIBE_LOG_CAR_TRUTH: a shot leaves - on the PC's steady clock; take_events logs when another copy plays it | Remote cars: where they really are, which car it is, whose sky (2026-12-05) |
| `VIBE_LOG_CAR_WATER` | `engine/vk_engine/jeep.cpp` |  | The local shallow-water solver, its foam particles, spray (2026-11-26, evening) |
| `VIBE_LOG_CAST` | `engine/vk_engine/player_body.cpp` | VIBE_LOG_CAST=<0/1>: the self-check of who is drawn, off / on (on by itself in a test run) | Pedestrian faces and fabrics |
| `VIBE_LOG_CHARTER` | `engine/vk_engine/places/charter_world.cpp` | VIBE_LOG_CHARTER=1: every second how each of them flies | To look at it |
| `VIBE_LOG_CHR_OCCL` | `engine/vk_engine/render/chr_occl.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_LOG_CLIFFS` | `engine/vk_engine/nature/rock_cliffs.cpp`, `engine/vk_engine/nature/rock_flats.cpp` |  | The cliffs are photographed rock (2026-12-28) |
| `VIBE_LOG_COMMUTE` | `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/vehicles/traffic_cars.cpp` | VIBE_LOG_COMMUTE=1: the commuters' routes as they are planned, cars stuck, and every 600 frames a census | The airfield's mouth, second round: a deadlock at the turn, the bus stops, the left-turn pocket measured and left out; cars in the spotters' gravel (2026-12-07, agent "pocket") |
| `VIBE_LOG_CORPSE_OBST` | `engine/vk_engine/people/ragdoll.cpp` |  | Weapons, deaths, aircraft, the rocket on the network (2026-11-27) |
| `VIBE_LOG_CORPSE_WATER` | `engine/vk_engine/people/ragdoll.cpp` |  | The local shallow-water solver, its foam particles, spray (2026-11-26, evening) |
| `VIBE_LOG_CPU_STALL` | `engine/cpu_prof.cpp` | VIBE_LOG_CPU_STALL=<ms>: list a frame whose one frame-thread section took that long (GPU waits and workers not counted) | Streaming gardens and vehicle ground |
| `VIBE_LOG_CRASH4` | `engine/physics_world.cpp`, `engine/net/net.cpp`, `engine/vk_engine/net/multiplayer.cpp` +1 | VIBE_LOG_CRASH4=1: the driven car frame by frame for 1.5 s after its first blow (crashes round 4: speed, g, pitch, roll, the struck car) | Crashes round 4: the struck car is a body of finite mass, the crush takes time (2026-12-14, agent "crash4") |
| `VIBE_LOG_CRASH7` | `engine/vk_engine/vehicles/car_crash.cpp` | VIBE_LOG_CRASH7=1: every frame, every car the driven car's cage has as a body of finite mass (crashes round 7) | Crashes round 7: front structures, struck cars with cages of their own, what rolls a car, damage from bent mounts (2026-12-14, agent "crash6") |
| `VIBE_LOG_CRASH8` | `engine/vk_engine/vehicles/car_crash.cpp` | VIBE_LOG_CRASH8=1: the drawn overlap of the two crashed cars, frame by frame (crashes round 8) | Crashes round 8: cars never end up in each other (2026-12-15, agent "crash6") |
| `VIBE_LOG_CRASHFX` | `engine/vk_engine/car_crashfx.cpp` | every crash-spectacle event (wheel off, pane, fire), the cost every 300 frames | Crash spectacle: wheels off, glass, sparks, engine fires (2026-12-05) |
| `VIBE_LOG_CROSSINGS` | `engine/vk_engine/places/crossings.cpp` | VIBE_LOG_CROSSINGS=1: every 30 s a line per crossing that was used - walked over, cars held, the longest waits, stuck | Kestrel Court's traffic, lights and crossings (2026-12-10, agent "cross") |
| `VIBE_LOG_CROWD` | `engine/vk_engine/npc_world.cpp` | VIBE_LOG_CROWD | The crowd: running from shots, hiding, gathering round a body (2026-12-01) |
| `VIBE_LOG_CUT` | `engine/vk_engine/places/world.cpp` |  | The water reviewed (2026-11-26, late) |
| `VIBE_LOG_CUTTINGS` | `engine/vk_engine/nature/rock_cliffs.cpp` | VIBE_LOG_CUTTINGS=1: where the roads of the whole network are cut into rock: every road with its blocks that got faces, and how long the looking took | The cliffs are photographed rock (2026-12-28) |
| `VIBE_LOG_DANCE` | `engine/vk_engine/npc_world.cpp` | VIBE_NPC_ONE_BY_ONE=1: people's poses finished one after the other on the main thread (as before 2027-01-02, to compare) |  |
| `VIBE_LOG_DECALS` | `engine/vk_engine/render/gpu_decals.cpp` |  | Bullet impacts |
| `VIBE_LOG_DOORS` | `engine/vk_engine/places/doors.cpp` | VIBE_LOG_DOORS: what every door near the eye does, who moved it, and the sound that starts | Doors, asphalt on a mesh, feet on the drawn land (2026-12-04) |
| `VIBE_LOG_DRAPE` | `engine/vk_engine/people/drape_people.cpp` | VIBE_LOG_DRAPE=1: once a second whose clothes are simulated, how many particles, what the pass costs the card; which outfits' nets are there | Cloth that is simulated (2027-01-02) |
| `VIBE_LOG_DRESS` | `engine/vk_engine/npc_world.cpp` | VIBE_LOG_DRESS=1: a line when a beach guest changes, where and why | The dress rules: who is seen where in what; the cast's self-check (2026-12-10, agent "castfix") |
| `VIBE_LOG_DRIVE_ROAD` | `engine/vk_engine/jeep.cpp` |  | The trailer |
| `VIBE_LOG_DUCKS` | `engine/vk_engine/places/ducks.cpp` | VIBE_LOG_DUCKS=1: the families near, every 2 s |  |
| `VIBE_LOG_ENTRY` | `engine/vk_engine/car_entry.cpp` |  | Vehicle access through AR |
| `VIBE_LOG_ENV` | `engine/vk_engine/render/environment.cpp` | VIBE_LOG_ENV=1: what the light is made of, every 60 frames (to find what differs between runs). | World sound and live engines (2026-11-30) |
| `VIBE_LOG_EXPOSURE` | `engine/vk_engine/render/post_fx.cpp` |  | Post effects after the reference game (2026-11-26) |
| `VIBE_LOG_EYE` | `engine/vk_engine/render/world_render.cpp` | VIBE_LOG_EYE=1: every frame the eye as drawn (x, y), the body's lerped centre, the step ease and the feet's camera bob - stairs' smoothness (docs/ARCHITECTUR... | Stairs: the eye over steps, the ground under the way down (2026-12-08) |
| `VIBE_LOG_FACE` | `engine/vk_engine/people/face_morph.cpp` | VIBE_LOG_FACE=1: once a second the shaped faces, their weights, the pass's GPU time (people/face_morph.cpp) | People who look like people; what people carry (2026-11-27) |
| `VIBE_LOG_FAR_OBJECT_SHADOW` | `engine/vk_engine/render/far_object_shadow.cpp` |  | Far shadows of buildings (2026-12-20, "rlook") |
| `VIBE_LOG_FEET` | `engine/vk_engine/game_loop_test.cpp`, `engine/vk_engine/places/world.cpp` |  | Stairs: the eye over steps, the ground under the way down (2026-12-08) |
| `VIBE_LOG_FIREFLIES` | `engine/vk_engine/places/fireflies.cpp` | VIBE_LOG_FIREFLIES=1: how many began to glow, once a second | Fireflies (2026-12-27) |
| `VIBE_LOG_FLOAT` | `engine/vk_engine/water/water_fx.cpp` |  |  |
| `VIBE_LOG_FRAME_MS` | `engine/vk_engine.cpp` | VIBE_LOG_FRAME_MS=<file>: every frame's number, wall time (ms) and the eye's height, a line each (a frame-time trace; use it with VIBE_TEST_REALTIME) | Defects of the picture tour, second half (2026-12-10, agent "tourB") |
| `VIBE_LOG_FRAME_TIMES` | `engine/cpu_prof.cpp` |  | Streaming gardens and vehicle ground |
| `VIBE_LOG_GARDEN` | `engine/vk_engine/places/garden_world.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOG_GATES` | `engine/vk_engine/places/gates.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOG_GEOM` | `engine/vk_engine/places/castle_mesh.cpp` | VIBE_LOG_GEOM=<n>: every n frames, how much of the geometry on the card is finer than the picture asks for | One director for all streamers, and models in tiers of detail (2026-12-25) |
| `VIBE_LOG_GEOM_TOP` | `engine/vk_engine/places/castle_mesh.cpp` | VIBE_LOG_GEOM_TOP=<n>: with VIBE_LOG_GEOM, each source's n meshes that hold the most over what they need |  |
| `VIBE_LOG_GLASS` | `engine/vk_engine/render/glass.cpp` |  | Breakable glass, and the lenses of the sights (2026-11-26) |
| `VIBE_LOG_GPU_HITCH` | `engine/vk_engine/core/setup.cpp` |  | Woods and fast travel (2026-12-05, "forest"): measured on the owner's path, then fixed where the time was |
| `VIBE_LOG_GRASS` | `engine/vk_engine/nature/plant_gpu.cpp`, `engine/vk_engine/render/world_render.cpp` | VIBE_LOG_GRASS=1: the GPU grass's lists (every 60 frames) | Enhanced shrub rendering |
| `VIBE_LOG_GRASS_ROOT` | `engine/vk_engine/game_loop_test.cpp` |  | Water round of 2026-11-27: the stream's edge, a longer stream, relief, the sea's waves, a falling river, waterfalls |
| `VIBE_LOG_GRIP` | `engine/vk_engine/player_body.cpp`, `engine/vk_engine/npc_world.cpp` | VIBE_NPC_ONE_BY_ONE=1: people's poses finished one after the other on the main thread (as before 2027-01-02, to compare) | Human joint ranges, pops, the head's look (2026-12-08, agent "anim2") |
| `VIBE_LOG_GROUND_FX` | `engine/vk_engine/terrain/ground_fx.cpp` |  | The ground and the objects on it: paste, far colour, decals, debris (2026-11-26) |
| `VIBE_LOG_GROUND_SHAPES` | `engine/vk_engine/terrain/ground_shapes.cpp` | VIBE_LOG_GROUND_SHAPES=1: a line each time the ground shapes' windows round the camera are made again - shapes, bytes, microseconds | Step H: ground shapes by cell - no list in the shader (2026-12-09, agent "shapes") |
| `VIBE_LOG_GROUND_SUN` | `engine/vk_engine/render/ground_sun.cpp` |  | The sun's shadows: where the rays' time is (2026-11-24) |
| `VIBE_LOG_GUNFX` | `engine/vk_engine/player/gun_fx.cpp` | VIBE_LOG_GUNFX=1: once a second the live flashes, shots and strikes made | A shootout in the street: hiding, coming up, leaning out (2027-01-01) |
| `VIBE_LOG_GUNSFX` | `engine/vk_engine/player/gun_audio.cpp`, `engine/world_sound.cpp`, `engine/vk_engine/sound_env.cpp` | VIBE_LOG_GUNSFX=1: each shot heard (distance, echo, the layers' gains, level, delay, what is between), each pass-by, the surroundings each second; =2 also, o... | Weapon sounds: gunshots by distance and surroundings, bullets going past (2026-12-11, agent "gunsfx") |
| `VIBE_LOG_HEIGHTS` | `engine/vk_engine/player/tps.cpp` | VIBE_LOG_HEIGHTS=1: how tall the player stands against the people drawn near (by numbers). | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_LOG_HIGHWAY` | `engine/vk_engine/places/highway_furniture.cpp`, `engine/vk_engine/places/charts.cpp` |  | Highways: roads from a line (2026-11-22) |
| `VIBE_LOG_HILLS` | `engine/vk_engine/player/mbricks_player.cpp`, `engine/vk_engine/player_body.cpp` | VIBE_LOG_HILLS=1 also: every 15th frame the support, the lookup under his feet and 1 m ahead, and what the animator gets | The player's uniform; a held look (2026-12-11, agent "uniform"; protocol 54) |
| `VIBE_LOG_HITS` | `engine/vk_engine/car_hits.cpp`, `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/people/ragdoll.cpp` |  | Hit physics: bullets, cars, blasts (2026-12-03) |
| `VIBE_LOG_HOME_ROCKS` | `engine/vk_engine/nature/rock_formations_gpu.cpp` | where they are, for a test shot | World sound and live engines (2026-11-30) |
| `VIBE_LOG_HORN` | `engine/vk_engine/vehicles/car_horn.cpp` |  | The horn, haste in the rain, a crash is looked at (2026-12-26) |
| `VIBE_LOG_INIT` | `engine/vk_engine.cpp`, `engine/vk_engine/loader_screen.cpp`, `engine/vk_engine/places/world.cpp` +3 |  | The loading screen (2026-12-03) |
| `VIBE_LOG_JAM` | `engine/vk_engine/people/vehicle_space_world.cpp` | VIBE_LOG_JAM=1: the jam meter's line every 10 s of NPC time ([jam] hole at ...: queue, longest wait now, longest ever) | Kestrel Court's traffic, lights and crossings (2026-12-10, agent "cross") |
| `VIBE_LOG_JEEP` | `engine/vk_engine/vehicles/car_view.cpp`, `engine/vk_engine/vehicles/car_net.cpp` | VIBE_LOG_JEEP: every change of gear - from which engine speed, at what road speed, how hard the pedal was down | Engines and gearboxes: each kind of car its own (2026-11-25) |
| `VIBE_LOG_JEEP_CAM` | `engine/vk_engine/vehicles/car_view.cpp` |  | The view from the driver's seat (2026-12-26) |
| `VIBE_LOG_JEEP_NET` | `engine/vk_engine/vehicles/car_net.cpp` |  | Cars: drawn between physics steps, and on the network (2026-11-23, night) |
| `VIBE_LOG_JETS_EVERY` | `engine/vk_engine/vehicles/spacejets.cpp` | VIBE_LOG_JETS_EVERY=<s>: the [jets] trace of every aircraft in the air this often (default 10 s) | Air traffic: a plane once in a while (2026-12-08) |
| `VIBE_LOG_JET_MIX` | `engine/vk_engine/vehicles/pilot.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOG_JOBS` | `engine/jobs.cpp` | VIBE_LOG_JOBS=1: every 300 frames how long the frame's workers, long jobs and streaming ran per frame, and how long the frame waited for them | Who does what, and how to see it |
| `VIBE_LOG_LAMPS` | `engine/vk_engine/car_lamps.cpp`, `engine/vk_engine/core/descriptors.cpp`, `engine/vk_engine/fx.cpp` +1 | VIBE_LOG_LAMPS=1: where they stand and which way the road runs there - for test views | World sound and live engines (2026-11-30) |
| `VIBE_LOG_LANDING` | `engine/vk_engine/car_damage.cpp` | every landing of the driven car: how fast it met the ground, what the body met and what was dealt (car_landing.h) | Landings: what a jump costs (2026-12-05) |
| `VIBE_LOG_LANDMARKS` | `engine/vk_engine/places/landmarks.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOG_LANE` | `engine/vk_engine/places/lane_edge.cpp` |  | The lane's dry-stone wall and the river's plants (2026-11-25, late) |
| `VIBE_LOG_LENS` | `engine/vk_engine/render/lens_fx.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_LOG_LIE` | `engine/vk_engine/people/ragdoll.cpp` |  | Animation round 4 (2026-12-09, agent "anim4"): into and out of a high cab, a shot body that ended squatting |
| `VIBE_LOG_LIGHTS` | `engine/vk_engine/render/lights.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_LOG_LIMBS` | `engine/vk_engine/people/limb_guard.cpp` | VIBE_LOG_LIMBS=1: the limb guard's cost and work, every 600 frames | Shoulders, and no limb inside a body or what it touches (2026-12-07, agent "limbs") |
| `VIBE_LOG_LOADER` | `engine/vk_engine/loader_early.cpp` | VIBE_LOG_LOADER=1: a log line for every picture that comes on | The loading screen (2026-12-03) |
| `VIBE_LOG_LOD_AUDIT` | `engine/vk_engine/render/part_impostor.cpp` | VIBE_LOG_LOD_AUDIT=1: every 1200 frames, per building / list: parts, levels, triangles whole and coarsest, far-card candidates | World sound and live engines (2026-11-30) |
| `VIBE_LOG_LOGIC` | `engine/vk_engine/places/sector_events.cpp` | VIBE_LOG_LOGIC=1: what the places' rules ask for, and every 600 frames what running them costs | Logic: what happens in a place |
| `VIBE_LOG_LOOK` | `engine/vk_engine/game_loop_test.cpp` | VIBE_LOG_LOOK=<metres>: the spacing of the grid of ground heights; 20 m when it is just set | The station's shop: a new interior and its people (2026-12-26) |
| `VIBE_LOG_LP` | `engine/vk_engine/render/light_port.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_LOG_LYING` | `engine/vk_engine/npc_world.cpp` | VIBE_NPC_ONE_BY_ONE=1: people's poses finished one after the other on the main thread (as before 2027-01-02, to compare) | People: the plate at the neck, flickering skin, lying down (2026-12-06, night) |
| `VIBE_LOG_MAP` | `engine/vk_engine/ui/ui_map.cpp` | VIBE_LOG_MAP=1: the map's bakes (how long, how large) and what it gathered from the world | The map: a minimap and the full map on M (2026-12-07) |
| `VIBE_LOG_MBRICKS` | `engine/vk_engine/player/mbricks_player.cpp` | VIBE_LOG_MBRICKS=1: once a second what the player's MotionBricks does (state, weight, buffered seconds, call times, frame-thread cost) | `src/engine/vk_engine/` by topic |
| `VIBE_LOG_MBRICKS_HIPS` | `engine/vk_engine/player/mbricks_player.cpp` | VIBE_LOG_MBRICKS_HIPS=<file>: every frame the time, the wish, the drawn body's hips (world) and MotionBricks' weight and hand-overs, for the response times | `src/engine/vk_engine/` by topic |
| `VIBE_LOG_MEDIC` | `engine/vk_engine/people/medic_world.cpp` | VIBE_LOG_MEDIC / VIBE_LOG_ROADFIT: every line end and what it joins, and the check that every edge lies on asphalt | Hit locations and injuries |
| `VIBE_LOG_MEM` | `engine/vk_engine.cpp`, `engine/vk_engine/places/world.cpp` | VIBE_LOG_MEM=<n>, n >= 30: every n frames instead. | First start: shaders compile while you play |
| `VIBE_LOG_MESH_COOK` | `game/level.cpp` |  | Start-up: the timeline and what was done about it (2026-12-04) |
| `VIBE_LOG_MESH_LOD` | `engine/vk_engine/places/castle_mesh.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOG_NAV` | `engine/vk_engine/people/nav_glue.cpp` | VIBE_LOG_NAV=1: every tile's build time and a line of the nav's costs every 10 s | Navigation (2026-12-10; `src/nav`, `vk_engine/people/nav_glue.cpp`) |
| `VIBE_LOG_NET` | `engine/net/net.cpp`, `engine/vk_engine/net/multiplayer.cpp`, `engine/vk_engine/net/net_audit.cpp` +1 |  | `src/engine/vk_engine/` by topic |
| `VIBE_LOG_NET_CAR` | `engine/net/net.cpp` |  | Cars: drawn between physics steps, and on the network (2026-11-23, night) |
| `VIBE_LOG_NF` | `engine/vk_engine/nature/veg_stream.cpp`, `engine/vk_engine/terrain/land_map.cpp` |  | Walking, glass, debris, the control house's path (2026-11-27) |
| `VIBE_LOG_NPC` | `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/people/npc_hits.cpp`, `engine/town_voice.cpp` | and the moments somebody begins to sit down, get up, get in or out | Gestures around town |
| `VIBE_LOG_NPC_ANIM` | `engine/vk_engine/npc_anim_log.h` |  | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_LOG_NPC_ARMS` | `engine/vk_engine/npc_world.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_LOG_NPC_BODY` | `engine/vk_engine/vehicles/traffic_cars.cpp` |  | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_LOG_NPC_COST` | `engine/vk_engine/npc_world.cpp` |  | `src/engine/vk_engine/` by topic |
| `VIBE_LOG_NPC_FLOAT` | `engine/vk_engine/npc_world.cpp` |  | People a hand above the ground (2026-12-04) |
| `VIBE_LOG_NPC_GROUND` | `engine/vk_engine/vehicles/traffic_cars.cpp` |  | Cars, 2026-11-27: burnout, speed in the view, the seat view, the chase view in a roll, handling, NPC cars on the ground, snow, head lights by day |
| `VIBE_LOG_NPC_HOLD` | `engine/vk_engine/npc_world.cpp` | VIBE_LOG_NPC_HOLD=1: every second each armed NPC body near the eye - the animator's inputs, the sight pose's weight, each hand's distance from the gun's frame | Police who act: duty by wanted level, the pistol in the hands, the driver is the officer (2026-12-13, agent "police2") |
| `VIBE_LOG_NPC_ODD` | `engine/vk_engine/npc_world.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_LOG_NPC_SMOOTH` | `engine/vk_engine/npc_world.cpp` |  | The hospital and the ambulances (2026-12-01) |
| `VIBE_LOG_NPC_TURN` | `engine/vk_engine/npc_world.cpp` | VIBE_LOG_NPC_TURN=1: what the NPC bodies' way ahead costs, and a walker's whole animation update (every 600 frames) | Turning corners: a walker's way as a curve, and WalkAhead (2026-12-11, agent "turns") |
| `VIBE_LOG_OBJECTS` | `engine/vk_engine/places/objects.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOG_ODD_EACH` | `engine/vk_engine/people/odd_moves.h` |  |  |
| `VIBE_LOG_ODD_MOVES` | `engine/vk_engine/people/odd_moves.h` | VIBE_LOG_ODD_MOVES=<metres>: jerks, sliding feet, jumps of everybody that near, as drawn, by the clip that played (people/odd_moves.h) |  |
| `VIBE_LOG_ODD_WHO` | `engine/vk_engine/people/odd_moves.h` | VIBE_LOG_ODD_WHO=<body>: with it, this one's hips, head, elbows and hands in every picture (the body numbers are the same every run) |  |
| `VIBE_LOG_OFF_CPU` | `engine/thread_prio.cpp` | VIBE_LOG_OFF_CPU=<ms>: a watched stretch (tlas, +physics, the frame) that took that long logs how much of it its thread was running - the rest it waited or w... | Frame hitches on a busy machine: `tlas`, `+physics`, the traced trees (2026-12-10, agent "hitch", second part) |
| `VIBE_LOG_OUTDOOR` | `engine/vk_engine/places/outdoor.cpp` | VIBE_LOG_OUTDOOR=1: every 300 frames the CPU time and the parts drawn |  |
| `VIBE_LOG_OVERLAP` | `engine/vk_engine/jeep.cpp`, `engine/vk_engine/people/vehicle_space_world.cpp` |  | Tow trucks that ghost (item 26) |
| `VIBE_LOG_OVERLAP_DRAWN` | `engine/vk_engine/people/vehicle_space_world.cpp` | VIBE_LOG_OVERLAP_DRAWN=1: vehicles whose DRAWN outlines overlap (the views, not the space) - every pair as it begins, and a census | Tow trucks that ghost (item 26) |
| `VIBE_LOG_OWN_ENGINE` | `engine/vk_engine/vehicles/car_audio.cpp` | VIBE_LOG_OWN_ENGINE=1: the driven car's engine rules ten times a second (phase, gear, rpm, spark, limiter, pops, boost, cabin) with the recording's sample | The driven car's voice: cabin, shifts, limiter, pops, start and stop, the road, the echo (2026-12-12, agent "carsnd") |
| `VIBE_LOG_PAD` | `engine/vk_engine/player/aim_assist.cpp`, `engine/window.cpp` | VIBE_LOG_PAD=1: what the controller's table of the mode made of the pad, twice a second | People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35) |
| `VIBE_LOG_PAINT` | `engine/vk_engine/render/paint.cpp` |  | Painted markings (2026-12-11) |
| `VIBE_LOG_PARTICLES` | `engine/vk_engine/gpu_particles_gpu.cpp` |  | GPU particles (2026-12-01) |
| `VIBE_LOG_PARTY` | `engine/vk_engine/npc_world.cpp`, `levels/city/code/party_centre.cpp` | VIBE_LOG_PARTY=1: how far each drawn index fingertip (its last joint: some 2 cm short of the tip) is from what it should be on, twice a second | Afterglow, the party centre (2026-12-22) |
| `VIBE_LOG_PART_CULL` | `engine/vk_engine/render/mesh_part_cull.cpp` |  | Shoreside measurement on 18 December 2026 |
| `VIBE_LOG_PART_IMP` | `engine/vk_engine/render/part_impostor.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_LOG_PART_RECORD` | `engine/vk_engine/places/castle_mesh.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_LOG_PEBBLES` | `engine/vk_engine/vehicles/pebbles.cpp` | VIBE_LOG_PEBBLES=1: once a second - live, thrown, hits, CPU time | Pebbles off the wheels (2026-12-13, agent "pebbles") |
| `VIBE_LOG_PEEK` | `engine/vk_engine/player/peek.cpp` | VIBE_LOG_PEEK=1: each time the player leans out past something or comes up over it | Measured on real film (2027-01-01) |
| `VIBE_LOG_PHYS` | `engine/physics_world.cpp`, `engine/vk_engine/places/world.cpp` |  | Static colliders by cell (2026-12-01) |
| `VIBE_LOG_PIERS` | `engine/vk_engine/nature/rock_formations_gpu.cpp`, `engine/vk_engine/water/water_fx.cpp` | VIBE_LOG_PIERS=1: every 5 s the stones the water parts round within 25 m of the eye (and how many in all) |  |
| `VIBE_LOG_PILE` | `engine/vk_engine/npc_world.cpp` |  | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_LOG_PILOT` | `engine/vk_engine/vehicles/pilot.cpp` |  | GH-08 engine sound |
| `VIBE_LOG_PIPELINES` | `engine/vk_pipelines.cpp` |  | First start: shaders compile while you play |
| `VIBE_LOG_PLACE` | `engine/vk_engine/places/package_stream.cpp`, `engine/vk_engine/places/place_packages.cpp`, `engine/vk_engine/places/residential.cpp` | VIBE_LOG_PLACE=<id>[,<id>..]: those streamed place packages' streaming and every change of what is drawn of them, with part and triangle counts (`all`: every... | In the engine |
| `VIBE_LOG_PLACES` | `engine/vk_engine/places/castle_mesh.cpp`, `engine/vk_engine/places/highway_furniture.cpp`, `engine/vk_engine/places/package_stream.cpp` |  | Places stream (2026-12-04, second round of the start-up work) |
| `VIBE_LOG_PLACE_COST` | `engine/vk_engine/places/package_stream.cpp` | VIBE_LOG_PLACE_COST=1: every 600 frames what the streamed place packages cost the frame thread (microseconds a frame), how many are within reach, how many th... | Step 2: nothing far away costs at start-up; packages are found by coordinates |
| `VIBE_LOG_PLAN` | `engine/vk_engine/people/security_world.cpp` |  | 2026-12-25: the single stutter that waited for the traffic (`+npc-sim-wait`) |
| `VIBE_LOG_PLANET` | `engine/vk_engine/render/environment.cpp` | VIBE_LOG_PLANET=1: every 2 s what the planet has here and how much of the site's weather holds | The planet's own weather (2026-12-27) |
| `VIBE_LOG_PLANT_LISTS` | `engine/vk_engine/nature/plant_gpu.cpp` |  | Video memory, round 3 (2026-12-20, rmem3) |
| `VIBE_LOG_POLICE_VOICE` | `engine/vk_engine/people/police_voice.cpp` | VIBE_LOG_POLICE_VOICE=1: every line an officer says (who, his voice, the words, how far) and every one refused for want of its recording | Police voices: 144 recorded lines of 12 officers, heard in the world (2026-12-13, agent "polvoice") |
| `VIBE_LOG_POTHOLES` | `engine/vk_engine/vehicles/car_ground.cpp` | VIBE_LOG_POTHOLES=1: where every pothole of the city's roads is, once the car is first driven | Potholes |
| `VIBE_LOG_POWER` | `engine/vk_engine/places/power_lines.cpp`, `levels/city/code/power_station.cpp` | VIBE_LOG_POWER=1: the station's streaming, the lines' towers and spans, what the wires cost a frame | The power station and the power lines (2026-12-06) |
| `VIBE_LOG_PRIMS` | `engine/vk_engine/core/prim_stats.cpp` |  | Frame time round, 2026-12-08 (agent "fps1"): where a frame goes per scene, the trees, two kinds of hitch |
| `VIBE_LOG_QUARRY` | `levels/city/code/quarry.cpp` |  | The hospital and the ambulances (2026-12-01) |
| `VIBE_LOG_RACE` | `levels/city/code/race_game.cpp` | VIBE_LOG_RACE=1: the mini game's phases, every lap, a car put back, the crew's steps, the results | Northbank Cup |
| `VIBE_LOG_RAG_FLY` | `engine/vk_engine/people/ragdoll.cpp`, `engine/vk_engine/npc_world.cpp` |  | Vehicle impacts on pedestrians |
| `VIBE_LOG_RAM_OWNERS` | `engine/big_alloc_log.cpp` |  | `src/engine/vk_engine/` by topic |
| `VIBE_LOG_RECOIL` | `engine/vk_engine/player/combat.cpp` |  | Weapons, deaths, aircraft, the rocket on the network (2026-11-27) |
| `VIBE_LOG_REGIONS` | `engine/vk_engine/terrain/regions.cpp` |  | 5. Authoring |
| `VIBE_LOG_RIVER` | `engine/vk_engine/water/river_stream.cpp`, `engine/vk_engine/water/water_fx.cpp` |  | The lane's dry-stone wall and the river's plants (2026-11-25, late) |
| `VIBE_LOG_RIVER_SECTION` | `engine/vk_engine/game_loop_test.cpp` |  | The river reviewed: a natural channel - pools and riffles, point bars, cut banks, boulders by the bends (2026-11-27) |
| `VIBE_LOG_ROADFIT` | `engine/vk_engine/people/medic_world.cpp` | VIBE_LOG_MEDIC / VIBE_LOG_ROADFIT: every line end and what it joins, and the check that every edge lies on asphalt | The hospital and the ambulances (2026-12-01) |
| `VIBE_LOG_ROAD_PROBE` | `engine/vk_engine/places/highway_furniture.cpp` | VIBE_LOG_ROAD_PROBE=1: once, every road walked - the land as drawn against the road's surface, and steps under a car's wheels (bridges.cpp road_probe_log) | The south highway and its interchange (2026-11-30) |
| `VIBE_LOG_ROCKET_NET` | `levels/city/code/rocket.cpp` |  | Weapons, deaths, aircraft, the rocket on the network (2026-11-27) |
| `VIBE_LOG_ROCKS` | `engine/vk_engine/nature/rock_formations.cpp`, `engine/vk_engine/nature/rock_formations_gpu.cpp`, `engine/vk_engine/nature/rock_cliffs.cpp` +3 | Test aid: VIBE_LOG_ROCKS=1 lists the larger boulders near the castle. | Kestrel Court: marks, paint, the west gate (2026-12-11, agent "mall5") |
| `VIBE_LOG_ROCK_PLANTS` | `engine/vk_engine/nature/rock_plants.cpp` |  | Plants that hang over the rock (2027-01-01) |
| `VIBE_LOG_ROCK_POPS` | `engine/vk_engine/nature/rock_formations_gpu.cpp` | VIBE_LOG_ROCK_POPS=1: every rock that comes, goes or changes its mesh while it is over 4 pixels on the screen, and how tall it is there | Distant cliffs |
| `VIBE_LOG_SANDSTONE` | `engine/vk_engine/nature/rock_sandstone.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_LOG_SCENE_WALK` | `engine/vk_engine/player_body.cpp` | VIBE_LOG_SCENE_WALK=1: while a story scene has the player's body (seated, standing, walking), every 5 frames its trunk's lean to the side (the animator's pos... | The intro, part 2: the tower, the flashback (2026-12-13, agent "story2") |
| `VIBE_LOG_SEATED` | `engine/vk_engine/npc_world.cpp` | VIBE_LOG_SEATED=1 ("passenger"): once a second, every seated person within 8 m of the player - style, loop, layer, fidgets | Story and cutscenes (2026-12-10, agent "intro") |
| `VIBE_LOG_SEAT_BACK` | `engine/vk_engine/people/seat_back.cpp` | VIBE_LOG_SEAT_BACK=1: a line for everybody who has sat down - the seat and what is behind it |  |
| `VIBE_LOG_SEA_GRID` | `engine/vk_engine/water/water_grid.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_LOG_SEA_LIFE` | `engine/vk_engine/nature/plant_gpu.cpp` |  | The sea's shore and life: seaweed, the tidal zone, the strand line, gulls, fish (2026-12-01) |
| `VIBE_LOG_SEA_ROCKS` | `engine/vk_engine/nature/rock_formations.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_LOG_SECTORS` | `engine/vk_engine/places/far_sectors.cpp`, `engine/vk_engine/places/sectors.cpp` | VIBE_LOG_SECTORS=1: every round of the sectors' plan: how many sectors, how long on its worker | Sectors: a planet filled by rule and by anybody (2026-12-27) |
| `VIBE_LOG_SECURITY` | `engine/vk_engine/people/security_world.cpp` |  | The security centre: posts, who goes, the radio (2027-01-01) |
| `VIBE_LOG_SHADOW_CACHE` | `engine/vk_engine/render/sun_shadow.cpp` |  | The sun's shadows: where the rays' time is (2026-11-24) |
| `VIBE_LOG_SHADOW_CUT` | `engine/vk_engine/render/sun_shadow.cpp` |  | The sun's shadows: where the rays' time is (2026-11-24) |
| `VIBE_LOG_SHAKE` | `engine/vk_engine/render/world_render.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOG_SHARKS` | `engine/vk_engine/people/sharks.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOG_SHELVES` | `engine/vk_engine/places/objects.cpp` |  |  |
| `VIBE_LOG_SHOP` | `engine/vk_engine/places/shop_goods.cpp` |  | The mart's goods (2026-11-27) |
| `VIBE_LOG_SHOULDERS` | `engine/vk_engine/people/stances.cpp` | VIBE_LOG_SHOULDERS=1: from where on every outfit covers the tops of the shoulders | Clothes that stay outside (2027-01-01) |
| `VIBE_LOG_SIGNALS` | `engine/vk_engine/places/signals.cpp` |  | Traffic lights at the airfield's mouth (item 20) |
| `VIBE_LOG_SIGNS` | `engine/vk_engine/places/highway_furniture.cpp` |  | Island destinations and road signs |
| `VIBE_LOG_SIREN` | `engine/vk_engine/people/vehicle_space_world.cpp` |  | One space for every vehicle: no vehicle passes through another (2026-12-01) |
| `VIBE_LOG_SIT` | `engine/vk_engine/player/seat.cpp` | VIBE_LOG_SIT=1: sitting down, getting up, the stand place, the seats held for the players | The player on a seat: chairs, bar stools, sunbeds, towels (2026-12-10, agent "sit"; protocol 53) |
| `VIBE_LOG_SKY_LIGHT` | `engine/vk_engine/core/descriptors.cpp` |  | Forest shade |
| `VIBE_LOG_SLEEP` | `engine/vk_engine/player/sleep.cpp` | VIBE_LOG_SLEEP=1: say each phase of lying down, the night and getting up | People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35) |
| `VIBE_LOG_SMOKE` | `engine/vk_engine/car_smoke.cpp`, `engine/vk_engine/smoke_volume.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_LOG_SOLVER` | `engine/vk_engine/water/water_solver.cpp` |  | The local shallow-water solver, its foam particles, spray (2026-11-26, evening) |
| `VIBE_LOG_SOUND_CURVE` | `engine/vk_engine/vehicles/car_audio.cpp` | VIBE_LOG_SOUND_CURVE=1: the curves as a table (the one in docs/ARCHITECTURE.md "Sound in space"). | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_LOG_SOUND_OCCL` | `engine/audio.cpp`, `engine/vk_engine/sound_env.cpp` |  | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_LOG_SOUND_SPACE` | `engine/vk_engine/sound_env.cpp`, `engine/vk_engine/vehicles/car_audio.cpp` | - a pass-by read as numbers (VIBE_LOG_SOUND_SPACE=<n>, n > 1: every n-th frame; 1: every tenth). | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_LOG_SPARKS` | `engine/vk_engine/player/combat.cpp` | VIBE_LOG_SPARKS=1: each strike's sparks (material, count, speed, streak length) | Sparks of a shot, a bomb on a roof, a crater in paving (2026-12-04) |
| `VIBE_LOG_SPEAK_BODY` | `engine/vk_engine/player_body.cpp` | VIBE_LOG_SPEAK_BODY=1: while the player says a line in a talk, every 6 frames his stress, the nod and tilt (degrees), the move asked for and the animator's g... | Brows that are brows; the player's body speaks; the soldier's jaw (2026-12-10, agent "brows") |
| `VIBE_LOG_SPRAY` | `engine/vk_engine/water/water_spray.cpp` |  | The cliffs are photographed rock (2026-12-28) |
| `VIBE_LOG_SPREAD` | `engine/vk_engine/player/combat.cpp` |  | "I want to change ..." -> open this |
| `VIBE_LOG_STAIR_FEET` | `engine/vk_engine/player/stair_steps.cpp` | VIBE_LOG_STAIR_FEET=1: each step of the player's on a stair; every 5 s what looking for stairs costs |  |
| `VIBE_LOG_STATION` | `engine/vk_engine/people/custody_world.cpp`, `levels/city/code/station_detail.cpp` | VIBE_LOG_STATION=1: every 5 s the police cars' states at the station; every phase of a custody | Fine detail and music (2026-12-03) |
| `VIBE_LOG_STEPS` | `engine/vk_engine/core/game_loop.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOG_STORY` | `levels/city/code/story.cpp` | VIBE_LOG_STORY=1: a story scene logs its camera and actors once a second (=2: also the first bus and the eye every frame) | Story and cutscenes (2026-12-10, agent "intro") |
| `VIBE_LOG_STREAM` | `engine/vk_engine/water/water_fx.cpp`, `engine/water_course.cpp` |  | The stream, running water, rocks in the water (2026-11-26, later) |
| `VIBE_LOG_STREAM_BANKS` | `engine/vk_engine/places/world.cpp` |  | White water as lace, the stream's banks, the bed from scanned sets (2026-11-26, late) |
| `VIBE_LOG_STUCK` | `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/vehicles/traffic_cars.cpp` | VIBE_OLD_LEVEL=1: as before. VIBE_LOG_STUCK=1 says each car the old rule would have put under a deck. | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_LOG_SUN_HZ` | `engine/vk_engine/render/sun_horizon.cpp` |  | White water as lace, the stream's banks, the bed from scanned sets (2026-11-26, late) |
| `VIBE_LOG_SURF_WEIGHT` | `engine/vk_engine/water/water_fx.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_LOG_SWAY` | `engine/vk_engine/people/sway_people.cpp` | VIBE_LOG_SWAY=1: every 300 frames how many people's cloth and hair were simulated / carried, and the CPU time | Sway: loose cloth and long hair on spring bones (2026-12-09, agent "sway") |
| `VIBE_LOG_TABLE_HANDS` | `engine/vk_engine/npc_world.cpp` | who has a top before him: a table, a counter, a desk; the bar's keeper and who rests his hands also with the guard off | Animation round 3 (2026-12-09, agent "anim3"): an arm that snapped under a table, shot people "flying", the player in a talk |
| `VIBE_LOG_TALK` | `engine/vk_engine/people/talk.cpp` | VIBE_LOG_TALK: what the plain shot sees | Talking to people (2026-12-07) |
| `VIBE_LOG_TALK_ARMS` | `engine/vk_engine/people/talk_arms_log.h` | VIBE_LOG_TALK_ARMS=<metres>: arm joint speeds (peak, p95), clip changes and gestures per minute of who stands still that near, every 5 s | Animation round 3 (2026-12-09, agent "anim3"): an arm that snapped under a table, shot people "flying", the player in a talk |
| `VIBE_LOG_TAXI` | `engine/vk_engine/people/taxi_world.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_LOG_TERRAIN_BAKE` | `engine/vk_engine/terrain/terrain_bake.cpp` | VIBE_LOG_TERRAIN_BAKE: the running hash after each group of inputs, so a change can be NAMED | Defects of the picture tour, second half (2026-12-10, agent "tourB") |
| `VIBE_LOG_TERRAIN_PATCHES` | `engine/vk_engine/terrain/terrain_patches.cpp` |  | Advanced forest options |
| `VIBE_LOG_TEX_CACHE` | `engine/tex_cache.cpp` |  | Video memory and RAM: the report, BC7 at run time, the budget (2026-12-01) |
| `VIBE_LOG_TEX_MEM` | `engine/texture.cpp` |  | A release ships packed assets (2026-12-01) |
| `VIBE_LOG_TEX_STREAM` | `engine/vk_engine/core/tex_stream_gpu.cpp` |  | Texture streaming |
| `VIBE_LOG_THROUGH` | `engine/vk_engine/places/through_traffic.cpp` | VIBE_LOG_THROUGH=1: every 5 s how many cars are on the road between places and how long that is | People, roads and traffic of a place from outside (2026-12-28) |
| `VIBE_LOG_TLAS` | `engine/vk_engine/render/rt.cpp`, `engine/vk_engine/places/castle_mesh.cpp`, `engine/vk_engine/render/part_blas.cpp` +1 | VIBE_LOG_TLAS=1: how many parts each kind gives - the ray-tracing structure takes them by priority: rt.cpp | Advanced forest options |
| `VIBE_LOG_TOWER` | `levels/city/code/tower.cpp` |  | The tower's inside: working lifts, floor 33, Ritler's apartment (2026-12-13, agent "station") |
| `VIBE_LOG_TPS` | `engine/vk_engine/player/tps.cpp`, `engine/vk_engine/net/multiplayer.cpp` |  | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_LOG_TRACK` | `levels/city/code/race_track.cpp` | VIBE_LOG_TRACK=1: the race track's pieces and tiles in the log | The dirt race track (2026-12-04) |
| `VIBE_LOG_TRACKS` | `engine/vk_engine/render/post_fx.cpp`, `engine/vk_engine/terrain/grass_trail.cpp` | VIBE_LOG_TRACKS=1: every 120 frames the tracks' stamps - bodies, wheel stamps, the nearest car's speed (soil marks) | People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35) |
| `VIBE_LOG_TRAFFIC` | `engine/vk_engine/places/signals.cpp`, `engine/vk_engine/vehicles/car_audio.cpp`, `engine/vk_engine/vehicles/police_cars.cpp` |  | Cars strike cars; traffic that follows and overtakes; the military police (2026-11-25, night) |
| `VIBE_LOG_TYRES` | `engine/vk_engine/places/tyre_walls.cpp` | VIBE_LOG_TYRES=1: the tyre walls' wakes, breaks, rests, resets and what a car lost to them | The race track's tyre walls: loose tyres (2026-12-05, protocol 38) |
| `VIBE_LOG_VAULT` | `game/player.cpp` | VIBE_LOG_VAULT=<file>: while sprinting or jumping, why the player's vault did or did not begin (game/vault.h over_choice's reason) | `src/engine/vk_engine/` by topic |
| `VIBE_LOG_VEG` | `engine/world_props.cpp` | triangles of every tree / bush type, per detail bucket | Standing dead trees |
| `VIBE_LOG_VEGLOD` | `engine/veg_lod.h` |  | Forest shade |
| `VIBE_LOG_VRAM` | `engine/vk_engine.cpp`, `engine/vk_engine/car_damage.cpp`, `engine/vk_engine/core/mem_log.cpp` +4 |  | Video memory and RAM: the report, BC7 at run time, the budget (2026-12-01) |
| `VIBE_LOG_VRAM_TOP` | `engine/vk_engine/core/mem_log.cpp` |  | Video memory and RAM: the report, BC7 at run time, the budget (2026-12-01) |
| `VIBE_LOG_WALK` | `engine/vk_engine/core/game_loop.cpp` |  | Walking, glass, debris, the control house's path (2026-11-27) |
| `VIBE_LOG_WANTED` | `engine/vk_engine/people/wanted_world.cpp` | VIBE_LOG_WANTED=1: every 2 s each wanted player, the units, the shots | Military response |
| `VIBE_LOG_WATER` | `engine/vk_engine/water/water_fx.cpp` |  | The water reviewed (2026-11-26, late) |
| `VIBE_LOG_WATER_SIM` | `engine/vk_engine/water/water_sim.cpp` |  |  |
| `VIBE_LOG_WEATHER` | `engine/vk_engine/render/environment.cpp`, `engine/vk_engine/places/weather_shelter.cpp` | VIBE_LOG_WEATHER=1: the weather on surfaces once a second | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_LOG_WILD` | `engine/vk_engine/people/wildlife.cpp` |  |  |
| `VIBE_LOG_WM_CACHE` | `engine/vk_engine/core/wm_cache.cpp` |  |  |
| `VIBE_LOG_WORKS` | `engine/vk_engine/people/works_world.cpp` |  | Wrecks, recovery trucks, works vehicles that pass, engines that last (2026-12-05) |
| `VIBE_LOG_WORLD_SOUND` | `engine/world_sound.cpp` |  | Crawling and recovery |
| `VIBE_LOG_WVEG` | `engine/vk_engine/nature/veg_stream.cpp` | VIBE_LOG_WVEG=1: every two seconds, what the streamed woods hold. | World sound and live engines (2026-11-30) |
| `VIBE_LP_BOUNCE_ALBEDO` | `engine/vk_engine/render/light_port.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_LP_CONTACT` | `engine/vk_engine/render/light_port.cpp` |  | Nadia speaks as a MetaHuman (2026-12-08, agent "nadia") |
| `VIBE_LP_FAR_AO` | `engine/vk_engine/render/light_port.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_LP_LAMP_PICK` | `engine/vk_engine/render/lights.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_LP_LEAF_TINT` | `engine/vk_engine/render/light_port.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_LP_SCREEN_MARCH` | `engine/vk_engine/render/light_port.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_LP_SKY_RESCALE` | `engine/vk_engine/render/light_port.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_LTM_PLAIN` | `engine/vk_engine/render/post_fx.cpp` |  | Post effects after the reference game (2026-11-26) |
| `VIBE_LV_LAMPS` | `engine/vk_engine/render/light_vis.cpp` |  | The visibility pass (2026-12-05): shadow and occlusion rays before the lighting, by tiles, at the quarter rate |
| `VIBE_LV_QUARTER` | `engine/vk_engine/render/light_vis.cpp` | 0 / 1: the visibility pass at the quarter rate (one pixel of each 2 x 2 a frame) off / on, whatever the setting lv_quarter | People: the plate at the neck, flickering skin, lying down (2026-12-06, night) |
| `VIBE_LV_TILES` | `engine/vk_engine/render/light_vis.cpp`, `platform/macos/platform.cpp` | 0: the visibility pass off altogether (the lighting traces in its own pixels, as before 2026-12-05); 1: on at the full rate unless the quarter rate is on | The visibility pass (2026-12-05): shadow and occlusion rays before the lighting, by tiles, at the quarter rate |
| `VIBE_LYING_REST_FROM` | `engine/vk_engine/npc_world.cpp` | VIBE_LYING_REST_FROM=<frame>: somebody lying has the hands resting on the body / the bed only from that frame on (before: as until 2026-12-10; before / after... | People: the plate at the neck, flickering skin, lying down (2026-12-06, night) |
| `VIBE_MAP_UPLOAD_WAIT` | `engine/vk_engine/ui/ui_map.cpp` | VIBE_MAP_UPLOAD_WAIT=1: the old upload - the GPU drained, waited for (to compare) | Frame time round, 2026-12-08 (agent "fps1"): where a frame goes per scene, the trees, two kinds of hitch |
| `VIBE_MBRICKS_THREADS` | `anim/mbricks_planner.cpp` | VIBE_MBRICKS_THREADS=<n>: GGML's threads for the player's MotionBricks calls (default min(4, cores / 4), at least 1) | `src/engine/vk_engine/` by topic |
| `VIBE_MEADOW_MIN_PX` | `engine/veg_lod.h` |  | Levels of detail and shader builds |
| `VIBE_MEDIC_CAM` | `engine/vk_engine/people/medic_world.cpp` | VIBE_MEDIC_CAM=hold: the service stands still once the eye has been put by the work - a still to look at | The hospital and the ambulances (2026-12-01) |
| `VIBE_MEDIC_WOUND_ALL` | `engine/vk_engine/people/medic_world.cpp` |  | The hospital and the ambulances (2026-12-01) |
| `VIBE_MESH_LOD` | `engine/vk_engine/player_body.cpp` |  | MetaHuman people, stage 3d: hair in several groups, the bartender "nadia" (2026-12-08, agent "mh7") |
| `VIBE_MESH_LOD_PX` | `engine/vk_engine/part_lod.h` | VIBE_MESH_LOD_PX=<px>: the mesh levels' error allowed on the screen, over the setting mesh_lod_px | World sound and live engines (2026-11-30) |
| `VIBE_MESH_LOD_SHADOW` | `engine/vk_engine/part_lod.h` | VIBE_MESH_LOD_SHADOW=<x>: the sun map's level tolerance as a multiple of the camera's (1 = the camera's level) | World sound and live engines (2026-11-30) |
| `VIBE_MH` | `engine/vk_engine/player_body.cpp` | VIBE_MH=<0 none, 1 most, 2 all but uniforms>: MetaHuman people (settings people_mh) | Animation round 5 (2026-12-09, agent "anim5"): shot bodies thrown by their reaction clip, small people, arms in the air, the player's height |
| `VIBE_MH_BARTENDER` | `engine/vk_engine/player_body.cpp` | VIBE_MH_BARTENDER=0: the bartender stays MakeHuman (by default she is her MetaHuman, nadia) | MetaHuman people, stage 3d: hair in several groups, the bartender "nadia" (2026-12-08, agent "mh7") |
| `VIBE_MH_ID` | `engine/vk_engine/player_body.cpp` | VIBE_MH_ID=<identity>: every MetaHuman person is that one of the cast (the cast sheet's pictures) | MetaHuman people, stage 3b: dressed properly, their own colours (2026-12-08, agent "mh4c") |
| `VIBE_MH_JOB` | `engine/vk_engine/player_body.cpp` |  | People's kit leftovers: a police cap, pilots, women workers, the service pistol, the hero's wrist (2026-12-10, agent "kit") |
| `VIBE_MH_OLD_SIZE` | `engine/vk_engine/player_body.cpp` | VIBE_MH_OLD_SIZE=1: MetaHumans drawn at eye / 1.73 of the soldier, as before 2026-12-09 (to compare) | Animation round 5 (2026-12-09, agent "anim5"): shot bodies thrown by their reaction clip, small people, arms in the air, the player's height |
| `VIBE_MH_OUTFIT` | `engine/vk_engine/player_body.cpp` | VIBE_MH_OUTFIT=<k>: every MetaHuman wears outfit k of its identity (0 = the one it was made in) when it has that many | Made garments, round 2: a fitted shirt, a bartender's apron, outfits as their own axis (2026-12-09, agent "cloth2") |
| `VIBE_MOON_GAIN` | `engine/vk_engine/render/lens_fx.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_NAN_SHOW` | `engine/vk_engine/render/bloom.cpp`, `engine/vk_engine/render/frame.cpp` | VIBE_NAN_SHOW=1: a pixel that is not a finite number (NaN, inf) is shown red instead of being dropped - in the lit picture before the TAA (taa.frag) and in t... | Frame time: how to measure it, and the speed settings (state: 2026-11-21) |
| `VIBE_NAV_DEBUG` | `engine/vk_engine/people/nav_glue.cpp` | VIBE_NAV_DEBUG=1: the navmesh round the player drawn, its paths, cover, obstacles; tile build times in the log | Navigation (2026-12-10; `src/nav`, `vk_engine/people/nav_glue.cpp`) |
| `VIBE_NAV_TOUR` | `engine/vk_engine/game_loop_test.cpp`, `engine/vk_engine/people/nav_glue.cpp` | VIBE_TEST_RACE=run/quick/results/wreck/armed: a race at the dirt track run by hooks (levels/city/code/race_game.cpp); the camera's hold is off with it (and o... | Navigation (2026-12-10; `src/nav`, `vk_engine/people/nav_glue.cpp`) |
| `VIBE_NEON_LIGHT` | `engine/vk_engine/render/lights.cpp` | at 1 the diner's red tube still turned its whole room red at night | World sound and live engines (2026-11-30) |
| `VIBE_NET` | `engine/vk_engine/net/multiplayer.cpp` |  | Multiplayer (LAN) |
| `VIBE_NET_CAR_DELAYED` | `engine/net/net.cpp` | VIBE_NET_CAR_DELAYED=1: remote cars shown in the past, between two states, as before 2026-12-05 (to compare) | Remote cars: where they really are, which car it is, whose sky (2026-12-05) |
| `VIBE_NET_ID` | `engine/net/net.cpp` | VIBE_NET_ID=<n>: this id - tests: of two instances the lower one hosts | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_NET_JOIN` | `engine/vk_engine/net/multiplayer.cpp` | Join this LAN IPv4 address and UDP port without discovery or election. | Shared world and headless hosting |
| `VIBE_NET_KBIT` | `engine/vk_engine/net/server_world.cpp` | VIBE_NET_KBIT=<n>: each client's rate for the world's packets in kbit/s (64 unless set; server/replication.h set_budget) | LAN: what each player is told (2026-12-13, agent "netint"; protocol 57 - and 60: "The second round" at its end) |
| `VIBE_NET_LAG` | `engine/net/net.cpp` |  | Reproduce the load test |
| `VIBE_NET_LISTEN` | `engine/vk_engine/net/multiplayer.cpp` | Host the world on this LAN IPv4 address and UDP port without discovery. | Large multiplayer sessions |
| `VIBE_NET_LOSS` | `engine/net/net.cpp` |  | Reproduce the load test |
| `VIBE_NET_PLAYER_DELAYED` | `engine/net/net.cpp` | VIBE_NET_PLAYER_DELAYED=1: remote players on foot shown in the past, between two states, as before 2026-12-05 (to compare) | Remote cars: where they really are, which car it is, whose sky (2026-12-05) |
| `VIBE_NET_PORT` | `engine/net/net.cpp` |  | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_NET_TRACE_VIEW` | `engine/vk_engine/net/server_world.cpp` | VIBE_NET_TRACE_VIEW=<n>[,<n>..]: the host logs those views every step of the world's packets - as the world has them and as the clients are told them (a car ... | The second round: the players' states, the acceleration, haze, the notice (2026-12-13, agent "netint2"; protocol 60) |
| `VIBE_NO_AIRFIELD` | `engine/highway.cpp`, `engine/island_traffic.cpp`, `engine/vk_engine/npc_world.cpp` +2 | VIBE_NO_AIRFIELD=1: no airfield - no model, people or aircraft (the ground stays), no lights at its mouth | The airfield: a military airbase in the green valley north of the river (2026-11-27) |
| `VIBE_NO_AIRFIELD_CARS` | `engine/vk_engine/vehicles/car_models.cpp` | VIBE_NO_AIRFIELD_CARS=1: none of them (the airfield shows no vehicles then) | Every vehicle with wheels is drivable (2026-12-05, protocol 40) |
| `VIBE_NO_AIRFIELD_SIGNALS` | `engine/island_traffic.cpp`, `engine/vk_engine/places/signals.cpp` | VIBE_NO_AIRFIELD_SIGNALS=1: no traffic lights at the airfield's mouth (its turns give way, as before) | Traffic lights at the airfield's mouth (item 20) |
| `VIBE_NO_AIR_LIGHT` | `engine/vk_engine/places/package_stream.cpp` | VIBE_NO_AIR_LIGHT=1: the air over a city at night as dark as everywhere (to compare, to measure) | The light in the air at night |
| `VIBE_NO_AMBIENT` | `engine/vk_engine/sound_env.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_ARM_CLEAR` | `engine/vk_engine/player_body.cpp` | a free arm round this body's own trunk, not the soldier's: build_fit.h Trunk - VIBE_NO_ARM_CLEAR=1: without, to compare | Skeleton round (2026-12-08, agent "skel2"): seats, the women's arms, a shoulder, the ragdoll on its own joints, free arms |
| `VIBE_NO_ARM_HANG` | `engine/vk_engine/player_body.cpp` | VIBE_NO_ARM_HANG=1: a free hanging arm stays where the arm clearance and the limb guard pushed it (as before 2026-12-10, to compare) | The weapon holds, round 2: the gun comes to the arms, straight wrists, a lowered weapon (2026-12-10, agent "guns2") |
| `VIBE_NO_ARREST_SCENE` | `engine/vk_engine/people/arrest_world.cpp` | VIBE_NO_ARREST_SCENE=1: an arrest goes to its caption at once, without the cuffs (as before 2027-01-01, to compare) | Police who act: duty by wanted level, the pistol in the hands, the driver is the officer (2026-12-13, agent "police2") |
| `VIBE_NO_BALLOONS` | `levels/city/code/balloons.cpp` | VIBE_NO_BALLOONS=1: none |  |
| `VIBE_NO_BANK_STRIP` | `engine/vk_engine/water/water_wet.cpp` | water_bed.glsl: the bank's shingle / gravel / mud strip | Shores: bank strip, shore kit, calm margins; shaded grass; the stream's seam (2026-11-26, night 2) |
| `VIBE_NO_BARK_RELIEF` | `engine/vk_engine/bark_relief.h` | VIBE_NO_BARK_RELIEF=1: bark is flat under its picture, a trunk's outline smooth - the before picture | Levels of detail and shader builds |
| `VIBE_NO_BEACH` | `engine/island_traffic.cpp`, `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/player/animlab.cpp` +1 | no beach people, no evening at the bar and none of its own lamps (the model and the sand stay: VIBE_NO_PLACE=beach takes the package away) | Second pass (2026-12-06, evening): cars, lying down, music, the night, detail |
| `VIBE_NO_BEACH_CARS` | `engine/island_traffic.cpp` | VIBE_NO_BEACH_CARS=1: no cars for the beach's guests - everybody comes and goes on foot along the quarter's street | Second pass (2026-12-06, evening): cars, lying down, music, the night, detail |
| `VIBE_NO_BEACH_DANCE` | `engine/vk_engine/npc_world.cpp` | the beach bar's dancers and its DJ stand still | Third pass (2026-12-06, night): the bar's evening - music, lights, a crowd |
| `VIBE_NO_BEACH_MUSIC` | `levels/city/code/beach_music.cpp` | the bar's music is silent (the beat, the lights and the dancers go on) | Second pass (2026-12-06, evening): cars, lying down, music, the night, detail |
| `VIBE_NO_BEACH_SHOW` | `levels/city/code/beach.cpp` | the beach bar's rig is dark: no show lights, beams, flames | Third pass (2026-12-06, night): the bar's evening - music, lights, a crowd |
| `VIBE_NO_BED_RELIEF` | `engine/vk_engine/water/water_wet.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_NO_BED_TINT` | `engine/vk_engine/water/water_wet.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_NO_BLAST_DIRT` | `engine/vk_engine/terrain/blast_dirt.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_BLAS_COMPACT` | `engine/vk_engine/render/part_blas.cpp` | VIBE_NO_BLAS_COMPACT=1: the mesh parts' ray-tracing structures stay as built, not exchanged for compacted copies (to compare) | Video memory, December 2026 |
| `VIBE_NO_BLOCK_CUT` | `engine/vk_engine/places/package_stream.cpp` | VIBE_NO_BLOCK_CUT=1: a place's heavy material groups are not cut into room-sized blocks |  |
| `VIBE_NO_BODY_RT` | `engine/vk_engine/render/body_rt.cpp` |  | People: the plate at the neck, flickering skin, lying down (2026-12-06, night) |
| `VIBE_NO_BODY_SHADOW` | `engine/vk_engine/render/clutter_shadow.cpp` |  | MetaHuman people, stage 3c: the close-up flaws of the cast (2026-12-08, agent "mh6c") |
| `VIBE_NO_BODY_STOP` | `engine/vk_engine/car_hits.cpp` |  | Hit physics: bullets, cars, blasts (2026-12-03) |
| `VIBE_NO_BOOT_PREFETCH` | `engine/vk_engine/vehicles/car_stream.cpp`, `engine/vk_engine/player_body.cpp`, `engine/vk_engine/vehicles/car_models.cpp` |  |  |
| `VIBE_NO_BREAK` | `engine/vk_engine/places/package_stream.cpp`, `engine/vk_engine/places/roadside_break.cpp`, `engine/vk_engine/places/bridges.cpp` +1 | VIBE_NO_BREAK=1: nothing breaks (as before) | What breaks beside the road: signs, lamps, posts, the track's boards and bales (2026-12-04) |
| `VIBE_NO_BRIDGES` | `engine/highway.cpp` |  | Round of 2026-11-25, late: actions from text, the lane's end, the bridge-end strip, cliffs |
| `VIBE_NO_BRUNA_LITTER` | `engine/vk_engine/nature/plant_gpu.cpp` | VIBE_NO_BRUNA_LITTER=1: Mount Bruna without its loose stones and high plants, to compare | Loose stone and high plants on Bruna |
| `VIBE_NO_BUS_BAY` | `engine/highway.cpp`, `levels/city/code/city_roads.cpp` |  | Highways: roads from a line (2026-11-22) |
| `VIBE_NO_BUS_RIDERS` | `npc/npc.cpp` | VIBE_NO_BUS_RIDERS=1: nobody waits at the bus stops or rides (a film that wrecks one) |  |
| `VIBE_NO_CALM_MARGIN` | `engine/vk_engine/water/water_wet.cpp` | terrain_rm_main_water.glsl: flow and ripples calm toward the bank | Shores: bank strip, shore kit, calm margins; shaded grass; the stream's seam (2026-11-26, night 2) |
| `VIBE_NO_CALM_TALK` | `engine/talk_calm.h` | VIBE_NO_CALM_TALK=1: talk as before 2026-12-08 (the old gestures, turns, talkers' clips - to compare) | Calm talk (2026-12-08, agent "calm") |
| `VIBE_NO_CARRY` | `engine/vk_engine/vehicles/car_colliders.cpp` |  | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_NO_CAR_COLLIDE` | `engine/vk_engine/vehicles/car_crash.cpp` |  | Cars strike cars; traffic that follows and overtakes; the military police (2026-11-25, night) |
| `VIBE_NO_CAR_DAMAGE` | `engine/vk_engine/car_damage.cpp`, `engine/vk_engine/car_shot.cpp` |  | Cars: off-road springs, grip by the ground; damage - scratches, pieces that come off, dents (2026-11-27) |
| `VIBE_NO_CAR_DOORS` | `engine/vk_engine/vehicles/car_models.cpp` | the jeep is open-sided | Nobody walks through anything; car doors (2026-11-26) |
| `VIBE_NO_CAR_GLASS` | `engine/vk_engine/vehicles/car_models.cpp` |  |  |
| `VIBE_NO_CAR_HITS` | `engine/vk_engine/car_hits.cpp` |  | Hit physics: bullets, cars, blasts (2026-12-03) |
| `VIBE_NO_CAR_MINI` | `engine/vk_engine/vehicles/car_stream.cpp` | VIBE_NO_CAR_MINI=1: no car beyond the distance its parts are drawn to (to compare) | People and effects stream too (2026-12-24) |
| `VIBE_NO_CAR_PIECES` | `engine/vk_engine/vehicles/car_models.cpp` |  | Cars: off-road springs, grip by the ground; damage - scratches, pieces that come off, dents (2026-11-27) |
| `VIBE_NO_CAR_PIN` | `engine/vk_engine/people/ragdoll.cpp` | the seat belt: once, the moment it falls; VIBE_NO_CAR_PIN=1 leaves it loose in the cabin | Ragdolls (`vk_engine/people/ragdoll.cpp`, `PhysicsWorld::add_ragdoll`) |
| `VIBE_NO_CAR_SOUND` | `engine/vk_engine/vehicles/car_audio.cpp` |  | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_NO_CELLAR_SKIP` | `levels/city/code/party_centre.cpp` | VIBE_NO_CELLAR_SKIP=1: the outside is drawn round the club's cellar as before 2026-12-23 (to compare) |  |
| `VIBE_NO_CHR_OCCL` | `engine/vk_engine/render/chr_occl.cpp`, `engine/vk_engine/render/mesh_part_cull.cpp` | VIBE_NO_CHR_OCCL=1: as before (only what stands still is tested). | Cluster LOD (Nanite-style) - rocks |
| `VIBE_NO_CHUNK_TIERS` | `engine/vk_engine/places/castle_mesh.cpp`, `engine/vk_engine/places/highway_furniture.cpp`, `engine/vk_engine/places/package_stream.cpp` +1 | VIBE_NO_CHUNK_TIERS=1: a place's blocks are held whole, as before the chunk store | One director for all streamers, and models in tiers of detail (2026-12-25) |
| `VIBE_NO_CLEAN_SEAMS` | `engine/vk_engine/vehicles/car_models.cpp` | and the hole it leaves - has a straight edge. VIBE_NO_CLEAN_SEAMS=1: the triangles as they are) | The cage car, fifth round: seams, dents from the physics, tripping, smoke (2026-11-27) |
| `VIBE_NO_CLIFF_EDGE` | `engine/vk_engine/nature/rock_cliffs.cpp` | the crags without the broken rock along their edge, as until 2027-01-01 (to compare) | The cliffs are photographed rock (2026-12-28) |
| `VIBE_NO_CLIFF_WALLS` | `engine/vk_engine/nature/rock_formations_gpu.cpp`, `engine/vk_engine/nature/rock_bake.cpp`, `engine/vk_engine/nature/rock_cliffs.cpp` +1 |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_NO_CLUSTERS` | `engine/vk_engine/nature/vegetation.cpp`, `engine/vk_engine/render/cluster_draw.cpp`, `platform/macos/platform.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_NO_CLUSTER_OCCL` | `engine/vk_engine/render/cluster_draw.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_NO_CLUTTER_SHADOW` | `engine/vk_engine/render/clutter_shadow.cpp` | A/B test hook |  |
| `VIBE_NO_COMERS` | `levels/city/code/party_centre.cpp` | nobody comes and goes at the club (party_comers.h; to measure) |  |
| `VIBE_NO_COMMUTE` | `engine/island_traffic.cpp`, `engine/vk_engine/places/residential.cpp`, `engine/vk_engine/player/animlab.cpp` |  | The commuters: cars that drive to the tower, park, and go in (2026-12-01) |
| `VIBE_NO_CRASHFX` | `engine/vk_engine/car_crashfx.cpp` | no scrape sparks, no engine fires (the damage's glass and wheels stay) | Crash spectacle: wheels off, glass, sparks, engine fires (2026-12-05) |
| `VIBE_NO_CRASH_SOUND` | `engine/vk_engine/car_damage.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_CROSSINGS` | `engine/vk_engine/places/crossings.cpp` | VIBE_NO_CROSSINGS=1: no crossing is controlled - nobody waits at a kerb, no car is held for a walker | Kestrel Court's traffic, lights and crossings (2026-12-10, agent "cross") |
| `VIBE_NO_CROWD` | `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/player/animlab.cpp` |  | People in the pavilion and on the launch pad; the walk that read as the walking dead (2026-11-26) |
| `VIBE_NO_CURTAIN` | `engine/vk_engine/water/water_spray.cpp` |  | The station river (2026-12-24) |
| `VIBE_NO_CUT_ROCK` | `engine/vk_engine/nature/rock_cliffs.cpp` | the roads' cuttings as bare ground or the hill's own walls, as until 2027-01-01 (to compare) | The cliffs are photographed rock (2026-12-28) |
| `VIBE_NO_DANCE_CLIPS` | `engine/vk_engine/npc_world.cpp` | the bar's people as before: the procedural dance, the talking hand | Fourth pass (2026-12-07): dance clips on the beat, groups that talk |
| `VIBE_NO_DEATH_CLIPS` | `engine/vk_engine/npc_world.cpp` |  | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_NO_DECK_CUT` | `engine/vk_engine/nature/veg_stream.cpp` | VIBE_NO_DECK_CUT=1: grass grows through boardwalks and decks again (the footprints are not cut out of the near ground's bake: a before / after picture) | No grass on a boardwalk: ground cover footprints (2026-12-06, late) |
| `VIBE_NO_DIRECTOR` | `engine/vk_engine.cpp` | VIBE_NO_DIRECTOR=1: no looking ahead and no shared budget (to compare). | One director for all streamers, and models in tiers of detail (2026-12-25) |
| `VIBE_NO_DIRT_MOUTH` | `levels/city/code/city_roads.cpp`, `engine/highway.cpp` | ... and the race track's access road where it leaves its road (kDirtMouth, as the quarry's; VIBE_NO_DIRT_MOUTH=1: none). | Roads: low lamps, the roadside, the dirt road and its mouth (2026-12-03) |
| `VIBE_NO_DOGS` | `engine/vk_engine/people/wildlife.cpp` | VIBE_NO_DOGS=1: no dogs on a lead |  |
| `VIBE_NO_DOORS` | `engine/vk_engine/places/doors.cpp` |  | Doors, asphalt on a mesh, feet on the drawn land (2026-12-04) |
| `VIBE_NO_DRAPE` | `engine/vk_engine/people/drape_people.cpp` | VIBE_NO_DRAPE=1: nobody's clothes are simulated on the card (as they are skinned) | Cloth that is simulated (2027-01-02) |
| `VIBE_NO_DUCKS` | `engine/vk_engine/places/ducks.cpp` | VIBE_NO_DUCKS=1: none (places/ducks.cpp) | Ducks (2026-12-27) |
| `VIBE_NO_EARLY_SHADERS` | `engine/vk_engine.cpp` | Set to defer shader preparation until the world assets are ready. | The first-ever start, second round: 64 s -> 52 s (2026-12-04) |
| `VIBE_NO_ENTRY` | `engine/vk_engine/car_entry.cpp` |  | Getting in and out of a car; a passenger who shoots (2026-11-27) |
| `VIBE_NO_FACE_SHAPES` | `engine/vk_engine/people/face_morph.cpp` | VIBE_NO_FACE_SHAPES=1: no face shapes (the bones and the shader's pushes, as before 2026-12-07) | People who look like people; what people carry (2026-11-27) |
| `VIBE_NO_FAR_CLIFFS` | `engine/vk_engine/nature/rock_formations_gpu.cpp` | VIBE_NO_FAR_CLIFFS=1: rock walls on steep ground within home's 16 km only, as before 2026-12-30 (to compare) | Grass, flowers, stones and rock walls beyond 16 km (2026-12-30) |
| `VIBE_NO_FAR_CRATERS` | `engine/vk_engine/terrain/craters.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_FAR_OBJECT_SHADOW` | `engine/vk_engine/render/far_object_shadow.cpp`, `platform/macos/platform.cpp` |  | Far shadows of buildings (2026-12-20, "rlook") |
| `VIBE_NO_FAR_SECTORS` | `engine/vk_engine/places/far_sectors.cpp` | VIBE_NO_FAR_SECTORS=1: no place is seen from further off than its real models are drawn | Places seen from far away (2026-12-28) |
| `VIBE_NO_FAR_TURF` | `engine/vk_engine/nature/plant_gpu.cpp` | VIBE_NO_FAR_TURF=1: grass clumps, plants and loose stones within home's 16 km only, as before 2026-12-30 (to compare) | Grass, flowers, stones and rock walls beyond 16 km (2026-12-30) |
| `VIBE_NO_FFT` | `engine/vk_engine/water/water_sim.cpp`, `engine/vk_engine/water/water_fx.cpp` |  | The water after the reference game, second round: one set of wave functions (2026-11-26, evening) |
| `VIBE_NO_FIELD_TINT` | `engine/vk_engine/core/descriptors.cpp` | placement puts the meadow (plant_gpu.cpp: home's chart only). VIBE_NO_FIELD_TINT=1: none. | Levels of detail and shader builds |
| `VIBE_NO_FINE_GROUND` | `engine/vk_engine/terrain/fine_ground.cpp` | VIBE_NO_FINE_GROUND=1: the small stones stand on the 1 m heights alone, most of them under the drawn ground on rough hills (to compare) | Small stones on every bare patch, on the ground as drawn (2026-12-28) |
| `VIBE_NO_FINGER_TRACKS` | `anim/character_animator.cpp` |  |  |
| `VIBE_NO_FINGER_WRAP` | `engine/vk_engine/player_body.cpp` | VIBE_NO_FINGER_WRAP=1: the support fingers as the animator closed them on the canonical skeleton, not again on the body's own fingers (as before 2026-12-10, ... | Human joint ranges, pops, the head's look (2026-12-08, agent "anim2") |
| `VIBE_NO_FIREFLIES` | `engine/vk_engine/places/fireflies.cpp` | VIBE_NO_FIREFLIES=1: none (places/fireflies.cpp) | Fireflies (2026-12-27) |
| `VIBE_NO_FLASH_SHADOWMAP` | `engine/vk_engine/core/descriptors.cpp` | A/B test hook |  |
| `VIBE_NO_FLORA` | `engine/flora_community.h` | VIBE_NO_FLORA=1: no wild flora (plant_gpu.cpp gives its lists no room; the far turf no flower colour) | The wild flora: plant communities over the procedural world (2026-12-13, agent "flora") |
| `VIBE_NO_FLYOVER_ABUTMENTS` | `engine/vk_engine/places/bridges.cpp` | VIBE_NO_FLYOVER_ABUTMENTS=1: no concrete block under a flyover's foot (the bare end of the ramp's shelf, to compare) | Terrain leftovers: the flyover's foot, the deck's ends, a sign's far card (2026-12-12, agent "terr3", second round) |
| `VIBE_NO_FOAM_DRIFT` | `engine/vk_engine/water/water_solver.cpp` | the long-lived drift foam: water_solver.comp z | The local shallow-water solver, its foam particles, spray (2026-11-26, evening) |
| `VIBE_NO_FOAM_LIFT` | `engine/vk_engine/water/water_wet.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_NO_FOAM_PARTICLES` | `engine/vk_engine/water/water_solver.cpp` |  | The local shallow-water solver, its foam particles, spray (2026-11-26, evening) |
| `VIBE_NO_FOG_HISTORY` | `engine/vk_engine/render/atmosphere.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_NO_FOG_LIGHTS` | `engine/vk_engine/render/atmosphere.cpp` | VIBE_NO_FOG_LIGHTS=1: the same as VIBE_FOG_LIGHTS=0 - no lamps, beams or flashes in the air | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_NO_FOOT_GROUND` | `engine/vk_engine/npc_world.cpp` |  | People a hand above the ground (2026-12-04) |
| `VIBE_NO_FOOT_RELIEF` | `engine/vk_engine/npc_world.cpp` |  | Doors, asphalt on a mesh, feet on the drawn land (2026-12-04) |
| `VIBE_NO_FP_BODY` | `engine/vk_engine/player_body.cpp` | VIBE_NO_FP_BODY=1: the player's own view draws the body everybody sees, not the one with the sleeves' ends pulled back (mh_<who>_body_fp_lod0) | People's kit leftovers: a police cap, pilots, women workers, the service pistol, the hero's wrist (2026-12-10, agent "kit") |
| `VIBE_NO_FP_CONVERGE` | `engine/vk_engine/player/tps.cpp` | VIBE_NO_FP_CONVERGE=1: the weapon in the player's own view is held parallel to the view (as before 2026-12-10), its bore not through the crosshair's point | Human joint ranges, pops, the head's look (2026-12-08, agent "anim2") |
| `VIBE_NO_FX_FOG` | `engine/vk_engine/render/post_fx.cpp` | VIBE_NO_FX_FOG=1: off for this run without touching the saved setting | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_NO_GANNET_ROCKS` | `engine/vk_engine/nature/rock_formations.cpp` | VIBE_NO_GANNET_ROCKS=1: without its stacks, blocks and armour stone | Island geology |
| `VIBE_NO_GARDEN` | `engine/vk_engine/places/garden_world.cpp`, `engine/vk_engine/player/animlab.cpp` | a tree or a bush of the woods, planted by hand: lit, moved and coloured as they are | World sound and live engines (2026-11-30) |
| `VIBE_NO_GATES` | `engine/vk_engine/places/gates.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_GIANT_BOULDERS` | `engine/vk_engine/nature/rock_formations.cpp` |  | Giant boulders (2026-12-24) |
| `VIBE_NO_GLIDERS` | `levels/city/code/gliders.cpp` | VIBE_NO_GLIDERS=1: none |  |
| `VIBE_NO_GORE_PAVING` | `engine/vk_engine/places/bridges.cpp` |  | Junctions, measured: every mouth by rule, the tower's T, gores, pavements (2026-12-11, agent "junctions") |
| `VIBE_NO_GPU_DECALS` | `engine/vk_engine/render/gpu_decals.cpp` |  | Shader size |
| `VIBE_NO_GPU_MAP` | `engine/vk_engine/core/mem_log.cpp` | VIBE_NO_GPU_MAP=1: no table of what is where in video memory (the device-fault dump then names nothing) | The second machine (AMD): revalidation and the checklist (2026-12-04) |
| `VIBE_NO_GPU_PARTICLES` | `engine/gpu_particles.cpp`, `engine/vk_engine/gpu_particles_gpu.cpp` |  | Levels of detail and shader builds |
| `VIBE_NO_GPU_RAIN` | `engine/vk_engine/fx.cpp` | rain on the GPU: engine/rain_params.h; VIBE_NO_GPU_RAIN=1: none at all, to measure what it costs | Rain at night: lit by the lamps, splashes, lamps in the wet road (2026-12-13, agent "rain") |
| `VIBE_NO_GRASS_SHADOW` | `engine/vk_engine/render/clutter_shadow.cpp` | VIBE_NO_GRASS_SHADOW=1: none; VIBE_GRASS_SHADOW=1: the long tufts only, 2: the near map only. | Levels of detail and shader builds |
| `VIBE_NO_GRASS_TRAIL` | `engine/vk_engine/terrain/grass_trail.cpp`, `platform/macos/platform.cpp` | no trodden grass | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_NO_GROUND_CONTACT_AO` | `engine/vk_engine/core/descriptors.cpp` | VIBE_NO_GROUND_CONTACT_AO=1: no shade on the ground round a stone's foot (deferred_lighting.frag, ground_contact_ao.glsl; the stone carpet, round 2). Off too... | The stone carpet, round 2: never over the drawn ground, shadows, the ground round a stone (2026-12-13, agent "stones2") |
| `VIBE_NO_GROUND_DEBRIS` | `engine/vk_engine/core/settings.cpp` |  | The ground and the objects on it: paste, far colour, decals, debris (2026-11-26) |
| `VIBE_NO_GROUND_DECALS` | `engine/vk_engine/core/settings.cpp` |  | The ground and the objects on it: paste, far colour, decals, debris (2026-11-26) |
| `VIBE_NO_GROUND_DETAIL` | `engine/vk_engine/render/ssdm.cpp` |  | Levels of detail and shader builds |
| `VIBE_NO_GROUND_LAYERS` | `engine/vk_engine/core/descriptors.cpp` | VIBE_NO_GROUND_LAYERS=1: no rock / scree / turf scans, no grain over the baked ground. Not "as before": the loose stones keep their new shapes (terrain_rm_ma... | The ground close up: material layers (2026-12-09, agent "ground2") |
| `VIBE_NO_GROUND_LSD` | `engine/vk_engine/core/settings.cpp` |  | The ground and the objects on it: paste, far colour, decals, debris (2026-11-26) |
| `VIBE_NO_GROUND_PASTE` | `engine/vk_engine/core/settings.cpp` |  | The ground and the objects on it: paste, far colour, decals, debris (2026-11-26) |
| `VIBE_NO_GROUND_READ` | `engine/vk_engine/water/terrain_water_pass.cpp` |  | The terrain in passes: hit, ground, water (2026-11-27) |
| `VIBE_NO_GROUND_RELIEF` | `engine/vk_engine/core/descriptors.cpp`, `engine/vk_engine/nature/plant_gpu.cpp`, `engine/vk_engine/places/objects.cpp` | VIBE_NO_GROUND_RELIEF=1: no hummocks, worn earth, dried mud, mole hills, burrows or outcrops on the open ground (terrain_rm_ground_relief.glsl) | The open ground close up: hummocks, cracks, holes, outcrops (2026-12-12, agent "ground") |
| `VIBE_NO_GROUND_VT` | `engine/vk_engine/terrain/terrain_bake.cpp` |  | Levels of detail and shader builds |
| `VIBE_NO_GUARD_EASE` | `engine/vk_engine/people/limb_guard.cpp` | VIBE_NO_GUARD_EASE=1: the limb guard's correction as each frame's pose gives it, not eased in time (as before 2026-12-09, to compare) | Animation round 3 (2026-12-09, agent "anim3"): an arm that snapped under a table, shot people "flying", the player in a talk |
| `VIBE_NO_GUN_RT` | `engine/vk_engine/render/gun_rt.cpp` | VIBE_NO_GUN_RT=1: people's guns are not in the ray-traced scene, as before 2027-01-02 (to compare) | Shadows that start at the shoe; guns in the shadow (2027-01-02) |
| `VIBE_NO_HAND_HOLD` | `engine/vk_engine/player_body.cpp` | VIBE_NO_HAND_HOLD=1: the joint limits may take a held hand off its grip (as 2026-12-08, to compare) | Human joint ranges, pops, the head's look (2026-12-08, agent "anim2") |
| `VIBE_NO_HEATH` | `engine/heath.h` | VIBE_NO_HEATH=1: no heath - no plume grass, heather or tussocks, the turf and the ground as before (A/B, timings) | The heath: red and purple grassland by the dirt tracks (2026-12-06) |
| `VIBE_NO_HEAT_SHIMMER` | `engine/vk_engine/render/lens_fx.cpp` | VIBE_NO_HEAT_SHIMMER=1: no shimmer at all (no sources, no hot road). | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_NO_HEIGHT_SPLIT` | `engine/vk_engine/places/world_textures.cpp` | VIBE_NO_HEIGHT_SPLIT=1: the normal maps keep their height in the alpha (one RGBA8 / BC7 map, as before 2026-12-05) | Video memory and RAM, and loading stalls (2026-12-05) |
| `VIBE_NO_HIGH_SKIP` | `engine/vk_engine/nature/plant_gpu.cpp` | 30 m for what stands on a slab over the land. VIBE_NO_HIGH_SKIP=1: placed as before | 2026-12-30: small steps that ran whole every frame |
| `VIBE_NO_HILL_PULLOUT` | `engine/highway.cpp`, `levels/city/code/city_roads.cpp` | VIBE_NO_HILL_PULLOUT=1: the hill track without its pull-out; its cars then stand nowhere special | The hill track: a dirt track carved into the slope (2026-12-04) |
| `VIBE_NO_HILL_TRACK` | `engine/vk_engine/vehicles/car_models.cpp`, `engine/highway.cpp`, `levels/city/code/city_roads.cpp` | VIBE_NO_HILL_TRACK=1: no hill track - its ground, bridge, pull-out and cars - as before 2026-12-04 | Remote cars: where they really are, which car it is, whose sky (2026-12-05) |
| `VIBE_NO_HIT_ALBEDO` | `engine/vk_engine/render/light_port.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_NO_HIZ` | `engine/vk_engine/nature/vegetation.cpp`, `engine/vk_engine/terrain/terrain_patches.cpp` |  | What culling does and what is left in it (2026-12-23) |
| `VIBE_NO_HOLD_ON` | `engine/vk_engine/people/hold_on.cpp` | VIBE_NO_HOLD_ON=1: over stairs and into a bus as over a floor, the arms hanging (to compare) | GH-08 regional jet |
| `VIBE_NO_HOLES` | `engine/vk_engine/people/security_world.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_HOME_DRESS` | `engine/vk_engine/npc_world.cpp` | VIBE_NO_HOME_DRESS=1: beach guests keep their beachwear everywhere (as before 2026-12-11) | The dress rules: who is seen where in what; the cast's self-check (2026-12-10, agent "castfix") |
| `VIBE_NO_HOME_ROCK_TOPS` | `engine/vk_engine/nature/rock_formations_gpu.cpp` | grows on a boulder or on a clint), one texel wider than they are. VIBE_NO_HOME_ROCK_TOPS=1: as before. | World sound and live engines (2026-11-30) |
| `VIBE_NO_HORN` | `engine/vk_engine/vehicles/car_horn.cpp` |  |  |
| `VIBE_NO_HOSPITAL` | `levels/city/code/city_roads.cpp`, `engine/highway.cpp`, `engine/vk_engine/npc_world.cpp` +1 | nearest the gate in the middle of the hospital plot's east edge. VIBE_NO_HOSPITAL=1: none. | The hospital and the ambulances (2026-12-01) |
| `VIBE_NO_INSECTS` | `engine/vk_engine/places/insects.cpp` | VIBE_NO_INSECTS=1: none (butterflies, bumblebees) |  |
| `VIBE_NO_INTERCHANGE` | `levels/city/code/city_roads.cpp`, `engine/highway.cpp` |  | The south highway and its interchange (2026-11-30) |
| `VIBE_NO_JET_ROAR` | `engine/vk_engine/vehicles/pilot.cpp`, `engine/vk_engine/vehicles/spacejets.cpp` | and its share of the recordings' roar, followed. VIBE_NO_JET_ROAR=1: the engine alone, as before. | World sound and live engines (2026-11-30) |
| `VIBE_NO_JET_SHADOWS` | `levels/city/code/airfield.cpp` |  | The aircraft: exhaust and afterburner, wheels and struts, shadows (2026-11-27, night) |
| `VIBE_NO_JINGLE` | `engine/jingle.cpp`, `engine/vk_engine/loader_early.cpp` | VIBE_NO_JINGLE=1: no signature tune (start, busted, back again) | The signature tune: start, busted, back again (2026-12-13, agent "jingle") |
| `VIBE_NO_JOINT_LIMITS` | `engine/vk_engine/player_body.cpp` | VIBE_NO_JOINT_LIMITS=1: the drawn pose is not clamped into the human joint ranges (to compare) | Human joint ranges, pops, the head's look (2026-12-08, agent "anim2") |
| `VIBE_NO_JOIN_FIT` | `engine/vk_engine/places/join_shots.cpp` | VIBE_NO_JOIN_FIT=1: a model's paving lies on the road as its script laid it (the lip, to compare) | Road joins, fifth look: measured (2026-12-04) |
| `VIBE_NO_JUNCTION` | `levels/city/code/city_roads.cpp`, `engine/highway.cpp` |  | The castle lane: one lane of asphalt along the river, its bridge, rocks and car park (2026-11-25) |
| `VIBE_NO_KEEP_CLEAR` | `engine/vk_engine/places/signals.cpp` | VIBE_NO_KEEP_CLEAR=1: the public road's ways enter the box whatever stands beyond it | Kestrel Court's traffic after the third round: far poles, refuges, open aisles, squared bays (2026-12-10, agent "cross2") |
| `VIBE_NO_KEPT_GROUND` | `engine/kept_ground.h` | VIBE_NO_KEPT_GROUND=1: the ground beside roads and between buildings is open country's (a before / after picture) | Kept ground: beside roads and between buildings (2026-12-27) |
| `VIBE_NO_KITES` | `levels/city/code/kites.cpp` | VIBE_NO_KITES=1: none |  |
| `VIBE_NO_LADDER` | `npc/commute.cpp`, `npc/npc_traffic.cpp` | VIBE_NO_LADDER=1: the jam ladder off (turn / back up / park and walk by patience) - for a count without it | The jam ladder: nobody waits for ever at a hole (2026-12-05) |
| `VIBE_NO_LAFAN` | `engine/vk_engine/player/lafan_prep.cpp` |  | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_NO_LAFAN_FETCH` | `engine/vk_engine/player/lafan_prep.cpp` |  | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_NO_LAMP_GLINT` | `engine/vk_engine/water/water_wet.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_NO_LAMP_SHADOWMAP` | `engine/vk_engine/core/descriptors.cpp` | A/B test hook |  |
| `VIBE_NO_LAMP_STREAK` | `engine/vk_engine/car_lamps.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_LANDMARKS` | `engine/vk_engine/places/landmarks.cpp`, `engine/vk_engine/player/animlab.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_LAND_LIE` | `engine/vk_engine/nature/veg_stream.cpp`, `engine/vk_engine/terrain/land_map.cpp`, `engine/world_props.cpp` | VIBE_NO_LAND_LIE=1: what grows and the ground's colour without the lie of the land, to compare | How it is kept |
| `VIBE_NO_LANE` | `engine/highway.cpp`, `levels/city/code/city_roads.cpp` |  | Round of 2026-11-25, late: actions from text, the lane's end, the bridge-end strip, cliffs |
| `VIBE_NO_LANE_FORMATIONS` | `engine/vk_engine/nature/rock_formations.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_NO_LANE_ROCKS` | `engine/vk_engine/places/lane_edge.cpp` |  | The castle lane: one lane of asphalt along the river, its bridge, rocks and car park (2026-11-25) |
| `VIBE_NO_LAUNCH_MOUTH` | `engine/highway.cpp`, `levels/city/code/city_roads.cpp` | VIBE_NO_LAUNCH_MOUTH=1: none (as before). | Road joins, second look (2026-12-04) |
| `VIBE_NO_LAYOUT_CHECK` | `engine/vk_engine/core/descriptors.cpp` |  | The second machine (AMD): revalidation and the checklist (2026-12-04) |
| `VIBE_NO_LEAN_CLIP` | `engine/vk_engine/car_entry.cpp` |  |  |
| `VIBE_NO_LIE_RELIEF` | `engine/vk_engine/people/ragdoll.cpp` |  | Doors, asphalt on a mesh, feet on the drawn land (2026-12-04) |
| `VIBE_NO_LIGHT_REACH` | `engine/vk_engine/render/lights.cpp` | VIBE_NO_LIGHT_REACH=1: every surface walks the lights' tree, as before | Lamps by day (2027-01-01) |
| `VIBE_NO_LIGHT_REUSE` | `engine/vk_engine/render/lights.cpp` |  | The bounce-light cache: who traces, and why (2026-12-03, third look) |
| `VIBE_NO_LIGHT_TREE` | `engine/vk_engine/render/lights.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_NO_LIMB_GUARD` | `engine/vk_engine/people/limb_guard.cpp`, `engine/vk_engine/player_body.cpp` | VIBE_NO_LIMB_GUARD=1: limbs as the animation has them (to compare) | Shoulders, and no limb inside a body or what it touches (2026-12-07, agent "limbs") |
| `VIBE_NO_LIMP_TOPPLE` | `engine/vk_engine/people/ragdoll.cpp` |  | Animation round 4 (2026-12-09, agent "anim4"): into and out of a high cab, a shot body that ended squatting |
| `VIBE_NO_LIVE_ENGINE` | `engine/world_sound.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_LOD_FADE` | `engine/vk_engine/render/mesh_part_cull.cpp` | Batched parts only, and only with the pre-pass's dither shader. VIBE_NO_LOD_FADE=1: none. | World sound and live engines (2026-11-30) |
| `VIBE_NO_LOOSE_ROCK` | `engine/vk_engine/terrain/land_map.cpp` | VIBE_NO_LOOSE_ROCK=1: no more rock at the slopes' feet and on the crests than until 2027-01-02, to compare | Loose rock and bare crests (2027-01-02) |
| `VIBE_NO_LOW_PRIORITY` | `engine/jobs.cpp` | VIBE_NO_LOW_PRIORITY=1: the loaders at normal priority, as before 2026-12-01 - to compare | World sound and live engines (2026-11-30) |
| `VIBE_NO_MALL_BUS` | `engine/bus_line.cpp` | VIBE_NO_MALL_BUS=1: the bus does not stop at the shopping centre (three places, as before) | Kestrel Court's traffic, lights and crossings (2026-12-10, agent "cross") |
| `VIBE_NO_MALL_SIGNALS` | `engine/island_traffic.cpp`, `engine/vk_engine/places/signals.cpp` | VIBE_NO_MALL_SIGNALS=1: no lights at the shopping centre's junctions (its turns out give way). | Kestrel Court's traffic, lights and crossings (2026-12-10, agent "cross") |
| `VIBE_NO_MALL_TRAFFIC` | `engine/island_traffic.cpp`, `engine/vk_engine/places/residential.cpp` | VIBE_NO_MALL_TRAFFIC=1: nobody drives to the shopping centre (its roads and car park as before: empty of traffic). | Kestrel Court's traffic, lights and crossings (2026-12-10, agent "cross") |
| `VIBE_NO_MBRICKS` | `engine/vk_engine/player/mbricks_player.cpp` | VIBE_NO_MBRICKS=1: the player's body on motion matching alone (no MotionBricks, the model never loaded) | `src/engine/vk_engine/` by topic |
| `VIBE_NO_MEADOW` | `engine/vk_engine/core/descriptors.cpp`, `engine/vk_engine/nature/plant_gpu.cpp` |  | Levels of detail and shader builds |
| `VIBE_NO_MEDIC` | `engine/vk_engine/people/medic_world.cpp` |  | The hospital and the ambulances (2026-12-01) |
| `VIBE_NO_MEM_PRIORITY` | `engine/vk_engine/core/setup.cpp` | VIBE_NO_MEM_PRIORITY=1: the driver is not told which video memory to keep on the card when it is short |  |
| `VIBE_NO_MESH_CACHE` | `game/level.cpp` |  | Start-up: the timeline and what was done about it (2026-12-04) |
| `VIBE_NO_MESH_LOD` | `engine/vk_engine/places/castle_mesh.cpp`, `engine/vk_engine/places/highway_furniture.cpp`, `engine/vk_engine/render/mesh_part_cull.cpp` +6 | VIBE_NO_MESH_LOD=1: none; VIBE_LOG_MESH_LOD=1: every 2 s, the parts and triangles by level. | Video memory and RAM, and loading stalls (2026-12-05) |
| `VIBE_NO_MINE_STOP` | `engine/highway.cpp`, `levels/city/code/city_roads.cpp` |  | Highways: roads from a line (2026-11-22) |
| `VIBE_NO_MINIGAMES` | `engine/vk_engine/player/animlab.cpp`, `levels/city/code/race_game.cpp` | VIBE_NO_MINIGAMES=1: no start circle, no pit, no race (the track as before 2026-12-06) | Mini games: the start circle, and the dirt track's race with its pit and crew (2026-12-06) |
| `VIBE_NO_MORE_JEEPS` | `engine/vk_engine/player/animlab.cpp`, `engine/vk_engine/vehicles/car_models.cpp` | VIBE_NO_MORE_JEEPS=1: no third players' jeep (the SUVs shown as jeeps stay) | Wrecks, recovery trucks, works vehicles that pass, engines that last (2026-12-05) |
| `VIBE_NO_MOUNTAIN_WALLS` | `engine/vk_engine/nature/rock_cliffs.cpp` | mountains wear the rows of small walls they had until 2026-12-31 | The cliffs are photographed rock (2026-12-28) |
| `VIBE_NO_NAV` | `engine/vk_engine/people/nav_glue.cpp` | VIBE_NO_NAV=1: no navmesh (the fight on nav_simple, the people on their graphs) | Navigation (2026-12-10; `src/nav`, `vk_engine/people/nav_glue.cpp`) |
| `VIBE_NO_NEAR_GROUND` | `engine/vk_engine/terrain/terrain_bake.cpp` |  | The ground before the feet (2026-12-25) |
| `VIBE_NO_NEAR_OCC` | `engine/vk_engine/core/descriptors.cpp` |  | The stone carpet, round 2: never over the drawn ground, shadows, the ground round a stone (2026-12-13, agent "stones2") |
| `VIBE_NO_NET` | `engine/vk_engine/net/multiplayer.cpp`, `engine/vk_engine/player/animlab.cpp`, `main.cpp` |  | Multiplayer (LAN) |
| `VIBE_NO_NPC` | `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/places/outdoor.cpp`, `engine/vk_engine/places/sector_people.cpp` +5 | home's are still being made: npc_tick | Crashes that crumple and stick: bounce by speed, braked slides, buckled panels, bent inner parts (2026-12-12) |
| `VIBE_NO_OBJECTS` | `engine/vk_engine/places/objects.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_OUTCROP_ROCKS` | `engine/vk_engine/places/objects.cpp` | VIBE_NO_OUTCROP_ROCKS=1: the open ground's outcrops without their rock meshes (the earth collars, the grass's gaps and the stone rings stay) | The open ground close up, round 2: rocks as meshes, the turf on the hummocks, shapes round the eye (2026-12-12, agent "ground") |
| `VIBE_NO_OUTINGS` | `npc/commute.cpp` | VIBE_NO_OUTINGS=1: drivers only go to work and home, as before 2026-12-26 | Lives of their own: goals, people, outings (2026-12-26) |
| `VIBE_NO_PAINT` | `engine/vk_engine/places/signals.cpp`, `engine/vk_engine/render/paint.cpp`, `engine/vk_engine/places/bridges.cpp` | other decks' and sheets' lines are made. With VIBE_NO_PAINT=1, or without the file, the ramps keep their mesh lines. | Painted markings (2026-12-11) |
| `VIBE_NO_PARTICLE_COLLIDE` | `engine/vk_engine/gpu_particles_gpu.cpp` |  | GPU particles (2026-12-01) |
| `VIBE_NO_PARTICLE_HALF` | `engine/vk_engine/gpu_particles_gpu.cpp` |  | Levels of detail and shader builds |
| `VIBE_NO_PARTY` | `levels/city/code/party_centre.cpp` |  | Afterglow, the party centre (2026-12-22) |
| `VIBE_NO_PART_BATCH` | `engine/vk_engine/places/castle_mesh.cpp`, `engine/vk_engine/render/mesh_part_cull.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_PART_CULL` | `engine/vk_engine/render/mesh_part_cull.cpp`, `platform/macos/platform.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_NO_PART_FARCUT` | `engine/vk_engine/render/mesh_part_cull.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_NO_PART_IMPOSTORS` | `engine/vk_engine/render/part_impostor.cpp`, `platform/macos/platform.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_NO_PART_LOD` | `engine/vk_engine/render/mesh_part_cull.cpp` |  | Start-up: the timeline and what was done about it (2026-12-04) |
| `VIBE_NO_PART_OCCL` | `engine/vk_engine/render/mesh_part_cull.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_NO_PATCH_OCCL` | `engine/vk_engine/terrain/terrain_patches.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_NO_PATCH_PREFETCH` | `engine/vk_engine/vehicles/car_ground.cpp` | VIBE_NO_PATCH_PREFETCH=1: the first patch of a car is only made when it is taken (to compare) | Video memory and RAM, and loading stalls (2026-12-05) |
| `VIBE_NO_PATH_FLOOR` | `npc/npc_people.cpp` | as before 2026-12-10, to compare | A walker's height on a navmesh path (2026-12-10, agent "sink": "NPCs sometimes walk inside the ground ... like 30 cm, then suddenly it's correct") |
| `VIBE_NO_PEBBLES` | `engine/vk_engine/vehicles/pebbles.cpp` | VIBE_NO_PEBBLES=1: no stones off the wheels | Pebbles off the wheels (2026-12-13, agent "pebbles") |
| `VIBE_NO_PEBBLE_OVER` | `engine/vk_engine/vehicles/pebbles.cpp` | VIBE_NO_PEBBLE_OVER=1: flying stones are not drawn again over the dust (as the first round) | Round 2: stones that are SEEN in flight (2026-12-13, agent "pebbles") |
| `VIBE_NO_PEBBLE_SHADE` | `engine/vk_engine/vehicles/pebbles.cpp` | VIBE_NO_PEBBLE_SHADE=1: no dark patch on the ground under a stone that lies or rolls | Round 3: stones that look like stones, the shade under them, the steady drive seen (2026-12-13, agent "pebbles") |
| `VIBE_NO_PEBBLE_SOUND` | `engine/vk_engine/vehicles/pebbles.cpp` | VIBE_NO_PEBBLE_SOUND=1: the stones are silent | Pebbles off the wheels (2026-12-13, agent "pebbles") |
| `VIBE_NO_PEOPLE_CAPS` | `engine/vk_engine/people/people_caps.cpp` | VIBE_NO_PEOPLE_CAPS=1: no capsules - people's shade as before 2026-12-07 (to compare) | MetaHuman people, stage 3c: the close-up flaws of the cast (2026-12-08, agent "mh6c") |
| `VIBE_NO_PEOPLE_FIRST` | `npc/manoeuvre.cpp` | 1: off for all; 2: off for all but the commuters - a count of strikes without the rule | Roads, second look: turning round, police on every road, people hit, aircraft are solid (2026-12-03) |
| `VIBE_NO_PIER_GRID` | `engine/vk_engine/core/descriptors.cpp` |  |  |
| `VIBE_NO_PIPELINE_CACHE` | `engine/vk_engine/core/pipelines_setup.cpp`, `engine/vk_engine/loader_screen.cpp` |  | Shader size |
| `VIBE_NO_PIT_LANE` | `engine/highway.cpp`, `levels/city/code/city_roads.cpp` | VIBE_NO_PIT_LANE=1: the race track's pit lane is not laid as dirt (the pit stands as before 2026-12-07's ground) | The ground as drawn, the race track's pit lane, the spotters' terrace (2026-12-07, agent "ground") |
| `VIBE_NO_PLACE` | `engine/vk_engine/npc_world.cpp`, `engine/island_traffic.cpp`, `engine/place_package.cpp` +4 | VIBE_NO_PLACE=<id>[,<id>..] or a `without` line of world_sources.txt | The stone staircase from the castle's car park to the stone bridge (2027-01-01) |
| `VIBE_NO_PLACE_PACKAGES` | `engine/vk_engine/npc_world.cpp`, `engine/bus_line.cpp`, `engine/island_traffic.cpp` +7 | VIBE_NO_PLACE_PACKAGES=1: no place package's model or sidecar is placed (their outlines and ground are in the level file all the same) | The plane spotters' viewpoint (item 18) |
| `VIBE_NO_PLACE_STREAM` | `engine/vk_engine/places/castle_mesh.cpp` |  | Places stream (2026-12-04, second round of the start-up work) |
| `VIBE_NO_PLACE_TRAFFIC` | `engine/place_traffic.cpp` | VIBE_NO_PLACE_TRAFFIC=1: nobody drives to the packages with a traffic file | The specification (format 2; `engine/place_package.h` is the reader, tests `[package]` `[pkglevels]`) |
| `VIBE_NO_PLAIN_COMPOSE` | `engine/vk_engine/render/frame.cpp` | VIBE_NO_PLAIN_COMPOSE=1: the whole compose program for every frame (to compare) | The last pass as a plain picture (2027-01-01) |
| `VIBE_NO_PLAN` | `npc/commute.cpp`, `npc/medic.cpp`, `npc/npc_impl.h` |  | Roads, second look: turning round, police on every road, people hit, aircraft are solid (2026-12-03) |
| `VIBE_NO_PLANT_GPU` | `engine/vk_engine/nature/plant_gpu.cpp`, `engine/vk_engine/nature/veg_zones.cpp` |  | Levels of detail and shader builds |
| `VIBE_NO_PLANT_LOD` | `engine/scatter.cpp` |  | Levels of detail and shader builds |
| `VIBE_NO_PLANT_OCCL` | `engine/vk_engine/nature/plant_gpu.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_NO_PLANT_TILES` | `engine/vk_engine/nature/plant_gpu.cpp` | VIBE_NO_PLANT_TILES=1: grass and stones asked one by one whether a hill hides them, as before 2027-01-02 (to compare) | Foliage rendering |
| `VIBE_NO_PLAN_TURN` | `npc/npc_traffic.cpp` | the drill for traffic and police only; commuters still plan | Roads, second look: turning round, police on every road, people hit, aircraft are solid (2026-12-03) |
| `VIBE_NO_PLOT_SHEEN` | `engine/vk_engine/water/water_wet.cpp` | VIBE_NO_PLOT_SHEEN=1: a plot's asphalt as matt as before 2026-12-13 (road_mesh.glsl road_mesh_plot_gloss; the last bit a float holds whole with the others) | Round 2 (2026-12-13, agent "station"): a fence round the whole plot; a plot's asphalt mirrors more; `slab` |
| `VIBE_NO_POLICE_VOICE` | `engine/vk_engine/people/police_voice.cpp` | VIBE_NO_POLICE_VOICE=1: officers say nothing | Police voices: 144 recorded lines of 12 officers, heard in the world (2026-12-13, agent "polvoice") |
| `VIBE_NO_POSTS` | `engine/vk_engine/people/security_world.cpp` | VIBE_NO_POSTS=1: no police or soldiers at posts (what they cost, by difference) | The security centre: posts, who goes, the radio (2027-01-01) |
| `VIBE_NO_POS_FETCH` | `engine/vk_engine/core/setup.cpp` |  | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_NO_POTHOLES` | `engine/vk_engine/vehicles/car_ground.cpp` | and in the potholes one sees. VIBE_NO_POTHOLES=1: over them, as before 2026-12-28. | Potholes |
| `VIBE_NO_POWER` | `engine/highway.cpp`, `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/places/gates.cpp` +2 | VIBE_NO_POWER=1: no power station, no road to it, no power lines (the terrace stays) | The power station and the power lines (2026-12-06) |
| `VIBE_NO_POWER_STEAM` | `levels/city/code/power_station.cpp` | VIBE_NO_POWER_STEAM=1: no steam over the power station's cooling towers | The power station and the power lines (2026-12-06) |
| `VIBE_NO_POWER_WIRES` | `engine/vk_engine/places/power_lines.cpp` | VIBE_NO_POWER_WIRES=1: the power lines' wires are not drawn (what they cost: a before / after) | The power station and the power lines (2026-12-06) |
| `VIBE_NO_PUDDLE_HOLLOWS` | `engine/vk_engine/water/water_wet.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_NO_QUARRY` | `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/player/animlab.cpp`, `levels/city/code/quarry.cpp` |  | The sandstone quarry and its lorries (2026-12-01) |
| `VIBE_NO_QUARRY_ROAD` | `engine/highway.cpp` |  | The sandstone quarry and its lorries (2026-12-01) |
| `VIBE_NO_RAG_RAISE` | `engine/vk_engine/people/ragdoll.cpp` | up while it falls: nothing jumps. VIBE_NO_RAG_RAISE=1: as before. | Doors, asphalt on a mesh, feet on the drawn land (2026-12-04) |
| `VIBE_NO_RAMP_TAPER` | `engine/vk_engine/places/bridges.cpp` | VIBE_NO_RAMP_TAPER=1: a slip lane's sheet begins and ends square at full width, as before 2026-12-12 (a before / after picture) | Exits and junctions: the standard, an inventory, what the bake now refuses (2026-12-12, agent "exits") |
| `VIBE_NO_RAMP_WALLS` | `engine/vk_engine/places/bridges.cpp` | VIBE_NO_RAMP_WALLS=1: no retaining walls along the interchange's ramps (the bank the ground draws, to compare) | Visual tour fixes, third look: retaining walls at the interchange, the snow's flecks (2026-12-11, agent "terr3") |
| `VIBE_NO_RAPID_LEDGES` | `engine/vk_engine/nature/rock_formations.cpp` |  | Water round of 2026-11-27: the stream's edge, a longer stream, relief, the sea's waves, a falling river, waterfalls |
| `VIBE_NO_REASSESS` | `npc/commute.cpp` | VIBE_NO_REASSESS=1: a plan is driven as it was made, and asked standing - for a count without | Roads, second look: turning round, police on every road, people hit, aircraft are solid (2026-12-03) |
| `VIBE_NO_RECOIL` | `engine/vk_engine/player/combat.cpp` |  | Weapons, deaths, aircraft, the rocket on the network (2026-11-27) |
| `VIBE_NO_REFLECTION_BOUNDS` | `engine/vk_engine/terrain/terrain_textures.cpp` |  |  |
| `VIBE_NO_REFL_CAUSTICS` | `engine/vk_engine/water/water_sim.cpp` |  | The water after the reference game, second round: one set of wave functions (2026-11-26, evening) |
| `VIBE_NO_REGIONS` | `engine/vk_engine/terrain/regions.cpp`, `main.cpp` |  | The dirt race track (2026-12-04) |
| `VIBE_NO_REORDER` | `engine/vk_engine/core/setup.cpp` | VIBE_NO_REORDER=1: the reflections' rays are not sorted, as on a card that cannot | Reflections in a pass of their own (2026-12-26) |
| `VIBE_NO_REROUTE` | `npc/commute.cpp` | VIBE_NO_REROUTE=1: commuters in a long queue never look for another route (the behaviour before 2026-12-09) |  |
| `VIBE_NO_RETRO` | `engine/vk_engine/people/works_world.cpp`, `engine/vk_engine/places/highway_furniture.cpp` |  | Highways: roads from a line (2026-11-22) |
| `VIBE_NO_RIPPLE_FIELD` | `engine/vk_engine/water/water_sim.cpp` |  | The water after the reference game, second round: one set of wave functions (2026-11-26, evening) |
| `VIBE_NO_RIVER_BIG_ROCKS` | `engine/vk_engine/nature/rock_bake.cpp`, `engine/vk_engine/nature/rock_formations.cpp`, `engine/vk_engine/nature/rock_formations_gpu.cpp` |  | Water round of 2026-11-27: the stream's edge, a longer stream, relief, the sea's waves, a falling river, waterfalls |
| `VIBE_NO_RIVER_BLOCKS` | `engine/vk_engine/nature/rock_formations.cpp` | VIBE_NO_RIVER_BLOCKS=1: without the sharp blocks along the rivers | Rivers and brooks that change along their way (2026-12-31) |
| `VIBE_NO_RIVER_BLUFF` | `engine/vk_engine/nature/rock_formations.cpp` | VIBE_NO_RIVER_BLUFF=1: without the bluff below the race circuit | The river's bluff below the race circuit (2026-12-25) |
| `VIBE_NO_RIVER_BOULDERS` | `engine/vk_engine/nature/rock_formations.cpp` |  |  |
| `VIBE_NO_RIVER_FAR_SCRUB` | `engine/vk_engine/nature/veg_stream.cpp` | VIBE_NO_RIVER_FAR_SCRUB=1: all of a river's scrub ends at 260 m, as before 2026-12-25 | A river's edge from afar (2026-12-25) |
| `VIBE_NO_RIVER_PLANTS` | `engine/scatter.cpp`, `engine/vk_engine/water/river_stream.cpp` |  | The lane's dry-stone wall and the river's plants (2026-11-25, late) |
| `VIBE_NO_ROAD_CUT` | `engine/vk_engine/nature/rock_cliffs.cpp` | natural rock beside the castle lane, no cut faces (to compare) | The cliffs are photographed rock (2026-12-28) |
| `VIBE_NO_ROAD_END` | `levels/city/code/city_roads.cpp`, `engine/highway.cpp` | and the slab dives under it there (road_joins fit_mesh). VIBE_NO_ROAD_END=1: none. | The castle lane: one lane of asphalt along the river, its bridge, rocks and car park (2026-11-25) |
| `VIBE_NO_ROAD_MESH` | `engine/vk_engine/water/water_wet.cpp` | cube.frag ASPHALT ON A MESH, road_mesh.glsl: material 16 - 2026-12-04 | Doors, asphalt on a mesh, feet on the drawn land (2026-12-04) |
| `VIBE_NO_ROAD_SOUND` | `engine/vk_engine/vehicles/car_audio.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_ROAD_SURFACE` | `engine/vk_engine/vehicles/car_ground.cpp` |  |  |
| `VIBE_NO_ROAD_WALKS` | `engine/vk_engine/places/bridges.cpp`, `engine/vk_engine/places/signals.cpp` | no pavements laid: no dropped kerbs, no crossing | Junctions, measured: every mouth by rule, the tower's T, gores, pavements (2026-12-11, agent "junctions") |
| `VIBE_NO_ROCK_ACCUM` | `engine/vk_engine/nature/rock_bake.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_NO_ROCK_BAKE` | `engine/vk_engine/nature/rock_bake.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_NO_ROCK_BAKE_FILE` | `engine/vk_engine/nature/rock_bake.cpp` |  |  |
| `VIBE_NO_ROCK_BREAKER` | `engine/vk_engine/nature/rock_bake.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_NO_ROCK_FLATS` | `engine/vk_engine/nature/rock_cliffs.cpp` | level ground beside a wall without its rocks, as until 2027-01-01 (to compare) | The cliffs are photographed rock (2026-12-28) |
| `VIBE_NO_ROCK_FORMATIONS` | `engine/vk_engine/nature/rock_formations_gpu.cpp`, `engine/vk_engine/player/animlab.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_NO_ROCK_PLANTS` | `engine/vk_engine/nature/rock_plants.cpp` |  | Plants that hang over the rock (2027-01-01) |
| `VIBE_NO_ROCK_RELIEF` | `engine/vk_engine/core/descriptors.cpp` | VIBE_NO_ROCK_RELIEF=1: rock and scree with round 2's relief - no deeper displacement, no near march of their scans (terrain_rm_heightfield.glsl gnd_scan_relief) | The open ground close up, round 3: the rock's relief, marched round the eye (2026-12-12, agent "ground") |
| `VIBE_NO_ROCK_SCANS` | `engine/vk_engine/nature/rock_scans.cpp` |  | The cliffs are photographed rock (2026-12-28) |
| `VIBE_NO_ROCK_TOPS` | `engine/vk_engine/nature/rock_bake.cpp`, `engine/vk_engine/nature/rock_formations_gpu.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_NO_ROCK_TOP_GRASS` | `engine/vk_engine/nature/rock_formations_gpu.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_NO_ROOT_RINGS` | `engine/vk_engine/nature/veg_stream.cpp`, `engine/vk_engine/nature/vegetation.cpp`, `engine/vk_engine/places/world_textures.cpp` | VIBE_NO_ROOT_RINGS=1: no bare ring round the trees' feet (grass grows to the trunk, as before 2026-12-12) | Tree roots, round 2 (2026-12-12, agent "roots") |
| `VIBE_NO_RT_FAR_MASK` | `engine/vk_engine/render/rt.cpp` | instances for the bounce and reflection rays to walk). VIBE_NO_RT_FAR_MASK=1: off. | The sun's shadows: where the rays' time is (2026-11-24) |
| `VIBE_NO_RUNNERS` | `engine/vk_engine/npc_world.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_NO_SANDSTONE` | `engine/vk_engine/nature/rock_bake.cpp`, `engine/vk_engine/nature/rock_formations_gpu.cpp`, `engine/vk_engine/nature/rock_sandstone.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_NO_SANDSTONE_GROUND` | `engine/vk_engine/terrain/terrain_textures.cpp`, `engine/world_props.cpp` | asked once: the question to the environment was in every try | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_NO_SCAN_RELIEF` | `engine/vk_engine/nature/rock_formations_gpu.cpp` | scanned rocks without their displaced joints and cracks | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_NO_SCATTER_OCCL` | `engine/vk_engine/render/world_render.cpp` |  |  |
| `VIBE_NO_SCREENS` | `engine/vk_engine/places/live_screens.cpp` | VIBE_NO_SCREENS=1: the towers' film screens stay dark (nothing read, nothing copied) | Screens that play a film |
| `VIBE_NO_SEAT_BACK` | `engine/vk_engine/npc_world.cpp` | the back of the seat, a wall or nothing: anim/seat_rest.h. VIBE_NO_SEAT_BACK=1: as the clips lean, to compare |  |
| `VIBE_NO_SEAT_RULE` | `engine/vk_engine/player_body.cpp` | VIBE_NO_SEAT_RULE=1: a seated build keeps its own hip height and the drawn scale about the model's origin (as before 2026-12-08, to compare) | Skeleton round (2026-12-08, agent "skel2"): seats, the women's arms, a shoulder, the ragdoll on its own joints, free arms |
| `VIBE_NO_SEAWEED` | `engine/vk_engine/nature/plant_gpu.cpp` |  | The sea's shore and life: seaweed, the tidal zone, the strand line, gulls, fish (2026-12-01) |
| `VIBE_NO_SEA_BREEZE` | `engine/vk_engine/render/environment.cpp` | VIBE_NO_SEA_BREEZE=1: the sea takes the local wind as before. | Water round of 2026-11-27: the stream's edge, a longer stream, relief, the sea's waves, a falling river, waterfalls |
| `VIBE_NO_SEA_CLIFF` | `engine/vk_engine/nature/rock_formations.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_NO_SEA_GRID` | `engine/vk_engine/water/water_grid.cpp` |  | The renderer round of 2026-12-04: measured first, then three fixes |
| `VIBE_NO_SEA_LIFE` | `engine/vk_engine/nature/plant_gpu.cpp`, `engine/vk_engine/render/frame.cpp` | w -2: no suspended sediment - compose.frag | The sea's shore and life: seaweed, the tidal zone, the strand line, gulls, fish (2026-12-01) |
| `VIBE_NO_SEA_ROCKS` | `engine/vk_engine/nature/rock_formations.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_NO_SEA_SOLVER` | `engine/vk_engine/water/water_solver.cpp` | w: the solver runs on the sea by the shore too - water_solver.comp THE SEA BY THE SHORE; VIBE_NO_SEA_SOLVER=1: off |  |
| `VIBE_NO_SEA_SWASH` | `engine/vk_engine/water/water_wet.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_NO_SECTOR_PEOPLE` | `engine/vk_engine/places/sector_people.cpp` | VIBE_NO_SECTOR_PEOPLE=1: hosted places and villages without their people (what they cost, by difference) | People, roads and traffic of a place from outside (2026-12-28) |
| `VIBE_NO_SECURITY` | `engine/vk_engine/people/security_world.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_SETTINGS_RELOAD` | `engine/vk_engine/core/settings.cpp` |  | Build speed |
| `VIBE_NO_SHADOW_CUT` | `engine/vk_engine/render/clutter_shadow.cpp`, `engine/vk_engine/render/sun_shadow.cpp` | distance the size rule applies, .w = -1 / -2 (64 m / near map). VIBE_NO_SHADOW_CUT=1: off. | The sun's shadows: where the rays' time is (2026-11-24) |
| `VIBE_NO_SHADOW_OCCL` | `engine/vk_engine/render/mesh_part_cull.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_NO_SHARKS` | `engine/vk_engine/people/sharks.cpp`, `engine/vk_engine/player/animlab.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_SHELTER_MAP` | `engine/vk_engine/places/weather_shelter.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_NO_SHIP_WAKE` | `engine/vk_engine/water/water_solver.cpp` | VIBE_NO_SHIP_WAKE=1: the cargo ship leaves no waves and no white water on the far sea (shaders/ship_wake.glsl) | Rivers: mirror, boat waves, islands, mouth (2026-12-26) |
| `VIBE_NO_SHOP_GOODS` | `engine/vk_engine/places/shop_goods.cpp` |  | The mart's goods (2026-11-27) |
| `VIBE_NO_SHORESIDE` | `engine/highway.cpp`, `engine/island_traffic.cpp`, `engine/vk_engine/places/roadside_break.cpp` +2 | talking, walking the pavements - there only while a player is near, as every added site's. VIBE_NO_SHORESIDE=1: none. | World sound and live engines (2026-11-30) |
| `VIBE_NO_SHORE_COMMUTE` | `engine/island_traffic.cpp` | its main road at the crossroads (a left turn across the southbound lane - its protected turn: signals.cpp). Home is the road's end at the quarter's gate. VIB... | Kestrel Court's traffic, lights and crossings (2026-12-10, agent "cross") |
| `VIBE_NO_SHORE_DETAIL` | `engine/vk_engine/nature/plant_gpu.cpp`, `engine/vk_engine/water/water_wet.cpp` | shore_tidal.glsl: the tidal zone on rock at the sea, rock pools; the strand line is tuft_place.comp's)    // (terrain_rm_main_water.glsl TUMBLING WATER: rapi... | The sea's shore and life: seaweed, the tidal zone, the strand line, gulls, fish (2026-12-01) |
| `VIBE_NO_SHORE_KIT` | `engine/vk_engine/nature/rock_bake.cpp`, `engine/vk_engine/nature/rock_formations.cpp`, `engine/vk_engine/nature/rock_formations_gpu.cpp` |  | Shores: bank strip, shore kit, calm margins; shaded grass; the stream's seam (2026-11-26, night 2) |
| `VIBE_NO_SHORE_SDF` | `engine/vk_engine/water/water_fx.cpp`, `engine/vk_engine/water/water_sim.cpp` |  | The water after the reference game, second round: one set of wave functions (2026-11-26, evening) |
| `VIBE_NO_SHORE_SIGNALS` | `engine/island_traffic.cpp`, `engine/vk_engine/places/signals.cpp` | no lights: the turns give way | Exits and junctions: the standard, an inventory, what the bake now refuses (2026-12-12, agent "exits") |
| `VIBE_NO_SIDE_MOUTH` | `levels/city/code/city_roads.cpp`, `engine/highway.cpp` | ... and Shoreside's road on the south highway (highway.h Junction kSideMouth; VIBE_NO_SIDE_MOUTH=1: the field's raw union). | Kestrel Court: the shopping centre by the interchange (2026-12-09) |
| `VIBE_NO_SIGNALS` | `engine/island_traffic.cpp`, `engine/vk_engine/places/signals.cpp` | VIBE_NO_AIRFIELD_SIGNALS=1: no traffic lights at the airfield's mouth (its turns give way, as before) | World sound and live engines (2026-11-30) |
| `VIBE_NO_SIGNS` | `engine/vk_engine/places/highway_furniture.cpp` |  | Highways: roads from a line (2026-11-22) |
| `VIBE_NO_SIREN` | `engine/vk_engine/vehicles/car_audio.cpp` |  | Cars strike cars; traffic that follows and overtakes; the military police (2026-11-25, night) |
| `VIBE_NO_SKIN_BLUR` | `engine/vk_engine/render/skin_blur.cpp` |  | People who look like people; what people carry (2026-11-27) |
| `VIBE_NO_SKIN_LOD` | `engine/vk_engine/player_body.cpp` | VIBE_NO_SKIN_LOD=1: people drawn with all of their mesh, as before 2027-01-02 (to compare) | Many people: levels of detail, programs of their own, seen from further off (2027-01-02) |
| `VIBE_NO_SKY_SNAP` | `engine/vk_engine/render/light_port.cpp`, `engine/vk_engine/render/radiance_cache.cpp` | VIBE_NO_SKY_SNAP=1 / VIBE_NO_HIT_ALBEDO=1: the same as VIBE_LP_SKY_RESCALE=0 / VIBE_LP_BOUNCE_ALBEDO=0 | Lighting ports: techniques of the reference game's lighting (2026-11-26) |
| `VIBE_NO_SLOPED_RIVER` | `engine/vk_engine/water/water_fx.cpp`, `engine/vk_engine/water/water_wet.cpp` |  | Terrain round of 2026-11-27: bolts on all ground, the far woods, sandy stones, plant roots, the river re-dug |
| `VIBE_NO_SNOW_TRACKS` | `engine/vk_engine/render/post_fx.cpp` |  | Post effects after the reference game (2026-11-26) |
| `VIBE_NO_SOLID_DOORS` | `engine/vk_engine/vehicles/car_models.cpp` |  | The cage car, fifth round: seams, dents from the physics, tripping, smoke (2026-11-27) |
| `VIBE_NO_SOLVER` | `engine/vk_engine/water/water_solver.cpp`, `platform/macos/platform.cpp` | the sea and the streams by formula alone | The local shallow-water solver, its foam particles, spray (2026-11-26, evening) |
| `VIBE_NO_SOUND_OCCL` | `engine/vk_engine/sound_env.cpp` |  | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_NO_SOUTH_HIGHWAY` | `engine/highway.cpp`, `levels/city/code/city_roads.cpp` |  | The south highway and its interchange (2026-11-30) |
| `VIBE_NO_SPEAK_BODY` | `engine/vk_engine/player_body.cpp` | VIBE_NO_SPEAK_BODY=1: the player's body does not move with his line in a talk (no nods, tilt, talking hand, soldier's jaw - as before 2026-12-10) | Brows that are brows; the player's body speaks; the soldier's jaw (2026-12-10, agent "brows") |
| `VIBE_NO_SPOTTING` | `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/vehicles/car_models.cpp` | station: everybody before keeps his number. VIBE_NO_SPOTTING=1 (or no packages): none. | The plane spotters' viewpoint (item 18) |
| `VIBE_NO_SPRAY` | `engine/vk_engine/water/water_spray.cpp` |  | Breaking waves at the beach |
| `VIBE_NO_SSDM` | `engine/vk_engine/render/ssdm.cpp`, `platform/macos/platform.cpp` |  | The airfield: a military airbase in the green valley north of the river (2026-11-27) |
| `VIBE_NO_STAIR_FEET` | `engine/vk_engine/player/stair_steps.cpp` | VIBE_NO_STAIR_FEET=1: over a stair as over a slope, at full pace (to compare) |  |
| `VIBE_NO_STARTUP_CACHE` | `engine/startup_cache.h` |  | Startup and measurement (2026-12-17) |
| `VIBE_NO_STATIC_CLUSTERS` | `engine/vk_engine/render/cluster_draw.cpp`, `platform/macos/platform.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_NO_STATION_GAP` | `engine/highway.cpp`, `levels/city/code/city_roads.cpp` |  | Road joins, third look (2026-12-04) |
| `VIBE_NO_STATION_MUSIC` | `levels/city/code/station_detail.cpp` |  | Fine detail and music (2026-12-03) |
| `VIBE_NO_STATION_PLAY` | `engine/vk_engine/people/custody_world.cpp` | VIBE_NO_STATION_PLAY=1: no police cars or people at the station, an arrest is a fine on the spot | The police station's gameplay: cars that live there, its people, BUSTED (2026-12-13, agent "stationplay") |
| `VIBE_NO_STEPS` | `engine/vk_engine.cpp`, `engine/vk_engine/core/game_loop.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_STONE_CARPET` | `engine/stone_carpet.h` | VIBE_NO_STONE_CARPET=1: no GPU stone carpet on rocky ground (2026-12-13; the "before" pictures) | The open ground close up, round 7: the stone carpet (2026-12-13, agent "stones2") |
| `VIBE_NO_STONE_SKY` | `engine/vk_engine/core/descriptors.cpp` | VIBE_NO_STONE_SKY=1: stones and mesh feet near the ground keep their own open sky light instead of the ground's baked horizon visibility, and the stones' ble... | Stones blend with the ground: sky light, contact shade, dust and rain (2026-12-14, agent "stoneblend") |
| `VIBE_NO_STONY_BANKS` | `engine/vk_engine/nature/plant_gpu.cpp`, `engine/vk_engine/terrain/terrain_textures.cpp` | VIBE_NO_STONY_BANKS=1: no stony band along the streams (grass to the water, as before 2026-12-14) | Stony stream banks (2026-12-14, agent "riverbank") |
| `VIBE_NO_STREAM_BOULDERS` | `engine/vk_engine/nature/rock_formations.cpp` |  | Water round of 2026-11-27: the stream's edge, a longer stream, relief, the sea's waves, a falling river, waterfalls |
| `VIBE_NO_STREAM_CELLS` | `engine/vk_engine/core/descriptors.cpp` |  | 2026-12-30, late: the river's surface |
| `VIBE_NO_STREAM_RELIEF` | `engine/vk_engine/water/water_fx.cpp`, `engine/vk_engine/water/water_wet.cpp` |  | Render review, round of 2026-12-06 evening |
| `VIBE_NO_STREAM_SEAM_FIX` | `engine/vk_engine/water/water_wet.cpp`, `engine/water_course.cpp` | water_course.glsl wc_stream_at: the segment by reach, not by distance | Shores: bank strip, shore kit, calm margins; shaded grass; the stream's seam (2026-11-26, night 2) |
| `VIBE_NO_STREET_MUSIC` | `engine/vk_engine/npc_world.cpp` |  | Occupancy, deliveries and public events |
| `VIBE_NO_SUMMER_SHADER` | `engine/vk_engine/render/world_render.cpp`, `engine/vk_engine/core/pipelines_setup.cpp` | compiled when first wanted | Paired runs on 21 December 2026 |
| `VIBE_NO_SURF` | `engine/vk_engine/water/water_fx.cpp`, `engine/vk_engine/water/water_spray.cpp`, `engine/vk_engine/water/water_wet.cpp` |  | The render round of 2026-12-04 (night): sea stripes, dry patches in the grass, lamps in the rain, a change of season |
| `VIBE_NO_SWAY` | `engine/vk_engine/people/sway_people.cpp` | VIBE_NO_SWAY=1: loose cloth and long hair are carried rigidly by the body, as before 2026-12-09 (to compare) | Sway: loose cloth and long hair on spring bones (2026-12-09, agent "sway") |
| `VIBE_NO_TABLE_TOP` | `anim/limb_guard.cpp` | VIBE_NO_TABLE_TOP=1: a table's, counter's or desk's top is a plain box for the arms too - out through its nearest face, the underside included (as before 202... | Animation round 3 (2026-12-09, agent "anim3"): an arm that snapped under a table, shot people "flying", the player in a talk |
| `VIBE_NO_TALK_PRESENCE` | `engine/vk_engine/player_body.cpp` | VIBE_NO_TALK_PRESENCE=1: in a talk the player's body aims after the film camera and stands as the idle take has him (as before 2026-12-09, to compare) | Animation round 3 (2026-12-09, agent "anim3"): an arm that snapped under a table, shot people "flying", the player in a talk |
| `VIBE_NO_TAXI` | `engine/vk_engine/people/taxi_world.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_NO_TERRAIN_OCCL` | `engine/vk_engine/terrain/terrain_patches.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_NO_TEX_CACHE` | `engine/tex_cache.cpp` |  | Video memory and RAM: the report, BC7 at run time, the budget (2026-12-01) |
| `VIBE_NO_TEX_STREAM` | `engine/vk_engine/core/tex_stream_gpu.cpp` |  | Texture streaming |
| `VIBE_NO_THROUGH` | `engine/vk_engine/places/through_traffic.cpp` | VIBE_NO_THROUGH=1: the roads between places without their cars (what they cost, by difference) | People, roads and traffic of a place from outside (2026-12-28) |
| `VIBE_NO_TIDE` | `engine/vk_engine/water/water_solver.cpp` |  |  |
| `VIBE_NO_TRACK` | `engine/highway.cpp`, `engine/race_track.cpp` | VIBE_NO_TRACK=1: the home level without its dirt race track | Step Q: the dirt race track - what stands is a package, what breaks is a list, its ground ships as tiles (2026-12-13, agent "pkg2") |
| `VIBE_NO_TRAILS` | `engine/trails.cpp` | VIBE_NO_TRAILS=1: no walking trails | Walking trails (2026-12-24) |
| `VIBE_NO_TREE_SHADOW` | `engine/vk_engine/nature/tree_shadows.cpp` | Disable the cached distant crown shadows on terrain. |  |
| `VIBE_NO_TUFTS` | `engine/vk_engine/nature/plant_gpu.cpp`, `engine/scatter.cpp`, `engine/vk_engine/core/pipelines_setup.cpp` |  | Levels of detail and shader builds |
| `VIBE_NO_TUFTS_GPU` | `engine/vk_engine/nature/plant_gpu.cpp` |  | Levels of detail and shader builds |
| `VIBE_NO_TUMBLE` | `engine/vk_engine/water/water_spray.cpp`, `engine/vk_engine/water/water_wet.cpp` |  | The airfield: a military airbase in the green valley north of the river (2026-11-27) |
| `VIBE_NO_TUNNEL_EYE` | `engine/vk_engine/places/tunnels.cpp` | VIBE_NO_TUNNEL_EYE=1: a tunnel's lamps against the sun as they are | People, roads and traffic of a place from outside (2026-12-28) |
| `VIBE_NO_TYRE_SQUEAL` | `engine/vk_engine/vehicles/car_audio.cpp` | VIBE_NO_TYRE_SQUEAL=1: disable tyre scrub and squeal on both axles. | Tyres and race audio |
| `VIBE_NO_UNEASE` | `npc/npc_crowd.cpp` | VIBE_NO_UNEASE=1: nobody minds a gun that is only carried or aimed, or being followed | West Court athletes |
| `VIBE_NO_VAULT` | `game/player.cpp` | VIBE_NO_VAULT=1: the player never vaults over a low box (game/vault.h; jumping it as before) | `src/engine/vk_engine/` by topic |
| `VIBE_NO_VOICE` | `engine/vk_engine/people/talk.cpp` | VIBE_NO_VOICE=1: a talk's recorded lines are not played (the mouth follows the text, as before the voices) | Talking to people (2026-12-07) |
| `VIBE_NO_VSPACE` | `engine/vk_engine/people/vehicle_space_world.cpp` |  | One space for every vehicle: no vehicle passes through another (2026-12-01) |
| `VIBE_NO_VTEX` | `engine/tex_pack.cpp` |  | A release ships packed assets (2026-12-01) |
| `VIBE_NO_VTEX_WRITE` | `engine/tex_cache.cpp` | VIBE_NO_VTEX_WRITE=1: no <source>.vtex is written next to a texture file (its copy goes to the cache folder) | Video memory and RAM: the report, BC7 at run time, the budget (2026-12-01) |
| `VIBE_NO_WANTED` | `engine/vk_engine/people/wanted_world.cpp` | VIBE_NO_WANTED=1: no stars, no hunt, no fire | Wanted: stars, the police hunt, armed people who fire (2026-12-10, agent "wanted") |
| `VIBE_NO_WATER_FROXEL` | `engine/vk_engine/water/water_wet.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_NO_WATER_GROWTH` | `engine/vk_engine/water/water_wet.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_NO_WATER_MIRROR` | `engine/vk_engine/water/water_mirror.cpp` | VIBE_NO_WATER_MIRROR=1: the water's reflections from the rays alone, without the picture (to compare, to measure) | The water mirrors the picture itself (2026-12-29) |
| `VIBE_NO_WATER_REFRACT` | `engine/vk_engine/water/water_sim.cpp` |  | The water after the reference game, second round: one set of wave functions (2026-11-26, evening) |
| `VIBE_NO_WATER_ROCKS` | `engine/vk_engine/nature/rock_formations.cpp` |  | The stream, running water, rocks in the water (2026-11-26, later) |
| `VIBE_NO_WATER_SKY_AMB` | `engine/vk_engine/water/water_sim.cpp` |  | The water after the reference game, second round: one set of wave functions (2026-11-26, evening) |
| `VIBE_NO_WATER_TAA` | `engine/vk_engine/render/frame.cpp`, `engine/vk_engine/render/rr_guides.cpp` | z: water keeps less history, taau.frag | World sound and live engines (2026-11-30) |
| `VIBE_NO_WATER_TILES` | `engine/vk_engine/water/terrain_water_pass.cpp` |  | The terrain in passes: hit, ground, water (2026-11-27) |
| `VIBE_NO_WET_BAND` | `engine/vk_engine/water/water_wet.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_NO_WET_SNOW_RULE` | `engine/vk_engine/water/water_wet.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_NO_WILDLIFE` | `engine/vk_engine/people/wildlife.cpp` |  |  |
| `VIBE_NO_WILD_TREES` | `engine/vk_engine/nature/veg_stream.cpp`, `engine/world_props.cpp` |  | More kinds of trees and bushes (2026-12-24) |
| `VIBE_NO_WIND_FLUID` | `engine/vk_engine/terrain/wind_fluid.cpp` |  | Levels of detail and shader builds |
| `VIBE_NO_WORKS` | `engine/vk_engine/people/works_world.cpp` |  | The road works: the depot, the repair teams (2026-12-04) |
| `VIBE_NO_WORKS_DEPOT` | `engine/highway.cpp`, `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/people/works_world.cpp` +1 | The road works depot's people (tools/works/make_depot.py writes its nav; "dress worker"). VIBE_NO_WORKS_DEPOT=1: none. | The road works: the depot, the repair teams (2026-12-04) |
| `VIBE_NO_WORLD_VEG` | `engine/vk_engine/nature/veg_stream.cpp`, `engine/vk_engine/player/animlab.cpp` |  | Levels of detail and shader builds |
| `VIBE_NO_WORN_ROCKS` | `engine/vk_engine/nature/rock_bake.cpp`, `engine/vk_engine/nature/rock_formations.cpp`, `engine/vk_engine/nature/rock_formations_gpu.cpp` |  |  |
| `VIBE_NO_YACHTS` | `levels/city/code/yachts.cpp` | VIBE_NO_YACHTS=1: none |  |
| `VIBE_NPC_ACT` | `engine/vk_engine/npc_world.cpp` |  |  |
| `VIBE_NPC_BODIES` | `engine/vk_engine/npc_world.cpp` | VIBE_NPC_BODIES=<n>: at most so many people shown (40: as before 2027-01-02) |  |
| `VIBE_NPC_BRAIN` | `engine/vk_engine/npc_world.cpp` |  | The brain: one scheduler for every NPC agent's level of simulation (2026-12-04) |
| `VIBE_NPC_CAM` | `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/player_body.cpp` |  | Gestures around town |
| `VIBE_NPC_CAM_AT` | `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/player_body.cpp` | VIBE_NPC_CAM_AT=<frame>:<spec>;<frame>:<spec>..: VIBE_NPC_CAM specs by frame (several people in one run) | Pedestrian faces and fabrics |
| `VIBE_NPC_CAM_MOVE` | `engine/vk_engine/npc_world.cpp` | VIBE_NPC_CAM_MOVE=<deg/s>,<m/s>,<from frame>[,<m/s up>]: the VIBE_NPC_CAM eye moves (captures) |  |
| `VIBE_NPC_CAM_STAY` | `engine/vk_engine/npc_world.cpp` |  | Vehicle impacts on pedestrians |
| `VIBE_NPC_CAR_LANE_Y` | `engine/vk_engine/vehicles/traffic_cars.cpp` | height and the pitch of its way are good enough. VIBE_NPC_CAR_LANE_Y=1: as before everywhere. | Cars, 2026-11-27: burnout, speed in the view, the seat view, the chase view in a roll, handling, NPC cars on the ground, snow, head lights by day |
| `VIBE_NPC_CAR_POOL` | `engine/vk_engine/vehicles/traffic_cars.cpp` | for cars that move: 26 until 2026-12-01; the cars that stand have a pool of their own, below | The commuters: cars that drive to the tower, park, and go in (2026-12-01) |
| `VIBE_NPC_DESK` | `engine/vk_engine/npc_world.cpp` |  | People in the pavilion and on the launch pad; the walk that read as the walking dead (2026-11-26) |
| `VIBE_NPC_FACE` | `engine/vk_engine/npc_world.cpp` | above | Faces: moods, lips, lids, left and right (2027-01-01) |
| `VIBE_NPC_FAST` | `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/people/vehicle_space_world.cpp`, `engine/vk_engine/places/signals.cpp` | VIBE_NPC_FAST=<n>: n times as fast - to watch an hour of their life in minutes | The crowd: running from shots, hiding, gathering round a body (2026-12-01) |
| `VIBE_NPC_FAST_UNTIL` | `engine/vk_engine/npc_world.cpp` | VIBE_NPC_FAST_UNTIL=<frame>: VIBE_NPC_FAST only up to that frame (captures) |  |
| `VIBE_NPC_GESTURE` | `engine/vk_engine/npc_world.cpp` |  | Gestures around town |
| `VIBE_NPC_NO_CARRY` | `engine/vk_engine/npc_world.cpp` |  | People who look like people; what people carry (2026-11-27) |
| `VIBE_NPC_NO_FRAME_SHIFT` | `engine/vk_engine/npc_world.cpp` | to compare | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_NPC_NO_LIFE` | `engine/vk_engine/npc_world.cpp` | VIBE_NPC_NO_LIFE=1: everybody as the clip has them, nobody in particular - to compare | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_NPC_NO_OBSTACLES` | `engine/vk_engine/vehicles/car_crash.cpp` |  | Cars strike cars; traffic that follows and overtakes; the military police (2026-11-25, night) |
| `VIBE_NPC_NO_RIDE` | `engine/vk_engine/vehicles/traffic_cars.cpp` | VIBE_NPC_NO_RIDE=1: laid on the ground as before. Every flight of 0.12 s or more is logged ("[ride]"). | World sound and live engines (2026-11-30) |
| `VIBE_NPC_NO_RIDERS` | `engine/vk_engine/npc_world.cpp` | VIBE_NPC_NO_RIDERS=1: nobody in the cars - to compare a picture with and without them | NPC cars drive like cars; people in them; the edge that stopped a walker (2026-11-25) |
| `VIBE_NPC_NO_WALKERS` | `engine/vk_engine/npc_world.cpp` |  | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_NPC_ONE_BY_ONE` | `engine/vk_engine/npc_world.cpp` | VIBE_NPC_ONE_BY_ONE=1: people's poses finished one after the other on the main thread (as before 2027-01-02, to compare) | 2027-01-02: a crowd |
| `VIBE_NPC_PARKED_POOL` | `engine/vk_engine/vehicles/traffic_cars.cpp` |  | The commuters: cars that drive to the tower, park, and go in (2026-12-01) |
| `VIBE_NPC_SEAT` | `engine/vk_engine/npc_world.cpp` | VIBE_NPC_SEAT=<s>: everybody on a chair goes through legs crossed / ankle on the knee / flat with resting, talking, listening, <s> seconds each |  |
| `VIBE_NPC_UPRIGHT` | `engine/vk_engine/npc_world.cpp` |  | Station and NPC fixes of the same round (2026-11-25) |
| `VIBE_NPC_WARM` | `engine/vk_engine/npc_world.cpp` |  | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_OLD_ARMS` | `anim/life_layers.cpp` | VIBE_OLD_ARMS=1: the free arms of walkers and runners as the clips have them (to compare) |  |
| `VIBE_OLD_BRAKE_LAMP` | `engine/vk_engine/vehicles/traffic_cars.cpp` |  | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_OLD_BRIDGE_ENDS` | `engine/highway.cpp` | VIBE_OLD_BRIDGE_ENDS=1: as before 2026-12-05 (the field's "far" and the deck both from the span's very end). | Roads round of 2026-12-05: bridge ends, decks as the physics feels them, the ramps' gaps, dirt roads, tyre tracks |
| `VIBE_OLD_CAST` | `engine/vk_engine/player_body.cpp` | VIBE_OLD_CAST=1: uniforms with the cast's own faces, one build an identity (to compare) | Everybody a face of his own, in uniform too (2027-01-01) |
| `VIBE_OLD_DECK_BOXES` | `engine/vk_engine/places/bridges.cpp` | VIBE_OLD_DECK_BOXES=1: the boxes as before (a box round each metre of deck, a cube for each metre of parapet) | Roads round of 2026-12-05: bridge ends, decks as the physics feels them, the ramps' gaps, dirt roads, tyre tracks |
| `VIBE_OLD_DIFF` | `engine/cage_car.cpp` | differential's. Between the axles of a four-wheel drive it stays the pull below. VIBE_OLD_DIFF=1: as before.) | The brush tyre and the stability helper (2026-12-04; the default since round 4) |
| `VIBE_OLD_DUSK` | `engine/vk_engine/core/descriptors.cpp`, `engine/vk_engine/render/environment.cpp` | of it: the meadow and the snow stood day-bright under a black sky. VIBE_OLD_DUSK=1: as before.) | World sound and live engines (2026-11-30) |
| `VIBE_OLD_EYES` | `engine/vk_engine/render/light_port.cpp` |  | People who look like people; what people carry (2026-11-27) |
| `VIBE_OLD_FACES` | `engine/vk_engine/people/face_morph.cpp` | VIBE_OLD_FACES=1: the expression alone, left and right the same, as before 2027-01-01 | Faces: moods, lips, lids, left and right (2027-01-01) |
| `VIBE_OLD_FACE_MIX` | `engine/vk_engine/people/face_mix.cpp` | VIBE_OLD_FACE_MIX=1: everybody with the cast's own fifty heads, as before 2027-01-01 (to compare) | A face from many, and body types (2027-01-01) |
| `VIBE_OLD_FLYOVERS` | `engine/vk_engine/places/bridges.cpp` | VIBE_OLD_FLYOVERS=1: the interchange's flyovers as plain box girders with a thin railing, as before 2026-12-22 (a before / after picture) | Flyovers, piers and walls |
| `VIBE_OLD_GIVEWAY` | `npc/commute.cpp` |  |  |
| `VIBE_OLD_HANDBRAKE` | `engine/cage_car.cpp` | VIBE_OLD_HANDBRAKE=1: the handbrake as before 2026-12-05 (the kind's whole torque, the engine left on the locked rear wheels, the axles held together) | The cage car's limits: rolls, top speeds, the handbrake, the skid pad (2026-12-05) |
| `VIBE_OLD_HANDS` | `anim/character_animator.cpp`, `engine/vk_engine/npc_world.cpp` | VIBE_OLD_HANDS=1: free hands that do not know where they are, and no habits of both hands (to compare) |  |
| `VIBE_OLD_KEY_LOCK` | `engine/vk_engine/jeep.cpp` |  | The brush tyre and the stability helper (2026-12-04; the default since round 4) |
| `VIBE_OLD_LEVEL` | `engine/vk_engine/vehicles/traffic_cars.cpp` | VIBE_OLD_LEVEL=1: as before. VIBE_LOG_STUCK=1 says each car the old rule would have put under a deck. | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_OLD_LIGHTS` | `engine/vk_engine/render/lights.cpp` |  | Kestrel Court at night: spot lamps, a black granite that takes light, why the floor mirrors nothing at night (2026-12-10, agent "mallnight") |
| `VIBE_OLD_MUSCLE` | `engine/vk_engine/jeep.cpp`, `engine/vk_engine/vehicles/car_models.cpp` | The handbrake turns it off (a slide asked for); a burnout is the handbrake's. VIBE_OLD_MUSCLE=1: as before. | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_OLD_NPC_LEAN` | `engine/vk_engine/vehicles/traffic_cars.cpp` |  | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_OLD_OUTLINE` | `engine/cage_car.cpp`, `engine/physics_world.cpp` | VIBE_OLD_OUTLINE=1: the car touches the world with its cage's corners only (no belt line, no crowned roof) | The cage car's limits: rolls, top speeds, the handbrake, the skid pad (2026-12-05) |
| `VIBE_OLD_PASSENGERS` | `levels/city/code/story.cpp` | "passenger": riding - hands on the lap; VIBE_OLD_PASSENGERS=1 as before 2026-12-14 | Story and cutscenes (2026-12-10, agent "intro") |
| `VIBE_OLD_PEOPLE_LIGHT` | `engine/vk_engine/people/people_caps.cpp` | VIBE_OLD_PEOPLE_LIGHT=1: people lit as after round one of 2026-12-07 (to compare round two) | People's normals stand upright; no facets in the light on cloth (2027-01-02) |
| `VIBE_OLD_REVERSE` | `engine/vk_engine/jeep.cpp` | clutch home by the time it stands. VIBE_OLD_REVERSE=1: as before. |  |
| `VIBE_OLD_ROCKS` | `engine/vk_engine/nature/rock_formations.cpp`, `engine/world_props.cpp` | stack becomes a boulder, not the upright pillars. VIBE_OLD_ROCKS=1: as before. | World sound and live engines (2026-11-30) |
| `VIBE_OLD_ROLLING` | `engine/cage_car.cpp` | VIBE_OLD_ROLLING=1: no rolling resistance on the road (as before 2026-12-05) | The cage car's limits: rolls, top speeds, the handbrake, the skid pad (2026-12-05) |
| `VIBE_OLD_ROOTS` | `engine/eztree.cpp` | VIBE_OLD_ROOTS=1: trees grow the roots of before 2026-12-12 (a sleeve and a few 6-sided tubes) and their 8-10 sided trunk - a before picture | Tree roots: grown with the tree, laid on the ground (2026-12-12, agent "roots") |
| `VIBE_OLD_SEA` | `engine/vk_engine/water/water_sim.cpp` | slope variance in the glint (2026-12-01; terrain_raymarch.frag wt_sea_new); VIBE_OLD_SEA=1: 1, as before) | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_OLD_SEAT` | `engine/vk_engine/npc_world.cpp` | fork down while he has the word. VIBE_OLD_SEAT=1: as before (to compare) |  |
| `VIBE_OLD_SEA_LOOK` | `engine/vk_engine/water/water_wet.cpp` | terrain_rm_main_water.glsl: THE ROUGH SEA'S MIRROR, THE SEA'S WHITE - 2026-12-03 | World sound and live engines (2026-11-30) |
| `VIBE_OLD_SEA_STRIPES` | `engine/vk_engine/water/water_wet.cpp` | VIBE_OLD_SEA_STRIPES=1: the sea as before 2026-12-04 - windrows to the horizon, slicks in hard bands (terrain_rm_water.glsl wt_windrows, terrain_rm_main_wate... | The render round of 2026-12-04 (night): sea stripes, dry patches in the grass, lamps in the rain, a change of season |
| `VIBE_OLD_SEA_TILES` | `engine/vk_engine/water/water_wet.cpp` | VIBE_OLD_SEA_TILES=1: the sea from afar as before 2026-12-07 - the 41 m cascade's one pattern ruled to the horizon (water_waves.glsl ww_fft_slope_var_sea) | Distant sea waves |
| `VIBE_OLD_SHOES` | `engine/vk_engine/player_body.cpp` | VIBE_OLD_SHOES=1: everybody's shoes in the colours of their build (to compare) | Shoes of one's own (2026-12-24) |
| `VIBE_OLD_SHOULDERS` | `engine/vk_engine/people/face_mix.cpp` | VIBE_OLD_SHOULDERS=1: the skin on top of the shoulders stays where it is under a shirt (to compare) | Clothes that stay outside (2027-01-01) |
| `VIBE_OLD_SIGN_CARDS` | `engine/vk_engine/render/part_impostor.cpp` | VIBE_OLD_SIGN_CARDS=1: a self-lit picture on a far card at a light's day strength (0.12, not 0.45), as before 2026-12-12 (a before / after picture) |  |
| `VIBE_OLD_SIT` | `engine/vk_engine/npc_world.cpp` | VIBE_OLD_SIT=1: people are carried from where they stand to their seat and back, as before 2027-01-02 (to compare) |  |
| `VIBE_OLD_SLIDE` | `engine/cage_car.cpp` |  | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_OLD_SLOPE` | `engine/cage_car.cpp`, `engine/vk_engine/jeep.cpp` |  | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_OLD_STANCES` | `engine/vk_engine/people/stances.cpp` | VIBE_OLD_STANCES=1: people stand as the standing clips have them (as before 2027-01-01, to compare) |  |
| `VIBE_OLD_STAND` | `engine/vk_engine/npc_world.cpp` | waits has ways of his own. VIBE_OLD_STAND=1: the stances above, as before (to compare) |  |
| `VIBE_OLD_STEEP_DETAIL` | `engine/vk_engine/core/descriptors.cpp` | VIBE_OLD_STEEP_DETAIL=1: the close relief / pebbles / micro-bump read from above on steep ground too (terrain_rm_shading_helpers.glsl calcNormal) | The open ground close up, round 6: the streaks' source, stones as meshes (2026-12-13, agent "ground") |
| `VIBE_OLD_TC` | `engine/vk_engine/jeep.cpp` | VIBE_OLD_TC=1: as before.) | The brush tyre and the stability helper (2026-12-04; the default since round 4) |
| `VIBE_OLD_TURNS` | `npc/npc_people.cpp` | VIBE_OLD_TURNS=1: as before 2026-12-11 (to compare) | Turning corners: a walker's way as a curve, and WalkAhead (2026-12-11, agent "turns") |
| `VIBE_OLD_TURN_ANIM` | `engine/vk_engine/npc_world.cpp` | VIBE_OLD_TURN_ANIM=1: the NPC bodies' motion matching without their way ahead (as before 2026-12-11, to compare) | Turning corners: a walker's way as a curve, and WalkAhead (2026-12-11, agent "turns") |
| `VIBE_OLD_TYRE_FEEL` | `engine/cage_car.cpp` | no warning. VIBE_OLD_TYRE_FEEL=1: as before (60 / 1.32, the slide's fall as below without the * 0.3 and + 0.05). | The brush tyre and the stability helper (2026-12-04; the default since round 4) |
| `VIBE_OLD_WATER_PASS` | `engine/vk_engine/water/water_wet.cpp` | VIBE_OLD_WATER_PASS=1: the water pass's work as before 2026-12-05 (terrain_rm_main_water.glsl WOPT: the same picture, slower) | The terrain in passes: hit, ground, water (2026-11-27) |
| `VIBE_ONE_LINE` | `npc/npc_people.cpp`, `npc/commute.cpp` | VIBE_ONE_LINE=1: everybody on foot on one and the same line, as before 2026-12-26 (npc/own_line.h; to compare) | Everybody his own line (2026-12-26) |
| `VIBE_ONE_PEOPLE_PROGRAM` | `engine/vk_engine/player_body.cpp` | VIBE_ONE_PEOPLE_PROGRAM=1: everybody by the large program, as before 2027-01-02 (to compare) | Many people: levels of detail, programs of their own, seen from further off (2027-01-02) |
| `VIBE_PARTS_UNCACHED` | `engine/vk_engine/places/castle_mesh.cpp` | VIBE_PARTS_UNCACHED=1: made again at every call, as before (to compare). | World sound and live engines (2026-11-30) |
| `VIBE_PART_IMP_DEBUG` | `engine/vk_engine/render/part_impostor.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_PART_IMP_OLD` | `engine/vk_engine/render/part_impostor.cpp` | VIBE_PART_IMP_OLD=1: far cards only for the four lists of before 2026-12-04 | World sound and live engines (2026-11-30) |
| `VIBE_PART_IMP_PX` | `engine/vk_engine/render/part_impostor.cpp` |  | Cluster LOD (Nanite-style) - rocks |
| `VIBE_PATCH_FRESH` | `engine/vk_engine/terrain/terrain_patches.cpp` | every height every frame: to compare | 2026-12-29: the ground patches' heights are kept, and what looked like a saving but was none |
| `VIBE_PATCH_MESH` | `engine/vk_engine/core/setup.cpp` |  |  |
| `VIBE_PEBBLE_QUALITY` | `engine/vk_engine/vehicles/pebbles.cpp` | VIBE_PEBBLE_QUALITY=<0..3>: wins over the setting | Pebbles off the wheels (2026-12-13, agent "pebbles") |
| `VIBE_PEOPLE_CAPS_DEBUG` | `engine/vk_engine/people/people_caps.cpp`, `engine/vk_engine/render/deferred_lighting.cpp` |  | Light on people (2027-01-01) |
| `VIBE_PEOPLE_CAPS_MAX` | `engine/vk_engine/people/people_caps.cpp` | VIBE_PEOPLE_CAPS_MAX=<n>: at most n people (default and most pk::kNear; 12: as before 2027-01-02) - to weigh the cost | People's light: patches, contact shade, clothes through limbs (2026-12-07, agent "plight") |
| `VIBE_PEOPLE_FLAT` | `engine/vk_engine/core/descriptors.cpp` | people lit as before 2026-12-01: to compare, to measure | MetaHuman people, stage 3: the cast, their clothes, the hair (2026-12-08, agent "mh3") |
| `VIBE_PEOPLE_GEAR` | `engine/vk_engine/player_body.cpp` | VIBE_PEOPLE_GEAR=<0 none, 1 helmet, 2 cap>: everybody wears that (test captures of the headgear's fit). |  |
| `VIBE_PEOPLE_HEAD` | `engine/vk_engine/player_body.cpp` |  | People who look like people; what people carry (2026-11-27) |
| `VIBE_PEOPLE_OUTFIT` | `engine/vk_engine/player_body.cpp` | VIBE_PEOPLE_OUTFIT=<n>[,<w>]: everybody who has outfit n (state/people.h kOutfit*: men 1-5, 9-11; women 0, 2, 4, 6-8, 12, 13) wears it - the women w if given... | People's light, round two: hair, fine shade, materials, lamp shade, tee (2026-12-07, agent "plight2") |
| `VIBE_PEOPLE_SCALP` | `engine/vk_engine/player_body.cpp` | VIBE_PEOPLE_SCALP=<0..1>: every man's scalp hair that much (0 shaved), no hair cards (captures of a shaved head) | People's light, round two: hair, fine shade, materials, lamp shade, tee (2026-12-07, agent "plight2") |
| `VIBE_PFX_AGX_LOOK` | `engine/vk_engine/render/post_fx.cpp` |  |  |
| `VIBE_PFX_AUTO_EXPOSURE` | `engine/vk_engine/render/post_fx.cpp` |  | Post effects after the reference game (2026-11-26) |
| `VIBE_PFX_BLOOM` | `engine/vk_engine/render/post_fx.cpp` |  | Levels of detail and shader builds |
| `VIBE_PFX_COLORBLIND_MODE` | `engine/vk_engine/render/post_fx.cpp` |  |  |
| `VIBE_PFX_CONTRAST` | `engine/vk_engine/render/post_fx.cpp` | VIBE_PFX_CONTRAST=<0..2>: the picture's contrast | The picture's contrast (2026-12-24) |
| `VIBE_PFX_DOF_STRENGTH` | `engine/vk_engine/render/post_fx.cpp` |  | Post effects after the reference game (2026-11-26) |
| `VIBE_PFX_EXPOSURE_COMP_EV` | `engine/vk_engine/render/post_fx.cpp` |  |  |
| `VIBE_PFX_EXPOSURE_INDOOR` | `engine/vk_engine/render/post_fx.cpp` |  |  |
| `VIBE_PFX_EXPOSURE_SPEED_DOWN` | `engine/vk_engine/render/post_fx.cpp` |  |  |
| `VIBE_PFX_EXPOSURE_SPEED_UP` | `engine/vk_engine/render/post_fx.cpp` |  |  |
| `VIBE_PFX_FLARE` | `engine/vk_engine/render/post_fx.cpp` |  |  |
| `VIBE_PFX_GLARE_STRENGTH` | `engine/vk_engine/render/post_fx.cpp` |  |  |
| `VIBE_PFX_GRAIN` | `engine/vk_engine/render/post_fx.cpp` |  |  |
| `VIBE_PFX_LTM_STRENGTH` | `engine/vk_engine/render/post_fx.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_PFX_MOTION_BLUR` | `engine/vk_engine/render/post_fx.cpp` |  | Character motion blur |
| `VIBE_PFX_MOTION_BLUR_CAMERA` | `engine/vk_engine/render/post_fx.cpp` |  |  |
| `VIBE_PFX_PARTICLE_FOG_LIGHT` | `engine/vk_engine/render/post_fx.cpp` |  |  |
| `VIBE_PFX_SNOW_TRACKS` | `engine/vk_engine/render/post_fx.cpp` |  |  |
| `VIBE_PFX_TONEMAP` | `engine/vk_engine/render/post_fx.cpp` |  | Post effects after the reference game (2026-11-26) |
| `VIBE_PHYS_THREADS` | `engine/physics_world.cpp` | VIBE_PHYS_THREADS=<n>: the physics' worker threads (0: the frame thread alone); -1: one a core, normal priority, as before 2026-12-10 (to compare) | Frame hitches on a busy machine: `tlas`, `+physics`, the traced trees (2026-12-10, agent "hitch", second part) |
| `VIBE_PILOT_EYE` | `engine/vk_engine/vehicles/pilot.cpp` |  |  |
| `VIBE_PIPELINE_COMPILE_BUDGET_GB` | `engine/vk_pipelines.cpp` |  | First start: shaders compile while you play |
| `VIBE_PIPELINE_COMPILE_JOBS` | `engine/vk_pipelines.cpp` |  | First start: shaders compile while you play |
| `VIBE_PKG_NO_BATCH` | `engine/vk_engine/places/package_stream.cpp` | VIBE_PKG_NO_BATCH=1: a streamed place package's parts one submit per upload and per build, as before 2026-12-10 (to compare) | Loading and hiccups while moving, 2026-12-10 (agent "hitch") |
| `VIBE_PLACE_CACHE_MB` | `engine/place_fetch.cpp` | VIBE_PLACE_CACHE_MB=<n>: the fetched place packages' cache (cache:places) is kept under n megabytes (4096): after a fetch the folders used longest ago are de... | On-demand download of place packages: a minimal working version (2026-12-10, agent "planet") |
| `VIBE_PLACE_FAR_ONLY` | `engine/vk_engine/places/castle_mesh.cpp` |  | Places stream (2026-12-04, second round of the start-up work) |
| `VIBE_PLACE_IN` | `engine/vk_engine/places/castle_mesh.cpp` |  | Places stream (2026-12-04, second round of the start-up work) |
| `VIBE_PLACE_INDEX` | `engine/place_package.cpp` | VIBE_PLACE_INDEX=0: a package folder's packed index (places.index) is not used - every manifest is read at start-up, as before step F | Step F: the packed index, lazy sidecars, colliders of their own, a package that arrives (2026-12-09, agent "pkgd") |
| `VIBE_PLACE_LOD` | `engine/vk_engine/places/package_stream.cpp` | VIBE_PLACE_LOD=<id>:<n>[,..]: that package at its level n whatever the distance (0 = the nearest) | In the engine |
| `VIBE_PLACE_NO_CARS` | `engine/vk_engine/places/package_stream.cpp` | VIBE_PLACE_NO_CARS=<id>[,<id>..]: no parked cars in those packages' bays | In the engine |
| `VIBE_PLACE_NO_DETAIL` | `engine/vk_engine/places/package_stream.cpp` | VIBE_PLACE_NO_DETAIL=<id>[,<id>..]: those packages' `detail` files (a building's dressing) are never read | In the engine |
| `VIBE_PLACE_NO_TIME_BUDGET` | `engine/vk_engine/places/castle_mesh.cpp` | VIBE_PLACE_NO_TIME_BUDGET=1: triangles only, as before) | Video memory and RAM, and loading stalls (2026-12-05) |
| `VIBE_PLACE_ONE` | `engine/vk_engine/nature/plant_gpu.cpp` | VIBE_PLACE_ONE=1: every kind of grass, debris and stone placed by the one large program, as before 2027-01-01 (to compare) | Foliage rendering |
| `VIBE_PLACE_OUT` | `engine/vk_engine/places/castle_mesh.cpp` |  | Places stream (2026-12-04, second round of the start-up work) |
| `VIBE_PLACE_PACKAGES` | `engine/place_package.cpp` | VIBE_PLACE_PACKAGES=<folder>[;<folder>...]: place packages from outside assets/ (engine/place_package.h) | 3. Places as packages, read through one resource layer |
| `VIBE_PLACE_PLOT_LOD` | `engine/vk_engine/places/package_stream.cpp` | VIBE_PLACE_PLOT_LOD=<id>:<n>[,..]: every plot of that package's designs at level n whatever the distance (0 shell + props, 1 plain, 2 box) | The specification (format 2; `engine/place_package.h` is the reader, tests `[package]` `[pkglevels]`) |
| `VIBE_PLACE_REMOTE` | `engine/place_fetch.cpp` | VIBE_PLACE_REMOTE=<base URL>: place packages fetched on demand from there (file:///<folder>, http://host[:port]/path or https://..) into cache:places - engin... | Parts of the world from outside: where the game looks (2026-12-25) |
| `VIBE_PLANTS_FIRST` | `engine/vk_engine/render/frame.cpp` | VIBE_PLANTS_FIRST=0/1: the small plants drawn after the ground as before (0) / before it (1), whatever the setting | Woods, third round (2026-12-06, "forest3"): the frame at render scale 0.5; the small plants go first; pixels that are not the ground's |
| `VIBE_PLANT_LISTS_FULL` | `engine/vk_engine/nature/plant_gpu.cpp` | VIBE_PLANT_LISTS_FULL=1: every list its worst case, as before 2026-12-20 (to compare). | Video memory, round 3 (2026-12-20, rmem3) |
| `VIBE_PLANT_SKIP` | `engine/veg_lod.h` |  | Levels of detail and shader builds |
| `VIBE_PLAYER_MH` | `engine/vk_engine/player_body.cpp` | VIBE_PLAYER_MH=<0 the soldier, 1 the MetaHuman man, 2 the woman>: the player's body (settings player_mh) | Sway: loose cloth and long hair on spring bones (2026-12-09, agent "sway") |
| `VIBE_PLAYER_MH_OUTFIT` | `engine/vk_engine/player_body.cpp` | VIBE_PLAYER_MH_OUTFIT=<k>: the player's MetaHuman body wears outfit k of its identity (pictures of an outfit on a body one can steer; its colours stay the pl... | Sway: loose cloth and long hair on spring bones (2026-12-09, agent "sway") |
| `VIBE_POWER_WIRES_THIN` | `engine/vk_engine/places/power_lines.cpp` | VIBE_POWER_WIRES_THIN=1: the wires at their true width at every distance, opaque (the crawl the ribbons' rule takes away) | The power station and the power lines (2026-12-06) |
| `VIBE_PRESENT_IMMEDIATE` | `engine/vk_engine/core/setup.cpp` |  |  |
| `VIBE_PROF_ALWAYS` | `engine/vk_engine/core/gfx_quality.cpp` | VIBE_PROF_ALWAYS=1: the GPU pass times once a second in every state (the menu too). | Build setup |
| `VIBE_PROF_DETAIL` | `engine/vk_engine/core/setup.cpp` |  | GPU timings on 18 December 2026 |
| `VIBE_PROF_SWEEP` | `engine/vk_engine/core/gfx_quality.cpp` |  | Defects of the picture tour, second half (2026-12-10, agent "tourB") |
| `VIBE_PROF_SWEEP_N` | `engine/vk_engine/core/gfx_quality.cpp` | VIBE_PROF_SWEEP_N=<n>: the first n steps of the list, then "base again" | Levels of detail and shader builds |
| `VIBE_PROF_SWEEP_ONLY` | `engine/vk_engine/core/gfx_quality.cpp` | VIBE_PROF_SWEEP_ONLY=<label prefix>, e.g. "terrain": only those steps, with "base" first and last | Defects of the picture tour, second half (2026-12-10, agent "tourB") |
| `VIBE_PROF_SWEEP_REPEAT` | `engine/vk_engine/core/gfx_quality.cpp` | VIBE_PROF_SWEEP_REPEAT=<k>: the list k times over - under a busy GPU take the least of each step | Levels of detail and shader builds |
| `VIBE_PROF_WARM` | `engine/vk_engine/core/gfx_quality.cpp` | VIBE_PROF_WARM=<frames> | Defects of the picture tour, second half (2026-12-10, agent "tourB") |
| `VIBE_QUARRY_CAM` | `levels/city/code/quarry.cpp` | VIBE_QUARRY_CAM=tip: the lorries stand still once the eye has been put by one tipping - a still to look at | The sandstone quarry and its lorries (2026-12-01) |
| `VIBE_QUARRY_LORRIES` | `levels/city/code/quarry.cpp` |  | The sandstone quarry and its lorries (2026-12-01) |
| `VIBE_QUARRY_TEST_TIP` | `levels/city/code/quarry.cpp` |  | The sandstone quarry and its lorries (2026-12-01) |
| `VIBE_RAGDOLL_DEBUG` | `engine/vk_engine/people/ragdoll.cpp` |  | Ragdolls (`vk_engine/people/ragdoll.cpp`, `PhysicsWorld::add_ragdoll`) |
| `VIBE_RAG_FIELD_CLOSE` | `engine/vk_engine/people/ragdoll.cpp` |  | Doors, asphalt on a mesh, feet on the drawn land (2026-12-04) |
| `VIBE_RAG_SOLDIER_JOINTS` | `engine/vk_engine/people/ragdoll.cpp` |  | Skeleton round (2026-12-08, agent "skel2"): seats, the women's arms, a shoulder, the ragdoll on its own joints, free arms |
| `VIBE_RAG_SOLDIER_SIZE` | `engine/vk_engine/people/ragdoll.cpp` |  | MetaHuman people, stage 2b: crossed arms, each body's ragdoll, seats and the wheel (2026-12-08, agent "mh2b") |
| `VIBE_RAIN_DEBUG` | `engine/vk_engine/fx.cpp` | VIBE_RAIN_DEBUG=1: the streaks red by the lamps' light on them, green by the sky's | Rain at night: lit by the lamps, splashes, lamps in the wet road (2026-12-13, agent "rain") |
| `VIBE_READY` | `engine/vk_engine/player_body.cpp` | VIBE_READY="x,y,z": where the weapon is held when NOT aiming, in the player's own view - right, up, towards the eye |  |
| `VIBE_READY_TP` | `engine/vk_engine/player/tps.cpp` | VIBE_READY_TP="x,y,z": another place for the butt at the low ready, from the shoulder's offset - right, up, back | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_REC_ENCODER` | `engine/video_rec.cpp` | VIBE_REC_ENCODER=<ffmpeg encoder>: the movie recorder tries this one first (h264_nvenc, hevc_nvenc, av1_nvenc, h264_amf, ...; empty: libx264 at once) | Movie recorder (F6 / F7, 2026-12-14, agent "rec") |
| `VIBE_REFL_DN` | `engine/vk_engine/render/refl_denoise.cpp` | VIBE_REFL_DN=0: the glossy reflection filter off (the lighting as before) | The glossy reflection's filter (2026-12-13, agent "render"): one reflection ray a pixel, denoised without RR |
| `VIBE_REGIONS_HOME_FULL` | `engine/vk_engine/terrain/regions.cpp` | VIBE_REGIONS_HOME_FULL=1: a change over home makes the whole grid again (texture, physics, mesh), as before 2026-12-05 | World sound and live engines (2026-11-30) |
| `VIBE_REGION_DIR` | `engine/vk_engine/terrain/regions.cpp` |  | Start-up: the timeline and what was done about it (2026-12-04) |
| `VIBE_REGION_NEW` | `engine/vk_engine/terrain/regions.cpp` |  | 5. Authoring |
| `VIBE_REGION_TEST` | `engine/vk_engine/terrain/regions.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_RELEASE_COOK` | `engine/vk_engine/places/castle_mesh.cpp`, `engine/vk_engine/player_body.cpp`, `engine/vk_engine/vehicles/car_models.cpp` |  |  |
| `VIBE_RENDER_AB` | `engine/vk_engine/core/settings.cpp` |  |  |
| `VIBE_RETINA` | `engine/window.cpp`, `platform/macos/platform.cpp` | window.cpp: the same switch |  |
| `VIBE_RM_QUAD` | `engine/vk_engine/render/light_port.cpp` |  | Woods and fast travel (2026-12-05, "forest"): measured on the owner's path, then fixed where the time was |
| `VIBE_RM_QUAD_LONE` | `engine/vk_engine/render/light_port.cpp` |  | Woods, third round (2026-12-06, "forest3"): the frame at render scale 0.5; the small plants go first; pixels that are not the ground's |
| `VIBE_RM_SKIP` | `engine/vk_engine/core/descriptors.cpp`, `engine/vk_engine/render/deferred_lighting.cpp` | VIBE_RM_SKIP=<bits>: leave sections of the terrain shader out, to measure them (terrain_raymarch.frag RMDBG) | The second machine (AMD): revalidation and the checklist (2026-12-04) |
| `VIBE_ROAD_BAKE` | `engine/highway.cpp` | VIBE_ROAD_BAKE=0: the road network is always searched, the baked file (levels/city/world/home.roadnet) is not read | Highways as data: the bake, and roads by id (2026-12-10, agent "roads"; steps (a) and (b) of the plan above) |
| `VIBE_ROAD_BAKE_VERIFY` | `engine/highway.cpp` | VIBE_ROAD_BAKE_VERIFY=1: the roads are searched (timed), then read from the baked file as usual (timed) and the two states compared bit for bit in the log; t... | Highways as data: the bake, and roads by id (2026-12-10, agent "roads"; steps (a) and (b) of the plan above) |
| `VIBE_ROAD_FIELD_NO_REDO` | `engine/vk_engine/places/highway_field.cpp` | VIBE_ROAD_FIELD_NO_REDO=1: a new road field does not have the baked ground drawn again where it brings road (before 2026-12-11: roads drawn as grass after a ... | Roads after the traffic re-check: asphalt after a fast travel, pavements one stands on (2026-12-11, agent "roadfix") |
| `VIBE_ROAD_RIDE` | `engine/vk_engine/jeep.cpp` | VIBE_ROAD_RIDE=<share>: how uneven the roads are to the wheels (engine/road_ride.h; 0: smooth to the millimetre, as they were; default 1) |  |
| `VIBE_ROCKET_SIMTEST` | `levels/city/code/rocket.cpp` | VIBE_ROCKET_SIMTEST=1: fly the whole mission now, in numbers (the log). | Leaving the planet (state: 2026-11-18) |
| `VIBE_ROCKS_ON_ROADS` | `engine/road_clear.h` | rocks on a road counted and logged, but left standing (road_clear.h) | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_ROCK_FAR` | `engine/vk_engine/nature/rock_formations_gpu.cpp` | trees': object_far_, 3.8 km). VIBE_ROCK_FAR=<m> caps it (900 = as before). | Distant cliffs |
| `VIBE_ROCK_LEVEL` | `engine/vk_engine/nature/rock_formations_gpu.cpp` | VIBE_ROCK_LEVEL=0/1/2: every rock formation and cliff wall in range wears this one of its three meshes (to lay the pictures over each other) | Distant cliffs |
| `VIBE_ROCK_NO_ROAD_GATE` | `engine/vk_engine/nature/rock_formations.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_ROCK_WALK_OLD` | `engine/vk_engine/nature/rock_formations_gpu.cpp` |  | The drive's hitches (2026-12-03) |
| `VIBE_ROOM_LAMPS_ROUND` | `engine/vk_engine/render/lights.cpp` | VIBE_ROOM_LAMPS_ROUND=1: all round, as before. | World sound and live engines (2026-11-30) |
| `VIBE_RT_PARKED_ALL` | `engine/vk_engine/render/rt.cpp` | VIBE_RT_PARKED_ALL=1: every part of them as before (to compare). | The commuters: cars that drive to the tower, park, and go in (2026-12-01) |
| `VIBE_SCAN_CUTS` | `engine/vk_engine/places/world.cpp` |  | The water reviewed (2026-11-26, late) |
| `VIBE_SCATTER_HILL_OCCL` | `engine/vk_engine/render/world_render.cpp` | VIBE_SCATTER_HILL_OCCL=1: plant cells behind a hill left out again (the old CPU test) | World sound and live engines (2026-11-30) |
| `VIBE_SEA_GRID_ALL` | `engine/vk_engine/water/water_grid.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_SEA_GRID_PX` | `engine/vk_engine/water/water_grid.cpp`, `platform/macos/platform.cpp` | grid cell, pixels (2026-11-28: 8 -> 4, the crests were flat facets, "blocky waves"; 2026-12-01: 4 -> 2 - a steep wave's face seen from the front was still fa... |  |
| `VIBE_SECTORS` | `engine/vk_engine/places/far_sectors.cpp`, `engine/vk_engine/places/sectors.cpp` | VIBE_SECTORS=0: no sectors - neither the register's places nor the planet's own villages; 1: only the register's | Sectors: a planet filled by rule and by anybody (2026-12-27) |
| `VIBE_SECURITY_CAM` | `engine/vk_engine/people/security_world.cpp` | VIBE_SECURITY_CAM=1: the eye by the first unit at a scene; =<s1>[,<s2>..]: pictures of its officer that long after | People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35) |
| `VIBE_SERIAL_FRAMES` | `engine/vk_engine/render/frame.cpp` |  |  |
| `VIBE_SHADER_OVERRIDE_DIR` | `engine/vk_pipelines.cpp` |  | First start: shaders compile while you play |
| `VIBE_SHADOW_CACHE` | `engine/vk_engine/render/sun_shadow.cpp` |  | The sun's shadows: where the rays' time is (2026-11-24) |
| `VIBE_SHADOW_CACHE_DEG` | `engine/vk_engine/render/sun_shadow.cpp` |  | The sun's shadows: where the rays' time is (2026-11-24) |
| `VIBE_SHADOW_D32` | `engine/shadow_map_format.h` | VIBE_SHADOW_D32=1: the sun's and the small casters' shadow maps as 32-bit float, as before 2026-12-20 (to compare with the 16-bit maps) | Video memory, December 2026 |
| `VIBE_SHAFTS_LATE` | `engine/vk_engine/render/frame.cpp` |  |  |
| `VIBE_SHEET_LIP` | `engine/vk_engine/places/bridges.cpp` | VIBE_SHEET_LIP=1: a ramp's asphalt sheet ends 5 cm over the road it joins, as before 2026-12-11 (a before / after picture) | Roads after the traffic re-check: asphalt after a fast travel, pavements one stands on (2026-12-11, agent "roadfix") |
| `VIBE_SHOP_SYNC` | `engine/vk_engine/places/shop_goods.cpp` | VIBE_SHOP_SYNC=1: a shop bin's level is merged and its levels of detail made on the frame thread, as before 2026-12-10 (to compare) | Loading and hiccups while moving, 2026-12-10 (agent "hitch") |
| `VIBE_SHOT_AT` | `engine/vk_engine/car_smoke.cpp` | VIBE_SHOT_AT="<s>,<s>,...": pictures P_t0.png .. by seconds at the wheel; the last is the --screenshot one and ends the run | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_SHOT_AT_MS` | `engine/vk_engine/net/net_audit.cpp` |  | Round 2 (2026-12-03, protocols 27 to 29): seen with two instances, more in the server module, the level in a file |
| `VIBE_SHOT_CAM` | `engine/vk_engine/game_loop_test.cpp` | VIBE_SHOT_CAM=orbit/dolly/path,...: the held camera makes a move (splash captures) | Many people: levels of detail, programs of their own, seen from further off (2027-01-02) |
| `VIBE_SHOT_CLOCK` | `engine/vk_engine.cpp`, `levels/city/code/beach_music.cpp`, `levels/city/code/party_centre.cpp` | VIBE_SHOT_CLOCK=1: the clock of water, wind, clouds, lamps (glfwGetTime) steps a 60th of a second a frame like the simulation - video captures at the game's ... | The third lizard, its textures, the ground round the stone (2026-12-11, agent "lizard") |
| `VIBE_SHOT_FRAMES` | `engine/vk_engine/npc_world.cpp` |  | Animation round 5 (2026-12-09, agent "anim5"): shot bodies thrown by their reaction clip, small people, arms in the air, the player's height |
| `VIBE_SHOT_NO_BODY` | `engine/vk_engine/player_body.cpp`, `engine/vk_engine/render/world_render.cpp`, `main.cpp` | clean pictures on foot: no arms, no weapon - player_body.cpp | A line-up: the cast side by side (2027-01-01) |
| `VIBE_SHOT_NO_HUD` | `engine/vk_engine/render/frame.cpp`, `levels/city/code/race_game.cpp`, `main.cpp` |  | Repeat the checks |
| `VIBE_SHOT_SEQ` | `engine/vk_engine/car_smoke.cpp` | VIBE_SHOT_SEQ=<every>,<count>: pictures before the --screenshot one, `every` frames apart | Human joint ranges, pops, the head's look (2026-12-08, agent "anim2") |
| `VIBE_SHOT_WAIT_FULL` | `engine/vk_engine.cpp`, `engine/vk_engine/game_loop_test.cpp`, `engine/vk_engine/render/environment.cpp` +1 |  | GPU timings on 18 December 2026 |
| `VIBE_SHOW_PLAN` | `engine/vk_engine/people/security_world.cpp` |  | Roads, second look: turning round, police on every road, people hit, aircraft are solid (2026-12-03) |
| `VIBE_SIREN_CAM` | `engine/vk_engine/people/vehicle_space_world.cpp` |  | One space for every vehicle: no vehicle passes through another (2026-12-01) |
| `VIBE_SIREN_GAIN` | `engine/vk_engine/vehicles/car_audio.cpp` |  | Cars strike cars; traffic that follows and overtakes; the military police (2026-11-25, night) |
| `VIBE_SKIN_BLUR_MM` | `engine/vk_engine/render/skin_blur.cpp` | width of the scatter, metres (VIBE_SKIN_BLUR_MM, default 9) | People who look like people; what people carry (2026-11-27) |
| `VIBE_SKIN_LOD_PX` | `engine/vk_engine/player_body.cpp` | VIBE_SKIN_LOD_PX=<px>: the error a person's level of detail may make on the screen (default 0.6) | Many people: levels of detail, programs of their own, seen from further off (2027-01-02) |
| `VIBE_SKIP_SP` | `engine/vk_engine/nature/plant_gpu.cpp` | VIBE_SKIP_SP=<bit mask>: leave species out (to see which plant is which). | The sea's shore and life: seaweed, the tidal zone, the strand line, gulls, fish (2026-12-01) |
| `VIBE_SL_LOG` | `engine/vk_engine/render/dlss.cpp` | VIBE_SL_LOG=1: Streamline's own info lines too (verbose) | Frame time: how to measure it, and the speed settings (state: 2026-11-21) |
| `VIBE_SMOKE_AIR` | `engine/vk_engine/smoke_volume.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_SMOKE_DETAIL` | `engine/vk_engine/smoke_volume.cpp` | The setting `smoke_detail` (0 low, 1 medium, 2 high, 3 ultra; VIBE_SMOKE_DETAIL wins). | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_SMOKE_DRAW_HIDDEN` | `engine/vk_engine/gpu_particles_gpu.cpp` |  | The renderer round of 2026-12-04: measured first, then three fixes |
| `VIBE_SMOKE_KIND_VIEW` | `engine/vk_engine/smoke_volume.cpp` | VIBE_SMOKE_KIND_VIEW=1: the smoke volume drawn by its kinds - red the dust's share, green the soot's, blue neither (tyre smoke) | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_SMOKE_LOOK` | `engine/vk_engine/smoke_volume.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_SMOKE_NO_MV` | `engine/vk_engine/smoke_volume.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_SMOKE_NO_WALLS` | `engine/vk_engine/car_smoke.cpp` | VIBE_SMOKE_NO_WALLS=1: the smoke's ground is the land alone, nothing that stands on it | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_SMOKE_QUALITY` | `engine/gpu_particles.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_SMOKE_STRIPES` | `engine/vk_engine/smoke_volume.cpp` | VIBE_SMOKE_STRIPES=1: the smoke coloured red and blue in bands by where its air was (they turn as the air turns: a test of the rolls and of the carried detail) | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_SMOKE_TRACERS` | `engine/vk_engine/smoke_tracers.cpp` | VIBE_SMOKE_TRACERS=0: the tyre smoke's particle layer off (the eighth round's look) | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_SMOKE_TUNE` | `engine/vk_engine/smoke_tracers.cpp`, `engine/vk_engine/smoke_volume.cpp` |  | Crash spectacle: wheels off, glass, sparks, engine fires (2026-12-05) |
| `VIBE_SMOKE_VOLUME` | `engine/vk_engine/smoke_volume.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_SOFT_PAIR` | `engine/vk_engine/vehicles/car_crash.cpp` |  |  |
| `VIBE_SOUND_HUD` | `engine/vk_engine/vehicles/pilot.cpp` |  |  |
| `VIBE_SQUARE_DECK_ENDS` | `engine/vk_engine/places/bridges.cpp` | VIBE_SQUARE_DECK_ENDS=1: a bridge's or flyover's deck ends square, walkway and railing at full size to its last metre, as before 2026-12-12 (a before / after... | Terrain leftovers: the flyover's foot, the deck's ends, a sign's far card (2026-12-12, agent "terr3", second round) |
| `VIBE_SSDM_DEBUG` | `engine/vk_engine/render/ssdm.cpp` |  | Visual tour fixes, third look: retaining walls at the interchange, the snow's flecks (2026-12-11, agent "terr3") |
| `VIBE_SSDM_NO_BRUSHES` | `engine/vk_engine/render/ssdm.cpp` |  | Levels of detail and shader builds |
| `VIBE_SSDM_WHOLE` | `engine/vk_engine/part_lod.h` | VIBE_SSDM_WHOLE=1: displaced parts never take a coarser level (as before 2026-12-04) | World sound and live engines (2026-11-30) |
| `VIBE_STARTUP_ALL_PIPELINES` | `engine/vk_engine.cpp` | Compare both lighting families, wireframe and both terrain attachment variants. |  |
| `VIBE_STARTUP_BUILDS_OLD` | `engine/vk_pipelines.cpp` |  | Start-up: the timeline and what was done about it (2026-12-04) |
| `VIBE_START_AGAIN` | `engine/crash_handler.cpp`, `engine/log.cpp`, `engine/vk_engine/core/setup.cpp` | VIBE_START_AGAIN=<n>: set by the game itself for the copy it starts - how many times in a row it has started again | The second machine (AMD): revalidation and the checklist (2026-12-04) |
| `VIBE_STATION_TOUR` | `engine/vk_engine/people/custody_world.cpp` | VIBE_STATION_TOUR=1: with --screenshot P.png the pictures P_bays, P_gate, P_busted, P_desk, P_release, P_cells, P_yard, P_prison are made in one run | The police station's gameplay: cars that live there, its people, BUSTED (2026-12-13, agent "stationplay") |
| `VIBE_STONE_CARPET_R1` | `engine/vk_engine/nature/plant_gpu.cpp` | VIBE_STONE_CARPET_R1=1: the stones' height as round 1 laid them (the 1 m samples' line, the whole close relief, the hummocks) and without round 3's hard grou... | The stone carpet, round 2: never over the drawn ground, shadows, the ground round a stone (2026-12-13, agent "stones2") |
| `VIBE_STORY` | `engine/vk_engine.cpp`, `levels/city/code/story.cpp` | VIBE_STORY=<scene>[:<frame>]: plays levels/city/story/<scene>.seq at that frame (default 60) | Apartment 3304 |
| `VIBE_STORY_AT` | `levels/city/code/story.cpp` | VIBE_STORY_AT=<seconds>: a story scene starts that far in (its actors stepped there) | Apartment 3304 |
| `VIBE_STORY_FILM` | `levels/city/code/story.cpp` | VIBE_STORY_FILM="<from s>,<to s>": those scene seconds into the --screenshot .mp4 (60 a second, VIBE_SHOT_CLOCK=1), then the run ends | The lizard close up in the morning light (2026-12-26, later) |
| `VIBE_STORY_SEG_YAW` | `levels/city/code/story.cpp` | VIBE_STORY_SEG_YAW=1: the old stepped heading (a comparison) | Story and cutscenes (2026-12-10, agent "intro") |
| `VIBE_STORY_SHOTS` | `levels/city/code/story.cpp` | VIBE_STORY_SHOTS="<s>,<s>,...": story pictures <shot>_s0.png .. at those scene seconds; the last ends the run | Apartment 3304 |
| `VIBE_STREAM_ALL` | `engine/vk_engine/render/cluster_draw.cpp` | keep everything loaded | Cluster LOD (Nanite-style) - rocks |
| `VIBE_STREET_LAMPS_ROUND` | `engine/vk_engine/render/lights.cpp` | VIBE_STREET_LAMPS_ROUND=1: all round, as before. |  |
| `VIBE_SWAY_WIND` | `engine/vk_engine/people/sway_people.cpp` | VIBE_SWAY_WIND=<x>: how much of the game's wind cloth and hair take (0.5) | Sway: loose cloth and long hair on spring bones (2026-12-09, agent "sway") |
| `VIBE_SW_STEPS` | `engine/vk_engine/water/water_solver.cpp` |  | The local shallow-water solver, its foam particles, spray (2026-11-26, evening) |
| `VIBE_SYNC_STRICT` | `engine/vk_engine/render/frame_upload.cpp` |  |  |
| `VIBE_TALK_LAYER_WRAP` | `engine/vk_engine/npc_world.cpp` | VIBE_TALK_LAYER_WRAP=1: the bar group talker's calm arm layer wraps from its end to its start (as before 2026-12-10, to compare) | Leftovers: the bartender's brows and smile, long sleeves, out of a high cab, a talker's elbow, the keeper's wrists (2026-12-10, agent "left") |
| `VIBE_TALK_NO_UNBLOCK` | `engine/vk_engine/people/talk.cpp` | VIBE_TALK_NO_UNBLOCK=1: the talk's shots as placed, never moved for a clear view of the face (before / after pictures) | Talking to people (2026-12-07) |
| `VIBE_TALK_SIGHT_SWEEP` | `engine/vk_engine/people/talk.cpp` | VIBE_TALK_SIGHT_SWEEP=1: at a talk's start, the plain shots' view of her face from player stands along the counter, and what blocks it | Talking to people (2026-12-07) |
| `VIBE_TAXI_FAST` | `engine/vk_engine/people/taxi_world.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TAXI_FLY` | `engine/vk_engine/people/taxi_world.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TAXI_PLANES` | `engine/vk_engine/people/taxi_world.cpp` |  | GH-08 engine sound |
| `VIBE_TAXI_SHOT` | `engine/vk_engine/people/taxi_world.cpp` | ---- VIBE_TAXI_SHOT: a picture of a moment | World sound and live engines (2026-11-30) |
| `VIBE_TAXI_SHOT_EYE` | `engine/vk_engine/people/taxi_world.cpp` | VIBE_TAXI_SHOT_EYE=<ahead>,<right>,<up>: the eye from the aircraft, by hand | World sound and live engines (2026-11-30) |
| `VIBE_TAXI_TIPS` | `engine/vk_engine/people/taxi_world.cpp` | the wing tips, model units from the middle: out, up, back. VIBE_TAXI_TIPS=<out>,<up>,<back>: to try others | World sound and live engines (2026-11-30) |
| `VIBE_TAXI_TOUR` | `engine/vk_engine/people/taxi_world.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TERRAIN_BAKE` | `engine/vk_engine/core/settings.cpp` |  | Levels of detail and shader builds |
| `VIBE_TERRAIN_PATCHES` | `engine/vk_engine/core/pipelines_setup.cpp`, `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/water/terrain_water_pass.cpp` | VIBE_TERRAIN_PATCHES=0/1: the patch terrain or the march, whatever the file says | Levels of detail and shader builds |
| `VIBE_TEST_AAFIRE` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/vehicles/aa.cpp` | Test hook: VIBE_TEST_AAFIRE=1 keeps every gun firing, target or not. |  |
| `VIBE_TEST_AA_RIDGE` | `engine/vk_engine/vehicles/aa.cpp` | Test hook: VIBE_TEST_AA_RIDGE=1 - at frame 60 a gun with a ridge before it is found and one aircraft flies straight and level across behind the ridge and bac... | Weapons, deaths, aircraft, the rocket on the network (2026-11-27) |
| `VIBE_TEST_AIM` | `engine/vk_engine/core/game_loop.cpp`, `engine/vk_engine/render/post_fx.cpp` | Right mouse: aim. (Test hook: VIBE_TEST_AIM=1 holds it.) | "I want to change ..." -> open this |
| `VIBE_TEST_AIMASSIST` | `engine/vk_engine/player/aim_assist.cpp` | VIBE_TEST_AIMASSIST=walk[,<metres>]: a target of the test's own walks to and fro across the view, that far ahead (18 m) of where the player stands at frame 3... | Aim assist for the controller (2026-12-06) |
| `VIBE_TEST_AIR` | `engine/vk_engine/vehicles/air_combat.cpp` | VIBE_TEST_AIR=<frame>:<what>[<n>],...: g gun n s, b bomb, f flares, a afterburner n s, u gear up, p flaps notch, h AA target, m a missile at it, w camera on ... | The flown aircraft's systems, weapons and the AA's fire at it (2026-12-04) |
| `VIBE_TEST_ANIM_FROM` | `engine/vk_engine.cpp` | VIBE_TEST_ANIM_FROM=<seconds>: the animation clock reads that at the first game frame and runs on (a long play's water, wind and clouds without playing an hour) | Water round (2026-12-08, agent "water"): the river's racing waves, the beach's breakers, tyre-mark relief |
| `VIBE_TEST_ANIM_TIME` | `engine/vk_engine.cpp`, `engine/vk_engine/render/environment.cpp` |  | Repeat the checks |
| `VIBE_TEST_AR` | `engine/vk_engine/core/game_loop.cpp`, `engine/vk_engine/ui/ui_gamehud.cpp` | hold,first,last holds Use in the AR view | Vehicle access through AR |
| `VIBE_TEST_ARREST` | `engine/vk_engine/people/custody_world.cpp` | VIBE_TEST_ARREST=<frame>[,<stars>]: the local player is arrested at that frame with that many stars (1; from 4: he wakes up outside the prison) | Police who act: duty by wanted level, the pistol in the hands, the driver is the officer (2026-12-13, agent "police2") |
| `VIBE_TEST_AT_RIVER` | `engine/vk_engine/game_loop_test.cpp` |  | The airfield: a military airbase in the green valley north of the river (2026-11-27) |
| `VIBE_TEST_AT_STREAM` | `engine/vk_engine/game_loop_test.cpp` |  | Water round of 2026-11-27: the stream's edge, a longer stream, relief, the sea's waves, a falling river, waterfalls |
| `VIBE_TEST_AUTO_FPS` | `engine/vk_engine/core/gfx_quality.cpp` |  | Graphics quality rows (2026-11-23) |
| `VIBE_TEST_BALLOON` | `levels/city/code/balloons.cpp` |  |  |
| `VIBE_TEST_BAR_TOAST` | `engine/vk_engine/npc_world.cpp` | VIBE_TEST_BAR_TOAST=<s>: the bar's groups toast every <s> seconds (captures) | Fourth pass (2026-12-07): dance clips on the beat, groups that talk |
| `VIBE_TEST_BEACH` | `engine/vk_engine/npc_world.cpp` | VIBE_TEST_BEACH=<hour>[,<fair 0..1>[,<hours a minute>]]: the hour the NPC world is told (the beach's people keep hours: npc/beach_day.h) whatever the sky's c... | Second pass (2026-12-06, evening): cars, lying down, music, the night, detail |
| `VIBE_TEST_BEACH_FULL` | `npc/npc_beach_life.cpp` | VIBE_TEST_BEACH_FULL=1: when the player comes near, one outing of every kind is under way on the beach (pictures) | Second pass (2026-12-06, evening): cars, lying down, music, the night, detail |
| `VIBE_TEST_BLAST` | `engine/vk_engine/car_hits.cpp`, `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/vehicles/spacejets.cpp` |  | Hit physics: bullets, cars, blasts (2026-12-03) |
| `VIBE_TEST_BLOOD` | `engine/vk_engine/render/blood_fluid_gpu.cpp` | VIBE_TEST_BLOOD=<frame>[,<ml>[,<metres ahead>]] | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_TEST_BOAT` | `engine/vk_engine/vehicles/speedboat.cpp` |  |  |
| `VIBE_TEST_BOAT_AT` | `engine/vk_engine/vehicles/speedboat.cpp` | VIBE_TEST_BOAT_AT=<x>,<z>,<yaw>: with VIBE_TEST_BOAT, that boat starts there | Vehicle access through AR |
| `VIBE_TEST_BOLTS_HIT_BODIES` | `engine/physics_world.cpp`, `engine/vk_engine/people/ragdoll.cpp` | VIBE_TEST_BOLTS_HIT_BODIES=1: as it was - a bolt's own body strikes the parts. To show the fault. | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_TEST_BOMB` | `engine/vk_engine/fx.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_BOOM` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/game_loop_test.cpp` |  |  |
| `VIBE_TEST_BORDERLESS` | `engine/vk_engine.cpp` |  | RX 9070 XT, 20 December 2026 |
| `VIBE_TEST_BOX` | `levels/city/code/strongbox.cpp` | VIBE_TEST_BOX=<frame>[,<frame>]: tests - before the cabin's metal box, Use pressed at those frames | The old shed (2026-12-24) |
| `VIBE_TEST_BREAK` | `engine/vk_engine/places/roadside_break.cpp` |  | Vehicle impacts on structures |
| `VIBE_TEST_BROADPHASE` | `engine/vk_engine/core/game_loop.cpp` |  |  |
| `VIBE_TEST_BURNOUT` | `engine/vk_engine/jeep.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_TEST_CAR` | `engine/vk_engine/vehicles/car_models.cpp` | tests: which one is simulated first | Landings: what a jump costs (2026-12-05) |
| `VIBE_TEST_CARD_SKIP` | `engine/vk_engine/loader_early.cpp` |  |  |
| `VIBE_TEST_CARRY` | `engine/vk_engine/core/game_loop.cpp`, `engine/vk_engine/game_loop_test.cpp` | VIBE_TEST_RACE=run/quick/results/wreck/armed: a race at the dirt track run by hooks (levels/city/code/race_game.cpp); the camera's hold is off with it (and o... | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_TEST_CAR_BLAST` | `engine/vk_engine/car_damage.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_CAR_CRASH` | `engine/vk_engine/vehicles/car_crash.cpp` |  | Cars strike cars; traffic that follows and overtakes; the military police (2026-11-25, night) |
| `VIBE_TEST_CAR_DROP` | `engine/vk_engine/vehicles/car_crash.cpp`, `main.cpp` |  | Car damage where the blow lands (2026-11-27, late: "only doors fall off") |
| `VIBE_TEST_CAR_ECHO` | `engine/vk_engine/vehicles/car_net.cpp` |  | Cars: drawn between physics steps, and on the network (2026-11-23, night) |
| `VIBE_TEST_CAR_GLASS` | `engine/vk_engine/car_damage.cpp` |  |  |
| `VIBE_TEST_CAR_HIT` | `engine/vk_engine/car_hits.cpp` |  | Vehicle impacts on pedestrians |
| `VIBE_TEST_CAR_HITS` | `engine/vk_engine/car_damage.cpp` |  | Working on it |
| `VIBE_TEST_CAR_KILL` | `engine/vk_engine/npc_world.cpp` |  | Wrecks, recovery trucks, works vehicles that pass, engines that last (2026-12-05) |
| `VIBE_TEST_CAR_NPC_HIT` | `engine/vk_engine/car_damage.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_CAR_PAINT` | `engine/vk_engine/vehicles/car_models.cpp` | VIBE_TEST_CAR_PAINT=<car>:<r>,<g>,<b>: that car of VIBE_TEST_CAR's numbers in another colour (linear; a film) | The trailer |
| `VIBE_TEST_CAR_PICK` | `engine/vk_engine/jeep.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_CAR_PIECES` | `engine/vk_engine/car_damage.cpp` | VIBE_TEST_CAR_PIECES=<frame>:<piece>=<share>,...: at that frame the driven car's pieces (car_damage::Piece numbers) are left that share of their hit points -... | Crashes that crumple and stick: bounce by speed, braked slides, buckled panels, bent inner parts (2026-12-12) |
| `VIBE_TEST_CAR_REVIEW` | `levels/city/code/car_replay.inl` |  | Crash damage |
| `VIBE_TEST_CAR_ROW` | `engine/vk_engine/jeep.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_CAR_RUN` | `engine/vk_engine/car_hits.cpp` |  | Vehicle impacts on pedestrians |
| `VIBE_TEST_CAR_SHOOT` | `engine/vk_engine/car_shot.cpp` | VIBE_TEST_CAR_SHOOT=<car>,<frame>,<what>,<n>: real laser shots from the eye, 8 frames apart | A shootout in the street: hiding, coming up, leaning out (2027-01-01) |
| `VIBE_TEST_CAR_SLAM` | `engine/vk_engine/vehicles/car_crash.cpp`, `main.cpp` |  | Crashes round 4: the struck car is a body of finite mass, the crush takes time (2026-12-14, agent "crash4") |
| `VIBE_TEST_CAR_SNOW` | `engine/vk_engine/jeep.cpp` | tests: the share of its snow the driven car starts with | Cars, 2026-11-27: burnout, speed in the view, the seat view, the chase view in a roll, handling, NPC cars on the ground, snow, head lights by day |
| `VIBE_TEST_CAR_WALL` | `engine/vk_engine/car_damage.cpp` |  | Crashes that crumple and stick: bounce by speed, braked slides, buckled panels, bent inner parts (2026-12-12) |
| `VIBE_TEST_CAR_WHEEL` | `engine/vk_engine/car_damage.cpp` |  |  |
| `VIBE_TEST_CAR_WHEELS` | `levels/city/code/car_replay.inl` |  |  |
| `VIBE_TEST_CAR_WORK` | `engine/vk_engine/vehicles/car_taking.cpp` |  | Every road vehicle can be driven (2026-12-01) |
| `VIBE_TEST_CAT` | `engine/vk_engine/npc_world.cpp`, `engine/vk_engine/people/cat_draw.h` |  |  |
| `VIBE_TEST_CHARTER` | `engine/vk_engine/places/charter_world.cpp` |  | The trailer |
| `VIBE_TEST_CHARTER_USE` | `engine/vk_engine/places/charter_world.cpp` | VIBE_TEST_CHARTER_USE=<frame>,<frame>..: the use key on those frames, for the charter only | To look at it |
| `VIBE_TEST_CHAT` | `engine/vk_engine/npc_world.cpp` | VIBE_TEST_CHAT=1: any two who stand or sit together chat, all the time (to look at their faces) | Faces: moods, lips, lids, left and right (2027-01-01) |
| `VIBE_TEST_CHUTE` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/fx.cpp` | Test hook: VIBE_TEST_CHUTE=1 hangs an opened parachute bomb in front of the camera. |  |
| `VIBE_TEST_CINEMA` | `engine/vk_engine.cpp` | VIBE_TEST_CINEMA=1: the streamers load as far as in a story scene, whichever camera has the picture (tools/video/capture.sh) | The trailer |
| `VIBE_TEST_COCKPIT_LOOK` | `engine/vk_engine/vehicles/car_view.cpp` | VIBE_TEST_COCKPIT_LOOK=<yaw>,<pitch>: the head turned that far, radians - a passenger looking out of the side: captures |  |
| `VIBE_TEST_COLD_COMPILE` | `engine/vk_engine/loader_screen.cpp`, `engine/vk_pipelines.cpp` |  | Shader size |
| `VIBE_TEST_COMPILE_NOTICE` | `engine/vk_engine/loader_screen.cpp` |  | First start: shaders compile while you play |
| `VIBE_TEST_COURSE` | `engine/vk_engine/player/walk_course.cpp` | VIBE_TEST_COURSE=<frame>,<file>[,<table>]: the walker's test course - places and keys from a file, a table of every frame, pictures (player/walk_course.h) | Walking, glass, debris, the control house's path (2026-11-27) |
| `VIBE_TEST_CPU_CHECK` | `cpu_check.cpp` |  | Build setup |
| `VIBE_TEST_CPU_CHECK_QUIET` | `cpu_check.cpp` |  | Build setup |
| `VIBE_TEST_CRASH` | `engine/vk_engine/vehicles/car_crash.cpp` | the staged crashes say what happened | Cars against cars: shoves, pushes, the race's cars; what is behind a piece (2026-12-09) |
| `VIBE_TEST_CRASHFX` | `engine/vk_engine/car_crashfx.cpp` | VIBE_TEST_CRASHFX="<s>:<what>;...": crashes staged on the simulated car by the seconds at the wheel - wheel<w>, roof, roll, crack<w>, smash<w>, engine, fire,... | Crash spectacle: wheels off, glass, sparks, engine fires (2026-12-05) |
| `VIBE_TEST_CRATER` | `engine/vk_engine/terrain/regions.cpp` | VIBE_TEST_CRATER=<frame>,<x>,<z>[,<size>]: a bomb's hole at that place of the chart at that frame (tests). | World sound and live engines (2026-11-30) |
| `VIBE_TEST_CRAWL` | `engine/vk_engine/core/settings.cpp`, `game/player.cpp` | capture hook | Working on it |
| `VIBE_TEST_CROWD_KILL` | `engine/vk_engine/npc_world.cpp` | VIBE_TEST_CROWD_KILL | The crowd: running from shots, hiding, gathering round a body (2026-12-01) |
| `VIBE_TEST_DANCE` | `engine/vk_engine/npc_world.cpp` | VIBE_TEST_DANCE=<clip>: every dancer dances that one (each at his own beat into it: captures) | Fourth pass (2026-12-07): dance clips on the beat, groups that talk |
| `VIBE_TEST_DASH` | `engine/vk_engine/people/wanted_world.cpp` |  | Measured on real film (2027-01-01) |
| `VIBE_TEST_DEBRIS` | `engine/vk_engine/terrain/ground_fx.cpp` | .z: VIBE_TEST_DEBRIS=1 draws the small debris magenta - scatter.frag | Road and paving debris |
| `VIBE_TEST_DECALS` | `engine/vk_engine/render/gpu_decals.cpp` |  | The ground and the objects on it: paste, far colour, decals, debris (2026-11-26) |
| `VIBE_TEST_DEMO` | `engine/vk_engine/ui/ui_pause.cpp` |  |  |
| `VIBE_TEST_DOG` | `engine/vk_engine/people/wildlife.cpp` | VIBE_TEST_DOG=<m>[,<ahead>]: somebody walks a dog round before the player |  |
| `VIBE_TEST_DOLLY` | `engine/vk_engine/game_loop_test.cpp` |  | Frame time round, 2026-12-08 (agent "fps1"): where a frame goes per scene, the trees, two kinds of hitch |
| `VIBE_TEST_DOLLY_GROUND` | `engine/vk_engine/game_loop_test.cpp` | VIBE_TEST_DOLLY_GROUND=<m>: ... with the eye kept that high over the ground the CPU knows (a drive along a line) | Texture streaming |
| `VIBE_TEST_DONUT` | `engine/vk_engine/jeep.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_TEST_DOOR` | `engine/vk_engine/places/doors.cpp` |  | Apartment 3304 |
| `VIBE_TEST_DOORS` | `engine/vk_engine/vehicles/car_view.cpp` | VIBE_TEST_DOORS=<0..1>: every car's front doors held that far open - for pictures of their edges and the opening | The cage car, fifth round: seams, dents from the physics, tripping, smoke (2026-11-27) |
| `VIBE_TEST_DOOR_AGAIN` | `engine/vk_engine/places/doors.cpp` | VIBE_TEST_DOOR_AGAIN=<seconds>: the same key once more then - a door opened and shut again, the light of a room after | A closed room is dark (2026-12-07, agent "indoor") |
| `VIBE_TEST_DOOR_AT` | `engine/vk_engine/places/doors.cpp` |  | Apartment 3304 |
| `VIBE_TEST_DOOR_HOLD` | `engine/vk_engine/places/doors.cpp` | VIBE_TEST_DOOR_HOLD=1: no door shuts itself - a closer's door stays open for a picture | Apartment 3304 |
| `VIBE_TEST_DRIVE` | `engine/vk_engine/jeep.cpp` |  | People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35) |
| `VIBE_TEST_DRIVE_GO` | `engine/vk_engine/jeep.cpp` | VIBE_TEST_DRIVE_GO=<frame>: it stands on its brake till then (how long the ground under it takes to come in differs from run to run; a film's cameras go by f... | The trailer |
| `VIBE_TEST_DROP` | `engine/vk_engine/game_loop_test.cpp` | VIBE_TEST_DROP=<metres>: drop the player above the current site at frame 40, press Use on the way down | Player parachute |
| `VIBE_TEST_DUCKS` | `engine/vk_engine/places/ducks.cpp` | VIBE_TEST_DUCKS=<m>[,<deg>]: the camera m metres from the nearest ducks (places/ducks.cpp) | Ducks (2026-12-27) |
| `VIBE_TEST_DUCKS_SCARE` | `engine/vk_engine/places/ducks.cpp` | VIBE_TEST_DUCKS_SCARE=<frame>: a shot is heard then (places/ducks.cpp) | Ducks (2026-12-27) |
| `VIBE_TEST_DYING_BUILD0` | `engine/vk_engine/npc_world.cpp` |  | Animation round 3 (2026-12-09, agent "anim3"): an arm that snapped under a table, shot people "flying", the player in a talk |
| `VIBE_TEST_EDIT` | `engine/vk_engine/core/game_loop.cpp`, `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/game_settings.h` | VIBE_EDITOR=1: the world editor (E, "Terrain Edit" tab) for a developer | Working on it |
| `VIBE_TEST_ENGINE_SMOKE` | `engine/vk_engine/car_smoke.cpp` | VIBE_TEST_ENGINE_SMOKE=<health 0..1>[,<frame>:<health>...]: the driven car's engine smokes as at that health (0.6 pale, 0.3 grey, 0.05 a black column); from ... | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_TEST_ENTER` | `engine/vk_engine/vehicles/car_taking.cpp` |  | Video memory and RAM, and loading stalls (2026-12-05) |
| `VIBE_TEST_ENTER_FRAMES` | `engine/vk_engine/vehicles/car_taking.cpp` |  | The commuters: cars that drive to the tower, park, and go in (2026-12-01) |
| `VIBE_TEST_ENTER_SHOT` | `engine/vk_engine/vehicles/car_taking.cpp` |  |  |
| `VIBE_TEST_ENTRY_AT` | `engine/vk_engine/car_entry.cpp` |  | Getting in and out of a car; a passenger who shoots (2026-11-27) |
| `VIBE_TEST_ENTRY_CAM` | `engine/vk_engine/car_entry.cpp`, `engine/vk_engine/player_body.cpp` | VIBE_TEST_ENTRY_CAM: from outside, at a place in the car's frame, at the body's middle | Getting in and out of a car; a passenger who shoots (2026-11-27) |
| `VIBE_TEST_ENTRY_SIDE` | `engine/vk_engine/car_entry.cpp` |  | Getting in and out of a car; a passenger who shoots (2026-11-27) |
| `VIBE_TEST_FAR_RAIN` | `engine/vk_engine/render/environment.cpp` | now and then. (VIBE_TEST_RAINBOW=<0..1>, VIBE_TEST_FAR_RAIN=<0..1>: held) | Weather that changes by itself (2026-12-25) |
| `VIBE_TEST_FG_AUTO_OFF` | `engine/vk_engine/render/frame.cpp` |  | Frame time: how to measure it, and the speed settings (state: 2026-11-21) |
| `VIBE_TEST_FG_TEARDOWN` | `engine/vk_engine.cpp` |  | RX 9070 XT, 20 December 2026 |
| `VIBE_TEST_FIGHT` | `engine/vk_engine/core/game_loop.cpp`, `engine/vk_engine/game_loop_test.cpp` | VIBE_TEST_FIGHT=<frame>[,<k>]: from that frame on the player aims at the nearest (k-th) of those who fight him and fires bursts | A shootout in the street: hiding, coming up, leaning out (2027-01-01) |
| `VIBE_TEST_FILL` | `engine/vk_engine/people/security_world.cpp` |  | Roads, second look: turning round, police on every road, people hit, aircraft are solid (2026-12-03) |
| `VIBE_TEST_FIRE` | `engine/vk_engine/game_loop_test.cpp`, `engine/vk_engine/core/game_loop.cpp`, `engine/vk_engine/core/settings.cpp` +1 | VIBE_TEST_FIRE=<n > 1>: one single shot at frame n instead. | The crowd: running from shots, hiding, gathering round a body (2026-12-01) |
| `VIBE_TEST_FIRST_RUN` | `engine/vk_engine.cpp` |  |  |
| `VIBE_TEST_FISH` | `engine/vk_engine/nature/plant_gpu.cpp` |  | The sea's shore and life: seaweed, the tidal zone, the strand line, gulls, fish (2026-12-01) |
| `VIBE_TEST_FLAMES` | `engine/vk_engine/car_smoke.cpp` | VIBE_TEST_FLAMES=<s>: a flame out of every race car's pipes each <s> seconds, small, big and rich in turn (pictures) | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_TEST_FLARE` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/vehicles/aa.cpp` | Test hook: VIBE_TEST_FLARE=1 dumps a flare string ahead of the camera. |  |
| `VIBE_TEST_FLASHLIGHT` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/player/flashlight.cpp` |  |  |
| `VIBE_TEST_FLASHSIDE` | `engine/vk_engine/player/flashlight.cpp` | Test hook: VIBE_TEST_FLASHSIDE=<m> moves the lamp that far to the right (shadow check). |  |
| `VIBE_TEST_FLASHVIEW` | `engine/vk_engine/player/flashlight.cpp` | Test hook: VIBE_TEST_FLASHVIEW=<deg> holds the lamp in front of the eye, turned by that angle (model inspection). |  |
| `VIBE_TEST_FLIGHT` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/game_loop_test.cpp` |  | Clouds from the ground to orbit |
| `VIBE_TEST_FLOAT_BOX` | `engine/vk_engine/water/water_fx.cpp` |  |  |
| `VIBE_TEST_FLOAT_STONE` | `engine/vk_engine/water/water_fx.cpp` |  |  |
| `VIBE_TEST_FLORA` | `engine/vk_engine/nature/plant_gpu.cpp` | VIBE_TEST_FLORA=<0..6>: the wild flora's community forced everywhere (0 coast, 1 meadow, 2 wet, 3 wood, 4 hill heath, 5 alpine, 6 rare patch) - to look at one | Kept ground: beside roads and between buildings (2026-12-27) |
| `VIBE_TEST_FLY` | `engine/vk_engine/game_loop_test.cpp` | VIBE_TEST_FLY=<degrees up>[,<frame to turn back>]: from frame 60 the fly key is pressed once and forward held, the view that many degrees above level - the p... | Frame time: how to measure it, and the speed settings (state: 2026-11-21) |
| `VIBE_TEST_FOCUS_AT` | `engine/vk_engine/render/frame.cpp` |  | RX 9070 XT, 20 December 2026 |
| `VIBE_TEST_FOLIAGE` | `engine/vk_engine/core/settings.cpp` | VIBE_TEST_FOLIAGE=<0..4>, VIBE_TEST_SHADOWS=<0..2>: a level, whatever the file says - measurements | Round of 2026-11-22, evening: car park, bridge, lights, screens, quality levels |
| `VIBE_TEST_FOOTPRINTS` | `engine/vk_engine/render/environment.cpp` |  |  |
| `VIBE_TEST_GFX` | `engine/vk_engine/core/gfx_quality.cpp` |  | Graphics quality rows (2026-11-23) |
| `VIBE_TEST_GFX_SEQ` | `engine/vk_engine/core/gfx_quality.cpp` |  | Graphics quality rows (2026-11-23) |
| `VIBE_TEST_GLARE_OLD` | `engine/vk_engine/car_lamps.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_GLASS_BLAST` | `engine/vk_engine/render/glass.cpp` |  | Breakable glass, and the lenses of the sights (2026-11-26) |
| `VIBE_TEST_GLASS_BREAK` | `engine/vk_engine/render/glass.cpp` |  | Breakable glass, and the lenses of the sights (2026-11-26) |
| `VIBE_TEST_GLASS_SHOTS` | `engine/vk_engine/render/glass.cpp` |  | Breakable glass, and the lenses of the sights (2026-11-26) |
| `VIBE_TEST_GLIDER` | `levels/city/code/gliders.cpp` | VIBE_TEST_GLIDER=<i>[,m]: the player in the air, m metres from the middle of paraglider i's circle, looking at it |  |
| `VIBE_TEST_GLOW_OLD` | `engine/vk_engine/fx.cpp`, `engine/vk_engine/places/castle_mesh.cpp`, `engine/vk_engine/vehicles/car_lights_fx.cpp` | before. VIBE_TEST_GLOW_OLD=1: as it was. | Post effects after the reference game (2026-11-26) |
| `VIBE_TEST_GO_POLICE` | `engine/vk_engine/people/wanted_world.cpp` | VIBE_TEST_GO_POLICE=<frame>[,<aside m>[,<stars>[,<ahead m>]]]: the player put beside the first police unit; with stars: wanted at once, and that unit stops t... | Military response |
| `VIBE_TEST_GPU_FULL` | `main.cpp` | VIBE_TEST_GPU_FULL=1: a scripted copy does not yield the graphics card to other programs (src/gpu_yield.h) | 2026-12-24: where the frame goes now, and what was changed |
| `VIBE_TEST_GPU_MAP` | `engine/vk_engine.cpp` | VIBE_TEST_GPU_MAP=<frame>: the fault dump's address lookup tried on a live and a destroyed buffer (mem_log.cpp) | The second machine (AMD): revalidation and the checklist (2026-12-04) |
| `VIBE_TEST_GRIP` | `engine/vk_engine/player_body.cpp` | VIBE_TEST_GRIP=<frame>: held hands are kept on their grips only from that frame on (before / after pictures in one run, with VIBE_SHOT_SEQ) | Human joint ranges, pops, the head's look (2026-12-08, agent "anim2") |
| `VIBE_TEST_GROUND` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/game_loop_test.cpp` |  | Repeat the checks |
| `VIBE_TEST_GROUND_RELIEF` | `engine/vk_engine/core/descriptors.cpp` | VIBE_TEST_GROUND_RELIEF=1: the open ground's features in false colours - worn earth yellow, dried mud blue, cracks dark blue, mole hills / burrows magenta, o... | Stone contact on dry ground |
| `VIBE_TEST_GROUND_SUN` | `engine/vk_engine/render/ground_sun.cpp` |  | The sun's shadows: where the rays' time is (2026-11-24) |
| `VIBE_TEST_GROUND_VT` | `engine/vk_engine/terrain/terrain_bake.cpp` | VIBE_TEST_GROUND_VT=1: the far levels are baked tinted magenta, to see where they are read | Levels of detail and shader builds |
| `VIBE_TEST_GUNSFX` | `engine/vk_engine/player/gun_audio.cpp` | VIBE_TEST_GUNSFX=<frame>: the gunshot demonstration from that frame - bursts at 10, 80 and 400 m from where the player stands, then (VIBE_TEST_GUNSFX_HILLS=<... | Weapon sounds: gunshots by distance and surroundings, bullets going past (2026-12-11, agent "gunsfx") |
| `VIBE_TEST_GUNSFX_HILLS` | `engine/vk_engine/player/gun_audio.cpp` | VIBE_TEST_GUNSFX_HILLS=<x>,<z>[,<yaw>]: where the demonstration's hills part is heard | Weapon sounds: gunshots by distance and surroundings, bullets going past (2026-12-11, agent "gunsfx") |
| `VIBE_TEST_GUNSFX_OPEN` | `engine/vk_engine/player/gun_audio.cpp` | VIBE_TEST_GUNSFX_OPEN=<x>,<z>[,<yaw>]: where the demonstration's first part (open land) is heard | Weapon sounds: gunshots by distance and surroundings, bullets going past (2026-12-11, agent "gunsfx") |
| `VIBE_TEST_HABIT` | `engine/vk_engine/npc_world.cpp` | VIBE_TEST_HABIT=<kind of npc/hand_habits.h>: everybody who stands or sits about does that one, over and over (0: each in turn) |  |
| `VIBE_TEST_HIDE` | `engine/vk_engine/loader_early.cpp`, `engine/window.cpp` | VIBE_TEST_HIDE=1 keeps it out of sight: never shown; it keeps its size, so the picture is drawn as always. | A line-up: the cast side by side (2027-01-01) |
| `VIBE_TEST_HIGHWAY_RIDE` | `engine/vk_engine/places/highway_furniture.cpp` |  | Levels of detail and shader builds |
| `VIBE_TEST_HIT_BURST` | `engine/vk_engine/car_hits.cpp`, `engine/vk_engine/people/ragdoll.cpp` |  | Hits on fallen bodies |
| `VIBE_TEST_HIT_SHOT` | `engine/vk_engine/car_hits.cpp` |  | Roads, second look: turning round, police on every road, people hit, aircraft are solid (2026-12-03) |
| `VIBE_TEST_HOLD` | `engine/level_swap.cpp`, `engine/vk_engine/core/descriptors.cpp`, `engine/vk_engine/core/settings.cpp` +3 | VIBE_TEST_RACE=run/quick/results/wreck/armed: a race at the dirt track run by hooks (levels/city/code/race_game.cpp); the camera's hold is off with it (and o... | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_TEST_HORN` | `engine/vk_engine/vehicles/car_horn.cpp` |  |  |
| `VIBE_TEST_HUD_BAR` | `engine/vk_engine/ui/ui_gamehud.cpp` | VIBE_TEST_HUD_BAR=1: the weapon bar never fades (pictures) | The HUD's look (2026-12-07) |
| `VIBE_TEST_HUD_MODE` | `engine/vk_engine/ui/ui_hud.cpp` |  | "I want to change ..." -> open this |
| `VIBE_TEST_ICE_HALO` | `engine/vk_engine/render/environment.cpp` | VIBE_TEST_ICE_HALO=<0..1>: the ring round the winter sun, held | Lying snow: its surface, edge and colour (2026-12-22) |
| `VIBE_TEST_INCIDENT` | `engine/vk_engine/people/security_world.cpp` | VIBE_TEST_INCIDENT=<frame>,<kind>,<x>,<z>[,<severity>] | The security centre: posts, who goes, the radio (2027-01-01) |
| `VIBE_TEST_INCIDENT_NEAR_POLICE` | `engine/vk_engine/people/security_world.cpp` | VIBE_TEST_INCIDENT_NEAR_POLICE=<frame>,<kind>[,<ahead m>,<aside m>[,<severity>]]: an incident just ahead of the first police unit | People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35) |
| `VIBE_TEST_INSECT` | `engine/vk_engine/places/insects.cpp` |  |  |
| `VIBE_TEST_JEEP` | `engine/vk_engine/jeep.cpp`, `engine/vk_engine/car_crashfx.cpp`, `main.cpp` | VIBE_TEST_JEEP=<throttle>[,<steer>]: drives itself (tests). | People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35) |
| `VIBE_TEST_JEEP_AT` | `engine/vk_engine/jeep.cpp`, `main.cpp` | "<x>,<z>[,<yaw>]": somewhere else (tests) | Crashes round 6: crumple zones that fold, the hard first frame gone, roll-overs, tilt on the network (2026-12-14, agent "crash6") |
| `VIBE_TEST_JEEP_CAM_AT` | `engine/vk_engine/vehicles/car_view.cpp` | [marks2 2026-12-05] VIBE_TEST_JEEP_CAM_AT=<x>,<y>,<z>,<yaw>,<pitch>: while the car stands (after its test route), the view stands there (world, radians - tes... | People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35) |
| `VIBE_TEST_JEEP_DRONE` | `engine/vk_engine/vehicles/car_view.cpp`, `main.cpp` | VIBE_TEST_JEEP_DRONE="[w]<frame>:<yaw>,<pitch>,<distance>[,<height>];...": a drone that follows the driven car, from key to key (video captures) | Round 3: stones that look like stones, the shade under them, the steady drive seen (2026-12-13, agent "pebbles") |
| `VIBE_TEST_JEEP_FLIP` | `engine/vk_engine/jeep.cpp` |  | Cars, 2026-11-27: burnout, speed in the view, the seat view, the chase view in a roll, handling, NPC cars on the ground, snow, head lights by day |
| `VIBE_TEST_JEEP_LIFT` | `engine/vk_engine/jeep.cpp` | VIBE_TEST_JEEP_LIFT=<s>: after <s> seconds at the wheel, the foot off the throttle (tests: the change up on lifting off). | The cage car, fifth round: seams, dents from the physics, tripping, smoke (2026-11-27) |
| `VIBE_TEST_JEEP_LIGHTS` | `engine/vk_engine/jeep.cpp`, `engine/vk_engine/vehicles/car_models.cpp` | tests: the head lights on | Cars, 2026-11-27: burnout, speed in the view, the seat view, the chase view in a roll, handling, NPC cars on the ground, snow, head lights by day |
| `VIBE_TEST_JEEP_ORBIT` | `engine/vk_engine/vehicles/car_view.cpp` | the boost: the view falls back 0.7 m as it comes in - 2026-12-03 | Vehicle impacts on pedestrians |
| `VIBE_TEST_JEEP_PERF` | `engine/vk_engine/jeep.cpp` | on open ground: only up to 60, and a second there - the room is the apron's | The brush tyre and the stability helper (2026-12-04; the default since round 4) |
| `VIBE_TEST_JEEP_RAW` | `engine/vk_engine/vehicles/car_view.cpp` | tests: as it was, the last step's place | Cars: drawn between physics steps, and on the network (2026-11-23, night) |
| `VIBE_TEST_JEEP_RUN` | `engine/vk_engine/jeep.cpp` |  | Cars, the round of 2026-12-04: who sits in a car, calipers, brake lamps, lorries that steer |
| `VIBE_TEST_JEEP_SKID` | `engine/vk_engine/jeep.cpp` | VIBE_TEST_JEEP_SKID=<s>: after <s> seconds at the wheel, full lock and the handbrake (tests). | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_TEST_JEEP_STEPS` | `engine/vk_engine/jeep.cpp` |  | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_TEST_JEEP_TURBO` | `engine/vk_engine/jeep.cpp` | tests: held all the time | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_TEST_JEEP_TURN` | `engine/vk_engine/jeep.cpp` | VIBE_TEST_JEEP_TURN=<s>: after <s> seconds at the wheel, full lock, the throttle held (tests: how hard it corners). | Tyres and handling (2026-11-22, late) |
| `VIBE_TEST_JEEP_VIEW` | `engine/vk_engine/jeep.cpp`, `main.cpp` | tests: which view; "<s>:<view>,<s>:<view>,...": by the seconds at the wheel - carsnd 2026-12-12 | The driven car's voice: cabin, shifts, limiter, pops, start and stop, the road, the echo (2026-12-12, agent "carsnd") |
| `VIBE_TEST_JET_PASS` | `engine/vk_engine/vehicles/spacejets.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_JUKE_SKIP` | `levels/city/code/station_detail.cpp` |  | Fine detail and music (2026-12-03) |
| `VIBE_TEST_KELP` | `engine/vk_engine/nature/plant_gpu.cpp` | VIBE_TEST_KELP=1: kelp on any bed of its depth (not only rock) - a kelp forest to look at | The sea's shore and life: seaweed, the tidal zone, the strand line, gulls, fish (2026-12-01) |
| `VIBE_TEST_KEYS` | `engine/vk_engine/jeep.cpp` | VIBE_TEST_KEYS="<s>:<keys>;...": the player's own keys by the clock (W S A D, H handbrake, B boost), through the keyboard's own path | `src/engine/vk_engine/` by topic |
| `VIBE_TEST_KITE` | `levels/city/code/kites.cpp` |  |  |
| `VIBE_TEST_KNOCK` | `engine/vk_engine/places/roadside_break.cpp` | VIBE_TEST_KNOCK=<frame>[,<km/h>]: the nearest lamp and sign knocked over as by a car (a still test) | What breaks beside the road: signs, lamps, posts, the track's boards and bales (2026-12-04) |
| `VIBE_TEST_LAMPS` | `engine/vk_engine/car_lamps.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_LAMP_STILL` | `engine/vk_engine/render/lights.cpp` |  | Post effects after the reference game (2026-11-26) |
| `VIBE_TEST_LAND` | `engine/vk_engine/car_damage.cpp` | <frame>,<what>,<km/h>[;<what>,<km/h>...]: the driven car off the race track's kicker / table, or dropped (drop<h>, nose<h>, side<h>), its landing logged | Landings: what a jump costs (2026-12-05) |
| `VIBE_TEST_LANTERN` | `levels/city/code/strongbox.cpp` | VIBE_TEST_LANTERN=<frame>: tests - the old cabin's lantern is lit at that frame | The old shed (2026-12-24) |
| `VIBE_TEST_LAN_ACT` | `engine/vk_engine/core/game_loop.cpp`, `engine/vk_engine/game_loop_test.cpp` | VIBE_TEST_LAN_ACT="<ms>:<keys>;...": a scripted player by the session's clock - W S A D, B sprint, R aim, F fire (2026-12-13, lananim) |  |
| `VIBE_TEST_LIFT` | `levels/city/code/tower.cpp` |  | The tower's inside: working lifts, floor 33, Ritler's apartment (2026-12-13, agent "station") |
| `VIBE_TEST_LIGHTNING` | `engine/vk_engine/render/environment.cpp` | VIBE_TEST_LIGHTNING=1: a strike every ~0.7 s, 500 m straight ahead (captures). | Working on it |
| `VIBE_TEST_LINEUP` | `engine/vk_engine/people/cast_lineup.cpp` | VIBE_TEST_LINEUP=<frame>,<kind>[,<columns>[,<rows>[,<m away>..]]]: people side by side before the player, to look at (docs/systems/characters.md) | A line-up: the cast side by side (2027-01-01) |
| `VIBE_TEST_LOADER_HOLD` | `engine/vk_engine/loader_screen.cpp` |  | The loading screen (2026-12-03) |
| `VIBE_TEST_LOOK_CAM` | `engine/vk_engine/npc_world.cpp` | VIBE_TEST_LOOK_CAM=1: everybody near keeps looking at the camera (eye and face captures) | Eye contact in third person |
| `VIBE_TEST_LSD` | `engine/vk_engine/terrain/ground_fx.cpp` | .w: VIBE_TEST_LSD=1 shows what the capture covers, magenta, at every distance | The ground and the objects on it: paste, far colour, decals, debris (2026-11-26) |
| `VIBE_TEST_MAP` | `engine/vk_engine/ui/ui_map.cpp` | VIBE_TEST_MAP=<metres a pixel>[,x,z]: the full map open at frame 5 (at x, z; else where the player is) | The HUD's look (2026-12-07) |
| `VIBE_TEST_MBRICKS` | `engine/vk_engine/player/mbricks_player.cpp` | VIBE_TEST_MBRICKS=<frame>: the scripted walk / turn / stop / turn on the spot / sit, passes alternating motion matching and MotionBricks (player/mbricks_play... | `src/engine/vk_engine/` by topic |
| `VIBE_TEST_MBRICKS2` | `engine/vk_engine/game_loop_test.cpp`, `engine/vk_engine/player/mbricks_player.cpp` | VIBE_TEST_RACE=run/quick/results/wreck/armed: a race at the dirt track run by hooks (levels/city/code/race_game.cpp); the camera's hold is off with it (and o... | `src/engine/vk_engine/` by topic |
| `VIBE_TEST_MEDIC` | `engine/vk_engine/people/medic_world.cpp` |  | The hospital and the ambulances (2026-12-01) |
| `VIBE_TEST_MEGALODON` | `engine/vk_engine/people/sharks.cpp` |  | The trailer |
| `VIBE_TEST_MENU` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/ui/ui_menu.cpp`, `engine/vk_engine/ui/ui_pause.cpp` +2 | a test's: done | People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35) |
| `VIBE_TEST_MIRAGE` | `engine/vk_engine/render/lens_fx.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_TEST_MOONLOG` | `engine/vk_engine/render/environment.cpp` |  |  |
| `VIBE_TEST_MOON_SIZE` | `engine/vk_engine/render/lens_fx.cpp` | tests: a bigger disc to see its phase | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_TEST_MOVE` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/game_loop_test.cpp` |  | The player's uniform; a held look (2026-12-11, agent "uniform"; protocol 54) |
| `VIBE_TEST_NEAR_CHART` | `engine/vk_engine/places/charts.cpp` | VIBE_TEST_NEAR_CHART=1: leave home's chart 3 km out already (the same place in both kinds of chart, for comparing). | The clouds in a big world (2026-11-24) |
| `VIBE_TEST_NET_HOST` | `engine/vk_engine/net/multiplayer.cpp` | Loopback listener for net_crowd.sh. Zero chooses a free UDP port. | Reproduce the load test |
| `VIBE_TEST_NET_NOTICE` | `engine/net/net.cpp` | VIBE_TEST_NET_NOTICE=1: as if a game of a newer version were on the network (a picture of the notice with one copy) | The second round: the players' states, the acceleration, haze, the notice (2026-12-13, agent "netint2"; protocol 60) |
| `VIBE_TEST_NF_CHECK` | `engine/vk_engine/nature/veg_stream.cpp` | VIBE_TEST_NF_CHECK=1: every bake of the near ground is made whole as well and compared with the one that took from the last (with VIBE_LOG_NF=1) | 2026-12-29: the ground patches' heights are kept, and what looked like a saving but was none |
| `VIBE_TEST_NF_REBAKE` | `engine/vk_engine/nature/veg_stream.cpp` | VIBE_TEST_NF_REBAKE=1: bake again every few seconds (the in-frame upload path, without having to move). | Leaving the planet (state: 2026-11-18) |
| `VIBE_TEST_NO_CLOSE` | `engine/window.cpp` |  | Build setup |
| `VIBE_TEST_NO_LAMP_SHADOW` | `engine/vk_engine/render/lights.cpp` | 1: no light of the list casts a shadow ray (to measure what the lamps' shadow rays cost) | The visibility pass (2026-12-05): shadow and occlusion rays before the lighting, by tiles, at the quarter rate |
| `VIBE_TEST_NO_UPSCALER` | `engine/vk_engine/core/setup.cpp` | VIBE_TEST_NO_UPSCALER=1: as an exe built without any upscaler (the fallback: full size, plain anti-aliasing) | Frame time: how to measure it, and the speed settings (state: 2026-11-21) |
| `VIBE_TEST_NPC_CAR` | `engine/vk_engine/vehicles/car_taking.cpp` |  | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_TEST_NPC_HOLD` | `engine/vk_engine/npc_world.cpp` | VIBE_TEST_NPC_HOLD=<frame>,<frame>..: the NPCs' weapon hold as before 2026-12-10 until the first frame, the new one until the next, and so on (before / after... | Officers who look like officers; the NPCs' weapon hold (2026-12-10, agent "cops") |
| `VIBE_TEST_NPC_INJURY` | `engine/vk_engine/npc_world.cpp` | VIBE_TEST_NPC_INJURY=first,second[,height[,zone]] hits the camera subject twice. A zone traces to the animated part. | Hit reactions |
| `VIBE_TEST_NPC_KILL` | `engine/vk_engine/npc_world.cpp` |  | Animation round 5 (2026-12-09, agent "anim5"): shot bodies thrown by their reaction clip, small people, arms in the air, the player's height |
| `VIBE_TEST_NPC_PISTOL` | `engine/vk_engine/npc_world.cpp` | VIBE_TEST_NPC_PISTOL=1: every armed person holds the service pistol (pictures of the two-hand hold on a guard at his post) | People's kit leftovers: a police cap, pilots, women workers, the service pistol, the hero's wrist (2026-12-10, agent "kit") |
| `VIBE_TEST_NPC_SHOOT` | `engine/vk_engine/core/game_loop.cpp`, `engine/vk_engine/people/npc_hits.cpp` |  | Ragdolls (`vk_engine/people/ragdoll.cpp`, `PhysicsWorld::add_ragdoll`) |
| `VIBE_TEST_OBJECTS` | `engine/vk_engine/places/objects.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_OBJECTS_R` | `engine/vk_engine/places/objects.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_OLD_KNOCK` | `engine/vk_engine/people/ragdoll.cpp` | body along. VIBE_TEST_OLD_KNOCK=1: as it was, to show the fault.) | Hit physics: bullets, cars, blasts (2026-12-03) |
| `VIBE_TEST_OUTDOOR` | `engine/vk_engine/places/outdoor.cpp` | VIBE_TEST_OUTDOOR=<frame>:<kind>=<spec>;..: from that frame on the hook of that kind (YACHT, BALLOON, GLIDER, KITE, INSECT, DOG) is set to spec, till the next |  |
| `VIBE_TEST_PAD` | `engine/window.cpp`, `engine/vk_engine/jeep.cpp`, `engine/vk_engine/player/aim_assist.cpp` +1 | the synthetic controller's test: what the car made of it - window.cpp | People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35) |
| `VIBE_TEST_PAD_LIGHTS_THROUGH` | `engine/vk_engine/fx.cpp` | tests: as it was | Sound in space (2026-11-25; car sound, fifth pass) |
| `VIBE_TEST_PAINT_GLOSS` | `engine/vk_engine/vehicles/car_shared.h` |  | Cars: more than one, marks, smoke, the driver (2026-11-22) |
| `VIBE_TEST_PAINT_MATTE` | `engine/vk_engine/vehicles/car_shared.h` |  | Cars: more than one, marks, smoke, the driver (2026-11-22) |
| `VIBE_TEST_PAN` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/game_loop_test.cpp` | VIBE_TEST_PAN=<rad/s>: steady yaw pan (motion artefact captures). | The terrain's temporal upscaler (2026-11-24) |
| `VIBE_TEST_PARTICLES` | `engine/vk_engine/gpu_particles_gpu.cpp` |  | GPU particles (2026-12-01) |
| `VIBE_TEST_PARTY_BOWL` | `levels/city/code/party_centre.cpp` |  | Afterglow, the party centre (2026-12-22) |
| `VIBE_TEST_PARTY_DANCE` | `levels/city/code/party_centre.cpp` | VIBE_TEST_PARTY_DANCE=<frame>: the player dances from then on (E on the club's floor) | Afterglow, the party centre (2026-12-22) |
| `VIBE_TEST_PARTY_HOUR` | `levels/city/code/party_centre.cpp` | VIBE_TEST_PARTY_HOUR=<h>: the hour the party centre's guests and lamps keep, whatever the sky's clock says (the film: a night goes over while they bowl) | The trailer |
| `VIBE_TEST_PARTY_LOOK` | `levels/city/code/party_centre.cpp` |  | Afterglow, the party centre (2026-12-22) |
| `VIBE_TEST_PARTY_ROLL` | `levels/city/code/party_centre.cpp` | VIBE_TEST_PARTY_ROLL=<lane>,<second of anim_time_>: that lane's guest begins a throw then, and every pin goes over | The trailer |
| `VIBE_TEST_PATCH_SPLIT` | `engine/vk_engine/terrain/terrain_patches.cpp`, `platform/macos/platform.cpp` | the ground's mesh a little coarser | Levels of detail and shader builds |
| `VIBE_TEST_PEBBLES` | `engine/vk_engine/vehicles/pebbles.cpp` | VIBE_TEST_PEBBLES=<stones a second>: the rear wheels throw that many, on any ground | Pebbles off the wheels (2026-12-13, agent "pebbles") |
| `VIBE_TEST_PHONE` | `engine/vk_engine/npc_world.cpp` | VIBE_TEST_PHONE=14/15: everybody who stands has his phone at his ear, or before his face for a picture (captures) | A line-up: the cast side by side (2027-01-01) |
| `VIBE_TEST_PILEUP` | `engine/vk_engine/vehicles/car_crash.cpp` |  |  |
| `VIBE_TEST_PILOT` | `engine/vk_engine/vehicles/pilot.cpp`, `main.cpp` |  | People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35) |
| `VIBE_TEST_PILOT_CAM` | `engine/vk_engine/vehicles/pilot.cpp`, `main.cpp` | VIBE_TEST_PILOT_CAM=n: start in camera n; set to anything else it is 1, as it was | Trainer audio |
| `VIBE_TEST_PILOT_CLIMB` | `engine/vk_engine/vehicles/pilot.cpp` | VIBE_TEST_PILOT_CLIMB=<y0>,<y1>,<frames>: with VIBE_TEST_PILOT=<f>,3 the aircraft starts at height y0 and the test autopilot climbs evenly to y1 at ~90 m/s |  |
| `VIBE_TEST_PILOT_LIGHTS` | `engine/vk_engine/vehicles/pilot.cpp` |  |  |
| `VIBE_TEST_PILOT_PATH` | `engine/vk_engine/vehicles/pilot.cpp` | VIBE_TEST_PILOT_PATH=<m/s>;<h1>,<h2>,..;x,z;x,z;..: the flown aircraft does the circuit once at each height; [path] lines; the run ends after the last lap | The trailer |
| `VIBE_TEST_PILOT_ROLL` | `engine/vk_engine/vehicles/pilot.cpp`, `main.cpp` | VIBE_TEST_PILOT_ROLL=<frame>,<stick>,<frames>: the test autopilot holds the roll stick over for that long |  |
| `VIBE_TEST_PLACE_ARRIVE` | `engine/vk_engine/places/package_stream.cpp` | VIBE_TEST_PLACE_ARRIVE=<frame>:<folder>: at that frame the place package in that folder arrives as a server's would - its ground into the level's registry, t... | Step F: the packed index, lazy sidecars, colliders of their own, a package that arrives (2026-12-09, agent "pkgd") |
| `VIBE_TEST_PLANET_T` | `engine/vk_engine/render/environment.cpp` | VIBE_TEST_PLANET_T=<s>: the planet's weather of that moment, held (pictures that must be the same every time) | The planet's own weather (2026-12-27) |
| `VIBE_TEST_PLAY` | `engine/vk_engine/core/game_loop.cpp`, `engine/vk_engine/game_loop_test.cpp`, `main.cpp` | VIBE_TEST_PLAY="<frame>:<keys>[,<turn>[,<pitch>]];...": a scripted player - W S A D, B sprint, J jump, K crouch, F fire, R aim, L reload, 2 3 4 5 0 weapons, ... | Player parachute |
| `VIBE_TEST_POLICE_VOICE` | `engine/vk_engine/people/police_voice.cpp` | VIBE_TEST_POLICE_VOICE=<frame>,<m>[,<group>]: a police line every 3 s from <m> metres ahead of the listener (negative: from behind the nearest car) | Police voices: 144 recorded lines of 12 officers, heard in the world (2026-12-13, agent "polvoice") |
| `VIBE_TEST_POSTURE` | `engine/vk_engine/people/stances.cpp` | VIBE_TEST_POSTURE=<row>[,<frames>[,<by>]]: whoever stands about takes the postures of stances.txt from that row on (0 frames: keeps it) | A line-up: the cast side by side (2027-01-01) |
| `VIBE_TEST_RACE` | `engine/vk_engine/game_loop_test.cpp`, `levels/city/code/race_game.cpp` | VIBE_TEST_RACE=run/quick/results/wreck/armed/leave: a race run by hooks (see above) | The HUD's look (2026-12-07) |
| `VIBE_TEST_RACE_COUNT` | `levels/city/code/race_game.cpp` | VIBE_TEST_RACE_COUNT=<seconds>: how long a test's race counts down (a film: the world comes in round a camera that starts far from the grid) |  |
| `VIBE_TEST_RAGDOLL` | `engine/vk_engine/player_body.cpp` |  | Ragdolls (`vk_engine/people/ragdoll.cpp`, `PhysicsWorld::add_ragdoll`) |
| `VIBE_TEST_RAGDOLL_N` | `engine/vk_engine/player_body.cpp` | VIBE_TEST_RAGDOLL_N=<n> (at most 6): that many bodies in a row across the view, 2.6 m apart (a fallen body must not land on its neighbour), each shot from an... | Animation round 4 (2026-12-09, agent "anim4"): into and out of a high cab, a shot body that ended squatting |
| `VIBE_TEST_RAGDOLL_POWER` | `engine/vk_engine/player_body.cpp` |  |  |
| `VIBE_TEST_RAGDOLL_Y` | `engine/vk_engine/player_body.cpp` |  |  |
| `VIBE_TEST_RAINBOW` | `engine/vk_engine/render/environment.cpp` | now and then. (VIBE_TEST_RAINBOW=<0..1>, VIBE_TEST_FAR_RAIN=<0..1>: held) | Weather that changes by itself (2026-12-25) |
| `VIBE_TEST_RAIN_LENS` | `engine/vk_engine/render/lens_fx.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_TEST_REALTIME` | `engine/vk_engine.cpp`, `engine/vk_engine/player/mbricks_player.cpp` |  | `src/engine/vk_engine/` by topic |
| `VIBE_TEST_REC` | `engine/video_rec.cpp` | VIBE_TEST_REC="<frame>:f6,<seconds>s:f7,...": the movie recorder's keys at those frames / seconds after the first frame (F6 record / continue, F7 pause / save) | Movie recorder (F6 / F7, 2026-12-14, agent "rec") |
| `VIBE_TEST_REGIONAL` | `engine/vk_engine/places/charter_world.cpp` | VIBE_TEST_REGIONAL=<s>: the aircraft at home's stand, so far into its visit | Airfield departure hall |
| `VIBE_TEST_REGISTER` | `engine/vk_engine/places/far_sectors.cpp`, `engine/vk_engine/places/sectors.cpp` | VIBE_TEST_REGISTER=<folder / URL>: one more register of sectors, as a `register` line of world_sources.txt |  |
| `VIBE_TEST_RELOAD_SHOTS` | `engine/vk_engine/player_body.cpp` |  | Gunfire's look and reloading (2026-12-13, agent "gunfx") |
| `VIBE_TEST_RESIT` | `npc/npc_people.cpp` | VIBE_TEST_RESIT=<s>: people on seats get up after <s> seconds and sit straight down again on the same seat (captures) | The clip audit and the cook's clean-ups (2026-12-08, agent "animpol") |
| `VIBE_TEST_RESI_WALK` | `engine/vk_engine/places/residential.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_REVERSE` | `engine/vk_engine/jeep.cpp` |  |  |
| `VIBE_TEST_RIDE` | `engine/vk_engine/jeep.cpp` | VIBE_TEST_RIDE=1: gets in beside the first driver another machine tells of - tests | Cars: the dial, turbo, a passenger, street lamps (2026-11-23, night 2) |
| `VIBE_TEST_RIDE_AIM` | `engine/vk_engine/car_entry.cpp` |  | Getting in and out of a car; a passenger who shoots (2026-11-27) |
| `VIBE_TEST_RIDE_CAM` | `engine/vk_engine/car_entry.cpp`, `engine/vk_engine/places/props.cpp`, `engine/vk_engine/player_body.cpp` | read once: this runs every frame | Getting in and out of a car; a passenger who shoots (2026-11-27) |
| `VIBE_TEST_RIDE_IN` | `engine/vk_engine/jeep.cpp` | VIBE_TEST_RIDE_IN=<car>[,<frame>]: in that car's other seat as a passenger from that frame, nobody driving it - tests: leaning out | Getting in and out of a car; a passenger who shoots (2026-11-27) |
| `VIBE_TEST_RIDE_LEAN` | `engine/vk_engine/car_entry.cpp` |  | Getting in and out of a car; a passenger who shoots (2026-11-27) |
| `VIBE_TEST_RIPPLE` | `engine/vk_engine/water/water_sim.cpp` | VIBE_TEST_RIPPLE=<k>: a made-up wader circling 6 m in front of the camera | The water after the reference game, second round: one set of wave functions (2026-11-26, evening) |
| `VIBE_TEST_ROCKET` | `levels/city/code/rocket.cpp`, `main.cpp` | VIBE_TEST_ROCKET=<s>: press the button after that many seconds (captures). | Leaving the planet (state: 2026-11-18) |
| `VIBE_TEST_ROCKET_CAM` | `levels/city/code/rocket.cpp` |  | Leaving the planet (state: 2026-11-18) |
| `VIBE_TEST_ROCKET_T` | `levels/city/code/rocket.cpp` |  | Leaving the planet (state: 2026-11-18) |
| `VIBE_TEST_ROCKET_UP` | `levels/city/code/rocket.cpp` | VIBE_TEST_ROCKET_UP=<s>: the rocket has left that many seconds ago when the game begins (a film's next run of the same launch: tools/video/one_take.py) |  |
| `VIBE_TEST_ROCKS` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/nature/rock_formations.cpp`, `engine/world_props.cpp` | VIBE_TEST_ROCKS=x,z: the whole kit in a row from there, along the hillside, fronts down the slope. | Rock contacts |
| `VIBE_TEST_ROCK_DROP` | `engine/vk_engine/nature/rock_formations_gpu.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_TEST_ROCK_ROADS` | `engine/vk_engine/nature/rock_formations_gpu.cpp` |  | Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26) |
| `VIBE_TEST_ROOMS_DARK` | `engine/vk_engine/places/package_stream.cpp` | VIBE_TEST_ROOMS_DARK=1: no lamp inside burns - what is still seen in a closed room is light that leaked in |  |
| `VIBE_TEST_ROUTE` | `engine/vk_engine/game_loop_test.cpp` |  | Streaming gardens and vehicle ground |
| `VIBE_TEST_RR_SEQ` | `engine/vk_engine/render/dlss.cpp` |  | Measurements on 20 December 2026 |
| `VIBE_TEST_SAM` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/vehicles/aa.cpp` | Test hook: VIBE_TEST_SAM=1 makes the launchers fire as fast as they can lock. |  |
| `VIBE_TEST_SAY` | `engine/vk_engine/ui/ui_gamehud.cpp` | VIBE_TEST_SAY=<line>: the residents' lines from that one on, one every four seconds, two people in turn beside the player | Resident schedules and local encounters |
| `VIBE_TEST_SCALE_UI` | `engine/vk_engine.cpp` |  | Graphics quality rows (2026-11-23) |
| `VIBE_TEST_SEASON` | `engine/vk_engine/render/environment.cpp` | VIBE_TEST_SEASON=<frame>:<season 0..3>[:<weather type>]: set the season (and the type) at that frame - the change of season live, without the network (VIBE_T... |  |
| `VIBE_TEST_SHADE` | `engine/vk_engine/core/gfx_quality.cpp` |  | The shading test: drop-downs per part of the picture (2026-11-24) |
| `VIBE_TEST_SHADOWS` | `engine/vk_engine/core/settings.cpp` |  | Round of 2026-11-22, evening: car park, bridge, lights, screens, quality levels |
| `VIBE_TEST_SHAKE` | `engine/vk_engine/render/world_render.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_SHARK` | `engine/vk_engine/people/sharks.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_SHARK_EATS` | `engine/vk_engine/people/sharks.cpp` | VIBE_TEST_SHARK_EATS="1[,back,down,tilt]": the film camera is in the megalodon's mouth from its bite on (metres behind and under its mouth's point, the look'... | The trailer |
| `VIBE_TEST_SHARK_MOOD` | `engine/vk_engine/people/sharks.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_SHARK_NEAR` | `engine/vk_engine/people/sharks.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_SHARK_PREY` | `engine/vk_engine/people/sharks.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_SHIMMER` | `engine/vk_engine/render/lens_fx.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_TEST_SHOOTDOWN` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/vehicles/spacejets.cpp` | Test hook: VIBE_TEST_SHOOTDOWN=<s> downs every jet after <s> s of flight once it is within 450 m of the camera. |  |
| `VIBE_TEST_SHOOTOUT` | `engine/vk_engine/people/wanted_world.cpp` | VIBE_TEST_SHOOTOUT=<frame>,<cars>,<stars>[,<metres>[,<soldiers>]]: at that frame so many patrol cars stop on the road round the player (the last so many of t... | A shootout in the street: hiding, coming up, leaning out (2027-01-01) |
| `VIBE_TEST_SHOULDER` | `engine/vk_engine/player_body.cpp` | VIBE_TEST_SHOULDER=<frame>,<frame>..: the collarbones without their floor (as before 2026-12-10) until the first frame, with it until the next, and so on (be... | Shoulders at their height: the collarbones never sink to a held hand (2026-12-10, agent "shoulder") |
| `VIBE_TEST_SIMPLE` | `engine/vk_engine/core/gfx_quality.cpp` |  | "Simplest shading": a measuring mode (2026-11-24) |
| `VIBE_TEST_SIREN` | `engine/vk_engine/vehicles/car_audio.cpp`, `engine/vk_engine/npc_world.cpp` | tests: every police car's siren on, and it stays on | The trailer |
| `VIBE_TEST_SIT` | `engine/vk_engine/player/seat.cpp` | VIBE_TEST_SIT=<frame>[,<kind>[,<x>,<z>]]: the player is put by the nearest free seat (of that kind: chair, stool, sunbed, towel; nearest x, z when given) 400... | The player on a seat: chairs, bar stools, sunbeds, towels (2026-12-10, agent "sit"; protocol 53) |
| `VIBE_TEST_SITE` | `engine/vk_engine.cpp` |  | Sites: the hand-made places (2026-11-22) |
| `VIBE_TEST_SITE_HOP` | `engine/vk_engine/places/sites.cpp` |  | Sites: the hand-made places (2026-11-22) |
| `VIBE_TEST_SIT_HOLD` | `engine/vk_engine/player/seat.cpp` | VIBE_TEST_SIT_HOLD=<frames>: with VIBE_TEST_SIT, he gets up that many frames after he is seated (300) | The player on a seat: chairs, bar stools, sunbeds, towels (2026-12-10, agent "sit"; protocol 53) |
| `VIBE_TEST_SIT_SHOTS` | `engine/vk_engine/player/seat.cpp` | VIBE_TEST_SIT_SHOTS=<tag>: pictures build/trshot/sit_<tag>_NN_<what>.png of the test's sitting down and getting up (with the HUD) | The player on a seat: chairs, bar stools, sunbeds, towels (2026-12-10, agent "sit"; protocol 53) |
| `VIBE_TEST_SIZE` | `engine/vk_engine.cpp`, `engine/vk_engine/core/descriptors.cpp`, `main.cpp` |  | Working on it |
| `VIBE_TEST_SKY_JITTER` | `engine/vk_engine/render/frame.cpp` | VIBE_TEST_SKY_JITTER=1 puts the jitter back (to compare). | Working on it |
| `VIBE_TEST_SKY_OLD` | `engine/vk_engine/places/package_stream.cpp` | sharp shadows to lose. VIBE_TEST_SKY_OLD=<frame>: the old shadowed lamps until that frame (a before / after). | The tower's inside: working lifts, floor 33, Ritler's apartment (2026-12-13, agent "station") |
| `VIBE_TEST_SLEEP` | `engine/vk_engine/player/sleep.cpp` | VIBE_TEST_SLEEP=<frame>: tests - beside the nearest bed, then lies down at that frame | People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35) |
| `VIBE_TEST_SMOKE_COLD` | `engine/vk_engine/car_smoke.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_TEST_SMOKE_ENGINE` | `engine/vk_engine/car_smoke.cpp` |  | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_TEST_SPEAK_SHOTS` | `engine/vk_engine/player_body.cpp` | VIBE_TEST_SPEAK_SHOTS=<tag>: while the player says a line in a talk, a picture every 9 frames - build/trshot/<tag>_speak_NN.png (60 at most) | Brows that are brows; the player's body speaks; the soldier's jaw (2026-12-10, agent "brows") |
| `VIBE_TEST_SPOT_BUY` | `levels/city/code/spotting.cpp` | VIBE_TEST_SPOT_BUY=<frame>[,<n>]: buys at the counter from that frame on, one every 30 frames (tests) | The HUD's look (2026-12-07) |
| `VIBE_TEST_SQUAD` | `npc/npc.cpp` | VIBE_TEST_SQUAD=1: the runners as one column of twelve, two abreast (the trailer) | The trailer |
| `VIBE_TEST_STAGES` | `engine/vk_engine/player/tps.cpp` | VIBE_TEST_STAGES=<start>,<frames>:<weapon><f/t>[<orbit>][@<body>]/..: several views of the held weapon in one run (weapon, first or third person, the picture... | Human joint ranges, pops, the head's look (2026-12-08, agent "anim2") |
| `VIBE_TEST_STANCE` | `engine/vk_engine/npc_world.cpp` | VIBE_TEST_STANCE=<n>[,1]: every officer with his pistol out holds himself so (npc/cover_stance.h Stance; 7 aims at the player too), 1: down behind his cover ... | A shootout in the street: hiding, coming up, leaning out (2027-01-01) |
| `VIBE_TEST_STEEP` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/game_loop_test.cpp` |  |  |
| `VIBE_TEST_STEP_OUT` | `engine/vk_engine/car_hits.cpp`, `engine/vk_engine/game_loop_test.cpp` | VIBE_TEST_RACE=run/quick/results/wreck/armed: a race at the dirt track run by hooks (levels/city/code/race_game.cpp); the camera's hold is off with it (and o... | Hit physics: bullets, cars, blasts (2026-12-03) |
| `VIBE_TEST_STONE_CARPET` | `engine/vk_engine/nature/plant_gpu.cpp`, `engine/vk_engine/render/world_render.cpp` |  | The open ground close up, round 7: the stone carpet (2026-12-13, agent "stones2") |
| `VIBE_TEST_STRIKE` | `engine/vk_engine/core/settings.cpp`, `engine/vk_engine/fx.cpp` |  |  |
| `VIBE_TEST_SWAPCHAIN_FAIL` | `engine/vk_engine/core/setup.cpp` |  | The second machine (AMD): revalidation and the checklist (2026-12-04) |
| `VIBE_TEST_SW_WADER` | `engine/vk_engine/water/water_solver.cpp` | VIBE_TEST_SW_WADER=1: a made-up wader walking a 2 m circle 6 m in front of the camera at 1.2 m/s | The local shallow-water solver, its foam particles, spray (2026-11-26, evening) |
| `VIBE_TEST_TALK` | `engine/vk_engine/people/talk.cpp` | VIBE_TEST_TALK=<frame>: a talk begins at that frame with the nearest talkable person within 8 m (the player turned to her) | Talking to people (2026-12-07) |
| `VIBE_TEST_TALK_CLOSE` | `engine/vk_engine/people/talk.cpp` | VIBE_TEST_TALK_CLOSE=1: every line of a talk in the close-up (pictures of her mouth) | Talking to people (2026-12-07) |
| `VIBE_TEST_TALK_PICK` | `engine/vk_engine/people/talk.cpp` | VIBE_TEST_TALK_PICK=2,1: the choices taken in turn (1 = the first), 1.8 s after they show; when the list runs out, the first | Talking to people (2026-12-07) |
| `VIBE_TEST_TALK_SHOTS` | `engine/vk_engine/people/talk.cpp` | VIBE_TEST_TALK_SHOTS=<tag>: pictures build/trshot/talk_<tag>_NN_<what>.png of the talk (with its HUD); the game closes after the end | Talking to people (2026-12-07) |
| `VIBE_TEST_TALK_TWO` | `engine/vk_engine/people/talk.cpp` | VIBE_TEST_TALK_TWO=1: every line of a talk in the two-shot (her arms in the picture) | Calm talk (2026-12-08, agent "calm") |
| `VIBE_TEST_TEMP` | `engine/vk_engine/render/environment.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_TEST_TOD_JUMP` | `engine/vk_engine/render/light_port.cpp`, `main.cpp` |  | Kestrel Court at night: spot lamps, a black granite that takes light, why the floor mirrors nothing at night (2026-12-10, agent "mallnight") |
| `VIBE_TEST_TOW` | `levels/city/code/tow_yard.cpp` | VIBE_TEST_TOW=<frame>[,<metres>]: a players' car is put in a road lane that far from the player (the tow's test) |  |
| `VIBE_TEST_TPS` | `engine/vk_engine/player/tps.cpp`, `main.cpp` |  | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_TEST_TPS_AIM` | `engine/vk_engine/player/tps.cpp` | VIBE_TEST_TPS_AIM: twice a second. | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_TEST_TPS_LEFT` | `engine/vk_engine/player/tps.cpp` |  | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_TEST_TPS_ORBIT` | `engine/vk_engine/player/tps.cpp` |  | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_TEST_TPS_SHOT` | `engine/vk_engine/player/tps.cpp` |  | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_TEST_TPS_WALK` | `engine/vk_engine/player/tps.cpp` |  | Character animation (`src/anim`, `docs/animation/`) |
| `VIBE_TEST_TRACKS` | `engine/vk_engine/render/post_fx.cpp` | VIBE_TEST_TRACKS=3: no made-up car; the soil's ruts painted red, magenta where the ground counts as soft (terrain_rm_main_light.glsl) | People: shot bodies that flew, empty hands, a bed, the officer at a scene (2026-12-05, protocol 35) |
| `VIBE_TEST_TRACKS_AHEAD` | `engine/vk_engine/render/post_fx.cpp` | VIBE_TEST_TRACKS_AHEAD=<m>: the made-up car's circle that far ahead of the camera (9; 38 puts it across the fine window's edge) | Water round (2026-12-08, agent "water"): the river's racing waves, the beach's breakers, tyre-mark relief |
| `VIBE_TEST_TRAIL_R` | `engine/vk_engine/terrain/grass_trail.cpp` | VIBE_TEST_TRAIL_R=<m>: a wider disc, to see the plants round a standing camera go down | Levels of detail and shader builds |
| `VIBE_TEST_TRAIN` | `engine/vk_engine/places/train_walk.cpp` | VIBE_TEST_TRAIN=<frame>[,<car>]: at that frame the player is put into the nearest train, in the aisle of that car (0 the first; 1) |  |
| `VIBE_TEST_TRAVEL` | `engine/vk_engine/places/package_stream.cpp` | VIBE_TEST_TRAVEL=<frame>:<spot>[,<frame>:<spot>..]: at each frame the player travels to that travel spot (its number in levels/city/world/home.travel, from 0... | Afterglow, the party centre (2026-12-22) |
| `VIBE_TEST_TREES` | `engine/world_props.cpp` |  | Levels of detail and shader builds |
| `VIBE_TEST_TYRES` | `engine/vk_engine/places/tyre_walls.cpp` | VIBE_TEST_TYRES=<frame>[,<km/h>[,<cam>]]: the car driven square into the tyre wall nearest the eye (cam 1: the eye put beside it) | The race track's tyre walls: loose tyres (2026-12-05, protocol 38) |
| `VIBE_TEST_USE` | `engine/vk_engine/jeep.cpp` | VIBE_TEST_USE=<frame>,<frame>: twice - in, and out again | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_TEST_VIEWS` | `engine/vk_engine/game_loop_test.cpp`, `engine/vk_engine/player_body.cpp` | VIBE_TEST_VIEWS=<frames>:<x>,<y>,<z>,<yaw>,<pitch>/<x>,<y>,<z>,<yaw>,<pitch>/..: the held camera stands at each view in turn for <frames> frames, and the log... | The dress rules: who is seen where in what; the cast's self-check (2026-12-10, agent "castfix") |
| `VIBE_TEST_VIEWS_SHOT` | `engine/vk_engine/game_loop_test.cpp` | VIBE_TEST_VIEWS_SHOT=<path.png>: a picture of each view, 20 frames before it ends (<path>_<n>.png) | Streams as data: small rivers into the big river (2026-12-10) |
| `VIBE_TEST_VIEWS_UI` | `engine/vk_engine/game_loop_test.cpp` |  |  |
| `VIBE_TEST_VRS_NEAR` | `engine/vk_engine/render/world_render.cpp` | tests: the distance itself | The ground's shading rate (2026-11-23, night) |
| `VIBE_TEST_WALK` | `engine/vk_engine/game_loop_test.cpp`, `engine/vk_engine/core/settings.cpp` | VIBE_TEST_WALK=run: sprinting straight on (the stairs' test: docs/ARCHITECTURE.md "Stairs"); =walk: a walk (the stick pushed 45 %: 1.8 m/s) | Stairs: the eye over steps, the ground under the way down (2026-12-08) |
| `VIBE_TEST_WANTED` | `engine/vk_engine/people/wanted_world.cpp` | VIBE_TEST_WANTED=<frame>,<stars>: the local player's level set at that frame | Military response |
| `VIBE_TEST_WANTED_GO` | `engine/vk_engine/people/wanted_world.cpp` | VIBE_TEST_WANTED_GO=<frame>,<x>,<z>,<yaw>[/<frame>,...]: the player put there at that frame; more of them: then there (seen, and gone) | Wanted: stars, the police hunt, armed people who fire (2026-12-10, agent "wanted") |
| `VIBE_TEST_WANTED_SCENE` | `engine/vk_engine/people/wanted_world.cpp` |  |  |
| `VIBE_TEST_WATER_WIND` | `engine/vk_engine/render/environment.cpp` |  | World sound and live engines (2026-11-30) |
| `VIBE_TEST_WEAPON` | `engine/vk_engine/core/game_loop.cpp`, `main.cpp` | tests: which weapon is in the hand; 3 = empty hands, 4 = pistol, 5 = Rook | People who look like people; what people carry (2026-11-27) |
| `VIBE_TEST_WEATHER_SCALE` | `engine/vk_engine/render/environment.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_TEST_WEATHER_SEQ` | `engine/vk_engine/render/environment.cpp` |  | Atmosphere, fog and camera weather after the reference game (2026-11-26) |
| `VIBE_TEST_WET` | `engine/vk_engine/render/environment.cpp` | VIBE_TEST_WET=<0..1>: the ground's wetness held - the puddles without waiting for the rain | Looked at, left as they are (2026-12-20, "rlook") |
| `VIBE_TEST_WILD` | `engine/vk_engine/people/wildlife.cpp` |  |  |
| `VIBE_TEST_WIND` | `engine/vk_engine/terrain/wind_fluid.cpp` | VIBE_TEST_WIND=<power>: a vortex about the vertical 6 m in front of the camera | GPU timings on 18 December 2026 |
| `VIBE_TEST_WIND_MS` | `engine/smoke_volume.h` | VIBE_TEST_WIND_MS=<m/s>: the wind the SMOKE takes held at that speed, its own direction (0.3: all but still air) | The station's life, round two (2026-11-25, v0.4.0) |
| `VIBE_TEST_WX` | `engine/vk_engine/net/multiplayer.cpp` | VIBE_TEST_WX=<seconds>:<type>: pick that weather type after that many seconds (sync tests). |  |
| `VIBE_TEST_WX_DAY` | `engine/vk_engine/render/environment.cpp` |  | Weather that changes by itself (2026-12-25) |
| `VIBE_TEST_YACHT` | `levels/city/code/yachts.cpp` |  |  |
| `VIBE_TEST_YIELD` | `engine/vk_engine/people/vehicle_space_world.cpp` |  | One space for every vehicle: no vehicle passes through another (2026-12-01) |
| `VIBE_TEST_ZONE` | `engine/vk_engine/core/game_loop.cpp`, `engine/vk_engine/core/settings.cpp` |  | Working on it |
| `VIBE_TEX_BUDGET_TEST` | `engine/texture.cpp` |  | Video memory and RAM: the report, BC7 at run time, the budget (2026-12-01) |
| `VIBE_TEX_CACHE_SYNC` | `engine/tex_cache.cpp` |  | Video memory and RAM: the report, BC7 at run time, the budget (2026-12-01) |
| `VIBE_TEX_COLD_FULL` | `engine/texture.cpp` | VIBE_TEX_COLD_FULL=1: a big texture without its packed copy goes up whole as RGBA8, as before 2026-12-20 (not at half its size for that run) | Video memory, December 2026 |
| `VIBE_TEX_MAX_DIM` | `engine/texture.cpp` |  |  |
| `VIBE_TEX_STREAM_BUDGET` | `engine/vk_engine/core/tex_stream_gpu.cpp` |  | Texture streaming |
| `VIBE_TEX_STREAM_NO_FADE` | `engine/vk_engine/core/tex_stream_gpu.cpp` |  | Texture streaming |
| `VIBE_TEX_STREAM_TAIL` | `engine/vk_engine/core/tex_stream_gpu.cpp` |  | Texture streaming |
| `VIBE_TLAS_MAX` | `engine/vk_engine/state/ptlas.h` |  | Shoreside measurement on 18 December 2026 |
| `VIBE_TOW_AWAY` | `levels/city/code/tow_yard.cpp` | VIBE_TOW_AWAY=<m>: ... with every player that far from it (default 150 m; tests) |  |
| `VIBE_TOW_LEFT` | `levels/city/code/tow_yard.cpp` | VIBE_TOW_LEFT=<s>: a players' car left in a lane is towed after that long (default 120 s; tests) |  |
| `VIBE_TP_SYNC_BOUNDS` | `engine/vk_engine/terrain/terrain_patches.cpp` | VIBE_TP_SYNC_BOUNDS=1: every box sampled on the frame thread when first looked at (the old way, to compare) | Video memory and RAM, and loading stalls (2026-12-05) |
| `VIBE_TRACE_CAR` | `npc/commute.cpp`, `engine/vk_engine/vehicles/traffic_cars.cpp` |  | The airfield's mouth, second round: a deadlock at the turn, the bus stops, the left-turn pocket measured and left out; cars in the spotters' gravel (2026-12-07, agent "pocket") |
| `VIBE_TREE_NORMAL_FULL` | `engine/vk_engine/places/world_textures.cpp` | shaders ask for this atlas' first mip by its width (tree_atlas.glsl tree_first_mip). VIBE_TREE_NORMAL_FULL=1: whole. | People and effects stream too (2026-12-24) |
| `VIBE_TUFTS_CPU` | `engine/vk_engine/nature/veg_zones.cpp` |  | Levels of detail and shader builds |
| `VIBE_TUFT_SYNC_UPLOAD` | `engine/vk_engine/nature/plant_gpu.cpp` | VIBE_TUFT_SYNC_UPLOAD=1: the blocking upload, as before (to compare). | Video memory and RAM, and loading stalls (2026-12-05) |
| `VIBE_TYRES_OLD` | `engine/vk_engine/places/tyre_walls.cpp` | VIBE_TYRES_OLD=1: the race track's tyre walls as the old solid pieces (no loose tyres) | Step Q: the dirt race track - what stands is a package, what breaks is a list, its ground ships as tiles (2026-12-13, agent "pkg2") |
| `VIBE_TYRE_BRUSH` | `engine/tyre_brush.cpp` |  | The brush tyre and the stability helper (2026-12-04; the default since round 4) |
| `VIBE_TYRE_OLD` | `engine/tyre_brush.cpp` |  | The brush tyre and the stability helper (2026-12-04; the default since round 4) |
| `VIBE_VEG_ASYNC` | `engine/vk_engine/nature/vegetation.cpp` |  |  |
| `VIBE_VEG_DENSE_ROOTS` | `engine/veg_lod.h` |  |  |
| `VIBE_VEG_DENSE_TUBES` | `engine/eztree.cpp` |  |  |
| `VIBE_VEG_FORCE_LOD` | `engine/veg_lod.h` |  | Secondary ray checks |
| `VIBE_VEG_LOD_COLOURS` | `engine/veg_lod.h` |  | Levels of detail and shader builds |
| `VIBE_VEG_NO_EARLY` | `engine/vk_engine/nature/vegetation.cpp` |  |  |
| `VIBE_VEG_NO_EQ` | `engine/vk_engine/nature/vegetation.cpp` |  | Levels of detail and shader builds |
| `VIBE_VEG_NO_FADE` | `engine/veg_lod.h` |  | Levels of detail and shader builds |
| `VIBE_VEG_NO_FLAT` | `engine/vk_engine/nature/vegetation.cpp` | Keep all baked trees on the depth-exporting path for comparison. |  |
| `VIBE_VEG_NO_FOREST_LOD` | `engine/vk_engine/nature/vegetation.cpp` | Use projected size alone even behind dense rows of trees. | Detail inside forests |
| `VIBE_VEG_NO_GROUPS` | `engine/vk_engine/nature/vegetation.cpp` | Use direct, per-instance vegetation culling. |  |
| `VIBE_VEG_NO_HOME_REACH` | `engine/veg_lod.h` |  | Levels of detail and shader builds |
| `VIBE_VEG_NO_ORDER` | `engine/vk_engine/nature/vegetation.cpp` |  |  |
| `VIBE_VEG_NO_VOTE` | `engine/vk_engine/nature/vegetation.cpp` | Use one atomic per visible instance. |  |
| `VIBE_VEG_OLD_BUCKETS` | `engine/veg_lod.h` | VIBE_VEG_OLD_BUCKETS=7: the seven ranges of the first round - without the two under the coarsest mesh | Levels of detail and shader builds |
| `VIBE_VEG_PLACE_OLD` | `engine/world_props.cpp` |  | Start-up: the timeline and what was done about it (2026-12-04) |
| `VIBE_VEG_RT_NO_MEDIUM` | `engine/vk_engine/render/rt.cpp` |  |  |
| `VIBE_VEG_RT_OLD_PICK` | `engine/vk_engine/render/rt.cpp` | VIBE_VEG_RT_OLD_PICK=1: every pick of the traced trees is a new list and a full build, as before 2026-12-10 (to compare) | Frame hitches on a busy machine: `tlas`, `+physics`, the traced trees (2026-12-10, agent "hitch", second part) |
| `VIBE_VEG_TRI_PX` | `engine/vk_engine/nature/vegetation.cpp` |  | 2026-12-24: where the frame goes now, and what was changed |
| `VIBE_VEG_WHOLE_FEET` | `engine/vk_engine/nature/vegetation.cpp` | VIBE_VEG_WHOLE_FEET=1: far trees keep all their roots - a before picture | What a far tree spends its triangles on (2027-01-02) |
| `VIBE_VK_13` | `engine/vk_engine/core/setup.cpp` |  | Vulkan 1.4 (2026-12-03) |
| `VIBE_VK_VALIDATION` | `engine/vk_engine/core/setup.cpp`, `engine/vk_engine/internal.h` | VIBE_VK_VALIDATION=sync keeps the CPU checks without instrumenting shaders. | The second machine (AMD): revalidation and the checklist (2026-12-04) |
| `VIBE_VRAM_LIMIT` | `engine/vk_engine/core/tex_stream_gpu.cpp` |  | One director for all streamers, and models in tiers of detail (2026-12-25) |
| `VIBE_WALK_OLD` | `engine/vk_engine/places/props.cpp`, `engine/vk_engine/core/game_loop.cpp` |  | Walking, glass, debris, the control house's path (2026-11-27) |
| `VIBE_WALK_STEP` | `engine/vk_engine/core/game_loop.cpp` |  | Walking, glass, debris, the control house's path (2026-11-27) |
| `VIBE_WANTED_GOD` | `engine/vk_engine/people/wanted_world.cpp` | VIBE_WANTED_GOD=1: the NPCs' hits are logged, not taken | Wanted: stars, the police hunt, armed people who fire (2026-12-10, agent "wanted") |
| `VIBE_WANTED_LOOK` | `engine/vk_engine/people/wanted_world.cpp` | VIBE_WANTED_LOOK=1: before each picture the view turns to the nearest unit or armed person who fires (or an officer busy at a scene) | Wanted: stars, the police hunt, armed people who fire (2026-12-10, agent "wanted") |
| `VIBE_WANTED_SHOTS` | `engine/vk_engine/people/wanted_world.cpp` | VIBE_WANTED_SHOTS=<frame>,<frame>,...: pictures P_w0.png .. at those frames | Wanted: stars, the police hunt, armed people who fire (2026-12-10, agent "wanted") |
| `VIBE_WARM_ROOMS` | `engine/vk_engine/core/descriptors.cpp` | =1: orange as before 2026-12-02 |  |
| `VIBE_WATER_GROWTH` | `engine/vk_engine/water/water_wet.cpp` |  | Materials at the water, a wider stream, the sea's projected grid (2026-11-26, night) |
| `VIBE_WATER_HISTORY` | `engine/vk_engine/water/terrain_water_pass.cpp` |  |  |
| `VIBE_WINDOWED` | `engine/vk_engine.cpp` | VIBE_WINDOWED=1: a player's start as a window even when the game was left borderless | Frame time: how to measure it, and the speed settings (state: 2026-11-21) |
| `VIBE_WOOD_SHADE` | `engine/vk_engine/core/descriptors.cpp` | VIBE_WOOD_SHADE=<k>: how much of the wood's hue its shade gets, 0 none .. 1 | Forest shade |
| `VIBE_WORKS_CAM` | `engine/vk_engine/people/works_world.cpp` |  | Wrecks, recovery trucks, works vehicles that pass, engines that last (2026-12-05) |
| `VIBE_WORKS_FAST` | `engine/vk_engine/people/works_world.cpp` |  | Wrecks, recovery trucks, works vehicles that pass, engines that last (2026-12-05) |
| `VIBE_WORKS_SHOTS` | `engine/vk_engine/people/works_world.cpp` |  | Wrecks, recovery trucks, works vehicles that pass, engines that last (2026-12-05) |
| `VIBE_WORKS_TEAMS` | `engine/vk_engine/people/works_world.cpp` |  | The road works: the depot, the repair teams (2026-12-04) |
| `VIBE_WORLD_SOURCES` | `engine/world_sources.cpp` | VIBE_WORLD_SOURCES=0: without worlds/ and world_sources.txt (the unit tests: tools/dev/test.sh) |  |
| `VIBE_WVEG_OUTRUN` | `engine/vk_engine/nature/veg_stream.cpp` | VIBE_WVEG_OUTRUN=<m/s>: the speed the streamed woods are given up at (900: as before 2026-12-25) | Popping in fast flight, far shadows and skylines (2026-12-25) |
| `VIBE_WX_STEADY` | `engine/vk_engine/render/environment.cpp` | the story, the animation clock held, VIBE_WX_STEADY=1. VIBE_TEST_WX_DAY=<0..1>: that moment, held. | Weather that changes by itself (2026-12-25) |
