# Vibe architecture

[Graphics presets, measured frame generation and GPU experiments](systems/performance.md#graphics-presets-and-frame-pacing-20-december-2026) · 20 December 2026

Start with the [code map](systems/code-map.md) for the source tree, common changes and conventions. Each system page collects the design decisions and measurements for that area. Dated notes describe the build at that time.

Check [area ownership](OWNERS.md) before coordinating changes in the shared checkout. When moving a file, update the code map and the affected system page together.

For frame dependencies, terrain acceleration, adaptive ray budgets and
performance comparisons, see [Renderer acceleration](renderer_acceleration.md).
The scheduling rules live in `src/engine/render_graph.h`, the cloud and canopy
rules in `render_budget.h`, and the terrain grids in `terrain_acceleration.h`.


## Systems

- 2027-01-02. [People close up](systems/characters.md#close-up-brows-lashes-eyes-sockets-foreheads-yarn-2027-01-02): brows, lashes, eyes, skin that lights skin, yarn (`shaders/people.glsl`), straight cloth edges (`src/engine/hair_line.{h,cpp}` (where a haircut begins: how near its edge every point of it is), `src/engine/cloth_lines.h`), a soldier's vest and helmet fitted to the person (`src/engine/kit_fit.{h,cpp}`)
- 2027-01-02. [Many people](systems/characters.md#many-people-levels-of-detail-programs-of-their-own-seen-from-further-off-2027-01-02): meshes by their error on the screen (`src/engine/skin_lod.h`), programs of their own near and far (`shaders/people.frag`, `player_body.cpp` "WHOSE PROGRAM"), the shade between them by screen tiles (`src/engine/people_caps.h`), who is told to walk and stands (`src/npc/still_hold.h`).
- 2027-01-01. [Faces](systems/characters.md#faces-moods-lips-lids-left-and-right-2027-01-01) (`src/engine/face_person.h`), light on people, everybody a face of his own in uniform too: `docs/systems/characters.md`, its last three sections. What idle hands do: [hands](animation/hands.md).
- 2027-01-01. [How people stand](animation/standing.md): 74 postures solved on the body that is drawn (`assets/character/stances.txt`, `anim/stance.h`, `anim/stance_layer.h`, `npc/stand_pick.h`), the measures they come from, and how a hand has a phone (`anim/phone_grip.h`, `vk_engine/people/phone_prop.h`).
- 2027-01-01. [A shootout in the street](systems/gameplay.md#a-shootout-in-the-street-hiding-coming-up-leaning-out-2027-01-01): how somebody in a fight holds himself (`npc/cover_stance.h`), the eight places behind a car (`npc/nav_query.h` `car_cover`), the pose (`vk_engine/npc_world.cpp`).
- 2026-12-30. [The charter: three aircraft between home's airfield and Neo City's airport](systems/charter.md): flown by their forces (`npc/jet_body.h`, `npc/jet_pilot.h`, `npc/charter.h`), in the world by `CharterSys` (`vk_engine/places/charter_*.cpp`); the airport is places of files only (`assets/sectors/neo-airfield`, `neo-airport`; `tools/planet/neo_airport.py`, `neo_airhall.py`).
- 2026-12-30. [A helmet, gloves and an overall for whoever drives an open race car](systems/racing-and-flight.md) (`tools/character/make_race_helmet.py`, `player_body.cpp` `open_racer`, `people.glsl` `people_race_wear`, `skin_data.h` `kOwnRow`) and [hands that hold a steering wheel](animation/hands.md#a-hand-on-a-steering-wheel) (`anim/hand_wear.h` `rim_grip`, `own_hand`).
- 2026-12-29. [The game on a Mac](systems/build-and-release.md#macos-2026-12-29): `src/platform/macos/`, `tools/mac/`, `shaders/taau_metal.glsl`; Windows compiles none of it.
- 2026-12-29. [The circuit's own surfaces](systems/roads.md#northbank-circuit): asphalt with a racing line worked out from the lap, worn kerbs, mown verges (`shaders/circuit_wear.glsl`, `shaders/northbank_line.glsl`, `tools/track/make_racing_line.py`). [Race cars' pipes and flames](systems/racing-and-flight.md#northbank-cup): `exhausts` and `flames` in `car.json`, `car_smoke.h race_flames`.
- 2026-12-31. [Who sits leans against the seat's back, not through it](animation/hands.md#against-the-back-of-a-seat-2026-12-31): the back is measured (`SeatBackSys`, `vk_engine/people/seat_back.cpp`), the body turned forward by what it is short (`anim/seat_rest.h`).
- 2026-12-28. [The player's feet on a stair](animation/movement_review.md#the-players-feet-on-a-stair-2026-12-28): any stair in the world is found under his way and his feet go to its treads (`anim/stair_walk.h`, `vk_engine/player/stair_steps.cpp`).
- 2026-12-28. [One foot to every tread, and a hand on the rail](systems/places.md#gh-08-regional-jet): on the jet's stairs and in the buses the feet and hands are placed (`npc/handholds.h`, `anim/footholds.h`, `anim/footholds_layer.cpp`, `vk_engine/people/hold_on.cpp`).
- 2026-12-29. [Neo City ("Highmill" in files and code), the city of towers beside the old mill](systems/highmill.md): sixteen towers and houses in the valley (55 in the whole city, no two alike), winding streets and a covered passage, places of files only (`assets/sectors/highmill/`; `tools/planet/make_highmill.py`, its plan in `highmill_plan.py`); since 2026-12-30 three quarters more on the hills (`make_neo.py`, `neo_plan.py`, `neo_towers.py`, their shared pieces in `assets/kits/neo/`), a train on piers round all four and out over the country to the airport, underground there (`neo_line.py`, `neo_metro.py`, `neo_train.py`; its people `npc/npc_train_ride.cpp`, you aboard `vk_engine/places/train_walk.cpp`) and the hill with the view on the road from home (`neo_lookout.py`; green to its top: `engine/green_land.h`); walls of light (`shaders/media_wall.glsl`) and screens that play a film (`engine/video_play.h`, `systems/live_screens.h`, a manifest's `film` lines), and the curtain wall it is clad in: a facade without geometry that mirrors sky, clouds and the tower across (`shaders/facade_glass.glsl`, `facade_sky.glsl`, `engine/facade_glass.h`).
- 2026-12-28. [Traffic between places](systems/places.md#people-roads-and-traffic-of-a-place-from-outside-2026-12-28): cars that drive the long road between the city and another place (`npc/through.h`, `vk_engine/places/through_traffic.cpp`).
- 2026-12-28. [Small stones on every bare patch](systems/terrain.md#small-stones-on-every-bare-patch-on-the-ground-as-drawn-2026-12-28): the drawn ground's fine heights round the eye (`vk_engine/terrain/fine_ground.cpp`), and the photo-scanned stones that stand on them (`tuft_place.comp carpet_place`, `shaders/stone_scan.glsl`, `tools/rocks/make_stones.py`)
- 2026-12-28. [Roads between places, and roads that are worn](systems/places.md#people-roads-and-traffic-of-a-place-from-outside-2026-12-28): `engine/sector_link.h` lays a road from one place to another; `engine/road_wear.h` + `shaders/road_wear.glsl` give those roads their patches, dents and potholes, the same in the picture and under the wheels.
- 2026-12-30. [Foothills before the great ridge](systems/terrain.md#the-border-range-2026-12-23) (`tools/range/Range.cs` `Foothills`, data only) and the long road laid again over their tops (`engine/mountain_way.h` `kOnTop`, `kWave`). [A city of several places](systems/places.md#people-roads-and-traffic-of-a-place-from-outside-2026-12-28) (`city <word>`: one world of people, `npc::roads_along`) and trains on a line (`track`, `on <track>` in a `.logic` file: `engine/sector_logic.h`).
- 2026-12-28. [A road over the mountains, with a tunnel](systems/places.md#people-roads-and-traffic-of-a-place-from-outside-2026-12-28): (2026-12-29: gentle in rolling land, and `engine/sector_bridge.h` its stone bridge over a river) `engine/mountain_way.h` finds the way, `engine/sector_link.h` makes the road (also from a road of the city's: `levels/city/places/mountain_road/`), `engine/sector_roads_beside.cpp` its rails and signs, `engine/sector_tunnel.h` (its inside `sector_tunnel_tube.cpp`, its portals `sector_tunnel_portal.cpp`, their shapes `sector_tunnel_kit.h`, a bay's surfaces `sector_tunnel_bay.h`, its small things `sector_tunnel_fine.cpp`) + `shaders/tunnel_mouth.glsl` (the hole in the land), `shaders/tunnel_finish.glsl` (its concrete and panels), `shaders/tunnel_light.frag` (dark from outside, the day too bright from inside) + `vk_engine/places/tunnels.cpp` its tunnel; `engine/sector_scenery.h` the rocks and bushes round its portals (`rock` and `plant` lines of any place's sidecar).
- 2026-12-28. [Places seen from far away](systems/places.md#places-seen-from-far-away-2026-12-28): a card of every place (`engine/sector_card.h`), one small file of them a register (`overview`, `engine/sector_register.h`) and one for the city (`levels/city/world/home.cards`); packed for the graphics card on a worker (`engine/far_window.h`, `vk_engine/places/far_sectors.cpp`); drawn as blocks (`shaders/far_sectors.*`) and, from space, as patches and lights (`shaders/compose_far_sectors.glsl`). `vibe_sectors overview <folder>`.
- 2026-12-28. [People, roads and traffic of a place from outside](systems/places.md#people-roads-and-traffic-of-a-place-from-outside-2026-12-28): a small NPC world of its own (`vk_engine/places/sector_people.cpp`, `npc/npc_village.cpp`), the villages' residents (`engine/settlement_people.cpp`), roads made by `vibe_sectors roads` (`engine/sector_roads.h`, `engine/sector_roads_make.h`); a road from one place to another, over the land between them, by `vibe_sectors link` (`engine/sector_link.h`; both makers' ground and files: `engine/sector_roads_land.h`).
- 2026-12-28. [Through the clouds at speed](systems/rendering.md#through-the-clouds-at-speed-2026-12-28): fine steps and wisps before the nose (`clouds.comp near_step`, `cloud_lab.glsl g_near`), a history as short as the flight is fast; ground beyond 4.5 km no longer hides itself (`hiz_test.glsl HIZ_GROUND_END`).
- 2026-12-27. [Sectors: a planet filled by rule and by anybody](systems/places.md#sectors-a-planet-filled-by-rule-and-by-anybody-2026-12-27): the register of who made what where (`engine/sector_register.h`), villages by rule (`engine/settlements.h`), hosted places from any address, and [logic](systems/places.md#logic-what-happens-in-a-place) - rules in a file that wait for events (`engine/sector_logic.h`). For who hosts one: [hosting-a-sector.md](systems/hosting-a-sector.md); the tool: `vibe_sectors`.
- 2026-12-25. [Raven Point, the viewpoint on the sea cliffs](systems/places.md#raven-point-the-viewpoint-on-the-sea-cliffs-2026-12-25): `levels/city/places/russet_point/`, `tools/clifftop/`, `world_sea_cliffs_delta` (`engine/terrain.h`).
- 2026-12-27. [The planet's own weather](systems/rendering.md#the-planets-own-weather-2026-12-27): storms, fronts and clear skies over the whole globe, the picked weather tied to its place (`planet_weather.glsl`, `clouds_orbit.glsl`)
- 2026-12-25. [A river's edge from afar](systems/water-and-vegetation.md#a-rivers-edge-from-afar-2026-12-25): scrub, gravel, mud and shallows that no longer end at 260 - 500 m (`veg_stream.cpp` `river_scrub`, `shore_wet.glsl` `sw_far_bank`).
- 2026-12-25. [The river's bluff below the race circuit](systems/water-and-vegetation.md#the-rivers-bluff-below-the-race-circuit-2026-12-25): level beds of clay, silt, sand and gravel (`engine/river_bluff.h`, `rock_formations.cpp` `place_bluff`, `tools/rocks/make_formations.py --set banks`, `assets/river/`).
- 2026-12-28. [Into and out of a car, at work, ways of walking](animation/actions.md#into-and-out-of-a-car-at-work-and-ways-of-walking-2026-12-28) (`tools/anim/kimodo_act.py`, `acts_cars.py`, `acts_work.py`, `kimodo_walks.py`; `npc/work_life.h`, `work_reach.h`, `walk_ways.h`): motions made from tables of where hips, hands and feet are.
- 2026-12-25. [Tennis players from generated clips](animation/actions.md) (`people/tennis_pose.h`, `npc/tennis_paths.inl`, `tools/anim/kimodo_tennis.py`, `tennis_join.py`, `raw_clip.h` `plant_toes`). Since 2026-12-28 all their strokes but the volleys are real players' (`tennis_real.py`).
- 2026-12-27. [Build speed](systems/build-and-release.md#build-speed): one pool of compile slots for every build on the machine, one compile cache for all work folders (`tools/dev/vibe_cc`, `tools/cmake/vibe_cc.cmake`), the vendors' SDKs read from the main tree.
- 2026-12-29. [Staged crashes for the film](systems/build-and-release.md#the-trailer): `vehicles/film_stunts.cpp` sets a car on its way at a frame (`VIBE_FILM_THROW`) and others where they are wanted (`VIBE_FILM_CARS`); the crash is the game's own.
- 2026-12-29. [Rock that stays while its ground gets finer](systems/terrain.md#cliff-walls-and-rock-detail): a cliff keeps its walls until the new ones are made (`nature/rock_cliffs.cpp` `g_old`, `g_leaving`).
- 2026-12-31. [An aircraft flown round corners by itself](systems/build-and-release.md#the-trailer): it rolls into a bank, turns by it and rolls out (`engine/flown_path.h`, used by `vehicles/pilot.cpp` for the film). [The bowler's swing](animation/actions.md#the-party-centre-2026-12-22) on each person's own arm (`people/bowler_take.h`).
- 2026-12-28. [The film camera's planned moves](systems/build-and-release.md#the-trailer): one take from a river into a race, locked to a car (`film_path.h`, `systems/film.h`, `film_view.cpp`, `tools/video/moves.py`, `moves_cut.py`).
- 2026-12-25. [The film camera, a walk by script, the trailer from the repository](systems/build-and-release.md#the-trailer) (`film_cam.h`, `vk_engine/film_view.cpp`, `tools/video/`).
- 2026-12-25. [Cloth that stays outside the leg, the leg under a hem](systems/characters.md) (`engine/sway.cpp` `lie_on_body`, `tools/character/graft_skin.py`); the film camera in the megalodon's mouth (`film_view.cpp`, `sharks.cpp` `shark_eats`).
- 2026-12-25. [Work clothes, an overall, a hard hat, brow ends](systems/characters.md) (`people.glsl` `work_dye`, `garments/wardrobe.json` `overall`, `mh_kit.py` `hardhat`, `tools/character/swap_hardhat.py`).
- 2026-12-25. People: [roots at the hairline, light on a face, skins at the first start](systems/characters.md) (`people.glsl`, `deferred_lighting.frag`, `tools/character/recook_skins.sh`, `skin_patch.py`).
- 2026-12-24. Environment round: [snow - prints all year, stones that stand in it](systems/terrain.md) (`ground_paste.glsl` `gp_snow_depth`), boulders below the mountains (`engine/giant_boulders.h`), [clouds in fast flight, far tree shadows, rocks at the first picture](systems/rendering.md) (`clouds.comp`, `tree_shadow_grid.glsl`, `render/mesh_part_cull.cpp`), [the sea lookout and Shoreside close up](systems/places.md) (`tools/lookout/`, `tools/residential/roofs.py`, `tools/sports/fittings.py`).
- 2026-12-24. [Hands that fit what they do](animation/hands.md) (`src/anim/hand_sense.h`, `src/npc/hand_habits.h`), [cloth under other cloth](systems/characters.md) (`tools/character/hide_covered.py`), [Shoes of one's own, spotless skin, beards](systems/characters.md) (`shaders/people_shoes.glsl`), [Sitting, talking and listening on a chair](animation/actions.md) (`src/npc/seat_life.h`), [Gannet Rock's rocks](systems/places.md#island-geology), [vapour trails](systems/racing-and-flight.md#vapour-trails-2026-12-24), [the wash on the beach](systems/water-and-vegetation.md#the-wash-on-the-beach-slower-2026-12-24), [faces and glances](systems/animation.md#faces-and-glances-of-people-with-nothing-to-do-2026-12-24): `npc/face_life.h`, `anim/walk_gaze.h`, [bald from behind](systems/characters.md#bald-from-behind-2026-12-24).
- 2026-12-23. [Follow-through between motions](animation/actions.md#follow-through-between-motions-2026-12-23), [living skin](systems/characters.md#pedestrian-faces-and-fabrics), the club in the dark ([Afterglow](systems/places.md#afterglow-the-party-centre-2026-12-22)), lava with a body ([streams](systems/terrain.md#lava-streams-on-the-cone-2026-12-23)) and `tools/audio/gunshots.py`, which cuts the gunshots.
- 2026-12-23. [Terrain updates after large camera moves](systems/performance.md#terrain-updates-after-large-camera-moves) describes how the ground cache reuses valid tiles. [Upscaler startup](systems/performance.md#dlss-startup-and-frame-counts) covers saved denoiser preferences and pauses in frame generation.

- 2026-12-22. [Small steps in the stream](systems/water-and-vegetation.md#small-steps-in-the-stream-chutes-and-wet-banks-2026-12-22): falling sheets on low steps, calm lips, chutes, wet banks.

- 2026-12-22. [Holiday and evening clothes](systems/characters.md#holiday-and-evening-clothes-the-hotels-guests-2026-12-22): five outfits, the `hotel` dress context, the guests before its doors. Their cloth: `engine/sway.*`, [animation](systems/animation.md).
- 2026-12-22. [Blocked zebra crossings](systems/traffic-and-navigation.md#blocked-zebra-crossings) covers bus passengers passing stopped vehicles, queue clearance and siren priority.
- 2026-12-22. [Speedboat wakes](../tools/harbor/README.md#speedboat-wakes) covers the two steered outboards, counter-rotating propellers, hull displacement, thrust in the local water simulation and entrained air. The [hull mask](../shaders/speedboat_hull.glsl) keeps water and foam out of the cockpit using each boat's drawn pose.

- 2026-12-27. [The level](systems/places.md#the-level-the-city-as-a-part-of-its-own-2026-12-27): the city's data is `levels/city/` (`level.txt` names what it brings), the planet's and everybody's `assets/`; what it does itself `levels/city/code/` (a library, `city.dll`: the race, the storyline, the hotel tower, the airfield, the power station and quarry, the party centre, the space base, the beach and what sails and flies; `engine/level_code.h` loads it, `systems::stand_in` puts its parts in the engine's places); `VIBE_LEVEL=none` starts without it, the menu's LOCATION list changes worlds (`engine/level_swap.h`; saves of its own for each); `tools/dev/city_ref.sh` compares the city before and after a change.
- 2026-12-22. [Afterglow, the party centre](systems/places.md#afterglow-the-party-centre-2026-12-22): `engine/party_centre.h` (hours, guests, pins, score, dances), `engine/party_floor.h` (the dancers), `engine/party_comers.h` (who comes down the stair and goes again), `engine/party_dj.h` (the DJ), `engine/party_show.h` (the club's records and light show), `levels/city/code/party_centre.cpp` (people, lanes, show, music, the player's game), `people/party_play.h` (poses), `engine/party_bowler.h` and `people/bowler_pose.h` (the bowler: where he is, the ball in his hands), `people/bowler_grip.h` (each person's own fingers on it), `tools/party/` (the model), `levels/city/places/afterglow`.
- 2026-12-22. [Vehicle floors and sliding contact](vehicle_dynamics.md#vehicle-floors-and-sliding-contact) covers the deforming underbody, sliding friction and local sump and gearbox strikes.
- 2026-12-22. The studio card and [loading screen](systems/loading-and-streaming.md#the-loading-screen-2026-12-03) show the target rating in the upper right. Both renderers use the placement and wording in `engine/load_progress.h`. The Vulkan fallback pumps window events until the frame fences and UI are ready.

- 2026-12-22. [Friends on the beach](systems/places.md#shoresides-beach-the-beach-bar-and-their-people-2026-12-06): `npc/beach_life.h`, `npc/npc_beach_life.cpp` (outings: volleyball, disc, rings, sandcastles, the sea, walks), `people/beach_play.h` (their clips, the ball, the disc), `assets/character/beach_motion.qanim`; trodden sand in `shaders/beach_place.glsl` and `beach_profile.glsl`.

- 2026-12-22. [Distance and physics work](systems/places.md#distance-and-physics-work) covers boat simulation, traffic suspension, parked vehicle collision models and redundant static cell requests.

- 2026-12-25. [The open air's own life](../tools/outdoor/README.md): sailing yachts, hot-air balloons, paragliders, kites, butterflies (`engine/sailing.h`, `balloons.h`, `gliders.h`, `kites.h`, `butterflies.h`; `state/outdoor.h`, `places/outdoor.cpp`, `yachts.cpp`, `balloons.cpp`, `gliders.cpp`, `kites.cpp`, `insects.cpp`) and the dogs people walk (`people/dogs.h`).
- 2026-12-25. [The military cargo ship](../tools/harbor/README.md#the-military-cargo-ship-at-berth-03-2026-12-25): `engine/cargo_ship.h` (pose, ramp, boxes), `levels/city/code/cargo_ship.cpp` (drawing, floor and carry, wash, lamps), `shaders/naval_finish.glsl` (her paint), `tools/harbor/make_cargo_ship.py` (the model).
- 2026-12-22. [Marea's Blender model](../tools/harbor/marea.py) splits close fittings by deck area. [Marine paint](../shaders/ship_paint.glsl) uses ship-local UVs for plate seams, rust and tide marks on the moving hull.

- 2026-12-22. [Marea at berth 02](../tools/harbor/README.md#marea-at-berth-02) describes the container ship's buoyancy, deck contacts and crane transfer.

- 2026-12-22. [Port Shoreside yachts](../tools/harbor/README.md#moored-yachts) covers the two moving sailboats, their deck collisions and four mooring lines. They use the same eight-point buoyancy simulation as Gannet Rock.

- 2026-12-22. [Roadside billboards](systems/places.md#roadside-billboards) covers double-sided artwork, foundations and streamed fittings for the three café advertisements.

- 2026-12-22. [Fuel station markings](systems/places.md#fuel-station-markings) describes projected paint on the coast forecourt, sloping approach and Bruna pump lanes.


- 2026-12-26. [The station's shop](systems/places.md#the-stations-shop-a-new-interior-and-its-people-2026-12-26): the interior `tools/gasstation/shop_kit.py`; its people `npc/npc_shop.cpp` (visits, the queue, the coffee counter); people who meet in a tight aisle no longer wait for each other for ever (`npc_people.cpp walk_toward`, A TIGHT PLACE).
- 2026-12-24. [The station river](systems/water-and-vegetation.md#the-station-river-2026-12-24): a wide river from two springs at the western range, past Northbank's start straight, through a gorge to the bay at the power station; `river` courses in `levels/city/world/home.streams`.
- 2026-12-22. [The service station](systems/places.md#the-service-station-on-the-coast-highway-2026-11-24) covers the forecourt kit, its printed sheet and finishes.
- 2026-12-22. [Flyovers, piers and walls](systems/roads.md#flyovers-piers-and-walls) covers the interchange's beams, barriers, piers and concrete.
- 2026-12-22. [Breaking waves at the beach](systems/water-and-vegetation.md#breaking-waves-at-the-beach) covers the scalloped swash, lit white water and spray that rides in with each breaker.
- 2026-12-22. [Road and paving debris](systems/terrain.md#road-and-paving-debris) covers tyre fragments, gravel, litter, seasonal leaves and ground contact across the road network.

- 2026-12-22. [Service station traffic](systems/traffic-and-navigation.md#service-station-traffic) covers drivers passing occupied spaces and the retirement of the station aisle as a commuter garage.

- 2026-12-24. [The old shed](systems/places.md#the-old-shed-2026-12-24): one small building in the open country west of the volcano (`tools/shed`; its finishes: `shaders/cabin_finish.glsl`).
- 2026-12-24. [Walking trails](systems/terrain.md#walking-trails-2026-12-24): footpaths found over the land, worn and washed out beforehand (`levels/city/world/home.trails` -> `tools/trails/make_trails.py` -> `home.trailnet`), read by the ground and the plants (`shaders/trails.glsl`, `src/engine/trails.h`, `vk_engine/terrain/trails_gpu.cpp`).
- 2026-12-24. [The player's run](systems/animation.md): forward lean, shoulders against the legs, gun across the chest.
- 2026-12-22. [Lake Bruna picnic groves](systems/places.md#lake-bruna-picnic-groves) adds six timber picnic decks and denser woodland on the dry banks.

- 2026-12-22. [Pier anglers](systems/places.md#pier-anglers) links casting, reel motion, line tension and the fishing HUD to the same NPC clock.

- 2026-12-22. [Bruna Fishing Club](systems/places.md#bruna-fishing-club) adds a walk-through clubhouse and a piled fishing pier to the south shore of Lake Bruna.

- 2026-12-22. [Lake Bruna](systems/terrain.md#lake-bruna) covers the raised freshwater basin, pumice beach and streamed wetland plants.

- 2026-12-22. [Save retries and editor settings](systems/interface-and-editor.md#save-retries-and-editor-settings) covers write failures, numeric precision and terrain controls. The review also covers [parked vehicle damage](systems/traffic-and-navigation.md#parked-vehicle-damage), [conversation partners](systems/traffic-and-navigation.md#social-choices) and [brake release in the air](systems/vehicles.md#steering-under-braking).

- 2026-12-22. [Road car colours](systems/vehicles.md#road-car-colours) covers the 48 base colours, finish selection and how a repaint keeps the original vehicle key.

- 2026-12-23. [The border range](systems/terrain.md#the-border-range-2026-12-23), [lava streams](systems/terrain.md#lava-streams-on-the-cone-2026-12-23) and [broken rock](systems/terrain.md#broken-rock-2026-12-23) cover the new mountains, the molten streams on the cone and the blocks in cliffs. [The lake road](systems/places.md#the-lake-road-2026-12-23) reaches the fishing club. [Pastimes](animation/actions.md#what-people-do-while-they-stand-about-2026-12-23) covers smoking, phoning and searching. `compose_response.glsl` holds night vision and film halation. `engine/box_grid.h` finds colliders by place for the traffic.

- 2026-12-22. [Steering under braking](systems/vehicles.md#steering-under-braking) covers wheel speed feedback, rear tyre grip and the emergency swerve tests.

- 2026-12-22. [Social choices](systems/traffic-and-navigation.md#social-choices) covers personal greetings, how residents choose groups and who opens a conversation.

- 2026-12-22. [Gestures around town](systems/animation.md#gestures-around-town) covers waiting, browsing, looking out from a railing, serving customers, desk breaks and explaining something to a companion.

- 2026-12-22. [Audio mixer cost](systems/performance.md#audio-mixer-cost) covers stereo processing, reverb routing, limiter checks and how to measure the audio callback.

- 2026-12-22. [Packed texture uploads](systems/performance.md#packed-texture-uploads) covers direct reads into Vulkan staging memory and how to measure the copies saved at startup.

- 2026-12-22. [Recording under load](systems/rendering.md#recording-under-load) covers sound timing, frame order and slow saves on exit. [Build logs](systems/build-and-release.md#build-logs) explains where to find compiler diagnostics.

- 2026-12-22. [Mountain rock transitions](systems/terrain.md#mountain-rock-transitions) covers screen-space mesh blending, prefetch and distant ground colour.

- 2026-12-22. [Tennis sound](systems/places.md#tennis-sound) follows the ball and shoes on all three West Court practice courts.

- 2026-12-22. [West Court turf and match sounds](systems/places.md#west-court-turf-and-match-sounds) covers cut grass on both pitches, positional ball contacts and player calls.

- 2026-12-22. [Loose stone and high plants on Bruna](systems/terrain.md#loose-stone-and-high-plants-on-bruna) covers the small clinker, its placement rule, lichen and the plants above the treeline, the exact blend of the survey and the measured GPU times.
- **Lying snow** (2026-12-22): `shaders/snow_surface.glsl` (relief, edge, colour, glints), `snow_ground` in `terrain_rm_shading_helpers.glsl`. See `docs/systems/terrain.md` "Lying snow".
- **Cloth that is simulated** (2027-01-02): `src/engine/drape.h`, `vk_engine/people/drape_people.cpp`, `shaders/drape.comp`; how far cloth can go: `tools/character/cloth_room.py`. [Notes](systems/characters.md#cloth-that-is-simulated-2027-01-02)
- **Odd movements, found by the game itself** (2027-01-02): `vk_engine/people/odd_moves.h`. [Notes](animation/movement_review.md#looking-for-odd-movements-in-the-game-itself-2027-01-02)
- **Everybody a face, a haircut and a body of his own** (2027-01-01): what somebody is made of: `src/engine/face_mix.h` (skin, face, hair, beard), `src/engine/body_type.h` (fat, muscle); on the card: `vk_engine/people/face_mix.cpp`, `shaders/face_mix.glsl`; what is under their clothes and never seen is left out by `tools/character/loose_tops.py` and `covered_skin.py`; who gets it: `vk_engine/player_body.cpp people_look`; the file: `tools/character/face_fields.py`, `tools/character/head_maps.py` (where hair grows on the skin). [Notes](systems/characters.md#a-face-from-many-and-body-types-2027-01-01).
- **Deep snow** (2026-12-30): how deep: `shaders/snow_depth.glsl` + `src/engine/snow_depth.h`; legs in it: `src/engine/snow_feet.h`, `vk_engine/terrain/snow_feet.cpp`; the tracks' fine square: `shaders/track_near.glsl`; snow on people: `shaders/people_caps.glsl`. See `docs/systems/terrain.md` "Deep snow, waded through".
- **Car doors** (2026-12-22): `src/engine/car_door.h/.cpp` (what is door and what is car, the closed edges, the opening); `src/engine/mesh_split.h` (a mesh cut along a plane). See `docs/systems/vehicles.md` "Doors as solid things".

- 2026-12-22. [Snow pockets and rock rendering](systems/terrain.md#snow-pockets-and-rock-rendering) covers ash-stained drifts on Bruna, the nearby rock list and texture work on steep terrain.

- 2026-12-22. [Residents, shifts and driving decisions](systems/traffic-and-navigation.md#residents-shifts-and-driving-decisions) covers daily priorities, shared interests, visits, sleep and commuter behaviour.

- 2026-12-22. [Emergency vehicles beside a wreck](systems/traffic-and-navigation.md#emergency-vehicles-beside-a-wreck) covers finishing a pass and reversing an ambulance to make turning room.

- 2026-12-22. [Foliage visibility and wind](systems/forest-micromaps.md#enhanced-shrub-rendering) covers shared shrub draw storage and how moving shadows compete for slots.

- 2026-12-22. [The Vibe Tower lobby](systems/places.md#vibe-tower-lobby) has finishes and furniture of its own (`tools/tower/lobby_room.py`) and five texture slots, 67 to 71.
- 2026-12-22. [Braking after a crash](systems/crashes.md#braking-after-a-crash) covers torn hoses, diagonal brake loss and steering during an emergency stop.

- 2026-12-22. [Distance boards](systems/roads.md#distance-boards) space out route information for each direction of travel and keep turn arrows at closely spaced exits.

- 2026-12-22. [Road sign supports](systems/roads.md#road-sign-supports) keep both posts of a wide board clear of the pavement, including slip lanes and Bruna Pass.

- 2026-12-22. [Signal placement](systems/roads.md#signal-placement) checks traffic lights and pedestrian posts against the road surface and slip lanes before adding their models and collision boxes.

- 2026-12-22. [Gunfire and vehicle fires](systems/places.md#gunfire-and-vehicle-fires) separate local damage, engine failure and ignition. Continued gunfire leaves the fire timer intact.

- 2026-12-22. [Building wall hits](systems/gameplay.md#bullet-impacts) check for walls between the eye and the first projectile position. Marks follow the shot onto raised cladding.

- 2026-12-22. [Bullet impacts](systems/gameplay.md#bullet-impacts) now displace the rendered depth of the bore and raised rim on nearby surfaces. The material and view angle determine how much of the interior is visible.

- 2026-12-22. [The Tideline night set](systems/places.md#the-tideline-night-set) plays After Current at 128 BPM from 21:45 to 22:54. The music tools preserve the imported recording.

- 2026-12-22. [Enhanced shrub rendering](systems/forest-micromaps.md#enhanced-shrub-rendering) covers branch detail, bark, motion and ray masks for woodland and riverside shrubs.
- 2026-12-22. [Woodland undergrowth](systems/forest-micromaps.md#woodland-undergrowth) covers shrub thickets, new tree shapes, flowering sorrel and wintergreen.
- 2026-12-22. [Woodland variation](systems/forest-micromaps.md#woodland-variation) covers local species mixes, canopy gaps and shrub height in both forest renderers.
- 2026-12-22. The [bus shelter guide](systems/places.md#bus-shelters-and-timber-fences) covers bullet impacts, damage to fittings and support failure.

- 2026-12-22. [Range target damage](systems/places.md#range-target-damage) covers punched cards, dented plates, detachable mounts and projectile sweeps.
- 2026-12-22. [Range equipment](systems/places.md#range-equipment) explains how the Use prompt follows the crosshair across the guns and their labels in both camera views.
- 2026-12-22. [Pavement and suspension](systems/vehicles.md#pavement-and-suspension) describes the small rises and dips on paved roads, Bruna and Northbank.
- 2026-12-22. [Bruna descent](systems/vehicles.md#bruna-descent) covers tyre and chassis contact on the pass and the downhill replay.
- 2026-12-22. [Police car recall](systems/traffic-and-navigation.md#police-car-recall) covers recovery when an officer cannot get back into a patrol car.
- 2026-12-22. [Texture quality and streaming](systems/performance.md#texture-quality-and-streaming) covers world-space wear, surface filtering, atlas residency and GPU timings.
- 2026-12-22. [Vehicle contact costs](vehicle_crash_review.md#vehicle-contact-costs-on-22-december-2026) covers panel and rail tests in pileups. [Walking over steps](systems/gameplay.md#walking-over-steps) covers clearance, support and sliding.
- 2026-12-22. [Terrain and lighting costs](LIGHTING_PERFORMANCE.md#terrain-and-lighting-costs-on-22-december-2026) covers shader sizes, water and ground sampling, light traversal and the sun horizon cache.
- 2026-12-22. [Standing dead trees](systems/forest-micromaps.md#standing-dead-trees) covers scattered losses, small groups and broken crowns in procedural forests.
- 2026-12-22. [Eroded banks](systems/terrain.md#eroded-banks) covers outer bends, exposed shores, undercut sand and the walkable turf above it.
- 2026-12-22. [Tree shadow transitions](systems/forest-micromaps.md#tree-shadow-transitions) covers distance fades for sunlight, leaf tint and canopy shade.
- 2026-12-22. [Incident recovery](systems/traffic-and-navigation.md#incident-recovery) covers stalled vehicles, abandoned wrecks, ambulance handoffs and unreachable casualties.
- 2026-12-21. [The hospital lawn](systems/places.md#the-hospital-lawn) covers planted grass between the hospital car park and the tower plaza.
- 2026-12-21. [Bries and Storm](systems/vehicles.md#bries-and-storm) covers the two player-only electric vans, their tower parking bays, model export, drive and motor audio.
- 2026-12-21. [Finding the cars](systems/vehicles.md#finding-the-cars) covers the Northbank garage view, the dirt circuit and the road models listed under Location.
- 2026-12-21. [Overlapping sun shadows](systems/rendering.md#overlapping-sun-shadows) explains the bright outline inside building shadows and the West Court check.
- 2026-12-21. [Jump landings](systems/animation.md#jump-landings) covers how running jumps over uneven ground stay upright and when a real drop triggers a brace.
- 2026-12-21. [Window edges](systems/rendering.md#window-edges) covers refraction at window frames and the screen border, including the angled views at Shoreside.
- 2026-12-21. [West Court football](systems/places.md#west-court-football) covers the two live matches, team decisions, player animation and multiplayer handoff.
- 2026-12-21. [Tennis drills](systems/places.md#west-court-athletes) covers the baseline rallies, service practice and net exchanges, including the ball path and footwork on both sides.
- 2026-12-21. [West Court sportswear](systems/places.md#west-court-athletes) covers the gym and tennis wardrobes, their fallback meshes and how players keep the same outfit during a break.
- 2026-12-21. [Launch pad clearance](systems/places.md#launch-pad-clearance) connects the warning lamps, the crowd's escape routes and the ignition hold to the rocket's countdown.
- 2026-12-21. [Mount Bruna ground detail](systems/terrain.md#mount-bruna-ground-detail) describes the island erosion layers, ground contact and the materials on the bare slopes.
- 2026-12-21. [World autosaves](systems/traffic-and-navigation.md#saving-and-resuming-a-world) move the live snapshot checksum, backup and disk write off the frame thread.
- 2026-12-21. [Cooling towers at night](systems/places.md#power-station-surface-finish) covers shell shading and the independent warning lights.
- 2026-12-21. [Garage roofs](systems/vehicles.md#southside-auto-repair) covers the metal decks, lighting and collision heights at Southside.
- 2026-12-21. [Hits on fallen bodies](systems/characters.md#hits-on-fallen-bodies) covers wound channels, head damage and save compatibility.
- 2026-12-21. [Gunfire near workplaces](systems/traffic-and-navigation.md#gunfire-near-workplaces) covers civilian reactions and escape routes at dead ends.
- 2026-12-21. [Cabin fires](systems/vehicles.md#cabin-fires) covers trapped occupants and persistent scorching.
- 2026-12-21. [Forest shade](systems/rendering.md#forest-shade) describes the daylight contrast curve under tree cover.
- 2026-12-21. [Roadside art](systems/places.md#roadside-art) covers the seven stops, their streamed models and the shared print sheet.
- 2026-12-21. [Distant cliffs](systems/terrain.md#distant-cliffs) covers projected rock detail, streaming ahead of the visible edge and shared distance fades.
- 2026-12-21. [Forest memory use](systems/forest-micromaps.md#forest-memory-use) covers shared GPU lists and releasing plant meshes after baking.
- 2026-12-21. [Tree geometry transitions](systems/forest-micromaps.md#tree-geometry-transitions) covers the root and branch fades, overlapping billboards and GPU checks.
- 2026-12-21. [GPU forest scene updates](systems/forest-micromaps.md#gpu-forest-scene-updates) covers partition assignment, incremental ray edits, fallback and validation.
- 2026-12-21. [Distant forest shading](systems/forest-micromaps.md#distant-forest-shading) covers crown coverage, terrain filtering and isolated GPU measurements.
- 2026-12-21. [Forest renderer selection](systems/forest-micromaps.md#selecting-a-forest-renderer) covers the Enhanced default, saved choices, restart confirmation and resources loaded at startup.
- 2026-12-21. [High clouds and valley mist](systems/rendering.md#high-clouds-and-valley-mist) covers the strands in the ice layer, the wind shared with the water and the clear view near the driver.

- 2026-12-21. [Columnar basalt on Bruna](systems/terrain.md#columnar-basalt-on-bruna) describes the cooling joints, broken ledges and fallen pieces exposed along the old flows.
- 2026-12-21. [Ground cover and cooled lava on the high pass](systems/terrain.md#ground-cover-and-cooled-lava-on-the-high-pass) covers the streamed height range, low scrub and pressure ridges.
- 2026-12-21. [Old lava flows and regrowth on Bruna](systems/terrain.md#old-lava-flows-and-regrowth-on-bruna) covers the raised margins of the flows, dark basalt and living woodland on every flank.
- 2026-12-21. [Mount Bruna rockfalls](systems/terrain.md#mount-bruna-rockfalls) covers loose basalt, its contact with the pass and the lifetime of the local collision surface.
- 2026-12-21. [Walking companions](systems/traffic-and-navigation.md#walking-companions) covers how pedestrians keep their passing side after a sudden stop and switch when a wall blocks it.
- 2026-12-21. [Shoreside front gardens and north square](systems/traffic-and-navigation.md#shoreside-front-gardens-and-north-square) covers residential entrances, the produce stall and continuous walking routes across apartment blocks.
- 2026-12-21. [Walking companions](systems/traffic-and-navigation.md#walking-companions) covers matching pace, anticipating a close pass and exchanging a glance while walking.
- 2026-12-21. [Woodland debris](systems/water-and-vegetation.md#woodland-debris) covers fallen timber, stumps, leaf drifts and fungi, their placement under the canopy and the ground detail setting.
- 2026-12-21. [Progressive branches and two-sided crowns](systems/forest-micromaps.md#progressive-branches-and-two-sided-crowns) covers shared collapse histories, GPU culling and pose allocation, and directional materials on ray proxies.
- 2026-12-21. [Procedural forest pipeline](systems/forest-micromaps.md#procedural-forest-pipeline) covers the source-material bake, crown motion, grouping, plant relief, GPU pose slots and adaptive culling.
- 2026-12-21. [Secondary rays through trees](systems/forest-micromaps.md#secondary-rays-through-trees) covers branch and leaf materials in reflections and indirect light, shared crown samples and the fallback paths.
- 2026-12-21. [Forest reference audit](systems/forest-micromaps.md#forest-reference-audit) compares the demo with the game and covers branch-aligned bark, leaf and needle finishes, measured costs and remaining gaps.
- 2026-12-21. [Leaf relief and distant crown filtering](systems/forest-micromaps.md#leaf-relief-and-distant-crown-filtering) covers leaf shading, per-model silhouette preservation and the measured GPU cost.
- 2026-12-21. [Moving crown shadows](systems/forest-micromaps.md#moving-crown-shadows) explains nearby wind animation in ray queries, the group budget and the lighting pass shared by classic and partitioned scenes.
- 2026-12-21. [Advanced forest options](systems/forest-micromaps.md#advanced-forest-options) covers the experimental partitioned ray scene, shared crown clusters, adaptive terrain patches and their fallbacks.
- 2026-12-21. [Kestrel Court interchange](systems/roads.md#kestrel-court-interchange) covers lane signs, amber flyover markers and how opposite roads share the signalized crossing.
- 2026-12-21. [Apartment 3304](systems/places.md#apartment-3304) covers the flat on floor 33: the walk-in bathroom and its door, the plank floor, the lamp table and the areas the story needs kept clear. Its furniture and decor are modelled in `tools/tower/apt_furniture.py` with a small set of helpers (rounded boxes, turned pieces, padded shells, draped cloth).
- 2026-12-21. [Vibe Tower lobby](systems/places.md#vibe-tower-lobby) covers the Mount Bruna relief, lift signs and routes from reception to the two working lifts.
- 2026-12-22. [The harbour made again](../tools/harbor/README.md#the-harbour-made-again-2026-12-22) covers the models in harbor_kit.py, the close-up layer, the trades at work, the port's sounds (`levels/city/code/harbor_life.cpp`) and the [speedboats](../tools/harbor/README.md#the-speedboats) (`engine/speedboat.h`, `vehicles/speedboat.cpp`).
- 2026-12-22. [Weathered timber](systems/places.md#weathered-timber-the-pier-the-harbours-jetties) covers the pier, the jetties and texture index -77.
- 2026-12-21. [Quayside markets](../tools/harbor/README.md#quayside-markets) covers the four hotel terrace counters, Port Market produce carts, nearby goods and pedestrian routes.
- 2026-12-21. [Forest micromaps and motion](systems/forest-micromaps.md) covers the optional forest renderer, the shared leaf masks, six-triangle distant trees and projected wind motion.
- 2026-12-21. [Roadside cafés](systems/places.md#roadside-cafés) covers Poppy Cafe, Pine & Ember and Tide Club, their driveway clearances and the dining room population.
- 2026-12-21. [Bruna Fuel](systems/places.md#bruna-fuel) documents the small roadside station at the foot of the pass.
- 2026-12-21. [Road repair approaches](systems/places.md#road-repair-approaches) covers portable warnings, live map markers and how a crew gets through a queue.
- 2026-12-21. [Traffic around a roadside recovery](systems/traffic-and-navigation.md#traffic-around-a-roadside-recovery) covers yielding, passing disabled cars and keeping room for a tow truck.
- 2026-12-21. [Westvale Auto Salvage](systems/places.md#westvale-auto-salvage) covers recovery trucks delivering wrecks beside the dump and the separate impound for player cars. Rebuilt 2026-12-30 out of the game's own cars (`tools/salvage`, `shaders/wreck_finish.glsl`).
- 2026-12-21. [Southside Auto Repair](systems/vehicles.md#southside-auto-repair) covers the public garage on the South Highway, the marked bay and how service restores a driven car.
- 2026-12-21. [Five road cars](systems/vehicles.md#five-road-cars) lists their locations, traffic classes, assets and Blender export command.
- 2026-12-20. [Driver decisions in traffic and races](systems/traffic-and-navigation.md#driver-decisions-in-traffic-and-races) covers merging, queue spacing, passing a wreck and making room beside a ramp.
- 2026-12-21. [Island destinations and road signs](systems/interface-and-editor.md#island-destinations-and-road-signs) covers the Northbank race loop, new map symbols and distances on Bruna Pass.
- 2026-12-21. [Forest mesh culling](systems/water-and-vegetation.md#forest-mesh-culling) covers moving branches and roots at screen edges, skipping offscreen crowns and four ground-level measurements.
- 2026-12-21. [Distant object occlusion](systems/terrain.md#distant-object-occlusion) covers terrain between the 1.5 km near limit and distant landmarks, with cooling tower views for regression checks.
- 2026-12-21. [Bruna windward woods](systems/terrain.md#bruna-windward-woods) describes the wooded eastern pass, dry western flank and finer volcanic ground.
- 2026-12-21. [Pedestrian faces and fabrics](systems/characters.md#pedestrian-faces-and-fabrics) covers personal facial features, fitted shirts and the indexed wardrobe.
- 2026-12-20. [Player movement](systems/animation.md#player-movement) connects starts, braking and lateral weight shifts with sprint and aim transitions in both views.
- 2026-12-20. [Pedestrian changes of pace](systems/animation.md#pedestrian-changes-of-pace) covers starts, accelerating, slowing down and the last step before standing.
- 2026-12-20. [Sky and pre-lit pixels skip the lighting shader](systems/rendering.md#sky-and-pre-lit-pixels-skip-the-lighting-shader-2026-12-20-rplay): the deferred lighting pass is two draws (`deferred_lighting_pass.frag` marks a D16 mask, the lighting pipeline is depth-tested against it). The [GPU cost at 3440 x 1440](LIGHTING_PERFORMANCE.md#the-owners-resolution-3440-x-1440-on-both-upscaler-paths-2026-12-20-rplay) on the DLSS and FSR 3 paths, ranked by pass.
- 2026-12-20. [Walking around players](systems/traffic-and-navigation.md#walking-around-players) covers crossing paths, close passes and hikers on open ground.
- 2026-12-20. [Pedestrian walks](systems/animation.md#pedestrian-walks) vary in timing, foot clearance, weight shifts and arm swing.
- 2026-12-20. [Lava on Bruna](systems/terrain.md#lava-on-bruna) covers the raised lake, downhill channel, moving crust, spatter and hot air.
- 2026-12-20. [Bruna pass](systems/terrain.md#bruna-pass) reaches the 1,000 m volcano's upper turnaround via 17 hairpins on the sea-facing slope. The approach preserves the west ring junction.
- 2026-12-20. [Cloud weather map](systems/rendering.md#cloud-weather-map) shares wind and humidity samples across cloud rays, shortens shadow rays and clips cloud opacity at mountain slopes.
- 2026-12-20. [Video memory, December 2026](systems/performance.md#video-memory-december-2026) names every holder over 50 MB, compacts the mesh parts' ray-tracing structures, puts the shadow maps in 16 bits and uploads big textures at half size until their packed copy exists.
- 2026-12-20. [Video memory, round 3](systems/performance.md#video-memory-round-3-2026-12-20-rmem3): the plants' packed lists are sized from what they hold and grow when one fills (`engine/plant_lists.h`, `shaders/plant_lists.glsl`), the batched mesh parts read their vertices from the parts' own buffers (no vertex copy), and the cars' shared ray-tracing structures are compacted.
- 2026-12-21. [Active roadworks](systems/places.md#active-roadworks) covers portable STOP panels, the temporary 30 km/h limit and cone lights on bends.
- 2026-12-22. [The road works depot](systems/places.md#the-road-works-the-depot-the-repair-teams-2026-12-04) has remodelled machines, buildings, furniture, tools and stores, built by `make_depot.py` with `depot_detail.py` and `depot_goods.py`.
- 2026-12-21. [Bruna eruptions and steam vents](systems/terrain.md#bruna-eruptions-and-steam-vents) covers ash drift, the roadside vents, hot fragments and the delay before visitors hear a burst.
- 2026-12-21. [Drivable fleet capacity](systems/vehicles.md#drivable-fleet-capacity) covers the 255 slots, tow yard reserve and multiplayer passenger lookup.
- 2026-12-21. [Parking on Mount Bruna](systems/terrain.md#parking-on-mount-bruna) covers the drivable cars at the lookout and summit turnaround.
- 2026-12-20. [Erosion on Bruna](systems/terrain.md#erosion-on-bruna) covers the crater ledges, runoff bake and cliff textures.
- 2026-12-20. [One light for the ground and everything on it](systems/rendering.md#one-light-for-the-ground-and-everything-on-it-2026-12-20-rground): `shaders/surface_light.glsl` holds the lighting formulas the raymarched ground and `deferred_lighting.frag` both use (sun, shadow union, PCSS cone, the ground's sun cosine and sky, wet film, AO and contrast finish); the map of each term and its twin, and the design for lighting the ground in the deferred pass.
- 2026-12-20. [One sky light](systems/rendering.md#one-sky-light-2026-12-20-rsky) covers the sky's fill light from the atmosphere model (`engine/sky_light.h`, `shaders/sky_light.glsl`), its one weight in every lit shader, full-strength bounce, the canopy's light, the sun : sky ratio, overcast and distant haze.
- 2026-12-20. [Far shadows of buildings](systems/rendering.md#far-shadows-of-buildings-2026-12-20-rlook) draws still mesh parts into a third square of the distant tree-shadow grid (`render/far_object_shadow.cpp`, `shaders/far_object_shadow.comp`) so towers and buildings shade ground past 900 m; daytime lightning now brightens sky and sky light together by at most 2.6 x.
- 2026-12-20. [Lava rock on Bruna](systems/terrain.md#lava-rock-on-bruna) covers the broken bands of basalt, fragment placement and road clearance.
- 2026-12-20. [Standing dead trees on Bruna](systems/terrain.md#standing-dead-trees-on-bruna) describes the transition above the treeline, roadside clearance and trunk collisions on the mountain.
- 2026-12-20. [Bruna Lookout](systems/terrain.md#bruna-lookout) covers the east hairpin, parking terrace, volcanic beds and tyre effects on the pass.

- 2026-12-20. [Skid marks](systems/vehicles.md#skid-marks) covers tyre slip, burnout footprints, tread continuity and ruts on loose ground.
- 2026-12-20. [Roadside rocks](systems/vehicles.md#roadside-rocks) describes rounded colliders, the response to low stones and the `roadrock` crossing tests.
- 2026-12-20. [Suspension after damage](systems/vehicles.md#suspension-after-damage) covers coupled tyre and bump stop compression, rocking on a damaged tyre and the `wreckrest` checks.
- 2026-12-20. [Suspension after damage](systems/vehicles.md#suspension-after-damage) covers tilted wheel contact, sidewall drag and steering with a broken tie rod.

- 2026-12-20. [Head-on collisions between cars](systems/vehicles.md#head-on-collisions-between-cars) covers progressive rail collapse, the centre of pressure and offset impact replays.

- 2026-12-20. [Engine overheating and repair](systems/vehicles.md#engine-overheating-and-repair) covers power recovery, oil pressure, pit warnings and saved mechanical wear.

- 2026-12-20. [Engine bay and radiator damage](systems/vehicles.md#engine-bay-and-radiator-damage) covers off-centre impacts, coolant leaks and the first contact with a wall.

- 2026-12-20. [Character motion blur](systems/rendering.md#character-motion-blur) covers sprinting limbs, their silhouettes and the background visible between them.

- 2026-12-20. [DLSS startup and frame counts](systems/performance.md#dlss-startup-and-frame-counts) covers GPU selection, camera history and measuring Frame Generation in play.

- 2026-12-20. [Moving fire on wet roads](systems/vehicles.md#moving-fire-on-wet-roads) covers the light carried by trailing flames and the width of fire reflections in puddles.

- 2026-12-20. [Shadows from flames](systems/vehicles.md#shadows-from-flames) covers partial occlusion on roads and bodywork, the distant shadow path and steady flicker during firefighting.

- 2026-12-20. [Firelight at night](systems/vehicles.md#firelight-at-night) covers flickering fire on vehicles and the ground, its shadows and the beach flames.

- 2026-12-20. [Suspension after damage](systems/vehicles.md#suspension-after-damage) covers rebound after failed dampers and the motion of a loose wheel.

- 2026-12-20. [Vehicle impacts on structures](systems/crashes.md#vehicle-impacts-on-structures) covers wall marks, bending shelter frames and collisions with fallen structures.
- 2026-12-20. [Breakable gates and roadside objects](systems/roads.md#breakable-gates-and-roadside-objects) covers boom impacts, split boards, bent cones and dented drums.

- 2026-12-20. [Fleet damage](systems/vehicles.md#fleet-damage) covers tyre contact, engine location and damage marks on tall and long bodies.

- 2026-12-20. [Anti-aliasing, bloom source, exposure and grade](systems/rendering.md#anti-aliasing-bloom-source-exposure-and-grade) now covers the built-in TAA's sub-pixel offset as seen moving (on by default), FSR 3's reactive and composition masks (`shaders/upscale_mask.comp`), why the grass wind motion vectors and the shadow seed were left, and how a worktree build gets the upscaler SDKs.
- 2026-12-20. [Repeated impacts and scrapes](systems/vehicles.md#repeated-impacts-and-scrapes) covers separate wheel-arch strikes, moving contacts and how dents survive later paint damage.

- 2026-12-20. [Catching a spin](vehicle_dynamics.md#catching-a-spin) covers steering reversals on a key or stick and how the fleet test checks for a second slide.
- 2026-12-20. [Slide recovery and wall impacts](systems/vehicles.md#slide-recovery-and-wall-impacts) explains how tyre grip and brake damage limit spin recovery and how contact width affects crash damage.

- 2026-12-20. [Cars in the rain](systems/vehicles.md#cars-in-the-rain) covers sideways wet grip, pressure loss over jumps, rain on moving panels and glass, and paint at the edge of motion blur.

- 2026-12-19. [Car paint in motion](systems/vehicles.md#vehicle-finishes) keeps the light in a clear coat highlight consistent as it spreads over a curved panel.

- 2026-12-20. [Escapes and evasive steps](systems/traffic-and-navigation.md#escapes-and-evasive-steps) covers civilians splitting up, taking cover and anticipating vehicles.
- 2026-12-20. [Player updates under packet loss](systems/networking.md#player-updates-under-packet-loss) covers LAN compatibility, quick changes of direction and recovery after a long gap.
- 2026-12-20. [Build dependencies](systems/build-and-release.md#build-dependencies) covers Vulkan SDK selection, shared compression support and the upscaling SDKs.
- 2026-12-20. [Protocol 69](systems/networking.md#lan-host-migration) covers LAN host migration, movement and hit checks, headless island traffic, harbour physics and the two-PC test.
- 2026-12-20. [Mount Bruna](systems/terrain.md#mount-bruna) describes the southwest crater, the road from the west ring and the shared height and material data.
- 2026-12-20. [Opponent motion between frames](systems/racing-and-flight.md#opponent-motion-between-frames) covers race car poses between 120 Hz ticks, wheel motion and reset handling.
- 2026-12-20. [Detours around stopped vehicles](systems/traffic-and-navigation.md#detours-around-stopped-vehicles) explains how traffic leaves the course, how commuters find a connecting road and how a stopped siren affects junctions.
- 2026-12-20. [Distant sea waves](systems/water-and-vegetation.md#distant-sea-waves) covers the blend from physical crests to varied wind waves and swell at altitude.
- 2026-12-20. [Reflections under glare](systems/rendering.md#reflections-under-glare) explains the local tone correction near bright reflections and the HDR10 checks.

- 2026-12-20. [Sun shafts, water shadows and display response](systems/rendering.md#sun-shafts-water-shadows-and-display-response) covers off-screen light, low-sun reflections, shadow detail and sharpening.

- 2026-12-20. [Shared world and headless hosting](systems/networking.md#shared-world-and-headless-hosting) covers protocol 68, planetary player positions, joining a changed world, host interruption, shared flights and moorings, and the standalone LAN listener.

- 2026-12-19. [Frame safety rules](systems/rendering.md#frame-safety-rules) cover staged uniform writes, the terrain BLAS refit after craters, the frame thread's ownership of the queues, start-up device limits and a minimised LAN host.
- 2026-12-19. [Lighting under trees](renderer_acceleration.md#lighting-under-trees) lets wind-swayed vegetation keep its bounce-light cache cell and lists the ray savings that still need measuring.
- 2026-12-19. [Tree ray shapes in video memory](systems/performance.md#tree-ray-shapes-in-video-memory) covers compacting the vegetation's ray-tracing structures and holding the bare-branch shapes only in winter.
- 2026-12-19. [Anti-aliasing, bloom source, exposure and grade](systems/rendering.md#anti-aliasing-bloom-source-exposure-and-grade) covers the one frame order for every resolve, bloom from the upscaler's output, the built-in TAA's sub-pixel offset (off until it was seen moving), auto exposure at 0.5, vibrance 0.3 and the grade in the per-frame block. Not seen running: the test machine was unreachable.

- 2026-12-19. [Eye contact in third person](systems/characters.md#eye-contact-in-third-person) covers how pedestrians, guards and multiplayer avatars follow the player's eyes as the camera moves.

- 2026-12-19. [Gannet Rock moorings](systems/places.md#gannet-rock-moorings) covers wave-driven hulls, line tension, fenders and moving deck contacts.

- 2026-12-19. [West Court athletes](systems/places.md#west-court-athletes) covers treadmill strides, strength training and synchronized tennis rallies.

- 2026-12-19. [Stone contact on dry ground](systems/terrain.md#stone-contact-on-dry-ground) covers outcrop collars, moss and the soil sampled beneath loose stones.

- 2026-12-19. [Power station surface finish](systems/places.md#power-station-surface-finish) suppresses repeated stains and removes the opaque vertical strips from the cooling towers and reactor buildings.

- 2026-12-19. [Bus shelters and timber fences](systems/places.md#bus-shelters-and-timber-fences) use separate supports, panes and fence sections. Broken parts leave the standing collision set.

- 2026-12-19. [Forest stands](systems/water-and-vegetation.md#forest-stands) group conifers and broadleaves by aspect, damp ground and a stand noise, in the streamed woods and on the home tile.

- 2026-12-19. [Physics streaming cost](systems/places.md#physics-streaming-cost) now follows nearby collision demand. The physics step reuses unchanged requests, and fast travel can reclaim unused bodies when the pool fills.

- 2026-12-19. [Local solar time and planetary night](systems/terrain.md#local-solar-time-and-planetary-night) keeps the world clock shared while the HUD and sunlight follow the player's position around the globe.

- 2026-12-19. [Distant land and sea](systems/terrain.md#distant-land-and-sea) describes how terrain, clouds, coastlines and the atmosphere change with the size of a pixel during ascent.

- 2026-12-19. [Clouds from the ground to orbit](systems/rendering.md#clouds-from-the-ground-to-orbit) follows a formation across the cloud layer, the terrain fade and the planetary view.

- 2026-12-19. [Car paint](systems/vehicles.md#vehicle-finishes) keeps racing graphics consistent with the body finish, filters fine highlights on curved panels and restores both material slots after fire damage.
- 2026-12-19. [Car audio](systems/vehicles.md#tyres-and-race-audio) follows front and rear tyre slip, impact reports and each local racer's drivetrain. The Comet GT has a dedicated V8 sound set.

- 2026-12-19. [Woodland light and detail](systems/water-and-vegetation.md#woodland-light-and-detail) covers leaf shading, stand colour and how distant trees share the geometry budget.

- 2026-12-19. [Highway wear and dirt tracks](systems/roads.md#highway-wear-and-dirt-tracks) covers shoulder grooves, tyre wear, close asphalt grain and the material used for unpaved ruts.

- 2026-12-19. [Island geology](systems/places.md#island-geology) covers the fractured cliffs on Gannet Rock and the `bedrock` material for world-space rock grain on place meshes.

- 2026-12-19. [Beach sand and strand line](systems/water-and-vegetation.md#beach-sand-and-strand-line) covers wind ripples, damp sand, shells and washed-up seaweed.

- 2026-12-19. [Breaking waves and foam drift](systems/water-and-vegetation.md#breaking-waves-and-foam-drift) covers the direction of wind waves, crest compression, drifting foam and crossing ripples.

- 2026-12-19. [Sea light and foam](systems/water-and-vegetation.md#sea-light-and-foam) covers coastal colour, underwater light absorption and crest lighting at the local sea level.
- 2026-12-25. [The underwater world](systems/water-and-vegetation.md#the-underwater-world-2026-12-25): the water line across the lens, the surface seen from below, kelp groves, reefs, fish, jellyfish and rays, a diver's bubbles and ears (`shaders/underwater.glsl`, `engine/scatter_reef_meshes.inl`, `tuft_place.comp` `reef_place`).

- 2026-12-19. [Player markers](systems/gameplay.md#multiplayer-map-and-radar) keep names clear of map controls and the legend gives waypoints a separate row.

- 2026-12-19. The [GH-08](systems/places.md#gh-08-regional-jet) carries a passenger through departure. The [parachute](systems/gameplay.md#player-parachute) has a denser canopy and repeated release and deployment.

- 2026-12-19. [Rocket exhaust](systems/rendering.md#rocket-exhaust) drives near-pad fluid flow and a separate trail shader. [Lamp selection](systems/rendering.md#lamp-selection) shares render scratch storage and a single room-light ordering pass.

- 2026-12-19. [Pedestrians around vehicles](systems/traffic-and-navigation.md#pedestrians-around-vehicles) share the same steering and animation feedback on paths and during escapes.

- 2026-12-19. [Multiplayer map and radar](systems/gameplay.md#multiplayer-map-and-radar) show headings, off-screen bearings and player names with distances on the map.

- 2026-12-19. [South Highway fire and rescue](systems/traffic-and-navigation.md#south-highway-fire-and-rescue) has new Blender models for the station, apparatus bays and six-wheel pump truck.

- 2026-12-19. [Fire engines in stopped traffic](systems/traffic-and-navigation.md#south-highway-fire-and-rescue) can take a connecting road or reverse and steer around an obstruction on the way to a call and back.

- 2026-12-19. [The power station's insides](systems/places.md#the-power-stations-insides-2026-12-19-agent-nuclear): the turbine hall (turbine-generator set, crane, pipes and valves) and its annex (corridor, change room, switchgear, main control room, batteries) can be walked into. `tools/power/station_inside.py` writes `station_in.mesh`, streamed only within 160 m of the hall; the hall and annex are wall colliders with doorways. Round 2: its own textures in slots 63 - 66 (`kTexNuclear`, `tools/power/make_station_tex.py`; `kTextureCount` 67), world-space weathering (`shaders/nuke_finish.glsl`), exterior detail (`tools/power/station_detail.py`), masts, road lamps and camera poles as designs on plots (instanced), a middle level `station_mid.mesh`.

- 2026-12-19. [Range equipment](systems/places.md#range-equipment) covers the MR-7 and pistol counter, saving empty stands and the close-up equipment on the firing line.

- 2026-12-19. [Crowded navigation tiles](systems/traffic-and-navigation.md#crowded-navigation-tiles) describes the tile cache memory fix and the obstacle regression test.

- 2026-12-19. [Number plates](systems/vehicles.md#number-plates) covers vehicle identity, mounting plates on damaged panels and race exclusions.

- 2026-12-19. [Distant terrain and tree branches](systems/performance.md#distant-terrain-and-tree-branches) covers tile distance tests, branch visibility at different resolutions and measured savings.

- 2026-12-19. Dirt racers in `game/race.h` check bends up to 36 m beyond a jump before choosing their speed. The lap benchmark drives through the same controller. The CPU and shader heath masks follow the widened airfield lookout terrace.

- 2026-12-19. [Terrain and foliage culling](systems/performance.md#terrain-and-foliage-culling) explains terrain tile masks, plant bounds, camera motion and GPU measurements.

- 2026-12-19. [Sky and cloud rendering](systems/rendering.md#sky-and-cloud-rendering) describes the shared wind field, atmosphere sampling, cloud silhouettes and GPU timings.

- 2026-12-19. [Foliage rendering](systems/water-and-vegetation.md#foliage-rendering) covers visible grass cells, spatial ordering, distant shrub stems and GPU timings.

- 2026-12-19. [Crawling and recovery](systems/characters.md#crawling-and-recovery) describes eight movement patterns and 20 exertion and breathing recordings tied to the injured person.

- 2026-12-22. [Whole-body hit motions](systems/animation.md#whole-body-hit-motions): `anim/hit_takes.h` (which fall or stagger answers which hit), the way off one's place and back, muscle tone of a fresh ragdoll.
- 2026-12-19. [Hit reactions](systems/animation.md#hit-reactions) covers the initial flinch, bracing with a free hand and shifting weight off an injured leg.

- 2026-12-19. [Character transitions](systems/animation.md#character-transitions) covers motion across clip changes, crouch reversals and foot placement on interrupted steps.

- 2026-12-19. [West Court Sports Centre](systems/places.md#west-court-sports-centre) adds the hotel sports grounds, court surfaces and adjustable nighttime floodlights.

- 2026-12-19. [Skidding through grass](systems/water-and-vegetation.md#skidding-through-grass) covers per-wheel soil wear, flattened vegetation and recovery.

- 2026-12-19. [Arriving after a collision](systems/networking.md#arriving-after-a-collision) covers traffic damage, overturned cars, vehicle positions, recovery and the 200-client arrival test.

- 2026-12-19. [Wheel damage and fleet impacts](vehicle_dynamics.md#kerbs-wheel-openings-and-bent-rims) covers kerb contact, rim runout, wheel opening collapse and repeatable moving-target tests. The [solo replay](systems/racing-and-flight.md) records chassis and wheel measurements with each sample.

- 2026-12-19. [Large multiplayer sessions](systems/networking.md#large-multiplayer-sessions) covers direct connections, shared NPCs, player detail, and a repeatable 200-client game test.

- 2026-12-19. [Landscape colour and plant placement](systems/terrain.md#landscape-colour-and-plant-placement) describes the ground palette, the grass visibility test and GPU timings at three viewpoints.

- 2026-12-24. [The General's house](systems/places.md#the-house-2026-12-24) is new: eleven furnished rooms on two floors (`tools/gannet/house.py`).
- 2026-12-23. [Gannet Rock](systems/places.md#gannet-rock) has a new house and one jointed body of rock (`tools/gannet/strata.py`, laid on `ground.txt`).
- 2026-12-23. `src/engine/crater_stones.h`: which stones a crater takes and the broken blocks it leaves ([places](systems/places.md)).
- 2026-12-19. [The residence on Gannet Rock](systems/places.md#gannet-rock) adds a guarded villa, a public quay and eleven armed posts. The NPC limit is 640 to accommodate the garrison alongside residents and hikers.

- 2026-12-19. [Gannet Rock](systems/places.md#gannet-rock) adds a rocky island 2 km east of the launch pad, with a fishing harbour, lighthouse and Location menu stop.

- 2026-12-19. [Passing a stationary player](systems/traffic-and-navigation.md#passing-a-stationary-player) gives traffic and commuters room to steer out gradually and return after the rear bumper clears.

- 2026-12-18. [Renderer structure](systems/rendering.md#ray-tracing-and-mesh-uploads) separates GPU setup from frame updates and gives individual meshes and object fields a shared upload path.

- 2026-12-18. [Multicore frame preparation](systems/performance.md#multicore-frame-preparation) covers job batches, NPC ground probes, shadow visibility and ray-tracing instance writes.

- 2026-12-18. [Westvale waste collection](systems/traffic-and-navigation.md#westvale-waste-collection) links the mall, works depot and Shoreside with two scheduled side-loaders and 16 outdoor bins.

- 2026-12-18. [Westvale Recycling](systems/places.md#westvale-recycling) adds a sorting yard and terraced landfill inland from the southwestern ring road. Home uses 34 of 48 junction records.

- 2026-12-18. [Loose stone draw distance](systems/terrain.md#loose-stone-draw-distance) now varies with size up to 132 m. The fourth mesh level keeps the quarry floor visible across the pit.

- 2026-12-18. [AR glasses](systems/vehicles.md#vehicle-access-through-ar) remain available after death, arrest and loading a checkpoint with an empty inventory.

- 2026-12-18. [Gull's Eye](systems/places.md#gulls-eye-rifle-range) has short practice sets, quiet breaks and a ceasefire when someone goes downrange.

- 2026-12-18. [Gull's Eye](systems/places.md#gulls-eye-rifle-range) keeps hikers and fleeing pedestrians outside the target field.

- 2026-12-18. [Close-up road surfaces](systems/roads.md#close-up-road-surfaces) keep loose ground stones from lifting asphalt and painted markings.

- 2026-12-18. [Power lines](systems/places.md#the-power-station-and-the-power-lines-2026-12-06) now render at display resolution after temporal upscaling and motion blur.

- 2026-12-18. [Rail bending and panel contact](vehicle_dynamics.md#shape-and-contact) connect local dents to wheel clearance and show how the chassis folds during a collision. [Solo replay controls](vehicle_dynamics.md#reproducing-the-checks) let drivers step through the impact.

- 2026-12-18. [Gull's Eye](systems/places.md#gulls-eye-rifle-range) has six covered lanes, twelve targets, a hillside backstop and a separate clubhouse and car park.

- 2026-12-18. [Hard landings and repairs](vehicle_dynamics.md#hard-landings-and-repairs) covers per-wheel strut damage, the pit crew's repair estimate and the Northbank exit route.

- 2026-12-18. The [airfield lookout](systems/places.md#the-plane-spotters-viewpoint-item-18) now has a continuous gravel edge and a longer slope down to the runway.

- 2026-12-18. [Lock-ups and brake fade](vehicle_dynamics.md#lock-ups-and-brake-fade) follow each wheel through local driver changes and saves. Parked cars cool and lose pressure through punctured tyres.

- 2026-12-18. [River clearance at the hill track](systems/roads.md#river-clearance-at-the-hill-track) explains how the terrain shader keeps the dirt embankment out of the bridge opening.

- 2026-12-18. [Shifting and wheel damage](vehicle_dynamics.md#shifting-and-wheel-damage) account for clutch release, tyre pressure and the drag, heat and wear caused by bent wheel arches across the fleet.

- 2026-12-18. [Stone placement and local wind](systems/performance.md#stone-placement-and-local-wind) skip offscreen terrain sampling and reuse velocity divergence across pressure iterations.

- 2026-12-18. [Cloud lighting at dusk](systems/rendering.md#cloud-lighting-at-dusk) follows the real sun below the horizon. The bases fall into shadow before the tops and only a visible moon can light the clouds at night.

- 2026-12-18. [Blocked overtakes](systems/traffic-and-navigation.md#blocked-overtakes) use the local driving planner to find a way back into the lane or let an oncoming patrol move around the obstruction.

- 2026-12-18. The [GH-08 passenger jet](systems/places.md#gh-08-engine-sound) has separate turbofan sounds that spool up on pushback, respond to taxi load and accelerate into takeoff.

- 2026-12-18. The [prop trainer](systems/racing-and-flight.md#trainer-audio) has open-cockpit wind and engine vibration, forward propeller wash and a stronger exhaust note behind the plane.

- 2026-12-18. The [airfield departure hall](systems/places.md#airfield-departure-hall) opens up to the wing roof. Both GH-08 groups wait beside Gate 01 and use the automatic doors to reach the shuttle.

- 2026-12-18. [Bus rear lamps](systems/vehicles.md#bus-rear-lamps) use separate red running lights, brake lights and reversing lights on the shuttle and drivable bus.

- 2026-12-18. [Fire trucks](systems/traffic-and-navigation.md#south-highway-fire-and-rescue) follow the concrete apron and cool burning vehicles without spreading flames to the cabin.

- 2026-12-18. The [GH-08 jet](systems/places.md#gh-08-regional-jet) has a walkable parked cabin. Travelers use the Operations waiting seats and board by shuttle.

- 2026-12-18. The [South Highway fire station](systems/traffic-and-navigation.md#south-highway-fire-and-rescue) sends two pump trucks to vehicle and ground fires.

- 2026-12-18. The [Northbank single-seater](systems/racing-and-flight.md#northbank-cup) has a naturally aspirated V12, a 12,000 rpm limit and its own engine recordings. Each live engine now mixes its exhaust pulses using its own cylinder delays.

- 2026-12-18. [Wheel motion blur](systems/rendering.md#wheel-motion-blur) keeps tire and spoke rotation inside the wheel silhouette.

- 2026-12-18. [Coastal commuters](systems/traffic-and-navigation.md#power-station-and-northbank-commuters) drive to the power station and Northbank Circuit, park in reserved bays, walk to work and return home.

- 2026-12-18. [Streaming gardens and vehicle ground](systems/loading-and-streaming.md#streaming-gardens-and-vehicle-ground) updates new planters and nearby wheel surfaces without rebuilding unrelated scenery.

- 2026-12-18. The [GH-08 regional jet](systems/places.md#gh-08-regional-jet) has recessed cabin windows, a curved six-pane windshield and a boarding door that closes when the stairs retract.

- 2026-12-18. [Bullet impacts](systems/gameplay.md#bullet-impacts) follow moving panels and use different surface detail on paint, masonry, asphalt and soil.

- 2026-12-18. [Mountain and coastal cliffs](systems/terrain.md#cliff-walls-and-rock-detail) now have rounded profiles with shallower joints and lighter stone on steep faces.

- 2026-12-18. [Northbank road cutting](systems/terrain.md#cliff-walls-and-rock-detail) uses four rounded cliff meshes along the access road, with shallower ledges and matching collision grids.

- 2026-12-18. [Northbank kerbs](systems/roads.md#northbank-circuit) follow the inside edge through changes of direction. The Blender export checks each metre against the baked racing circuit.

- 2026-12-18. [Garden shrubs](../src/engine/garden.cpp) grow from branching stems across all four detail levels. Quayside and the shooting gallery use planted beds with live shrubs and grasses.

- 2026-12-18. [Shared world objects](systems/roads.md#shared-world-objects) use profiled door panels, timber fencing, bus shelters, traffic signals and breakable roadside fittings. The same geometry follows the moving parts.

- 2026-12-18. [Northbank visitor parking](systems/roads.md#northbank-circuit) separates four parking zones from the pit apron. Two checkpoints admit cars and pedestrians on separate paths.

- 2026-12-18. [Northbank](systems/racing-and-flight.md#northbank-cup) offers the open-wheel Apex 8 in garage 06 and the Comet 27 GT in 07. The [Blender generator](../tools/racecars/make_racecars.py) builds both cars with separate slicks, steering wheels and collision boxes. Drivers leave room for the nose and rear wing when passing.

- 2026-12-18. [Northbank gravel traps](systems/roads.md#northbank-circuit) have scanned aggregate, raked beds and scattered chips. The circuit shoulders suppress the underlying field stones.

- 2026-12-18. [Crumple zones](systems/racing-and-flight.md#crash-damage) give each end rail its own collapse curve. Local compression moves the bonnet and boot creases and folds the wing above a crushed lower rail. [Paired zones](../src/engine/crumple.h) pass the remaining load to the other car when one end runs out of travel.

- 2026-12-18. [Northbank guard rails](systems/roads.md#northbank-circuit) follow the face of the steel through turns and bend under impact. The coloured blocks beside marshal posts have aligned contact faces too.

- 2026-12-18. [Northbank elevations](systems/roads.md#northbank-circuit) give each lap 117 m of climbing between the lower basin, East Ridge and Panorama. The grid and pit merges stay level.

- 2026-12-18. [LAN reconnects](systems/networking.md#connection-lifetime) reset player and world updates for each connection. The host keeps abandoned cars parked, sends late joiners the changed world and refreshes damage after claimed vehicles arrive.

- 2026-12-18. [Transport tests](../tests/test_net_session.cpp) run a host, a driver and an observer over local ENet sockets with packet loss and delay. They cover driver replacement, conflicting claims, loss of the host and the return to discovery after a solo event.

- 2026-12-19. [Northbank race formats and controls](systems/racing-and-flight.md#northbank-cup) cover six-car Formula and GT grids, qualifying, three rounds of points, pit service and a safety car. The [weekend rules](../src/game/race_weekend.h) keep drivers separate from grid slots.

- 2026-12-18. [Crash damage and replay](systems/racing-and-flight.md#crash-damage) cover offset bonnet folds, detachable grilles, damaged differentials, tyre flat spots and three replay cameras. [Wall tests](../tests/test_cage_crash.cpp) compare permanent distortion at 30, 80 and 180 km/h.

- 2026-12-18. [Multiplayer parachutes](systems/gameplay.md#player-parachute) covers remote harnesses and fabric, wingtip brushes and snags on trees and buildings.

- 2026-12-18. [Vehicle finishes](systems/vehicles.md#vehicle-finishes) covers polished colours, metallic paint, reflections and the Northbank garage cars.

- 2026-12-18. [Player parachute](systems/gameplay.md#player-parachute) describes jumping from an aircraft at any altitude, steering, the fixed-step flight model and the two-skin fabric solver.

- 2026-12-18. [Cliff walls and rock detail](systems/terrain.md#cliff-walls-and-rock-detail) covers the 33 resculpted meshes, placement on slopes and transitions between streamed levels.

- 2026-12-18. [Rock contacts](systems/terrain.md#rock-contacts) describes how boulders and rock formations blend into sloping ground.

- 2026-12-18. [Voiced encounters](systems/gameplay.md#voiced-encounters) gives passers-by 50 spatially positioned lines chosen for the speaker and the situation.

- 2026-12-18. [Military response](systems/gameplay.md#military-response) adds military police, armoured carriers and fighter reconnaissance at four, five and six stars.

- 2026-12-18. [Relaxed movement](systems/animation.md#relaxed-movement) lets the chest follow a glance and both arms settle through steps, turns and stops.

- 2026-12-18. [Vehicle impacts on pedestrians](systems/animation.md#vehicle-impacts-on-pedestrians) carries the walking stride into the fall and adds a brief protective reach.

- 2026-12-18. [Hit locations and injuries](systems/characters.md#hit-locations-and-injuries) aligns face marks with the head hit volume and shades the surface differently on skin and clothing.

- 2026-12-18. [Grass detail at distance](systems/water-and-vegetation.md#grass-detail-at-distance) staggers mesh changes by clump and gives both turf passes the same transition band.

- 2026-12-18. [Tyre smoke after a second skid](systems/vehicles.md#tyre-smoke-after-a-second-skid) follows the driven wheels even when the previous cloud is still visible far behind the car.

- 2026-12-18. [Wild heath](systems/water-and-vegetation.md#wild-heath) brings the dirt track's purple plume grass to scattered meadows. Plant placement, dispatch and distant terrain colour use the same world coordinates.

- 2026-12-18. [Detail inside forests](systems/water-and-vegetation.md#detail-inside-forests) uses nearby tree positions to simplify distant crowns in sheltered directions. The original visibility and shadow ranges stay in effect.

- 2026-12-18. [Police station weapons](systems/places.md#police-station-weapons) can be collected individually behind reception. The [inventory](../src/game/inventory.h) tracks the guns and their stands across saves.

- 2026-12-18. [Crash damage](systems/racing-and-flight.md#crash-damage) gives the roof, pillars, sills and rear quarters separate [panel meshes](../src/engine/panel_mesh.h). Repeated impacts deepen the original dent, adjacent faces retain separate creases and [scraped paint](../shaders/cube.frag) exposes primer and metal.

- 2026-12-18. The [Northbank Cup](systems/racing-and-flight.md#northbank-cup) runs four GTs through 48 gates, three timed sectors and a working pit lane. [Wheel damage and disc temperature](../src/engine/car_corner.h) affect steering and braking. [Race tests](../tests/test_minigame.cpp) cover timing, stops and a high-speed pit wall strike.

- 2026-12-17. [Panorama](systems/roads.md#northbank-circuit) takes Northbank over a 96 m crest on a sweeping left turn. Its [profile test](../tests/test_road_bake.cpp) samples the bend every 20 m. The [near models](../tools/track/make_northbank.py) include formed seats, racing slicks, folded guardrails and light visors.

- 2026-12-17. [Northbank Circuit](systems/roads.md#northbank-circuit) adds a paved 4.93 km lap west of the power station. The [road network](../src/engine/highway.cpp) carries the public approach, lap and pit lane. The [model generator](../tools/track/make_northbank.py) places the safety equipment and paddock from the baked road and shares the [kerb layout](../src/engine/northbank.h) with wheel contact.

- 2026-12-17. [Driver steering](../src/engine/car_steering.h) uses the configured stick dead zone once and reserves the hold timer for keyboard input. The [driven car](../src/engine/cage_car.cpp) updates its steering at 120 Hz using its current speed and slip, including during contact with other cars. The [rack](../src/engine/car_response.h) supplies the mean angle over each tick to the tyres and the final angle to the wheels and network.

- 2026-12-17. [Vehicle dynamics and crash checks](vehicle_dynamics.md) covers the four independent suspensions, tyre condition, powertrain failures, deforming panels and roadside impacts. Network protocol 64 carries the resulting damage, wheel positions and bent roadside supports. Old vehicle saves start with fresh tyre and link state.

- 2026-12-17. [Hotel guests and guards](../src/engine/hotel_cast.h) keep stable identities across seating, evacuation and evening band changes. The two guards use the wanted system at fixed posts. [Demo mode](demo-mode.md) tracks shot changes for camera history and plans corner speeds in `game/showcase_drive.h`. Rocket exhaust uses ribbon kind 17 with distance along the plume in the first UV component.

- 2026-12-17. The [tow yard](../src/engine/vk_engine/places/tow_yard.cpp) parks recovered NPC cars before counting the fleet for its timer scan. A recovery can add a car during the scan. Using the earlier count left the new car without a timer and could cause a crash later when switching cars.

- 2026-12-17. [Demo gallery](demo-mode.md) opens from the main menu. `game/menu_nav.h` handles the four-column selection. `ui/demo_gallery.h` manages the preview texture and `ui_pause.cpp` launches the selected film.
- 2026-12-17. [Rook double barrel](systems/gameplay.md) shares its hinge, shell positions and reload timing between the player, remote avatars and sound effects. Select it with `5`.
- 2026-12-17. [Reload sounds](systems/gameplay.md) use four Higgsfield cues per weapon. The animation phase selects the cue, and the original shooter determines the position and weapon. Use `L` in `VIBE_TEST_PLAY` to test a reload.

- 2026-12-17. [Spent brass](systems/gameplay.md) uses six short Higgsfield contacts. The casing simulation triggers the landing and a softer rebound. [The audio bank](../src/engine/casing_audio.h) limits overlapping hits during bursts.

- 2026-12-17. [Gull's Eye rifle stance](../src/engine/vk_engine/people/gallery_pose.h) keeps visitors facing their lane through the raise, shot and recovery. The rifle pose owns the torso and both hands. The gallery test in `tests/anim/test_aim_grid.cpp` measures palm, stock and sight contact on two character builds.

- 2026-12-23. Wild deer, hares and crows live on the open land (`src/npc/wildlife.h`). The number of a 150 m square and the hour give the group that lives there, so nothing is stored for land nobody is near. At most 24 animals are active, in one fixed block of memory. They graze, stare at whoever comes near and run or fly from people, cars, shots and blasts. `people/wild_rig.h` poses the joints each frame, `people/wildlife.cpp` draws them the way the street cats are drawn and adds them to the sun's small shadow maps. Rebuild `assets/character/wild_*.bin` with `tools/wildlife/make_wildlife.py`. They are local to each player. `VIBE_LOG_WILD=1` logs them, `VIBE_TEST_WILD` holds a group before the camera and `VIBE_NO_WILDLIFE=1` turns them off. Tests: `[wild]`.
- 2026-12-17. Street cats use a distance-driven gait and four leg solvers in `people/cat_rig.h`. Rebuild `assets/character/street_cat.bin` with `tools/cats/make_street_cat.py` in Blender. `cat_draw.h` uploads current and previous joint transforms for GPU skinning and motion vectors. Material `-66` in the cube shaders reads coat pigment, roughness and bind coordinates.

- 2026-12-17. [Traffic offences and police witnesses](systems/traffic-and-navigation.md#traffic-offences-and-police-witnesses) covers red lights, speeding near junctions, NPC vehicle theft and impacts involving police.

- 2026-12-17. [Vehicle access through AR](systems/vehicles.md#vehicle-access-through-ar) uses the same lock, reach and vehicle identity for the glasses and boarding. Holding Use for 1.5 seconds can unlock an eligible stationary car. The host checks both ends of an NPC transfer.

- 2026-12-17. [Saving and resuming a world](systems/traffic-and-navigation.md#saving-and-resuming-a-world) covers the host checkpoint, town archives, time away, moving traffic, service jobs, vehicle damage, fire and ragdoll recovery.

- 2026-12-17. [Hit locations and injuries](systems/characters.md#hit-locations-and-injuries) covers bullet contacts on animated joints, damage, ambulance outcomes and the visible wounds.

- 2026-12-17. [Recovery in multiplayer](vehicle_crash_review.md#recovery-in-multiplayer) shares the host's decision in the [NPC view stream](../src/server/views.cpp). A [second impact](../src/npc/pedestrian_contact.h) uses the current height and weight transfer, and preserves a leg injury. The [replication tests](../tests/test_netint.cpp) exercise drops, acknowledgements and clients entering range partway through recovery.

- 2026-12-17. [Injury and alarm voices](systems/characters.md#injury-and-alarm-voices) covers the 50 recordings, how they match each character and when a reaction plays.

- 2026-12-17. [Pedestrian recovery](vehicle_crash_review.md#standing-after-a-fall) links the [fall decision](../src/game/fall.h), the [ragdoll hand-off](../src/engine/vk_engine/people/ragdoll.cpp) and [get-up poses](../src/anim/injury_layer.cpp). The authoritative NPC world reserves the original walker until they stand, need medical transport or lose their body slot.

- 2026-12-17. [Tree transitions and distant forests](systems/water-and-vegetation.md#tree-transitions-and-distant-forests) covers crown coverage during mesh changes and the terrain layer beyond individual tree cards.

- 2026-12-17. [Pedestrian contact](vehicle_crash_review.md#pedestrian-contact) covers panel sweeps, evasive steps, the animation handover and sliding on a moving vehicle. The movement lives in `game/traffic_step.h` and the contact calculation in `npc/pedestrian_contact.h`.

- 2026-12-17. [Vehicle and ground fires](systems/vehicles.md#vehicle-and-ground-fires) share the smoke grids. The page covers source selection, hot soot and the multi-fire test scene.

- 2026-12-17. [Preserving a second impact](vehicle_crash_review.md#preserving-a-second-impact) covers the limited three-driver simulation in `physics_world.cpp`, the clock sample window in `net/car_clock.h` and recovery from intermittent shell corrections in `net/net_state.h`.

- 2026-12-17. Wounded pedestrians keep a gait in `game/npc_injury.h` for the existing 18 seconds of recovery. The first hit favours the injured side. A second brings them down to crawl until they rise into a limp. `game/injury_motion.h` sets the speed and stride for the simulation and `anim/injury_layer.cpp` uses distance travelled to place the hands, knees and feet. To inspect the transitions, run with `VIBE_NPC_CAM=walk,2.52,76,1.06,0.77 VIBE_TEST_NPC_INJURY=166,286,0.54`.

- 2026-12-28. The sea cliffs' foot and rim: `nature/sea_rocks.cpp` (how far the nearest rock is, for foam and spray), `place_coast` in `nature/rock_formations.cpp`, the shelf in `engine/sea_cliffs.h`; `track_piece_dress` moved to `places/place_materials.cpp`, so `vibe_placeauthor` links by itself (terrain.md "The cliff's foot in the sea, and its rim").
- 2026-12-31. The mountains have walls and ground of their own: `tools/rocks/vary_cliffs.py` makes `assets/cliffs/vary.rockf` out of the scanned walls, `nature/rock_cliffs.cpp` (rule 3a) lays them, `shaders/mountain_face.glsl` paints the slope under them with the same photographs (terrain.md "The mountains").
- 2026-12-31. All boulders and formations are photo-scanned rock too: `tools/rocks/scan_boulders.py` lays them together, `make_scan_cliffs.py` bakes and packs `assets/rocks/boulders.*`, `engine/rock_kit_file.h` reads a kit's file (`nature/rock_formations.cpp`, `world_props.cpp`). `nature/rock_cliffs.cpp` lets a wall into its hill; `shaders/ground_paste.glsl` unfolds the ground onto a rock's foot (terrain.md "The boulders are photographed rock too").
- 2027-01-01. Every rock's pictures are textures of their own that come and go by need: `engine/rock_pictures.h` (which piece wears which photograph, who needs what; twin `rock_breaker.glsl rk_scan_place`), `shaders/rock_pictures.glsl` (the tables), `nature/rock_bake.cpp` and `nature/rock_scans.cpp` (the files' small levels at start-up, `rock_pictures_near`), `core/tex_stream_gpu.cpp` (kinds 4 - 6). `engine/mesh_uv.h` measures a mesh's texture repeats a metre.
- 2027-01-02. What grows goes by the lie of the land: `engine/land_lie.h` (hollow or crest, one number), `vk_engine/terrain/land_map.cpp` (the land's heights and that number 8 km round the eye, and its heights alone finer to 2 km and coarser to 32 km, binding 90; until now in `water/water_mirror.cpp`, heights only, 4 km), `shaders/land_map.glsl`. Users: `wild_trees.h`, `nature/veg_stream.cpp`, `world_props.cpp`, the flora grid, `getMaterial`, `snow_line.glsl`; since the same day also where loose rock gathers (`land_lie::loose`, `stony_land.glsl stonyPlace`/`stonyBare`) and the search for the ground from the air (`terrain_rm_heightfield.glsl raymarch_far_impl`). See water-and-vegetation.md "The lie of the land".
- 2027-01-01. The water's noise comes from a picture: `engine/noise_table.h` (the numbers), `vk_engine/terrain/noise_table.cpp` (the texture, scene binding 93), `shaders/noise_table.glsl` (`noise2_t`, `noised_t`), test `[noisetable]`. Why: performance.md 'The river for half'.
- 2026-12-28. All cliffs are photo-scanned rock: `engine/cliff_assets.h` names the three files, `tools/rocks/scan_cliffs_compose.py` and `make_scan_cliffs.py` make them, `nature/rock_scans.cpp` loads the photographs, `nature/rock_cliffs.cpp` lays the walls. `engine/rock_folds.h` and `shaders/rock_structure.glsl` say which way the layers of the rock run, everywhere in the world. `sea_cliffs.glsl` carries the mineral colours and wet zone across both terrain and rock meshes. See [terrain](systems/terrain.md), "The cliffs are photographed rock".

- 2026-12-17. `aircraft_types.h` maps the original four jet stands and three new trainer bays to persistent aircraft IDs. `tools/aircraft/make_trainer.py` exports the biplane, cockpit and propeller. `flight_model.cpp` uses static thrust and the propeller power limit. The aircraft audio stream renders the radial engine in `trainer_sound.h`.

- 2026-12-17. `water_overlay.glsl` shares the exact frame and distance decoder with renderer tests. `rocket_vent.h` feeds the under-nose bleed ports into the idle smoke volume after vehicle effects (since 2027-01-02 a grid of its own, `SteadyPlume`, out to 700 m: [performance](systems/performance.md)). Distant shots and busy grids use wind-driven GPU puffs.

- 2026-12-17. [Player interest and social cues](systems/networking.md#player-interest-and-social-cues)
  share the same selection code in the game and server load test. NPC visibility searches
  use an index along the widest player axis. The renderer filters completed uploads
  before locking the pending list. Plot finishes share one rule across mesh levels,
  and flora uses the same exposure and moisture weights on the CPU and GPU.

- [Code map](systems/code-map.md)
- 2026-12-17 · [Isolated predictions, pileups and bodywork](vehicle_crash_review.md#isolated-predictions-pileups-and-bodywork) covers temporary no-contact simulation, driver queues, hinge wear, chassis cost and the fleet comparison.
- 2026-12-17 · [Position and rotation during a crash](vehicle_crash_review.md#position-and-rotation-during-a-crash) describes fixed-tick motion, rotation around the mass centre and packet gaps. The host checks three-dimensional bounds for nearby driver pairs independently of the eight-body solver budget.
- 2026-12-17 · [Multiplayer crash decisions](vehicle_crash_review.md#multiplayer-crash-decisions) covers shared-time sweeps, temporary soft bodies, movement corrections and the launch of detached parts.
- 2026-12-17 · [Predicting other drivers](vehicle_crash_review.md#predicting-other-drivers) covers braking, steering, late packets and how each driver resolves a collision.
- 2026-12-17 · [Repeat impacts and multiplayer wheel damage](vehicle_crash_review.md#repeat-impacts-and-multiplayer-wheel-damage) covers bent wheel mounts, kerb strikes and remote wheel placement.
- 2026-12-17 · [Direct strikes on wheels](vehicle_crash_review.md#direct-strikes-on-wheels) covers suspension damage from wheel impacts and its transfer back to traffic.
- 2026-12-17 · [Exposed tyres and changing pileups](vehicle_crash_review.md#exposed-tyres-and-changing-pileups) covers wheel impacts, contact continuity and deformation against a wall.
- 2026-12-17 · [Vehicle and ground fires](systems/vehicles.md#vehicle-and-ground-fires) use the smoke grids for fuel, heat, rising soot and light.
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
- [Crashes](systems/crashes.md) and [vehicle crash tests](vehicle_crash_review.md)
  - 2026-12-16 · [Shuttle collisions, glancing impacts and rollover recovery](vehicle_crash_review.md#shuttle-collisions-and-crash-motion-16-december)
  - 2026-12-16 · [Active vehicle CPU timings and sheet vibration](vehicle_crash_review.md#vehicle-physics-cost-16-december)
  - 2026-12-16 · [Local bodywork contact and permanent dents](vehicle_crash_review.md#local-sheet-contact-16-december)
  - 2026-12-16 · [Ordered fleet replays, heavy front guards, sheet deformation and tyre condition](vehicle_crash_review.md#ordered-fleet-tests-16-december)
- [Racing and flight](systems/racing-and-flight.md)
- [Traffic and navigation](systems/traffic-and-navigation.md)
- [Characters](systems/characters.md)
- [Animation](systems/animation.md)
- [Gameplay](systems/gameplay.md)
- [Interface and editor](systems/interface-and-editor.md)
- [Story](systems/story.md)
