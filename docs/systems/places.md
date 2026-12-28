# Places

[Architecture overview](../ARCHITECTURE.md)

## Raven Point, the viewpoint on the sea cliffs (2026-12-25)

The owner: "add a touristic spot at the cliffs at sea. also a road to it and a small parking lot."

- **Where**: on the black sea cliffs, home (1610, 73.2, -1977), 52 m over the sea. `spot russet` in the travel menu, a P on the map.
- **Package** `levels/city/places/russet_point/`. `tools/clifftop/make_viewpoint.py` (shapes: `kit.py`) writes the two models, sidecar, paint, ground and people's places. `place.pkg` and `access.roads` are written by hand.
- **What is there**: 13 bays (two wide ones by the path), bicycle hoops, toilets, the coffee kiosk The Ledge with picnic tables, a stone terrace with three coin telescopes, benches, a drawn panorama and a photo frame, and a steel skywalk with a glass floor 7 m out past the lip. Nine small lamps (`lightin .. night`, an eighth of a street lamp or less).
- **The road** `russet_point/access`: 359 m, 6 m wide, off the power station's road at (1200, -2088), 4.5 % on average and 5.6 % at the steepest. Its plan is searched.
- **The ground**: four levels stepping down to the edge, in the sea cliffs' own rule (`engine/russet_point.h`, called by `sea_cliffs.h`), which ships as height tiles. Do not level it with a ground shape in `viewpoint.places`: that moves the land under the cliff, and the tiles' coarser copies then left a ridge 3 m high along the rail. Only the car park (inland, where the road ends) and the dip under the paving are shapes too. `world_sea_cliffs_delta` (`engine/terrain.h`) is what the tiles hold, nothing where a road lies. The road builder reads the cliffs too (`highway.cpp`, `kBuilderVersion` 8).
- **People** (`russet_point.nav`): the plane spotters' roles, a vendor and guests at the counter. All 672 slots were in use, so `npc::kMaxAgents` is 704 (protocol 77). `late` in a `.nav` adds a site's people after everybody else's, who keep their numbers.
- **After a change**, in this order: the Blender script (it writes `distant.mesh` too); `vibe_navbake levels/city/places/russet_point`; `vibe_roadbake`; `vibe_placeauthor sea_cliffs`; `vibe_roadbake --check` and `--junctions --strict`. The levels in `russet_point.h` and in the script go together.
- **Tests** `[russet]`: a rail without a gap round the terrace and skywalk, the bays, the road's grade and end, no turf through the paving.
- Commuters do not drive to this car park; its cars are parked scenery, and like all cars in a place's bays they can be taken ([vehicles](vehicles.md)).

## The sea lookout and Shoreside close up (2026-12-24)

- **The river jetty** (`levels/city/places/river_jetty/`, model `tools/river_jetty/make_river_jetty.py`): a small timber jetty with an open shelter where the station river meets the sea, a speedboat beside it (`src/engine/speedboat.h` kRiver).
- **The sea lookout** (`levels/city/places/sea_lookout/`, model `tools/lookout/make_sea_lookout.py`): a round timber deck on posts at the edge of the bluff, through a gap in the car park's hedge. Curved benches under two pergolas, a compass table, coin viewers, panels, picnic tables, planters, lights at night. It moves no ground. A new place changes the road network's signature: run `vibe_roadbake` after adding one, or the game searches the roads at every start.
- **Shoreside** (`tools/residential/roofs.py`, executed by `make_shoreside.py`): ridge tiles, roof windows, solar panels, vents, snow guards and dishes on the pitched roofs; gravel, parapets, cooling units, a stair head and panels on the flat ones. In the streets covers over the services, a post box, cabinets; in the car park arrows, wheel stops, a ticket machine, two charging posts and a finger post.
- **West Court** (`tools/sports/fittings.py`): shell seats, hung nets, benches with bags and bottles, officials' table, team rows, racks, a cable station, flags, bins, a fountain.

## Roadside billboards

[The Blender generator](../../tools/roadside_cafes/make_billboards.py) builds three independent place packages. [Poppy](../../levels/city/places/billboard_poppy/place.pkg) is by the western coast road, [Pine & Ember](../../levels/city/places/billboard_ember/place.pkg) is on the power station approach and [Tide Club](../../levels/city/places/billboard_tide/place.pkg) is south of the café on the south highway. Each side uses a different illustration from the existing [café sheet](../../levels/city/places/roadside.jpg), texture slot 54. The reverse side rotates through a half turn to keep its lettering readable. The lettering and artwork stay on the main model at both levels. The close stream adds lamp housings, brackets, collars and fasteners. At night, four spotlights on each face aim down at the artwork and fade out between 85 and 120 metres.

Each board has a single support with a buried concrete footing, a steel column, crossbeam and panel. The collision file is independent of model streaming. The ground keeps its existing grade. Recheck the post centres with `vibe_roadbake --at` after moving a site. Generate with Blender and run `vibe_roadbake` after changes to the place files. The [package tests](../../tests/test_package_levels.cpp) check the six different prints, their outward normals and the support boxes.

## Fuel station markings

The coast [station generator](../../tools/gasstation/make_gasstation.py) writes [forecourt.paint](../../levels/city/places/service_station/forecourt.paint) alongside the model. Parking lines, arrows, coloured bays, symbols and the stop bars share the asphalt height. Both edge lines sample the same curved ramp as the model. The projected paint follows the surface without adding triangles to the model. Wheel stops, gratings, filler caps and kerbs remain solid. After a geometry change regenerate the distant model with `vibe_placepack levels/city/places/service_station --far 600`.

[Bruna Fuel](../../tools/gasstation/make_bruna_fuel.py) draws its central hatching once for both lanes. The [paint tests](../../tests/test_paint_places.cpp) cover both manifests, duplicate stripes and the coast station's near and far models.

## Lake Bruna picnic groves

From Lake Bruna in Location, follow the shore about 80 m east to the first roofed shelter. Six [plots](../../levels/city/places/bruna_picnic/place.pkg) reuse three designs. The roofs, pergolas and open decks face the water. Each has a separate [clearing](../../levels/city/places/bruna_picnic/groves.places) so the gaps between them stay wooded. The [tree sampler](../../src/engine/bruna_trees.h) favours live trees on dry banks from 1.4 to 17 m above lake level while retaining slope, road and lava exclusions.

Rebuild the models and collision boxes with `blender -b --python tools/picnic/make_picnic.py`. Local +Z in the game points uphill to five steps. When moving a deck, update the plot transform and its clearing together. The [lake tests](../../tests/test_volcano.cpp) check dry ground, pile depth, tree and rock exclusion, and the bank at the foot of the stairs.

## The old shed (2026-12-24)

**The metal box** (2026-12-25). On the wooden chest in the corner stands a steel strongbox. Its rules are in `src/game/strongbox.h` (tests
`[strongbox]`), its parts and camera in `levels/city/code/strongbox.cpp`, its model in `tools/shed/make_box.py`. E opens it: the latch turns, the lid
goes up and the camera moves over it and looks down at what is inside; E again takes the pistol, walking or E steps back. Whether the
pistol has been taken is in the inventory (`game/inventory.h box_pistol`). `VIBE_TEST_BOX=<frame>[,<frame of the second Use>]` plays it.

Owner: "on my saved location add a small wooden building, it's in the middle of nowhere. a shed. a bit old". It stands alone
at (-2573, 987), on a hilltop west of the volcano, 10 m from where the owner had saved, with its open door toward that spot (half open, the leaf left 47 cm of the doorway and nobody could go in: `tests/test_rock_walk.cpp`).
One room of 4.2 x 3.2 m to walk into. The menu lists it as "The old cabin" (`home.travel`). It rests on field stones, so the
ground is not changed, and the heather round it stays (`tests/test_heath.cpp`).

**Made again the same day** (the owner: "further improve quality and lighting of the cabin. make it super detailed. also make
high quality objects inside ... no lighting inside. only in the night"):

| what | where |
|---|---|
| the building and what stands outside | `tools/shed/make_shed.py` -> `old_shed.mesh`, `old_shed.col` |
| furniture (bench, bunk, stove, table, chest, shelves, lantern) and small things (tools, tins, books, a wireless, a coat ...) | the same script and `cabin_things.py` -> `inside.mesh`: a stream of its own, read within 100 m, drawn within 45 m, the small things within 18 m |
| shapes: boards with bow and ragged ends, turned parts, hoses, cloth | `tools/shed/cabin_kit.py` |
| labels, newspaper, map, book spines, fish chart, blanket, sawn ends | `tools/shed/sheet.py` -> `sheet.png`, `sheet_n.png`; layers 4 and 5 of the equipment binding (21.3 MiB), after the sports centre's |
| old wood, wood indoors, rusted sheet, forged iron, cloth, enamel | `shaders/cabin_finish.glsl`, texture index -80 .. -86 |

Each piece carries a number in its uv (`own` in `cabin_kit.py`), so no two boards share a grain; a nailed board has an even
number and the shader stains the wood round its nails.

**Light** (2026-12-25, the owner: "make it just dark in the shed. add a small lantern which we can turn on with e"): the room has
no light of its own any more. Before, it had an own lantern at night and three lights that stood in for daylight; they threw no shadow, so they
also lit the ground under the floor, and they went out at a distance. Now the lantern on the beam is lit and put out by hand (E;
`levels/city/code/strongbox.cpp`): one light with shadows, reach 7 m, so floor and walls stop it. It fades out between 60 and 130 m.
`VIBE_TEST_LANTERN=<frame>` lights it. `tests/test_world_places.cpp` holds the file to "no lights".

`python tools/shed/sheet.py`, then `blender -b --python tools/shed/make_shed.py` rebuild it.

## The lake road (2026-12-23)

[lake.roads](../../levels/city/places/bruna_anglers/lake.roads) takes a dirt road 1.6 km from the first hairpin of the pass to the fishing club. A package's road may begin `from pass`: at a point of the volcano's route, without a junction record. After a change run `vibe_roadbake`, then `vibe_roadbake --check` and `--junctions --strict`.

## The launch office's furniture (2026-12-23)

[office_kit.py](../../tools/office/office_kit.py) models what stands in the pavilion: chairs, sofas, screens, keyboards, the kitchen. `make_office.py` runs it after its own simple helpers and its functions replace those of the same name. Seat heights, places, colliders and the order of the screens are fixed, because `office.nav` and the screens' pictures depend on them. `lump` is a rounded block with crowned sides, `tube` a bent bar, `lathe` a turned shape.

## Pier anglers

Two civilian anglers use the [club stations](../../levels/city/places/bruna_anglers/bruna_anglers.nav). The local world and server append them after the football teams. Both use the sports station behaviour, including interruption for conversation or danger. Their held rods disappear when the activity stops. The rods in the fixed rests and the canoe remain scenery.

The float and spinning techniques take 36 and 30 seconds. [Clock rates](../../src/npc/sports.h) keep both within the existing 240-tick record. [Fishing phases](../../src/npc/fishing.h) control the close-range HUD and the two-handed [pose](../../src/engine/vk_engine/people/sports_pose.h). The [rod and line](../../src/engine/vk_engine/people/fishing_rig.h) use the fitted palm, with a deck 1.2 m above normal lake level. These are animated catches. There is no fish population or inventory change.

Choose Bruna Fishing Club in Location, walk straight through the lodge and look at an angler within 8 m. The activity panel uses the current camera in both first and third person.

## Bruna Fishing Club

The [clubhouse](../../levels/city/places/bruna_anglers/place.pkg) stands on piles at the Lake Bruna travel point. The deck sits 1.2 m above the default water surface. The two open doorways align with five shore steps and the 14.5 m pier. The fixed rod rests and dry-stored canoe are scenery. The near level adds the tackle, signs, carved trout, lamps and club furniture. All levels share one collision file.

Run the [Blender generator](../../tools/fishing_club/make_club.py) from the root, then run `vibe_navbake levels/city/places/bruna_anglers` to bake the walkable surfaces and register the tiles. The editable scene goes to `build/trshot/BrunaFishingClub.blend`. If the footprint changes, update the reed clearance in `bruna_lake_plants.h` and refresh the road data with `vibe_roadbake`. The `bruna_lake` tests check the walk from the shore to the casting platform.

## The hospital lawn

The hospital and tower share a level terrace. Each package describes its part of the lawn in its own local coordinates. The north side follows the hospital kerb. Across the strip the tower plaza projects 1.7 m past the car park. Keep the two outlines in `tools/hospital/make_hospital.py` and `tools/tower/make_tower.py` in sync with their exported `.col` files.

On streamed ground outside the home tile, `lawn x0 z0 x1 z1` plants dense turf. Use `mown` for short grass that follows natural soil coverage. The near ground bake in `veg_stream.cpp` gives planted cells alpha 221 and clipped grass 222. Paving and road cuts take precedence. The marker texel at (2, 0) flags windows containing planted lawns so other windows can skip the lookup.

The terrain, stones and grass read the same cell without filtering. Planted turf keeps its green base beyond blade range and excludes dry mud, outcrops and loose stones. The usual weather and wheel marks still apply. When the mask arrives after the ground texture, `wv_nf_poll` requests a local redraw for newly covered plots. The `[tower]` tests sample the shared plot edge, both kerbs and the step at the plaza.

## Launch pad clearance

The launch button starts the ten-second countdown and the apron evacuation together. The red perimeter, tower and tank lamps flash once per second in daylight and at night. Their visible glow and the light on nearby surfaces follow the same pulse. The rate doubles at ignition. Normal lighting and foot traffic resume twelve seconds after liftoff.

The NPC world searches back from the four apron edges once per launch. The launch site's ground-level collision boxes leave lanes around the tanks, pipe supports and tower. Anyone on foot on the apron follows these routes with normal stride, turning and crowd avoidance. They turn to watch from the perimeter. The same order applies to arrivals, and a site that wakes while the alarm is active puts its people at the perimeter.

The launch waits at T−3 if a pedestrian is still within 32 m of the mount. The HUD explains the hold. The rocket owner sends the hold and release with the existing countdown event. The player retains control throughout.

## Roadside art

Run `blender -b --python tools/roadside_cafes/make_art.py` from the repository root
after rebuilding the base places. It writes one `craft.mesh` per stop, refreshes the
`craft` stream and `ra_` materials in each manifest, and writes separate collision
files at Bruna Fuel, the lookout and the beach. After changing those colliders run
`vibe_navbake levels/city/places/bruna_fuel levels/city/places/bruna_lookout levels/city/places/beach`
to rebuild the walking surfaces. The model scripts use metres,
Z up, with the front facing south. Each outer placement rotates the artwork and
solids into the existing package's frame.

The three cafés show the models with their interiors. The diner uses its fine
detail layer and the beach has its own detail layer. Caldera also draws at the
middle level because its roof and walls form part of the silhouette at Bruna Fuel.
Its boxes stay west of the pumps. The lookout display stands between the benches,
leaving the central panorama and telescopes clear.

The sixteen original Higgsfield illustrations in `levels/city/places/roadside.jpg` occupy
a 4 by 4 sheet in reading order. Each 512 px cell has a 500 px image with six
pixels of edge padding on all sides. Their material uses albedo slot 54 with
unscaled UVs. The independent normal slot at that index belongs to clothing.

| Cells | Subject | Place |
| --- | --- | --- |
| 0–2 | Glazed doughnut, scooter, poppy pattern | Poppy |
| 3–5 | Stag, watchtower, pine and hops | Pine & Ember |
| 6–8 | Octopus, flying fish, sardine tiles | Tide Club |
| 9–12 | Eruption, salamander, volcano section, lava mosaic | Caldera |
| 11, 13 | Volcano section and summit hikers | Bruna lookout |
| 14 | Pouring coffee | Service station diner |
| 15 | Windsurfers | Tideline |

## West Court Sports Centre

`levels/city/places/sports` occupies the west side of the hotel terrace. The 160 by 144 m deck
meets the hotel at x=1686. The Location menu drops the player on the east approach, facing
the public entrance. Reception connects to the basketball arena and the cardio and strength
rooms. The outdoor paths serve three tennis courts, two football pitches and a 60 m straight.
`sports.nav` supplies athletes, visitors and a receptionist to the local game and the server level.

Run `tools/sports/surfaces.py` with NumPy to regenerate the two 2048 by 1024 maps. Material
slots -68 to -70 select turf, acrylic and maple. The maps share the equipment texture binding
and add 21.3 MiB including mipmaps. Each cell has a 32-pixel wrapped margin. The shader
limits the filter footprint and fades to the average surface as the weave becomes subpixel.

Run `tools/sports/make_club.py` in the headless modeller to regenerate the meshes and
`club.col`, then run `build/vibe_navbake.exe levels/city/places/sports`. World coordinates use
east, up and south. The generator uses east, north and up. The far mesh has 600 triangles.
The main structure appears within 740 m and equipment, fine nets and trim within 205 m.
Collision stays active across those transitions.

The package uses `lightin … spot … night reach 60` for the main pitch. Night spotlights
accept a positive range of up to 96 m and scale the attenuation with that range. The default
stays at 12 m. The smaller pitch uses 42 m and tennis uses 30 m. Aim each cone inward
and place the source just beyond the fixture so its own housing cannot block it.

## West Court athletes

The sports site wakes seven gym members and three pairs of tennis players. Keep the three
treadmill spots at belt height, the two curl and two squat spots on the strength room floor
and each pair of tennis spots at opposite baselines. Their yaw selects the end of the court.
The positions in `sports.nav` are relative to the centre of the sports site.

`src/npc/sports.h` shares a 12-second clock between the players and the ball.
The first court alternates drives, topspin, two-handed backhands and slices.
The second runs a serve drill. The server catches the last return, sets up and
tosses the same ball for the next serve. On the third court the far player
steps forward to volley or retreats to smash a lob. The net drill fits ten
contacts into the time the first court takes for eight. Use `interval(style)`
for the spacing. The two flight arcs meet at a bounce unless the player
intercepts the ball in the air.

Somebody frightened off the courts (a shot, a gun near him: `npc/unease.h`) runs over the site's
navmesh and comes back the same way, through the gate at the net (`npc_people.cpp` step_person,
`npc_crowd.cpp` crowd_flee `by_mesh`). Before 2026-12-28 both went in a straight line through the
fence. `VIBE_NO_UNEASE=1` keeps the players at it when a test camera stands beside them: the test
player carries a gun.

Players split-step on the opponent's hit and plant before their own. Since 2026-12-25 each
of the six is a clip of its own, 12 s long ([how they are made](../animation/actions.md)). The
way they run, the places where the strings meet the ball and the server's hand under it are
written from those clips into `npc/tennis_paths.inl`, so body, ball and network position agree. The feet
and the network position sample the same path from `root`. Interrupting one player
pauses that pair. Both resume when back in position. Multiplayer clients recover
the drill from the station in the aim field and the clock in the idle action timer.

`people/sports_pose.h` solves gym members, footballers and anglers against their own skeleton. The hands position the
dumbbells, and the feet follow the treadmill belt. `people/tennis_pose.h` puts the tennis clips on
the wearer: shoes and strings where the clip has them whatever the size, the racket in the fist, the
free hand on it where the clip has it there, the eyes on the ball. A short arm leans into the ball. The renderer shares
one equipment mesh and draws one moving ball per active court. Run `--tests=sports,anim`
to check placement, interruptions, multiplayer timing, ball flight and racket contact.

The `gym` and `tennis` rows in `assets/people_mh/wear.txt` select sports tops, shorts
or gym leggings, and closed athletic shoes. The third dye controls the trim. Keep
the same outfit when a rally pauses by sending `court_rest` for both partners.
Gym members use `resting`. Both values fit the existing five-bit style field.
When the detailed wardrobe is unavailable, all six base builds use the `shorts`
outfit with a T-shirt and trainers. The character exporters fit the two men's
shirt hems to their waistbands and produce the base outfits at three detail levels.
Run `--tests=sports,mhpeople` to check the wardrobe and the paused player states.

## West Court football

The main pitch hosts two teams of eleven in a 4-3-3. Five players per side
use a diamond on the training pitch. The `football` and `futsal` spots in
`sports.nav` mark the centres of the two pitches. The smaller pitch runs
east to west. Keep spare balls, cones and hurdles beyond the touchlines in
`tools/sports/sidelines.py`. Rebuild them with Blender and `make_club.py`.

`src/npc/football.cpp` advances each awake match twice per NPC tick. A single
presser closes down the ball while others cover runs in their zones. Carriers
compare passing lanes, lead runners and aim away from the goalkeeper. The
goalkeeper tracks the projected crossing, dives and clears over the press.
After a goal the other side restarts at centre. Matches are continuous NPC
games with simplified restarts. The physical clock on the stand is scenery.

Styles 30 and 31 select the pitch. The seat bits choose red, blue, gold or
green kit for an athlete on foot. Each active player reports the shared ball
in the aim field and the action and phase in the idle timer. The renderer
draws one ball per match and blends poses before solving the limbs. A player
who stops to talk keeps their kit. The host handoff includes possession,
flight, score, player movement and the random sequence.

Protocol 71 moves the first commuter to slot 672. Both peers need this
layout. The teams come after the existing island residents. Older town
files keep their histories. Only temporary stays whose slot no longer
matches their resident expire on load. Run `--tests=sports` for the matches,
rosters, legacy saves and handoff, and the animation suite for the rig.

### West Court turf and match sounds

The sports complex sits on a raised deck. Its normal terrain exclusion keeps
vegetation out of the courts. The near lawn pass in `plant_gpu.cpp` sends the
sports package origin to `tuft_place.comp` when the camera is within 145 m.
It places blades only on the two rectangles defined by `tools/sports/make_club.py`.
The turf mesh keeps its 32 roots. `tuft_cd.glsl` cuts the stems to a few
centimetres, leans them in the mowing direction and clears the white lines
in both the colour and shadow passes. The blades fade by 22 m. The sports
material in `gse_kit.glsl` carries the alternating nap and wear around each
spot and goal at distance and when GPU turf is disabled.

The 58 mono 48 kHz WAVs in `assets/sounds/football` were generated with
Higgsfield. Files 00–31 cover shots, passes, dribbles, traps, turf bounces,
gloves, nets and running studs. Files 32–41 cover group reactions and
touchline ambience. Files 42–57 are player calls and exertion.

`football_audio.h` reads the same action phase and ball position as the
renderer. It emits one kick per contact, regardless of how many players
report the ball. Both pitches share a pause between calls and a 14-second
wait before repeating a line. Each field has its own ambience source while
players are active. Run `--tests=sports` for the bank and both simulated
matches. Use `VIBE_LOG_WORLD_SOUND=0.25` beside the centre circle to
inspect the sources during play.

### Tennis sound

The three practice courts use the ball and player clocks from `npc/sports.h`.
`engine/tennis_audio.h` reads one clock per active pair. The service drill
ends with a catch and holds the ball until the next serve. Volleys and
smashes intercept the ball before it bounces. When a pair rests or leaves,
the sound cursor resets. Joining mid-rally skips contacts that already passed.

`assets/sounds/tennis` holds 36 mono 48 kHz WAVs. Files 00–15 cover racquet
contacts, 16–22 cover bounces, 23–28 cover braking footwork, 29 is a catch
and 30–35 are player exertions. The first two courts use hard-court bounces
and shoe squeaks. The net drill on red clay uses softer bounces and slides.
The audio engine places each effect at the contact, with distance filtering
and propagation delay. Run `--tests=sports` for rally playback and asset checks.

## Gannet Rock

The island is 2 km due east of the launch pad, centred at (3500, 22.2, 830). Enter from the west
between the two harbour lights or choose **Gannet Rock** in the Location menu to arrive on the quay.
The steps on its north side lead up to the lighthouse. Two fishing vessels ride the swell beside the piers.

The stairs east of the quay lead to the General's villa. Passing the warning signs and crossing the
lower checkpoint or entering the walled estate from another direction sets a minimum of three wanted
stars. The docks and lighthouse stay public. The approach follows the slope in
`src/engine/restricted_areas.h`. Keep that height check aligned with the two residence stamps.

`gannet.nav` places eleven soldiers at the docks, checkpoint, upper gate, courtyard and rear wall.
Each `spot sentry` makes one armed guard with a permanent post. The NPC world activates the site
near a player and the wanted system controls the soldiers in combat. The server loads the same
posts from `levels/city/world/home.server.level`. The current capacity of 704 agents leaves slots for
the other sites, hikers and airport passengers. Both peers must agree on the first commuter's ID.

`levels/city/places/gannet/gannet.places` raises the headlands, grades the lighthouse path and cuts
the approach through the seabed. The channel stamp keeps the waterway clear between the piers.
Run `blender -b -t 4 --python tools/gannet/make_gannet.py` from the repository root to regenerate
the distant silhouette, the island, the close details and their shared collision file.
The generator loads `tools/gannet/house.py` for the house and its rooms, and `residence.py` for the court, walls and towers.
Keep the quay, lighthouse and steps aligned with the terrain stamps when changing either file.

### Gannet Rock's boats

Two speedboats lie inside the piers (`src/engine/speedboat.h` kBerth; tools/harbor/README.md "The speedboats"), to be
driven like Port Shoreside's three. Until 2026-12-23 a trawler and a launch lay there on simulated lines. That solver
(`src/engine/gannet_boats.h`: buoyancy at eight points a boat, lines of twelve segments, decks one walks on) still
carries Port Shoreside's yachts and its container ship. Run `--tests=gannet,boat` after changing either.

### The house (2026-12-24)

Started over after the owner's "the house of the general is not nice, make it different: modern materials, realistic interior and
rooms". [`house.py`](../../tools/gannet/house.py): a ground floor of board-marked concrete and glass, a box of charred timber pushed
out over its front, a roof terrace and the helipad on the roof. Rooms have a normal height (3.1 m), and every room seen
through the glass is modelled and can be entered; no window uses the `rooms` shader except on the distant model.

| floor | rooms |
|---|---|
| ground | hall with the oak stairs, living room, kitchen and dining table behind the two-sided fire, study with the library wall, briefing room |
| upper | landing, bedroom, dressing room, bathroom, guest room, gym, roof terrace |

- `house_shell()` (walls, floors, stairs, glass) is in the streams `far` and `main`; `house_rooms()` (furniture) is in `trim`.
- `partition()` and `window()` take the openings and write the collision boxes with the walls.
- `down()` is a room's lamp: a cone from the ceiling and a weak `wash` back up. An all-round lamp under a ceiling burns a white spot in it.
- The perimeter, gate, towers and court are still `residence.py`. Guards' posts, routes and the restricted area did not move.

### Island geology

**2026-12-24** (the owner: "rocks at the general's island are too cartoony, much better"). The island has no rock model of its own
any more: it is made by the same three systems as every other cliff of the world, so it has their scans, their lighting, their
levels of detail and their collision.

1. **The ground** (`gannet.places`): ledges, shelf, spine, summit, tor, south hump and lighthouse head, each a few overlapping
   `rect`s with a `rough` edge and a blend of 11 to 14 m. Straight edges on purpose: a flat wall of rock fits on a flat face; on the
   discs it had first the walls were refused ("buried") and the island was a round cake with bare gaps. A steeper blend is refused too.
2. **The cliff walls** (`nature/rock_cliffs.cpp`): cover whatever is steeper than 55 degrees. `clear rocks` is set only on what is built.
3. **`place_gannet`** (`nature/rock_formations.cpp`): skerries, blocks in the surf, armour stones on the moles, and rock breaking
   through at the brows and on the gentler slopes. Each piece reaches down to the lowest ground under it. `VIBE_NO_GANNET_ROCKS=1`: without.

After a change of the ground: `build/vibe_roadbake.exe` (the roads' bake checks the whole level's ground) and the print in
`tests/test_world_places.cpp`. `[.gannet_ground]` writes the ground as a table (`tools/gannet/ground.txt`) for a quick relief picture.
`tools/gannet/strata.py` and `geology.py`, the jointed columns of 2026-12-23, are not used by the generator now.

The `bedrock` option on a slot 7 package material projects the landscape rock scan in world
space. The colour and displacement passes use the same fixed scale (normal index `-13`).
The mesh supplies the large fractures. Blender traces short rays against the neighbouring
rocks, storing occlusion in U and signed curvature in V. Use zero for both on plain stone
without a bake. The shader adds mineral layers, surface grain and weathering at the waterline.
Leave the option off dressed stone like the quay and stair treads.

## Westvale Recycling

Take the signed junction near (-1010, 1784) on the southwestern ring road or choose Westvale Recycling in
travel. The access road enters the south gate at (-930, 59, 1440). The weighbridge leads to the public
sorting bays on the right and the recovery hall on the left. The ramp behind the sorting drum climbs to the
landfill. The compactor and loader are scenery. Workers use the paths along the front of the hall.

Run `blender -b --python-exit-code 1 --python tools/recycling/make_recycling.py` from the repository root.
It writes the distant silhouette, the yard and its close details plus the collision and lighting records
in `levels/city/places/recycling`. Rebuild the navigation tiles with `build/vibe_navbake.exe levels/city/places/recycling`.
For a change to the terrace or access road, run `build/vibe_roadbake.exe --junctions --strict` and rebuild
the network with `build/vibe_roadbake.exe`. Check it with `build/vibe_roadbake.exe --check`.

## Westvale Auto Salvage

Follow signs for Westvale Recycling off the southwestern ring road. Turn right through the striped
gate at (-931, 57, 1480), about 40 m before the dump. The brown lifting magnet on the map marks the
wrecking yard. The crane, parts counter and stacked cars are scenery.

The recovery trucks from the road works depot collect NPC wrecks reported near their road network.
They pass the entrance on `recycling/access`, reverse onto the apron, then roll the wreck off the bed
into one of the two covered lanes. Each truck reserves a lane and checks again on arrival. If both
are occupied the truck can take its load back to the depot. At Westvale the wreck is retired when it
reaches the press. It consumes no driveable car slot. The existing distant cleanup still applies to
wrecks out of sight of every player. Player vehicles remain recoverable at the tow yard by the depot.

`src/engine/salvage_yard.h` defines the driveway and receiving lanes relative to the place origin.
The host supplies the free lanes in `levels/city/code/tow_yard.cpp`. Levels without
Westvale or its road retain the original tow yard behaviour. The `[salvage]` tests exercise the
shipped geometry and simulate a pickup on the south highway with a lane occupied while in transit.

Rebuild the models and collision data in `levels/city/places/westvale_salvage` with
`blender -b --python-exit-code 1 --python tools/salvage/make_salvage.py`. Changes to the terrace
also require a road bake as described under Westvale Recycling.

## Gull's Eye rifle range

The access road enters the car park from the north at (532, 61, 1892). Fourteen bays flank the driveway.
A crossing leads to the covered firing line and the coffee bar. A solid wall separates the café from the
lanes. The counter, eight chairs and three shooting positions use the site's daytime visitor schedule.

The firing line is one metre south of the package origin (532, 61, 1918). From left to right as seen
by visitors, the lanes are numbered 01 through 06. The posted distances start at the line. The visitors
leave the 10, 25 and 100 metre lanes free. The cut for the lanes ends five metres beyond the 100 metre
card, where the natural hill forms the backstop. The parking apron alone has a driving pad.

The `no_walk minX minZ maxX maxZ` rectangle in [gallery.nav](../../levels/city/places/gallery/gallery.nav)
covers the target field from the benches to just behind the backstop. Coordinates are local to the
package. The NPC world adds its origin when loading the site and keeps the rectangle active overnight.
Hikers cannot spawn there. Hikers and fleeing pedestrians check the full length of their next heading
and turn along the boundary. A final check after crowd and vehicle avoidance catches sideways pushes.
The marked shooting positions, clubhouse and car park remain accessible. The `[npc][gallery]` tests
exercise an approach from the clubhouse side, a disturbance during opening hours and a night spawn.

The Blender generator and impact code read the same [lane table](../../src/engine/gallery_lanes.inc).
Each row gives local X, distance to the card and distance to the steel plate in metres. The plates
stand 1.18 m east of each lane centre. [Range target damage](#range-target-damage) follows
each moving panel. From 09:00 to 18:00 visitors fire in staggered sets of two to four shots.
All lanes rest together for at least 24 seconds of each minute of practice. A person in the
target field stops the clock for every lane. The field must stay clear for five seconds before
anyone starts raising a rifle. [The session clock](../../src/npc/gallery.h) drives both the
rifle poses and sounds, keeping the shot count unchanged throughout the interruption.

Regenerate the package from the repository root with `blender -b --python tools/gallery/make_gallery.py`,
then `vibe_placepack levels/city/places/gallery --far 560` and `vibe_navbake levels/city/places/gallery`.
The tracked far mesh omits close details such as sandbag seams and table settings. Regenerate
`home.roadnet` with `vibe_roadbake` after changing the footprint in `gallery.places`. The
`[places][gallery]` tests check the physical sightlines and hit materials against the lane table.

### Range target damage

[The exporter](../../tools/gallery/make_gallery.py) numbers the card and steel plate in lane
table order. Each `face_N` contains the material layers of a single panel. The plate's
`sling_N` holds the hangers. The tagged rest boxes in `gallery.col` remain available to
the bake and the sightline tests. The runtime skips those boxes to keep an empty frame clear.

[The projectile sweep](../../src/engine/gallery_damage.h) tests the moving face in its rest
coordinates. A round can pass down an existing bore when it clears both ends. The two
mountings can break independently. The panel swings around the remaining fixing, then
passes to a [temporary Jolt body](../../src/engine/gallery_drop.h) when the second gives way.
The panel keeps its resting transform after that body sleeps. The supports, bench tops and
retaining timbers use ordinary world decals and the corresponding impact sound.

[The damage mesh](../../src/engine/gallery_damage_mesh.h) cuts the print, paper and
backing separately and builds torn edges and a lined bore. A metal hit cuts paint and
recesses the face, leaving the opposite surface intact. The game retains the latest
64 distinct marks per panel in memory across streaming. The package renderer batches
geometry changes once per frame. Motion alone updates transforms. The `[gallery]` tests
trace the exported layers and check the detached pose. `VIBE_LOG_BOLT=1` logs the
target index, contact position, mark count and broken mounting bits.

### Range equipment

The counter behind lane 01 faces arrivals. From the aisle, look at the MR-7, the service pistol
or its label and press Use (default E) to equip the displayed gun with a full magazine.
Both the prompt and Use measure reach from the player (2.6 m to the pad) and aim from the camera.
Between guns, the nearer occupied pad wins. The range and station each issue their own
guns. The solo checkpoint remembers empty stands independently. Arrest and death restock both sites.

[The Blender kit](../../tools/gallery/line_kit.py) builds the worktop, drawers, rack, sign and lamp.
The game draws the two gun models and their pads at [the counter coordinates](../../src/engine/gallery_weapons.h).
Keep these together if moving the counter. Three bays have tripod scopes and the other three have
brass trays. The small fittings, hearing protectors and target chains use distance groups.

## Airfield departure hall

[The hall exporter](../../tools/airfield/departure_hall.py) runs inside [make_airfield.py](../../tools/airfield/make_airfield.py). The shared apron entrance occupies local X 150–172, Y 41–63. The corridor walls, low ceiling and roof slab all stop at `HALL_END`. The two sides of the timber ceiling follow `wing_soffit` and leave the central skylight clear. The apron doors slide open on the Y axis at X 150.18, Y 51.5. Keep the centre path clear all the way to Operations.

The two rows at Y 44 and 47 each reserve four seats for the regional flight. They have collision geometry and stay out of the ambient seating pool. Match the first cushion at X 161.2, spacing 0.86 m and height 0.50 m above the floor to `Regional::pickup`. The opposite bank has seats for waiting visitors and pilots. The airfield tests in `tests/test_taxi.cpp` check overhead clearance, seating and both passenger routes against the exported collision boxes.

After layout changes, run `blender -b --python tools/airfield/make_airfield.py`, `vibe_navbake levels/city/places/airfield` and `vibe_placepack levels/city/places/airfield --far 3300`. Use `VIBE_TEST_REGIONAL=45` for the waiting area and `VIBE_TEST_REGIONAL=88` for the overlap between groups.

## GH-08 regional jet

Run `blender -b --python tools/airfield/make_regional.py` from the repository root to regenerate `levels/city/airfield/regional.mesh`. Blender +Y is the nose, +X is the boarding side and +Z is up. The exporter maps these axes to the game’s −Z, +X and +Y.

Each pane replaces a section of the outer skin. Its rim, seal, glass and interior return use the same curved surface. Keep the `jet_g_glass_t` group separate so the renderer can tint the glazing and show the seats and shades behind it. The airfield tests probe each pane and the solid panels between them.

`airfield_jet_instances` draws the fixed `jet_` groups, the `leg_` groups for deployed gear and either the `air_` stairs or the `cls_` door. The threshold is 1.45 m above the apron, 5 m forward of the model origin, matching the passenger path in `npc::Regional::rider`.

The parked jet contributes its nine stair treads, handrails, deck, seat rows, galley and bulkheads to the player's static collision list each tick. Walk up the stairs and into the aisle. [Regional](../../src/npc/regional.h) waits while a visitor is aboard. Press Use to join the flight, or press again at the gate to resume exploring. The boarding timer follows the scheduled passenger transfer. Runway traffic and vehicles on the connector can still delay departure.

The local passenger walks along the aisle in the aircraft's moving frame. The camera, passenger and five cabin lamps follow the jet through taxi and climb. The passenger has clearance for the runway. Press Use again once the jump prompt appears to exit at the side door with the jet's velocity. The [parachute](gameplay.md#player-parachute) becomes available during the fall. The end of the flight releases a remaining passenger before the model disappears. The regional service currently runs in solo and host sessions. Network clients receive the taxi fleet only.

Each service alternates two groups of four persistent NPCs. Each group uses its own row in the departure hall. The arriving group can sit down while the outbound group waits for the shuttle. Each traveler walks through the door and along the aisle, then uses the sit or stand clip aimed at the cushion. The occupied seats follow the aircraft through taxi and takeoff. The squad drills on the north edge of the apron.

The [airfield tests](../../tests/test_taxi.cpp) check the actual walk up and down the stairs, probe the boarding aperture, and track spacing, seat assignments and animation targets during the turnaround.

### GH-08 engine sound

[RegionalPower](../../src/engine/regional_sound.h) estimates fan speed (N1) from the passenger service phase, position, acceleration and heading change. The route sets the runway speed field only during parts of the trip. The sound follows measured motion through the turns and settles to idle during a hold. The auxiliary power unit runs at the gate. The right engine starts first during pushback. Landing adds a short reverse-thrust sound as speed drops.

[The aircraft mixer](../../src/engine/vk_engine/vehicles/pilot.cpp) places one stream at each nacelle. Each fan has 23 blades to match the model. The mixer passes fan speed and the bearing to the listener to the audio thread, with world attenuation, Doppler and obstruction outside. Stream slots are released beyond earshot while the spool state continues to advance.

To hear a departure, start near (1316, 67, -460) with `VIBE_TEST_REGIONAL=203` and `VIBE_TAXI_PLANES=0`. Keep the player outside the connector clearance. `VIBE_LOG_PILOT=1` prints speed, N1, RPM, range and output level for each engine. `VIBE_AUDIO_RECORD` captures the mix.

## Tower and hotel

Guests before the hotel's doors and in its lobby dress for it (2026-12-22): context `kCtxHotel` in `assets/people_mh/wear.txt`, the
places in `hotel_cast.h`; the outfits are in `characters.md` "Holiday and evening clothes".

The ground floor north wing contains Solstice, built by `tools/tower/restaurant.py`. Its entrance is to the right of arriving guests. The `dining` zone includes the lobby seating. The navigation tests cover the entrance, bar, lounge and stage stairs.

The main hotel parking slab carries the painted bay grid and gate labels in `parking.png`. Both tower meshes offset its top UVs by 512 tiles. The texture loader packs inverse paint coverage into the alpha of the asphalt in slot 38. Keep the three-metre material repeat in sync with `tools/tower/parking.py` and `shaders/cube.frag`. Taxi markings on the separate forecourt remain independent.

tools/tower/make_tower.py builds the tower with the furnished floor in floor33.py and the close-up furniture, laptop and art in suite.py and the drive and canopy in hotel.py. Keep the through lane, passenger door, porter stations and entrance free when placing props. Regenerate the collision, mesh and package together and run `vibe_navbake.exe levels/city/places/tower` after layout changes.

### Vibe Tower lobby

The ground floor has a separate `lobby.mesh` for the Mount Bruna relief, chandelier drops, lift signs and lounge fittings. The tower package loads it after the main building near the podium. The `reception` detail draws it within 70 metres and hides it beyond 88 metres. The room lights and furniture colliders live in `lobby.col`, so the lounge table and luggage cart stay solid when the detail is hidden.

Since 22 December 2026 the same file carries the room's finishes and furniture, from `tools/tower/lobby_room.py`: a laid marble floor with green borders, the coffered ceiling with its coves and downlights, stone and walnut on the core's wall, clad columns, the desk's stone front, upholstered seating on a rug, two paintings, a grand piano and curtains. They stand a little in front of the plain shell in `tower.mesh`, which is what one sees from afar. Every slab takes its own cut of the stone picture, so the floor does not repeat. The pictures are `levels/city/places/tower/tex` (texture slots 67 to 71, `kTexTower`), made by `tools/tower/make_lobby_tex.py` from source pictures that are not in the repository.

Keep lift A and B visible from reception and leave the resident route to B clear. The tower tests check the anchors against both collision files, walk from the desk to each lift and check the paths past the luggage cart to the south lounge and Winter Garden.

To rebuild just the lobby from `tools/tower/lobby.py`, run these commands from the repository root. Rebake the walking surface whenever furniture colliders move.

```powershell
blender -b -t 4 --python-exit-code 1 --python tools/tower/make_tower.py -- --lobby-only
build/vibe_navbake.exe levels/city/places/tower
bash tools/dev/bld.sh --tests=tower
```

### Apartment 3304

**The corner salon (25 December 2026).** The flat now has the tower's north-east corner as well: a room of about 12 by 11 m whose glass turns from north to east, over the open sea. The two rooms meet in an opening along the window (`SAL_OPEN`, 7.95 m north of the flat's south wall; 3.0 m high, lined in walnut). Everything is in `tools/tower/salon.py`:

- `salon_shell()` makes walls, floor, ceiling, sill and colliders. They are in `tower.mesh` and `tower.col`, because the glass shows them from outside. `APT_BAYS` (`tower_inside.py`) names the bays with real glass, now 9 to 21.
- `build_salon()` makes what stands in it: `salon.mesh` and `salon.col`, a stream of its own (`stream salon`, `detail corner` in `place.pkg`, zone `salon`, 70 m). 157,000 triangles; the limit is 260,000. `make_tower.py -- --salon-only` rebuilds only this file, in four seconds.
- **The evidence wall** hangs on the south wall: cork in a steel frame, photographs, papers, the island's map, notes, pins and red thread. All its pictures and the framed art are one sheet, texture slot 88 (`kTexCase`, `tex/case.jpg`), made by `tools/tower/make_case_tex.py` from pictures of the game (`tools/tower/case_src`). `case_cells.json` says where each picture lies. A thread runs from pin to pin by name; a place on the map gets a pin through `_marks`.
- Real names of people, firms or other games do not belong on the wall.
- **Light.** By day the sky lamps at the glass, two weak spots on the evidence wall and the lines of light in the shelves; every other lamp is `night`.

The same day, for both rooms: the oak floor is laid in herringbone (`herringbone()`, one origin, so the pattern runs through the opening); on floor 33 the facade's fins are 10 cm deep instead of 45 and the sunshade blades are left out, because from the room they stood before the view as black slabs; each bay has two panes instead of three; the ceiling and walls have more daylight of their own and the sky lamps less. **A room behind a window wall is not a dark room:** while the eye is in a zone that has a `sky cast` lamp, by day, the exposure's indoor darkening is off (`PostFxState::day_room`, set in `package_stream.cpp`, used in `post_fx.cpp`).


The player's flat on floor 33 is built by `apartment_floor()` in `tools/tower/tower_inside.py`. Joinery, floor and rugs are in `floor33.py`, the furniture and decor in `apt_furniture.py`, the kitchen's small things, the laptop and the night stands in `suite.py`, and the bathroom in `bath33.py`. Positions are written as `P(ax, ay, z)`: metres east of the flat's west wall, north of its south wall and above the finished floor. The older dated notes further down describe the flat as it was before 21 December 2026.

**Layout.** The zones are unchanged: kitchen in the south-west, living area in the west, dining in the middle, desk at the glass, bed at the east wall, bathroom in the south-east corner with the wardrobe on its north wall. No anchor moved. Keep these areas free of colliders and tall objects:

- The entrance and the walk north from it: ax 3.9 to 5.7 from the door to ay 3.4, and ax 4.4 to 5.4 up to ay 5.2. The entry mat lies here and has no collider.
- The window walk: ax 7.4 to 8.6 from ay 2.7 to the glass, and the fourth bay of the glass.
- Nothing taller than 1.3 m between ax 6.8 and 8.9, ay 0.5 and 3.0. The story's camera looks across it. The console on the bathroom block (ax 8.7 to 9.0, ay 0.46 to 1.46) is 0.8 m high and its vase ends at 1.25 m.

**Bathroom.** A real room, 3.2 by 2.8 m with a 2.60 m ceiling, replaces the closed box. Its door is the door kit's flush leaf in dark veneer (`flush_v`, since 22 December 2026), declared in `tower.doors` with flags 0, so the Use key opens it. It hangs in a casing with a shadow gap, which `bath33.py` draws: a slim liner in the walls' greige (`g_a_trim`) and a black recess of 12 mm between liner and leaf; the kit's own frame is not used. `BATH_DOOR` at the top of `bath33.py` names the design and the paint; `('flush', '#b1aa9e')` gives a painted leaf in the wall's colour instead (picture `room_R2_doortrial_painted.png`). It is hinged at the north jamb, swings into the bathroom and parks along the north wall, so it never sweeps the main room. Inside are a walk-in shower with one fixed glass pane, a rain head and a stone bench, a floating vanity with a countertop basin and a mirror, a wall-hung toilet on a tiled ledge, a towel ladder and a laundry basket (a collider). The pane has a slim black channel all round and a faint grey tint (`g_b_glass`). The mirror is `g_b_mirror`, with a lit band let into each side. Since 22 December 2026 it is the finish -8, a silvered mirror, and shows a sharp image of the room and of the player; see "Mirror, doors and leftovers" below. A flush line of light runs along the ceiling over the green wall. The pane is ordinary glass and breaks like any other pane in the game. The doorway is too narrow for the navigation baker's walker, so no NPC goes in and no anchor lies inside.

**Kitchen.** Remade on 21 December 2026 in the finishing round. The carcasses are near-black (`g_a_steel`). Base units have flat handle-less fronts in the dark veneer under a black finger groove that runs below the worktop. Wall units are greige lacquer (`g_a_lacq`) up to 2.50 m. The fridge is a tall unit behind two lacquered doors with slim black pulls. The island has the worktop's stone on a black body with veneer slats, and black steel stools. Shelf brackets, pegs and trims are black steel; brass is left only on the bedside lamps. The pieces are spread over three files: the carcasses, tops, sink and fridge are in `tower_inside.py`, the fronts, stools, shelves and coffee machine in `floor33.py` (`furnish`), and the tap, bottles, tumblers and extractor in `suite.py` (`suite_details`).

**Floor, walls and ceiling.** The floor is wide oak planks that run toward the glass, each with a small bevel, in three close tones (`g_a_plank`, `g_a_plank2`, `g_a_plank3`). The ceiling has its own material, `g_a_ceil`. A plaster soffit runs along the south wall and carries a line of light. A plaster pelmet along the glass hides the heads of the curtains. Three flush panels of the dark veneer with 5 mm shadow gaps cover the wall east of the entrance; each takes the veneer from another place of the sheet so the grain does not repeat. The entrance casing is the same veneer. One skirting profile runs along the painted walls. The south wall's paint is drawn 4 mm proud of the hall wall's back face: the two lay in one plane up to the hall's ceiling (2.78 m) and left a tone step along the wall. The slatted walls behind the television and the bed are plain quads of dark veneer on a black backing, like an acoustic panel.

**Furniture and decor.** `apt_furniture.py` builds every piece in a frame of its own (`Fr`: a position and a turn), so a chair can stand at any angle. It has a small set of modelling helpers; use them for new pieces instead of plain boxes:

| helper | makes |
|---|---|
| `rbx` | a box with all edges rounded, with true normals |
| `lat` | a turned piece from a profile (table tops, lamp domes, vases, pots) |
| `tub` | a bent rod through points (legs, lamp arms, stems) |
| `cage`, `softbox` | upholstery: a cage of rings under a subdivision, with swelling faces, a leaning top or a domed top |
| `shellpad` | a surface with a thickness that rolls off at its border (chair shells, seat pads, towels) |
| `sheet`, `drape`, `pillow`, `leafblade` | cloth, bedding, cushions and leaves from a height function, with their own smooth normals |

The pieces: a boucle sofa with a chaise and cushions; a veneer lounge chair with leather pads on a swivel foot; two round low tables with magazines, a mug and a vase; a wall-hung sideboard with reeded fronts under the screen; a round dining table with two upholstered chairs and a dome pendant; a desk on steel sled frames with a task lamp and headphones; a platform bed with one upholstered headboard as wide as the bed and its two night stands (4.35 to 7.65 m, twelve even channels pressed into one board), a draped duvet, pillows and a throw; a wardrobe with three lacquered doors with bar pulls, a filler panel to the ceiling and an open bay of clothes; an entry bench with a jacket and a bag on the pegs; a steel shelf unit with books, vases, boxes and a trailing plant; two large plants and three small ones; a slim console with a vase, books and a bowl under a wide coastal print on the bathroom block; six framed prints in all (three over the bed, one on the east wall, the wide one, a small one on the shelf: landscapes and abstract shapes, no people); books, a small plant, a candle and a vase on the window sill, clear of the desk and of the fourth bay; an arc lamp over the sofa and three pendants over the island; linen curtains and sheers. Books, magazines and bottles carry no lettering.

Fabric on texture slot 29 is dark: a tint near 1.6 reads as white linen, 1.3 as ivory, 0.7 as mid grey. The oak on slot 26 is orange: the floor's tint is strongly blue (`0.60 0.68 1.05`) to bring it to a natural oak.

The script prints the triangles each piece added (`APT FURNITURE`) and the total of the set (`APT`). `make_tower.py` stops above 180,000. The set now has 173,200 triangles.

Colliders changed with the furniture, so rebake the navmesh after any move. The sofa, lounge chair, low tables, sideboard, dining table, desk, bed, night stands, wardrobe, entry bench, shelf unit, console, arc lamp foot, the two large plants and the bathroom's laundry basket have boxes; chairs at the table and the desk do not.

**Lighting.** Every real lamp in the flat is a spot that makes a pool of light. The room's own glow (`own`, `night room` on `g_a_floor`, `g_a_wall`, `g_a_ceil`) is kept low so the pools read.

| lamp | where (ax, ay, z) | strength | cone (full / none, degrees from the axis) | on |
|---|---|---|---|---|
| entrance | 4.8, 1.0, 3.5 | 0.70 | 26 / 46 | day and night |
| kitchen aisle | 1.3, 1.3, 3.5 | 0.75 | 26 / 58 | day and night |
| bathroom | 10.3, 1.45, 2.5 | 1.00 | 38 / 70 | day and night |
| wardrobe front | 10.6, 4.1, 3.5 | 0.65 | 26 / 48 | night |
| living corner | 2.2, 4.8, 3.5 | 0.85 | 26 / 46 | night |
| dining table (under the pendant's bulb) | 6.45, 4.35, 2.015 | 0.69 | 30 / 58 | night |
| bed (toward the pillows) | 11.0, 6.0, 3.5 | 0.50 | 22 / 40 | night |
| kitchen island | 2.5, 2.2, 2.0 | 0.80 | 38 / 62 | night |
| sofa (under the arc lamp's bulb) | 3.75, 5.6, 1.60 | 0.60 | 38 / 58 | night |
| desk (under the task lamp's head) | 4.99, desk + 0.41, 1.06 | 0.50 | 26 / 42 | night |

Since 22 December 2026 only the three lamps deep in the plan are on by day: the entrance, the kitchen aisle and the bathroom. Daylight comes from ten `sky` sprites at the glass (five down, five up at the ceiling) and one `sky cast` lamp, which lays the shadows; see "Daylight" below. The lenses of the night-only downlights and the dining pendant's bulb are `g_a_lensn`, which has the day lens's glow at night and none by day.

Fourteen `wash` sprites add soft light without shadows: three on the soffit, four on the slatted walls, two under the kitchen cabinets, two at the bedside lamps (aimed at the headboard wall and the night stand), two in the bathroom and one down the west curtain. A sprite shines through walls, so aim a new one up, down or at an outer wall. The two in the bathroom (one grazes the green wall, one washes the floor from under the vanity) are narrow and aimed north of straight down, because the corridor lies behind the bathroom's south wall.

**Daylight (22 December 2026).** At 14:00 the flat looked like an evening: a dark blue sky behind the glass and warm lamp light in the room. Three things caused it, and none of them was the glass blocking light (rays pass through glass, and the real sun does come in when it stands in front of the window).

- The window's glass is tinted like the tower's drawn panes so that the flat does not stand out from the street. The tint let 37 % through in both directions, so the eye in the room saw the day at about a third.
- Seven warm lamps and five wide `sky` sprites were on by day. In the engine's units the room was 2.7 times as bright as open land at noon (metered average 0.55 against 0.20). The auto exposure closed down to its floor of 0.125 and dimmed the view outside again.
- ' cones were wide enough to light the whole floor alike, so nothing showed where the light came from.

The window faces north. The sun does not reach it at 9:00 or 14:00; at 18:00 it comes in low from the west and lays real, shadowed patches on the east wall and the wardrobe. The engine's traced sky light alone is too weak for the room (metered average 0.145 with lamps and sprites off, the floor near black), which is why the sprites stay.

What changed:

- `g_t_glass` has the new word `inside 0.12 -52.6 133.6 -18.6` (see the manifest's material words below). From the room the panes are nearly clear; from outside they are as dark as before.
- The wardrobe, living corner, dining and bed lamps are `night`. The night is as it was.
- The `sky` sprites are 12/60 degrees round an axis 13 degrees off straight down at strength 1.1 (they were 30/64 round 36 at 0.8). The two east ones are 12/50 and turned a little west, away from the bathroom. The light is full along the glass and fades out toward the entrance.

Measured in the view from the bed toward the kitchen at 14:00: the sky's pixels went from 52/66/84 to about 80/100/128, the floor by the desk is 1.3 times as bright as the floor by the entrance (it was 0.9), and the exposure settles near 0.2 instead of 0.125. The window faces no sun at 9:00 and 14:00, so there are no sun patches at those hours. Until the finishing round below, furniture had only soft contact shade by day, because the sprites cast no shadows.

Cost, same machine and settings as the rounds above, three views at 9:00, 14:00, 18:00 and 23:00, mean of the last twelve `gpu-passes` lines of each: `deferred_lighting_main` 0.84 to 1.03 ms by day before and 0.79 to 1.02 ms after, 1.26 to 1.33 ms at night before and 1.25 to 1.35 ms after; `light_vis` 0.21 to 0.30 ms by day before and 0.20 to 0.29 ms after, 0.33 to 0.35 ms at night before and 0.32 to 0.35 ms after. Seen from outside at 14:00 the panes measure the same with and without the `inside` word (pictures `room_R2out1_2.png` and `room_R2out0_2.png`). The pictures of this round are `build/trshot/room_R2day_2.png` to `_14.png`: the view from the entrance, the view from the bed toward the kitchen and the bed view at 9:00, 14:00, 18:00 and 23:00, then the bathroom at 14:00; `room_R2base_*.png` are the same views before.

**Daylight, the finishing round (22 December 2026).** After the round above the view through the glass was a day, but the room was not: the ceiling was a muddy grey-brown and darker than the floor, the walls beige, nothing by the glass had a shadow, and with the back to the window the flat still read as dusk. The five sprites shine down, so the ceiling and the upper walls only got what the oak floor sent back. Three changes:

- *Light on the ceiling.* Five more `sky` sprites stand at the same places at the sill's height (1.0 m) and aim up and into the room: 22/38 degrees round an axis 57 degrees above level, strength 0.45. The ceiling is brightest at the window and fades inward. They are that low so that the five pools run into one band; three sprites 0.7 m under the ceiling drew three ovals on it. Every ray of theirs climbs at 19 degrees or more and so passes over the corridor's ceiling (2.78 m) and the bathroom's (2.60 m). Keep that when moving them: a sprite shines through walls.
- *A shadow by day.* One `sky cast` lamp (new word, see `place_package.h` `RoomLamp::cast`: a sky light that is a real lamp with a shadow instead of a sprite) hangs a metre inside the middle of the glass at 3.3 m and aims down and into the room, 30/58 degrees, strength 1.4. The desk, the chairs, the dining table and the sofa stand in a soft shadow that falls away from the window; so does the player. It carries most of the floor's daylight now, and the five down sprites went from 1.1 to 0.55. Use ONE such lamp for a window wall: several shadowed lamps that overlap are picked at random per pixel, which is what flickered on the walls in the round of 14 December. No other package uses the word.
- *A cooler shell by day.* `g_a_ceil` and `g_a_wall` have a small cool light of their own by day (`own 0.070 0.078 0.090` and `own 0.055 0.060 0.068`), and their `night room` term is lower by the same amount, so the sum at night is what it was.

Measured at 14:00, the view from the entrance to the glass (`room_rev_2.png` before, `room_R2final_2.png` after), mean of a 24-pixel box: ceiling 107/94/85 to 136/134/136, east wall 93/79/69 to 114/107/103, floor in the middle 126/90/62 to 143/108/82, sky 66/99/137 to 63/94/129. The exposure in the two main views is 0.125 to 0.16 (0.17 to 0.23 before): the room is brighter, and the sky pays about 5 % for it. The night pictures are unchanged.

Cost, same machine and method, measured on one build with the package of the round above and with this one: `deferred_lighting_main` 0.85 and 0.85 ms before, 0.87 and 0.88 ms after in the two main views by day; 1.10 and 1.13 ms before, 1.11 and 1.11 ms after at night; `light_vis` 0.19 to 0.25 ms before and 0.18 to 0.25 ms after. The mirror view rose from 0.93 to 1.01 ms. The sum of all passes varies by half a millisecond from run to run in passes that have nothing to do with the flat (plants, the sun's shadow map).

Every dome and shade is lined with `g_a_shade`, which glows warm at night, and holds a lit bulb that shows under its rim: `g_a_lampw` (night only) in the arc lamp, the island pendants and the desk lamp, `g_l_ceil` (day too) in the dining pendant. A real lamp must hang below its bulb, or the bulb shades it.

**Materials.** The new rows are in `place.pkg` under the comment "the flat made over". They use existing texture slots and material ids only. `g_b_*` rows belong to the bathroom.

**Rebuild and checks.** Run the three commands from the repository root. Other sessions own `lobby.mesh`, `lobby.col` and `parking.png`; do not stage them if they change.

```powershell
blender -b -t 4 --python-exit-code 1 --python tools/tower/make_tower.py
build_<name>/vibe_navbake.exe levels/city/places/tower
bash tools/dev/bld.sh <name> --tests=tower
```

The tower test expects exactly two unlocked swing leaves at the entrance and exactly one more inside the flat's `zone apt` box. Set `TOWER_PREVIEW=<folder>` for Blender pictures of the flat, including three of the bathroom and eight of the furniture (`tower_apt_living.png`, `tower_apt_bed2.png` and so on). These are flat-shaded and show shapes, not materials.

For pictures in the game, start with `VIBE_HOME=tower` and give `VIBE_TEST_VIEWS` positions inside the flat. The view's height is the eye minus 0.75 m, so 199.12 stands at eye level on floor 33. `VIBE_TEST_DOOR=near VIBE_TEST_DOOR_HOLD=1` opens the bathroom door and the entrance. Lamps take about 1,400 frames to appear after a start, so put two throw-away views first.

Measured on 21 December 2026 on the RTX 4080 at 1280 by 720 with the owner's settings, the same five views before and after: `deferred_lighting_main` 0.91 to 1.05 ms before and 0.85 to 0.96 ms after by day, 1.28 to 1.59 ms before and 1.27 to 1.52 ms after at night. `light_vis` did not change (0.16 to 0.36 ms). The `apt` set went from 164,000 to 172,500 triangles.

After the furniture round, same day, same views: `deferred_lighting_main` 0.86 to 0.99 ms by day and 1.25 to 1.51 ms at night; `light_vis` 0.17 to 0.28 ms by day and 0.25 to 0.38 ms at night. The flat has ten real lamps (four by day), fourteen `wash` sprites and 175,700 triangles.

After the finishing round, same day, same views, mean of the last twelve `gpu-passes` lines of each view: `deferred_lighting_main` 0.88 to 0.99 ms by day (0.91 to 1.05 before the makeover) and 1.23 to 1.52 ms at night (1.34 to 1.55 before); `light_vis` 0.17 to 0.29 ms by day (0.17 to 0.25 before) and 0.25 to 0.42 ms at night (0.26 to 0.36 before). The largest rise is 0.07 ms (`light_vis`, the view over the bed at night). The flat has ten real lamps (seven by day), fourteen `wash` sprites, five `sky` sprites and 168,600 triangles.

Checked in the game in the finishing round:

- The player's own Use key opens the bathroom door and he walks through the doorway to the far wall. Recipe: no `VIBE_HOME` and no camera hold, the settings' pose at 1717.2, 199.0, 4080.0 with yaw 1.5708, then `VIBE_TEST_DOOR=look VIBE_TEST_DOOR_AT=3 VIBE_TEST_WALK=walk`; the log's `[walk]` lines end at x 1721.2.
- The open leaf stands at 90 degrees, 12 cm off the bathroom's north wall.
- The intro's two flat scenes play as before: `VIBE_STORY=intro VIBE_STORY_AT=87 VIBE_STORY_SHOTS=89.6,91.4,93.5,96.6`.
- The corridor floor behind the bathroom shows no light patch at night.

`tower_far.mesh` was made again on 22 December 2026 from the new model: `build_<name>/vibe_placepack.exe levels/city/places/tower --far 1100` (the `vibe_placepack` target: `./build.ps1 -Name <name> -Target vibe_placepack`). 1100 m is the `out` of the package's `level near`; without `--far` the tool takes 620 m and writes a third more triangles. It wrote 280,630 triangles in 90 parts (275,287 in 71 before).

**Mirror, doors and leftovers (22 December 2026).**

- *The mirror.* The chrome finish (-4) has roughness 0.10, which spreads the one reflection ray a pixel over several centimetres of the room; the mirror showed a blur. The new finish **-8, a silvered mirror**, has the lowest roughness the lighting takes (`shaders/cube_surface_helpers.glsl`). It uses the same ray-traced reflection as chrome and polished stone, so the image is what that path gives: the room's shapes in their mean colours, lit by the room's lamps, and the player's own body. A sharp image alone was grained, because each ray's hit is lit by ONE lamp picked at random and the reflection's filter (`shaders/refl_dn.comp`) left everything under roughness 0.06 alone. A mirror's ray now goes through that filter, marked by a stored roughness of 0.02, which nothing else stores: no blur in space, and while the eye stands still each pixel is averaged with its own earlier frames (up to 24). While the eye moves the image is taken fresh every frame. No other material's path changed: -4 is as it was, and the filter treats records of 0.06 and above as before. Use -8 only for flat mirrors of a room; `place.pkg` `g_b_mirror` is the only user.
- *The player in the mirror.* A reflection ray sees every person's traced copy in ONE colour (`rt.cpp`, the bodies' rows of the materials table), and that was the soldier atlas' olive mean for everybody: the player met a green figure, head and hands included. The player's OWN copy is now a warm neutral (`body_rt.cpp`, `RtBodyInstance::color`); everybody else's keeps the old colour, so reflections and bounce light elsewhere are as they were. It is still one flat colour without a face. A head in skin colour needs the copy split in two instances or a rule by height in the lighting shader; not done.
- *Doors.* The door kit has three new designs (`tools/doors/make_doors.py`, see "The doors of the world"): `flush` (a flat painted leaf), `flush_v` (the same in dark veneer) and `flush_hall` (a flat's entrance leaf with two faces). All have a slim black lever with a round rose and no visible hinges; the kit's frame for them is a slim liner with a black shadow gap. The bathroom door is `flush_v`. The entrance pair is `flush_hall`: flush dark veneer with black levers on the flat's side, and on the corridor's side the `room` design's four fields in the door's paint with its chrome lever, so the hall looks as it did beside the neighbours' doors (pictures `room_R2_7.png` and `room_R2pre_7.png`). The new look `veneer` in `doors.cpp` `kDoorLooks` is texture slot 52 with `g_a_veneer`'s tint.
- *Headboard.* One upholstered board from 4.35 to 7.65 m with twelve even channels (`apt_furniture.py`, a `sheet` with pressed seams), in place of six separate pads.
- *Shoes.* One modelled shoe (`shoe` in `apt_furniture.py`: a sole with a waist and a round toe, an upper with a padded collar round a dark opening, three laces) is used for all three pairs.
- *The night floor round the dining table.* Five lamps round the table reached it at a flat angle and each laid its own faint, metre-long shadow of the table and chairs beside the pendant's. Their cones now end before the table: living corner and entrance 58 to 46 degrees, kitchen island 70 to 62, wardrobe 58 to 48, bed 52 to 40, desk lamp 35/70 to 26/42, arc lamp 50/82 to 38/58. The table and chairs have one shadow, the pendant's. The entrance lamp is on by day too; its pool is a little smaller.
- *The shower pane.* Not changed. What reads as speckle is the pane's own mirror image of the basin and the mirror's light bands, which the shared glass shader takes from the screen in coarse steps. There is no value for it in a pane's material, and the glass shader was not touched.

The set has 173,191 triangles (limit 180,000). No collider moved, so the navmesh was not baked again. Cost, same machine, settings and method as above, nine views before and after: `deferred_lighting_main` 0.96 and 1.06 ms before and 0.88 and 1.03 ms after in the two bathroom views with the mirror, 0.89 to 1.42 ms before and 0.89 to 1.15 ms after in the six other day views, 1.37 before and 1.35 after in the night view; `light_vis` 0.22 to 0.43 ms before and 0.20 to 0.42 ms after. Pictures: `build/trshot/room_R2_2.png` to `_10.png` (mirror from the front and from the side, bathroom door shut from both sides, entrance from inside and from the hall, bed, the living room at night, the entry bench's shoes), `room_R2_open_2.png` to `_7.png` (bathroom door open from both sides, the entrance open from inside and from the hall, the shoes from above, the bed at night); `room_R2pre_*.png` are the same views before.
Known and left as it is after the finishing round:

- *Dark mirror shapes in the window's panes and the speckle in the shower pane.* Both are the shared glass shader's mirror image of the room (`glass_common.glsl` `glass_reflection`), taken from the screen in coarse steps. The pass has one value for it per frame (the eye is indoors or not), no value per pane, so a fix means a new input to the shared glass shader.
- *The bathroom door's inner face* shows the veneer's strips and is warmer than its outer face. The strips are the veneer texture's own (slot 52 at 1 m a repeat, as on the entry wall's panels and the kitchen fronts), and the tone is the bathroom lamp at strength 1.0 a metre away. Stretching one strip over the leaf would set the door apart from the flat's other joinery.
- *The open entrance leaves* show their four-field hall face inside the flat. Making that face flush would change the corridor's picture of 3304 beside its neighbours; ask the owner first.
- *The flowers on the dining table* lay small blotchy shadows on the table top at night, right under the pendant. A room lamp has no word for its source's size and a material has none for casting no shadow.

Checked in the finishing round: the full quick unit test suite (2,414 of 2,415 cases; the one failure, `nav: a baked package reads back and is placed by its frame`, passed three times out of three when run alone), and the intro's two flat scenes with the recipe above (`build/trshot/room_R2fstory_s0.png` to `_s2.png`). Pictures: `build/trshot/room_R2final_2.png` to `_11.png` (the view from the entrance at 14:00, from the bed toward the kitchen at 14:00, the bed, the mirror, the bathroom door from outside and inside, the entrance from inside, then the first two views and the dining table at 23:00) and `room_R2final_open_2.png`, `_3.png` (bathroom door and entrance open).

In world coordinates the flat's frame is x = 1709.0 + ax, z = 4082.2 - ay, and the floor is at y 199.0.

## Doors, asphalt on a mesh, feet on the drawn land (2026-12-04)

**The doors of the world** (the owner: "all doors in the game should be open or closed. and with 'e' we can open doors.
not doors without something behind it."). ONE door system for every building:
- **The rules** `src/npc/door.h` (no engine types; tag `[door]` in `tests/test_door.cpp`): a `Def` (the foot of the hinge
  edge, the way the shut leaf runs, kind - it swings, slides or rolls up - width, height, travel, seconds, flags: locked,
  automatic, stands open at the start, people of the NPC world open it) and a `State` (the wish, the opening 0..1, a
  count of tries at a locked one). From the two: the leaf's matrix, the boxes that stop a walker (a turned leaf is a row
  of small upright boxes: the walker's world is axis-aligned), who may use it (within 2.4 m and looked at - the jukebox's
  rule), a step (it never shuts on somebody standing in its sweep; a closer; an automatic door), one byte for the wire.
- **Who decides**: the server module - `server::World::doors`, `Server::step_doors` (who is near is looked up five times
  a second), `Server::use_door`. Replicated as `server::Cls::Door` (the wish and the opening in a byte, the tries in a
  second; told within 90 m), a client's press of the key is `net::Event::Door` (protocol 30). Door k is door k on every
  machine: all read the same files in the same order.
- **The models**: `tools/doors/make_doors.py` -> `levels/city/doors/kit.mesh` (since 2026-12-22 three more, modern flush leaves: `flush` painted, `flush_v` dark veneer - the new look `veneer` of `kDoorLooks` -, `flush_hall` with two faces: flush veneer on the side it swings to, the `room` design's fields in the door's paint on the other; a slim black lever, no visible hinges, a frame with a shadow gap. They are written AFTER the older designs and their mirrored copies, so the file's earlier part is unchanged byte for byte - add a new design the same way. Before them: 19 designs - the six of the second round, same day: a hospital's double-door leaf with push plate and bumper rail `ward`, a hangar's sliding leaf 13.3 x 10.8 m `hangar`, a tall automatic sliding leaf `slide_tall`, a tall glass leaf `lobby`, a cabin's door `cabin`, the keep's plank door `keep`; before them: steel service door, plant door,
  office door with a vision panel, two wet-room doors with their signs, a room's panelled door, two front doors, a plank
  door, the chapel's arched oak door, a shop's glass door with a push bar, an automatic sliding leaf, a sectional garage
  door; frame, leaf, handles on both faces, hinges, closer, glass, signs - and each once more mirrored for the other
  hand, `<design>~`). Groups `<design>.leaf.<material>` move, `<design>.frame.<material>` stay.
- **Where they hang**: each building's script writes `<x>.doors` beside its model (`tools/doors/door_lib.py`, run by the
  script: `put_door`, `put_pair` - two leaves that meet -, `write_doors`, and for a door that had nothing behind it `door_room` - a
  small real room of the script's own boxes: floor, ceiling, walls, the doorway, a lamp - and `solid_but` - a block that was one solid,
  with the room left out; Shoreside's and the station's scripts have their own `put_door`; the line's format is at the top of
  `vk_engine/places/doors.cpp`). The script no longer models the leaf; a garage's opening is an opening for the walker.
  A building that stands once names its file in its package's manifest (`doors <file>`, hung at the place's `at`; since 2026-12-13 - "Step O" - there is no table `kSites` in `doors.cpp`; the castle
  is built in code, its file `levels/city/doors/castle.doors` is written by hand); Shoreside's five designs are hung on every plot.
  RULES for a building's script: no leaf in the building's own mesh, no door painted on a wall, no bare gap where a door belongs;
  behind every door a room one can stand in, or - a cupboard, a staff-only way - the door LOCKED (flag 1: it rattles, the prompt says so);
  a room carved into a block needs inward faces (a box is drawn from outside only), its floor as a `pad` where the plot's ground
  lies under the paving (tower, hospital), its lamp as a day light (`lightin`).
- **The engine** `vk_engine/places/doors.cpp` (`wdoor_*`): a door is numbers until the eye is within 90 m (`door::seen_from`: a leaf
  higher than 5 m - a hangar's - 450 m, and it is told to a client as far: `Cls::Door` sub 1, no change of protocol) - then its leaf's
  parts are drawn as copies of the design's (the mesh and its ray-tracing structure are the design's own; the paint is
  the door's), within 14 m its boxes stop the walker, the prompt (OPEN / CLOSE / TRY THE DOOR - LOCKED) and the key
  (`game_loop.cpp`, after the jukebox), the sounds (`engine/door_synth.h` -> `assets/sounds/door_<n>.wav`, made when
  missing). A rule for new code: a member named `near` or `far` is a Windows macro.
- **Hooks**: `VIBE_LOG_DOORS=1` lists every door and logs what each door near the eye does, who moved it (the key, somebody of
  the NPC world, an automatic door's sensor) and the sound that starts; `VIBE_TEST_DOOR=near` (or `<n>,<n>`) presses the key at
  doors two seconds after the start (`VIBE_TEST_DOOR_AT=<s>`: then), `VIBE_TEST_DOOR=look` presses the PLAYER'S OWN key
  (`wdoor_use`, the door he looks at); `VIBE_TEST_DOOR_HOLD=1`: no door shuts itself (a picture of a closer's door, open);
  `VIBE_NO_DOORS=1`. A host and a client: `build/trshot/world3_lan.sh` (`lan_pair.sh` for a build folder of one's own).
- **State per door** (2026-12-04):

| where | doors | now |
|---|---|---|
| Shoreside, 17 houses | 17 front, 10 back | world doors, shut; E opens; people of the NPC world open them; onto the house's rooms |
| Shoreside | 61 room doors | world doors, standing open as before; E shuts |
| Shoreside | 11 garage doors | world doors, roll up; onto the garage (was a solid wall for the walker) |
| station: the mart | 2 sliding leaves | world doors, automatic |
| station: the diner | a pair | world doors, shut, closers; open outward |
| station: 2 back doors | steel | world doors with closers, onto the back of the mart / the kitchen |
| station: 2 wet rooms | signed doors | world doors, onto the (bare) wet room |
| station: the diner's kitchen | steel leaf | NEW: the gap between the diner and its kitchen has a door with a closer; people of the NPC world open it |
| the castle's gate | 2 leaves | its own older code (`props.cpp init_doors`) - kept |
| the castle's keep | plank door (`keep`) | NEW: was a bare opening; shut, E opens, onto the keep's hall |
| the officers' villas x4 | front doors | world doors with their frames, shut; onto the house (`tools/houses/make_houses.py`) |
| the chapel | arched oak door | was modelled standing open; a world door, shut; onto the nave |
| office by the pad: entrance | a pair of glass leaves (`lobby`) | was a bare gap; shut, closers, people open them; onto the hall |
| office: the core's door | steel plant door | was a black panel on solid concrete; now a PLANT ROOM 3.0 x 3.1 m carved into the core (switchboard, air handler, lit) |
| office: the meeting room | office door | was a gap between two posts; shut; onto the meeting room |
| tower: the lobby | two automatic sliding leaves (`slide_tall`) | was a bare gap 5.5 m wide with a fin in its middle; fixed side glass, a track, the fin starts over the portal; onto the lobby |
| tower: the six lifts | - | NOT doors of the world: drawn lift fronts (no call, no car) - left as they are |
| hospital: main entrance | two automatic sliding leaves | was glass on a solid block and a drum that did not turn; now a LOBBY 16 x 9 m (reception, seats, lit) |
| hospital: lobby -> wards | double doors (`ward`) | LOCKED ("staff only"): the wards are not built |
| hospital: emergency | two automatic sliding leaves | was glass on a solid; now the STRETCHER HALL 5.7 x 10.6 m (trolleys, nurses' desk, seats, lit) |
| hospital: hall -> resuscitation | double doors (`ward`) | LOCKED |
| hospital: two stair cores | green steel fire door each | was a panel on solid brick; now a STAIR LOBBY 3.2 x 3.0 m each (the flight up behind bars, lit), and in it the door to the wards, LOCKED |
| airfield: the hangar | six sliding leaves (`hangar`) | were modelled stacked open; world doors on three tracks a side, they stand open, E shuts / opens each (1.6 m/s), stacked 6 m out past the corner on an outrigger |
| airfield: hangar, east wall | steel door | was a panel on the wall; a doorway cut into the wall, onto the hangar floor |
| airfield: the control tower | steel door | was a panel on the solid shaft; now a STAIR LOBBY 3.0 x 2.8 m, and in it the door to the cab's stair, LOCKED |
| airfield: the guard house | steel door | was a leaf modelled open; shut, opens outward, onto the guard room |
| airfield: operations, entrance | two automatic sliding leaves | were two panes modelled slid open |
| airfield: operations, north and west doors | office leaf; a pair | were bare gaps; shut, closers; onto the corridor |
| airfield: operations, six room doors | office leaves | were leaves modelled flat on the wall; world doors standing open as before, E shuts |
| quarry: three cabins and the weigh office | cabin doors (4) | were doors painted on solid boxes; each cabin is now a ROOM (floor, roof, thin walls; desks, the mess room's table and lockers); the stair and landing to the upper cabin are solid |
| the gates' booths (launch site, tower car park) | - | glass boxes without any door (as built); nothing changed |
| bus stop shelters | - | open shelters, no doors |
| launch site: the control house | steel door | was a leaf modelled standing open; a world door, shut, a closer, opens inward onto the control room (`levels/city/places/launch_site/house.doors`, origin: the house) |
| launch site: the pump house | steel door | was a panel painted on the solid block; a world door, LOCKED (the pumps' room is not built: "KEEP CLEAR") (`levels/city/places/launch_site/site.doors`, origin: the pad) |
| the sites away from home (cottages, chapels of `sites.cpp`) | | the door system runs at home only: there the doorway is an open one onto the real room |

  (2026-12-04, second round. The two launch site doors were taken out of `house.mesh` / `site.mesh` as text - the groups `door`,
  `pumphouse.door` - and the scripts changed to match; `make_rocket.py` was NOT run again after that change. Rooms one can walk
  into by day are lit by `lightin` lines of a building's `.col` (hospital) -> `station_lights_`: the six nearest of those lamps
  light the frame when one is within 110 m (`descriptors.cpp`), no longer only at the station and the tower.)

**Asphalt on a mesh is the ground's road** (`shaders/road_field.glsl`, `road_at.glsl`, `road_sheen.glsl`,
`road_mesh.glsl`; material 16). Aprons, mouths, car parks and forecourts are meshes with the asphalt texture (slot 32 or
38); the ground's road is drawn by the terrain shader with a surface function of its own: at every join two surfaces
met. Now the functions the ground uses for its road are files both include: a mesh pixel that faces up and carries
asphalt calls `road_mesh_surface` in the G-buffer pass (`cube.frag`) - the same albedo, grain, wheel tracks, tar and
gloss, sampled in the world's coordinates - and is lit in `deferred_lighting.frag` by the ground's rules (the wrapped
sun with the terrain's contrast, `road_sheen`). `VIBE_NO_ROAD_MESH=1` is the old look. Measured at the tower's gate at
noon (`world2_c1.png`, mean colour of a box each side of the seam): in the sun the mesh 72/78/85 beside the ground's 73/81/92, in the gate's shade 20/28/38 beside 15/24/34 (before: the mesh a plain smooth grey, `world2_c1_before.png`). At low sun the mesh is still up to a fifth brighter (`world2_c2.png`). Since the third look (2026-12-04, "Road joins, third look") the mesh takes every lighting step of the ground's and the sky's fill is no longer dropped: the formula was never twice as heavy - the mesh's ALBEDO is about a tenth over the ground's baked one, cause not found. NOT matched: that albedo (a mesh's asphalt 12 - 13 % brighter beside the ground's), the wet film's mirror, the grain's size close up. The joins of the road network and their state: the table in "Road joins, third look".

**People's feet on the land as drawn** (`npc/foot_height.h` `foot_height_close`, `relief_fade`, `footprint_mean`;
`vk_engine/ground_close.h`; `npc_world.cpp` `npc_feet_on_ground_impl`): on open land within the close relief's reach
(10 m full .. 26 m none) somebody's feet take the land with the close-up relief (`raymarch_ground_relief`, the mean
under a footprint), cached per person and smoothed; not on roads, floors or the station's plot. `VIBE_NO_FOOT_RELIEF=1`
is the old rule; `VIBE_LOG_NPC_FLOAT=1` measures against the same close land. Tests: tag `[feet]` in `tests/test_foot_height.cpp`. Bodies lying on the ground: the next paragraph (2026-12-04, fourth round). NOT done: the player (his feet are set in the
reserved `player*.cpp`), pictures at boot height.

**Bodies on the land as drawn (2026-12-04, fourth round; `ragdoll.cpp` "A BODY LIES ON THE LAND AS DRAWN" and "THE
CAUSE OF BODIES SINK", `npc/foot_height.h` `lying_lift`, tests `[feet]`).** The third round's body that "sank 27 cm
with the close-up rule, 0.4 cm with the old one" was traced with a test body at (1500, 900) (`VIBE_TEST_RAGDOLL`,
`VIBE_LOG_LIE=1`). Two things, neither of them the height rule:
- *The pose came to the physics with its shins under the ground.* A dying body's dip lowered the hips 38 cm and
  the feet with them (`character_animator.cpp` pelvis: the dip was not in `pelvis_drop_`, which is what makes
  the knees take a drop): the log's new line said `handed over with its RightLeg 36.2 cm INTO the ground (that
  end of its axis 27.3 cm UNDER it)`. The ground under a body is a height field - a surface with one side: what
  begins under it is never pushed back up. The body sat on its thighs with both shins hanging straight down
  through the ground (`lie: parts ... LeftLeg -9/88/-30, RightLeg -9/90/-31`), with the old rule exactly as
  with the new one (31.1 cm, three runs). Fixed twice: the dip is taken by the knees (the feet stay on the
  ground while a body buckles - it was in the ground to the shins in the picture too), and `corpse_spawn`
  raises a pose that has a part in the ground until none is (at most 0.6 m; the drawn body starts lower by as
  much and is eased up while it falls; `VIBE_NO_RAG_RAISE=1`: as before). The test hook `VIBE_TEST_RAGDOLL`
  stands its body on the bare terrain also where a paved pad lies 35 cm over it: the raise covers that too.
- *Which ground the picture uses.* Within 26 m of the eye the ground shader adds the close relief
  (`rm_ground_detail`: all of it to 10 m, none from 26 m; away from home also the octaves beyond the nine people
  walk on). Measured at the three test places: the drawn land lies 0 to 20 cm over the land people stand on
  (mean 12 - 16 cm on the field's verge, more on the beach), so a body on the physics' ground lay 17 - 27 cm IN
  the picture's ground, a third to a half of its vertices under it. A height field of the drawn land (the third
  round's attempt, `VIBE_RAG_FIELD_CLOSE=1` to compare) cannot carry it: at the body's half metre it lies up to
  8 - 10 cm under that land and 11 - 17 cm over it between its points, and the relief fades with the eye's
  distance while a field is made once. So the fall stays on the smooth ground and the DRAWN body is moved by
  one amount - as far as its deepest part needs against the land AS THE EYE SEES IT NOW (`ground_close` with the
  eye's distance: the rule of the feet of somebody who stands), both ends of every part and 6 cm beyond them
  (hands, feet), eased at the feet's speed, worked out again for a body at rest only when the eye has moved
  half a metre. Not on a pad or a deck (its own height), not in a car, not in the water. `VIBE_NO_LIE_RELIEF=1`:
  without.
- *Measured after* (the log's `its drawn body's lowest point`, eye height and boot height each): the field's
  verge at (1497, 901.6) 0.5 cm in / 4.8 cm over (before 16.8 / 19.1 cm in, 2537 / 3389 of 7021 vertices in the
  ground), the beach at (1712, 553) 0.0 / 0.1 cm in (before 24.9 / 26.6 cm, 2188 / 3172 vertices), a Shoreside
  lawn at (1912, 2713) 1.9 / 1.2 cm in (before 23.6 / 23.1 cm, 991 / 1055 vertices). Pictures:
  `build/trshot/fix2_bch_boot.png` against `fix2_bchold_boot.png`, `fix2_lawn_boot.png` / `fix2_lawnold_boot.png`,
  `fix2_f1_boot.png` / `fix2_f1old_boot.png` (the wheat hides most of that one). People standing there
  (`VIBE_LOG_NPC_FLOAT=1`): 0 of 1 and 0 of 14 more than 4 cm off.
- *Not done*: blood still lands on `people_ground` (a pool under a lifted body lies that much lower); the snow's
  body prints and the medics' stretcher take the physics' height; the player's own feet (reserved files); a
  body seen from 26 m and beyond lies on the land without relief, as it is drawn there - the change over the
  10 - 26 m while walking up to it was not looked at in motion.

## Sectors: a planet filled by rule and by anybody (2026-12-27)

The planet's surface is a grid of **sectors** (`engine/sector.h`; a sector of level 9 is 19.5 km across, `2-9-254-255` is one).
What stands in one is decided in this order:

1. **The register** (`engine/sector_register.h`): small text files that say who made what where and at which address it is kept - a
   place, a wish about the village, or "leave it alone". A tree, read only where the player is; the sources are
   `assets/sectors/root.sectors` and every `register <folder | URL>` line of `world_sources.txt`, later ones winning.
2. **The rule** (`engine/settlements.h`): a farm village, an oasis, a coast village with its jetty, or huts in the hills,
   wherever the land carries one; laid out of the kit in `assets/kits/village/` (`tools/planet/make_village_kit.py`). The same on every
   machine. The answer is an ordinary place package, written to `cache/settlements/<id>/`: copy it, change it, name it in a
   register, and it is yours (`vibe_sectors new` does that).

`vk_engine/places/sectors.cpp` does it, all on one worker: every time the player has moved 900 m (or after a minute) the sectors
within 52 km are looked up (their names go into the travel menu), and what stands within 7.2 km of where the player is - or will be in 9 seconds
of flight - is handed to the package loader as a late arrival (`pkg_stream_arrive`). A hosted place has a worker of its own, so a slow
server holds up only itself; it is looked over before it is let in (`engine/sector_check.h`). Above 9 km nothing is brought in, above 30 km
nothing is looked up.

**A place that lies 42 km behind gives everything back** (`pkg_slot_drop`): its boxes, planting, slot and number in the index; its ground
leaves the level with the next arrival (`places::home_prepare(.., gone)`), and the level before it is freed 90 s later. Without that each arrival left 2 to 3.6 MB behind.

An arrival says where the ground changed **in the player's chart**, not in home's coordinates (`pkg_arrive_poll`): the woods of a
village far from home stayed as they were, trunks in the air over the levelled ground.

**Nothing of it may cost a frame.** Measured (`vibe_sectors many`: 200 villages, 4.9 km apart, from `vibe_sectors serve` on the same machine; 1920 x 1080,
3 km/s, 350 m up, 3,700 frames): 72 places came, mean frame **7.21 ms, with nothing there 7.15**; 1 % worst 13.5 against 13.4; no frame over 25 ms in
either, and the longest ones are the change of chart in both. An arrival: 20 ms on its worker to fetch, 5 to read, 0.05 to 0.15 on the frame
thread. What was made for that:
- a thing that moves (a door) changes its own box and the physics cell it lies in (`static_edit_box`), not the whole set of 20,000 boxes with everything made from it;
- the grass round the player is baked again only when a cut or a lawn within 700 m changed, and the old one stands until then (`wv_nf_refresh`);
- a file named `pkg:<kit>/..` is the game's own and never asked of the host;
- **ground of its own** (200 villages, each on hills of its own, the same flight: mean **7.20 ms, with none 7.08**; on the card 0.05 ms, of
  which the drawing of the hills themselves is most). It was 0.30 ms on the card until: only what differs is told, in its connected pieces
  (`region::Tile::pieces`, `along_edges`), not the box round them; a look-up stops at the first copy whose sixteenth holds nothing
  (`Tile::parts`, `GpuTable::occ`); and far ground that changed is read as it was until there is a moment to draw it
  (`terrain_bake_redraw(.., later)`: before, a whole far level of the ground's pictures went unread and everything out there was worked out per pixel).

For who hosts one: [hosting-a-sector.md](hosting-a-sector.md). `VIBE_SECTORS=0` none, `=1` only the register's; `VIBE_LOG_SECTORS=1` every round.
Tests: `[sector]`.

### Logic: what happens in a place

`engine/sector_logic.h`: a package may name a `logic <file>`, rules that wait for events of the game (`on enter gate by player`) and ask
things of it (`turn door to 90 in 1.5`). Read into steps on the package's worker; run by `vk_engine/places/sector_events.cpp` for the places
within their `wake` of the player. The game announces, the place listens; the place asks, the game decides.

- **An event to announce** from a system: `if (eng.sys<SectorsSys>().heard(On::Shot)) eng.sys<SectorsSys>().event(On::Shot, where)` - one bit when nobody waits.
- **Props**: a set of the package's model with the name of a `prop` is drawn at the prop's pose; `box .. prop <name>` in the sidecar is solid while it stands still.
- **Cost**: 6,000 steps a frame for all places together, 1,500 for one; people and cars are looked at five times a second, one kind a turn.
  `VIBE_LOG_LOGIC=1` logs what is asked for and, every 600 frames, the cost (about 1 microsecond a frame at the mill).
- `keep` variables: `cache/logic/kept.txt`.
- **The range's scored minute** (`levels/city/places/gallery/gallery.logic`) is such a file: the panels' damage stays the game's, what a hit is worth is the file's
  (`shot_struck`). **The old mill** (`assets/sectors/old-mill`) is a whole place of files only.
- In multiplayer each machine runs the rules for its own player.

## The level: the city as a part of its own (2026-12-27)

The owner: "can we put all our city in a separate location, all stuff, all logic, so we can load it and theoretically hot-swap it; it is fine if it is
compiled code", "the storyline must be inside that package", "graphics must still be the same, no degradation". The engine is then a planet, and the
city one of the things on it. In steps, the game working after each:

1. **The game starts without it** (done; `VIBE_LEVEL=none`, or `level none` in `world_sources.txt`): no roads, no places, no people, no volcano (its survey
   is the level's); the land, the weather, the water and the villages by rule are there. A system that places something of the city asks
   `res::no_level()` first.
2. **Its data lies in one folder** (done): `levels/city/`. Its `level.txt` names the folders it brings (`has world places story ..`): the land and
   roads, the places, the storyline, the ground shaped by hand, the models and pictures of its buildings. What every place on the planet may use
   (people, cars, weapons, plants, rocks, sounds) stays in `assets/`. `level <folder>` in `world_sources.txt` or `VIBE_LEVEL=<folder>` starts another.
   A file of the level is asked for by its name under `asset:` (`asset:world/home.places`) and `res::where` says where it is (`engine/resource.h`
   THE LEVEL): read one through `res::`, never by a path of your own - a file opened by hand is not found.
3. **Its logic in a library of its own** (done: the race with its replay, the storyline, the bus station's boards, the recovery yard, the metal box, the hotel tower, the cargo ship, the yachts
   and the harbour's life, balloons, kites and gliders, the airfield, the power station with the quarry and the diner's jukebox, the party centre, the space base, the beach with its bar's evening, the plane spotters' caravan): `levels/city/code/*.cpp`
   becomes `<build>/levels/city/city.dll`, named by the line `code city.dll` in `level.txt`. How it works:
   - *The engine keeps the question, the city has the answer.* `src/engine/vk_engine/systems/<part>.h` holds only the functions the engine calls, each
     `virtual .. {}` with what it gives without a city; `levels/city/code/<part>_city.h` inherits from it and has the variables and the rest. `city.cpp`
     has one line a part: `systems::stand_in<RaceGameSys, RaceGameCity>()`. The engine goes on writing `sys<RaceGameSys>()`.
   - *Loaded once*, by `main()` before the engine is made (`engine/level_code.h|.cpp`), and only from `levels/<level>/` beside the exe or beside the exe's
     folder (a release). Compiled code may do anything a program may: a level or sector that comes over the network brings data and logic files
     (`hosting-a-sector.md`), never this.
   - *Of the same build or not at all*: the exe and the library carry a number made from the engine's headers (`engine_stamp.h`); another number, and the
     log says so and the city runs on its data alone.
   - *One of everything*: a library has a copy of its own of each `inline` variable and each `static` of an inline function in a header. A list both sides
     write to belongs in a `.cpp` (`engine/one_of_each.cpp` has them). The build writes what is left to `<build>/level_code/city.txt`: read it
     after moving a part.
   - *What stays the engine's*, on purpose: machinery any level could use - people and traffic (`npc/`), police and custody, wrecks, the works depot's trips, the houses by plan, signals, doors, the
     streaming of places, the boats' and cars' physics - and the state structs of `vk_engine.h` the systems share.
   - *Moving a part*: `perl tools/dev/to_level_part.pl <Name> <files> [--default fn=value]` shows what would change, `--apply` does it.
4. **Another world from the menu, and its code changed while it runs** (done).
   - *The menu's LOCATION list ends with the other worlds*: every other folder of `levels/` (its `title`), and the planet alone. Choosing one puts everything
     away as Quit does and starts the program again in it (`engine/level_swap.h|.cpp`, `crash::start_copy`): a loading screen, no frame lost while playing.
     Not inside the running program, on purpose: the roads are cut into the land, the woods, the ways of people and cars, the light of every place are
     worked out from the level at the start; to take that apart and put it together under a running game would be a second way of doing all of it. What does
     come and go while one plays are sectors (`hosting-a-sector.md`). In a session with others the rows are not there: everybody is in one world.
   - *Every level has saves of its own*: `level = <name>` in the settings file says whose the player's place, car, health and money in it are; another
     level's are laid aside in `<settings>.<level>.place`, its people and cars in `<settings>.<level>.town` and `.live` (the city's keep the names they
     had). The first time in a level he stands on the same spot of the planet, on the ground it has there.
   - *Changed while it runs*: with `VIBE_HOT=1` a saved `levels/city/code/*.cpp` is compiled and put into the running game as the engine's own files are
     (`engine/code_hot.h`; `city.map` beside `city.dll`, dev build only).
   - Hook: `VIBE_TEST_MENU=world:<folder>` or `world:none` chooses that row at frame 60; the test waits for the copy.

**Before and after every step**: `bash tools/dev/city_ref.sh make <name>` (27 fixed views by day and by night with the wind standing still, everything solid, the ground, the roads and people's places, a day of trips, and the frame times of a minute along the coast),
`city_ref.sh cmp <before> <after> <again>`. The storyline: `tools/dev/story_ref.sh`, the same two ways (both scenes from start to end, what is seen, said and heard). The places at work: `tools/dev/place_ref.sh`
(the launch, the lift, the club, a bowling lane, the quarry's lorries, the airfield, a car towed away, the jukebox, yachts, balloons, kites, gliders, an evening at the beach bar). The speed, two builds turn about: `tools/dev/drive_ref.sh`. A step that changes a picture or costs a frame does not go in.

## Sites: the hand-made places (2026-11-22)

The planet is procedural everywhere; a **site** is a spot where something was built on it. Home (the castle) is site 0 and is special - its content is in code and at the engine's origin. Every other site is **data**, and the design is meant for thousands of them, fetched from a server.

**Where the data comes from** - `src/engine/site_store.h` (the formats are documented there):
- `index.txt`: one line per site - id, place on the planet (km east / south of home), the shape of its ground, its name. Read whole at start-up (about 60 bytes a site).
- `<id>.site`: what stands there (towers, houses, a chapel, lanterns, a road). Read when the player comes near.
- Both are looked for in `assets/sites/` (shipped) and then `cache/sites/` (fetched). **A server client plugs in without touching the engine:** it sets `SiteStore::request`, which is called when a site file is wanted and missing, and puts `<id>.site` (or a newer `index.txt`) into `cache/sites/`. The engine looks again every 3 s; until then the place is plain land. Nothing in the engine does networking yet.

**Why thousands cost nothing** - `src/engine/vk_engine/places/sites.cpp`:
- **One slot.** The engine holds one site's content at a time. Every site has a chart of its own (`engine/globe.h`) whose origin lies 12,288 m north of it, so the content of whichever site is loaded sits at the same engine coordinates, (0, 12288). Loaded within 9 km (`load_site`, about 0.5 s for Seawatch, on the main thread), dropped beyond 14 km (`unload_site`); the old site's GPU resources are freed a dozen frames later and the next site is not built before that. Drawn, traced and collided with only while the engine is in that site's chart (`site_here()`, `mesh_parts_now()`).
- **The landscape knows shapes, not content.** A site's ground is part of the landscape formula: level at `rise` above the water within `flat` of its centre, meeting the natural ground at `slope` (both 0: the land as it lies - a spot to travel to with nothing built, the desert's two); no woods within `clearing`. CPU: `terrain.cpp` `site_ground`, over `globe::sites_nearby()` - the sites within 300 km, republished when the set changes. Shader: `rm_site_ground` in `terrain_rm_noise_road.glsl`, fed with the nearest site (`scene.site_ground`, `scene.site_shape`).
- **Per frame** the whole index is scanned once (`update_sites`): one dot product a site. Measured with 5,002 sites: start-up unchanged, 60 fps in orbit.

**Small coordinates on purpose.** A wandering far chart puts the player near x = 64,000, where a float resolves 4 to 8 mm: raymarched grass turns blocky and close-up ground textures streak (still so on the planet's land away from home and the sites). At 12 km it is 1 mm. Because (0, 12288) is also a place in home's chart (12 km south of the castle, another part of the planet), site content exists only in its own chart; home's content needs no such test, a site's chart being left 5.4 km from the site.

**Also:** one road at a time (`descriptors.cpp` uploads home's, the site's, or none); grass is cut on the street and inside buildings through the alpha of the near-field bake (`veg_stream.cpp`); from high up `compose.frag` `planet_surface` paints the nearest site and a point of light at night, and `site_labels_hud()` names the ten nearest above 1.5 km (setting `site_labels`); menu > Game > Travel lists home and the seven nearest.

**Test hooks:** `VIBE_TEST_SITE=<site>[,east,south,yaw,pitch,height]` starts there (a negative number arrives through a wandering chart); `VIBE_TEST_SITE_HOP=<frame>,<site>` travels on at that frame (one site out of the slot, the next in). Run a hop with `VIBE_VK_VALIDATION=1` after touching load / unload.

**What a site cannot have yet** (each is a known next step, not a dead end):
- object kinds beyond tower / house / chapel / lamp - and no custom meshes: a `mesh <file>` kind, with the mesh fetched like the site file, is the natural addition (unknown kinds are skipped, so old builds stay compatible);
- a sculpted height tile (the ground is the formula's flat top), a physics heightfield (rigid bodies have no ground away from home), placed vegetation;
- loading in the background (it is a half-second stop on the main thread);
- sites nearer than about 30 km to each other (one slot, one shape in the shader), or within 150 km of home;
- the shader and the far field know the nearest site only.

## The launch operations pavilion, and glass (2026-11-22)

The office north of the launch pad - a steel-framed hall with a sawtooth roof, a glass front to the rocket, a mezzanine, desks, a meeting room, a kitchen - is modelled by a Blender script, like the launch site itself:

```
blender -b --python tools/office/make_office.py      ->  levels/city/office/office.mesh, office.col, office.blend
```

- `office.mesh`: one group per material (`o_*`, the table in `rocket.cpp` `kMats`). `office.col`: the colliders (`box`) and the room lights (`light`), written by the same script - nothing about the building is typed into C++ by hand. `place_office()` in `rocket.cpp` puts it 86 m north of the pad's centre, on the level launch terrace, as part of home's content (`world_.meshes`, `world_.aabbs`, `lamp_lights_`).
- Change the building: edit the script, run it, restart the game. The measures at the top of `build()` (bay, eave, ridge, mezzanine height) drive everything.
- **Glass** is material `-3` (`o_glass`, the jeep's `j_glass`). It is in no depth, shadow or G-buffer pass and not in the ray-tracing structure (the sun and the bounce light go through it). It is drawn after the lighting - see "Glass" below.
- **Lit by day.** Emissive parts dim to 12 % by day (lantern glass). A `LevelMesh` with `lit_by_day` does not (`emissive.a = 2`): the pavilion's screens and room lights. Its room lights are also real lights by day (`descriptors.cpp`, `office_lights_`), and its ceiling, walls and floor carry a little light of their own - a deep room is darker in this renderer than in life.
- Beyond the home tile grass comes from the near-field bake; `home_grass_cuts_` keeps it out of the building and off its terrace (`veg_stream.cpp`).

**Its materials (2026-11-22).** Texture slots 25..29 (`kTexOffice`; `kTextureCount` is now 30, in `vk_engine.h` and `cube.frag`) hold the pavilion's five surfaces: weathering steel, oak boards, polished concrete, board-marked concrete, woven fabric - `levels/city/office/tex/*.png`, 2160 px, generated with an image model and upscaled (the 1024 px originals are in `levels/city/office/src/`). `load_foliage_textures()` in `world_textures.cpp` loads them and derives each normal map and height from the picture's own light and dark. The materials that use them are the `o_*` rows of `kMats` in `rocket.cpp` (slot, tint, metres per repeat).

**Rain stays out (2026-11-22).** A *shelter* is a roofed box: a rectangle on the ground plan and the roof's height (`VulkanEngine::Shelter`; `shelters_` for home, `site_shelters_` for the loaded site). The pavilion's hall and every house register one. `fx.cpp` leaves out the rain and snow streaks that would fall inside one; the four nearest the camera go to the shaders (`scene.shelter_a / shelter_b`), where `scene_sheltered()` keeps surfaces inside dry and free of snow (`deferred_lighting.frag`, `snow_cover`). The castle's rooms, the chapel and the towers do not register one yet.

**Its furniture (2026-11-22).** `tools/office/make_office.py` builds every object from a few helpers - `chair`, `monitor`, `bench_desk`, `sofa`, `planter` (with `leaf`), `books`, `laptop`, `mug`, and `obox` for a box turned about the vertical. Small disorder (chair angles, mugs, books) comes from one seeded `RNG`, so every run gives the same model. Rule kept when placing things: nothing crosses the back wall's frame columns (x = -18, -12, -6, 0, 6, 12) - screens, kitchen units and shelves are split into runs between them, and the stair stands 15 cm clear.

## Breakable glass, and the lenses of the sights (2026-11-26)

`src/engine/vk_engine/render/glass.cpp` (state: `state/glass.h`), `src/game/glass_panes.h` (finding panes; `tests/test_glass.cpp`), `shaders/glass_pane.vert/.frag` (a damaged pane), `shaders/glass.frag` (a whole pane, a shard, a lens), `shaders/glass_common.glsl`, `src/engine/glass_synth.h` (the sounds).

- **A pane** is one piece of glass in its frame. The glass of a building is one mesh part (material `-3`), so panes are found from the geometry: triangles in one plane that share an edge are a *sheet* (seen from both sides: still one); the narrow faces of the building's other parts that lie flat on a sheet - its mullions and transoms - cut it into panes. A sheet that is not a rectangle (a sloping balustrade) stays whole. Nothing about a building is written down for this: glass put into a model with material `-3` breaks.
- **When.** Nothing for the world at start-up. A glass part is *looked at* (`glass_adopt`) when the player comes within 90 m, or a bolt or blast reaches it: its panes are found (about 12 ms for the pavilion: 123 panes), a mesh of one rectangle a pane replaces the part's own in the glass pass, and its colliders are taken over. A pane's record is some numbers; a damaged one has up to 7 impacts. Home's level only (`world_.meshes`): a site's glass or a car's windows are drawn as before and do not break.
- **A hit** (`glass_ray`: every bolt's way each physics step, `combat.cpp`) leaves an impact: where on the pane, a seed, and `fall`. The shader draws the web from the seed alone - a hole with a crushed rim, radial cracks of their own lengths with kinks, straight ring cracks between neighbours, a crazed patch - and a later web's cracks stop at an earlier web's. Hits near an impact raise its `fall`: the pieces between the cracks drop out ring by ring, the hole grows as a polygon. A pane has a strength (5 to 14 bolts, more for a large one); at 0, or in a blast (`glass_blast`, from `spawn_explosion`), it **bursts**: up to 180 pieces fly and fall (`Shard`: flat triangles, drawn with the glass shader, 1400 alive at most, a few seconds), teeth stay along the frame for a minute. One small pane in five is toughened: one or two hits, then all of it at once, in dice.
- **What glass stops.** A bolt goes through glass and flies on (through a hole it leaves no mark). The physics box of a sheet is removed when its part is looked at (`PhysicsWorld::remove_static_box`). A walker is stopped by the sheet's box in `Level::aabbs` until its first pane bursts; after that each pane still standing has its own box every tick (`glass_player_colliders`), and where one is out the way is open. Cars are not told (their obstacle list is refreshed by its size only): a car still meets a sheet that has lost a pane as nothing, and a whole one as a wall.
- **Drawing.** A damaged pane is one draw of its rectangle with `glass_pane.frag`; its data fills the engine's 256 bytes of push constants read another way (`PanePush` in `glass.cpp`) - no buffer, no binding. Whole panes of a part go in runs.
- **Sound**: `glass_synth.h` makes two cracks and a shatter; written to `assets/sounds/glass_*.wav` the first time glass is hit, like the siren.
- **Multiplayer**: nothing is sent. Each machine works the glass out from the bolts it sees (others' shots are replayed as bolts), with seeds taken from where a bolt struck - nearly the same damage everywhere, not kept equal. To keep it equal: one event per impact (part, pane, uv, energy) in the existing event channel.
- **Lenses.** A weapon model's material named `Lens` is its sight's glass: `load_gun` (props.cpp) notes its centre and radius, `draw_viewmodel` leaves it out of the G-buffer and hands it to `glass_lens`, and the glass pass draws it last with the weapon's own eye-relative matrices (`glass.frag`, mode 2): the scene through it with a faint tint, a coated sheen and the sun's glint toward the rim, the tube's shadow and a dark edge; while aiming it enlarges a little about its own centre, and the laser's has a lit reticle. A sight's tube is modelled solid, so `load_gun` also leaves out the flat faces of the housing that cover the line of sight within 6 cm ahead of the glass or 3 cm behind it (logged: "triangles of the housing behind its lenses left out") - a new weapon model needs only the material name. The frame copy the glass reads is now made every frame a weapon with a lens is in view. Other players' and the NPCs' weapons get the same glass (no reticle, no enlargement).
- **Lenses after the upscaler** (2026-12-01, "make the aim visor sharp"; `glass.cpp` `glass_draw_lenses_hr`, `glass_lens_hr_target`, shader `glass_lens_hr.frag.spv` = `glass.frag` with `-DLENS_HR`, called in `frame.cpp` right after the DLSS / FSR dispatch). When a temporal upscaler writes an output of its own (DLSS, FSR 3, FSR 2; not TAA / TAAU, whose image is fed back) the lenses are not drawn in the FX pass but into that output, at its resolution: the screen rectangle they cover is copied (`GlassState::hr_copy`) and read as what is behind the glass, the projection is taken without the jitter, the gun's parts in front are found in the render-resolution depth. Before, the lens was a half-resolution picture the upscaler enlarged and could not follow (the magnified view moves faster than the world behind it). A sight's dot (a glowing part on a lens's axis within a metre of it - a red dot, a front post's lit tip - found by `load_gun`: `ViewmodelMesh::sight_dot`, logged) is then left out and the lens draws it itself, sharp, where it is, enlarged with the glass (reticle mode 2, `grass_params.w` its angular radius, `color.a` where on the axis). The upscalers' output images got `COLOR_ATTACHMENT` / `TRANSFER_SRC` usage for this. `VIBE_LENS_LOWRES=1`: the old way.
- **The matrices of a glass draw** (2026-12-11, the owner: "in the beach bar, from a certain position all glass is not see-through - a blue background; move a little and it is good"): `glass.vert` places a part by `model` and hands `glass.frag` the WORLD position; the shader projects world points (the bent line of sight, the mirrored one) with `prev_mvp` to read the frame copy, so that must be the view-projection alone. `glass_draw_part` (a looked-at part: every package glass within the near level) handed `vp * model` since packages are placed by their own frame (2026-12-10): the beach's glass then read the copy about 3.4 km off (its frame is a translation by where it stands) - clamped to the screen's edge, the sky, where that point lay ahead of the eye; the right picture where it lay behind (`cl.w` <= 0 takes the pixel's own place) - so it flipped with the way one looked. One rule now for both draws: `game::glass::draw_matrices` (`glass_panes.h`, tested in `tests/test_glass.cpp`).
- Hooks: `VIBE_LOG_GLASS=1`; `VIBE_TEST_GLASS_SHOTS=<n>[,<frame>[,<spread>]]` (n shots at the glass in front of the camera); `VIBE_TEST_GLASS_BREAK=<frame>` (that pane bursts); `VIBE_TEST_GLASS_BLAST=<frame>`.

## The launch pad's lights (2026-11-22)

`tools/rocket/make_rocket.py` writes `levels/city/places/launch_site/site.lights` (`kind x y z dx dy dz`): flood lights on the masts, steady red lights round the apron and on the tanks, flashing red ones on the tower. `rocket.cpp` reads them into `pad_lights_`; `fx.cpp` draws them: a flare (two billboards and a streak) and, at night, a soft beam for a flood; a glow for a red one (flashing: 1.5 s). Night is `env_->night` - `rt_.sun_pitch_deg` is not valid at night.

## Small things (2026-11-22)

- Aiming slows the player to 55 % (`player.cpp`, `aiming`).
- The laser and the muzzle flash start at the barrel's own muzzle (`viewmodel_muzzle_`, found from the weapon's vertices in `props.cpp`); the bolt is drawn from 1 m in front of it.
- **The laser is a straight ray (2026-12-01; the owner: "the laser goes in a parabola").** It was a physics body like the rifle's bullet: it fell under the world's 25 m/s2 (~6 m over 100 m at the default speed), carried the shooter's velocity, and its trail was bent from the barrel onto the flight line over the first 12 m. Now (`combat.cpp fire_projectile`, `Projectile::hitscan`) it has no body: its way is the aim line (eye -> crosshair, third person too), ended by `PhysicsWorld::raycast_shot` (what a bolt's layer meets) or a car (`car_shot_find`), range 600 m; the next update tests that way in 20 m steps with every test a bolt gets (people, players, bodies, glass, cars' windows, aircraft, voxel tower, water, trees, rails, the ground beyond the physics). The beam is one `TracerSeg` (`beam`) from the drawn muzzle as it was when fired (first person: the view x `body_fire_offset_` x `held_muzzle`; third person: the avatar's view x its fire offset - at the trigger `body_weapon_offset_` is still the lowered ready pose, pulled back toward the eye) to where it stopped, fixed in the world, coming up over its first 0.3 m, fading over `kBeamFade` 0.16 s. **Drawn piece by piece** (`beam_pieces.h`, the glow in `render_fx` - the only one drawn; `draw_tracers` too, though nothing calls it): each piece ~35 % of its distance from the camera long and as wide as that distance asks, at most ~8 px wide, and the part closer than 0.12 m in front of the camera cut away; a beam is not kept out of the first 2.4 m from the eye as a bolt's tracer is (in first person that hid it up to 2 m past the muzzle). One width for the whole line - from its middle or its far end - made a long beam metres wide where it passed the camera: the "almost screen-wide streak" (2026-12-01). The rifle keeps its ballistics. `VIBE_LASER_BOLT=1`: the old bolt. `VIBE_LOG_BOLT=1`: a `[laser] beam a -> b` line per shot with its distance off the aim line.
- Anti-air vehicles keep 45 m from the chapel (`aa.cpp`, `by_chapel`).
- Grass: a ray that looks nearly along the ground took too-small steps above the blade tops and gave up in the middle distance (a band without grass). It now advances by its height above the tops (`grass_raymarch.frag`, `g_above_top`).

### Gunfire and vehicle fires

[Vehicle hits](../../src/engine/vk_engine/car_shot.cpp) use the [panel and wheel traces](gameplay.md#bullet-impacts) for both player and traffic cars. A hit can dent paint, loosen a mount or puncture a tyre. A flat tyre loses grip and drags on the rim. Traffic brakes for punctures or severe heat.

Only the engine bay and low tank build heat. On a standard car the engine smokes after seven rifle hits to the bay and stalls after 25. Ignition takes 30 bay hits or 24 tank hits. The car's toughness increases those counts. The game estimates relative projectile mass from the cube of impact scale. Twelve shotgun pellets together contribute about 1.9 rifle rounds of heat.

Once lit, the fire takes about 16 seconds to reach the blast if left alone. More bullets still damage panels and wheels. They cannot shorten the timer. Fire crews can cool a burning car. A nearby explosion can accelerate the fire. The blast breaks windows and panels, scatters debris and damages nearby cars. The existing network packet carries flat tyres, heat and explosion state. Heat below ignition stays below the threshold after rounding.

Use `VIBE_TEST_CAR_SHOOT=<car>,<frame>,<what>,<n>[,0]` for repeated laser shots eight frames apart. Car -1 selects the nearest traffic car. Target 0 selects a tyre, 1 the engine bay and 2 the tank. The optional final 0 keeps the camera still. See [car damage tests](../../tests/test_car_damage.cpp) and [fleet checks](../../tests/test_car_hits.cpp).

## Roadside cafés

The map and radar mark all three stops with a cup. Poppy Cafe is on the east side of the
west ring at (-1827, 56, 175). Pine & Ember sits west of the power station access road at
(1188, 61.07, -2222). Tide Club overlooks the water east of the south highway at (2029, 33.92, 4810).

Each place has its own terrace, parking, collision, lighting and navigation. The paving
claims `clear road_posts` so that sign placement and the ring road's furniture leave the
driveway clear. The opposite verge keeps its rail and posts. Each one-metre strip across
the driveway carries the two heights used by vehicle physics. The floor is 13 cm above the
parking bays. The full building appears within 450 m and tableware within 125 m.

The `cafe 2` line in each navigation file reserves the first two chairs for a pair of guests
when the site wakes. Staff use the normal clerk and waiter roles. The remaining seats stay
available to visitors. Add these sites in the same order after West Court in `npc_world.cpp`
and `home.server.level`. The simulation assigns their IDs after the athletes to preserve
existing IDs. The full-island test covers the population limit and all three dining rooms.

Regenerate the meshes, parking paint, manifests, collision and seat locations with
`blender -b --python tools/roadside_cafes/make_cafes.py`. Then run `vibe_navbake levels/city/places/<id>`
for `poppy_cafe`, `pine_ember` and `tide_club`. After changing a terrace, run `vibe_roadbake`
and check the driveway profiles with `--tests=cafes,places,map,package,roadbake,server`.

## Bruna Fuel

The small unattended station is about 90 metres up Bruna Pass from the west ring, on the right when climbing. One double-sided dispenser sits between two drive-through lanes. The map uses the fuel symbol and `home.signs` requests an advance services sign. The prices and dispenser are scenery. Free-roam vehicles do not track fuel.

`levels/city/places/bruna_fuel/fuel.places` defines the terrace and the recessed bed below the paving. The access strips in `stop.col` follow the edge of `levels/city/world/bruna.route`. The shelter and lamps are part of the same package. Rebuild the three mesh files, paint, sidecar and manifest with `blender -b --python tools/gasstation/make_bruna_fuel.py`. It reuses the coastal station’s pump and its materials. Changes to the terrace require a fresh `vibe_roadbake` and `vibe_roadbake --check`.

The Bruna Fuel test in `tests/test_volcano.cpp` checks the lane clearances, canopy and transition to the pass. The terrain tests check the finished terrace, road clearance and the ground signature including the new site.

## The service station on the coast highway (2026-11-24)

### The station's shop: a new interior and its people (2026-12-26)

The owner: "people in the fuel station are when entering all standing still. also clipped in the bar" and "the shop at fuel station can have a upgrade. make it much nicer. different setup. make all objects high quality".

**The interior** is `tools/gasstation/shop_kit.py`, run by both station scripts after `forecourt_kit.py` (bodies, colliders, shelves, lamps, seats and spots into the main files; small parts into `detail.mesh`, zones `shop_s` / `shop_n`, within 38 m). One function makes one thing.

- West: six pairs of lit glass-door fridges. South: bakery and kitchen wall (two coffee machines, pastry case, warm case), the open chiller, magazines, the cash point. Middle: three low gondolas, the fruit table, the ice-cream chest. North: the coffee and pay counter of the shop's own brand GULL & GRAIN with espresso machine, pastry case, two tills, and a low unit that forms the queue. North-east: the cafe - six stools at a window board, a bench, two tables, two armchairs, a planter. Parcel lockers in the corner.
- The floor is slabs of stone, each cut from another part of the picture (`stone_floor`, UVs pushed through `UVQ`). The ceiling is battens and black profiles under the dark deck. The old ducts and trays (`services()`) now run over the diner alone.
- Lamps: `shop_lamps()` writes `lightin` lines - ten soft round ones for an even light, spots for the pools. Printed things: the lower half of `forecourt.png` (now 4096 x 4096), drawn by `tools/gasstation/shop_cells.ps1`; cells in `forecourt_cells.txt`. The kit divides by 4096, so sheet and BOTH meshes are made together.
- `mart()` first burns 11437 random numbers, what the old mart drew: everything made after it (outside) stays where it was.
- To look at it without the game: `blender -b --python tools/gasstation/preview_shop.py -- <folder> [view ...]` (`count`: triangles per material).
- After a change: `make_gasstation.py`, `make_station_detail.py`, `vibe_navbake levels/city/places/service_station`, `vibe_placepack levels/city/places/service_station --far 600`, then the tests `[station_shop]` and `[pkgside]`.

**Why everybody stood still.** Four causes, found by running the site in a test for half an hour with a player at the door:

1. *Two people in an aisle waited for each other for ever.* Near a player, people walk by the avoidance solver (`crowd_avoid`, the 64 nearest). Between shelves neither side is open, so it told both to wait, and nothing ended the wait. More joined behind them. Now nobody waits longer than one to two and a half seconds: he goes past with a shoulder turned (`Agent::tight` / `squeeze`, 0.40 m instead of 0.68 m apart), and after four seconds without the push at all. This holds everywhere people walk by the solver, not only here.
2. *Nobody had anything to do.* A visitor got one place at a shelf, stood there in a waiting stance and left; payers shared one point. Now there is a visit (`src/npc/npc_shop.cpp`): shelves or the coffee machine, the queue place by place, the till, perhaps a seat with a cup, out. Eight of the station's locals make such visits, one works the coffee counter. A shot cashier is replaced.
3. *A few walked through the shelves.* A path that ended short was finished in a straight line, whatever stood there; and `keep_apart` could push a body into a counter. Now a path that ends more than 3 m short is not taken, a straight step is asked of the mesh first (both: the station's site only), and nobody near a player is pushed off the mesh. Off the mesh (his curve rounds a corner a little outside it) he keeps to his curve, and nobody begins on a place somebody else has.
4. *A taken stool stopped people for good.* Somebody seated never moves, and "stand still" counted as a way that is open: whoever had to pass close by a sitter stood there until the sitter left. A squeeze now passes sitters closer too

**In the site file**: spots `browse` (aim: what is looked at), `brew`, `queue` (in order, the first at the till), `cashier`, `barista`; seats `cafe` (stool), `lounge` (soft chair, from the front) and `bistro` (chair at a table, from the side). A site without `queue` spots keeps the old behaviour.

**Tests** (`tests/test_station_shop.cpp`, `[station_shop]`): every place, node and link is clear of `gasstation.col` + `detail.col` and can be walked to; four crowds of ten minutes each with nobody more than 3 cm in a box, nobody stuck, people queueing, sitting, coming and going. `[station_shop_look]` (hidden) prints who does what; `VIBE_SHOP_TEST_DIR` points both at another layout's files.

**The forecourt's things, made again (22 December 2026).** The owner asked for richer models and textures. `tools/gasstation/forecourt_kit.py` now makes the pumps, islands, canopy trim, bins, bollards, light masts, price sign, air and vacuum posts, chargers, ice freezer, gas cage, newspaper boxes, benches, picnic tables, parasols, vending machines, waste store and the worn ground.

- Both station scripts run this file. Each function makes one object: its body goes into `gasstation.mesh`, its small parts into `detail.mesh`. Change an object there, then run both scripts.
- The colliders are the old ones, so the baked navmesh still fits. If `gasstation.col` changes, rebake it.
- Everything printed comes from one sheet, `levels/city/places/service_station/tex/forecourt.png` (texture slot 72, materials `f_print` and `f_printlit`). `tools/gasstation/make_forecourt_tex.ps1` draws it; `forecourt_cells.txt` lists its cells. All names on it are invented.
- Paint, plastic, cloth and concrete (`f_*` materials, texture index -73 to -76) are in `shaders/forecourt_finish.glsl`.
- After a change, remake the far model: `build/vibe_placepack.exe levels/city/places/service_station`.

Asked for at the place the player was looking at: a fuel station and a restaurant, modelled in Blender, in high detail, with its own textures. It stands on the meadow west of the highway, 300 m north of the launch pad: the middle of its plot at (1620, 41.8, 545), the road along its east side.

```
blender -b --python tools/gasstation/make_gasstation.py   ->  levels/city/gasstation/gasstation.mesh, .col, .blend
```

- **The model** (`tools/gasstation/make_gasstation.py`, 204,000 triangles, one group per material `g_*`): a 54 x 72 m plot - asphalt forecourt under a steel canopy on four columns, two pump islands with two dispensers each (displays, card readers, three nozzles and hoses a face), a sloped apron to the road, a price pylon; one long flat-roofed building with a food mart (three shelving runs with end caps, six drinks fridges, an open chiller, pallet displays, a counter with till and a wall of small goods, a coffee bar) and a diner (seven booths at the windows, a counter with ten stools and a back bar, round tables, a kitchen behind a pass with range, griddle, fryers and hood, wet rooms, a jukebox); outside: parking bays with wheel stops, two car chargers, air and vacuum, ice, propane, newspaper boxes, benches, planters, a picnic terrace with parasols, a bin store, four light masts, roof plant, a rooftop DINER sign. Lettering is geometry (`text()`: Blender's font turned into triangles), not a texture. The same helpers as `tools/office/make_office.py`; small disorder from one seeded `RNG`.
- **`gasstation.col`**, written by the script: `box` (208 colliders), `light` (20), `shelter` (the building, its awning, the canopy), `nograss` (the plot and the apron), `pad` (paved ground a car drives on: the asphalt, the pavers, the apron in six strips that follow the road's slope). `place_gasstation()` in `rocket.cpp` reads all of it; nothing about the site is typed into C++ but its place.
- **Its place and its ground**: `kStationX / Z / H` and `kStationRect` in `terrain.h`. The plot is a level terrace in the landscape formula: `wm_station()` in `shaders/world_map.glsl` and `wm::station()` in `terrain.cpp` (keep in step, as `wm_pad`). The rectangle's blend to the natural ground is 22 m on three sides and 5 m toward the road, so that the ground under the road's centre line - which the road takes its height from - is untouched. The woods' mask leaves the plot out. The river's bank and the road's bank still cut into the terrace's edge: a concrete retaining wall goes down 9 m round the plot.
- **Textures**: slots 37..42 (`kTexStation`; `kTextureCount` is 43 in `vk_engine.h` (as `kTerrainMatCount` 36), `cube.frag`, and `kRmTextureCount` in `terrain_raymarch.frag` and `wm_cache.frag`): brick, asphalt, checker tile, ribbed cladding, pavers, wall tile - `levels/city/gasstation/tex/*.png`, 1024 px, made with an image model (0.75 credits each); loaded with the pavilion's in `world_textures.cpp`, normal map and height from the picture's light and dark. Materials: the `g_*` rows of `kMats` in `rocket.cpp`. Emissive `g_*` materials are lit by day (signs, displays, room lights), like the pavilion's.
- **Light inside by day**: the rooms' lights (those under 3.2 m, in the building) are `station_lights_`: by day the six nearest the eye are real lights within 110 m (`descriptors.cpp`), as the pavilion's.
- `VIBE_LOG_LOOK=1` (new): logs once the ground point the camera looks at, the ground's heights round it and the highway beside it - what was used to place this.

Looked at (1280 x 536, 14 h): from the player's own pose, from the road north and south, from above, at eye level on the forecourt, inside the diner and the mart. The frame at the station from the road, 3440 x 1400: 12.1 ms (the mesh pass 0.45).

Not done / not checked: night (a capture at "21.5 h" came out as day - the test's clock was held); driving a car in over the apron and the highway's shelf beside it (the pads are registered, not driven on); the doors are open doorways (no leaves that move); rain inside the roofed parts; the plot from the river side below the retaining wall; multiplayer.

### The mart's goods (2026-11-27)

The shelves are filled with real products instead of coloured boxes. Everything is invented: no real brand, logo or product.

```
blender -b --python tools/shop/make_goods.py   ->  levels/city/shop/goods.kit (1.0 MB), goods.png + goods_h.png (4096 x 4096)   (8 s)
blender -b --python tools/gasstation/make_gasstation.py   ->  ... + levels/city/places/service_station/gasstation.shelf
```

- **The kit** (`tools/shop/make_goods.py`, numpy only; deterministic): 130 SKUs in 22 categories. They are cereal (3 sizes), snack and small boxed goods, drink cases and shipping cartons; soda and tall cans and food tins; jars; water, soda, oil and wine bottles; gable-top milk and juice cartons; pillow-shaped bags of crisps; sweets; small generic packs; books and magazines; spray bottles and jugs (cleaners, motor oil); and ice-cream tubs. Each SKU has three levels. Boxes are 12 triangles at every level. Turned shapes have 14 / 8 / 6 segments, and their coarsest level is a capped cylinder. Bags are a 6 x 7 / 3 x 4 grid, then a box. Summed over all SKUs the levels are 10.8k / 5.8k / 2.1k triangles. File `GDK1`: per SKU a name, category, size and 3 x (vertices pos/normal/uv, indices). The axes are x width, y up and z front; v = 0 is the top row of the picture.
- **The atlas** (texture slot 47, `kTexGoods`; `kTerrainMatCount` 41, so every `kTextureCount` / `kRmTextureCount` / `LP_TEX_COUNT` is 48). It is painted in numpy: 512 px cells for big SKUs and 256 px for small ones, 49 of 64 blocks used. A box is a net (left, front, right, back in a row; top above the front, bottom below it). A turned shape is a band whose rows follow the profile, plus top and bottom discs. Caps and handles read one solid swatch. Fronts carry an invented name, a flavour line, a picture made of shaded ellipses, a badge and a weight. Sides carry a nutrition table, grey text lines and a barcode; tops and bottoms are printed too. Letters are stroke glyphs drawn by distance, and text under 8 px becomes grey bars. `world_textures.cpp` builds the normal map from `goods_h.png`, which holds paper grain, crimped seals, creases and cardboard flutes.
- **Shelf data** (`gasstation.shelf`, written by `make_gasstation.py`; game space from the station's origin): `shelf <kind> <front edge a> <front edge b> <facing x z> <depth> <clear height>`. There are 112 lines. Kinds and what they hold:
  - gondola levels `snacks` / `grocery` / `auto` (by aisle): mixed goods for each aisle;
  - `fridge`: drinks;
  - `endcap`: cases and big boxes;
  - `wall` (behind the counter): small packs and sweets;
  - `rack` (counter front): sweets;
  - `clip` (the stand): one bag per hook, shrunk to fit;
  - `pallet`: cases in layers;
  - `chest`: ice-cream tubs;
  - `stack` (new: back stock on the floor by the service door, two colliders): shipping cartons in columns.

  The station script no longer models those placeholder goods. They go through `gbox` / `gcyl` / `gobox`, which draw nothing but keep the seeded RNG calls in the same order, so the rest of the station is unchanged: `.nav` is identical, and `.col` only gained the two stacks. The station mesh went from 204k to 123k triangles.
- **Engine** (`vk_engine/places/shop_goods.cpp`, `state/shop_goods.h`; `shop_poll` in game_loop next to `rockf_poll`, `shop_parts` in `mesh_parts_now`, `shop_destroy` with the castle meshes).
  - **Fill** (once, a hash per shelf): along each front edge it picks a product of the shelf's kind that fits. Runs are 2 - 6 facings (3 - 8 on the wall and rack). Shelves are up to 3 rows deep, 6 for thin things. Small boxes and tins stand two high where they fit. Now and then a front product is missing (5 %) or turned (4 %). Bulk areas are filled in columns and layers, with the top layer partly empty.
  - **Draw**: the shared SKU meshes are merged into one mesh part per 3 m cell of the mart (CPU instancing). The level for the whole mart goes by the eye's distance: 0 within 30 m, 1 within 120 m, 2 within 400 m, with hysteresis. Back rows always use the coarser levels, and level 2 drops them. A new level's parts are made one a frame and then swapped in; the old parts are freed after 12 frames.
  - **Look**: textured by uv like any static mesh part, and kept clean of the ground paste (`shop_owns`, as the cars are). Home's chart only.
- **Hooks**: `VIBE_NO_SHOP_GOODS=1`, `VIBE_LOG_SHOP=1` (shelves per kind, level changes). The start-up line `[shop] goods: ...` gives the counts.
- **Measured** (log): 8929 products on 110 shelves, 5597 of them behind the front row, in 33 parts. Triangles per level are 436k / 318k / 54k; level 0 is made in under a second, one part a frame. **Looked at once**: down the aisle from the door, where the shelves, end caps and labels read well. **Not checked**: frame time, the fridges' contents through their doors, the wall behind the counter, the clips, chest and stacks close up, levels 1 and 2 from outside, and night. Level 0's triangle count is high, because front rows of turned shapes have 14 segments; if it costs, lower the segments in make_goods.py.
- **A level per bin** (2026-11-27, `shop_goods.cpp`, `state/shop_goods.h`): measured inside the mart at (1604.5, 42.05, 561.6) looking down the aisle, one run each (1280 x 720 test window, other sessions' work on the GPU so passes swing): `w_castle` (the static mesh pass the goods draw in) 0.98 ms with the whole mart at level 0 (436k triangles), 0.17 ms with `VIBE_NO_SHOP_GOODS=1`. Now each 3 m bin has its own level by the eye's distance from ITS box - 0 within 5 m, 1 within 12 m, 2 beyond (front rows only), hysteresis 6.5 / 14.5 m; none 400 m from the mart. A bin's level is merged when first wanted (one a frame, nearest first; meanwhile the nearest level that is there is drawn) and given back after 600 frames unused; the drawn parts are copies of the bins' level parts. Same view after: 33 parts (12 at level 0, 11 at 1, 10 at 2), 244k triangles, `w_castle` 0.20 ms. `VIBE_LOG_SHOP=1` logs the per-level split when it changes. Not checked: the level pops while walking, from outside, the shadow / traced cost on its own.

### Fine detail and music (2026-12-03)

```
blender -b --python tools/gasstation/make_station_detail.py   ->  levels/city/gasstation/detail.mesh, detail.col
blender -b --python tools/music/make_music.py [-- rock country ballad twist radio]   ->  assets/music/*.wav, playlist.txt
```

- **A second model layer** (`tools/gasstation/make_station_detail.py`, 80,900 triangles, 146 groups; it runs the head of `make_gasstation.py` for the helpers and measures). Every triangle goes to a group `<zone>.<material>` by where it lies; `detail.col` names the ten zones with their box and the distance each is shown from: the diner's and the shop's two halves 38 m, the walk's two halves 70 m, the two lots 80 m, the forecourt 95 m, the back 50 m, the signs of light 150 m. In the diner: the jukebox (arches of light, records, title strips, buttons), stitched booths with coat hooks, table selectors, tent menus, vases, placemats and cutlery, mugs, a pie case, coffee pots, a ticket rail and heat lamps at the pass, three menu boards to be read from the counter, pendant lamps, words of light, gold records, restroom and EXIT signs, an extinguisher. In the shop: a magazine rack, a lottery stand, a tobacco gantry over the till, the radio, condiment pumps, price boards, hanging offers, shelf price tickets, mirrors and cameras. Outside: pump numbers under the canopy, oil racks, no-smoking signs, an air / water / vacuum corner, cones and tyres, two vending machines, a payphone, a pavement board, bollards, a bicycle, light tubes under the awning and words of light in the windows. Small lettering is `lab()`: the font as one flat layer at a low curve resolution (the price of `text()` with depth is five times that).
- **The game side** (`levels/city/code/station_detail.cpp`, `stdet_*`; the quarry's pattern): `detail.col` is read at start-up (zones, ten colliders, where the two sounds stand). The model is read on a worker when the player comes within 170 m, made into parts four a frame, freed beyond 230 m; a zone's parts are in `mesh_parts_now()` (so in the draw and in the ray scene) only while the player is within its distance, and leave at 1.15 x that. From the highway at speed nothing of it is drawn but the signs of light. Colours it needs are in rocket.cpp's table (`g_c_*`, `g_neon_p`).
- **The music** (`tools/music/make_music.py`: numpy only, no samples - plucked and struck strings as sums of partials, an organ, sung "ooh"s as formants, drums from noise; each tune levelled to -16.5 dBFS RMS, a room, a little tape saturation and crackle; 24 kHz mono). Four records for the jukebox - Drive-In Boogie 110 s, Two-Lane Sweetheart 124 s, Blue Plate Moon 115 s, Coast Highway Twist 99 s - and one for the shop's radio, Aisle Five Bossa 71 s, band-limited to 250 Hz - 3.8 kHz in the file. 24.9 MB together, read when the player is within 200 m and freed beyond 320 m. `playlist.txt` says which file plays where: another tune is a line there.
- **Generated tracks since 2026-12-10** ("make high quality music in the fuel station"): the diner loops `station_diner.ogg` (100 bpm, 80 bars, 192.0 s) and the mart `station_shop.ogg` (112 bpm, 84 bars, 180.0 s) - generated tracks made seamless stereo loops by `tools/music/bar_day_track.py --for jukebox|radio` (the beach bar's tool: beat-aligned cut at whole bars, the next bar laid over the first, -16.5 dBFS RMS; it writes the `<where> <file> <lead> <loop> <title>` line of `playlist.txt`). The game cuts the loop out and mixes it down (`station_music.h mono_loop`) and plays each from a ceiling speaker at the middle of its room: the room is the package's `zone diner_*` / `shop_*` boxes widened to the building's `shelter` (gasstation.col) and split between them (`stdet_init`; no new data). `station_music.h room_share` keeps the music in its room on top of the spatialiser's walls (both rooms are one roof to it): the other room -20 dB, out of a door -9 dB fading to nothing 10 m out; constants `kSpeaker*`, `kDinerLevel`, `kMartLevel`. Measured (`VIBE_LOG_STATION`, what reaches the ear): in the mart 5 m from its speaker -24 dBFS, open to 8 kHz, the diner's -56; in the diner 4 m from its speaker -23 dBFS, the mart's -56; outside the mart's door (3 m out) -59 dBFS at 540 Hz, the diner's -86; at the pumps nothing. With it `sound_env.cpp`: a source under the listener's own roof is not "in a room the listener is not in" (`Env::roof`) - the mart is too wide for the room test from the middle of its floor while its ceiling speaker passed it, and the music was muffled to 540 Hz in its own room. The old synthesised records stay in the folder (the beach bar's fallback uses one); with one record the jukebox has no NEXT RECORD prompt.
- **How it is heard** (`engine/station_music.h`: `RecordPlayer`, read on the audio thread - records in turn, 1.6 s between two, the first again after the last; constants `kJuke*` / `kRadio*`). Both are streams of the one spatialiser (`stream_start` / `stream_update`), so walls, distance and the room's echo are the same rule as every other placed sound. Measured with `VIBE_LOG_STATION` (gain is the spatialiser's, before the record's own level):

  | where | jukebox | radio |
  |---|---|---|
  | in the diner, 7 m from the jukebox | -4.1 dB, low-pass 5.5 kHz | -25.5 dB, 2.0 kHz (through the party wall) |
  | at the diner's counter, 10 m | -6.5 dB, 6.7 kHz | -27.8 dB, 2.2 kHz |
  | in the shop by the till, 5 m from the radio | | -15.5 dB, 3.3 kHz |
  | in the shop's aisles | -13.2 dB, 5.1 kHz (17 m, through the open doorway) | -22.9 dB, 2.9 kHz (10 m) |
  | under the canopy, 30 m | -35.3 dB, 0.49 kHz | -46.9 dB, 0.5 kHz |
  | the forecourt's far side, 40 m | -41.0 dB, 0.49 kHz | -53.4 dB, 0.47 kHz |
  | 300 m | no voice (beyond 130 m / 45 m neither is played, beyond 320 m the files are not in memory) | |

- **E at the jukebox** (within 2.4 m, facing it; `stdet_use` in the use chain, the prompt and the record's name in `stdet_hud`): the record fades in 0.35 s and the next begins. Not sent over the network: each player's jukebox plays its own record.
- **Cost** (gpu-passes, pairs taken one after the other with and without `VIBE_NO_STATION_DETAIL`, on a machine other work was running on - sums moved by several ms between two runs of the same view): in the diner `w_castle` 0.15 -> 0.28 ms and `d_solid` 0.06 -> 0.19 ms, sum 8.9 -> 9.6 ms; under the canopy 40 m from the building the difference was inside the noise (sum 15.7 without, 14.4 with); 300 m off the model is not in memory.
- Hooks: `VIBE_NO_STATION_DETAIL`, `VIBE_NO_STATION_MUSIC`, `VIBE_LOG_STATION` (a line a second for each sound: record, distance, gain, low-pass, how much is blocked, level in the ear; and what streams in and out), `VIBE_STATION_DETAIL_ALL` (every zone from anywhere within 170 m), `VIBE_TEST_JUKE_SKIP=<seconds>` (the next record every so often). Tests: tests/test_station_music.cpp.
- Not done: nobody has listened to the tunes (they were made and measured by numbers only); the people of the station do not use the jukebox; the detail has no LODs of its own (the zones' distances are its cull).

## The station joined to the road, flicker, height maps (2026-11-24)

- **The driveway.** The station stands 4 m further west than first built (centre x 1616, `kStationX`). Between the forecourt's edge (`kStationEdge` 1642.6) and the road's verge the ground is one ramp, the same rule in `highway::ground()` (highway.cpp) and `rm_highway` (terrain_rm_noise_road.glsl): the station's level at the edge, the road's own surface at the verge. The model carries a flared mouth over it (kerbs, lines, give-way dashes; `mouth()` in make_gasstation.py). No street lamp stands in the mouth (highway_furniture.cpp).
- **The road's line must not see the station.** The route is planned from the natural ground; with the terrace in it the road moved 20 m east. `highway::build` runs with `world_ground_without_station(true)` (terrain.h).
- **No relief under the paving.** `rm_ground_detail` (terrain_rm_heightfield.glsl) fades the close-range relief to nothing inside the station's rectangle: stones stood up through the asphalt.
- **Flicker = two faces in one place.** Fixed in the script: paint 2 cm over the asphalt, coloured bays 1 cm, pump bands and screens proud of the body, the canopy's sheet under the fascia's top, corner piers that share no face with the end walls, tile linings in front of the plaster, bands as strips round the edge instead of lids. Rule for new models: nothing coplanar - lift or inset by a centimetre at least.
- **Height maps.** `tools/gasstation/make_maps.py` writes `brick_h.png`, `checker_h.png`, `subway_h.png` (joints low). world_textures.cpp: a `<name>_h.png` beside a station texture replaces the brightness as the height the normals come from. There are no roughness or occlusion maps, and meshes have no parallax.
- `VIBE_LOG_LOOK=<metres>`: the grid step of the logged ground heights.

## The castle lane: one lane of asphalt along the river, its bridge, rocks and car park (2026-11-25)

**What it is.** A second road line (`highway.cpp build_castle_lane`, line 1; 1.85 km): off the coast road south of the river's mouth (the far side of the highway bridge from the service station), west along the river's south bank, over the river on its own bridge 1.3 - 1.4 km in, along the north bank, up the little valley east of the knoll and into a car park on the knoll (`terrain.h kCastlePark`, 100..126 x 324..346), 50 m from the stone bridge's far end. Steepest 13 %.

**How its line is found.** From the river's own course (`terrain.h world_river_course`, `world_river_wander`): a station every 8 m of the river; on the chosen bank, the first place outward from the channel where the natural ground stands 5 m over the water, a few metres back from there, smoothed; pushed further out wherever it would stand on wet ground. So it sits on the bank's shoulder with the least earthwork. The crossing and the last climb are given points. Then a road's curves (20 m least radius) and a road's profile (the ground, smoothed, no steeper than 13 %, straight from bank to bank over the water).

**Roads of different widths** (`highway.h add_line(..., width)`; `Line::k`). A road of width w is a highway's cross-section w times as large: asphalt to 5.5 w, verge to 8 w, cut and fill met at 30 w. The lane is 0.364 (4 m of asphalt). **Distances are in the road's own measure** (metres / width) everywhere - `nearest()`, `distance()`, the baked field - so 5.5 is the asphalt's edge on any road and nobody who asks "is this on the road" needs to know its width; the field's spare byte (b.a) carries the width for what is laid out in real metres (`rm_hw_width`, used by `rm_hw_asphalt`: a lane has one pair of wheel tracks, an edge line each side, no centre line). "Nearest" is by that measure too.

**Bridges on any line** (`g_spans`: line, from, to; `span_count / span / point_on`; `bridges.cpp place_bridges` builds each as wide as its road - a lane's has a kerb, railings, piers every 22 m, no walkway or lamps). `deck()` answers for all of them.

**Inside the home tile** the ground is the baked height map. `world.cpp` cuts a road's shelf into it BEFORE the baseline is taken: the shader makes the shelf from the field and adds (bake - baseline), so a shelf cut after the baseline would be there twice. `Road::with_highways` makes the old castle road's `distance()` answer for the lane too (trees, rocks, tufts keep off both); the grass mask is cleared along it (`terrain_textures.cpp`).

**Rocks** (`bridges.cpp place_lane_rocks`): where the natural ground 7 m out lies more than 2.2 m under the road, three rows of boulders from the verge down the slope (2078 of them), made from the line by rule, in 120 m meshes, boxes for a walker. Not on a bridge, not on a road.

**The car park** (`rocket.cpp place_castle_parking`; terrace in `world.cpp`): 26 x 22 m, bays along both long sides, a kerb, two lamps, a P board, the gate in the north side where the lane arrives. The terrace lies 45 cm UNDER the slab's top - level with it, the ground's close-range relief and grass stood up through the asphalt - except under the lane where it comes in. No trees or tufts on it (`veg_zones.cpp`).

**Its bell mouth (2026-12-10, agent "world1"; the owner: "the road ending at the car park for the castle bridge is not a nice connection - must really be nice")**. Before: the lane's line ended 1 m into a 3 m box of MESH asphalt as wide as the gate, lying 3 cm over the ground's road - a lip, the field's fan of wheel tracks drawn on it round the line's end, a straight 6.8 m slot between two kerbs, and the relief of the terrace standing up through the slab in patches (`world1_r1_s5.png`). Now: (1) a `Junction::kEnd` record at the slab's east edge with a BELL MOUTH (`highway.h` `flare`, `kLaneMouthR` 3 m, `end_mouth_out` - the rule; `road_field.glsl rm_hw_ad` kind 7 - its twin): the ground draws the lane on to the slab and 1.6 m under it, widening with a quarter circle each side from its own edge 3 m out to 2 + 3 m from its axis at the slab; its verge follows the curve; the edge lines end where the widening begins; the slab's asphalt beyond is open paving (no fan). (2) The apron box is gone; the slab's edge DIVES under the ground's road (`fit_at_joins` on the slab - `road_joins` "castle_gate", `join_shots.cpp` names the record "castle"; the plain `lane_end` join is no longer listed). (3) The east kerb's opening is the mouth's width (10 m), and the kerb TURNS OUT of it along each quarter circle, falling to nothing where the lane's own edge begins (10 segments a side, boxes for walkers where it stands over 6 cm). (4) The ground under the mouth and under the slab's edge strip lies at the road's level, the knoll eased to it over 3 m (`world.cpp`, after the terrace); and no close relief under the slab (`terrain_rm_heightfield.glsl rm_ground_detail` with its twins `terrain.cpp`, `ground_close.h`, as under the service station's paving). `VIBE_NO_ROAD_END=1`: no record (the road ends round under nothing - the apron is not coming back).

**Tool:** `VIBE_DUMP_MAP=<file.ppm>[,x0,z0,x1,z1[,metres per pixel]]` writes a plan (heights shaded, 10 m contours, steep ground brown, water, every road) and logs each line's length, steepest grade, bridges and - for a small plan - the heights every 25 m. `build/trshot/ppm2png.ps1` turns it into a PNG. This is how the route was laid out and checked. `VIBE_NO_LANE=1`, `VIBE_NO_LANE_ROCKS=1`.

**The junction with the coast road** (2026-11-26; `highway.h Junction`, `highway.cpp ground() / junction_lane_h / junction_ad`; shader `terrain_rm_noise_road.glsl rm_jn_*`, `rm_hw_ad`, `rm_hw_jn_surface`; record in `scene.hw_jn[4]`, written by `highway_field.cpp`). The field holds one road per texel, read bilinearly; where two roads meet the read mixes unlike texels - torn markings, a streak of "road" where a +40 and a -40 average to zero, each road's lines running onto the other. So a junction is not left to the field. Rule: (1) round the junction the field holds the highway ALONE (`bake` leaves the lane's texels out for its first 35 m) - its surface, markings and wear run through untouched; (2) the lane is worked out from a record (the point J on the highway's centre line, the way the lane leaves, its heights every 8 m; the lane is laid straight for its first 56 m so that this is exact) and laid OVER the highway's ground: nothing of it inside the highway's asphalt, all of it 8 m beyond - one surface, the CPU's `ground()` by the same formula; (3) the paving is the union of the two roads with the corners rounded to 4 m (`kJnFlare`; `distance()` answers "paved" there too: no grass in the mouth); (4) 41 - 46 m out the lane is handed back to the field. Paint: the highway's edge line is broken across the mouth (1 m of every 2), the lane's edge lines end at a stop line (a bar 45 cm wide, 4.80 - 5.25 m from the highway's centre line). `rm_hw_dh` also drops a distance read between texels of both signs that are all far off (two roads, not one centre line). Furniture (`highway_furniture.cpp`): a stop sign (`stop_sign`: octagon, the word built from bars, galvanised post; boxes for cars and bolts) on the lane's right 7.5 m from J, made with the stretch the junction lies in; no lamp or reflector post in the mouth (the lamp moves along), no guard rail across it if the lane left on the seaward side. Log: `highway: junction at ...`. `VIBE_NO_JUNCTION=1`: the field alone, as before. To add another junction: the record is one; a second needs `hw_jn` to become a list.

**Looked at** (1280 x 536): the junction, a bank stretch with its rocks, the bridge from the side and along its deck, the surface close by, the car park from above and from the lane. **Not done / not checked:** driving a car along it (the vehicle's ground and the deck query are the generalised ones the coast road uses, but nobody drove it); no guard rail, signs or lamps along the lane; NPC cars do not use it; no unit test (highway.cpp is not in the library the tests link - the map dump's figures are the check); night.

## Station and NPC fixes of the same round (2026-11-25)

- **Painted bays flickering against the asphalt**: 1 - 2 cm apart was too little from a distance. Coloured bays are 3 cm over the asphalt, lines and letters 5 cm (make_gasstation.py).
- **The open side toward the river**: the retaining wall goes down 45 m (`WALL_DEEP`), not 9.
- **Tiling of plain surfaces from a distance** (`cube_main_surfaces.glsl`, static mesh branch; slots 38 asphalt, 28 and 24 concrete): once a repeat is under a few hundred pixels the texture goes over into its mean colour, modulated by the same texture read 7 and 34 times larger and turned. Not for patterned textures.
- **How a person walks** (`npc.cpp`, "HOW A PERSON WALKS"): it goes the way it faces, turns at a person's rate, slows through a turn, picks its speed up and lets it go, cuts corners; turns to a seat and sits down over half a second; steps out of it. Before: full speed from the first step straight at the target while the body swung round (sliding), corners on a point.
- **Head up** (`npc_world.cpp`, `VIBE_NPC_UPRIGHT`, default 0.42): the soldier's walk is hunched over a rifle; an NPC's spine, neck and head are raised through the animator's aim pitch, more the faster it walks.

- **Found before hand-over:** the stones were first put in `world_.aabbs`, each a static body in the physics world; with them the body table (2048) was full and the home tile's ground body failed to be made (`[jolt] heightfield body create failed`). They are now `lane_rock_cols_`: added to the walker's colliders near him (props.cpp) and to a car's obstacles (jeep.cpp), not bodies. Watch `Jolt: N static bodies` in the log when adding many small solid things (1343 now).

- **The lane was not level inside the home tile; its stones hung in the air (fixed 2026-11-25, same day).** A saved sculpt (`assets/level1_heights.bin`) is taken in after the baseline is captured, as "saved - baseline" added back. The shelf had been cut into the heights before the baseline, ahead of that load - so the saved land, which has no road in it, came back as a difference from a baseline that had one, and took the shelf out again. The shelf is now cut after the sculpt is loaded, into the heights AND the baseline (`world.cpp`, beside the river's cut into a loaded sculpt). Rule: anything the shader makes by formula and the bake must also hold goes into both, after every load.
- **What stands under the lane's edge** is now set on the ground as it is drawn (`sample_terrain_height` inside the home tile, the formula with the shelf outside it): three stepped courses of concrete blocks (1.5 x 0.9 m, texture slot 24) from the verge down the slope and a row of boulders at the foot - 1896 blocks and 632 stones. `[lane]` in the log counts them.

## The station's life, round two (2026-11-25, v0.4.0)

**More to do (animation).** Clips made with HY-Motion (docs/animation/actions.md), played by `npc_world.cpp` "WHAT IT PLAYS":
- `npc::View::style` (new; on the wire in the upper bits of the act's byte, wire format 4, protocol 6) says how somebody sits, stands or works. Sitting: 1 at the bar (`bar_sit`, `bar_talk`), 2 eating at a table (`table_eat`), 3 talking at one (`table_talk`) - from the seat's kind. Standing a while: `look_crossed`, `look_hips`, `look_phone`, `look_far`. Working: 1 a cashier (`cashier`, `cashier_take`), 2 at a pump (`fuel`), 0 `till`.
- A seat's clip is played with the model standing on the floor in front of the seat and the hips warped on to it for the whole loop (`action_warp_full`); the floor is `kSeatHeightCm` under the seat's top (45 cm, a bar stool 75).
- **Ways of walking**: `look % 8` - 1 brisk, 2 tired, 3 hands in the pockets, 4 at a phone, the rest the plain motion-matched walk. The clip is played in place (`action_in_place`: its own travel left out, the NPC engine moves the body) at the rate the body really moves; the NPC engine walks each at that clip's pace (`npc::kPace`).
- **Soldiers on the run**: `npc::World::set_run_path` + role Runner, pose `Run`: two squads of six, two abreast, there and back along the coast road's edge from the launch pad and up the castle lane to the car park (1970 m). They carry their rifles and use the motion-matched run. `VIBE_NO_RUNNERS`.
- Not changed: the driver's pose (hips on the seat from the car's file, hands on the rim by IK). A `drive` clip was made and is in the set, unused.
- **Round three (2026-11-25, stopped half-way; docs/animation/actions.md "At the wheel" and "Round three")**: the driver and whoever sits beside him are fitted to the car itself (`CharacterAnimator::seated` with `CharacterAnimationInput::SeatExtras`, filled by jeep.cpp `jeep_seat` / `jeep_seat_feet` from the car file's `hip_driver`, `pedal_gas`, `floor_y`, `foot_rest`, `seat_back_deg` - measured from the car models); the diner's chairs face their tables (make_gasstation.py; they stood with their backs to them); people who stay take turns between clips (`npc_world.cpp` "WHAT IT PLAYS"). Hooks: `VIBE_NPC_CAM=<who>[,<metres>[,<degrees>[,<height>]]]` (the eye beside somebody: bar, table, eat, talk, counter, look, walk, walk<0..7>, run, driver, id<n>; with `VIBE_TEST_HOLD`), and `VIBE_LOG_NPC` now also says what each shown body plays (`plays: ...`). Test: tests/anim/test_animator.cpp "at the wheel the body is fitted to the car's seat, wheel and pedals".
- **Life layers (2026-11-25; docs/animation/actions.md "Life layers")**: nobody is the same picture as the next. `src/anim/person_style.h` makes somebody of a number (`person_style(id)`: where in a loop they start, pace, left for right, posture, breath, restlessness); `src/anim/life_layers.cpp` puts on top of whatever made the pose (locomotion, an action clip, the seat) in a fixed order: posture (additive) -> a clip over part of the body (`layer_clip` + `LayerMask`, eased by the animator) -> breathing and weight shifts -> a gesture or fidget (`Gesture`: one arm solved to the head, the neck, the wrist, a wave) -> the look (head, neck, chest, eyes to `look_at`, limited from the chest) -> and only then the fitting (feet, the seat's hips, hands). Inputs: `CharacterAnimationInput::individuality`, `life_on_clip`, `look_weight` / `look_id`, `fidgets` / `fidget_arms`, `gesture` / `gesture_seq`, `layer_clip` / `layer_mask`, `action_mirror`. The round-three clips are all made and cooked (41 action clips). `npc_world.cpp` ("WHO IT IS", "COMBINED", "THE LIFE LAYERS") gives the station's people their style, a second clip part of the time, what to look at (the player, a passing car, who is talked to, the plate) and a wave. Hooks: `VIBE_NPC_NO_LIFE=1`, `VIBE_NPC_GESTURE=<1..5>`; `VIBE_LOG_NPC` "plays:" lines name the second clip, the gesture and the head's turn. Tests: `tests/anim/test_animator.cpp` tag `[life]`.

**Shooting them.** `npc_bolt_hits` (combat.cpp calls it beside `mp_bolt_hits`): a bolt against everybody on foot or on a seat. A hit: blood (`spawn_blood`: mist, drops that fall and leave stains for two minutes - fx.cpp, fx_ribbon.frag kind 7), the body drawn for that person is handed to the physics as a ragdoll (`corpse_spawn`, as for a killed player), and `npc::World::kill` takes the person out of the NPC world: their car leaves without them, and 75 s later somebody new walks on to the site (a soldier is not replaced). For every player: see "NPCs and every player" below.

**Blood as a liquid (2026-12-01; npc_hits.cpp "BLOOD", fx.cpp, fx_ribbon.frag kind 7).** Owner: "blood is sometimes stuck in the air ... low res ... dynamic fluid". THE FAULT: the drops' ray saw the physics' CORPSE layer - the ragdoll's capsules (the spray flew into the body made a frame later), the kinematic car boxes round a body (moved with the car, removed later) - and a splat that landed there stayed in the air when that moved or went. RULE: blood lands only on what does not move (`PhysicsWorld::raycast_static`: NON_MOVING + VOXEL) and on `people_ground` (pads, and the land beyond the home terrain where drops fell through). `blood_update` runs every frame from frame.cpp (it was inside `npc_tick`, which returns early off the home world / without an NPC world). Now: a spurt of 80 - 110 droplets (power-law sizes, drag by size, gravity), each a lit sphere drawn out along its motion (1/120 s shutter); splats a wet surface (thickness as a bump, sun highlight, sky at grazing angles, drying dull brown); larger splats on walls run down and leave a trail with a bead; a body that fell bleeds from where it was shot (`blood_wound` from `corpse_spawn`: heartbeat spurts for 5 s, then drips slowing over 35 - 55 s) and the drips start a pool that grows with every drip landing in it (to 1.1 m). Not drawn as a screen-space fluid pass (no depth/thickness buffer): the droplets and splats are shaded per billboard. `VIBE_LOG_BLOOD=1`: flying / not moving / lying / running / pools / wounds every 2 s.

**Car smoke: exhaust, tyres, the boost (2026-12-03; rules `engine/car_smoke.h`, tag `[smoke]` in `tests/test_car_smoke.cpp`; the engine's side `vk_engine/car_smoke.cpp`; particle kind `TyreSmoke` in `gpu_particles.*`).** Owner: "the haze behind car ... the exhaust is a bit too much, specially when driving and behind it", "the turbo mode is a bit ugly ... maybe smoke coming out from the tires", "tire smoke much more high quality, like real particle smoke, rotating, circling ... some kind of fluid dynamics".
- **What the haze was**: not particles - the lens heat shimmer of `jeep_heat_sources`, 0.55 + 0.9 rpm + 0.5 load at ANY speed (7.9 px of offset in the chase view at 80 km/h, `VIBE_LOG_LENS=1`). Now `car_smoke::exhaust_step`: the shimmer is faint at idle, follows the load, and is torn away by the car's own wake (`wake_keep(v) = 1 / (1 + (v / 5.5)^2)`): 0 hot sources and 0 px at 80 km/h. Exhaust SMOKE is emitted by events, not by time: a cold start (a few seconds of grey), a floored pedal from low revs, a gear change, a lift after high revs; more and darker for an old engine (the muscle car, the jeep) and for a diesel (bus, lorries, van, ambulance), next to nothing for a modern petrol engine.
- **What was read first, and what was chosen** (no code taken): (1) baked flipbooks with six-direction light maps are what the best-looking game smoke uses, and need an offline volume simulation and a baking pipeline we do not have - so the billow is procedural: three octaves of noise fixed to the rotating particle, eaten away from the thin end as it ages, with ONE more density tap towards the sun in the quad standing in for the light map (lit flank, dark hollow); (2) a grid fluid fine enough for a wheel arch (cells of 10 cm) would be a new 3-D solver for one effect - the rolling comes instead from at most 32 vortex particles ("vortons": a ring's cross-section laid behind each smoking wheel and in the car's wake, `car_smoke::vorton_velocity`, read by `gpu_particles.comp`) on top of the existing 2 m wind grid and curl noise; (3) half resolution with a depth-aware upsample - already how the particle pass works; (4) smoke by slip ENERGY, not by a slip flag.
- **Tyres**: each wheel has a heat (`Tyre::heat`): slide speed x load x grip heats it, it cools by itself, smoke starts above `kSmokePoint` and is full at `kSmokeFull`; the surface decides what comes off (tarmac: white smoke and a mark; wet tarmac: little smoke, spray; earth / grass: dust as before, no white smoke). So a burnout builds over half a second and lingers 5-10 s, a short squeal gives nothing, a handbrake turn gives a trail. Rate 95 particles a second per wheel at full smoke on high, 40 on low. NPC cars: a locked-wheel puff when one brakes at more than 6 m/s^2 (their wheels have no slip model). The marks on the road are the existing `jeep_marks` ribbon.
- **The boost**: the two blue glow flares at the tail are gone. Instead: the driven wheels spin up on a launch under 65 km/h (smoke at once - presentation only, the physics' grip is not changed), an afterfire pop with sparks when it comes in, a short flame at the pipes while it pushes, the chase camera 0.7 m further back and the motion blur 80 % longer (`car_boost_view`, post_fx.cpp).
- **Lit**: sun through the fog volume's shadow, a forward lobe, sky from above, the fog volume's lamps with a knee (a puff in a head lamp's beam at arm's length is bright, not a white screen), and up to 4 listed small lamps (tail / brake lamps, the afterfire's flash), weighed against the daylight.
- **Settings and hooks**: `smoke_quality` 0 off / 1 low / 2 high (menu; `VIBE_SMOKE_QUALITY` wins). `VIBE_SMOKE_OLD=1` the look before this round (to compare from one build), `VIBE_LOG_SMOKE=1` a line a second (tyre heats, shimmer, particles, vortons), `VIBE_TEST_SMOKE_ENGINE=0|1|2` forces the engine kind, `VIBE_TEST_SMOKE_COLD=1` a cold start, `VIBE_SHOT_SEQ=<every>,<count>` more screenshots `<name>_sK.png` before the last one; staged with the existing `VIBE_TEST_BURNOUT`, `VIBE_TEST_JEEP_SKID`, `VIBE_TEST_JEEP_TURBO`.
- **Measured** (1280x720, one copy): a standing burnout, 940 particles alive: `particles` 0.12-0.14 ms, `fx` 0.07-0.08 ms, frame sum 6.12-6.20 ms; the old puffs in the same scene: `fx` 0.31 ms, sum 6.38-6.45 ms. At night with lamps: `particles` 0.11-0.14 ms.
- **Not right yet**: the billows are soft - close up it reads as lit fog with wisps more than as cauliflower lumps; a single puff's disc can show against the road; at night the tail lamps tint the smoke in blotches. Smoke is drawn before the temporal upscaler with no reactive mask and no motion vectors of its own (it can smear on a fast pan). Load per wheel is not known to the rules (taken as equal). The launch wheelspin is a look, not physics.

**Car smoke, second round: a baked flipbook and a fluid grid (2026-12-03, the same day; `tools/smoke/make_flipbook.py`, `assets/smoke/tyre_puff.bin`, `vk_engine/smoke_volume.cpp`, `engine/smoke_volume.h`, `shaders/smoke_fluid.comp`).** The first round's smoke read as "soft lit fog with wisps": the procedural billow has no real lumps. The two things reasoned away there were built and judged by picture (close-up burnout, the same frame, `build/trshot/smoke2_burn_*.png`): round one (`_r1`), flipbook + vortons (`_fv`), procedural + grid (`_pg`), flipbook + grid + vortons (`_fg`). Kept: the flipbook for the look - it alone turns the fog into defined cauliflower billows with a lit flank - and the grid together with the vortons for the motion.
- **The flipbook is baked from a fluid simulation** by `tools/smoke/make_flipbook.py`, run with the modelling program's Python (numpy; nothing of a scene is used; 30-60 s): a 64^3 smoke solver (buoyancy, vorticity confinement, semi-Lagrangian advection, pressure projection) on a lumpy blob with a swirl in it, the fine lumps from a cell noise whose coordinates are carried by the flow and that eats the density from the thin end as the puff ages. Each of the 64 frames (8 x 8 of 128 x 128) is rendered straight from the volume: coverage, SIX light pictures (the light on the right, above, in front, on the left, below, behind - transmittance through the volume towards that side, with a second slow term for light scattered many times), the smoke's motion in the picture and its mean depth. Three layers RGBA8, 12 MB, loaded as its own 2D-array texture and bound in the particles' set (binding 16) - not one of the scene's texture slots.
- **Drawn** (`gpu_particles.frag`, the `P.fluid2.x` branch of the tyre smoke): frame by the particle's age, two frames blended ALONG the baked motion (no double image between frames); every light weighs the six pictures by where it stands as seen from the particle, whose axes turn with it - the sun (with a forward lobe), the sky from above, the ground's bounce from below, the fog volume's lamps, and each listed lamp (tail and brake lamps, an afterfire) as a soft glow by the lit side towards it. Dense while young - the core at the wheel - and thinning fast to a haze that hangs. A wheel that smokes at all gives at least a third of the full rate, as thinner puffs (`tyre_step`): never a lone sprite.
- **The air** (`smoke_fluid.comp`, run from `smoke_volume_update` just before the particles' own passes): 48 x 24 x 48 cells of 0.2 m that follow the smoking car in whole cells (`smokevol::origin_cell`), holding the air's motion against the day's wind and its heat. A frame: advect, the wheels as sources (at most 4 m/s of dragged air each, and heat), buoyancy, the road and the car's body as solids (the body carries the air inside it along: that is the wake), curl, vorticity confinement, 16 pressure steps, gradient. `gpu_particles.comp` adds the grid's velocity to the air a smoke particle is carried by (binding 15). It rests - no passes - 12 s after the last wheel smoked.
- **A wheel's load** now comes from its spring (`car_smoke::wheel_load`: 1 standing, 0 hanging, from the suspension's length and frequency; taken 60 % of the way), so the heat a tyre gets follows the weight on it. The launch's wheelspin is on the driven wheels only (rear; the front too only for a car with front drive).
- **The dark grey patch** in the first round's burnout plume was the procedural billow's own shadow term: on a large old puff the one density tap towards the sun could shade the whole puff. It is not there with the flipbook (the same view, `smoke2_chase.png`); `VIBE_SMOKE_LOOK=0` still shows it.
- **A cold start** is now seen: 18 puffs of steam a second at first (it was 8, at a tenth of the opacity), fading over the first 30 s.
- **Switches**: `VIBE_SMOKE_LOOK=0` the procedural billow / `1` the flipbook (default); `VIBE_SMOKE_AIR=0` vortons only / `1` the grid only / `2` both (default). `VIBE_LOG_SMOKE=1` also says what the grid does, each wheel's load, every exhaust puff and afterfire with its frame, and an NPC car whose tyres smoke.
- **Measured** (1280x720, the close-up burnout, 570-770 particles alive, the `particles` mark holds the grid's 21 passes too): round one 0.25 ms, flipbook + vortons 0.27 ms, procedural + grid 0.41 ms, flipbook + grid + vortons 0.22 ms - the differences are inside the run-to-run noise of the mark; frame sums 6.20-6.35 ms in all four.
- **Not right yet**: a standing burnout in a wind still thins to haze sooner than a real one - the defined billows are best in a skid (`smoke2_skid_s2.png`) and at the plume's edge; the grid is not ray-marched (the dense core is particles only); smoke is still drawn before the temporal upscaler without a mask of its own (the upscaler clamps its history to the frame's neighbourhood; no smear was seen in the skid sequence at 60 km/h, a hard camera pan was not staged); NPC cars have no springs to read, so their wheels count as equally loaded.

**Car smoke, third round: the smoke itself is a simulated volume (2026-12-04; `engine/smoke_volume.h`, `vk_engine/smoke_volume.cpp`, `shaders/smoke_fluid.comp`, `smoke_volume.glsl`, `smoke_march.frag`, `smoke_up.frag`, `smoke_mv.frag`; tests `[smoke]` in `tests/test_car_smoke.cpp`).** The owner: "the burnouts at the tyres must be really realistic smoke. the smoke now is ugly sprites ... a rotating physics system with swirls and real dynamics." Until now the grid was only the air that carried sprites; now the driven car's tyre smoke IS the grid and is drawn from it.
- **The grid**: 128 x 48 x 128 cells of 0.1 m (12.8 x 4.8 x 12.8 m, 40 MB), fixed in the world and moved in whole cells; it lies over the SMOKE, not the car (`focus_for`: a slow average of where smoke was made, pushed downwind, never so far that a smoking wheel is nearer than 2.2 m to a side face). It holds a density and "how far this air has come" per cell, the air's velocity AGAINST the wind (so still air at a face is the wind coming in) and heat. The wind near the road is a share of the flag-height wind (`wind_share`: a seventh at the tyres, a third at 6 m; the tyre-smoke particles outside take 0.28).
- **A step** (20 compute passes; its own clock of 1/60 s, at most two a frame - `steps_for`): the air advected; the smoke advected with MacCormack's correction (clamped); sources at the contact patches by the tyre model's smoke amount (uneven in time), thinning, solids; forces - each wheel is a turning solid cylinder whose tread drags a shell of air round with it (`tread_velocity`; that is what winds the smoke up into the arch), the throw at the patch, heat, lift from heat and from the smoke's own density; vorticity confinement (stronger where there is smoke); 12 Jacobi pressure steps and the gradient; the road (one plane under the car), the body (a box) and the wheels are solids. Then a LIGHT VOLUME at half the cells: optical depth towards the sun and towards the sky, and the small lamps' light (tail, brake, afterfire) through the smoke towards each lamp.
- **Drawn** by a ray march at half the render size: long steps in clear air, short ones (7 cm) in smoke, jittered per pixel and frame; fine lumps and wisps from a tiling 3D noise looked up where the air CAME FROM, TAKEN OFF the density (a billow's edge breaks into lumps; thin smoke keeps most of itself and stays a haze); the sun through the light volume plus a look 20 cm towards the sun for the lumps' own shade, a forward lobe, a many-scatterings term, the sky from above, the road's bounce, the fog volume's lamps and shadows (head lamps, street lamps, the car's own and the trees' shadow), the small lamps; the smoke's shadow on the road and the car; the haze in front of it. Brought up with a depth-aware filter (the march stops at the nearest depth on one half of a chequerboard and the farthest on the other, so both sides of the car's edge are there to pick from). Where smoke covers more than half a pixel that pixel's motion vector becomes the smoke's (not at pixels of another surface than the one the texel was marched against). No reactive mask.
- **Hand-over to the particles**: the car's own tyre-smoke particles are still made, but inside the grid they are hidden (`inside_weight`, the same rule in `gpu_particles.glsl sv_inside`) and only mark where the grid's smoke goes (carried by the ground wind and the grid's air, no lift of their own); they appear, at 0.45 of their opacity, where the volume fades out at the side faces and the top. Other cars' tyre smoke (NPC, parked, other players) is particles only and is not hidden (`Burst::apart`, particle flag 4).
- **Setting**: smoke quality 0 / 1 / 2 as before (0 no smoke), and `smoke_volume` (menu "Tyre smoke as a simulated volume"; `VIBE_SMOKE_VOLUME=0|1` wins): off = particles only, as round two.
- **Hooks**: `VIBE_SMOKE_TUNE="rate=..,heat=..,buoy=..,lump=..,sigma=.."` (the numbers of `Tune` in smoke_volume.cpp without a build), `VIBE_SMOKE_NO_MV=1`, `VIBE_LOG_SMOKE=1`; `VIBE_TEST_BURNOUT=<s0>,<s1>[,<steer>[,<hold>]]`, `VIBE_TEST_JEEP_ORBIT=<yaw>,<pitch>,<distance>[,<rad/s>]` (the view going round the car: a pan).
- **Seen** (`build/trshot/`, 1280x720, render scale 0.5): `look1_i6.png` + `_s0.._s2` (burnout, 6 m, day: rolling smoke with relief and its shadow on the road), `look1_c2.png` (3 m: the car in it), `look1_i15.png` (15 m), `look1_bo_s1.png` (the launch out of a burnout's cloud), `look1_n3.png` (night), `look1_l5.png` (sun at 9 degrees), `look1_pan1.png` / `look1_pan0.png` (the view going round at 0.9 rad/s, with / without the smoke's motion vectors); before: `look1_b0*.png`, `look1_p15.png` (particles only, the same 15 m view).
- **Measured** only with a second game copy running (every pass about 5.7 times its usual: `deferred_lighting` 2.4 ms against 0.4): the close burnout with the volume `particles` + `fx` + `smoke_sim` + `smoke_march` = 5.4 ms, particles only 3.4 ms, at 31 frames a second, where the simulation runs two steps a frame. Divided by that factor: about 0.35 ms more than particles only at two steps a frame, about 0.3 ms a step (so near 0.12 ms a frame at 160 frames a second), the march 0.02 ms at render scale 0.5 and by its pixel count about 0.1 ms at 1:1. NOT measured on a quiet machine.
- **Where it falls short**: (1) from 15 m in the test's wind (10 m/s at flag height) the volume is a low streak, 1.5 m high, along the road, and at render scale 0.5 its half-size texels show; the particle cloud of round two stands taller there and reads as "more smoke" (`look1_p15.png` against `look1_i15.png`) - the volume wins close up, not at that distance. Calm weather not looked at. (2) The hand-over is a change of look: thin grey wisps become a brighter, even haze where the particles take over (`look1_i15.png`, left). (3) A doughnut was not staged (no test input makes the car go round on the power) and the jeep's handbrake slide makes almost no smoke by the tyre model (`look1_dr.png`): neither was judged. A car that drives off leaves the grid behind within 4 m: at speed its smoke is mostly particles. (4) A low sun over-exposes the lit smoke to plain white (`look1_l5.png`). (5) The road is one plane: no kerbs, no other cars in the grid. (6) No reactive mask for the upscaler; the motion vectors are the smoke's middle only.
- **Fourth round, the cloud (2026-12-04, the list above as the work list; tests `[smoke]`).** (1) **Two grids, one inside the other**: the same 128 x 48 x 128 cells a second time at 0.4 m (51 x 19 x 51 m, `kOuterMul`). The same compute shader steps both (`pc.shift.w` says which; bindings 19/20 are the other grid's smoke and air). The outer grid is TOLD the inner one where they overlap (the mean of 4 x 4 x 4 inner cells, by `inside_weight`), the inner grid reads the outer one at its faces, so smoke leaves the small box and goes on as a billow in the big one - and comes back in when the wind turns. The outer grid steps once per two inner steps. Its corner snaps to the ground lattice (1.6 m), the inner one's to 4 cells, so a cell of one is always whole cells of the other. The outer grid is pushed downwind of the car (up to 14 m) and stays with the cloud when the car stops smoking and leaves. The march goes through both (short steps in the inner box, longer outside, growing with distance); beyond 0.4 m detail the cloud is cut into billows by the noise looked up wide. From 3, 15 and 40 m: `look2_h4_sheet.png`, `look2_h15_sheet.png`, `look2_h40_sheet.png` (six pictures of one 12 s burnout each). (2) **Hand-over**: the driven car's tyre particles are hidden in the OUTER grid (`P.fluid3`, fade 5 m at the sides, 3 m at the top), so particles are only what has left a 51 m box: `look2_go1_sheet.png` (burnout, then away). A car that smokes while it drives fast still leaves its trail to particles outside the box. (3) **Light**: `sun_share` (header) = `sv_sun` (shader): one turn with a two-lobe phase function, its forward peak held at 4, after the smoke towards the sun, plus many turns that reach deeper and have no direction. Bounded, so a low sun gives a warm lit side and a shaded side, no white-out (`look2_hl_sheet.png`). The inner light volume sees 7.9 m towards the sun; beyond that the outer grid's shadow is added. (4) **The red blotches** were holes: the noise that carves lumps took up to all of thin smoke away, and through the holes showed the red pool of the brake lamps on the road. The cut is now at most 0.55 of the density for lumps and 0.25 for wisps (`look2_n1.png` before, `look2_n5.png` after, `look2_hn_sheet.png`). The red patch on the road behind the car with no smoke at all (`look2_n3.png`) is the lamps' own light and was left. (5) **Staging**: `VIBE_TEST_DONUT=<s0>,<s1>[,<steer>]` (full power and lock on the runway: `look2_d3.png`), `VIBE_TEST_JEEP_ORBIT`'s fifth value (1: the view does not turn with the car; 2: it also stays where the car was). The slide smokes by slip (`look2_s1.png`). (6) **Ground**: `FloorMap`, 32 x 32 heights at 1.6 m fixed to the world, 48 looked up a frame nearest the car first, passed to the fluid as `hgt[]`; `floor_hg` gives height and slope, the car's own road plane within 4 m (`look2_h1.png`: 10 m of relief under the grid). Still no kerbs, walls or other cars. (7) **Panning** at 0.9 rad/s: no smear (`look2_pan.png`); at render height 600 or less the march is at full size. (8) **Cost**, measured while the owner's game ran on the same GPU (98 % busy, the scene 30 ms a frame at 1280 x 720, so these are upper bounds): `smoke_sim` 3.5 - 6 ms with the volume against 2.0 ms with `VIBE_SMOKE_VOLUME=0` (the air for the particles alone), `smoke_march` 0.2 - 0.6 ms, particles 1.5 ms either way. At 30 frames a second a frame holds two inner steps and one outer one, 20 passes each; nothing when no wheel has smoked for 45 s. Not measured on a quiet machine. `VIBE_SMOKE_TUNE` also takes `conf2`, `thin2`, `loss`, `loss2`, `lift`, `cool`, `step2`. **Left**: close up at render scale 0.5 the smoke is soft; in the low sun, after the wheels stop, the lit foot of the column shows faint level bands (`look2_hl_s4.png`); the cloud's top can look cut level in strong wind; the doughnut is a test input only (the player's throttle is eased); calm weather was not looked at.

**Car smoke, fifth round: what a PLAYER gets - three grids, every car, a doughnut on the keys (2026-12-04; `engine/smoke_volume.h`, `vk_engine/smoke_volume.cpp`, `vk_engine/car_smoke.cpp`, `engine/car_smoke.h`, `shaders/smoke_fluid.comp`, `smoke_march.frag`, `smoke_up.frag`; tests `[smoke]`).** The owner, after playing: "I asked to make a sophisticated smoke system with real physics." Rounds three and four were only ever judged through staged inputs (`VIBE_TEST_BURNOUT`, `VIBE_TEST_DONUT`). This round began by driving with THE PLAYER'S OWN KEYS.
- **The hook that says what a player gets**: `VIBE_TEST_KEYS="<s>:<keys>;<s>:<keys>"` (jeep.cpp; W S A D, H the handbrake, B the boost, by seconds at the wheel) sets the pedal, the wheel and the handbrake exactly where the keyboard does, so the eased throttle, the traction control and the steering's limit are in the way as they are for a player. `VIBE_SHOT_AT="<s>,<s>,..."` takes pictures by the same clock (`P_t0.png` ..., the last one ends the run). `build/trshot/smoke3_case.sh <case> <name>` runs a case (start, burn, hbturn, slide, donut, brake, boost ...) and makes a sheet of six; `smoke3_all.sh` the whole series. **RULE: a smoke (or handling) effect is judged with `VIBE_TEST_KEYS`, never with an input the keys cannot give.**
- **What the player saw before** (`build/trshot/s3b_*_sheet.png`, the muscle car on the runway): a standing start on full throttle - nothing (the eased throttle holds the rear tyres at 2 m/s of slip: rubber on the road, no smoke); throttle + full lock - nothing, the car just turns; hard braking - wisps at the wheels; the handbrake held straight from 90 km/h - nothing; a handbrake turn - a thin streak; only handbrake + throttle from a standstill gave the volume, as a car-sized ball of cotton wool that was gone a few seconds after the car left. And handbrake + throttle + the wheel over was the same standing burnout: the front brakes held the car, it did not go round.
- **A DOUGHNUT ON THE KEYS** (jeep.cpp): handbrake + throttle + the wheel hard over, from all but a standstill: the brakes are off and nothing eases the throttle for as long as the three are held (what `VIBE_TEST_DONUT` staged). Nothing else of the handling is touched. **Handling limits that stay** (the owner's tuning): the throttle alone is eased, so a standing start and a power slide on throttle + steering make no smoke (a burst with the boost does, a little); the 4x4 jeep grips with all four and drives out of a doughnut in a wide arc (it burns out standing, it does not go round).
- **THE CASCADE: three grids, any car's smoke** (`smoke_volume.h`: `kLevels`, `cell_of`, `place_cascade`, `in_field`, `level_steps`). Until now two grids lay round the ONE driven car; what it laid while driving, and all other cars' smoke, was sprites. Now a third grid, THE FIELD (cells of 1.6 m, 205 x 77 x 205 m, its own ground lattice of 6.4 m), lies over the place. The finest grid serves the nearest smoking car (the driven one first); the cloud grid lies downwind of it; the field follows slowly and is only pulled along when the cloud grid comes within 38 m of its side - so a trail stays where it was laid. Up to 16 SOURCES (any car's smoking wheels: the driven car's, another player's - they run the same `jeep_marks` -, an NPC car that locks its brakes) are put into every grid they lie in, and up to 4 car BODIES (solid in the finest grid; in the coarser ones they drag the air along: a car driving through a cloud pulls it). A coarser grid is told by the finer one where that lies; a grid that starts (or starts again) takes over what the coarser one holds there. They rest one by one: the finest 18 s after the last wheel smoked in it, the others after 75 s; nothing live costs nothing. **No tyre-smoke sprites are made where the grids hold the smoke** - only for a wheel outside the field (a second car smoking 100 m and more from the first), or with the volume switched off.
- **The fluid** (`smoke_fluid.comp`, the passes' order is in its header): (1) the AIR is corrected as the smoke is (MacCormack, pass 11): the eddies keep their spin; (2) the smoke SWELLS at the source - a volume source in the pressure passes (`swell`, 1.5 m3/s a wheel at full smoke): that is what makes a burnout billow outwards instead of trickling off; (3) SMALL EDDIES (a flow without sources on two sizes, a few cells across) are stirred into smoke where it is thick, more where it is hot; (4) GUSTS: the wind a place has is its share of the day's wind times a pattern a few metres across that travels with the wind, and it goes up and down by a fifth of its speed (`wind_at`) - without it the faster air above cut a cloud's top off level, as with a knife (`s3f_burn_wind_20_sheet.png`; the level top was in this round's first pictures, which are not kept); (5) the source is a strip as wide as the tyre in streaks that change twenty times a second (no round puff); (6) the smoke's MASS is the friction's power once the rubber is hot (`car_smoke.h TyreOut::mass`: power / 10, at most 2.5, a hot tyre still fumes 0.06 for a few seconds); (7) the wind grows above the roofs (`wind_share` to 0.6 at 26 m: the field is 77 m high); (8) the ground lattices also take what stands on the ground up to 3 m (a ray down the physics' static world; `VIBE_SMOKE_NO_WALLS=1`: not).
- **The picture** (`smoke_march.frag`): smoke as opaque as a tyre's (extinction 12 per density per metre, was 5.5) that keeps a white lit side (`sun_share`: many scatterings 0.85 x (0.6 e^-0.12 od + 0.4 e^-0.02 od)); THE EDGE broken up by the carried noise (thin smoke is TIMES the noise, a sixth to twice: fist-sized lumps and shreds - the outline was cotton wool); the sky's light also from the eye's side (`open = max(open, 0.72 T)`: out of the sun the cloud was near black); soft where it meets the road or a car; three grids' light volumes chained towards the sun (no jitter in them: the level bands at a low sun). THE STEPS: as long as the smoke allows (a fifth of the light a step, between the grid's finest step and four of them). Until now every step in any smoke was the shortest, and a ray through 15 m of haze too thin to see ran out of steps before the cloud behind: lines of holes in the cloud (it looked like a ghost of the car that had stood there and was neither the upscaler nor the motion vectors; `s3g_cmp.png`: the same cloud after, under both upscalers). Brought up with a 3 x 3 depth-aware filter when marched at the render size (the jitter's pattern holds all its values in any 3 x 3: no hatch where the upscaler has no history, smoke before a moving car).
- **Setting**: `smoke_detail` 0 low / 1 medium / 2 high (default) / 3 ultra (menu "Smoke simulation"; `VIBE_SMOKE_DETAIL` wins; `smoke_volume.cpp detail_of`): pressure steps 6 / 8 / 12 / 20, the air's correction off on low, the march's steps x 1.7 / 1.3 / 1 / 0.75, the marched picture at half the render size above a render height of 0 / 600 / 800 / never, one step a frame on low.
- **Measured** (1280 x 720, render scale 0.5 so rendered at 640 x 360, the muscle car's burnout seen from 7 m, NO other copy of the game running - checked with tasklist before and after; the test runs unthrottled at about 180 frames a second, so a step's cost is the mark's mean x frames / steps): a step of the finest clock with its share of the two coarser grids 0.43 ms (low), 0.47 (medium), 0.58 (high), 0.71 (ultra); the march 0.08 / 0.21 / 0.26 / 0.31 ms a frame. At 60 frames a second on high: 0.58 + 0.26 = 0.84 ms a frame during a burnout (the target was 1); at 144: 0.24 + 0.26. Nothing when nothing smokes. The march goes by the picture's pixels: at a render height over 800 it is made at half size on high. Memory: three grids, 122 MB of GPU memory in all (it was 81).
- **Seen, with the player's keys** (`build/trshot/`, sheets of six by the clock; before: `s3b_<case>_sheet.png`): the driver's view `s3f_<case>_chase_sheet.png` for start, burn, hbturn, slide, donut, brake, boost; from 20 m beside the car `s3f_<case>_20_sheet.png` for start, hbturn, slide, brake; the burnout held 10 s and the cloud left behind until 30 s from 5 / 20 / 60 m `s3f_burn_5 / _20 / _60_sheet.png`, a low sun `s3f_burn_low_20`, night with the lamps on `s3f_burn_night_20`, all but still air `s3f_burn_calm_20`, a wind of 10 m/s `s3f_burn_wind_20`; the doughnut from 6 / 20 / 60 m `s3f_donut_5 / _20 / _60`, `s3f_donut_low_20`, `s3f_donut_night_20` (white in its own head lamps, red in the tail lamps), `s3f_donut_calm_20`; the sports car and the jeep `s3f_car1_*`, `s3f_car0_*`.
- **Not right, not done, not seen**: (1) a standing start and throttle + steering make no smoke - the traction tuning; (2) the cloud that has drifted out of the finest grid lives in 0.4 m cells: from 5 m it is soft, a bank of fog with a broken edge more than cauliflower (`s3f_burn_5_sheet.png`, the last three); (3) the first second of a burnout comes off as two round balls over the wheels before it becomes a cloud; (4) no history of its own for the marched picture - the upscaler's, with the smoke's motion vectors; no reactive mask (one was tried for both upscalers and taken out again: the holes it was meant for were the march's own, and one of the two upscalers logged an error a frame for the mask's format); (5) NOT SEEN IN A PICTURE: another player's car and an NPC car smoking into the volume, a car driving through a cloud and dragging it, smoke against a wall (the hangar tried: `s3f_wall_20_sheet.png` shows its open mouth, the lattice found nothing standing there) - the code paths are there, nothing has shown them; (6) a second car that smokes more than about 60 m from the first is outside the field's faded rim sooner or later and falls back to sprites: there the look changes; (7) GPU particles carried by the field's air for a far, thin remainder were not built - the field takes that part, and beyond its faces the smoke fades out over 16 m; (8) the doughnut's circle is wide (the car goes round at 20 - 25 km/h on a 15 m radius) and leaves the runway's width.
- **Hooks**: `VIBE_TEST_KEYS`, `VIBE_SHOT_AT`, `VIBE_TEST_WIND_MS=<m/s>` (the wind the smoke takes held at that speed: 0.3 for all but still air - the game's own wind is never under 1 m/s at flag height), `VIBE_SMOKE_DETAIL`, `VIBE_SMOKE_NO_WALLS`; `VIBE_SMOKE_TUNE` also takes `conf3 thin3 loss3 swell eddy gust step3 edge`. Gone: `VIBE_SMOKE_OPT` (the pressure passes always read the one picture).
- **Sixth round, the swirls (2026-12-04; the same files, tests `[smoke]`).** The owner looked at the fifth round's pictures: a soft white bank with a ragged outline, "let's wait for the swirl fix". What killed the look, in order of weight: (a) the fine detail was a FIXED AMOUNT of density taken off by a noise - smoke as opaque as a tyre's has its outline at a few hundredths and its body at several units, so the outline moved by a finger's width and the body stayed one mass; (b) the light had only slow terms, a crease was as white as a crown; (c) the marched picture was brought up through a 1-2-1 blur each way; (d) the detail's memory of where the air came from FADED (0.3 a second), so the pattern swam back; (e) the throw at the wheel was a round lump of air pushed evenly: two balls.
  - **The detail is carried and started afresh** (`smoke_volume.h seed_phase`, `seed_period`; `smoke_fluid.comp` passes 1 and 3; a new picture per grid, `e`): each grid carries per cell how far the air has come since TWO moments, half a period apart (dye.yzw, e.xyz - the wind's share too, so nothing is guessed from a clock any more); the noise is looked up where the air was at those moments, each pattern is started afresh in turn (every 1.6 / 4 / 12.5 s for the three grids) and the picture blends the two so that the one about to start has no weight. New smoke at a wheel is given the place "as if it had come at the throw's speed since the start", so a jet shows the pattern unstretched. `e.w` is how TURBULENT the air is (made at the sources and by the grid's own turning, kept from pass 5 through pass 10; carried, fading over seconds; the coarser grids are told the finer one's).
  - **Eaten into lobes on a scale of powers** (`smoke_march.frag sv_density`): the carried lumps (four sizes, each four times the one before - widest lumps 0.12, 0.5, 2, 8 m; a grid gets the sizes just under its cells, `detail_bands`, and none finer than a pixel or half a march step: finer ones came out as a hatch) set the density below which the smoke is taken away, from a few hundredths at a crown to several units in a crease, deeper the more turbulent the air; all through the body the smoke is 2.5 times thicker in a lobe and thinner between. The coarser grids' smoke is first MOVED by the same noise by about half a cell (trilinear cells of 0.4 m cut by a threshold were facets - a cloud of broken glass in the first try).
  - **Light**: `sun_share` has three depths (0.45 e^-0.30 od + 0.30 e^-0.07 od + 0.25 e^-0.012 od; multi 0.68): a crease 2.5 optical depths in is two thirds of a crown (tested). One look towards the sun WITH the lobes, against the smooth smoke the light volume counted, adds to or takes off the way to the sun (held to +-3.5, never under a third of it), and half of it shades the sky's light; thin smoke beside thick is a little greyer (`powder`).
  - **The wheel**: the throw is a jet (it reaches twice as far along the tread's way as across), and throw, smoke and swelling come in PUFFS (`puff()`, 3.2 a second, each wheel by itself): a burst rolls up into a ring at its head. The small eddies stirred into thick smoke are looked up in the carried places (one pattern a step, in turn), so a stirred place goes on turning as it travels.
  - **Brought up sharper** (`smoke_up.frag`): the middle texel three quarters of the weight (it was a quarter). The march's steps: thin is judged by the smoke BEFORE its lobes (no lump can hide in a long step), a fifth of the light a step.
  - **Seen** (`build/trshot/`, 1280 x 720, the player's keys, `smoke4_case.sh <case> <name>`: six pictures at long steps `_sheet`, six 0.15 s apart `_fast_sheet`): the fixed case - muscle car, handbrake + throttle, still air, 8 m - before `smoke4_v3.4_t4.png` / `_t10.png`, after `smoke4_a8_sheet.png`, `smoke4_a8_fast_sheet.png`, `smoke4_a7_t7.png` (a column of cauliflower with shaded creases, mushroom heads that rise and roll from picture to picture); the first second `smoke4_first_sheet.png` (a low jet back along the road that rolls up, no balls) and `smoke4_first_fast_sheet.png`; `smoke4_donut_sheet.png` (20 m), `smoke4_wind_sheet.png` (10 m/s, 20 m), `smoke4_ln.png` (low sun, night).
  - **Cost** (1280 x 720 rendered at 640 x 360, high, no other copy of the game running, counted as in the fifth round and compared with the fifth round counted in the same runs): a step of the finest clock with its share of the coarser grids 0.73 ms (it was 0.42 in the same measurement), the march 0.27 - 0.51 ms a frame (0.20 - 0.38): about 1.2 ms a frame at 60 frames a second during a burnout, against 0.75 - OVER the 1 ms that was asked. Nothing when nothing smokes. GPU memory 160 MB (122).
  - **Tune** (`VIBE_SMOKE_TUNE`): `puff puffhz reach kturb ero powder crease calm` added; `lump wisp edge sshade` no longer do anything.
  - **Not right**: (1) a cloud that has hung for 5 s and more, seen from inside its own haze at 8 m, is still a grey wall with faint lobes (`smoke4_a8_t10.png`, `smoke4_ba.png`) - the close-up after drifting is NOT solved; (2) in a 10 m/s wind the carried pattern is drawn out into streaks by the shear before it is started afresh (`smoke4_wind.png`); (3) where a column leaves the finest grid's top there can be a comb of fine vertical lines (`smoke4_a7_t7.png`, top); (4) the car's body shows through thin smoke in patches; (5) the cost; (6) the doughnut at 20 m is a low lobed streak, no rolls to speak of; 5 m / 60 m / the chase view were not looked at again in this round. (7) with the lamps on (dusk, night: `smoke4_ln.png`) the tail lamps paint the whole near half of the cloud red up to a straight upright edge - too much, and the edge is wrong; not looked into.
- **Seventh round, a realistic life (2026-12-04; `engine/smoke_volume.h` `Dilution`, `dilution_rate`, `dilute`, `clear_after`, `roll_slowing`; `smoke_fluid.comp` passes 3, 4, 6, 9; `smoke_march.frag`; `car_smoke.cpp`; tests `[smoke]` "tyre smoke dilutes ...", "a roll of smoke ...", "the smoke grids rest ...").** The owner drove it: "smoke is lasting for way too long way way too long" - the cloud hung as a thick wall 30 s and more, and the grids stepped idle for 75 s.
  - **DILUTION, one rule for all three grids** (it was a thinning per grid, the cloud's 0.03 a second). Clean air is stirred in by eddies below any grid's cells: the density falls at `mix x (1 + spread / (1 + d / half)) + fade x e^(-d / faint)`, `mix = base + wind x the day's wind + turb x the carried turbulence` (0.40 + 0.08 per m/s + 0.20 per unit; spread 1.5, half 0.25; fade 0.6 below about 0.02), then a fixed 0.0003 a second to nothing. A thick core thins slowly, spread-out smoke and the drifting far end fast, so a long burnout's far end is already thinning while the tyre still smokes; the thin remainder fades instead of hanging as a veil. `VIBE_SMOKE_TUNE` keys `dbase dwind dturb dspread dhalf dfade dfaint dfloor` (gone: `thin thin2 thin3 loss loss2 loss3`).
  - **The grids rest when the smoke is gone**: `clear_after(wind)` - the densest smoke a grid holds (8) diluted to nothing, plus a second: 12.5 s in still air, 11 s at 1 m/s, 7.4 s at 5, 5.3 s at 10 (was 18 s for the finest grid, 75 s for the others; `car_smoke.cpp` keeps the inputs on as long). A hot tyre fumes a little for a few seconds after it stops sliding; the clock counts from that.
  - **Lower and greyer**: tyre smoke is only warm - buoyancy 2 -> 0.7 m/s2 per heat, heat at a wheel 3 -> 1.3 a second, the heat mixed away at 1.2 a second (was 0.25), no lift from the smoke's own density (was 0.4): the cloud hangs at 1-3 m and spreads sideways. Light turned many times 0.68 -> 0.55 and the sky's colour kept at 0.7 (was 0.45): the shaded side grey-blue, not white.
  - **The tail lamps** (`smoke_fluid.comp` pass 9, `Lamp::dir`): a lamp shines BACKWARDS (`smoothstep(-0.2, 0.45)` of the angle to its way) and the car bodies in the grid stand between it and the smoke (`seg_box_clear`). Before, the red light filled a sphere round the lamp and went through the body: half the cloud red up to a straight upright edge.
  - **The body through thin smoke**: the march's fade before a surface 0.18 -> 0.05 m, and the finest grid clears SMOKE only under a car's outline (the box less 0.45 m towards both ends: the boot lid and the bonnet are lower than the roof; the air still goes round the whole box). Better, not gone (below).
  - **THE ROLL OFF THE TYRE** (the owner: "can it really swirl from the tire and then gradually slow circling and becoming more faint and spread"): behind each smoking wheel's patch the air is wound into a roll about the axle's line (radius 0.32 m, a quarter of the tread's speed, at most 6 m/s, in the wheel's puffs; the jet along the road at its foot, curling up and over forwards - `swirl`, `VIBE_SMOKE_TUNE` `roll rollr rollmax`). Each puff is a roll that the jet carries off and that turns on by the air's own momentum. **Spin, speed, size and faintness go together**: where there is smoke the air is slowed by its damping plus 0.6 x the smoke's dilution rate (`roll_slowing`, `slow`), and the vorticity confinement is scaled by the carried turbulence (a calmed roll a third) so it no longer pumps back the spin the spreading takes. A roll a second off the tyre still turns at about half its speed; ten seconds on the air is all but still (tested).
  - **Seen** (`build/trshot/`, the player's keys, the muscle car, 1280 x 720; `smoke5_case.sh <name>`: handbrake + throttle 10 s, then off the throttle with the handbrake held, pictures 0 / 3 / 6 / 10 / 15 / 20 s after): still air from 8 m `smoke5_calm8_sheet.png` and 20 m `smoke5_calm20_sheet.png`, 5 m/s `smoke5_wind8_sheet.png`, `smoke5_wind20_sheet.png`, night with the lamps `smoke5_night_sheet.png`. Timeline in still air: 0 s a thick cloud 2-3 m high round the tail; 3 s still a cloud, its top already wispy; 6 s thinner, see-through at its edges; 10 s a faint haze you see the road through; 15 s and 20 s clear air. In 5 m/s: thin at 3 s, a trace at 6 s, clear from 10 s. The roll (`smoke5_swirl.sh <name>`, 7 m beside the car, still air): `smoke5_sw3_fast_sheet.png` + `smoke5_sw3_crop.png` (the first two seconds 0.15 s apart: the jet along the road curls up into a rolling head behind the boot that grows and turns over), `smoke5_sw3_slow_sheet.png` (a second apart after letting go: slowing, spreading, fading; the wheels stop at about 7.5 s, the last picture 8.5 s later is a faint low haze).
  - **Cost** (the owner's game may have run on the same GPU; counted from the runs' `gpu-passes`): during a burnout the same as the sixth round within the noise (`smoke_sim` 0.38 ms, `smoke_march` 0.47 ms a frame against 0.28 / 0.36 in `smoke4_a8`'s run); what is saved is the idle time - the grids step 7-13 s after the last smoke instead of 75 s, so a burnout's smoke costs about a sixth of the GPU time it did over its whole life.
  - **Not right**: (1) the car's body still shows through the smoke on the near side in patches, with a fine hatch in them (the march's jitter where the upscaler has no history) - `smoke5_sw3_crop.png` t5 - t11; (2) the roll reads as a curling head growing behind the car, not as a ring you can watch turn from frame to frame at 0.15 s - judged from the sheets, not from moving pictures; (3) at night the faint haze left 10 s after shows as a soft red ball in the brake lamps (`smoke5_night_t3.png`) - true to light, but the brake lamps are on because the test holds the handbrake; (4) not looked at again: the doughnut, the low sun, 60 m.
- **Eighth round, rolls you can follow (2026-12-04; `engine/smoke_volume.h` `Roll`, `roll_turn`, `roll_velocity`, `rolls_step`, `shed_roll`, `PuffClock`, `puff_value`, `Box::inner`, `in_body`; `smoke_fluid.comp` `rolls_force`, `ribbon`, pass 3; `smoke_march.frag`; `smoke_up.frag`; `smoke_mv.frag`; `car_smoke.cpp`; tests `[smoke]` "a roll shed off a tyre ...", "a roll slows gradually ...", "a roll near the road ...", "a wheel's puffs ...").** The owner, of the seventh round: "can it really swirl from the tire and then gradually slow circling" - the roll could be seen across a sheet, not followed from picture to picture.
  - **Why it did not read** (found with `VIBE_SMOKE_STRIPES=1`, the smoke coloured by where its air was): (1) the seventh round's roll stood at a FIXED place behind the patch - smoke crossed it in a fraction of a second; (2) the carried detail was scrambled cell by cell: new smoke mixed into a cell that already held smoke was given a made-up place metres from its neighbours' (with the source's random grain), and the white push at the source (`rough` 40) and the small eddies (`eddy` 5) tore it further - a hatch that did not turn; (3) tyre smoke is so opaque (12 per density per metre, up to 8 at the tyre) that density cut to nothing in bands 0.16 m apart did not show at all: a roll of it turns invisibly, only its surface can show turning.
  - **Rolls are shed and travel**: each wheel's PUFF (now a CPU clock, `PuffClock`, passed per source as `w_puff`) sheds a vortex tube along the axle (Lamb-Oseen core 0.28 m, rim 1.5 m/s: about 5 rad/s, under 30 degrees between pictures 0.08 s apart), carried by the jet's fading push, its warmth, the wind and every roll's and its mirror image's induced flow (a roll near the road rolls along it; two orbit); its core grows (eddy viscosity 0.008 m2/s) and its circulation falls at 0.6 x the dilution rate of thick smoke, so it turns at 2.4 rad/s after a second and is dropped below 0.35 rad/s. Up to 24 (`kMaxRolls`); the finest grid's air is pulled towards theirs (`rolls_force`, 10 a second). `VIBE_LOG_SMOKE` logs them; `VIBE_SMOKE_TUNE` keys `roll rollr rollmax rollnu rollf rolljet slow`.
  - **The smoke between bursts is next to nothing** (`pufflo` 0.05, `pufftau`), with ribbons within a burst (`ribbon`, `ribbonhz`): each burst a slug of its own, wound into its roll. Smoke coming into CLEAN air only gets the made-up carried place; `rough` 40 -> 10, `eddy` 5 -> 2.
  - **The marbling** (`smoke_march.frag`, `marble` 0.45): the carried lumps shade the smoke where it is seen - a crease greyer than a crown, the fresher the more - because only the surface of opaque smoke can show it turning.
  - **The body through the cloud**: (a) the march ended before the smoke that hugs the flank or the road whenever a long step over thin air reached past the surface (the taking back of a step never came) - now the last stretch before a surface is gone over in short steps; (b) the body box was narrower than the body (between the wheels), so smoke lay inside the panels, hidden - it is as wide as the body from the arches up (`Box::inner` below); (c) the smoke's motion vectors only where it covers 0.85 of a pixel (was 0.5: half the pixels took the smoke's history, half the body's - a hatch); the upsample's middle texel 0.4 of the weight (0.76: the march's jitter showed as a hatch).
  - **Seen**: `build/trshot/smoke6_<x>` by `smoke6_swirl.sh` (16 pictures 0.08 s apart, `_crop.png`, `.gif` at real time, `_slow_sheet.png`); `smoke6_tint2_roll.png` (the carried detail wound into rings behind the tyre), `smoke6_g_zoom.png`. Particles carrying the shape follow (the next bullet).
- **Ninth round, a particle layer over the grids (2026-12-04; `engine/smoke_tracers.h`, `vk_engine/smoke_tracers.cpp` + `smoke_tracers_gpu.h`, `shaders/smoke_tracers.comp`, `smoke_march.frag` `sv_density` / `sv_trc_w`; tests `[smoke]` "smoke tracers: ...").** The owner: "do it right away. we need to improve" - a hybrid: the grids stay the engine for the large-scale air, wind, lift, obstacles and the dilution rules; on top, near the smoking wheels:
  - **Tracers** (up to 524288 on high, 131072 on medium, none on low - `budget_of`): equal-mass parcels made at the contact patch with the throw's velocity (the same mass a second the finest grid's source puts in, its bursts and ribbons too), carried RK2 by the finest grid's air plus the vortons' plus a fading memory of the throw (0.08 s), thinned by the grid's dilution rule at the grid's density there, dropped after 8 s, when faint or out of the box. Each is laid down at an offset of its own that grows with its age (the kernel widens: r^2 = r0^2 + 4 nu t).
  - **Vortons** (512 on high, 1024 on ultra): blobs shed off the tread (300 a second a wheel at full smoke, along the axle with a random share, strength from the shear layer: U^2/2 of circulation a second over the tyre's width), carried by the air and their own, stretched by the grid's gradient (held to 1.5 x), the core growing and the strength falling at a roll's rate. Their air is the regularised Biot-Savart sum on a 64 x 32 x 64 grid of 7.5 cm (pass 3, shared-memory tiles, nothing beyond 0.8 m).
  - **One body**: each frame the tracers are splatted (fixed-point atomics) into THE DETAIL BOX, 120 x 60 x 120 cells of 4 cm (4.8 x 2.4 x 4.8 m round the smoking wheels and 1.3 m behind them, its bottom 0.15 m under the road), resolved with a 1-4-1 blur; the march reads that density there instead of the grid's (handing over to the grid over 0.5 m at its sides and top), with the same light (the grids' light volumes, the lobes' look towards the sun, sky, lamps, the road's shadow) and short steps of 4.4 cm in the box. The carried-noise marbling is kept at 30 % there.
  - **Cost** (1280 x 720 at render scale 0.5, high, the burnout seen from 6 m, one game copy): `smoke_trc` 0.27 - 0.28 ms, `smoke_march` 0.74 - 0.81 ms (0.47 before the box's short steps), `smoke_sim` 0.26 - 0.34 ms. Nothing when nothing smokes (the layer stops 8.5 s after the last tracer was made).
  - **Hooks**: `VIBE_SMOKE_TRACERS=0` (the layer off); `VIBE_SMOKE_TUNE` keys `tmass tlife tr0 tnu ttau vrate vsig vnu vgain vrand`.
  - **Streaks, light and one body** (the same day): a tracer is laid on one of 7 lanes across the tread that shift a few times a second (`tlanes`; a smooth band of smoke shows nothing turning, streaks do); the kernel widens slower (`tnu` 0.0015) and the vortons are twice as strong (`vgain` 2); pass 7 marches the box's own smoke towards the sun at 8 cm (`u_sv_trcL`, binding 19), which the march takes there in place of the grids' coarse light (plus 0.35 of it for what lies beyond the box): a roll's lit rim and shaded underside. The grid's smoke stays a floor at half its density in the box (tracers end after 8 s and at the box's faces: the cloud's life stays the grid's).
  - **Seen** (`build/trshot/`, the player's keys, still air, sun from the side - `look2_side.cfg` -, 5.5 m beside the rear wheel; `smoke6_swirl.sh smoke6_side ... START=1.7 CFG=side`): `smoke6_side_crop.png` + `smoke6_side.gif` (16 pictures 0.08 s apart, real time), `smoke6_side_fast_sheet.png`, `smoke6_side_slow_sheet.png` (6 .. 18 s a second apart: thick while fed, a haze at 10-11 s, clear by 16-18 s), `smoke6_side_z3.png`; `smoke6_case.sh`: `smoke6_donut_sheet.png`, `smoke6_wind_sheet.png` (5 m/s), `smoke6_night_sheet.png`, `smoke6_20_sheet.png`. Front light (`look2_day`, the sun behind the eye) flattens it: `smoke6_p4_roll.png` against `smoke6_p5_roll.png`.
  - **Cost, measured in the side run** (one copy): `smoke_trc` 0.2 - 0.4 ms, `smoke_march` 0.6 - 0.9 ms, `smoke_sim` 0.3 - 0.45 ms: about 0.5 - 0.7 ms more than the eighth round during a burnout; nothing idle.
  - **Not right**: (1) the roll reads best in the first second of a burnout (the smoke climbing the tyre's back and going over the boot); once the cloud is thick its turning shows as rolling heads travelling back along the road more than as a turn you can follow inside it; (2) tracers are not stopped by the car's body (they stand still in its air): smoke hidden inside the panels still makes the flank look patchy at times; (3) under the upscaler at render scale 0.5 the smoke is softer and paler than at full resolution (not looked into); (4) the doughnut, wind and night were each looked at once, from far.
- **One fluid for all car smoke: a damaged engine's smoke and the dust off unmade ground (2026-12-04; `engine/smoke_volume.h` `Kind`, `KindTune`, `kind_albedo`, `settle_speed`, `dust_sink`, `dilute_kind`, `pack_kind`; `engine/car_smoke.h` `dust_step`, `engine_smoke`; `smoke_fluid.comp` passes 1-4, 10 and its `t0`; `smoke_march.frag` `sv_kind_tint`; `car_smoke.cpp`; tests `[smoke]` "smoke kinds: ...", "dust off unmade ground ...", "a damaged engine smokes ...").** The owner: "smoke of broken engine must be same fluid particle system as burnout smoke. same for dirt smoke. dirt smoke is also a bit heavier".
  - **What was there**: the engine's smoke was billboards of its own (`JeepState::puffs`, `engine = true`, made in `jeep_after_sim`, drawn by `jeep_fx` as mist kind 5); the dust was GPU particles of its own (`jeep_marks`). Neither went into the grids.
  - **Now**: both are `smokevol::Source`s with a `kind` (tyre / engine / dust; an engine's `soot` share), put into the same three grids as the tyres'. Each grid carries one more picture, `t0` (rgba16f, x dust, y soot, both TIMES the density so they are carried as the smoke is - advected in pass 1 through `V1`, which nothing uses between pass 8 and the next pass 0, together with the density as that plain step carried it, and made final in pass 3 as a SHARE of the corrected density (`carried_kind`) - clipped to the corrected density instead, the MacCormack correction took a few per cent of the kinds off every step and a cloud two metres from the wheel was white again (found with `VIBE_SMOKE_KIND_VIEW`); told to the coarser grid and read back at the faces like the density). DUST: falls through the air at 0.25 m/s x its share (passes 1 and 2; at the road what falls is gone), its air sinks (0.12 m/s2 per density, pass 4), it is diluted 1.6 times as fast, takes a quarter of the room at the source (pass 10), no heat; tan (0.60, 0.50, 0.38). ENGINE: below 75 % health (`car_engine_health`), a lump as wide as the bonnet's gap over the engine (front quarter of the body, at `bonnet_y`), heat 1.2 - 2.5 (it climbs; tyre smoke has at most 1), mass 0.1 - 0.9, soot 0.12 (pale steam and oil smoke) to 0.97 (a black column, a dead engine); for every car within 250 m. Neither sheds rolls nor tracers (those stay burnt rubber's), both come off evenly (a third of the tyre's puffing). The march colours each step by `kind_albedo` (soot darkens out of proportion: a fifth of soot takes 38 % of the light).
  - **Order of sources**: the served car's wheels first (they are the solid turning ones in the finest grid), its engine after (`smoke_volume.cpp nsolid`); with only the engine smoking the road is taken at the car's origin.
  - **Particles stay only where the volume does not reach** (outside the field, the volume off, smoke quality 0): engine smoke as `gpup::Smoke` (hot), dust as `gpup::Dust` - from `car_smoke.cpp`. The engine's billboards in `jeep_after_sim` are kept only for the GPU particles off altogether.
  - **Cost**: no new passes; one picture more per grid (19 MB GPU memory more, 176 MB in all), a few texture reads in passes 1 - 4 and one more read per march step while the grids may hold dust or soot (`SV.kinds.x`). What it does cost: the grids are live while a car drives on dirt or a damaged engine smokes near the eye - the burnout's cost (fifth to ninth rounds: about 0.6 - 1.2 ms a frame) for as long as that lasts; nothing otherwise. Measured (RTX dev PC, 1280 x 720, the jeep at 9 m/s up the hill track, engine at 15 %, four wheels dusting): `smoke_sim` 0.9 - 1.5 ms, `smoke_march` 0.35 - 0.39 ms, frame sum 9 - 11 ms. Seen: the plume off the bonnet stays dark brown-black all the way back over the car (`s28_drive`); dust alone on its own and a pale engine (health 0.5 - 0.7) not yet looked at.
  - **A plume, not a wall (2026-12-05)**: at mass 0.9 the 15 % engine was a black block over the whole jeep (`s28_drive`), and 0.33 still hid it. Now `mass = 0.04 + 0.10 k^1.5` (k: 0 at 75 % health, 1 at 8 %) - at most a tenth of a hard burnout's wheel; 60 % gives pale wisps (0.045), 15 % a dark plume the car shows through (0.14); the soot is all ink only once the engine has died (`dark` runs to 5 % health). Tests: "a damaged engine smokes ..." (`engine_smoke(0.15).mass < 0.15`, `engine_smoke(0.6).mass < 0.1`). Pictures: `build/trshot/r6_smoke_s0` (dust alone), `_s1` (60 %), `r6_smoke` (15 %).
  - **Hooks**: `VIBE_TEST_ENGINE_SMOKE=<health>[,<frame>:<health>...]` (the driven car's engine smokes as at that health; from each frame on the next one - 1 = none, the dust alone; one run shows dust, pale and dark: `1,4200:0.6,6200:0.15` with `VIBE_TEST_DRIVE=hill`); `VIBE_SMOKE_KIND_VIEW=1` (the volume drawn by kind: red dust, green soot, blue tyre smoke); `VIBE_SMOKE_TUNE` keys `settle sink ddust`. In the particle layer's box the kinds colour the grid's part of what is drawn (the tracers are burnt rubber's).
- **Dust from every car on loose ground, in the fluid AND the particle layer (2026-12-05; `engine/car_smoke.h` `ground_dust`, `dust_step`, `dust_throw`; `engine/smoke_tracers.h` `DustTune`, `dust_grain_step`, `kDustMass`; `shaders/smoke_tracers.comp` passes 0, 4, 5, 6; `smoke_march.frag` `sv_density`; `smoke_volume.cpp` the emitters; `smokevol::feed_dust` (`smoke_volume.h`, defined in `car_smoke.cpp`); `levels/city/code/quarry.cpp`; tests `[smoke][dust]`).** The owner: "dirt smoke is still not the fluid dynamics based smoke. must also be based on the particle simulation."
  - **Why it still looked wrong after the tenth round**: (1) the dust went into the grids only - the particle layer's tracers and vortons were burnt rubber's alone (`kind != KTyre` skipped), so dust had none of the streaks and curls near the wheel; (2) it was so little (0.5 a wheel rolling flat out, diluted 1.6 x as fast and falling out) that on the race track it could not be seen at all (`build/trshot/dust_b0_t0.png` .. `dust_b0.png`: 40 km/h, a slide, a stop - no dust); (3) only cars simulated here (`jeep_marks` -> `car_tyre_smoke`: the driven car, remote players' cars) made any: TRAFFIC made none, and the quarry's lorries on the mine road and an NPC car's hard landing made `gpup::Dust` sprites of their own.
  - **Now**: a wheel's dust is `smokevol::KDust` sources into the three grids AND, for the car the finest grid serves, dust TRACERS and vortons from its contact patches (an emitter's `e_vor.w` = 1). A dust tracer is grit and fine dust: its throw kept longer (0.35 s) and pulled down by gravity while the coarse share is in it (0.7 s) - a rooster tail arcs and falls -, the fine dust falling at 0.18 m/s, diluted 1.6 x as fast as smoke, laid down on the ground (2.5 / s there), its kernel widening twice as fast; four times a smoke tracer's mass (four wheels would fill the ring); the kind rides in the age's sign (`-(age + 1)`). The splat has a second sum for the dust; the box's density is rgba16f (x all, y dust) and the march colours the tracers' part by their dust share (the grid's part as before).
  - **How much and where from**: `ground_dust` - a dirt road / the race track / the hill track / the haul road 1 (tan), sand 0.8 (pale), rock and scree 0.55 (grey grit), a field 0.35 (dark earth: grass and mud), the road, paving, snow and a wheel in water none. `dust_step(wheel, wet, loose)`: 1.2 x the rolling share (by speed over the ground, 1.5 - 16 m/s) + 2.2 x the slide (spin or sideways, `slide_speed` 1 - 7 m/s), times the looseness and (1 - wet)^2 - wet is the ground's wetness or the rain's, whichever is more: damp ground half, soaked none. `dust_throw`: rolling it rises off the back of the patch and keeps 0.3 of the car's speed (left behind, low and wide); a spinning wheel throws it back at 0.55 of the tread's speed and up at about 40 degrees; a locked one ploughs it ahead; a slide throws it out to the side it slides to. The dust's colour in the volume is the served car's ground's, followed over a second (`Inputs::dust_col`).
  - **Who makes it**: the driven car and remote players' cars (`car_tyre_smoke`; a remote car's ground kind is not simulated here - "not hard" is taken as scree unless `on_dirt`); NPC traffic on a dirt road (`car_smoke_tick` `one`: each side's two wheels as one source at the rear wheel, more when it brakes so hard the wheels lock; cars within 90 m of the eye, as for their exhaust); the quarry's lorries on the yard and the haul road (`smokevol::feed_dust`; their tyres count 1.8 x their speed). The served car is chosen as before (the driven one if it dusts, else the nearest).
  - **Where particles stay (`gpup::Dust`)**: only where the volume does not take the dust - the volume off or smoke quality 0, the 16 sources full, or a wheel outside the FIELD (205 x 205 m, placed over the served car's smoke: so a car more than ~80 - 100 m from the car the grids serve) - and then only within 300 m of the eye (`kDustReach`; nothing beyond). Not routed: an NPC car's hard landing (a short burst at touch-down, still `gpup::Dust` in `jeep.cpp`), the quarry's pouring / tipping / crusher dust and the works' and blasts' dust (not wheels).
  - **Cost** (1280 x 720, render scale 0.5, high, one copy, the driven car at 40 km/h and sliding on the race track, four wheels dusting): `smoke_trc` 0.21 - 0.25 ms (new: the dust tracers), `smoke_sim` 0.28 - 0.43, `smoke_march` 0.29 - 0.46 - against `smoke_sim` 0.33 - 0.36 and `smoke_march` 0.29 - 0.36 with the old grid-only dust in the same staging (`dust_b0`): about +0.3 ms a frame while a car dusts near the eye, nothing otherwise. The quarry with two lorries dusting: `smoke_trc` 0.25 - 0.29, `smoke_sim` 0.23 - 0.38, `smoke_march` 0.14 - 0.25. The particle fallback: the `particles` pass 0.05 - 0.11 ms either way. GPU memory: the box's density r16f -> rgba16f and a second r32ui sum, +8.6 MB.
  - **Seen** (`build/trshot/`): `dust_a0_t0.png` (accelerating on the race track: tan streaks off all four wheels, low and wide behind), `dust_a0_t1.png` (sliding off onto the grass: a darker plume), `dust_a0_t2.png`; before: `dust_b0_t0.png`, `dust_b0_t1.png`, `dust_b0_t2.png`; the side view of a burnout on the dirt and its dust settling `dust_a1_t0.png` .. `dust_a1.png`; the quarry `dust_q1_s0.png` .. `dust_q1.png` (the lorries were slow and far: their dust is not to be seen there - not proven by a picture, only by the log's dust sources).
  - **Powered dirt spray (2026-12-15)**. As tread speed exceeds travel speed by 0.9 to 6 m/s, the source moves toward the trailing edge of the tire. Throw speed reaches 88% of excess speed, capped at 21.12 m/s. Wheel load controls the additional mass. The existing volume, tracer budget, wetness, ground color and fallback particles still apply. The test at `VIBE_TEST_JEEP_AT=1337,2280,-0.112` with `VIBE_TEST_KEYS=0:H;24.8:WH;27.5:W;30:-` holds the car still, spins the rear tires, then releases the handbrake. Use `VIBE_LOG_SMOKE=1` to check the active sources.
  - **Hooks**: `VIBE_DUST_SPRITES=1` (every wheel's dust as GPU particles, as before the tenth round - to compare); `VIBE_LOG_SMOKE=1` also logs an NPC car's dust on dirt. The burnout and slide on dirt: `VIBE_TEST_JEEP_AT=1337,2280,-0.112` (the race track's start straight) with `VIBE_TEST_KEYS`.
  - **Changed for the tyre smoke too**: the particle layer's box is placed towards where the smoke goes AGAINST THE CAR (throw less the car's own velocity: on a car that drives, behind it) and only so far that every emitting wheel stays 0.5 m inside it (with four dusting wheels the front ones were outside the box).

**Blood flows (2026-12-03; the flow `engine/blood_fluid.h`, tag `[bloodfluid]` in `tests/test_blood_fluid.cpp`; the engine's side `vk_engine/render/blood_fluid_gpu.cpp`, `shaders/blood_fluid.*`).** Owner: "for blood can we use some realtime fluid dynamics?". Blood that lands on a floor from a wound (and any drop of 3 ml or more) no longer becomes a round decal that grows: it is poured into a small height field on the ground - 96 x 96 cells of 3 cm - and flows.
- **The flow** is a thin film, not a wave tank: the flux between two cells is `g h^3 / (3 nu)` times the slope of the surface (floor + depth), in flux form so that volume is kept exactly (tested: what was added = what lies + what soaked, dried or left over an edge); a wetting depth (1.6 mm) holds the edge as a contact line so a pool has a rounded rim and does not spread for ever, a film (0.12 mm) stays where it has been, and what it leaves dries to a stain. The floor under a grid is read once when the grid is made (289 samples: static geometry by a ray, a road by its crown and cross-fall, open ground as drawn - formula + relief) - so blood runs to the gutter side of a road, round a kerb, into a hollow. Porosity by the floor: built 0.04, road 0.22, earth 0.8 (it soaks away).
- **Budget**: at most 12 grids on high, 4 on low (`blood_fluid` 0 off / 1 low / 2 high in the menu; `VIBE_BLOOD_FLUID` wins; 0 gives the old decal pools). A grid that has come to rest sleeps (no step, no upload); calm ones are stepped every 8th frame; when a new one is needed the oldest is frozen into a decal. The simulation runs on the CPU: at this size it costs less than getting the result back from the GPU for footprints and the decal would.
- **Drawn** in the FX pass after the decals: one array texture (96 x 96 x 12, RGBA16F: depth, stain, dryness), a scissored quad per grid on the floor from the depth buffer, bicubic cells, the rim broken up by the floor's grain, a normal from the depth field (the meniscus), deep blood nearly black, thin bright, dried brown, a sun highlight and the sky's mirror held down.
- **Footprints**: walking through a wet pool wets the soles - the next 6 steps leave fading dried-blood decals.
- **Hooks**: `VIBE_TEST_BLOOD=<frame>[,<ml>[,<m ahead>]]` pours that much in front of the player, `VIBE_LOG_BLOOD=1` a line a second (grids, litres lying and gone, ms).
- **Measured**: two grids flowing, 0.6 l: 0.057-0.062 ms a frame on the CPU, `fx` pass 0.12-0.15 ms (0.07-0.08 without), a new grid's floor 0.70 ms once.
- **Not done**: walls keep the earlier running streaks (this is for floors); tyres do not carry blood; no cloud in water; a pool does not wet a body lying in it; seen with poured blood on a road, not yet in a long firefight with many wounded.

**Waiting people's arms (2026-12-01).** Owner: "still people weirdly waving their arms when waiting" (after f4b5dc0 had cut the clip lists). Measured with the new hook `VIBE_LOG_NPC_ARMS=<metres>` (every standing person within that range whose hands move over 0.6 m/s against the chest, with the clip, second clip and gesture) at a bus stop (`VIBE_NPC_CAM=wait`): (1) `st_stretch_yawn_c` - a 6 s stretch with both arms over the head - was looped for the whole 13 s turn (and `ex_stretch` for soldiers): out of the lists; (2) at every change of clip (every 13 s), every loop, and back to the motion-matched stand, the hands snapped over at 6 - 20 m/s: the inertial blend's 85 ms half-life (made for the walk) - now somebody who stays (`life_on_clip`) blends over a 0.3 s half-life for 1.5 s (`CharacterAnimator::calm_blend_`); (3) the self-started fidgets (hand to the head / neck / wrist) and the wave went in over 0.5 s - 3.5 - 4 m/s - now a second each way, and a fidget every 15 - 40 s (was 7 - 20 s); (4) a body lent to somebody else (`teleported`) kept the blend running from the one before - now the inertialiser starts afresh; (5) THE MAN WITH HIS ARMS STRAIGHT OUT: every CMU take begins with one frame of the performer's calibration T-pose (measured on all 69 action takes: frame 0 is 50 - 110 degrees off the take at both shoulders) and the clips were sampled from 0 - each start and loop of `st_wait_strong`, `st_still`, ... went through the T. `CharacterAnimator::action()` never plays the first two cooked frames of a clip whose provenance is CMU (`lead`; the travel and the warp start there too). A re-cook that trims the frame in `cook_takes` would be the cleaner place (not done: the shared asset); (6) THE PEOPLE BENT OVER THE BENCH: `st_wait_old` (CMU 137_32, an old man waiting) is hunched 57 - 73 degrees over a stick that is not drawn - out of the waiting list. Hook `VIBE_LOG_NPC_ODD=<n>`: every n frames each body (not seated) with both arms held out or the trunk bent over 35 degrees, with what it plays, where, and its view. life_layers.cpp `gesture_layer`, character_animator.cpp `action()` / `lower_body` / `update`. Measured at the stop (25 s, all bodies in view): hand-speed samples over 3 m/s 204 -> 23 (most of those 23 one frame where every body jumps at once at start-up - the log's, not a person's).

**Every car can be driven.** `npc_take_car` (jeep.cpp, from `jeep_use`): a car of the NPC engine that stands with nobody in it (parked, or at a pump with its people in the shop) is taken by getting in. `npc::World::take_car` lets it go (its people stay, on foot; 150 s later another car joins the traffic); the model leaves the pool of lent cars and joins `jeep_all_`. For every player: see "NPCs and every player" below. `VIBE_TEST_USE=<frame>` presses the use key.

**Lights.** A lantern's light reached 13 m; now 34 m, with the same brightness near it ((1 - d/34)^5 instead of (1 - d/13)^2 - squared at 34 m it doubled the light in every room). A car's beam reaches 270 m (was 95) and thins out as slowly as it reaches (`flashlight_at`: the falloff constant scales with the range); the torch reaches twice as far (60 - 150 m by level).

**Car sound, second pass.** Half at 9 m, a tenth at 27 m, nothing beyond 170 m; duller from outside (7 kHz at arm's length on foot, down to 350 Hz far off; the own car from behind 12 kHz). Five voices at most; a car beyond 45 m plays one loop instead of four and is brought up to date every fourth frame; below a volume of 0.0015 nothing plays.

**The lane's edge.** `place_lane_rocks` now builds one continuous concrete wall where the land 7 m out lies more than 2.2 m under the road, and only there: a parapet (0.8 m high, 0.3 thick) a car cannot go through, on a battered retaining wall down to the ground. Sections share their corners; the parapet rises out of the verge at each end. (Before: loose blocks and boulders, each on its own bit of ground.)

**The river.** `scatter.cpp` "THE RIVER'S OWN PLANTS": along the whole course inside the home tile (the other passes reach 280 m from the castle) - lily rafts on the shallows, reed beds at the waterline, ferns and tufts up the banks.

**Stopped.** Nothing falls on the castle any more (`VIBE_BOX_RAIN=1` brings the boxes back).

**Tests** (tests/test_npc.cpp, 139 in all): somebody shot is gone and replaced and nobody's car waits for the dead; a standing car can be taken and the traffic gets another; the soldiers keep to their path with no jumps, and pose and style cross the wire.

**Not verified / open**: blood and the falling body were looked at in one capture each; the lights at night, the sound and the walking clips in motion were not looked at or heard. Runners do not avoid cars or the player. The walking clips loop with a blend every 10 s.
**Car sound, third pass: nothing stops at once (2026-11-25).** A car driving away went quiet fast and then cut out: the loudness fell with the square of the distance from 9 m (under the playing threshold by 100 m), a voice was stopped the moment its car left the five nearest or parked, the far voice began at a fixed 45 m and was updated every fourth frame (a staircase). Now (`car_audio_tick`): loudness 1 / (1 + (d / 14)^1.5) - half at 14 m, an eighth at 50 m, a twentieth at 100 m - times a window from 100 m down to nothing at 240 m; each car's loudness FOLLOWS what it should be (`snd_vol`: up in 0.1 s, down in 0.33 s), so a voice that is let go, a car that parks and the player getting out are fades; a voice is released only once it is silent; the one-loop far voice is chosen by loudness (under 0.006, back above 0.010) and updated every frame; nothing plays under 0.0004 (-68 dB). Six voices, a few more while some fade. Measured with `VIBE_LOG_CAR_SOUND=1` on a pickup passing at 33 m: 0.063 there, 0.021 at 81 m, 0.006 at 154 m, 0.001 at 204 m, 0 at 239 m - one slope in and out. Not heard by ear.

**Car sound, fourth pass: muffled and quieter from outside (2026-11-25).** "We need some muffling when you stand outside or far away; more silent the further away; cpu efficient." The curves are two functions in `engine/car_sound_curve.h`, used by `car_audio_tick` for every car the player does not drive (the driven car is as it was: 12 kHz in the chase view, the cabin's 2.4 kHz inside; other cars heard from the cabin still go through 1.4 kHz at most and x 0.45):
- loudness `gain(d) = 1 / (1 + (d / 12)^2) x (1 - smoothstep(90, 180, d))`; low-pass `cutoff_hz(d) = 4500 / (1 + d / 12)`, not under 300 Hz (one biquad a voice, 12 dB an octave - `ma_lpf_node`, as before).

| distance | gain | dB | low-pass | before: gain | before: low-pass |
|---|---|---|---|---|---|
| 0 m | 1.000 | 0 | 4500 Hz | 1.000 | 7000 Hz |
| 5 m | 0.852 | -1.4 | 3176 Hz | 0.824 | 6982 Hz |
| 12 m | 0.500 | -6.0 | 2250 Hz | 0.558 | 6656 Hz |
| 25 m | 0.187 | -14.6 | 1459 Hz | 0.295 | 5301 Hz |
| 50 m | 0.055 | -25.3 | 871 Hz | 0.129 | 2421 Hz |
| 75 m | 0.025 | -32.1 | 621 Hz | 0.075 | 941 Hz |
| 100 m | 0.014 | -37.3 | 482 Hz | 0.050 | 442 Hz |
| 125 m | 0.0061 | -44.3 | 394 Hz | 0.033 | 350 Hz |
| 150 m | 0.0016 | -55.7 | 333 Hz | 0.020 | 350 Hz |
| 180 m | 0 | - | 300 Hz | 0.0084 | 350 Hz |

(the table is the code's own output: `VIBE_LOG_CAR_SOUND_CURVE=1`.) A car has a voice within 180 m (was 240 m); the rest is the third pass's: the loudness follows its target, a voice is released once silent, nothing is mixed under 0.0004, the one-loop far voice under 0.006 - which a cruising car now reaches at about 75 m instead of about 150 m. Checked with `VIBE_LOG_CAR_SOUND=1` at the roadside by the station, a pickup passing: 26 m - wanted 0.0437, 1433 Hz; 38 m - 0.0218, 1073 Hz; 95 m - 0.0040, 503 Hz; 155 m - 0.0003, 324 Hz; 175 m - 0, 300 Hz: the curve times the car's own 0.249.
- **The mixer's cost** is measured now (`AudioEngine::mixer_cost_take`: the device callback is miniaudio's own with a clock round it - two clock reads and three atomic adds a block, no allocation, no virtual call; `VIBE_LOG_AUDIO_COST=1` logs it every 300 frames with the engine voices held and loops mixed). On the 9800X3D, 10 ms blocks: 2.5 - 4 us a block with no car (0.03 % of a core), about 55 us with two near cars (8 loops: 0.55 %) - about 6.5 us a loop a block. One pass of two pickups by the station, the lines with a voice held: 0.41 % of a core before (`VIBE_CAR_SOUND_OLD=1`), 0.27 % after - one sample of sparse traffic, not a benchmark; the saving is the loops that are no longer mixed between 75 and 240 m. Not heard by ear.

### Reversed depth (2026-11-30; ON - `-DVIBE_STANDARD_DEPTH=ON` builds the old way round)

The scene's depth buffer is 32-bit float with the near plane at 5 cm: with near = 0 and far = 1 it tells surfaces apart by 5 cm at 200 m and 120 m at 10 km (a float is coarse near 1.0, where a perspective depth crowds everything). Reversed (near = 1, far = 0) the depth test resolves better than a millimetre at any distance. Same cost.

- **One switch**: `VIBE_REVZ` for the C++ and `-DVIBE_REVZ=1` for every shader, unless CMake is given `-DVIBE_STANDARD_DEPTH=ON`. (While it was being made the reversed variant was built in a folder of its own beside the standard one; a variant in another build folder must be run with `VIBE_SHADER_OVERRIDE_DIR=<its shaders>` - the game looks in `build/shaders` first.)
- **C++** (`vk_pipelines.h`): `scene_depth_compare` turns LESS / GREATER round for every pipeline except those with `cfg.own_depth` (shadow maps, the clutter shadow, ground_fx, the terrain patches' and the sea grid's own pictures); `kSceneDepthClear`; `std_p22 / std_p32` give shaders the projection's depth terms as standard depth has them. The projection is `glm::perspective(fov, aspect, far, near)`: the buffer holds exactly 1 - standard depth. The upscalers are told (DLSS `depthInverted`, the FSR `DEPTH_INVERTED` flags).
- **Shaders** (`shaders/depth_conv.glsl`): all logic stays written for standard depth and reads the scene's depth through `dz_std()`; the inverse projection takes `dz_buf(standard)`; writers use `dz_cap` / `dz_farther` on the buffer's own value. A pass that re-writes depth must hand an untouched pixel its value EXACTLY (`ssdm_resolve.frag`): a round trip through `1 - (1 - d)` breaks the EQUAL test of the trees' colour pass. The depth pre-passes write `gl_FragDepth = gl_FragCoord.z` as the colour pass does.
- **What bit**: view rays made from a near and a far point (they pointed backwards); full-screen triangles at z = 0 with a depth test on; culled vertices sent to z = 2 ("beyond the far end" - the near side now); `1 - clip.z / clip.w` as a sort key in `ssdm_raster.comp` (far beat near: grass over the weapon); the game loading `build/shaders` whatever its build folder.
- **The low-resolution terrain** works in standard depth but carries the buffer's own value beside it (`g_depth_buf`, the same taps and weights) and writes that. **Not done**: Checked by picture against the standard build: forest, service station, roadside by day and night, with DLSS RR and with no upscaler. Also checked: FSR 3, the river, glass and the station's interior, the aircraft's cockpit, snow. Not checked: frame generation's made frames, rain falling, a far car on a road in motion.

### World sound and live engines (2026-11-30)

- `engine/world_sound.h/.cpp` - **`WorldSound`, the front door for every sound that has a place in the world.** The game starts, moves and stops engines, sources (siren, river, tyres, gun), voices (jets, rain, rocket) and shots (impacts, explosions) through `world_sound_` (same call names and arguments as `AudioEngine`; only `play_local` stays on `audio_`). For each active sound `active()` holds: position, velocity, level at the source, **distance, bearing, elevation, side (pan), what is between it and the listener (0..1), loudness heard, low-pass, Doppler, echo share**, age and time left. `VIBE_LOG_WORLD_SOUND=<seconds>` writes the list. It is a registry over `AudioEngine`, not a second mixer: the spatialiser and its curves are unchanged.
- `engine/live_engine.h/.cpp` - **`LiveEngine`: an engine simulated while it is heard**, for the car the player drives (`engine_update(..., live = true)`). Three threads: the game says rpm and throttle (two atomics); the engine's own thread simulates exactly as much time as its ring has room for (50 ms ahead); the audio thread takes samples from the ring (`AudioEngine::stream_start/update/stop`, a custom data source into the source's spatial node). The crank is held at the game's rpm by the simulator's dynamometer; the throttle decides what burns. Cross-faded with the recorded loops over 0.25 s (the loops play until the script has compiled, about a second, and whenever the simulator is not built in).
- Built only where the simulator checkout is found (`VIBE_ENGINE_SIM_DIR`, default `../engine-sim`, its `vibe/build.bat` run; Release only): CMake target `vibe_live_engine`, define `VIBE_LIVE_ENGINE`. The checkout carries one local patch (`es_script::Compiler::initialize(extra search path, log path)`). The engine scripts the game reads at run time are in `assets/engine_sim/` (`<car kind>.mr`, `engines/`, the script library `es/`).
- Measured (jeep, flat four simulated at 20 kHz): 41-49 % of one core while it sounds, nothing when it does not. `VIBE_NO_LIVE_ENGINE=1` switches it off.

- `engine/jet_synth.h` - **a jet engine synthesised as it sounds** (2026-11-30 the published procedural model; REBUILT 2026-12-07 as a turbofan's layers, see "Jets: power, the ground, the layers" below). Runs in the audio callback (`WorldSound::stream_start`). `pilot.cpp pilot_audio_tick`: every flyable aircraft somebody sits in has one (the player's own ridden, duller in the cockpit view); flyable aircraft no longer get a recorded fly-by (`spacejets.cpp`). The AI jets keep their recorded passes. `VIBE_LOG_PILOT=1`.

- **Live for the others too** (same day): `WorldSound` keeps a pool of live engines (each of one kind, had by one sound or resting; at most `VIBE_LIVE_ENGINES`, default 4, sound at once besides the player's own, at most three a kind). `car_audio_tick` asks for the nearest three other cars within 150 m (kept to 200 m), `bus_place` for the bus within 140 m; who gets none plays its loops, cross-faded. Every aircraft the game flies has the synthesised jet too (nearest three within 3 km; `VIBE_JET_RECORDED=1` brings the recorded passes back). Shots (`play_at`, `play_effect`) behind a hill or a building are quieter and duller. Measured beside the highway: two engines sounding 76 % of a core, no gaps.
- **The own engine first (2026-12-01)**: gaps (`LiveEngine::underruns`: an audio block the ring could not fill) were found at 119 - 3182 a drive. Causes: the engine thread's naps were `sleep_for` (0.6 ms and 2 ms asked; Windows waits for the 15.6 ms timer tick unless the process asks for finer), and nothing put the player's own engine before the others. Now: naps on a high-resolution waitable timer (`nap_us`); `LiveEngine::set_priority(own)` - the player's own engine's thread and its synthesiser's at THREAD_PRIORITY_HIGHEST and 100 ms made ahead (others 50 ms); `WorldSound::live_budget` twice a second: own engine missed a block, or the live engines together cost more than `VIBE_LIVE_BUDGET` cores (default 2.0) -> one other car fewer may be live (the newest goes back to its loops, cross-faded); an other car missing more than 2 blocks in 0.5 s goes back to its loops; after 8 s without a gap one more is let in again, up to `VIBE_LIVE_ENGINES` - 1. `VIBE_LOG_WORLD_SOUND=1` lists every live engine (`live <kind> OWN|other|rests cost .. gaps n (+since)`) and the budget's decisions (`budget:`). One drive each (jeep, chase view, Rain preset, idle / 50 / 100 km/h, 80 s): before - own 9 gaps (all within 3 s of taking the wheel), the estate 107, the rest 3, 119 in all; after - own 1 (at the moment it was taken), the estate 23 (then sent to its loops), the rest 0, 24 in all. Why the estate's engine alone misses blocks is not known (it costs the least, 25 - 31 %).

- **The world's own sounds** (2026-11-30): `engine/ambient_synth.h` (how each sounds: `WindSynth` wind + leaves + grass, `SurfSynth`, `CricketSynth`, nine bird calls `bird::make`) and `vk_engine/sound_env.cpp` "THE WORLD'S OWN SOUNDS" (when: the weather's wind, the forest rule round the ear, the nearest shore within 600 m as a placed source, the sun's height, the season, rain, snow, height above ground, indoors). Birds sing from perches in trees, most at dawn and dusk; crickets on warm nights; an owl in the woods at night. `VIBE_NO_AMBIENT`, `VIBE_LOG_AMBIENT`. Set by numbers, not heard.
  - *2026-12-22, crickets in the club*: a room was told by walls within 15 m, so in the middle of a hall the night came in at full level. `Env::hall` (a roof and walls on 7 of 8 sides within 45 m) and `party_indoors()` count as indoors too; no cricket is heard through walls, nothing of the outside under the ground.
- **Jets heard from afar: the recordings for the high and the distant** (2026-12-01, "we have jet sounds from code. We also have real samples. Can you also use the samples for planes flying a bit higher"; `engine/jet_roar.h` - curves, the track, the loop builder, the roar stream; `tests/test_jet_roar.cpp`; game side `pilot.cpp pilot_audio_tick` "JETS HEARD FROM AFAR" and `spacejets.cpp tick_jet_audio`). Low and close a jet stays its synthesised engine; its share of the RECORDINGS' ROAR rises with its height over the ground (150 -> 300 m, once the listener is over 100 - 220 m from it) and with the distance (400 -> 1100 m), equal-power, followed over 1.6 s. The roar is one loop made at start-up from the receding halves of the three recorded passes (`jet_flyby_*.mp3`, levelled to rms 0.1, joined and looped with 1 s cross-fades; `AudioEngine::clip_pcm` decodes a clip again), played per aircraft (nearest six, each from its own place in the loop, faded in / out over 3 s) through the spatialiser with `kRoarShape` (heard to 7 km, 0.003 dB/m, cut-off halved every 450 m; what is between and the echo as for any source), plus in its stream the GROUND'S REFLECTION (the image source's extra path, 0 - 10 ms for a listener standing, low-passed, x0.55: the sweeping notches of a jet high up) and a slow swell by the distance. THE DELAY: every aircraft's sound - engine and roar - is heard from where it was when the sound left (`jet_roar::Track`, its own track sampled every 0.08 s, 20 s back: |p(t) - ear| = c (now - t)), and the Doppler from that moment's velocity: the sound comes from behind the plane. A RECORDED PASS (the old timed fly-by) plays once for a jet passing 150 - 1500 m over the ground within 700 m of a listener on the ground, its loudest moment on the HEARD closest approach (t + d/c); the roar and the engine duck to x0.18 under it. The aircraft the player flies: its own engine from the cockpit; from the outside views the same rule (it is close: the engine). Hooks: `VIBE_LOG_JET_MIX=<s>` (a line per heard jet: height, distance, how late and how far behind, the shares, engine and roar heard + OUT dBFS, the ground echo, pass), `VIBE_NO_JET_ROAR=1` (the engine alone, as before; also no passes), `VIBE_TEST_JET_PASS=<agl>[,<side m>[,<start m>]]` (spacejets.cpp: one aircraft flies due east past the player, held to it). LOUDNESS BY PHYSICS (same day, the coordinator: "jets must be realistic in the mix"): the whole chain - the synthesised engine of every aircraft heard from outside, the roar, the recorded pass - is set from one curve, `jet_roar::target_dbfs(d)` = 140 dB SPL at 1 m - 20 log10(d) - 1 dB/km, mapped to the game's scale by dBFS = SPL - 107 (against the wind at the listener, -34 dBFS: a jet at 300 m is 17 dB over it, at 1 km 6 dB over it, at 5 km 12 dB under it). Each layer's level comes from its own measured output (`kSynthRms`, `kRoarRms`, `kPassPeakDbfs`: `layer_level`, `pass_volume`); the engine's shape now loses the same 1 dB/km as the roar (its highs still go by its low-pass). Close and overhead a SOFT KNEE on the jets together (`knee_db`, `group_knee`: their energies summed off the curve, from -20 dBFS, never over -16 dBFS RMS, every jet turned down alike; the synthesised afterburner, +9 dB as made, is heard +4 dB: `kBurnerTame`) and LOUDNESS MASKING: jets together over -24 dBFS duck the whole mix by half the excess, at most 6 dB (`duck_db` -> `AudioEngine::set_duck`, the jets' own levels x 1/duck), and the output has a PEAK LIMITER at -1 dBFS (`audio.cpp timed_data_callback`; `AudioEngine::limiter_take`; it does nothing in a normal mix). The player's own aircraft (cockpit and outside views) keeps its levels.
- **Jets: power, the ground, the layers** (2026-12-07; the owner: "airplanes are too hearable from long distances without being in the air" and "the sound of airplanes must be more like real jets"; `engine/jet_roar.h` "POWER, THE GROUND, AND WHERE IT ENDS", `engine/jet_synth.h`, `tests/test_jet_sound.cpp`, game side `pilot.cpp pilot_audio_tick`; offline renderer `tools/sound/jetsound_main.cpp` = `vibe_jetsound <out dir> [assets/sounds]`). ROOT CAUSE of the first: every running jet - also one idling on the apron or lined up - was set from the curve of a jet at patrol power in the air (140 dB at 1 m), the synthesiser's own idle level only a few dB under it, and beyond 400 m it became the recorded fly-by roar (idle x0.5): an idling jet 1 km off was -28 dBFS, as loud as the wind, and it also counted in the jets' knee and duck. Now the level is `heard_dbfs(d, N1, burner, src_agl, ear_agl)` = the curve + POWER (`power_db` = 30 log10(N1/0.8) + 4 dB x afterburner: idle -17, full +3) - GROUND (`ground_db`: up to 10 dB of ground effect from 50 to 500 m plus 5 dB/km, while the path is near the ground, gone as the mean height rises 4 -> 30 m) + the DIRECTION (`jet_layers::aim_db`), and under -62 dBFS it is cut (`audible`, faded over 8 dB). Heard dBFS side on, standing (the wind is ~-34): idle on the ground 100 m -25, 200 m -34, 600 m -53, 800 m -59, 1 km cut; full power + burner on the ground 1 km -36, 3 km -62 (cut ~3.5 km); in the air at patrol power unchanged (1 km -28, 5 km -46, to 9 km). The recordings' roar by distance only once the jet is off the ground (`roar_share` x smoothstep(agl 10 -> 40 m)). The engines' three voices go to the LOUDEST jets as heard, not the nearest; a shut-down engine runs down (~10 s) and a parked one whose engine is off has N1 0 - silent (checked: flyable aircraft without a pilot and the taxi sim's aircraft with `taxi_engine` off never get a voice). Occlusion by hills and buildings is the spatialiser's as for any source. THE SPOOL is the game's (`spool_step`: up tau 1.4 s - idle to 95 % in ~4 s - down 1.0 s, run-down 3.5 s; `n1_for_throttle`), so the level follows the spooled N1, not the throttle. THE SYNTHESISER (`JetSynth`) is nine layers, each made at unit RMS and weighed by N1 (`jet_layers::weights`), the sum normalised so the output is `kOut` (0.038) side on at every power - INLET (forward, `inlet_db` 0 / -6 / -12 dB front / side / rear): compressor WHINE 5.2 kHz x N2 (N2 = 0.55 + 0.45 N1) + 1.37 x, with HP-shaft side bands, wandering 0.3 %; FAN tone 2.4 kHz x N1 + 2 harmonics; BUZZ-SAW from N1 0.75 -> 0.95 (a ragged polyBLEP saw at the blade rate, 26 blades of fixed unequal shock, its energy at the shaft-rate orders). EXHAUST (`exhaust_db`: -14 front, -8 side, 0 at 140 deg, -3 straight behind): mixing ROAR (noise, band peak 60 + 240 N1^2 Hz, rolling), TURBINE tone 8.8 kHz x N2, CRACKLE (exponential positive spikes, 0.4 ms, 25 - 85 a second, from N1 0.9 and with the burner), BURNER (noise under 110 Hz, fluttering). ROUND: HISS (noise at 400 + 1600 N1 Hz), CORE rumble (under 180 Hz). The game sets N1, burner and `aim` (cos nose-to-listener at the moment the sound left); in the cockpit aim 0.3 and the old ridden low-pass, its level x half the power's dB. Air absorption: `kJetShape`'s cut-off now halves every 100 m (was 140: an idling jet 500 m off kept its 4 kHz whine) - 1 kHz at 1 km; Doppler and the delay as before (Track). `kSynthRms` 0.035 (measured by vibe_jetsound), `kBurnerTame` gone (the burner is in `power_db`). `VIBE_LOG_JET_MIX` lines now also show N1, burner, aim, heard dBFS by power + ground and the level factor. Cost: ~12 sines and ~8 one/two-pole filters a sample per voice (at most 3 + the player's own) - not measured in the game, cheap by count. Renders (48 kHz WAVs, octave-band spectra, spectrogram PPMs, the gain table): `vibe_jetsound` - the fly-by at 300 m, an idling jet from 100 / 500 / 1000 m, a run-up from 150 m behind, a walk round a jet at 60 m; they run the game's own chain (spool, Track, shares, levels, knee, sound_space curves, sound_dsp SpatialVoice, Doppler as pitch) without reverb, occlusion, the duck and the limiter.
- **Passing cars' tyres, the air past an aircraft** (2026-11-30): `tyre_synth.h make_roll` (a loop, `assets/sounds/tyre_roll.wav`), one source a heard car in `car_audio_tick` (`g_roll`), level by speed^1.7; `pilot_audio_tick` gives the flown aircraft `road_synth.h`'s wind by its airspeed (`g_air`). The woods for the ear are the trunks that stand (`g_amb.trunks`: the level's boxes + `wv_cols_`), not the forest rule.
- **Garden and house plants** (2026-12-01; `engine/garden.h/.cpp` - kinds, the generator's settings per kind, the planting rule, `tests/test_garden.cpp`; `vk_engine/places/garden_world.cpp`, state `state/garden.h`). The planters, pots and beds of the station, tower, hospital, pavilion, officers' houses and airfield held green spheres baked into their models. Now the Blender scripts build only the container (box, pot, mulch top) and write a line into the building's `.col` (`planter x0 z0 x1 z1 soil-y in|out [mixed|hedge|grass]`, `pot kind|any x y z r in|out`, `plant kind x y z h in|out`); each building's `.col` reader hands the lines to `garden_line`; `garden_instances` (start-up and every replant) turns them into ordinary vegetation instances of 18 garden archetypes (9 kinds x 2), appended LAST to `build_veg_archetypes` (`VegArchetype::garden`; never planted by the woods' rules or streamed, no impostor). The planting options include clipped boxwood hedges, free-growing boxwood shrubs (the `boxball` key), ornamental grass, a young birch or maple for large planters, weeping fig, fiddle-leaf fig, monstera, snake plant, house palm. The rule: indoors snake plants with a monstera at the ends; outdoors trees only in planters 1.6 m wide and more, a row of clipped blocks in front and grasses behind, a single row alternating in narrow ones, drifts in beds 3 m wide and more, clipped blocks side by side for a hedge; pots by their size. Quayside and Gull’s Eye put shrubs and ornamental grasses in the soil of the terrace beds. The garden instances size each shrub using its measured crown width and height at full detail and keep that scale for all four levels. **The foliage generator** (`eztree.h/.cpp`) learnt what they need: *topiary* (`clip`: branches end at a rounded box or ball, leaves cut back onto it, the outline covered with cards facing out), *leaf blades* (`leaf_blade`: real two-sided geometry, material 6 - oval, split with slits, sword, palm frond, grass strap; bend, cup, width profile; rows and columns by detail), and two habits (`PlantClump`: 5 rosette - stalks from one crown, 6 stems). **Instance phase < 0 marks a garden plant** (veg.vert, cube.frag, veg_depth.frag, rt.cpp): no seasonal colour, no air pockets cut into the crown, no leaf-cell facets (the planter trees keep a positive phase: shaped and lit as the woods' trees); phase < -2.5 = indoors: no wind. Hooks: `VIBE_NO_GARDEN=1` none, `VIBE_LOG_GARDEN=1` every plant; the count is logged as `[garden]`; triangles per kind with `VIBE_LOG_VEG=1` (`[vegtris]`).
- [Standing dead trees](forest-micromaps.md#standing-dead-trees) are chosen by both forest planters from the local tree species. Shaded leaves: `deferred_lighting.frag` turns a leaf's ambient light toward leaf-filtered green (it was the sky's blue: teal woods).
- **Levels of detail made beforehand, for every mesh part** (2026-11-30; `engine/mesh_lod.h`): up to three coarser INDEX lists over a part's own vertices, appended to its index buffer by `make_mesh_part` (`CastleMeshGpu::lod_*`), cached in `cache/lod_<hash>.bin`. The careful simplifier first; flat-shaded models (every edge a seam of normals) by collapsing the position-welded mesh, then by clustering, with an error floor so that those levels show only when the part is small on screen. `draw_castle_meshes` draws the coarsest level whose error is under a pixel at the part's nearest point and nothing for a part under a pixel and a half (lit parts kept). Station forecourt: 989 000 -> 573 000 triangles, 450 parts not drawn. Not: parts with screen-space displacement, dented cars (their own buffers), what the cluster hierarchy already takes. `VIBE_NO_MESH_LOD`, `VIBE_MESH_LOD_PX`, `VIBE_LOG_MESH_LOD`.
  - *Two-sided sheets get no levels* (2026-12-10, agent "world1"; the owner: the beach parasols' white panels vanish close by). Cloth, awnings and thatch are made as sheets with each triangle twice, back to back (`tools/beach/beach_lib.py sheet`). Welded by position the two sides close every edge, so the simplifier sees no border and folds a sheet onto itself in its own plane with an "error" of millimetres: the parasols' white gores lost a third of their area at 2 mm, and the pick took that level at a few metres (`tests/test_mesh_lod.cpp` "a two-sided sheet", tag `[mesh_lod]`, failed before). `build_mesh_lods` now gives no levels to a mesh whose triangles are mostly such pairs (`mostly_two_sided`, a hash of the welded triangles); it is drawn whole and its own size cuts it far off. Cost: 3 % of the beach's triangles, a fifth of the bus, 30 000 of the bar roof's 88 000 - drawn whole within the beach's 700 m. `kCacheVersion` 7: every `lod_*.bin` is made again once (the first start after this is a few seconds longer).
  - *Eight levels and the reference game's pick* (2026-12-01; `engine/mesh_lod.h/.cpp`, `vk_engine/part_lod.h`, `tests/test_mesh_lod.cpp`): the levels are now a CHAIN of up to eight, each aiming at half the triangles of the one before and simplified from it (meshoptimizer, permissive across normal seams - the flat-shaded models collapse now; the welded mesh as the fallback; from the fourth level small pieces under the error are pruned whole), down to ~24 triangles; each level's error is the sum of its steps (`kCacheVersion` 5; a part of many loose pieces (road paint, kerbs) prunes the pieces under the error from the first level on; the old caches are made again on the first start, a few seconds). Any mesh that goes through `make_mesh_part` gets them - new models (rocks, buildings) need nothing. WHICH LEVEL is one function for every pass (`part_lod_pick`, picked on the CPU; `mesh_part_cull.comp` takes the chosen range in `Part.a.yz`, the sun map draws the same level): the reference's rule `s >= max(0.01, C/2^(i+1))` (s = half diagonal over half the view height; C = quality x complexity, complexity `min(1, indices/diag^2 x 2e-5)` for parts of 2 m or less) read as a triangle budget whole/2^i, never a level whose error is over 4 x lod_px pixels, always the coarsest under lod_px. Far small-object cut (`part_far_cut`, the reference's mass-placement rule) now on the CPU paths too. Part impostors hand over earlier for heavy groups (up to 2 x the 64 px limit at 80 000 triangles). Patch terrain left as it was: at the test view (118 m up) 81 of its 96 patches lie within a kilometre and only 7 are of the far levels - easing the far split changed nothing measurable; its triangles are depth only (0.2 ms). Triangles by kind: `VIBE_LOG_PRIMS=1` (`vk_engine/core/prim_stats.cpp`: pipeline-statistics queries round the sun map, pre-pass, patch terrain and the colour pass's kinds; `[prims]` line with the gpu-passes line). `VIBE_LOG_PART_CULL` also lists the levels sent and the ten parts with the most triangles. Switches: `VIBE_LOD_QUALITY=<C>`, `VIBE_LOD_ERROR_ONLY=1` (the old pick), `VIBE_MESH_LOD_PX`, `VIBE_NO_MESH_LOD`. Level cross-fade: a batched part whose level changes draws both levels for 16 frames, each keeping the pixels the other drops (interleaved-gradient screen-door, `part_batch.glsl part_lod_dither_drop`; the same in the colour pass and the pre-pass, which has its own `cube_depth_batch.frag`; the old level's draw carries bit 0x40000 in its instance index, `PartInst::lod_fade`), `VIBE_NO_LOD_FADE=1`. Trees and bushes: a triangle budget on top of the detail curve (`veg_cull.comp` lod2.x, `VIBE_VEG_TRI_PX`, default 1 triangle per pixel of the crown's disc; the ray-traced shape level follows it). GPU-placed grass, turf and debris (`tuft_place.comp` P_PIX, `plant_gpu.cpp` P[14], `kGrassParams` 15): a clump under 6 px high on the screen is kept with the share (height / 6 px)^2 and the ones kept grown to keep the cover (`VIBE_GRASS_MIN_PX`, 0 = none). `VIBE_LOG_PRIMS` also splits the pre-pass trees, the GPU grass, the other plants and the first-person gun (its 145k triangles were the whole of the "people" share at the far view). Not done: merged per-cell meshes with a baked atlas (the cell cards of the part impostors are the far tier).
  - *How loose may the pick be? Measured, 2026-12-05* (`vk_engine/part_lod.h`, setting `mesh_lod_px`, quality row "Object detail", test `[lod_px]`): the reference game's stored errors read as about 8 px of error allowed at 1080 lines (not proven) against our 1 px (4 px cap). Stills at 1 / 1.5 / 2 / 4 / 8 px (720 lines rendered 1:1; the service station's forecourt, the launch site's tank farm, the coast highway with traffic): **1 px is the loosest at which nothing differs.** At 1.5 the lettering on the tanks shrinks; at 2 ladders lose their rungs, the round tank's outline shows its facets and the small print under a sign is gone; at 4 a van loses its windows and wheels' shape; at 8 signs, lettering and the sea stack break up. So the camera's tolerance stays 1 px (`kMeshLodPxDefault`); the saving that IS free is the sun map: it takes its levels at 4 x the camera's tolerance (`kShadowLodScale`, at most 8 px: `kShadowLodMaxPx`; `part_lod_shadow_tol`) - no difference in the shadows of the three views, sun-map triangles 141 k -> 103 k (station), 55 k -> 43 k (tank farm), 96 k -> 69 k (highway); the pass was 0.06 - 0.15 ms and stays within the noise of that. For reference the camera's passes at 2 / 4 / 8 px: mesh-part triangles 520 k -> 464 / 422 / 401 k (station), 272 k -> 224 / 194 / 177 k (highway), 113 k -> 105 / 98 / 94 k (tank farm); `w_castle` + `d_solid` did not move measurably (0.5 - 0.7 ms either way) - at these counts the mesh passes are bound by pixels and draws, not triangles. The quality row sets 4 px at low, 2 at medium, 1 from high. The "too small to draw" cut (a part under 1.5 px) no longer follows the tolerance (`PartLodParams::cull_px`): a looser pick must not take small things away. Hooks: `VIBE_MESH_LOD_PX=<px>` (over the setting), `VIBE_MESH_LOD_SHADOW=<x>` (the sun map's multiple; 1 = the camera's level, as before).
  - *Buildings' levels and far cards: an audit* (2026-12-04; `vk_engine/part_imp_rules.h`, `part_lod.h part_ssdm_whole`, `render/part_impostor.cpp`, tests `[part_imp]` in `tests/test_mesh_lod.cpp`). Every building goes through `make_mesh_part` and so has the chain (a streamed place's far version too: levels of its own over its coarse copy); `VIBE_LOG_LOD_AUDIT=1` writes per place / list what is drawn now: parts, parts with levels, triangles whole -> coarsest, displaced parts, far-card candidates and why not. At the far view (1560, 200, 150) looking south: launch_site 140 parts / 54 with levels (the far version) 27.7k -> 4.3k tris, office 12 / 10, houses 10 / 6, service_station (near) 31 / 31 (mean 6.3 levels) 291k -> 1.2k, tower 11 / 9 73k -> 0.8k, hospital 19 / 16 52k -> 0.7k, airfield 47 / 38 81k -> 1.8k, Shoreside (its one far model) 57 / 5 1.4k, highway objects 122 / 37, rock formations 830 / 830. What was missing, fixed at the root: (1) a part with screen-space displacement (`ssdm` > 0: the station's brick, asphalt, tile and cladding, the castle's masonry, chalk and sandstone rocks) never took a level at ANY distance (`part_lod_pick` returned the mesh for it, because `ssdm.cpp` draws it again whole) - now whole only within `kSsdmWholeWithin` 56 m (the displacement's reach 48 m + its amplitude; `ssdm.cpp` static_asserts it), its levels beyond (`VIBE_SSDM_WHOLE=1`: as before). (2) The far cards took only home's level, the site, the highway stretches and the landmarks: the airfield, Shoreside, the quarry, the works depot and the station's detail stream as places of their own and were drawn part by part at any distance - now every static part of `mesh_parts_now` is a candidate (`VIBE_PART_IMP_OLD=1`: the four lists only). (3) The "flat and wide" rule (height under a tenth of the width) also threw out the launch site's row of houses (parts by material over the 80 m row, 6 m high) and Shoreside's far model: flat now also needs a height under 2.5 m. (4) Out-of-view groups are no longer baked and no longer hold their block as in use (with the new lists all 32 blocks were taken and a group in view waited); the parts' candidacy tests the cheap rules first and the cars by their array (walking the 6 700 parts with a sorted-list search each cost ~0.3 ms CPU). Measured at that view, 1280 x 720, before -> after (1)+(2): colour-pass mesh-part triangles 433k -> 218k, sun map 48k -> 32k, GPU part cull 329k -> 114k triangles drawn (of 715k whole), cards 14 -> 18 (166 -> 186 parts not drawn); the rocks 100-500 m off at level 1-2 instead of whole. GPU pass times not comparable: two other game copies ran during the second run (frame sum 6.1 -> 28 ms everywhere). Left: per-area merged meshes beyond the cards (the cards are that tier; draw calls are already batched), rock formations on cards, the airfield's runway / apron and roads (wide or flat) keep their own levels.
- **The traffic centre and traffic lights (2026-12-02)**: `src/npc/traffic_centre.h` is the one place that watches the road and runs every traffic light. It knows the traffic from the one space of all vehicles (`npc/vehicle_space.h`), so it needs nothing from the vehicle systems. Per junction: approaches (a lane up to its stop line: queue, somebody coming, a siren, through-put, wait) and phases (streams that go together). A green lasts as long as it is used (least 6 s, longest set from the queue, up to 50 s) and ends only when another stream waits; the main stream rests on green. Its measures: the middle is cleared before the next green (all red until nobody is in it, 15 s at most), a siren gets green at once, a long queue a longer green. `report()` says it all (VIBE_LOG_TRAFFIC=1, every 30 s). Tests: `tests/test_traffic_centre.cpp`. The engine's half is `src/engine/vk_engine/places/signals.cpp`: where the lights stand (now: the tower's T junction with the south highway - add a junction there with its approaches) (2026-12-10: and the shopping centre's two, in three phases with a protected turn and walkers' heads - "Kestrel Court's traffic, lights and crossings"), their models (`tools/signal/make_signal.py` -> `levels/city/signal`), and how a red light holds traffic: a bar 1 m wide in the outer half of the lane, 2 m past the stop line, given to the traffic and the commuters as an `npc::Obstacle` and put in the vehicle space for the lorries and ambulances; it comes down only when nothing stands on the line. Rules learnt: the bar must be narrow (a lane-wide bar stopped the cars turning in past it in the next lane) and the stop lines 18 m back from the middle (the turns sweep through both lanes nearer than that); a junction with lights has no give-way lane (`turn-out` is `minor` only under VIBE_NO_SIGNALS). The lights are decided on each machine from what it sees - not yet sent over the network. Also there: the car park's gate (`tools/signal/make_gate.py`: portal, booths, raised barriers, walls, parking sign; solid boxes in `world_.aabbs`) and the stop lines. The jam at the tower had three causes, all in `src/npc/commute.cpp`: a route that FOLDED BACK 3 m where one lane hands over to another that begins short of its end (make_path now takes the points past the new lane's beginning off - "the way never goes back"); a car backing out of a bay and one coming down the aisle holding each other (the one backing out returns into its bay for 3 s); and somebody on foot who could not step aside along the bumper of a car that had crept up to him. A car that waits at red still counts as standing for the stuck log. `levels/city/signal/` must ship in a release.
- **The launch site moved inland (2026-12-02)**: the pad, its office, houses and car park stand 100 m further from the coast - `kLaunchSiteX = 1500` in `terrain.h`. THE COAST ROAD STAYS: `highway.cpp` plans it round `kLaunchRoadX = 1600` (where the pad stood), and `levels/city/world/home.places` keeps the old terrace as a second `shape disc` of `launch_site` - the road's ground is part of its plan, so neither may follow the site. Anything that asks "how far from the pad" for the ground must take the nearer of the two discs (`pad_dist` in `tests/test_world_places.cpp`). Older notes in this file that give launch site places (the parked jeep, the control house, the car park's ramp) are 100 m too far east. In `rocket.cpp` `place_parking`: THE ACCESS ROAD from the car park's east aisle to the coast road's edge (found with `highway::nearest`), a slab in 2 m pieces each at least 12 cm over the ground as it lies, with drive pads, a walker's floor, centre dashes and edge lines; THE GATE 50 m out (`launch_gate_`, `levels/city/signal/gate_site.mesh` from `tools/signal/make_gate.py` `gate(False)`: portal with a hazard band, two booths, barriers, flank walls; solid boxes by the script's numbers) with its guards from `levels/city/places/launch_site/gate.nav` (`npc_world.cpp` `add_site`; the bus riders walk in past the south booth); THE FENCE round pad, office and car park (posts 3 m apart on the ground, three rails, bars, one solid box a run; gaps at the gate and at the houses' lane). A release must ship `levels/city/places/launch_site/gate.nav` and `levels/city/signal/`. Also at the tower junction since the same day (`signals.cpp`): marker posts on the corners (`post.mesh`) and parking signs 45 m before it (`psign_r/l.mesh`).
- **Sharks in the sea (2026-12-03, "make sharks in the sea with realistic animations. high quality model in blender")**: `src/npc/shark.h` (header only; `tests/test_shark.cpp`, tag `[shark]`) is the animals - a plain `Shark` struct each, `step(World, Sea, prey, dt, events)`, `stream`, `scare`, `hit`, `hurt`; no engine types, the same result for the same calls (a server module can run it as it is). `Sea` is two callbacks: the bed's height and the open sea's surface (no sea = surface not above the bed: land, rivers, lakes). **What they do**: cruise from point to point along the coast at a depth of their own, circle, come up so the dorsal fin cuts the surface (a ripple where it cuts: `add_water_ripple`), keep out of the shallows (four times a second each looks at the water column ahead, ahead-left and ahead-right and turns to the deeper side; a great white wants 2.6 m, a reef shark 1.3 m) and apart from each other (to its own right of the other, one over and one under). Somebody in the water within 55 m of a great white: Stalk (it comes), Orbit (round the prey, the circle drawing in from 10.5 to 5.5 m over 14 - 26 s), Attack (it rushes only once it points at the prey - slow it turns tighter; jaws opening from 5 m), a bite within 0.95 m of its mouth (`Events::bites` -> `mp_->health` -34, blood, the same respawn as any death), Leave, round again. The reef shark (1.9 m, the same model slimmer and browner) comes and circles and never bites. A blast (`spawn_explosion` -> `sharks_noise`) or a bolt passing within 9 m: Flee (deeper, shy for 30 s). Bolts hit a capsule along the body (`shark_bolt_hits` in combat.cpp beside `npc_bolt_hits`: 22 a bolt of 100 / 35 health, blood); out of health: it thrashes 2.6 s, rolls belly-up and sinks to the bed. **How it swims** (no animation system, no clips): a wave runs down the spine, `amp(s) ~ 0.03 + 0.97 s^2.3` (2 cm at the head, +-0.3 m at the tail's tip when cruising, wider in a rush), one wave 1.05 body lengths; one beat carries it 0.62 of its length, so the beat's rate is the speed's (0.5 Hz cruising, 3 Hz in a rush); it beats 4 - 10 s and glides 1.4 - 3 s (the tail only trims), now and then a short rush; the bank follows the turn rate and the body bends along the path being swum (curvature = turn rate / speed). `pose_spine` lays the joints along that curve keeping every bone's length. **Shown** by `vk_engine/people/sharks.cpp`: the model is one skinned mesh at three levels (`tools/shark/make_shark.py` -> `assets/shark/shark_lod0..2.qsk`, 34 k / 5 k / 1.1 k triangles, 17 bones: 13 of the spine, jaw, upper teeth, two pectoral fins; every surface a parametric grid - body sections from a table, fins lofted aerofoils, the mouth a U cut into the underside with palate, floor and two rows of teeth each way); the pose is 17 matrices a shark pushed into the people's bone palette (`body_push_rows`: one of the 48 characters a frame each - with the station full of people a far shark may go undrawn) and skinned by `cube_skin.vert`, which also gives each vertex its place in last frame's pose (motion vectors). Drawn after the people (`draw_sharks`) and into the depth pre-pass (`draw_sharks_depth`, its own depth-only pipeline on the same vertex shader and matrices) so the water's cut-out shows them from above. The skin is `shaders/shark_skin.glsl` (normal index -17 in `cube.frag`): countershading with a torn line along the flank, gill slits, scars, pores, eye, gums, teeth - laid out in the skin's own coordinates (uv.x along the body, uv.y = 2 x part + v). Streamed: five within 290 m of the camera (3 great whites : 2 reef sharks), made 110 - 190 m off in water deep enough, freed beyond; nothing but the three files at start-up. **Measured** (river mouth sea, 5 sharks, 1280 x 720): the step and the poses 0.03 ms a frame on the main thread. **Not there yet**: no shadow on the bed and not in the ray-traced scene; other players are not prey and the sharks are not replicated over LAN (each machine has its own); the belly is lit only by the ambient under water (it reads dark from the side); blood under water is the land's drops; no sound. Hooks: `VIBE_NO_SHARKS`, `VIBE_LOG_SHARKS`, `VIBE_TEST_SHARK="dist[,turn,phase,jaw,kind,up]"` (one held before the camera; `up` -100: at the surface with its fin out), `VIBE_TEST_SHARK_PREY=1` (the camera is prey), `VIBE_TEST_SHARK_NEAR=<m>`, `VIBE_TEST_SHARK_MOOD=surface`. Test view: under water `1800 16.5 552` yaw 1.571.
  - **The megalodon (2026-12-25; the owner: "a really big shark. super realistic and scary ... a rare sighting")**: kind 2 of the same system (`npc/shark.h` `kGiant`), 17 m, 3200 health.
    *Rare*: `stream` counts the seconds somebody spends over water of 32 m and more (not higher than 40 m above it); it comes after 4 - 12 minutes of that, the next one 20 - 45 minutes later, never two. `send_giant` starts it 120 - 160 m off, 26 m down.
    *A visit, not a life* (`step_giant`, `enum Act`): **Pass** (out of the dark, 13 m beside a swimmer, 9 m under a boat), **Round** (34 -> 21 m circle, 42 - 60 s; round a boat with the fin out), **Vanish** (36 m under him, 9 - 15 s of nothing), **Strike** (straight up at 17 m/s; within 2.9 m of its mouth a bite of 92 - a healthy swimmer lives, once), **Breach** (nearer the surface than 4 m, nose up: thrown, only its weight moves it, it tips over and falls on its side; beside a boat by 30 m, never into it), **Away** (down; about every second time once more if he is still in the water). Everything answers late (turn, pitch, beat eased at a third of the great white's rates; `grip`). The other sharks within 95 m bolt; nothing frightens it; shot, it goes down - and comes up.
    *Its body*: `tools/shark/make_megalodon.py` (`make_shark.py`'s surfaces with its own tables, teeth, fins, relief; `-- --shots <folder>` renders it in Blender) -> `assets/shark/mega_lod0..2.qsk`, 144 k / 14 k / 1.8 k triangles, 26 bones: the pectorals' outer halves, back fin and tail lobes trail the beat, the gill flaps breathe, the eyes roll back white as the jaws open. Skin: `shark_skin.glsl` `mega_skin` / `mega_normal` (tex_params.z = 2), scars per flank by the rest position's side.
    *Its second head* (2026-12-26, the owner with a picture: "can be nicer"): tall and blunt, the mouth cut high into the cheeks (`MOUTH_*`), a vaulted palate, a floor with a tongue and a gullet (`inner`), skin stretched at the corners (`web`), the throat widening as the jaws open; fewer, larger teeth. The skin: white to just under the eye with a torn edge, wrinkles where the jaw works (`mega_folds`), pink gums and gills; round the snout's tip the patterns go by the place (`mega_tip`: by v they met in pleats). *Lit as water lights*: `cube.frag`'s wet band and seabed tint are for rock and skip the sharks (`sw_wet_albedo` turns a white of 1 black), and `deferred_lighting.frag` THE LIGHT IN THE WATER gives every mesh light from all round while the eye is under water.
    *Round it*: `people/megalodon_fx.cpp`, from what each machine sees of it (nothing on the wire): wake and foam of the fin, the burst where it comes out, water pouring off, the fall along its whole length, view shake; sounds made by `engine/mega_synth.h` (`assets/sounds/mega_*.wav`): dread by distance, the rush, the crash, the swimmer's heart. Protocol 76 (kind and mood `Breach`). `VIBE_TEST_MEGALODON=<0..3>` calls it at once, `VIBE_TEST_SHARK=17,1.571,-1,0.2,2` holds one before the camera.
    *For the film*: `VIBE_TEST_MEGALODON="3,<frame>,<m off>,<m under the eye>,<bearing>"` begins the strike at that frame; `VIBE_TEST_SHARK_EATS=1` puts the film camera in its mouth from the bite on.
    *Streamed*: both shark models are read by a worker and uploaded one level a frame when a shark is near enough to be seen, and given back after 20 s unused; on land far from the sea the whole system sleeps (`near_sea`: one look every 2 s, no step, no poses).
- **Gates that work (2026-12-02)**: `src/npc/gate.h` (header only; `tests/test_gate.cpp`, tag `[gate]`) is one barrier: a boom across one lane, DOWN until a vehicle stands before it, a CHECK (`check_s`), RISING, UP while it drives under, FALLING behind it. It reads the road from the one space of all vehicles (`gate_look`), so every system's cars and the players' open it alike. A LOCK is two barriers on one lane with `after` set to each other and `need_clear` on the first: one vehicle stands between two booms that are down for as long as the second one's check takes. `src/engine/vk_engine/places/gates.cpp` places them (called from `signals.cpp`'s three hooks - no other wiring): the tower's gate plaza (eight quick ticket booms that stay up for the next car waiting: `engine/gate_junction.h`), the launch site (`launch_gate_`, 3 s), the airbase (the same plaza as the hotel's, each way in with a scanner over the car that waits: "The airbase's gate plaza and its bus station" below; until 2026-12-27 a scanner between two booms). A boom that is down is a bar on its lane exactly as a red light is (an `npc::Obstacle` 63000+k and a box in the vehicle space) - laid only where nothing stands; players are not held. Models: `tools/signal/make_gate.py` -> `levels/city/signal/boom*.mesh` (hinged at the origin, along the mesh's +z), `gate_lamp_r/g`, `lane_*`; material `g_scan` in `rocket.cpp`. `tools/airfield/make_airfield.py` no longer builds fixed arms. `VIBE_NO_GATES`, `VIBE_LOG_GATES`. Not replicated over LAN (each machine runs its own booms, as with the lights).
- **Commuters pass a wreck (2026-12-02)**: `npc/commute.cpp` `step_drive`, "PASSING WHAT STANDS FOR GOOD". A body on the car's line that stands for good (`stands_for_good`: a dead commuter, or anything the vehicle space has as parked that is a vehicle - never a light's or a gate's bar) is stopped for 9 m further back than a waiting car, and twice a second the car looks whether the strip beside it is free (`strip_free`: left first, then right; nothing in it, nothing coming down it within 110 m). If so it moves over with the same lateral offset the siren rule uses (`c.yl`, negative = left), drives round at 5 m/s and returns to its line 4 m past it; a second wreck just beyond extends the pass. While passing, what it follows is what lies in the strip, not on its line (`by_path` gives the signed offset). Test hook `VIBE_TEST_CAR_KILL=<frame>` wrecks the nearest driven car. NOT done: turning round when neither side ever clears - such a car waits, and is taken off the road once unseen, as before.
- **Road mouths and joins (2026-12-02)**: where a mesh road meets a field-drawn road it gets rounded corners whose circle touches the OTHER road's edge as that edge really runs (found row by row with `highway::nearest`, d < 5.4) - the airfield's mouth is 14 degrees off square (`airfield.cpp`, `Corner`), the launch access road's is near square (`rocket.cpp` `place_parking`, and it laps 0.9 m onto the coast road). Edge lines go round the corners; give-way dashes cross the leaving lane. Anything laid on the ground must be laid on the ground AS DRAWN FROM CLOSE BY: all the raymarch octaves plus `raymarch_ground_relief` - with 9 octaves the field's relief came up through the launch access road within 20 m of the eye. The tower's gate has an asphalt apron from the car park's slab back over the drawn road's rounded tip (`signals.cpp`). The launch site's fence steps out round the four houses.
- **The shore is a beach; prints on it (2026-12-02)**: `terrain_rm_main_ground.glsl` `beach_w` was "below 2.5 m" from when the sea lay at 0, so no real shore had ripples or took prints; it is now also the band up to 1.2 m over `scene.water_params.y`. `environment.cpp` `update_footprints` lays prints in the same band (keep the two in step) and fades those within 25 cm of the sea's level in 20 s. On the beach a print is deeper near the water (0.45 .. 0.8 of the foot's depth), its floor darker and cooler the wetter the sand, with a pale rim of dry crumbs higher up (`terrain_rm_main_light.glsl`, "PRINTS ON THE BEACH").
- **A sea that is not white; rocks that lie in the ground (2026-12-03)** (the owner: "the waves of the sea are super bright and white. can it be more like reality. more streaks ... the resolution or mesh seems to be very low"; "some rocks are really sticking out with many next to each other ... a little less"). Switches: `VIBE_OLD_SEA_LOOK=1` (scene `water_wet` bit 262144, `water_wet.cpp`), `VIBE_OLD_ROCKS=1` (`world_props.cpp`).
- **The sea's blocks, measured; the rule for rocks in groups (2026-12-03, second round)** (the owner: "the resolution or mesh seems to be very low. can it be more smooth"; "some rocks are really sticking out with many next to each other"). **The blocks on the sea were tested, not guessed** - the beach view at 1280 x 720, wind 10 m/s: (1) render scale 1 without the upscaler: the foam's edges and the mirror's shapes are sharp, the water pass 1.1 -> 3.7 ms - so the blocks are render pixels (640 x 360) that the reconstruction does not rebuild; (2) `VIBE_NO_WATER_TAA=1` (water with the plain guides and full history) at half size: the foam's edges fine again - so it is the GUIDES, not the mesh (2 px cells) and not the motion vector (the surface's reprojection, right for foam that rides the surface); (3) at full size the mirror was still cut into flat facets near the eye - the FFT cascades are 64 x 64 (texels of 21 - 64 cm) and their slope was read bilinearly. Three causes, three fixes, none of them more render pixels: **the foam is in the guide** (`terrain_rm_main_water.glsl`, at the G-buffer: the guide's albedo was the refracted bed's alone, so the white on the surface was "light on a rough floor" to the reconstruction - smoothed, rebuilt from a history a water pixel keeps little of; now the sea's foam cover mixes its white into the albedo guide and the edge is placed at the window's resolution like any texture); **a magnified cascade is read through a cubic B-spline** (`water_waves.glsl` `ww_cubic` / `ww_tap`: four bilinear taps where a texel covers more than a pixel, the mips elsewhere - the slope is smooth in its second derivative, the mirror bends instead of breaking); **a threshold on a jump is widened by the pixel** (the surf's white water: `fwidth` of the amount into its smoothstep, so a front's edge fades over one pixel instead of cutting it). And the swash's sheet behind its roll is 0.55 foam going up, not 0.8 (`water_surf.glsl`): with the white water's thresholds it was a flat white plate metres wide, the brightest thing on the coast; now it breaks into lace and clots, and its white follows the lace. All under the sea look's switch (`VIBE_OLD_SEA_LOOK=1`) except the cubic (`scene.water_fft.y`) and the sheet's number. **The rule for rocks in groups is one header** - `engine/rock_rule.h` (pure functions, `tests/test_rock_rule.cpp` `[rock_rule]`): a cluster is its main rock and at most three others, none within 0.87 of the main rock's width of it, none as large; 30 - 72 % of each lies in the ground, the small ones deepest; none tipped past 26 degrees. `world_props.cpp` (the home tile's boulder clusters) and `vk_engine/nature/rock_formations.cpp` `place_lanes` (the formations at every road's cuttings, banks and sides) both ask it. **Beside a road** a formation stood every 0.85 of its width + 3 - 14 m - buttresses 15 m high and pillars 8 - 10 m, piece on piece: now `lane_gap` (1.9 x its width + 12 - 38 m: more bare bank than rock), `lane_bury` (a fifth to a third of its HEIGHT let into the ground), sizes x 0.85, layered pieces tipped no more than 26 degrees (was 45), and where the beds stand upright a stack becomes a boulder instead of the upright pillars (64 -> 45 at cuts on the home tile, no pillars left at a cut; the two gates keep theirs). `VIBE_OLD_ROCKS=1`: as before, both systems. **No bush through a rock**: the bushes never asked where the rocks are - every rock stood leaves a footprint (`rock_fp`, 8 m cells) and a bush whose stem would be inside one is not planted (a bush has its own random numbers per try: nothing else moves). With the foam in the guide the windrows came out as ruled chalk lines from a few metres over the sea: their rim is now the whole half width and their cover 0.36 - 0.62 (was 0.62 - 0.9). **Open:** thin water over the sand still shows rows of render pixels (the refracted bed, not foam); the bore's white is still one plate while it runs in; ferns and grass still grow through the foot of a home-tile boulder or a limestone slab (those rocks are not in the tops picture the plants read - `rockf_tops_poll` holds the kit's formations only); a tree may still stand in a spread cluster member (trees share one random sequence: leaving one out moves every tree after it); the cost of the final state was not measured alone - other copies of the game were running (the cubic alone: no change to see, water pass 1.10 against 1.14 ms). Rule for the next one who stands rocks in a group: ask `rockrule`, do not write a fourth set of numbers.
- **Surf with a breaking line; no rows in thin water; a sea that keeps its colour at a low sun (2026-12-03, sea round 3)** (closing what the second round left open: "the surf zone is still a broad bright white band and an incoming bore one solid white plate; thin water over sand shows rows of render pixels; at low sun the sea goes dull olive with lilac foam"). Files: `shaders/water_surf.glsl` (`su_at`), `shaders/terrain_rm_main_water.glsl`. Before / after on the beach (`1722 22.8 552`, yaw 1.571, `VIBE_TEST_WATER_WIND=10`; cfgs `build/trshot/fixc_*.cfg`, the after ones with `day_length_minutes = 0` - that FREEZES the clock; with the day running a slow test run drifts by a game hour). **The surf's white is two things now** (`SuAt.roll` beside `SuAt.foam`). It was one amount: 1 for 1.5 - 3 m behind a front, then a tail of 0.5 over 8 m, and the shading thresholded that amount into solid clots - four fronts in a zone of 40 m made a white belt, the bore a plate. The ROLL is the white water itself: the crest's line as it spills (0.7 m), the bore's tumbling face and top (0.45 - 0.95 m by the depth), the swash's leading edge (0.3 m going up, little coming back) - only the roll is drawn solid, frayed along its length. The FOAM is what a front leaves: 0.62 e^(-d / 2.2 m) + 0.2 e^(-d / 7 m) behind the bore, 0.36 at the swash's roll falling to 0.15 three metres back and thinning as the sheet drains - an AMOUNT, which the sea's foam texture turns into lace where it is thick and streaks where it is thin; never thresholded into a plate. The sheet over the sand is thin water with that lace on it: the wet sand shows through, and `shore_wet.glsl` (unchanged) keeps the sand dark up to the swash's mark behind the backwash. The surface's height (`eta`) is untouched, so the CPU twin (`water_fx.cpp surf_eta`), the grid, the solver and the spray are in step as before. **The rows in thin water had three causes, all in how the shallows are sampled low over a beach, where a pixel is 3 - 6 times as long along the view as wide**: (1) the foam texture (veins of 7 - 22 cm) went to its mean by the pixel's WIDTH, so a vein across the view was in one row of render pixels and not in the next - and since round 2 the guide kept those rows sharp; the footprint is now the mean of the pixel's two axes (`pxf`), and past the fine texture the sea's lace (`wt_sea_lace`, cells that follow the pixel) takes over, so far foam stays lace instead of going to a flat milk; (2) the refraction's bend by the ripples jumped row by row for the same reason - it is filtered by the pixel's length along the view (none where that is 30 cm); (3) the guide said "white" over the sheet's last centimetres, where the picture is the bed's (`wt_edge`) - the foam in the guide is now x the soft edge. **Low sun, four causes**: (1) the sun's light INSIDE the water was its full beam whatever its height (only a step at the horizon) - an orange beam x the blue-green albedo; it is now x the surface's transmission x the refraction's spread (a fortieth at 3 degrees, 1 from 37 degrees up: the day's sea is as it was); (2) the water's colour is one RGB albedo with a grey extinction, which under a yellow sky gives olive and leaves the sand under a metre of water yellow - below a sun of ~23 degrees the light out of the sea (in-scatter + bed) is brought toward its own brightness in blue-green (0.8 at the horizon); (3) the sky as drawn has its yellow dusk band all round the horizon and the sea mirrored it on every side - what the sea mirrors is brought to steel by how far the view is turned from the sun (nothing in the sun's quarter: the glitter path and the warm sky behind it stay; 0.7 with the sun at one's back). (2) and (3) are GRADES kept in the water, not physics: the right fixes are a spectral extinction and a dusk sky that is blue-grey opposite the sun (the sky's files); (4) foam: the sun's share was x its height (a level sheet's Lambert: nothing at a low sun, so foam was the dusk sky's lilac) - foam is a heap of bubbles: 0.60 + 0.12 x height (the same at 41 degrees), and at a low sun 0.6 of the sky's share takes the sun's hue. All of the low-sun and row fixes are under the sea look's switch (`VIBE_OLD_SEA_LOOK=1`); the surf's roll / amounts are not (the switch does not bring the old belt back). Sea only (`wt_seak`): lakes and running water are as they were - a lake at dusk has the same olive, open. **Cost** (gpu-passes `w_terrain_water`, medians of a run's once-a-second lines, on a machine other copies of the game were running on): the close beach view at noon 1.06 -> 1.05 ms, the beach view at dusk 1.14 -> 1.24 ms - a tenth of a millisecond at most (one more lace lookup where foam lies beyond the fine texture's reach, none of the fine texture there). **Pictures** (`build/trshot`): `fixc_nc_b4` / `fixc_nc` (noon, looking down at the swash), `fixc_n_b4` (noon, level), `fixc_e_b4` / `fixc_e` (dusk, the sun behind: olive with lilac foam -> steel with peach foam), `fixc_l2_b4` / `fixc_l2` (dawn, toward the sun: the glitter path on a steel sea, the foam the sun's white). **Open:** the before pictures were taken with the day running (the dusk one up to half an hour later than its 18.3); a rising front's face before it breaks is not in the pictures (no bore ran in at the moment of the shots: the roll on a bore is seen in the code's numbers only); in the round-1 close picture the sheet's foam ended along a straight line a few metres long (a tile's or the sheet's hit's edge: `fixc_nc_r1`, not seen again, not chased); lakes and the river at dusk; a spectral extinction and the dusk sky opposite the sun instead of the two grades.
  - *Why the sea was white* (`terrain_rm_main_water.glsl`, three causes, each measured in a picture first - beach `1722 22.8 552` yaw 1.571 and open sea `2200 30 616`, `VIBE_TEST_WATER_WIND=10 / 18`): (1) **one mirror per pixel** - Schlick at the pixel's MEAN normal (near 1 at a grazing view) times the sky where that one ray points, which seen from a shore is the pale haze on the horizon: every wave back was a white sheet. A pixel of sea holds many facets; the ones in view are tilted toward the eye. Now "THE ROUGH SEA'S MIRROR": the mean Fresnel of a Gaussian slope field (Bruneton's fit, `(1 - cos)^(5 e^(-2.69 s)) / (1 + 22.7 s^1.5)`, s^2 = the cascades' slope variance the mips hide, `wt_sea_var`, + 20 % of Cox-Munk for what lies under the finest cascade) and the mirrored ray lifted by twice the visible facets' mean tilt, `s^2 / (elevation + 0.8 s)`. Sea only (`wt_seak`); lakes and running water keep their mirror. (2) **foam at albedo 1** (`wt_white`): twice as bright as sunlit sand; x 0.60 at the sea. (3) **the foam's patterns**: the whitecap lace was a 2 m noise (a smooth pale blob), `wt_foam_tex` goes to its flat mean where a pixel passes 9 cm (35 m off at the test size), and the wind's streaks were a noise thresholded into ribbons 1 - 2 m wide at 70 % white, from 11 m/s only.
  - *The sea's foam now* (`terrain_rm_water.glsl`): `wt_sea_lace` - veins, holes and clots whose cell follows the pixel (two neighbouring octaves cross-faded, never under 0.35 m), so foam is lace at any distance; whitecaps only where the cascades fold (amount `fold^4`, thresholded through the lace, a frayed rim); far out Monahan's coverage as before, laced. `wt_windrows` - the streaks: four sets of lines 2.2 / 6 / 16 / 44 m apart and 10 - 50 cm wide, each the LEVEL LINE of a noise stretched 40 : 1 down the wind, its distance taken from the noise's own derivative (`noised`: where a value noise lies flat near the level there is no line - without that every lattice row was a blob metres wide, a veil of mist), broken along its length and through the lace, never thinner than 1.5 pixels (fainter instead), from a 3 m/s breeze (faint) to a gale (plain). The surf's solid white is frayed by the same lace. A crest standing over the mean level shows the water a little lighter and greener toward the sun (about a twentieth of the sunlight).
  - *"Low resolution"*: the blocks were not the mesh (the projected grid has 2-pixel cells and a per-pixel refine) - the water is drawn at the render size (half the window with the upscaler) and its patterns MOVE, so the upscaler has no history for them and shows the render pixels; any pattern with a hard threshold then stair-steps in blocks of 2 x 2 screen pixels. The rule (for anything new on water): no term may change faster than a render pixel - patterns scale with the pixel, thresholds are at least a pixel wide. Not done: motion vectors for the moving patterns, a higher-resolution water pass.
  - *Rocks* (`world_props.cpp`, the home tile's boulder clusters and lone boulders - 650 clusters, 1800 boulders): a cluster was 3 - 6 boulders 2.5 - 7 m across within a rock's width of each other, each sunk 12 % and ALL tipped by the same regional dip (up to 50 degrees): a row of teeth. Now, from a hash of each rock's place (`rk_hash`; the `u()` sequence is untouched, so every tree stands where it did): 30 - 62 % of a rock lies under the ground (small members of a cluster deeper), its tilt is 15 - 70 % of the region's and never over 26 degrees, a cluster keeps its main rock and about half of the others (at most 3), 1.45 x further out, 0.42 - 1 of their size, lower (squash x 0.72 - 0.92). The collider's top follows. The foot's soil and the ground paste (`cube.frag`, `ground_paste.glsl`) are unchanged and now meet the rock higher up its side.
  - *Black blotches on a boulder from 1 - 3 m* (`cube.frag`, the baked boulders' branch; `79.8 28.9 -33.9` looking north, pictures `build/trshot/sea_k2.png` before / `sea_k2c.png` after): ragged ink blots a few pixels wide on a boulder's SHADED faces. Not the occlusion rays' count (`ao_samples 0`: the same), not the scan's dark veins (a floor on its brightness did nothing but flatten the stone - taken out again). The cause: in a crack the sculpt's baked normal points along the crack's wall - a right angle off the mesh's face and past it - and the light that reaches a shaded face is traced FROM the mesh along the shading normal: into the stone, so nothing came back. The rule: a shading normal stays within ~70 degrees of the mesh's (`dot >= 0.34`). Also, by the bake's data (26 % of `rocks_bake.png` has occlusion under 0.16: every crack the bake's 12 cm rays could not leave, and the empty atlas between the charts): the baked occlusion has a floor (0.42) and a texel with neither occlusion nor curvature falls back to the mesh normal. Not done: the same clamp for the rock formations' material (`rock_form.glsl`) - not looked at from close by; a re-bake with longer rays (`tools/rocks/make_rocks.py`); grass tufts still grow through the limestone pavements' slabs.
  - *Measured* (`gpu-passes`, 1280 x 720 window at render scale 0.5, open sea at 18 m/s, six other test copies of the game on the same GPU, so only the order of size counts): `terrain_hit` 0.17 ms, `w_terrain_water` 0.32 ms, `water_grid` 0.08, `water_sim` 0.09 with the new look; no figure from the same minute without it (earlier quiet-machine figure for the water at sea: 0.54 - 0.58 ms for hit + water).
- **Lighting review (2026-12-02)**: seven places shot at day, dusk and night. *Signs* (`lights.cpp` light_static_from_mesh): a glowing tube gives 0.35 x its glow x area (`VIBE_NEON_LIGHT`), not 8 - the canopy's white line bleached the forecourt, the diner's red tube its room. *Lamps under a roof in the open* (a `shelter` of a .col): 1.2, a road lantern 5 (`VIBE_CANOPY_LAMP`, descriptors.cpp). *Dusk* (`environment.cpp`, `VIBE_OLD_DUSK=1` as before): the land's fill light falls with the sun (0.4 of noon's at the horizon, from 10 degrees up); the golden-hour colouring shifts the fill's HUE only (descriptors.cpp - it replaced the fill by a colour of noon's brightness); the sky is lifted from the horizon to 9 degrees under (`VIBE_DUSK_SKY`). `VIBE_LOG_ENV=1` prints what the light is made of. Open: a moonless night is near black away from lamps (by design, no floor); room lamps are a strong orange at night.
- **A crater takes the stones that stood there and is full of broken rock (2026-12-23; the owner: "remaining stones are
  floating ... make the hole very stoney"; `engine/crater_stones.h`, tests `[security]`).** *Cause*: the outcrop cells, the rock
  formations, home's boulders and the scree were laid once and never looked at the ground again. *Now* one rule for all of
  them (`crater_takes`: inside 1.45 radii it goes; a rock more than 1.5 times the bowl's radius is bedrock and stays), asked in
  `objects.cpp objects_craters`, `rock_formations_gpu.cpp`, `craters.cpp` (boulders with their boxes) and `scree_stream.cpp`
  (chunks made again). `crater_blocks` lays about 110 broken blocks on the new ground, the same on every machine (from place and
  size). Between them: stones of up to 0.5 m (`tuft_place.comp`) and a stony soil (`crater_earth`). The burnt decal is gone, it
  painted the stones brown. A home crater still takes 1.3 ms. *Not checked*: a crater on a bridge or road, two machines together.
- **Bombs: bare craters, thrown earth, cars and holes, the security centre (2026-12-03; the owner: "bomb craters should [not] have grass remaining. show only dirt. also when we hit a road" / "lots of dirt flying away with cool physics" / "the cars are driving through it like nothing happened ... let cars drive around it, even through grass. also let police come")**. *The crater list* (`engine/crater_shape.h`, pure: `crater_dims`, `crater_delta`, `CraterRec`, `crater_slots`, `crater_list_save/_load`; `vk_engine/people/security_world.cpp` `crater_note` / `craters_frame`): every crater made is kept (256), and (until 2026-12-04; see the next bullet) those away from home were written beside the stored ground as `<region dir>/craters.txt`. The shaders see the 24 nearest the eye (`scene.craters`), each staying in its slot while it is among them (the baked ground redraws only for a crater that came or went). *Only earth* - three places read the list: `tuft_place.comp` drops every candidate (tufts, turf, flowers, debris) within 1.5 bowl radii of a crater (`plant_gpu.cpp` sends the 16 nearest in `par` after the sea's rows, `P_PIX.zw`); `terrain_rm_shading_helpers.glsl` getMaterial paints a scorched middle, dark churned bowl, pale crest, dry lighter apron out to 1.5 radii; `crater_road_left` (same file) takes the highway's paving and verge away in the bowl and breaks it into 1.3 m slabs with cracks round it (`terrain_rm_main_ground.glsl` multiplies `hw_pave` / `hw_verge`) - the paint goes with the paving. *The blast* (`vk_engine/terrain/blast_dirt.cpp`, called from `spawn_explosion`): a fountain of soil, clods and stones as GPU particles under gravity and drag (asphalt pieces when `on_road`), a few big clods followed on the CPU so each landing gives a puff and crumbs (`blast_dirt_tick`), a ground dust ring, a column that drifts with the wind, late rain of crumbs. *One ground for every vehicle*: `car_ground(x, z)` (`jeep.cpp`) already has the craters (home height grid / region delta); the player's jeep remakes its ground patch when `region_ground_rev()` changes. *Placed cars have mass* (`npc/car_ride.h`, pure): each axle of an NPC car is a mass on a spring that can only push, over `car_ground` - slowly the same as before, over a rim at speed it leaves the ground and lands on its travel (log `[ride] car N ... left the ground for ...`; a hard landing costs it speed). A ground change of more than a drivable slope in one step is not a bump (the car goes with it). *A hole is an obstacle that stands for good* (`security_world.cpp` `hazard_obstacles`: craters deeper than `npc::kHoleMinDepth` within reach of a highway -> `npc::Obstacle{hole}` and a parked `VSys::Hazard` box in the vehicle space, so nobody is ever let through it). *Going round* is one decision for traffic and commuters (`npc/hazard.h` `pass_round`): the side with room within `kOffRoad` of the centre line, off the asphalt if it must (`drivable` callback: `offroad_solid` - no water, no steep ground), at `kHoleSpeed`, the opposing lane only when free; never through another vehicle. The quarry's lorries do the same in their own code (`npc/quarry.cpp` drive_step, ROUND A HOLE: stop 10 m short, `pass_round`, over and round at a crawl; no test of its own yet). The police drive the traffic's highway only: an incident more than 600 m from it is closed unanswered (the south highway, where the commuters and lorries drive, has no police yet). *The security centre* (`npc/security.h/.cpp`, pure; world side `security_world.cpp`): THE ONE CALL is `VulkanEngine::security_report(kind, pos, severity 0..1, radius)` (`IncidentKind`: Explosion, RoadCrater, ShotsFired, CarWreck, PersonHit - add a kind there and its hold time in `hold_seconds`); reports within 60 m merge; `tick` sends the nearest free unit to the worst waiting incident (`SecOrder::Send` -> `npc::World::police_send`: siren, drives there, parks `stand_off` short of it on the verge with lights, its officer gets out and stands by the hole), holds, then `Release`; a unit that cannot come (`cannot`) is replaced; unanswered incidents close after 600 s. Flares on the road before the hole are GPU particles. Explosions report themselves (`spawn_explosion`). Tests: `tests/test_security.cpp` (`[security]`, `[hole]`, `[police]`, `[ride]`, `[crater]`). Hooks: `VIBE_TEST_BOMB=<frame>,<x>,<z>[,<size>]` or `<frame>,<metres ahead>` (several with `;`; since 2026-12-04 no crater reaches a folder - see the next bullet), `VIBE_TEST_INCIDENT=<frame>,<kind>,<x>,<z>[,<sev>]`, `VIBE_LOG_SECURITY=1`, `VIBE_SECURITY_CAM=1` (the eye by the first unit on a scene), `VIBE_NO_SECURITY=1`, `VIBE_NO_HOLES=1`, `VIBE_NPC_NO_RIDE=1`, `VIBE_NO_BLAST_DIRT=1`, `VIBE_LOG_BLAST=1`.
- **Craters are the session's: a fresh start has none (2026-12-04; the owner: "i saw explosions holes in the road. should not be there on startup")**. *What was wrong*: away from the home tile a bomb's hole was stamped into the region store's height tiles ON DISK (`cache/regions/h_*.vht`, and their coarser copies) and, since 2026-12-03, listed in `craters.txt` there - so every later start had the holes of every earlier session and of every test run (the owner's folder held five tiles, all of them nothing but craters: three by the highway at the river bridge, one in the wood south of home, a 0.4 m dip in the 10 km copy near the south junction whose fine tile was gone). *The rule*: NOTHING of a crater is written to disk. `region::Store` has a `Session` (`engine/region_tile.h`): tiles in memory, shared by every copy of the store, that stand in for the file of the same sector - `load_tile` / `has_tile` / `load_index` look there first, so streaming, joining, coarser copies and drawing need to know nothing of it. A crater is stamped with `for_session = true` (`region::stamp`, `Store::save_tile`, `update_coarse`; `vk_engine/terrain/regions.cpp` crater job): the stored tile (or an empty one) plus the hole goes into the session, the file is not touched. A later save over a session tile (a brush stroke on holed ground) stays in the session too - the sculpting tool's work on such a tile is lost with the run; sculpt on ground without holes. The crater LIST (`security_world.cpp`) is no longer saved or read (`crater_list_save/_load` are gone); a `craters.txt` of an earlier version is deleted at start-up. Multiplayer is as before: the server's list of the session's craters goes to late joiners (`server_world.cpp`). Tiles written by EARLIER versions are not healed by code (a hole cannot be told from sculpting): the owner's `cache/regions` was emptied by hand (kept in `build/trshot/fix1_old_region_cache`); on another machine delete `cache/regions/*` if old holes show. (Since 2026-12-05 the store does it once by itself: `region::Store::kCacheVersion` 2 - a cache folder without `cache_version.txt` of 2 is moved aside to `cache/regions.before_v2` at start-up and the tiles are made again; `regions.cpp init_regions`, test "a cache of an earlier version is moved aside once".) Tests can no longer touch the cache: `VIBE_TEST_BOMB` / `VIBE_TEST_CRATER` write to memory only (`VIBE_REGION_TEST` still writes a test shape to the region folder - use `VIBE_REGION_DIR`). Test: `tests/test_region_tile.cpp` "a session's crater is read like stored ground and never reaches a folder". Seen: `fix1_cr_before.png` (three old holes by the bridge) / `fix1_cr_a.png` (gone; a new test bomb's hole there, the folder still empty after the run).
- **Aircraft that live on the ground: they taxi to places (2026-12-03; the owner: "make planes taxi to places").** Three aircraft stand on the apron's free stands (3, 4, 6) and every few minutes one starts up, pulls out and goes somewhere: the hangar's doors, the fuel point, another stand, the holding point short of the runway and back by the runway - or lines up, takes off, flies a left-hand circuit and lands. **The sim** is `npc/taxi.h/.cpp` (state structs and `step(dt)`, no drawing; the authority steps it, a client `apply()`s its bytes - net `kMsgTaxi`): **the network** `levels/city/airfield/taxi.net` (nodes with a kind and a corner radius, ONE-WAY edges with a speed, the runway's box), written by `tools/airfield/make_taxi.py` together with its paint (since 2026-12-11 the section `taxi` of `airfield.paint`, before the triangles of `taxi_marks.mesh`) (yellow centre lines with the same corner arcs, holding bars, stop bars, stand numbers, FUEL, arrows) - so the paint and the ways are one set of lines; the script also prints the least clearance of the 9.6 m outline to every collider (0.60 m, at the flood mast). **Rules**: (1) an aircraft is a tricycle - its main wheels follow the way, the nose wheel is steered at a point ahead (pure pursuit) within 50 degrees and 0.8 rad/s, and it turns only as fast as it rolls: NO pivoting on the spot; a place where it stops must have its way in and its way out in one line (`TaxiNet::check` refuses a network where not). (2) Every node and edge is ONE aircraft's at a time; an aircraft claims the node ahead and the edge beyond together and waits 14 m short of what it could not claim; short edges and the runway's nodes are claimed with what follows, so nobody stops where he blocks a turn or stands on the runway. The network is one-way, so there is no nose-to-nose; `tests/test_taxi.cpp` runs an hour of it with and without the shared space (no stuck aircraft, longest wait under 3 minutes). (3) THE RUNWAY IS ONE TOKEN: taken before leaving the holding point, given back clear of the runway (a flight: once airborne; taken again before final, else it goes round). The game tells the sim when it is somebody else's (`taxi_world.cpp`: a player's aircraft on it or low within 3 km on its line, the field's own jets, a player or a player's car on it) and the field's jets ask `taxi_runway_held()`. (4) NO GHOSTING: every aircraft on the ground is in `npc::VehicleSpace` (`VSys::Aircraft`; the sim's own under key 100, the flyable ones and the field's jets from 100, put by `taxi_world.cpp`); a taxiing aircraft looks along its way and stops for a car, somebody on foot, another aircraft, and the guard never moves it into anything. (Stand on a yellow line and the aircraft waits for you - and the ones behind it wait too.) **In the game** (`vk_engine/people/taxi_world.cpp`, its state file-local): each is a `SpacejetFlight` with `JetMode::Taxi`, so the existing code draws, shadows, traces and sounds it - `airfield_jet_state` turns the wheels, steers the nose leg (`taxi_steer`) and runs the exhaust from the sim's throttle (nothing glows on a shut-down aircraft), `pilot_audio_tick` gives it the synthesised engine only while its engines run; lights (beacon, navigation, strobes, the nose leg's lamp as fx blobs; the nearest one's taxi / landing light as a cone in the torch's slot after the player's own and a car's). They are there with the game's 'Aircraft' off; the anti-aircraft guns leave them alone; one that is shot down is `lose()`d (its reservations are freed; a new one appears on a free stand later). Aircraft near the eye drawn as parts: eight now (was four). Hooks: `VIBE_NO_TAXI`, `VIBE_LOG_TAXI=1|2`, `VIBE_TAXI_FAST=1`, `VIBE_TAXI_PLANES=<n>`, `VIBE_TAXI_FLY=0`, `VIBE_TAXI_TOUR=<t>[,<t>..]`, `VIBE_TAXI_SHOT=<turn|giveway|hold|stand|lineup|climb|final>` (+ `VIBE_TAXI_SHOT_EYE=<ahead>,<right>,<up>`), `VIBE_TAXI_TIPS=<out>,<up>,<back>` (the wing-tip lamps' place). Not there: ground crew; a player's AIRCRAFT or car is not stopped physically by a taxiing one (it stops for them, they can still drive into it); the circuit is kinematic (no weather, no failures) and the decision to go round is taken once, before final.
- **Nothing grows through a rock of the home tile (2026-12-03, third round)**: the home tile's boulder clusters and limestone pavements are vegetation instances (species 3, `world_props.cpp`), not formations of the kit, so neither the tops picture nor the plant scatter knew them - turf and ferns stood up through a boulder's foot and through the slabs. (1) `rockf_tops_poll` (`rock_formations_gpu.cpp`) draws them into the tops picture as BARE rock (mark 0.45, one texel wider than they are); `tuft_place.comp` keeps turf off bare rock from 3 cm above the ground (a top the ground lies on: from 25 cm, as before). `VIBE_NO_HOME_ROCK_TOPS=1` = as before. (2) `ScatterParams::rocks` (x, z, footprint radius; filled in `veg_zones.cpp build_scatter_from`): `scatter.cpp` takes the small plants inside a footprint out AFTER the placement, so every other plant stays where it was (log line `[scatter] ... taken out`: 4 349 plants out of 3 544 footprints on the home tile). `VIBE_LOG_HOME_ROCKS=1` logs where some of them lie, for a test shot.
- **Shoreside, second round (2026-12-03)**: what the first round left open.
  - *Every design is WALKED* (`tests/test_residential.cpp`, tag `[resi][walk]`): `make_shoreside.py` writes a tour into each design's `.col` (`walk x y z`, `tour()` beside the walls it passes; y -1 = height not checked): pavement, front door, every room, the stairs, the rooms upstairs, down, the back door and garden, out. The test walks it with the game's own player (`game::update_player`, his box and step height) against the design's colliders, as built and mirrored; every point must be reached with his feet on that floor. The same walk in the running game: `VIBE_TEST_RESI_WALK=<designs>` (capitals = the mirrored plot; `resi_test_walk`, log lines `[resiwalk]`). What it found, all fixed in the script: **a step up UNDER a lintel stops a man** - the step-up lifts him 45 cm, so a 2 cm sill under a 2.1 m door puts his head in the lintel (every front door, e's utility door): the collider at a door is level with the floor inside, whatever is drawn; **the stairwell's edge** over the second tread did the same (the last 15 cm of that edge is 22 cm thin as a collider); coat racks across the living rooms' openings and at the stairs' foot; c's dining table 55 cm behind the hall's door; c's wall band a lid over the whole upper floor; e's bath 40 cm behind the bathroom's door (a short bathroom has it across the front wall). RULE: a new design or a moved piece of furniture is not done until `[walk]` passes.
  - *The dark band along the foot of upstairs walls*: not the model and not the ambient light - the lamp list. A room's ceiling lamp was a light all round, so the lamp of the room BELOW (70 cm under the floor) was the strongest light by weight for the lower metre of an upstairs wall; it took one of the one or two places of the lights shaded exactly, its shadow ray found the floor, and the room's own lamp was left to the one pick among sixty with its weight capped. Inside Shoreside's box a room's ceiling lamp (`lights.cpp lamp_light`, `white`) now shines level and down only (full to level, nothing from 14 degrees above it; `VIBE_ROOM_LAMPS_ROUND=1` = as before). The price: a ceiling is lit only by what comes back from the room. The same would happen in any other building with rooms over rooms - the general cure is a pick that knows what the floor hides, in the lamp list itself.
  - *Windows at night* (`engine/residential.h window_lit / window_tone / window_colour`, tested): every window belongs to one of four groups (`win_a..d`, given in the script by a counter, so neighbours differ); per house two or three groups are lit (one house in six only one, none dark - `house_home`), each lit group in one of 11 tones (warm white, amber, a bluish television, a pink or green curtain). The window quads exist on the plain, the box and the far level (the far model is keyed by tone), so a lit window reads from the highway; curtains are strips on level 1. Not-home houses' room lamps are off at night (`resi_room_lights`). The street lamps' heads glow by night only (`glow x mix(0.5, 4, night)`; they stood lit at noon).
  - *Lawns* (`mown` records in the `.col`: each plot inside its fence, and the green; `home_grass_mown_`): the near-field bake's alpha is 222 there instead of 255 (`veg_stream.cpp`; everything that asks "may grass grow" still reads yes) and `tuft_place.comp` (`mown`) draws the same turf a third as high and even. Outside the fences the grass is as wild as it was.
- **Shoreside: a residential quarter of instanced houses (SINCE 2026-12-09 A PLACE PACKAGE, `levels/city/places/shoreside`, read by the one loader - "Places as data", step 3; what follows is its history and its content) (2026-12-03; the owner: "half way the intersection and the tower make a residential area. between road and the coast ... high quality middle class houses ... really make it complete. houses, parking, interiors ... optimized for closeup, medium to large distances. objects, groups, lods")**. Seventeen houses of five designs on 18 x 22 m plots round a loop of streets on the coastal bench east of the south highway at z 2715, with a green and playground, a 15-bay car park, kerbs, pavements, dropped kerbs, drives, carports and garages, fences, hedges, garden trees, mailboxes, bins, 14 street lamps, house numbers. *Where and how it is laid out*: `engine/residential.h` (no engine types; `tests/test_residential.cpp`, tag `[resi]`) - the origin and box (kept in step with `levels/city/world/home.places` `shoreside` / `shoreside_paving`: one terrace at 48.5 m, 40 cm lower under the asphalt), the road's way down from the highway (`highway.cpp` build_south_highway: a field-drawn side road, 6 m of asphalt, ~8 % over 215 m; `highway::shoreside_road_line()`), and the rule that carries a plot's frame to the quarter's: a plot is its design turned by QUARTER TURNS (a box stays a box, so colliders, roofs, pads and grass cuts are carried over exactly), mirrored or not, in one of four colour sets. *The models* are made by `tools/residential/make_shoreside.py` (Blender) into `assets/residential/`: `house_a..e.mesh` with groups `s.<material>` (shell: walls with both skins, frames, sills, gutters, internal walls and doors), `p.` (props: bins, mailbox, patio, shed), `l1.` (plain walls + window quads, ~150 triangles), `l2.` (a box under its roof, ~60); `house_*_in.mesh` (`i.`: the furniture of every room); `house_*.col` (the plot's colliders, lamps, roofs, pads, grass cuts, garden lines, number plate, parking spot); `street.mesh/.col` (and every plot: `house <design> <mirrored> <colours> <number> <x y z> <turns>`), `digits.mesh`, `shoreside.nav`. One code path in the script makes all levels (`LOD`, `detail(max)`), so the coarse models are the same walls with less on them, not a simplifier's guess. *In the game*: `vk_engine/places/residential.cpp`. **Nothing of the models is made at start-up** - only the `.col` files are read (a few kB). The quarter's parts are read on a worker within 3.2 km and given back beyond 3.8 km; the rooms' files within 170 m / beyond 260 m. **A house is an instance**: each design (and its mirror image, made by turning the triangles over at load) is on the GPU once - vertices, index-LOD chain, BLAS - and a plot is a COPY of the `CastleMeshGpu` records with its own `xf`, bounds, tint and texture (the rock formations' way; the batcher draws copies that share buffers as one batch). The copies are persistent (a copy rebuilt each frame would reset its cross-fade state). **What is drawn of a house** goes by the distance to its plot's box with slack both ways (`resi::pick_level`, `resi::shown`): shell < 75 m (out 88), props < 110 m, rooms < 28 m of the walls (out 36), plain walls to 380 m, the box beyond; beyond 520 m of the quarter everything is ONE merged far model (the boxes of all plots merged by material and colour + the streets' two sheets: 30 parts, 1 390 triangles). What is not in the drawn list is not in the ray-tracing structure either (`++hw_gen_` on a change). Street furniture is cut into 32 m tiles drawn within 110 m (house numbers 38 m); the lamps' heads are always drawn. *Night*: street and porch lamps are real lamps (`resi_lamps_near`); the rooms' ceiling lamps are real too, day and night, each fading out between 50 and 75 m (`resi_room_lights`); the plain levels' windows glow (two of three window groups a house, a different pick per plot - `resi::window_lit`), and a whole house's inner walls take a warm glow at night so that its glass does not go dark between where the lamps stop and where the plain level begins. *Life*: parked cars - the game's own car models as instances on three drives in four and half the bays, solid, in the one vehicle space as parked (`VSys::Hazard` keys from 0x800000), drawn within 70 m; residents are an added NPC site (`shoreside.nav`: benches, groups, walks). *Rules*: (1) anything placed per plot goes through `resi::to_site` / `box_to_site` - never a rotation by an angle; (2) a mirrored plot needs its own GPU model (winding), which is why the mirror is made at load and not in the matrix (`resi::matrix` has determinant +1 - a test); (3) `far` and `near` are macros where windows.h came first: no variables of that name; (4) the plots' test reads the model's own `street.col` - it found two plots sharing a corner on the first run, so the south row has three houses. *Measured* (1280 x 720, the profiler's `gpu-passes`, same views with `VIBE_NO_SHORESIDE=1`): close, standing on the north street: 5.94 ms against 5.24 (+0.70; the camera's pass draws 69 900 triangles after level picking and occlusion of the 429 000 in view, the sun map 194 000 more); 150 m off: 6.00 against 5.91 (+0.09; seventeen plain houses, 175 parts, 3 900 triangles of the quarter's); 600 m: 4.66 against 4.59 (+0.07; the one far model: 30 parts, 1 390 triangles); 2 km: 4.90 against 4.88 (the same 1 390). On the GPU: 587 parts for the quarter - the plots' shells 67 700 triangles (copies of 5 designs and their mirrors), props 16 100, plain 2 400, boxes 1 080, the street 1 500 and 8 700 along it, five car kinds (20 parked cars, 66 000 triangles each before their index levels - by far the heaviest thing in the quarter, hence 70 m) - and 207 parts / 51 100 triangles for the rooms while within 170 m. Hooks: `VIBE_NO_SHORESIDE=1` (no quarter, road or residents; the terrace stays), `VIBE_LOG_SHORESIDE=1` (streaming and every change of the drawn list with part and triangle counts), `VIBE_SHORESIDE_LOD=0|1|2|3` (every house at that level: shell + props, plain, box, the merged far model), `VIBE_SHORESIDE_NO_ROOMS=1`, `VIBE_SHORESIDE_NO_CARS=1`.
- **Car lamps as sections; the view shakes on a blow; two cars in one crash (2026-12-03; the owner: "make the headlights of cars a bit nicer. right now the light is just a bulb. but should it not be more like led light. really the shape of the actual light of the car? same with rear lights", "when we crash. can we add a little shake in camera", "when we crash into another car, can we make it a bit more realistic in getting and creating damage")**.
  - *What was there*: a car's lamps were two material groups (`*_light`, `*_light_red`) lit whole, an amber group never lit, and the glare was one round sprite of 0.42 m (0.2 - 0.3 m behind) at the two `headlights` / `tail_lights` points of car.json - a ball of light at each corner whatever the lamp's shape. The beam on the road (`scene_ubo.glsl car_beam_pattern` for the nearest car, a dipped cone in the light list for the others) and the red glow behind were there already.
  - *The models* (every `tools/<car>/make_<car>.py`, 14 vehicles): the lamp units are assemblies - housing, reflector bowl or projector barrel, clear lens where the car has one - and WHAT EMITS IS SPLIT BY MATERIAL NAME into sections (`engine/car_lamps.h`, the table at its top): `<p>_light` the low beam's emitter (projector lenses, square matrix cells, a sealed beam's hot centre), `_light_lens` the lit lens / bowl round it (the muscle car's, the roadster's and the jeep's sealed beams: a domed face with raised vertical flutes), `_light_drl` running lights (a blade, rings round the projectors, stacked bars, a hook, a strip across the nose - a different signature per car), `_light_red` tail guides, `_light_brake` brake sections and the high brake light, `_light_amber` indicators, `_light_rev` reverse lamps. RULE for a new car: use these names (the script's `NEED` table asserts them); an emitting face looks outward and stands a few millimetres proud of what is behind it; what is lit inside the cabin (a gauge needle) may use them too - it is no lamp to the glare (below). The bus (2026-12-03): every triangle of its lofted skin but the front panel was wound against its own normal - the rear light bar and the amber ends of both bars were back faces; `tri()` in `make_bus.py` now winds a triangle to the normals it is given, `lamps_face_out` asserts that every lamp triangle is wound to its normal and looks out of its end, and the previews are rendered with back-face culling.
  - *The engine* (`vk_engine/car_lamps.cpp`; state in `state/jeep.h`): `car_lamps_scan` when a model is read - the indicator group is split by side (a second group `...@r`), and every lamp group's triangles are gathered into SPOTS (clusters on a 4 cm grid: a projector, a blade, a tail bar; at most 40 a car, 13 - 31 on the present models), each with its middle, axis, half width / height / depth and its share of its section. `car_lamps_tick` (every frame, every car that stands somewhere, from `game_loop.cpp`): whether the car backs and whether it turns, FROM HOW ITS BODY MOVED - the same for the driven car, the traffic and other players' cars, so nothing new is on the wire -, then each lamp part's emissive: `car_lamps::level` - low beam 4, its lens 0.35, running lights 2 by day and 0.8 beside the beam, tail 0.45, brake 2.2, indicators 2.4 at 1.5 Hz (each car its own phase), reverse 1.8. A car indicates when it turns tighter than about 17 m at town speed (`indicate_step`: the driving code knows no "turn" as such); hazard lights for 12 s after a crash (`car_lamps_hazard`). The traffic's cars hold their brake lights while they stand with a driver (a queue is a row of brake lights).
  - *The glare* (`car_lamps_glare`, called by `jeep_fx`; the rule `car_lamps::glare`): one sprite per lit spot IN THE SPOT'S OWN OUTLINE as the eye sees it (a light bar glows as a bar), a rim of 3 cm at arm's length growing to 14 cm, dimmed within 6 m (the lit faces are in view themselves), never under three pixels across, brightest on the lamp's axis (a head lamp falls to a fifth 45 degrees off; a tail lamp is seen from the side), a thin streak across a head lamp one looks into at night; beyond 45 - 75 m the spots hand over to one point a side at each end, which dims with 1 / d^2 beyond 60 m (head) / 30 - 40 m (red) as before. `VIBE_TEST_GLARE_OLD=1`: the two round glows. Measured (night, twelve cars in a row with their beams on, seen from 200 m, 1280x720): the lighting pass 0.45 ms and the FX pass 0.22 ms with the spots, 0.46 and 0.22 ms with the two round glows - the spots cost nothing that shows.
  - *The beam*: the cut-off has its KINK - on the kerb's side (the right) it climbs at 15 degrees for 7 degrees and runs level (`car_beam_pattern`, and the dipped lights of the list, `light_list.glsl`); a car that backs throws its reverse lamps' white on the ground behind (`lights.cpp`, one more list light while it backs).
  - *Hooks*: `VIBE_TEST_LAMPS=<bits>` (1 low beam, 2 brake, 4 / 8 left / right indicator, 16 reverse, 32 running lights, 64 indicators held lit - every car), `VIBE_LOG_LAMPS=1` (each model's spots), `VIBE_NO_LAMP_STREAK=1`, `VIBE_TEST_CAR_PICK=<i>,<j>,...` (with `VIBE_TEST_CAR_ROW`: these cars side by side). Tests `[lamps]` (5 cases).
  - *The view shakes on a blow* (`engine/cam_shake.h`, tests `[shake]`, 5 cases; applied in `world_render.cpp compute_frame_view`, once a frame; the HUD is not part of the view). TRAUMA, not an amplitude: a blow adds to one number 0..1, it runs out in a straight line (1.55 a second: a full blow is over in 0.65 s) and the shake is its SQUARE - a light blow is a twitch, only a hard one throws the view about. The view TURNS by smooth noise (sums of sines of unrelated rates per axis, at most 7 Hz, read at the time since the blow: the same at any frame rate; at most 2.6 / 1.9 / 3.0 degrees pitch / yaw / roll at a setting of 100 %, capped at 3.5 whatever is added; measured in the game at the default 55 %, a wall at 60 km/h: about a degree an axis at most, gone in a third of a second), is PUSHED the way the blow went and swings back like a damped spring (at most 7 cm; a nod and a tilt with it), and the field of view widens for a quarter of a second (at most 3.5 degrees). In the SEAT view the push is the driver's head: further (11 cm), softer, slower to settle. All of it times the setting `camera_shake` (0 - 100 %, 55 by default; the menu's picture page). WHAT ADDS TRAUMA: the driven car's loss of speed in one physics step at more than 3 g, whatever stopped it (`car_damage.cpp`, beside "THE DRIVEN CAR'S OWN BLOWS": `trauma_of` - nothing under 1.5 m/s, a quarter at 5, all of it from 12 m/s; from below it is a landing or a kerb: `trauma_of_landing`, `trauma_of_jolt`, softer for the same speed); being struck by a car on foot (`car_hits.cpp player_struck`); A BLAST (`fx.cpp spawn_explosion`: `trauma_of_blast` by its size and how far - the shake most of everything for a bomb beside one, half of that at 45 m, a twentieth from 200 m -, thrown away from it) and a rocket's engines overhead (`rocket.cpp`: `cam_shake::hold` - trauma held while it rumbles, no push). The old shake of blasts (`cam_shake_`, a jitter of 37 - 89 Hz of its own) is gone: one shake, one slider (measured: a blast of size 0.8 some 20 m off - trauma 0.71, the view turned by 0.57 degrees at most, quiet after a third of a second). `VIBE_LOG_SHAKE=1`: every blow and each frame's turn, push and field-of-view kick while it lasts; `VIBE_TEST_SHAKE=<frame>,<trauma>`: a blow at that frame.
  - *Two cars, one blow* (`engine/car_crash.h`, tests `[crash]`, 7 cases; used by `jeep.cpp cars_collide`). What was there: the struck car went off with the striker's share of the closing speed by weight and each was dented "as by a wall at the closing speed" scaled by the other's mass - a glancing blow dented like a square one, where a car was struck did not matter, and an NPC car that struck something was not touched. Now, on the ground plan, each car a plate with a mass and a moment of inertia: (1) the IMPULSE along the contact normal from the speed the two POINTS OF CONTACT close at (the cars' speeds and their turning), restitution 0.08 - off the middle it turns a car instead of only pushing it, a lorry barely notices a saloon; (2) FRICTION along the surfaces, at most 0.45 x the normal impulse; (3) the ENERGY gone after the blow (kinetic before - after, with the turning) is SPLIT BY STIFFNESS - the softer structure takes the larger share, E_a = E k_b / (k_a + k_b); stiffness by WHERE a car is struck (`zone`: nose 1, tail 1.15, a corner at a wheel 1.5, the doors over the cabin 2.2) x mass / 1500 x toughness; (4) each car's share as the SPEED AT WHICH IT WOULD STRIKE A WALL to bend as much (`ebs` = sqrt(2 E / m)) - what the crumple field takes (`cdmg_->hit`, `car_npc_impact`: the wire's `Event::CarImpact` and `NpcCarPush` are unchanged, protocol 29 stays). Two alike head-on at 50 km/h each: each as into a wall at 50. A parked car struck at 60: each as into a wall at about 30 (it was 60: half the energy stays motion). A saloon into a standing lorry at 70: the saloon as into a wall at about 60, the lorry under 12. (5) the KIND (head-on, rear-end, T-bone, side-swipe) for the log; a side-swipe hands the sliding speed on, and outlines that slide along each other without closing leave a scrape every 0.12 s (a long shallow mark as the point moves). The point of contact is the corners of one outline in the other (`contact`), not the point nearest the striker's middle. Swept: `time_of_impact` over this step and the next, in pieces of 0.25 m (tested at 250 km/h) - and THE BLOW FALLS IN THE STEP IN WHICH THEY MEET, worked out where they meet (both outlines moved on to the moment of contact): at most one step's travel apart when the simulated car is one of the two (0.4 m at 24 m/s of closing; it was two steps - 1.2 m of air at 35 m/s, seen in the game), half a step for cars only this code moves. Face to face (the outlines square to each other within ten degrees) the point of contact is the middle of the stretch they share - with the nearest corner a square shunt from behind spun the struck car like a top (seen in the game). WHO: as before the simulated car into any car, anything that moves into a standing players' car; NEW: the striker gets its own share when it is an NPC car or a car sliding after a blow (it slows and turns), two cars of the traffic that meet strike each other (the host's to say, each pair once), a traffic car that runs into the simulated one dents both. The simulated car's own share goes in as an impulse where it struck (the cage: spread over the points near it; a rigid car 60 % of it at its centre's height - its contact with the body takes the rest). After a blow worth more than 3 m/s into a wall both put their hazard lights on; over 5 m/s the host reports it (`security_report(3 CarWreck, ...)`, severity by the speed); an NPC car's driver stands for 2 - 7 s after a push (`npc::World::push_car`, as before). THE STRUCK PLAYER: a car of the traffic that runs into the simulated car pushes it - the same solver, the simulated car's share as an impulse on its physics body where it was struck. A car of the traffic that BACKS (a manoeuvre, `npc/manoeuvre.h`) and touches something has not rammed it: as between two of the traffic only a blow of more than 2.5 m/s of closing counts (the physics' body still holds the cars apart). A car of the traffic that SLIDES after a blow moves otherwise than its view says (which knows the driver's speed only): `cars_collide` takes how it was seen to move since the last frame, so a struck car that slides into a third strikes it. `VIBE_TEST_CRASH=<frame>,<kind>,<km/h>`: 0 head-on and 1 into its left side - the simulated car thrown at the nearest driving car of the traffic to meet it a second later; 2 from behind - another of the players' cars stood 16 m ahead of the simulated one, in line, which is thrown at it (with `VIBE_NO_NPC=1` on a straight stretch: thrown after a car of the traffic it never met it); 3 / 4 the simulated car stood still in the way of the nearest driving car of the traffic, facing the same way / across; 5 a driving car of the traffic is knocked at another one ahead of it within 60 m (watched on foot: round the one who watches). NOT YET SEEN IN THE GAME: in four runs at the junction no pair came up - the cars there are the commuters' (views from `kMaxAgents` on), and `npc::World::push_car` knows the agents only: A COMMUTER'S CAR IS DENTED BY A BLOW BUT NOT MOVED BY IT (open, `npc/commute.h`). The throw itself is no blow (`blow_skip`: no dent, no shake at the start) ( with `VIBE_NPC_NO_OBSTACLES=1` it does not see it coming); into a standing car as before `VIBE_TEST_CAR_SLAM=<frame>,<m/s>,<way>`. Every blow is logged with `VIBE_LOG_CARS=1` or under `VIBE_TEST_CRASH`: kind, closing and sliding speed, the impulses, what each car's speed changed by, the energy and the two wall speeds. Seen in the game (a 1750 kg saloon into a 1050 kg roadster doing 76 km/h): head-on at 50 km/h - closing 31 m/s, the roadster thrown back at 16.5 m/s and spun, the saloon loses 9.9 m/s, as into a wall at 38 and 63 km/h; into its side at 60 km/h - T-bone, closing 15.6 m/s with 21 m/s of sliding, the roadster turned at 2.5 rad/s, as into a wall at 29 and 33 km/h; into a parked car at 60 km/h - each as into a wall at 22 - 26 km/h. After the changes of the same evening: from behind at 70 km/h into a standing jeep (1250 kg) - the blow with 0.41 m between the outlines (one step at 24.5 m/s), the jeep shoved straight on at 15.4 m/s turning 0.02 rad/s (2.5 with the corner as the point of contact), the saloon loses 11 m/s, as into a wall at 38 and 50 km/h, no shake and no dent from the throw itself; the saloon standing in the way of the roadster doing 76 km/h - struck from behind, pushed on by 8.8 m/s, the roadster slowed by 14.7, as into a wall at 28 and 51 km/h.

- **Cars crumple; the muscle car; cameras (2026-12-03; the owner: "make deforming like in <the reference off-road game> possible for all cars. use same techniques", "make american muscle car in blender", "in third person show a little more of the character", "when stepping in a car the camera position is too low")**.
  - *What was there*: `engine/car_damage.h` - a cage of 32 points bent by a blow, the skin carried by it, "marks" (dents of 9 cm at most), pieces that come off; per car its own bent copies of the meshes, written on a worker with their ray-tracing structures rebuilt (`vk_engine/car_damage.cpp`). The body changed shape but a panel stayed a smooth panel, NPC cars were not dented by a crash, and a wheel was either on or off.
  - *The crumple field* (`engine/car_deform.h/.cpp`, plain numbers, no engine; `tests/test_car_deform.cpp`, tag `[deform]`, 11 cases): an impact is a place, a direction, a depth, a reach and a seed, kept as a mark. `displace` moves a vertex along the blow by depth x (1 - (d/r)^2)^2 (smooth at the middle and at the rim) and adds the FOLDS: a ripple across the blow, ridges 15 cm apart placed by the seed, a fifth of the depth high, strongest half way out. Depth is LINEAR in the closing speed (a spring that does not come back: E = 1/2 k x^2): `crush_depth` = (v - 2) x 0.0168 / toughness, of which a mark takes `kDentShare` 0.75 (the cage's own bend is the rest); reach `crush_radius` 0.30 + 0.028 v, at most 1.1 m. THE CABIN KEEPS ITS SHAPE: `cell_from` (pedals to behind the seats) - a vertex of it moves `kCabinGive` 0.10 m at most, a crumple zone `kMaxCrush` 0.55 m, blended over 0.35 m with a soft knee (`hold`); the cage's points round the cabin give `kCabinCage` 0.22 m level (the roof may still come down). Normals: as before, each vertex's normal turned with the faces round it (`group_normals`).
  - *Per-instance buffers, not a shader field*: kept. The bent vertices must be in the car's own BLAS (shadows and reflections of a dent), a shader field would bend only the raster picture; and the cost is paid only while a car is being dented. Measured (`VIBE_LOG_CAR_DAMAGE=1`, with five other copies of the game running; the saloon 124,395 vertices, the muscle car 143,817): 11 - 24 ms on a worker thread and 0.7 - 2.8 ms on the main thread per write, a write at most every 0.25 s while the body settles (6 - 7 writes for one crash), 0.07 ms a frame for the tick. Into a wall (`VIBE_TEST_CAR_WALL`), the most a vertex moved: 30 km/h 0.06 m (the car had slowed to 6 m/s when it struck), 60 km/h 0.32 m (saloon) / 0.35 m (muscle car), 100 km/h 0.50 m / 0.49 m with the front bumper off. A car never struck costs nothing.
  - *Wheels out of line* (`car_deform::knock`, `knock_landing`; `car_damage::State::align[4]`): a blow over 18 km/h within half a metre of a wheel bends its toe (at most 9 degrees) and camber (11); a landing that takes more than 7 m/s out of the fall splays the wheels that took it (`car_damage::landing`, found in `car_damage_tick` after a quarter second in the air). The wheel is drawn askew (`car_wheel_m`), the car pulls (`car_steer_bias` + `steer_pull`, at most 0.30 of the lock) and the wheel keeps 70 - 100 % of its grip (`car_wheel_grip` in `jeep_tick`).
  - *Every car*: a players' car that strikes a car of the NPC world dents it and is dented by it, each by what the other's mass makes of the speed (`shared_closing`; `cars_collide` in `jeep.cpp` -> `car_npc_impact`); a blast dents the cars round it (`car_blast`, called by `car_glass_blast`). THE DRIVEN CAR'S OWN BLOWS: a car driven by its cage is stopped by the cage's contacts, which tell of no speed - a wall at 100 km/h moved the skin 3 cm. So a blow is also known by the speed lost (more than 3 g in a frame) and dealt at the outline facing what stopped it (`car_damage_tick`, "THE DRIVEN CAR'S OWN BLOWS"; `struck_t` keeps one crash from being dealt twice).
  - *Network* (protocol 25): impacts, not vertices. A players' car sends its damage in format 5 (a mark: 12 bytes with its dent in 2 mm steps and the folds' seed; the wheels' alignment: 8 bytes); a blow to an NPC car goes as `Event::CarImpact` (agent, place, direction, speed) and every machine works out the same dent.
  - *Hooks*: `VIBE_TEST_CAR_WALL=<frame>,<km/h>[,<way>]` (the driven car thrown at an unseen wall; way 1 a post left of its middle, 2 sideways into a post at the door, 3 backwards), `VIBE_TEST_CAR_NPC_HIT=<frame>,<km/h>` (the nearest NPC car struck on the nose and the left side, the view put beside it), `VIBE_TEST_CAR_BLAST=<frame>[,<m>]`, `VIBE_LOG_CAR_DAMAGE=1` (every blow, every write, each car's state every 300 frames).
  - *Not done*: NPC cars are not dented by walls or by each other (they do not strike them); an NPC car's dents are lost when its model is lent to another car (out of sight); the test wall stays where it was put; the landing's knock is not dealt on other machines until the damage is sent (it is, with the next state).
  - *The muscle car* (`tools/muscle/make_muscle.py` -> `assets/muscle`; sounds `assets/sounds/engines/muscle*`, `assets/engine_sim/muscle.mr`): a late-sixties fastback, an original design - scoop, four round lamps, chrome bumpers, two stripes, a cabin; 44,373 triangles, the pieces cut by the same rule as every car, LODs by the same pipeline. Players' cars 16 and 17 (orange, black), after the tipper. Its tune (`jeep.cpp` `muscle`): 1620 kg, 56 % on the front wheels, 640 Nm to the rear wheels through four gears, grip 1.00, soft springs (`npc/car_handling.h`), and a traction control that lets the wheels spin twice as far. REAR WHEELS OF THEIR OWN SIZE: `wheel_radius_rear` in car.json and `wheel_rear.mesh` (the same groups as `wheel.mesh`); the physics has one radius, the front's - the rear axle is put that much lower and the wheels drawn that much higher (`JeepState::rear_lift`). IN THE TRAFFIC it is no kind of the wire's (a 13th kind does not fit a look byte): a quarter of the saloons - paint slot 1, 5, 9, 13, 17 - are shown with its model on every machine (`npc/car_kinds.h` `car_show_kind`, `car_look_muscle` for a taken one). At Shoreside one bay in eight (`residential.cpp` `kCarDirs`).
  - *The banger* (2026-12-04; `tools/banger/make_banger.py` -> `assets/banger`, `engine/banger.h`, tests `[banger]`; sounds `assets/sounds/engines/banger*`, `assets/engine_sim/banger.mr` + `assets/engine_sim/engines/vibe/banger_v8.mr`): an original dirt-oval racer - a stripped late-seventies two-door saloon with a roll cage (seen through the glassless side windows), race seat and harness, push bar, bolted door plates, taped panels, primer and rust, mud flaps, side exhaust; 32,940 triangles, pieces by the common rule (the cage, seat and dash kept inside |x| 0.645 so they stay out of the door pieces), LODs by the common pipeline. ONE MODEL, ANY RACE NUMBER: the digits are seven segments a digit, a mesh group a segment (`s_seg0a` .. `s_seg1g`), painted black or the roundel's white by the livery json's `"race_number"` (`jeep_load`); liveries `car_7/23/41/88.json`, players' cars 18 .. 21 after the bus. Tune (`jeep.cpp` "THE BANGER", `npc/car_handling.h`): 1380 kg, 53 % front, centre of mass 0.55 m, 470 Nm to the rear through 2.64 / 1.75 / 1.30 / 1.00 on a 3.90 axle (6200 rpm), a limited-slip diff (welded it stepped out 31 deg lifting off at the limit on `[tyre_bench]`, kind "banger rwd"), soft long springs (1.40 Hz, travel 0.50 R up), a stiff caged shell (chassis_k 4e7, damage toughness 1.6), handbrake 7500 Nm, brush tyre stability 0.55. WHERE THEY STAND: `assets/banger/spawns.txt` (`x z yaw`, a parked car's yaw) - for now the grass strip south of the tower's car park; the dirt track edits the lines. The NPC traffic does not drive it (not a wire kind; `dir_kind` -1, as the jeep).
  - *Cameras*: third person 3.3 m back, 0.65 m to the side, 0.30 m up (`tps.cpp`; was 2.7 / 0.6 / 0.22 - the feet were cut off). The chase view 0.35 m higher and looking down a little more (`jeep.cpp` `jeep_after_sim`; `VIBE_CAR_CAM_LOW=1`: as it was). The seat view at each car's own eye height: `JeepState::seat_eye()` = the hips + 0.70 .. 0.78 m, held 7 cm under the roof over the seat (it was the json's seat point, at chin height in the saloon); the entry sequence ends there (`car_entry.cpp`). A car whose lining is well under its boxes' roof says its own height in car.json (`eye_up`, above the hips: the muscle car 0.62).
- **People looked flat** (2026-12-01, the owner: "is lighting on the NPCs and our character nice? I find them a bit flat" - then "find at least 10 points to improve on ... all of them"; marked PEOPLE-1 .. 11 in `shaders/deferred_lighting.frag` and `shaders/people.glsl`; close-ups with `VIBE_NPC_CAM=walk|bar|tech|group,<m>,<deg>,<h>,<aim>`). What was found and what each became: (1) under a roof or in shade the ambient light had no direction - a shirt was one flat patch of its colour: for people it now falls off from above to below AND from the sun's side of the place to the other (a direction fixed in the world, half-wrapped; a top-to-bottom change alone measured 2 % on a shirt - a standing body is upright faces). (2) Nothing where a foot meets the floor: `scene.people_blob` (the 32 nearest people's feet, descriptors.cpp) puts a soft shade on the floor under everybody. (3) The occlusion rays reach 10 cm (`ao_radius`): 35 cm on people - under a chin, in an armpit. (4) `kRtBodies` 6 -> 10 bodies in the traced scene. (5) Skin's albedo was 0.7 and more - a face glowed in shade: x 0.84. (6) A light along the edge of skin, cloth and hair from the light of the place, and the sun's when it stands behind. (7) The sun's ray starts 3.5 cm off a person's drawn surface (the traced copy is the coarsest level of detail). (8) A soft light in the eye out of the sun. (9, 10) NO NORMAL MAPS exist for skin or clothes: `people_bump` takes the relief from the painted detail itself (darker = deeper; four taps at the mip in use) - pores and lines on skin, the folds and seams of a garment - and skin is uneven in colour (redder in its hollows, mottled). (11) Hair in locks of slightly different shades, darker where the card's picture is dense. **Not changed**: (12) the "unlit patch" on the back of a soldier's head is his shaved scalp showing where the cap does not cover it (the cap's fit on that build) - it is shaded now, the fit is the model's; polygon edges on collars, stiff fingers, arms through the diner's counter, a man standing with his face to a wall. **Seen**: before / after close-ups in the office, the diner, the launch site in shade and in sun. The eye's light and the floor shade were not seen close enough to judge; no frame-time measurement (ten traced bodies instead of six, 32 floor shades a pixel within 70 m). **The day after ("fix remaining points")**: the floor shade is kept apart from the occlusion (`people_shade`: a floor indoors is lit by bounce light and by what it mirrors, which the occlusion does not touch - it did not show at all) and is seen now on matte ground; on a polished floor it hardly shows (that floor is its mirror image). The light in the eye and the face's shading were seen in a real face close-up (`VIBE_NPC_CAM=look,0.85,15,1.62,1.62`, 2 500 frames). The relief was too strong (a T-shirt like rough plaster at 7): 3 on cloth, 3 on skin. `VIBE_PEOPLE_FLAT=1` (`scene.people_info.y`): people lit as before all of this - the same view with and without: the lighting pass 1.20 ms against 1.21 ms, the frame 5.9 ms both (no cost that can be measured). **Looked at and left**: the cap is whole - it is a shallow cap (8.5 cm deep, make_people.py make_cap) on a shaved head, so the back of the skull shows under it; hands that hold nothing do get curled fingers (character_animator.cpp, anim levels 0 and 1) and the bar's sitters have their forearms fitted to the counter (npc_world.cpp); the man with his face to a wall is a technician reading a tablet at a tank. **Found and open**: with the mouth open the tongue shows as a bright salmon patch - before these changes too (nothing shades the inside of a mouth: the traced copy of a body is looked through within 15 cm); the outline of a collar is its polygons (the garments' meshes).
- **Trees that vanished and came back while flying** (2026-12-01, the owner: "when moving fast in the air I see trees suddenly disappearing and appearing again ... can be multiple times"). Two causes, both found with one test flight (`VIBE_TEST_PILOT=300,1 VIBE_LOG_WVEG=1`; the `[wveg] generators` line: cells made, time each, how many were not used because the chart changed, the chart's serial). (1) `wv_poll` (veg_stream.cpp) gives everything back when the camera travels over 900 m/s - meant for space flight - and took the speed as the eye's move over the WALL CLOCK's time between two calls. The game moves by its own step: the frame after a hitch catches up a long step in a short moment, a frame-generated frame is shorter than its step, a seat entered is a jump - each read as thousands of metres a second: 559 give-ups in one flight at 290 m/s, every tree in sight gone and grown back each time. Now the move over the game's step (`last_frame_dt_`), and "too fast" only after half a second of it on end. (2) AT AN AIRCRAFT'S CONTROLS THE CHART IS HOME'S (`globe_update`, rocket.cpp): the aircraft is flown in home's coordinates and is not carried into another chart; under 900 m and 12 km out the player was put into a near chart and pulled back by the aircraft the next frame - a change of chart every frame (the serial went to 1 600 in seconds), each dropping what the woods' generators had under way: no trees at all out there. As for the car (`jeep_driving`), `pilot_flying()` keeps home's chart. After: no give-up, the serial stays 0, 3 300 cells made and about 60 waiting all the way to 24 km. RULE: anything that measures a speed uses the game's step, never the clock; anything simulated in home's coordinates keeps the player in home's chart while it is ridden. `VIBE_NO_LOW_PRIORITY=1`: the loaders at normal priority (it was not the cause: the same with and without).
- **A level is a file: the formula, the places, the rules, the content** (2026-12-01, "ensure that our combination of procedural and custom stuff is scalable ... no hardcoded stuff ... level specific stuff in some separate file"; `engine/world_places.h` - the registry, no engine types, `tests/test_world_places.cpp`; `levels/city/world/home.places`). **What was found** (a survey of the whole tree): every hand-made place - the castle, its car park, the station, the launch site, the tower, the hospital, the airfield, the quarry - is a `k...` constant in `terrain.h` or a header of its own, its terrace is written twice (terrain.cpp `wm::height` and shaders/world_map.glsl, "keep in step"), its model is placed at a position typed into `rocket.cpp`, and SEVEN rules each carry their own list of the places to keep clear of (the rocks' `keep_out`, `clear_of_roads`, the trees' `in_home`, the clutter's `excluded`, `veg_zones`, the thirteen hand-typed `home_grass_cuts_`, `wm::forest` and its shader twin). A new place meant editing every rule; a new rule meant listing every place: N x M, and nothing a level designer could do without the compiler. **The architecture - four layers, each knowing only the one below.** (1) THE FORMULA: the planet's ground, woods and water by rule; code, the same everywhere, knows no place. (2) THE PLACES: what somebody put there. One block each in the level's file: where, its outline, and its CLAIMS - what it asks of what is round it. (3) THE RULES: everything placed by itself (rocks, trees, clutter, grass, object fields). A rule never names a place; it asks the registry one question - `places::home().blocked(layer, x, z, r)`. (4) THE CONTENT: models and their sidecar files (`.mesh` + `.col` from the Blender scripts - already data), named by the place's block. The registry answers through a 64 m grid per layer, so a thousand places cost what ten do (tested against going through all of them). **The file** (`levels/city/world/<level>.places`; text, one statement a line, `#` comments, like the repo's other formats): `place <id>` / `shape disc <x> <z> <radius>` | `shape rect <x0> <z0> <x1> <z1>` | `shape code <name>` (an outline still a function in code: the airfield's, the quarry's) / `clear <layer> <margin>`. A line that is not understood refuses the whole file, with its line number (half a level is worse than none); a missing file is an error in the log, and then nothing is kept clear. **Done in stage 1**: the registry, home's file (6 places), and two rules moved onto it - the rocks' keep-out (rock formations, cliff walls, sandstone: layer `rocks`) and the ground clutter's (`props`). The comparisons are written exactly as the code's lists had them, and a test compares the two at 200 000 points: no rock and no tuft has moved (1 050 formations before and after, the same of each kind). **Done since** (the same day): the streamed woods' list (`veg_stream.cpp in_home`: layer `trees` - the home tile, the launch site, the airfield); the statement `at <x> <y> <z>` (where a place's model stands) and `Registry::origin(id, fallback)` - the office, the houses, the station, the tower, the hospital, the airfield and the quarry are placed from the file (11 places); tests hold the file to what the constants were. NOT moved, and why: `veg_zones` (its discs come from objects placed at run time - guns, outposts, lamps - and a grid of discs over the car park that a rect would not reproduce exactly), the grass cuts (most are worked out from each model's own measurements: they go with stage 3's `model` statement), the woods mask (its shader twin has the same constants: it goes with stage 4). **THE GROUND: shapes for what is designed, samples for what is free-form** (the same day; the owner: "isn't it a terrain system that first does the entire world by algorithm, then on top applies the custom stuff? ... we need to see large areas from a big distance - simpler custom terrain; close, higher detail; nothing for what is out of sight"). Yes: the formula is the base, everything else lies on it - and it lay on it THREE ways: home's stored height grid (sculpting, craters), terraces as functions typed into terrain.cpp AND shaders/world_map.glsl, and the regions' streamed height tiles. The top layer is now TWO kinds, by what the thing IS. (a) A GROUND SHAPE ("stamp") for what is designed - a terrace, later a pit, a mound: a few numbers in the level's file (`ground flat <h> blend <m> [with <place> ...]` on a place's outline; `places::Stamp`, a box with rounded corners). It is exact at any distance and any detail, so a far view needs no coarser copy - there is nothing to simplify and nothing to keep in step; it costs nothing where nobody looks (worked out only for a point somebody asks about); and every thread can ask for ANY point at ANY time - the traffic at the tower needs its car park's ground while the player stands at the castle, which a grid streamed round the camera cannot give. One rule for all shapes, twice: `places::Registry::ground` (a grid over the shapes: one array look-up a query) and `wm_stamps` in world_map.glsl, fed the same numbers through the scene constants (`stamp_*`, `GpuStamps`: 16 shapes of 24 outlines, the nearest to the camera when a level has more - a warning then). (b) STORED SAMPLES for what is free-form - sculpting, craters: the height tiles of engine/region_tile.h, streamed round the viewer. **Done**: the launch site's and the tower's + hospital's terraces are `ground` statements in home.places; `wm::pad`, `wm::tower`, `wm_pad`, `wm_tower` and their typed-in numbers are gone. A test holds the file to the old functions at 300 000 points (under a tenth of a millimetre); pictures at the tower (the same as before) and the launch site. The ring chart applies ALL of the level's shapes now (it applied the tower's only). CHANGED ON PURPOSE: the planet seen from space (compose.frag, no scene constants: `WM_NO_LEVEL_GROUND`) shows the formula's ground - a terrace is far under a pixel there. **Not yet shapes**: the station's terrace (tied to the highway's ramp: `kStationEdge`, in highway.cpp and rm_highway), the airfield (three rects, a 1 % rise, a dip under the paving) and the quarry (pit, benches, ramp) - they need two more kinds of shape (a sloping level, a ramp between two heights) or a stored plan; the woods mask still asks `tower_out` (terrain.cpp). **Next for (b)**: craters and sculpting anywhere - written into the region tiles instead of home's grid only - and coarser copies of a tile for the far view (a tile's samples halved per level, the finest loaded level fading into the next: region_tile.h has one level today, and its 9.7 km window means stored ground is not seen from further off). **The same evening - "yes, do all"** (craters anywhere, levels of detail for the stored ground, more kinds of shape). (1) CRATERS ANYWHERE (`craters.cpp make_crater`, `regions.cpp region_crater_request`): beyond home's own grid a bomb's hole goes into the region's height tiles - `region::stamp` on a long-job thread (7 ms), the tiles it wrote swapped in for the loaded ones without a gap, new ones found by the streamer; saved with the tiles (the world keeps it); not at or under the water; `VIBE_NO_FAR_CRATERS=1`, `VIBE_TEST_CRATER=<frame>,<x>,<z>[,<size>]`. Home's grid keeps its own craters (with their plants, loose objects, grass mask - the far ones have the hole and the mud mark only). Not replicated between players. (2) LEVELS OF DETAIL of the stored ground (`region_tile.h` LEVELS OF DETAIL): a tile was loaded within 1.8 km and its ground was not there from further off. It now has two coarser copies over sectors 4 x and 16 x as wide (4.8 m and 19 m a sample), made from the fine tile whenever one is saved (`Store::update_coarse`), listed and streamed like it - each level within its own reach (`kLoadM` 1.8 / 7 / 28 km) - and read coarsest first, a finer tile over the coarser by its edge mask (`ActiveSet::delta_series`, `region_tiles.glsl region_delta`: the same lines): where the fine tiles end the same ground carries on from the copy. One series serves all levels (a level's cell coordinates are the fine ones divided by its width, plus an offset). An edge with nothing on it no longer fades; what is told when a tile's ground changes is the box round its samples that are not nothing (a 9.8 km copy over home had home's ground built again, a second, for a crater's worth of content). Seen: a 160 m test mesa at sea, 3.1 km off, drawn from its copy alone. (3) MORE KINDS OF SHAPE: `ground slope <h0> at <x0> <z0> to <h1> at <x1> <z1> blend <m>` (the level along a line), `ground sink <d> feather <e0> <e1>` (the ground lower inside the outline: under paving), several `shape` lines a place, `tag <word>` (a caller leaves tagged places' ground out: `Registry::ground(h, x, z, skip, only)` - the highway plans on the land before the `roadside` places, the paving is laid on the ground without the `paving` dip). THE AIRFIELD'S GROUND IS DATA: places `airfield_terrace` and `airfield_paving`; `airfield::ground` and `wm_airfield` are gone (a test: the old function at 400 000 points, under a millimetre). **Still code, and why**: THE QUARRY (`quarry::ground`, `qr_ground`) is not a shape laid on the ground but a little generator - benches cut only where the land is higher, fill only where it is lower, a ramp with its bank: its way into the file is as a FEATURE with numbers (`ground feature quarry_pit ...`: the function stays code, registered by name, its fifteen constants become the statement's - stage 6's pattern). THE STATION's terrace is on the CPU's ground (`wm::station`) but NOT in the raymarched ground (`rm_world_h` leaves it out; `rm_highway` draws the plot's east edge and its ramp to the road): making it a shape would put the terrace into the drawn ground west of the plot for the first time - to be looked at with the owner at the station, not done blind. **Later that night - the rest of the ground and the woods.** `woods <d0> <d1> [side <m>] [with <place>]`: a place's clearing in the formula's woods (`Registry::woods`, shader `wm_level_woods`) - the four lines of `wm::forest` that named the station, the tower, the airfield and the launch site, and their copies in `wm_forest` (which lacked the tower's: woods were drawn on its plot), are gone. `ground flat ... [west|east|north|south <m>] [unseen]`: a side's own blend, and ground that is walked on but NOT drawn - THE STATION stands on its own retaining walls over the slope (a picture settled the question left open above): its level plot is the CPU's ground only, as it always was, now a statement; `wm::station`, `wm_station` gone. `ground feature <name>`: ground by a rule of its own inside an outline - THE QUARRY's pit, benches and ramp are a little generator, not a shape: the rule stays code (`quarry::ground`, `qr_ground`), given to the registry by name (`Registry::feature("quarry_pit", 1, ...)`; the number is the shader's), and the file says that it is there, where, and in which order. So `wm::height` is `river(stamps(height_land))` and the shaders' chains the same: NO PLACE IS NAMED in the terrain's code any more (the river and the stream are the formula's own; the highway's shelf and the station's ramp to it are highway.cpp's). The shader's list: 24 shapes of 48 outlines (home uses 9 and 23). Tests hold every converted place to the function it replaced (the quarry exactly, the others under a millimetre); pictures at the station (the same as before), the tower, the airfield, the quarry. **What is still typed into code**, largest first: the places' constants as other code reads them (`kLaunchSite*`, `kStation*`, `kTower*`, airfield.h's and quarry.h's rectangles - rockets, roads' gates, NPC routes, the models' own scripts: stage 3's anchors), the branch roads' anchors and the stream's control points (stage 5), which procedural layers a level has (stage 6), the grass cut-outs worked out from each model, `veg_zones`' discs, the home tile's own heights (`level1_heights.bin`). **The stages to come, in this order** (each one leaves the game as it looks): (2) the other five lists onto the registry - the trees' `in_home`, `veg_zones`, the grass cuts (`clear grass`), the woods mask (`clear woods`; its shader twin then reads a mask picture made from the registry, not constants); layers `trees`, `grass`, `woods`. (3) Content in the block: `model <path> at <x> <y> <z> yaw <deg>` replaces the positions typed into rocket.cpp / airfield.cpp / quarry.cpp, and the `k...` constants become lookups by id (`places::home().find("service_station")`) - NPC routes and road gates name a place and one of its anchors (`anchor gate <x> <z>`), not a coordinate. (4) The ground: a place's terrace as a statement (`ground flat <h> blend <m>`), baked into the height tiles the regions already stream (regions.cpp: "hand-made ground is stored data laid over the formula") - so the formula's chain `river(tower(station(quarry(airfield(pad(land))))))` and its GLSL copy go, and the airfield's and quarry's plans become rects in the file instead of `shape code`. This is the one stage that touches the terrain shaders. (5) Roads and water: the branch roads' anchors (`highway::add_line` exists) and the stream's control points as `road` / `stream` blocks. (6) Rules as data: `layer <name> rule <fn> density ...` - which procedural layers a level has and their numbers; the rule functions stay code, registered by name (object fields' fill callbacks are that already). Other levels and sites then are other files of the same kind; home stops being "site 0, its content in code". RULES: a rule never tests a coordinate or a place's constant - it asks the registry by layer; a new place is a block in the file, nothing else; anything typed into C++ about a place is a debt on this list. RELEASE: `levels/city/world/` must be in the release's file list (dev/vibe_release) - without it the log says so and rocks stand on the station.
- **[2026-12-06] The places' guards, and how to add a place without breaking them** (agent "places"; a release was blocked by four failing tests of `tests/test_world_places.cpp`). **What had happened**: two of the day's places - the race pit's sunk slab (5 outlines) and the beach (7 outlines, counted twice: its `ground` and its `woods` line) - took home's file from 38 to 57 outlines for a shader list of 48 (`kGpuShapes`). `Registry::fill_gpu` then keeps the entries nearest the eye and leaves the farthest out, so far places were DRAWN without their ground while the game still walked on it (the tower's terrace seen from the castle, the airfield's sunk paving seen from the beach), with one `[places] ... not drawn` line in the log as the only sign. Now `kGpuStamps` 32 / `kGpuShapes` 96 (`engine/world_places.h` and the `stamp_*` arrays of `shaders/scene_ubo.glsl`: +2 kB of scene constants; the shader loops over the entries in use, not over the room). The other three failures were the migration guards doing their job on an intended change: they compare the file with the rules as the code had them before 2026-12-01, the beach is not in those rules, and it was not in the guards' list of later places. **What the guards check**: (1) rocks, props and trees are kept clear exactly where the old code kept them clear; (2) the launch site's, the tower's, the airfield's and the station's ground and clearings in the woods are the old code's to a millimetre; (3) the models' `at` lines are the old constants; (4) every entry of home's file fits the shader's list. **The rule when you add or change a place in `levels/city/world/home.places`**: run `bash tools/dev/bld.sh <name> --tests=places` before the commit. A NEW place goes into `in_shoreside()` at the top of the test file - its outline's box grown by its largest reach (clear margin + 12, ground blend, woods' outer distance) - and nothing else of the guards changes; a failure OUTSIDE your new place's box means your edit moved somebody else's ground, and is a bug in the file. Every `ground` and every `woods` line costs one entry and ALL the place's `shape` lines: when the test "the shader's list holds every shape of home" fails, raise both constants and the shader's arrays together - never loosen a tolerance or take a guard out.
- **Threads: which work runs where** (2026-12-01, "do we have optimal multi core logic?"; `engine/jobs.h` - the rules at its top, `tests/test_jobs.cpp`). **Measured first** (river mouth, 1280 x 720, `[cpuprof]`): the frame's main thread was 6.1 ms and the guess "recording draw commands is the cost, record the passes in parallel" was WRONG - all recording together is about 1.8 ms (`rec-begin`, `+rec-sunmap`, `+rec-depth`, `+rec-colour`, `rec-light`, `rec-compose`), spread over a dozen passes that share the upload ring, the query marks and lazily made state: parallel recording would buy well under a millisecond for a large risk of races, and is NOT done. What the finer timers showed instead (they stay in: `+rec-sims`, `+sim-water`, `+ws-movers`, `+pose-npc`, `+npc-sim`, `+npc-cars` ...): (1) `water_sim_update` 1.0 ms, of which 0.9 ms was the ripple field's `mover`: every person and car asked `water_at` + `water_surface_y` every frame, though most stand still or are outside the ripple window - the two cheap tests come first now: 0.9 -> 0.01 ms. (2) **The hitch**: 25 - 30 ms in the update every few seconds (13 in 2 500 frames standing still). The far-mountain shadow bake (`bake_sun_horizon`, 26 ms, several a second while the sun moves) was queued with the frame's small jobs, and `jobs::wait` let the waiting thread run ANY queued job - so the main thread, waiting for a 50 us job of its own, now and then picked up the bake. **The rules now**: FRAME JOBS (`jobs::run`, `parallel_for`; up to 6 workers) are short and of this frame, and a thread that waits helps with the jobs of ITS group only. LONG JOBS (`jobs::run_long`: the horizon bake) have their own two low-priority threads and are never run by a helper. STREAMING bodies (the `std::async` loaders: airfield, quarry, highway field, object fields, regions' tiles, river plants, rock cliffs / sandstone / formations, the grass near field, the replant) start with `jobs::Background`: below-normal priority for as long as they run and one of `background_slots()` (a quarter of the machine's threads, 2 .. 4) at a time - so a teleport that starts every loader at once no longer puts twenty threads beside the frame's. Threads a loader starts itself, and the stand-alone ones (tree cells, the terrain shadow bake's helpers, the cluster cache writer, the texture cache writer) use `jobs::LowPriority`. NOT throttled, on purpose: the driven car's ground patch (`jeep.cpp patch_job` - the car must have it before it leaves the old one), car damage bending, the physics world's collision threads, and the start-up loaders (they are waited for; fewer threads would only make the start slower). RULE: a `jobs::Background` body never waits for another one's result (few slots: it could wait for ever). Same view after: 1 hitch in 2 500 frames (228 ms, at the test's screenshot), `rec-shadow` 1.3 -> 0.6 ms. The two runs after the change had another process on the graphics card (GPU frame 6.7 ms against 3.7), so the frame total was not comparable - the per-section numbers are. **Still one thread**, largest first: the NPC simulation (`+npc-sim` 0.7 - 0.8 ms) and placing its cars (`+npc-cars` 0.3), the ray-tracing structure (`tlas` 0.5), the colour pass (`+rec-colour` 0.6), the water spray (`w-spray` 0.4, by the falls), the shallow-water solver's feed (`+sim-solver` 0.3). The update and the draw still take turns (one frame's draw does not overlap the next frame's update). **The hitches that were left** (the same day; found by naming every step of the update - `up-*` in vk_engine.cpp, `+uk-*` in game_loop.cpp, `+ca-*`, `+env-*`, `+snd-*`: the hitch line names the step now instead of "unaccounted"): all three were in the SOUND's part of the update (`+uk-car-audio`), each 23 - 25 ms. (a) `sound_env_tick` scanned every collision box of the level twice for the walls near the ear whenever the number of boxes had changed - with a streamed world, every 5 s. It is a long job over a copy of the boxes now (`WallScan`); the lists are taken a few frames later. (b) An engine voice (`AudioEngine::engine_start` / `engine_stop`: a node and two loops a band) was made and taken down on the game thread each time a car came within earshot or left it; both are long jobs now, the voice silent until it is ready (`EngineVoice::state`). (c) The first time a bird sang, all its clips were loaded at once; one a frame now. RULE: nothing in the update goes over everything in the world, opens a file or makes a sound object on the game thread - a long job, or a few a frame. Four runs of 2 500 frames after: no stall in the sound; what is left is the first frames' streaming-in (`airfield` 4 ms), now and then the NPC simulation (`+npc-sim` 15 ms) or a physics step (22 ms), and the test's own screenshot.
- **[2026-12-05] The frame thread measured again, and what was done** (agent "mainthr"; the owner: "be sure that it's really something that's helping us and not making things overly complicated"). Four scenes, 1280 x 720, FSR3 without RR, 3600 - 4000 frames each, means over frames 600+ (`build/trshot/mainthr_run.sh` S/T/A/K + `mainthr_sum.pl`; `VIBE_LOG_FRAME_TIMES` now adds a `[cpuprof-worst]` line - each section's slowest frame of the window - beside each `[cpuprof]` line, and `cpuprof::Lap` / `CPU_LAP` time a long function between points: `render_world`'s parts are `+rw-*`). **The CPU is not the limit on this PC**: the frame thread is busy 4.5 - 4.8 ms a frame (2.6 at the airfield), the GPU 7.8 - 14 ms (the owner's game shared the GPU in some runs: 21 ms at the traffic scene), so the frame thread waits for the GPU (`fence-wait` 5 - 16 ms). What paid were the STALLS, and one 2.9 ms piece of waste:
  - *A crater just past home's edge*: 811 - 948 ms frames (`regions`), three for the first crater and one for each after, when the airfield's bombs fell east of x 1024 - the stored tile overlaps home and the whole grid was made again (64 MB texture upload, the 4096 x 4096 physics heightfield, the ray-tracing mesh, a GPU wait). Now the changed box is made again in place like a crater inside home (`regions.cpp regions_refresh_home`, `RegionState::home_box`, `PhysicsWorld::update_heightfield_region` takes part of the grid): 0.5 - 2.8 ms; worst frame of the bombing run 948 -> 13.8 ms. Boxes over 512 x 512 cells and `VIBE_REGIONS_HOME_FULL=1`: the whole grid as before.
  - *The crowd during a bombing* (`npc/npc_crowd.cpp`, `npc_impl.h`, test `[npc][crowd][stall]`): the sound probe (what is between a threat and an ear, 0.07 - 0.13 ms) was asked 48 times per blast, several blasts a step, and 4 more times by each of ~70 people who fled - for the same hiding places. Shared per place and threat within a step, at most 48 probes a step (16 kept for flight; beyond, as before past the 48th person). `+npc-sim` worst 33 -> 7 ms at the station.
  - *The skin blur's pipeline* was built in the frame the first time a face came near (`rec-light` 35 - 46 ms once a run): now `build_graphics_pipeline_async`, the blur starts when it is in.
  - *Plants behind a hill* (`world_render.cpp`): each CPU-listed kind tested each 32 m cell's sight lines against the ground every 3 m - 2.9 ms every frame at the station (`+rec-colour` 3.1 -> 0.2 ms) for 0.04 ms of GPU there and none measurable at the traffic scene. The wall test stays; `VIBE_SCATTER_HILL_OCCL=1` brings the hill test back.
  - Station run before / after all four: worst frame 44.9 -> 18.9 ms, 0.1 % worst 37.2 -> 17.1, frames over 16.7 ms 27 -> 8, frame-thread busy about 8.0 -> 4.5 ms. Coast road (A): no frame-thread section over 4 ms after frame 300.

  What stays on the frame thread, and why (mean / worst ms a frame; S station, T traffic, A coast road at 60 m/s, K airfield bombing):

  | section | S | T | A | K | verdict |
  |---|---|---|---|---|---|
  | `poses` / `+pose-npc` (NPC world step, cars placed, poses) | 0.93 / 8.2 | 1.16 / 3.7 | 0.57 / 4.2 | 0.31 / 3.0 | left: the step writes the one space of all vehicles (see "Threads" in the NPC section); the 8 ms is a near bombing |
  | `+npc-cars` | 0.46 / 1.1 | 0.84 / 1.6 | 0.31 / 0 | 0.06 / 0 | left: under 1 ms, the CPU is not the limit; candidate for `parallel_for` if a many-car scene ever is CPU-bound |
  | `tlas` (+ places stream in `+tlas-parts`) | 0.48 / 1.1 | 0.67 / 1.9 | 0.67 / 3.8 | 0.45 / 1.2 | left |
  | `rec-shadow` (`+rec-sims`: water, trail, solver) | 0.68 / 1.9 | 0.35 / 0 | 0.40 / 3.7 | 0.21 / 4.0 | left |
  | `rec-begin` (`+veg-cull`, `+part-cull`) | 0.49 / 1.6 | 0.59 / 1.4 | 0.47 / 1.5 | 0.33 / 1.2 | left |
  | `rec-world` / `+rec-colour` | 0.20 / 0 | 0.26 / 0 | 0.16 / 0 | 0.17 / 3.2 | done (the hill test, above) |
  | `rec-light`, `rec-compose` | 0.46 | 0.62 | 0.45 | 0.43 | left (the 35 - 46 ms one-off: done, above) |
  | `water-fx` + `w-spray` | 0.69 | 0.19 | 0.48 / 4.0 | 0.05 | left |
  | `up-upkeep` (streaming polls: regions, hw, rockf, places ...) | 0.27 | 0.36 | 0.32 / 5.0 | 0.17 / 2.3 | left: already budgeted (stall2); `regions` stalls done above |
  | `up-simulate` (`+physics`) | 0.18 | 0.15 | 0.15 | 0.12 | left |
  | `+uk-car-audio`, `imgui` | 0.16 | 0.23 | 0.15 / 3.2 | 0.08 | left |
  | `+glass` (a glass part adopted: colliders, mesh upload) | - | - | 4.8 once | - | left: under 8 ms, once per building |
  | `+env-clips` (a bird clip read) | 4.5 once | - | 3.1 once | 4.5 once | left: under 8 ms, already one a frame |
  | `poses` 55 ms at the traffic scene's start (stall2) | | 3.7 | | | not seen again: that frame was the test's 1.7 s screenshot frame |

  Not done, on purpose: parallel recording of the passes (all recording together is under 2 ms of a 4.5 ms frame thread), moving the NPC step to a worker (it writes shared state; 1 ms), any new job machinery. If a weaker CPU ever is the limit, the first candidates are `+npc-cars` and `tlas` (both under 1 ms here).
- **Review round 2 (2026-12-05): the rules it left.** *A car's blow is one a crash* (`car_damage.cpp` "ONE CRASH, ONE BLOW"; `cage_car.cpp` holds only REAL touches in `prev_touch_` - a speculative contact, found up to 0.6 m ahead, had made the real blow a step later "not fresh", so every wall crash fell back on "known by the speed it lost"): the step's fresh contacts are one blow at the hardest one's speed, where they landed weighted by how hard, moved out to the body's outline at the bumper line (0.6 m), and for 0.3 s after it only a harder contact is dealt again. A jeep into a wall at 60 km/h: before, 14.8 m/s by the speed lost, the cage bent 0.14 m, the front bumper off; with the contacts dealt each as a blow (the fix alone), four blows, 0.49 m; one blow a crash: dealt at the cage's nodes (-0.33, 0.85, -1.80) it bent 0.19 m and took no piece; on the outline (-0.33, 0.85, -2.05) 0.17 m, no piece; at the bumper line the blow takes the bumper (`[car_hits]` "a wall's blow where the game deals it": off at 0.5 and 0.6 m, on at 0.85 m - not yet seen in a game run). The landings (kicker 70, drop3 40) the same in all four runs. *Traction control holds through a change of gear* (`engine/traction.h`; `VehicleState::shifting`): the drivetrain keeps its energy while the clutch is out, so a driven wheel's spin jumps 2.5 - 4 times for the change - read as wheelspin, every change up cut the throttle to 40 %. Test `[traction]`: slip 3.07 in a change against 0.02 between them, the control's least share held 1.00 (read through: 0.42). *Settings have a version* (`engine/settings_migrate.h`, `settings_version` in the file): a key whose default changed (`kChanges`, now `aa_enabled` at 2) is dropped from a file older than its change, so the new default comes in; a file of version 2 or later keeps what the player chose. Files before version 2 cannot tell a choice from the old default: they all take the new one, once. *The region cache has a version* (`region::Store::kCacheVersion`, above under craters). *Late joiners* (`engine/net/join_state.h`, protocol 39): after the craters the join block carries the roadside things fallen or dark (by id, where they lie), the AA vehicles destroyed and every aircraft's damage. *An AA vehicle is known by where it stands, a door by a key from its name* (`air_combat.cpp` `aa_near`, `g_aa_down_at`; `server/world.h` `unique_name_ids`, `DoorEnt::key`): never by a place in a list that another machine may fill in another order. *The tyre walls' ground patches* (`tyre_walls.cpp` `Cell`): a streaming job (`jobs::Background`) for every wall's cells at load and when the region tiles change; the main thread never waits - a patch asked for early is made the frame its heights are there, and a wall that wakes before them wakes asleep. *`tools/dev/hooks.pl` reads what git has* (tracked files, the staged copy of a changed one, untracked files not ignored): a hook found only in code not yet committed gets its row marked "(not committed yet)", and `tests/test_hooks.cpp` lets such a row stand when the code is not in the build it checks. *Taken out*: `VIBE_STATIC_BODIES_OLD` (its old path had lost the bridges' decks) and `VIBE_OLD_CALIPER` (it gave the bug back); the other "as before" switches stay as A/B comparisons.
- **Object fields: lots of objects of a few kinds, streamed by map cell** (2026-12-01, "optimize our object streaming / grouping and lod system so we can have large worlds with lots of objects"; `engine/object_field.h` - the logic, no engine types, `tests/test_object_field.cpp`; `vk_engine/places/objects.cpp`, state `ObjectsState`; hooks: `objects_poll` in game_loop.cpp, `objects_visible` in `cull_mesh_parts`, `objects_near_rt` in rt.cpp, `obj_cols_` in props.cpp and jeep.cpp). **What was wrong first** (measured at the river mouth, 2 parts in view): the flat list of mesh parts held 22 171 parts, 21 168 of them car parts - most belonging to cars waiting in the NPC pool 20 km under the ground - and every pass built the list again, sorted its moving parts and walked it: CPU frame 13.7 ms, the ray-tracing structure full (14 451 of 20 199 candidates taken). Now (`castle_mesh.cpp mesh_parts_now`, `mesh_part_groups`): the list is made ONCE a frame (`mesh_parts_frame_`; all callers are in the frame's draw, the sources change in the update before it; `VIBE_PARTS_UNCACHED=1` = as before), pooled cars are not on it (`bmax.y < -5000`), and neighbours in the list are GROUPS (up to 64 parts within 16 m, never across the moving / still boundary) with the box round them - the camera cull, `draw_castle_meshes` and the sun map test a group's box (view, and "all of it under a pixel and a half") before they walk its parts. Same view: CPU frame 6.1 ms, structure build 2.85 -> 0.49 ms, part cull 0.68 -> 0.02 ms, draw recording 1 308 -> 9 us (the first run had the owner's game beside it). **The new layer.** Every mesh part was a `CastleMeshGpu` of its own (500 bytes, its own place in that list). An object of a field is 24 bytes (`objf::Inst`: place, turn, size, kind). A KIND (`objects_add_kind(name, meshes, solid)`) holds the meshes, made once by `make_mesh_part` - so it has the levels of detail every part gets, ONE copy in the batched draws' shared buffers and ONE ray-tracing structure, however many stand in the world. A LAYER (`objects_add_layer(cell_m, load_r, fill)`) is a `objf::Field`: square cells, wanted within `load_r` of the eye and let go beyond `load_r + 1.5 cells`; a cell's content comes from `fill(cell, cell_m, out)` - a pure function of the cell's coordinates (or stored data looked up by them), called on a worker thread, 48 cells a job, nearest first; `finish_cell` sorts it by kind into RUNS with the box round everything. RULE: a fill reads only what does not change (the ground formula, the roads) and writes home coordinates. **Draw** (`objects_visible`, once a frame): cell box against the view -> per run "can anything of this kind in this cell be over a pixel and a half / inside the far cut from here" -> per object its sphere against the view, its size, its level (`pick_mesh_lod` with the errors x the object's scale: the one rule of part_lod.h). What passes is a record and a command in the batched mesh-part draws (flag 8; no slot of its own, no cross-fade state), so the GPU tests each against the depth pyramid and all of them are drawn by the pass's one indirect draw. `PartCullState::kCap` 16 384 -> 65 536 slots a frame (about 60 MB of host buffers for both frames in flight). **Trace**: `objects_near_rt` - within 320 m the objects whose radius / distance is over 0.018 (or within 25 m), the 3 000 that look biggest, as instances of their kind's structure; remade when the eye has moved 6 m or the cells changed. **Collide**: `obj_cols_`, the solid kinds' boxes within 60 m, in the walker's near set and the driven car's obstacles. **Measured** (RTX 4080, 1280 x 720 test window, the tower's car park from the air, `VIBE_TEST_OBJECTS=300`): 342 992 objects loaded in 1 817 cells, 7.9 MB; 218 cells in view, 191 runs walked, 2 982 objects -> 3 773 parts sent; picking them 0.29 ms, `objects_poll` 0.07 ms; with 40 a cell (40 786 objects) all cells were in within 1.5 s of the start. **Levels for rough shapes** (`mesh_lod.cpp`, `kCacheVersion` 6, test "a rough surface still gets levels"): the test boulder (7 680 triangles, every vertex off the mean shape) got NO level - the first halving step could not be made within its small error and the chain ended. A step that will not go is now tried with the error of the step two further on, then four; its error is recorded, so it shows only where that is under the pixel limit. The same view: 8.82 M -> 0.43 M triangles, `d_solid` 0.46 -> 0.06 ms, `w_castle` 0.73 -> 0.26 ms. **Not done**: nothing in the game places objects through this yet (the test field only: `VIBE_TEST_OBJECTS=<n per 64 m cell>` of four made-up kinds, `VIBE_TEST_OBJECTS_R=<m>`, default 1 500); no sun shadow MAP casters (grass and water read that map; the objects' shadows on everything else are rays), no far cards for groups, home's chart only, no cross-fade between levels, objects stand upright (turn round the up axis only), nothing drawn until the batched pipelines are compiled or with `VIBE_NO_PART_BATCH=1`; existing content (rock formations, roadside rails, the mart's goods) still uses its own lists. `VIBE_LOG_OBJECTS=1` (every 120 frames: loaded, in view, sent, cost), `VIBE_NO_OBJECTS=1`.
- **Far landmarks** (2026-11-30; `vk_engine/places/landmarks.cpp`): parts that are always there on home's ground charts, placed each frame from home coordinates - first a 300 m test tower 10 km from the launch pad (seen from there as a sliver by day, its lit floors at night). What made it possible: reversed depth, and the shaders' "sky" test moved from depth 0.99999 (4.3 km) to 0.9999999 (the far end). The terrain still writes its depth no further than 3.9 km (0.999989): a landmark shows against the sky and in front of nearer ground, not in front of a mountain further than 3.9 km. `VIBE_LANDMARK_AT`, `VIBE_NO_LANDMARKS`, `VIBE_LOG_LANDMARKS`.
- **Footsteps** (2026-11-30): `engine/step_synth.h` makes three grounds x three steps (`assets/sounds/step_*.wav`); the player's tick in `game_loop.cpp` plays one per stride on the ground (three a second at most), hard on roads and anything built, a crunch on sand, snow and scree, soft on grass. `VIBE_NO_STEPS`, `VIBE_LOG_STEPS`; `VIBE_TEST_WALK=1` walks.
- **A car's blows, the road and the wind** (2026-11-30): the crashes are 34 recordings since 2026-12-23 (`assets/sounds/crash/`: 8 light, 8 middling, 8 heavy, 6 knocks, 4 scrapes, made from recordings of real crashes and slams by `tools/sound/make_crashes.py` (again on 2026-12-26: the first set rang like bottles)); `engine/crash_bank.h` picks by the blow's speed (limits 8 and 14 m/s, not sharp) and never one of the last four; `CarDamageState::sound` (car_damage.cpp) plays the hardest contact of a frame at the place struck (`hit()` collects them; the driven car's own blows are known by speed lost at more than 3 g, jeep.cpp `car_tyre_audio`). `engine/road_synth.h` is a stream for the driven car: tyre roll by the wheels' speed and what they stand on, wind by the speed. Set by numbers, not heard. `VIBE_NO_CRASH_SOUND`, `VIBE_NO_ROAD_SOUND`; `VIBE_LOG_CAR_SOUND` / `VIBE_LOG_CAR_DAMAGE` tell.

### Sound in space (2026-11-25; car sound, fifth pass)

"Still the fading of car sounds is not so nice. Make a really nice sound engine, with echo, doppler, fading, dampening." The four passes above each changed a curve inside `car_audio_tick`; this one takes the question out of it. Every moving source goes through ONE spatialiser, and `car_audio_tick` only says where each car is, how fast it goes and how loud its engine is beside it. (`engine/car_sound_curve.h` and `VIBE_CAR_SOUND_OLD` / `VIBE_LOG_CAR_SOUND_CURVE` are gone.)

**Files.**
- `engine/sound_space.h` - the curves, as plain functions of numbers, and every constant an ear may want to turn (each with what it does). No audio library: `tests/test_sound_space.cpp` checks them.
- `engine/sound_dsp.h` - what runs on the audio thread: `SpatialVoice` (one a source) and `SpaceReverb` (one for everything). Its rule: no allocation, lock, system call or per-sample branch in `process()`; the game thread talks to it through atomics only, and every parameter is followed a sample at a time (a one-pole, 20 ms for a voice, 60 ms for the reverb) - whatever the game writes once a frame arrives as a curve.
- `engine/audio.cpp` "SOUND IN SPACE" - the two kinds of node in miniaudio's graph (a source's sounds, unspatialised -> its `SpatialNode` -> bus 0 to the endpoint, bus 1 to the one `ReverbNode` -> endpoint) and `Impl::spatial_update`: once a frame for each source, the curves from where it and the listener are, followed over time (loudness up in 0.10 s, down in 0.25 s; what is in the way 0.30 s; Doppler 0.15 s; the surroundings 0.6 s).
- `vk_engine/sound_env.cpp` (state: `vk_engine/state/sound_env.h`) - what the audio engine cannot know: the surroundings (`sound_env_tick`, four times a second) and what is in the line to a source (`sound_occlusion`, the main processor: "What is between" below). Game thread, with tests the game already has and physics rays; nothing is traced on the GPU.

**The interface for anything that sounds from a place** (`engine/audio.h`):
- `h = source_start(ClipID, { ref_m, top_hz }, loop)`; every frame `source_update(h, pos, vel, level, pitch)`; `source_stop(h)` (fades to nothing, then frees itself). `level` 1 = the clip as recorded, heard from within `ref_m`; `top_hz` = how bright it is from beside it. Returns `Heard` (gain, distance, low-pass, Doppler ratio, pan, reverb share, blocked).
- Engines are the same thing with the loops' cross-fade on top: `engine_start(set, shape)`, `engine_update(h, pos, vel, rpm, load, level, ridden_hz, simple)`. `ridden_hz > 0`: the listener rides in or with it - no distance law, no Doppler, in the middle, through that low-pass (12 kHz chase view, the cabin's 2.4 kHz).
- `set_space(Space)`, `set_occlusion_probe(fn)`: `sound_env.cpp` calls them; nothing else needs to.

**The curves** (`sound_space.h`; a car is `{ ref 6 m, top 4500 Hz }`):
- loudness `gain(d) = ref / sqrt(ref^2 + d^2) x 10^(-0.06 d / 20) x (1 - smoothstep(300, 450, d))`: the inverse of the distance (-6 dB a doubling), 0.06 dB a metre for ground and air, and a window to exactly nothing. One slope from beside the car to silence; where the window begins the car is 52 dB down already.
- tone `cutoff(d) = top / (1 + d / 30)`, not under 300 Hz: a low-pass of two one-pole stages (12 dB an octave, soft knee; the figure is its -3 dB point), per sample, never re-designed in steps (the biquad before was, every 4 % of change).
- Doppler `(c - v_listener) / (c - v_source)` along the line between them, c = 343 m/s, clamped 0.75 .. 1.35, nothing within 1 m, full from 5 m; applied by the voice's resampler together with the engine's speed (one resampling).
- direction: equal-power panning by the bearing (width 0.85), the far ear up to 0.66 ms later (a fractional delay) and up to 70 % through a 1.5 kHz low-pass (the head), a source behind 30 % duller, a source within a couple of metres in the middle.
- blocked: since 2026-12-01 the sound environment's main processor, below ("What is between").

**What is between (2026-12-01).** "When inside a car or building, sounds from outside should be muffled ... part of the core sound environment simulator ... knows if a thick mountain is between, or trees or multiple trees, or walls. Must be realistic." Every source placed by the spatialiser (engines, sources, streams), every shot through `WorldSound::play_at/play_effect` and the guns' reports (`fx.cpp queue_distant_sound`) ask one function, `VulkanEngine::sound_occlusion(ear, source)` (`vk_engine/sound_env.cpp`), which gathers the geometry, and `engine/sound_occlusion.h`, plain maths (tests: `tests/test_sound_occlusion.cpp`), which turns it into two bands' loss (200 Hz, 2 kHz) and those into one gain and one low-pass corner for the voice (`to_result`: the corner where the two one-pole pair leaves the highs short of the lows by what was taken; not under 300 Hz).
- the land: the height profile along the line (5 m steps, 6 .. 40), the "rubber band" over it (upper hull) -> path difference z, edges, e between the first and last edge -> the outdoor barrier formula 10 log10(3 + 20 z / lambda x C3) (ISO 9613-2; C3 for thick/multiple edges). Caps 20/25 dB for the lows, 26/34 for the highs, +3 dB highs a ridge beyond the second (in full once z reaches 10 m: a smooth rounded slope has many small kinks but is one edge): a hill lets the rumble over, a mountain range almost nothing.
- boxes: the level's walls/buildings near the ear (`SoundEnvState::walls`) and boxes the game adds (`sound_occluder_add(lo, hi, Mat)` / `sound_occluder_remove`): through them by material (`transmission`: wall 22/40 dB, building 30/50, thin 8/22, rock 60/80, car body 4/12; a crossing under 1.5 m is a wall, more a building), over their top (joined to the land's profile) and round the biggest one's two sides in plan; the paths add as energy, never louder than the land alone lets.
- solids: anything else with a collider - five physics rays (the line and four round it at the first Fresnel zone's radius at 1 kHz, a fifth each: a pole only the line meets takes a fifth), each the first hit that is not within 2 m of the ear / 2.5 m of the source, not the land (normal up, at the height field), not a tree's trunk, not a box; a ray back from the source gives the thickness (-> material), a ray down onto it its top (-> over it). A moving body is a car.
- trees: trunks (`g_amb.trunks`, the level's and the streamed cells' trunk colliders) within 2.5 m of the line and under their crown's top (+6 m): 0.15 / 1.1 dB each, up to 16; the woods the line runs through (`world_forest` along the profile, under 18 m above the ground): ISO 9613-2 foliage, 0.04 / 0.08 dB a metre from 10 m, to 200 m.
- enclosures: the listener in the cabin (driver's view; `cabin_open` from the doors, wound-down and broken windows, +0.85 for a car with no glass in its doors - the open jeep: shut 10/26 dB, all open 1.5/3) or in a room (roof + walls on 5 of 8 sides: 18/34); the source in a room the listener is not in: 18/34 again. The enclosure's own walls are not counted as boxes. `Space::outside_*` is no longer set (each source has its own); a source within 0.75 m of the ear (the wind, crickets) is the caller's.
- when: `audio.cpp spatial_update` looks again every 0.12 s (heard at -10 dB or louder) .. 0.5 s (-50 dB), at most 12 looks a frame (`kOccPerFrame`; a source over the budget waits a frame, a first look never does); gain and log-corner followed over 0.3 s. The reverb send keeps half the dB of what is between (a blocked source is heard by its echo).
- `Heard::between` / `WorldSound::Sound::between`: bits of what was found (`sound_occl::kLand ...`); F9 shows them after the blocked % as letters L W B S C T F (land, wall, building, solid, car, trees, forest), c r s (in a cabin, in a room, source in a room).
- `VIBE_LOG_SOUND_OCCL=1`: each source's classification once a second (`[sound-occl] source at ... : land+trees: land z .. m (n edges), boxes, solids %, trees, woods -> low -x dB, high -y dB = gain, low-pass, us`) and every 2 s the listener's enclosure and the cost. `VIBE_NO_SOUND_OCCL=1`: nothing is between; the cabin and the room muffle everything alike (the old way).
- **The driver's own car (2026-12-01, "car sound way too low when driving myself; I hear the environment way louder")**. RULE (`sound_occlusion.h` `Enclosures` / `enclosures()`, test "own vehicle sources are never enclosure-muffled"): a source on the listener's own vehicle - inside the driven car's collision boxes (+0.15 m, `SoundEnvState::own_*`, set every frame in any view) - is never muffled by the cabin, and the own car's body is never "between" (the probe's rays pass it). The engine and the road stream ride with the listener (`ridden_hz`) and skip what is between anyway. What was wrong, by the meter (below): the own engine had been cut to x 0.42 (x 0.38 in the seat) and sat at -37 dBFS at 50 km/h, -28 at 100, while the rain at the ear was x 0.85 in a closed cabin (-17 dBFS in the Rain preset) and nearby traffic -32: 11 - 20 dB over the engine. Now (`sound_space.h` "the driver's own car"): engine x `kOwnEngine` 1.6 in every view, road stream `kOwnRoadSeat` 0.60 / `kOwnRoadChase` 0.45, the rain in a cabin through the cabin's own rule (`outside_at_ear_in_cabin`) x `kRainRoofDrum` 1.25, not under 2.4 kHz; the wind, leaves and crickets at the ear in a cabin by the same rule (the open jeep lets most in). The weather placed at the ear (rain, wind, leaves, crickets) is the driver's in EVERY view - through the driven car's cabin also when the camera is behind it; sources with a place in the world are heard from the camera. A voice placed at the ear a frame late (0.5 m at 100 km/h) is no longer taken for a source outside (the rain got the cabin twice, at random).
- **The meter**: every spatialised voice measures what it puts into the ears (`SpatialVoice::out_rms`, RMS over ~0.3 s on the audio thread; `Heard::out_rms`, `WorldSound::Sound::out_rms`); `VIBE_LOG_WORLD_SOUND=1` prints it as `OUT .. dBFS` with the between-letters. `VIBE_TEST_JEEP_STEPS="0:10,50:14,100:20"` (with `VIBE_TEST_JEEP=3,9`) holds the driven car at those km/h for those seconds (`[sound-mix] step n`). Measured, Rain preset, coast highway, dBFS RMS an ear: closed saloon from the seat - engine -31 / -27 / -23 (idle / 50 / 100 km/h), road - / -38 / -29, rain -32 / -30 / -30, wind -37 / -36 / -35, traffic -47 / -39 / -48; open jeep from the seat - engine -24 / -24, rain -23 / -22, wind -31 / -27, traffic -45 / -35 (idle / 50); closed saloon, chase view - engine -32 / -28 / -22, rain -32 / -29 / -30, wind -37 / -34 / -41 (before: the jeep in the chase view had its engine at -36 / -36 / -32 under rain at -18 / -17 / -19).
- far walls: beyond 250 m the level's big boxes merged per 32 m cell (one coarse block a cell, `SoundEnvState::grid`, made again at most every 5 s when the level's boxes change), out to 1.5 km, for sources further than 250 m.
- the room test (listener and source): a roof (`shelters_near`: the office, the station, the tower's lobby, the airfield's, a site's) and 5 of 8 directions shut within 15 m - by any level box at least 1.8 m high within 60 m (glass panes too: `room_boxes`) or by a physics ray that meets more than the ground (a mesh building's walls).
- TRACKED VOICES (`play_tracked`: a jet's fly-by, the rocket's roar, the rain): through a node of their own (`Spatial::own_law`) - the caller's loudness as before (no distance law, no air, no Doppler, no reverb), plus the direction (equal-power panning, the far ear) and what is between. `set_voice_tone(h, gain, hz)`: the caller's own filter on top. The rain sits at the ear (nothing between) and takes its roof from the enclosure: a closed cabin x 0.85 through 2.4 kHz (the drumming on the roof stays; open doors/windows or the open jeep bring the open air back), a room x 0.40 through 1.5 kHz (`environment.cpp tick_rain_audio`).
- reverb share `0.5 x gain^0.8 x Space::amount`: it falls slower than the sound itself - far off a source is heard more by what comes back than by itself.
- a voice is not mixed under -72 dB (`kFloor`, 0.00025) and let go there if its car is no longer one of the heard; a car gets a voice when the distance alone leaves it above twice that (about 375 m), the nearest 8, and one that has a voice counts as 15 % nearer (two cars equally far do not take the last voice from each other in turn).

| distance | gain | dB | low-pass | reverb share (dB, x amount) | Doppler at 30 m/s, coming / going |
|---|---|---|---|---|---|
| 0 m | 1.000 | 0 | 4500 Hz | -6.0 | 1.000 / 1.000 |
| 3 m | 0.876 | -1.1 | 4091 Hz | -6.9 | 1.048 / 0.960 |
| 6 m | 0.678 | -3.4 | 3750 Hz | -8.7 | 1.096 / 0.920 |
| 12 m | 0.412 | -7.7 | 3214 Hz | -12.2 | 1.096 / 0.920 |
| 25 m | 0.196 | -14.1 | 2455 Hz | -17.3 | |
| 50 m | 0.084 | -21.5 | 1688 Hz | -23.2 | |
| 75 m | 0.048 | -26.5 | 1286 Hz | -27.2 | |
| 100 m | 0.030 | -30.5 | 1038 Hz | -30.4 | |
| 150 m | 0.014 | -37.0 | 750 Hz | -35.6 | |
| 200 m | 0.0075 | -42.5 | 587 Hz | -40.0 | |
| 250 m | 0.0043 | -47.4 | 482 Hz | -43.9 | |
| 300 m | 0.0025 | -52.0 | 409 Hz | -47.6 | |
| 350 m | 0.0011 | -58.9 | 355 Hz | -53.1 | |
| 400 m | 0.00025 | -72.2 | 314 Hz | -63.8 | |
| 450 m | 0 | - | 300 Hz | - | |

(the code's own output: `VIBE_LOG_SOUND_CURVE=1`; the table before, for comparison: -37 dB and 482 Hz at 100 m, nothing at 180 m.)

**The reverb** (`SpaceReverb`): a pre-delay line (12 ms to the tail) with three early reflections (17, 31, 47 ms: left, right, both) and ONE slap-back echo tapped off it (through 2.6 kHz, from its side; a new delay is cross-faded in over 0.3 s on a second tap, never slid - sliding bends the pitch), and a tail of four delay lines (32.5, 40.6, 50.8, 60.8 ms) fed back through a Householder matrix with a low-pass in the loop; the feedback is set from the wanted decay and the tail is levelled so that a longer decay is longer, not louder. It is worked on when nothing comes in (the tail rings out) and stops itself once nothing has come in for longer than any echo and its output is under -120 dB.

**The surroundings** (`sound_env_tick` -> `Space`): amount `0.03 + 0.55 land + 0.45 walls + 0.28 woods + 0.70 bridge (+ 0.15 under a roof)`, tail `0.35 s + 1.5 land + 0.5 walls + 0.3 woods + 0.6 bridge`, the early reflections' share from walls / bridge / roof, the tail's damping from 4.5 kHz down to 1.8 kHz in woods.
- land: the height in 8 directions at 10, 20, 35, 60, 100, 160 m - how much of the horizon stands above the ear (24 degrees all round = 1), and the best steep face (6 m above the ear, 20 degrees up) gives the echo: after there-and-back at 343 m/s, from its side.
- walls: 8 rays of 40 m against the big boxes; a wall beyond 8 m may give the echo if no cliff is better.
- a roof (the rain's shelters): with walls within 15 m on 5 of 8 sides it is a room - what is outside x 0.5 through 1.8 kHz, amount at most 0.25, tail 0.5 s, and the walls are not counted a second time as "in the way"; without, a canopy (early reflections).
- the cabin (driving, nearest view): what is outside x 0.45 through 1.4 kHz (as before).
- the stone bridge over the ear; `world_forest` at the ear and 22 m round it.

**Also found on the way**: a traffic car's speed was taken from where it was a frame ago; now and then that came out up to a quarter wrong for a frame (19 -> 14 m/s), which went into the engine's speed, its load and the Doppler shift - a flutter in its note. Cars of the NPC engine now use the speed the NPC engine drives them at, along their nose.

**The siren** (2026-11-25; "sound of alarms of police cars is not fading correctly when distance becomes larger"). It was the one moving sound that did not go through the spatialiser: a tracked voice with its own law in `siren_audio_tick`. What was wrong with it:
- the law: half at 40 m, then by the SQUARE of the distance - 41 dB down at 300 m already, with no loss of highs and no echo: a siren that drove off sank away within the first 200 m and was then a thin, unchanged tone;
- it sounded only while the car was DRAWN: the voice hung on the roof bar, and a bar is only on a police car that is lent a model (the nearest 15 NPC cars within 700 m). A police car that was the sixteenth nearest had no siren at any distance, and got one - at whatever loudness its distance gave, within an eighth of a second - when a model came free; the other way round it was cut off in a third of a second;
- the voice belonged to the bar SLOT (two, dealt out anew every frame in the order of the drawn police cars): when the first police car left view, the second car's siren moved to the first slot's voice - another place in the clip, another place in the world, another loudness;
- its Doppler shift came from where the lamps were a frame ago (the flutter noted above), and the clip was started again by hand when it ran out.
Now: a source like any other. `siren_audio_tick` (called from `car_audio_tick`) goes through the NPC world's views - every police car with its siren on, by its agent number, from the NPC engine's own place and speed - and for each one within hearing holds a looping source (`source_start(ClipID::Siren, kSirenShape, loop, start)`; each car begins elsewhere in the clip); `source_update` every frame; `source_stop` when it is switched off, taken or gone (it fades where it was). The same on a client (the views are replicated; protocol unchanged). `Shape` got three more numbers for a source that is made to carry - `hear_m`, `excess_db_m`, `air_half_m` (an engine: 450 m, 0.06 dB/m, 30 m; `kSirenShape`: ref 20 m, top 9 kHz, 1000 m, 0.02 dB/m, 120 m; the window to nothing begins at two thirds of `hear_m`) - and the siren's level beside the car is 0.55 (`VIBE_SIREN_GAIN`). The curve: -29.5 dB at 300 m, -41.5 dB at 600 m, -52 dB at 800 m, nothing at 1000 m (`tests/test_sound_space.cpp`). Checked by numbers, not by ear: `VIBE_TEST_SIREN=stay VIBE_TEST_HOLD=1 VIBE_LOG_TRAFFIC=1` puts the eye 12 m beside a police car and leaves it there; the log has the siren's distance and gain every half second - one fall from 0.42 at 16 m to 0 at 1000 m, through the moment the car's model is given back (717 m) without a step, pitch x0.903 going away at 36.8 m/s.

**Hooks**: `VIBE_LOG_SOUND_SPACE=<n>` (every n-th frame, 1 = every tenth: for each car with a voice the distance, gain, dB, low-pass, Doppler ratio, pan, reverb share, blocked, speed; and every 2 s the surroundings with what they were made from), `VIBE_LOG_SOUND_CURVE=1` (the table), `VIBE_LOG_AUDIO_COST=1`, `VIBE_LOG_CAR_SOUND=1`, `VIBE_CAR_SOUND_GAIN`, `VIBE_NO_CAR_SOUND` as before.

**Checked by numbers, not by ear** (nobody has listened):
- tests (`[sound]`, 8 cases): the loudness never rises with distance and never steps (a quarter of a metre at a time to 470 m), is 0 at 450 m; Doppler's four cases and its clamp; equal power in the two ears; a stepped gain comes out of a voice with no sample moving more than 0.002; the far ear's impulse arrives 24 samples late when told so; the reverb rings longer for a longer decay, does not build up, falls silent; the echo comes back after its 0.5 s on its side.
- a saloon passing a standing player at 16 m on the coast highway at 19 m/s (`VIBE_LOG_SOUND_SPACE=6`, 817 lines): first mixed at about 315 m (-72 dB), -60 dB at 190 m, -48 dB at 90 m, -29 dB at 16 m, and the same way out; low-pass 400 Hz -> 2900 Hz -> 300 Hz; Doppler 1.058 steady coming, through 1.01 at the nearest point, 0.951 going; pan from the middle to +0.88 and back. Biggest change between two lines 0.1 s apart while it was audible: 0.6 dB, 0.008 of Doppler ratio, 3.4 % of cut-off. Four cars in that run: 0.6 - 1.1 dB at the most (the 1.1 on a car that was speeding up from 8 to 26 m/s).
- the surroundings, one look each: the open highway `amount 0.03, tail 0.35 s, no echo`; inside the station's shop `roof 1, 6 sides near, room 1, outside x 0.50 through 1800 Hz`; under the pump canopy `roof 1, room 0, early 0.73, echo 0.31 after 179 ms from the left` (the shop's wall, 31 m off).
- **the mixer's cost** (9800X3D, 10 ms blocks, `VIBE_LOG_AUDIO_COST`, two runs of sparse traffic): nothing sounding 0.05 - 0.10 % of a core (5 - 10 us a block; the reverb idles); one far car (1 loop) 0.20 - 0.40 %; two cars with 5 loops mixed 0.46 - 0.72 % (46 - 72 us a block). The fourth pass's figure for two near cars with 8 loops was 0.55 %: the spatialiser and the reverb are within the run-to-run spread of the loops' own resampling. Not measured: 8 voices at once (the traffic there never gave more than 3).

**Not checked / open**: how any of it sounds. Valley, cliff echo, woods and bridge were not visited (their terms are reasoned; only open field, room and canopy were looked at in the log). The cabin and the driven car's own sound through the new voice were not run. Walls come from the home level's boxes only (a site's buildings do not block or echo yet); a canopy's posts and a big rock count as walls if they are 3 m long and 2 m high. Cars other players drive still take their speed from positions. One-shots (`play_at`, `play_effect`: guns, explosions, thunder) do not go through the spatialiser or the reverb yet - the interface would take them (`source_start(..., loop = false)`).

**Cars: sirens, indicators, the smoke's spin, nothing inside a car (2026-12-08; agent vehA).** The owner's list:
- **"police sirens are very pitched. can you make realistic ones. same for ambulances"** (`engine/siren_synth.h`, `jeep.cpp siren_audio_tick`, `audio.h ClipID::SirenAmbulance`, tests `[sound]` in `tests/test_siren.cpp`). *Cause*: one clip for both, a sine with a few overtones pushed through tanh - a bright whistle (650 - 1500 Hz) with nothing of a loudspeaker; the ambulance played the police's wail. *Now* two clips, both 16 s loops, made by the same synth: the POLICE an electronic wail (620 -> 1320 Hz in 2.1 s, back in 2.9 s, two of them) and 6 s of yelp (the same sweep 3.33 times a second); the AMBULANCE the European two-tone hi-lo (450 / 600 Hz, 0.571 s each, the change glided over 25 ms). The sound is a band-limited amplifier wave (the police's square, the two-tone's brassier full series; nothing over 9 kHz) through a HORN: 2nd-order high-pass at 420 Hz, a +3 dB hump at 1.5 kHz, two low-passes from 3 kHz, a soft clip, the road's reflection 4.4 ms late. The loop is exact (the pitch scaled by < 0.002 % to a whole number of cycles, the filters run over it twice). Distance, air, Doppler (physical, clamped 0.75 - 1.35) and echo stay the spatialiser's (`kSirenShape`). Files: `assets/sounds/siren_police.wav`, `siren_ambulance.wav` (tracked; written by the synth only when missing - `siren_wail.wav` is gone). The NPC ambulances and a player's ambulance (`J.siren`) play the two-tone, the police the wail/yelp. To listen: `build/trshot/siren_police.ogg`, `siren_ambulance.ogg`. NOT judged by ear by anybody yet.
- **"when we turn in car turn signal goes on. not needed"** (`car_lamps.cpp car_lamps_tick`). *Cause*: `indicate_step` reads a turn from how ANY car is steered, the driven one too. *Now*: a car a player drives (`J.driving`, or `net_driven` on another machine) never indicates by itself; its hazard lights after a crash stay. The traffic still indicates at its turns.
- **"grass should never be inside cars"** (`tuft_place.comp in_car`, `plant_gpu.cpp` kCarRows). *Cause*: the GPU grass knew no cars - the trail only BENT blades under a car's 2.1 m disc, within 48 m and for the nearest twelve; tall grass stood up through the floor and showed through the windows (seen on the test PC: `vehA_amd2_t0.png` there, green inside the muscle car's cabin). *Now*: the 8 cars nearest the eye within 300 m (players', parked, the traffic's that have a model; upright) go to the placement after the craters, two rows each: middle, facing, half width / length (the union of the car's collision boxes + 15 cm), underside and top. No clump of grass, turf or flowers grows whose root is inside a footprint at a height between them (debris and the sea's kinds are not cut). Pictures: `build/trshot/vehA_gin_before.png` / `vehA_gin_after.png`, side by side close up `vehA_gin_cmp.png` (the muscle car standing in the coast road's verge, looked down on, the trail off - `VIBE_NO_GRASS_TRAIL=1` - so the cut alone is seen: blades inside the windscreen before, none after). Cost: 8 box tests per candidate that passed the view's column test - not measured.
- **"smoke ... should never be inside cars"** (`car_smoke.cpp` the body box, `smoke_march.frag sv_in_car`, `smoke_volume.glsl` `cab_*`). *Cause*: a car's body in the smoke's grids was a box 0.35 - 1.25 m over the ground - the cabin above the sills was open air, smoke went through it and was drawn behind the windows; and the grids' interpolation and the particle layer's splats put smoke inside any box. *Now*: the box goes up to the roof (the top of the car's collision boxes, at most 4 m), and the march draws no smoke inside any of the (at most 4) car bodies in the grids - the same rule as `smokevol::in_body` (the sill's narrower part between the wheels kept). Picture: `build/trshot/vehA_sin_cmp.png` (a burnout seen from above, before / after: before the smoke lies over the rear window, through the cabin; after it stays behind the car).
- **"the rotation when spinning could be better"** (`smoke_volume.h Box::spin`, `body_velocity`, `yaw_rate`; `smoke_fluid.comp box_velocity`; `car_smoke.cpp` CarFx `spin`). *Cause*: a body in the grids dragged the air inside it at ONE velocity, the middle's - a car going round in a doughnut swept its tail through the air without turning any of it. *Now*: the air inside a body moves as a turning body's does, `vel + spin x (p - c)`, the spin from the nose's turning a frame to the next (smoothed over ~0.1 s, at most 6 rad/s): the smoke behind the wheels is stirred round with the car. Picture: `build/trshot/vehA_donut_sheet.png` (the doughnut case of `smoke3_case.sh`, six times by the clock). Judged from that one sheet only.
- **"on the other pc smoke from the tires is old sprite smoke ... bring that back for all cars"**: NOT FOUND. On the test PC (AMD, FSR 3.1, its own build of 2026-12-07 and its settings) the driven car's burnout and doughnut give the simulated volume (`build/trshot/vehA_amd_t*.png` there, `VehA.cmd`); the log says the volume is made and drawn (`[smoke] ... drawn: yes`), `smoke_volume = 1`, `smoke_quality = 2`. Particles (the flipbook sprites) are still drawn where the volume does not hold a wheel: beyond the field grid (204 m) round the smoke, past 16 sources, and an NPC car's locked-wheel puffs out of reach - by design, not a vendor fallback. That test PC's tree is a day older than main (its coast road lies elsewhere: the coordinates of the owner's drive put the car in the verge).
- **The 160 ms "+uk-car-audio / +ca-voice" hitch**: NOT FOUND. It is in no named part (the live engine's making, its stream and the budget have scopes of their own and were under 0.5 ms); older logs have it 50 - 460 ms, always at moments when the whole machine stalled (the live engines "missed blocks" in the same half second, other sections slow too). The parts are named now - `+ca-engine` (`+snd-eng-loops`, `+snd-stream-upd`, `+snd-occl` the occlusion probe's rays) and `+ca-tyres` - so the next hitch line says which.

**Shot bodies: why they flew, and how they go down now (2026-11-25).**
- THE FAULT: a bolt is a physics body of 10 kg at 220 m/s. The first bolt is taken out by `npc_bolt_hits`, but the next one in flight struck the ragdoll's parts (2 - 28 kg) with its own weight: measured under continuous fire, the pelvis reached 35 m/s (`VIBE_TEST_BOLTS_HIT_BODIES=1` brings that back to compare); in the open the body left the scene. RULE: a ragdoll's parts are in the physics layer `CORPSE` (physics_world.cpp): the world, what moves and other bodies touch them - bolts and sparks do not. A bolt through a fallen body is found by the game (`corpse_bolt_hits`, combat.cpp): a knock of at most 22 N s on the part, and blood. A part's speed is capped at 25 m/s whatever hits it. Now: 8 m/s at most, within 0.2 m of where it fell.
- Every ragdoll says once, 3 s on, how far its pelvis went and its top speed (`[ragdoll] fell within ...`); more than 8 m is a WARN ("a body flew").
- Going down: see docs/animation/actions.md "Death". `VIBE_NO_DEATH_CLIPS=1`: the ragdoll at once, as before. `VIBE_TEST_NPC_KILL=<frame>[,<skip>]`: the six nearest people with a body are shot at that frame.
- The shot's push on a ragdoll is halved (0.7 m/s for the body, 3.5 m/s for the limb it struck; players' bodies too). (2026-12-03: gone - a bullet's own 3.6 kg m/s, see "Hit physics".)

**NPCs and every player (2026-11-25, protocol 7).** What a player does to the NPC world is an event (net_state.h `Event`); the machine whose NPC world is the world (the host, or a machine alone) decides, every machine shows it. No bones, clips or poses cross the wire here either: the NPC state is 27 bytes an agent four times a second (place, heading, speed, pose, act, style), and each machine's animator picks and plays the clips from that.
- **A shot** (`Event::NpcHit`: which agent, where, the bolt's direction). The shooter decides the hit against what is on the shooter's screen, shows it at once and tells everybody; `npc_hit` on every machine: blood, and the body drawn for that person falls (each machine its own ragdoll from the same pose - the fall itself is not sent). The authority calls `npc::World::kill`; a copy keeps the person out of sight for 3 s (`npc_gone_`) until the host's state says the same.
- **A car** - three steps, the same alone and on a network (jeep.cpp, the comment above `npc_take_car`): ask (`Event::NpcCarTake` from a client), decide (`npc_host_take`: `take_car`, the next number in `jeep_all_`), make (`Event::NpcCarTaken` -> `npc_car_make` on every machine: a model of that kind and paint leaves the pool of lent cars and joins `jeep_all_` under that number; the one who asked gets in). From then on it is a car like the others (`jeep_net_send` / `jeep_net_receive`). RULE: `jeep_all_` must be the same list on every machine - a car is named by its number - so a car is only ever added through `npc_car_make`, in the order of the numbers (`npc_taken_wait_` holds one that came before the one in front of it).
- **Somebody who joins later**: a second after a new player appears every machine tells of the taken cars it knows, where they stand now (`npc_taken_tick`). Known gap: two machines that each took cars before they met have different cars under the same numbers.
- Tests: `tests/anim/test_net.cpp` `[npc]` (the wire form of a taken car, what is refused, the events pass the gate at once). Two instances on one PC: `VIBE_NET=1 VIBE_NET_PORT=48100 VIBE_TEST_REALTIME=1`, `VIBE_NET_ID=100` on the one that must host (the lower id hosts), `VIBE_NPC_WARM=200` on it; the client with `VIBE_TEST_FIRE=1500` at (1602.6, 42.9, 532.0) yaw 1.945 pitch -0.085, or `VIBE_TEST_USE=1500` at (1617.0, 42.6, 558.5) yaw -1.57. Both logs then show "person 15 shot" / "NPC car 18 ... is a players' car now: number 8", the client "the host gave us NPC car 18 ... in it 1". Checked 2026-11-25 this way; not checked: a third player watching, a late joiner.

**The diner's posters (2026-11-25).** Eighteen posters of the base ("Cape Vibe Space Command": recruiting, 25 years, launch night party, base rules, safety, history, launch schedule, softball, a lost cat, ...) hang in the diner: ten along the party wall, eight in the band over the kitchen's pass. Pictures: `tools/gasstation/posters/p00..p17.png` (image generator, 2:3). `tools/gasstation/make_poster_atlas.ps1` packs them UNDER the pavilion's screens in the same picture, `levels/city/office/tex/screens.png` (texture slot 36, now 4096 x 4096: rows 0..1151 the 4 x 2 screens from `tools/office/screens_src.png`, below them 6 x 3 poster cells of 682.67 x 981) - no texture slot was free. `poster(i, x, y, z0, face)` in `make_gasstation.py` hangs number i; material `g_poster` (rocket.cpp table) is self-lit and samples the atlas with the cell's own uv, with v + 2 to tell cube.frag's display block (which picks a changing picture by number, and now divides by the screens' share of the atlas) that it is paper. Another poster: put the picture in the folder, run the atlas script, add a `poster()` line, run the Blender script.
- **Thin layers on a wall (the posters that showed their frame's colour by the triangle and flickered when walking)**: not the mesh, the texture or the culling - depth. A mesh part whose vertices are world positions (model = identity) had `mvp * position` add terms the size of the world coordinate (1600 m, one float step 0.12 mm) per vertex, clip z and clip w rounded apart; depth is their ratio, so a surface moved by error x distance / near plane (0.05 m): centimetres at 9 m, different at each vertex - more than the 4 mm between a poster and its frame. `cube.vert` now transforms such a vertex from the eye (`inPos_ext - scene.camera_pos`, exact in floats; `mvp` without its translation) and adds the eye's clip position, one value per draw (the depth pre-pass uses the same shader, so the two passes still agree). Rule: a vertex shader that draws world-space meshes must not multiply the full matrix with a large world position; millimetre layers are then safe at room distances.

**The launch site's lamps behind a mountain (2026-11-25).** The lamps' flares (`fx.cpp`, `pad_lights_`) are drawn over the picture and far land is not in the depth buffer, so from across the hills they shone through. Each lamp further than 350 m now has its line of sight marched over the world's ground formula (a third of the lamps a frame, the answer eased). `VIBE_TEST_PAD_LIGHTS_THROUGH=1`: as before. Not confirmed by a picture (two tries found no spot where the lamps showed either way).

**Cars with people in them, cars on the road, and people in cars (2026-11-25, protocol 8; unit-tested, NOT yet seen working in the game).**
- **Any NPC car that stands or barely rolls can be taken** (`npc::kTakeSpeed`, 1.5 m/s), whoever sits in it: `npc::World::take_car` puts them out beside it (`put_out`: at the site they go about as locals; out on the road they stand 40 s and are gone). Before: only a standing car with nobody in it.
- **Cars do not drive into players on foot** (`npc::World::set_walkers`, given every frame by `npc_tick` on the machine that steps the world: the local player and the other players' avatars). On the road a car brakes for somebody on its lane (within 2.3 m of the lane's middle, looked for 90 m ahead) and waits; on the site as for its own people. That is how a car in the traffic is stopped to be taken. `VIBE_NPC_NO_WALKERS=1`: as before.
- **The pool of lent cars is refilled** (`npc_car_add`, jeep.cpp) when a player takes a car. The new car counts towards the [drivable fleet capacity](vehicles.md#drivable-fleet-capacity).
- **People in cars can be shot** (`npc_bolt_hits`: the bodies drawn in shown cars - driver and front passenger, within 90 m). `npc::World::kill` takes a hidden rider, or a car's number for the driver nobody of the NPC world sits for (the traffic the other way; `Event::NpcHit` then carries the car's number, `npc_nodriver_` hides him on a copy of the host's world). A car whose driver is shot rolls to a stop on its lane (pose Park at once), the others get out, and 120 s later it is cleared away. The body is handed to the physics at the car's speed; the lent car has no physics, so it falls through it on to the road.
- Hooks: `VIBE_TEST_NPC_SHOOT=<frame>[,<who>[,<skip>]]` turns the player to the nearest person the bolt can reach (who 1: in a car) and fires a real bolt (the log says when something stands right in front of the muzzle: `fire_projectile` then fires nothing); `VIBE_TEST_NPC_CAR=<frame>[,<throttle>[,<mode>]]` puts the player at the door of the nearest standing NPC car (mode 0) or on the lane 75 m ahead of the nearest driving one and waits for it to stop (mode 1), presses Use and drives (`[jeep] test:` lines; not with `VIBE_TEST_HOLD`).
- Tests: `tests/test_npc.cpp` - a car stops for a walker on its lane without touching him and is taken with its people in it; a driver shot (his own, and by the car's number).

### The driven car's voice: cabin, shifts, limiter, pops, start and stop, the road, the echo (2026-12-12, agent "carsnd")

The owner: "improve the car sound of the player's own car" - cabin against outside, gear changes and load, road/tyres/wind, echo, start/stop/idle, and the estate's live engine that missed blocks. Set by numbers (nobody listened); clips for the owner in `build/trshot/carsnd_*.wav` (main tree).

**Files.** `engine/car_voice.h` (new; tests `[carsnd]` in `tests/test_car_voice.cpp`): the RULES for the driven car's engine (`OwnEngine::step`, once a frame from `car_audio_tick`) and the small DSP pieces its live engine runs (`CabinShaper`, `Extras`, `Biquad`). `engine/live_engine.h/.cpp`: `LiveEngine::Control` (rpm, throttle, spark, limiter, starter, pops, boost, blow-off, cabin), `control()`, `fresh()`; the sound is made on the engine's own thread now (below). `engine/world_sound.*`: `engine_update(..., const LiveEngine::Control* own)` - the player's own car, always live and told all of Control, also while the listener does not ride it (the run-down after getting out); `live_ready(set)`. `engine/road_synth.h`: grounds, wet, bumps, cabin. `vk_engine/sound_env.cpp` + `sound_space.h`: `Space::close` and `kRiddenClose`. State: `CarTrafficState::own_*` (`state/car_traffic.h`).

**6. The estate's gaps - THE CAUSE.** The simulator's synthesiser ran on a thread of its own and convolved each exhaust system's input with its impulse response the plain way: up to 10000 taps a sample, one multiply-add at a time in two loops with a modulo. Engines with two exhaust systems and the long "mild_exhaust_reverb" response (the estate's 2JZ - also the bus, tipper, sports car, pickup, suv, van) need 2 x 10000 x 44100 = 0.9 billion multiply-adds a second; that thread fell behind as soon as the machine was busy, and its time was never in `LiveEngine::cost()` (which measured the simulation only - so the estate looked the CHEAPEST engine, 25 - 31 %). Now the engine's own thread takes the synthesiser's input whole every frame and runs the same chain sample for sample (jitter, DC filter, derivative mix, air noise, anti-aliasing, leveller), with the convolution as ONE AVX2/FMA dot product a sample over a doubled history buffer (`FastConv`), and exhaust systems with the same response summed before it (linear: the same sum, half the work). `cost()` is now the thread CPU time of everything (GetThreadTimes). `VIBE_LIVE_OLD_SYNTH=1` runs the old way, with its synthesiser thread now counted.
- Measured (9800X3D, the estate driven by `VIBE_TEST_KEYS`, one game copy): OLD path, estate as own car 65 - 98 % of a core (mean about 83 %), other live cars in the same run missed 7 - 38 blocks a half second and were sent to their loops (`cs_old.log`); NEW path, estate 22 - 53 % (mean about 40 %), 0 - 1 gaps per run (the one at the moment the stream starts). Muscle car 47 - 66 %, jeep 31 - 56 %, 0 gaps. The engine-sim checkout is NOT patched for this.

**1. Cabin or outside.** The engine gives TWO signals now: the EXHAUST (as before) and the INTAKE - the intake's air flow read from the simulation every step (`Intake::m_flow`), resampled to the audio rate, DC taken off, an airbox ring at 420 Hz, kept at 0.6 of the exhaust's RMS (followed over 2 s). `CabinShaper` mixes them by `Control::cabin` (followed over 0.3 s, so a change of view is a fade): outside the exhaust + 0.2 intake; from the seat the exhaust through two 650 Hz low-passes x 0.45, its boom (band at 75 Hz) x 0.7 and a panel's hum (190 Hz, Q 4) x 0.3 of the dulled exhaust, and the intake through 2.5 kHz x 0.6. The own live stream is no longer dulled by the old cabin low-pass (`world_sound.cpp kOwnLiveHz` 9 kHz; the loops, where they still play, keep it). Measured (muscle car, 3rd gear 3200 - 4000 rpm, same run): seat -15.6 dBFS with 1.6 % of its energy over 2 kHz and 59 % under 250 Hz; chase -13.6 dBFS, 4.8 % over 2 kHz, 47 % under 250 Hz.
**2. Shifts, load, limiter, pops, turbo.** The rules read the gear the driving model REALLY has (`VehicleState::gear` - Jolt's box or the cage car's; no gears are invented). Up: the throttle off for the change (`shift_time` of the kind) and back on over its second half; with the pedal past 0.6 the spark is cut for the first third (`spark` false: the simulated cylinders misfire). Down: a blip (0.75 throttle for 0.18 s). The LIMITER: pedal down at 0.975 of the top speed -> `limiter`; the engine thread cuts the spark 28 ms in every 70 and lets the crank fall 3.5 % through the cut; since the leveller made up the cut within milliseconds (measured flat to 1 dB in 20 ms RMS) the exhaust is also ducked by 0.6 through a cut: now 6 - 8 dB dips at 14 Hz (`dump_mus2`). OVERRUN: a lift from over 0.45 pedal at over half the top speed -> pops likely for 1.6 s, by the kind (`kind_of`: muscle, banger, sports car 0.9; hatchback, roadster, jeep 0.5; saloon, estate, pickup, suv 0.25; the diesels 0) and by the revs; each pop is a few ms of pressure put into the exhaust's response on a line of its own (not levelled away): peaks 14 - 17 dB over the engine's RMS (muscle, lift at 4000 rpm). TURBO: no engine script models one, so only the diesels (bus, truck, tipper, van, ambulance, tow truck - turbo-diesels in life) get spool (boost follows pedal x revs, up 0.6 s, down 0.25 s), a whistle 2.6 - 7.8 kHz and a blow-off on a sharp lift with boost over 0.45. Not heard in a test run (no diesel was driven).
**3. Road, tyres, wind** (`road_synth.h`, which is the driven car's road stream; `tyre_synth.h` stays the passing cars' loop). The ground is the wheels' share of `car_surface`'s kinds (road, grass, sand, snow, rock/dirt road): a heavier rumble off the road, a texture band per ground (swish, hiss, crunch), more and squeakier grains on dirt and snow. Wet (`EnvState::wet` on road): a hiss over 2 kHz. Bumps: a wheel's spring compressed faster than 0.5 m/s is a thump (65 Hz dying in 60 ms) and a click. Wind: outside a band and a hiss over it, from the seat a muffled roar under 400 Hz; the tyres from the seat through the floor (under 900 Hz, a boom). Measured: the quarry's haul road at 50 km/h, road stream -29 dBFS against -34 to -37 on the runway's paving at 40 - 55 km/h; out of the synth 0.05 - 0.12 RMS against 0.014 - 0.037.
**4. Space.** `sound_env_tick` casts nine more rays into the physics' static world four times a second: one up (a deck or a roof within 25 m counts as the stone bridge did) and eight round the ear (a face within 25 m that is not the ground; one past 8 m may give the slap-back echo). They give `Space::close` (0..1, x 0.7 in the seat), and the car the listener rides sends `0.5 + kRiddenClose (1.3) x close` of itself to the reverb instead of 0.5. Measured: the muscle car revving in the hangar - close 0.49, amount 0.38, echo send 0.44 at full revs (it would have been 0.19); on the open runway 0.06.
**5. Start, stop, idle.** At the wheel: the starter turns the crank at 210 rpm (+-12 % with the compressions) for 0.65 s with no spark, its whine (1.5 x crank rpm in Hz, beaten by the compressions) over it; the spark comes on, it flares to 1.6 x idle in 0.25 s and settles in 0.7 s. The start WAITS for the live engine to be running (`live_ready`; at most 3 s) - without that a car the player had not walked up to started silently and the crank was missed (both start clips show it: the stream began 0.85 s after the crank). The wait was added after the last test run and is NOT seen working in the game yet. Out of the car: no spark, the crank runs down (e-folding 0.32 s, uneven at the end) to nothing in about 1.2 s, heard from outside. The idle wanders +-2.5 % (a slow random walk). The quiet end of every live engine is lifted (`kLiftFromDb` -18, 0.75 of the shortfall, at most 12 dB): the estate's simulated idle was -48 dBFS at the driver against -18 at full load (old path the same: -45 / -50), under the wind.

**Hooks**: `VIBE_LOG_OWN_ENGINE=1` (the rules ten times a second, with `played` = the frame in `VIBE_AUDIO_RECORD`'s file), `VIBE_LIVE_OLD_SYNTH=1`, `VIBE_TEST_KEYS` also takes a digit (that view) and `X` (out of the car at once), `VIBE_TEST_JEEP_VIEW` also takes `"<s>:<view>,..."`. Recipe: `VIBE_TEST_REALTIME=1 VIBE_AUDIO_RECORD=<f.wav>` with `VIBE_TEST_KEYS`; `VIBE_LIVE_DUMP=<dir>` for the engine alone.

**Clips** (`build/trshot/` of the main tree, 48 kHz stereo, the whole mix): `carsnd_start_idle.wav` (muscle car: start and idle - recorded before the start waited for its engine: the crank is mostly missing there), `carsnd_limiter_burnout.wav`, `carsnd_0_100_shifts.wav` (estate, chase, 1-2 at 61 and 2-3 at 99 km/h), `carsnd_liftoff_pops.wav`, `carsnd_cabin_then_chase.wav` (seat 5 s, then chase), `carsnd_rundown.wav`, `carsnd_gravel_50kmh.wav` (jeep, quarry road), `carsnd_hangar_revs.wav`, `carsnd_wet_road_100kmh.wav`, `carsnd_estate_start_idle.wav` (estate, wet runway: the idle lifted to -35 dBFS of the mix; its crank also missed - see below).

**Weak / not done**: the cabin's character is three filters and a mix, not a measured car interior; the intake is the simulation's flow through an assumed airbox; a turbo is given by kind, not by the engine; the wet hiss: 28 % of the energy over 2 kHz at 100 km/h against 9 - 13 % dry (+4 dB of highs); the run-down and start were judged by level and timing only; "under a bridge" was only checked inside the hangar (whose roof is no physics collider - the side rays did it); bumps were not staged; other cars (traffic) get the faster convolution but none of the rules.

### Engines and gearboxes: each kind of car its own (2026-11-25)

A kind of car is a handful of numbers in `PhysicsWorld::VehicleDesc` (set in `init_jeep`, jeep.cpp), all shares of `engine_max_rpm`:

| | engine | limit | idle | pulls hardest at | changes up, pedal down / held | change takes | loudness |
|---|---|---|---|---|---|---|---|
| sports car | flat-plane V8 (Ferrari F136) | 9000 | 1000 | 0.68 | 8600 / 3600 | 0.11 s | 1.0 |
| pickup | even-fire V6 | 4800 | 650 | 0.38 | 4320 / 2200 | 0.40 s | 0.85 |
| saloon | four-cylinder (Honda B18) | 6500 | 750 | 0.45 | 5980 / 2200 | 0.28 s | 0.42 |
| jeep | flat four (Subaru EJ25) | 4600 | 800 | 0.35 | 4140 / 2300 | 0.35 s | 0.80 |

- **One rule for the box**, `VehicleDesc::shift_up_rpm(pedal)` / `shift_down_rpm(pedal)`: early when the pedal is only held, at the top of the range with it down, a gear down when it is floored at low revs. The driven car's box (`PhysicsWorld::vehicle_input`, every frame) and the sound of every other car (`car_audio_tick`, which works a car's gear out of its road speed) use the same two functions. The change down is capped under what the engine turns right after a change up (the widest step between two gears x 0.72), or the box would go up and down without end.
- **The pedal the box sees is the driver's**, not what traction control lets through (`vehicle_input`'s `pedal`).
- **Why the cars sat on their limiters**: Jolt's automatic refuses a change up while a driven tyre slips more than 0.1 or the engine's speed is not rising, and a car under full power has its tyres right there (ours grip best at 0.12). A change up that is due and has not come within a tenth of a second is made by `vehicle_input` itself: the transmission is put in manual for that one change (drive cut for `shift_time`, clutch let in over 0.7 of it, throttle following the clutch), then handed back.
- **A change up needs the road to ask for it too**: the engine speed the road speed would give in this gear must be over 0.8 of the change-up speed. Spinning wheels alone take the engine there; changing then leaves the next gear at half the speed (the box went 1-2-1-2 through a wheelspin). So a car with its wheels spinning stays in gear on its limiter until it grips.
- **The torque curve** is made from `torque_peak` (physics_world.cpp, where the controller is set up).
- **Recordings**: `assets/sounds/engines/<kind>.txt` + loops, baked with engine-sim (`dev/engine-sim/assets/vibe_<kind>.mr` names the engine; pickup 650-5200 in 8 steps, saloon 800-6600 in 8, sports car 1000-8900 in 9). Every loop is levelled to the same loudness; `engine_loudness` is what makes one car quieter than another, and it also closes the low-pass of the driven car's near view.
- Test: `build/trshot/drive.sh <car 0..7> [top speed / 30 m/s] [frames]` drives a car along the highway by itself; with `VIBE_LOG_JEEP=1` every change of gear is a log line (from which engine speed, the most reached in that gear, road speed, pedal). `VIBE_TEST_JEEP_VIEW=<0..2>` sets the view.
- Set by numbers, not by ear.

**Tyre smoke stays out of the car** (`jeep_marks`, `jeep_fx`): a puff is a flat round picture turned to the eye that grows to a metre and a half; one at a rear wheel reached across the whole car, and seen from behind the seats stood in smoke. Now a puff is born with a push out to its wheel's side, its middle is kept out of the body's box (`JeepState::body_box`), and it is drawn no wider than its distance from that box plus 0.3 m. `VIBE_TEST_SMOKE_OLD=1` draws it as before. Not confirmed by a picture: the test drives made too little smoke to show a difference.

## The lane's dry-stone wall and the river's plants (2026-11-25, late)

- **The lane's edge is a dry-stone wall, streamed** (`vk_engine/lane_edge.h`, `vk_engine/places/lane_edge.cpp`; it replaces the concrete parapet of `place_lane_rocks`, which is gone from `bridges.cpp`). Rule, from the ground as drawn: a station every 2 - 3 m of every road line but the coast highway; a wall on a side where the ground falls more than 1.5 m within 4 m beyond the verge (`kDrop`, `kWithin`), not on a bridge, not where another road joins, not round the car park (`no_wall` given by the caller), gaps of up to two stations closed, runs under four stations dropped. Stones are rounded blocks (superquadrics, 108 triangles), a function of (station, side, place in the course): a lower course, an upper course half a stone along, now and then a boulder, and a footing course on the side of the drop where the ground lies lower. Three tints of the triplanar rock texture (slot 7). The stations and flags are made once (`lane_edge::make`, called from `hw_objects_poll`); the stones are made in 120 m stretches by `highway_furniture.cpp` (ids `kLaneId + c` in `hw_chunks_`, loaded within 520 m, freed beyond 700 m, home's chart only). Collision: for cars and bolts turned boxes through `hw_rail_boxes` (`lane_edge::car_boxes`); for a walker upright boxes half a metre long in `lane_rock_cols_`. Measured at start-up: 1332 m of wall (the concrete one stood on 752 m, by its own rule). Hooks: `VIBE_LOG_LANE=1` (every run of wall with its end points, stones per stretch), `VIBE_NO_LANE_ROCKS=1`.
- **The river's plants are one rule** (`engine/river_plants.h`): stations 7 m apart along the stream's real middle; per side the bank is found, then lily rafts on the shallows (mostly on the inside of a bend, never in the middle half of the stream, never under a bridge, none below the coast road's bridge), reed beds at the waterline (a second stand in the water inside a bend), and up the bank ferns, long grass and drifts of buttercups, nettles, foxgloves, thistles. `scatter.cpp` asks it for the stations inside the home tile at start-up (1647 lily rafts, 3336 reeds, 4684 bank plants; before: 1297 / 972 / 2540). **Beyond the home tile** `vk_engine/water/river_stream.cpp` asks for the rest in 70 m stretches on a background thread (2 - 9 ms each) within 260 m of the camera, writes them into one of 12 slots of a 786 KB instance buffer, draws them with the small plants' pipeline and meshes on the CPU-cell path (`world_render.cpp`, after the species loop) and gives them back beyond 340 m. They cast no shadow of their own and get no long grass (species 15). Hooks: `VIBE_LOG_RIVER=1`, `VIBE_NO_RIVER_PLANTS=1` (also the home tile's).
- **River-bank scrub** (`world_props.cpp river_shrub_density`, home tile and streamed cells alike): the gaps between thickets narrower, more of it near the castle.
- **Not measured:** the `w_scatter` pass before / after (other sessions were using the GPU: the same view read 0.7 to 18 ms). Not checked: driving a car into the wall, walking against it, night.

## People in the pavilion and on the launch pad; the walk that read as the walking dead (2026-11-26)

- **Why some people walked like the dead** (`vk_engine/npc_world.cpp` "WHAT IT PLAYS", `anim/character_animator.cpp` `action`). Four things, each seen in a still from the side: (1) two of the eight ways of walking were just that - `walk_tired`, a shuffle at 0.57 m/s with the body hanging, and `walk_swagger`, the arms held wide of the body: a quarter of everybody. Nobody walks them any more (`look % 8` 2 is `walk_relaxed`, 6 the plain walk; `npc::kPace[2]` 0.82); the clips are still in the set. (2) Every hand on a walking clip was the rest pose's, flat with the fingers straight and spread: the clips come from a body without fingers. `action()` now curls the fingers of a hand that holds nothing. (3) The plain walk leaned BACKWARD with the chin up: the "upright" correction (`VIBE_NPC_UPRIGHT`) was 0.42 at a walk - 7 degrees of back, 12 of head; it is 0.26 now, and what levels the head of somebody who stands is unchanged. (4) A third of the time the head of the `look_around` clip was laid over a walking body - a head turning on its own clock; walking, the head is now the walk's own, with the look layer's glances. Also: a walking clip is only played once the person is at half its pace (the first and last steps are the plain walk's, which has starts and stops), not slowed to 0.4 of its rate.
- **More sites than one** (`npc::World::add_site`, `npc.cpp` "THE ADDED SITES"). The NPC world had one site (the service station). A site can now be ADDED: its nodes, seats and spots join the same lists (zone 1, 2, ...), a link may name a node of a site read before. A seat or a spot can name a point after its yaw - what the hands or the eyes go to there - which reaches the renderer as `View::aim` (it was only used while sitting down; no new bytes on the wire). **Their people are only there while a player is near**: `set_eyes` (every player's place, each frame, from `npc_tick`) wakes a site when somebody comes within 430 m of its edge - everybody at the place he begins on - and puts it to sleep at 560 m (hidden, not stepped, places freed). They are made last in `populate`, with a generator of their own, so the station's life and everybody's number there are what they were (the unit test checks it). `kMaxAgents` 100 -> 160; **protocol 10** (the same 27 bytes an agent, more of them; new values of `style`).
- **The pavilion** (`levels/city/places/office/office.nav`, written by `nav()` in `tools/office/make_office.py` from the model's own chairs and keyboards: 45 seats - 31 at desks, 8 round the meeting table, 6 on sofas - 25 spots, 48 nodes; the task chairs stand nearer their desks than they did). 22 people: 17 with a desk of their own (role `Desk`: at it two thirds of the time; else beside a colleague who sits, pointing at his screen; at the kitchen island; at the glass looking at the pad; at the wall of screens; on a sofa), 3 round the meeting table, 2 who are on the way most of the time (`Floater`: the rail of the mezzanine up the stair, the terrace, the same places). What they play: docs/animation/actions.md "Desk work, pointing, talking".
- **The pad** (`levels/city/places/launch_site/site.nav`, written by hand from the colliders in `place_launch_site`: 54 spots, 29 nodes, joined to the pavilion's steps). 37 people: 18 in six groups of three that talk (`Visitor`), 8 who look up at the rocket, 4 on the apron's edge, 7 technicians (`Crew`) who go from one thing to see to - a tank, the pump house, the tower's foot, the mount, the control house's door - to the next and are busy there a while. Everybody moves on after a minute or two.
- **Cost, measured** (`VIBE_LOG_NPC`: "[npc] cost", the mean of 300 frames, standing on the apron): the world's steps 0.10 ms a frame with 142 agents; the bodies' poses 0.21 - 0.23 ms a frame with 40 bodies posed (it was 28; the frame can skin 48). One window of 300 frames read 2.2 ms for the poses while other sessions' games ran: not explained, not seen again.
- Hooks: `VIBE_NO_CROWD=1` (no added sites: the world as it was), `VIBE_NPC_CAM=desk|point|group|watch|tech`, `VIBE_NPC_DESK=<0..3>`, and `VIBE_LOG_NPC` says per person at a desk what he does and where the keyboard is from his hips. Tests: `tests/test_npc.cpp` "an added site's people are there only while a player is near" (the first site unchanged step for step, desks with their keyboards in reach, twenty minutes sane, the wire, asleep and awake again, somebody shot replaced).
- **Seen**, one still each: the hall with its desks taken, hands on the keyboards (and once more after 80 s of their life: somebody walking the aisle, somebody at the glass); a group of three on the apron, and one of them with the pointing arm out (`VIBE_NPC_GESTURE=6`); the apron from its north-west corner; the plain walk from the side in mid-stride - upright, the head level, the arms close to the body (their swing is small in that still). **Not checked**: any of it in motion (how the typing, the pointing, the talking and the walk MOVE is for whoever plays it); two machines (the larger message, a client's view); night; the meeting room, the mezzanine and the stair up close; whether a walker's line through the pavilion clips furniture; a player's shot at somebody at a desk. Known: everybody is the one soldier model; sitting down on a task chair goes sideways through its armrest; chairs do not turn.

## The airfield: a military airbase in the green valley north of the river (2026-11-27)

The owner: "if you go over the bridge from the launchpad, continue for about a km. then on the left we have a large green area. make the airfield there. single strip. the airstrip goes in the direction of the sea. make also a gate for cars to enter the field. and a hangar. and a building for preparation and waiting. just like a real military airbase."

**Where.** Driving north from the launch pad over the coast road's river bridge, about 1 km on (the road at x ~1540, z ~-430, on a fill 15 m over the valley floor), the open grass valley on the left (west) - the basin at x 1100 - 1450, z -500 .. -150, 55 - 70 m high, with no woods. The land round it is not flat (hills to 110 - 160 m every few hundred metres: `VIBE_AIRFIELD_SEARCH=1` logs every candidate for an east-west runway with its earthwork, and a height grid of the valley; mean earthwork 13 - 20 m for every place within 2 km), so the field is a terrace cut into the hills. The runway points at the sea: 09 / 27, east - west, its east end 150 m from the coast road. Everything is laid out on the axes (colliders are boxes, the grass cuts and paved pads rectangles).

**Layout** (`src/engine/airfield.h`, home coordinates): runway x 180 .. 1380 (1200 m) x 45 m at z -330, concrete, 60 m blast pads; two connectors to a parallel taxiway at z -450; apron x 1070 .. 1300, z -570 .. -460; arched hangar north of it (80 x 44 m, doors open to the apron); control tower and operations building east of the apron, car park and the road in from the gate on the east fence at z -430, which goes on 80 m to the coast road. The runway's western two thirds lie in the home tile.

**The ground** - one rule, both sides (`airfield::ground` in `engine/airfield.h`, `wm_airfield` in `shaders/world_map.glsl` - KEEP IN STEP): a level terrace over three rectangles (the runway's strip, the base, the access road's corridor), 66 m (the coast road's own height there) east of x = 1000 and rising 1 % to the west (75 m at the far end), met by the natural ground over 60 m (cut slopes into the hills, fill over the hollows); under the seven paved rectangles the ground lies 40 cm DOWN, and the paved meshes lie 4 cm over the terrace level - so neither the ground's close relief nor any grass reaches through them, and nothing has to be masked under the paving. CPU: `wm::height` (terrain.cpp) calls it; shader: `wm_height` and `rm_world_h` (terrain_rm_noise_road.glsl). In the home tile the rule is cut into the baked heights AND their baseline (`world.cpp`, before the roads' shelf), as a road's shelf is. `world_ground_without_station(true)` also takes the airfield out (the highway plans its route from the land as it was). No woods within 45 m (`wm_forest` / `wm::forest`, `airfield::woods`), no home trees, boulders or bushes (`world_props.cpp` excluded), no streamed trees or bushes (`veg_stream.cpp` in_home), no rock formations (`rock_formations_gpu.cpp`), no grass on the paving, 1.2 m round it or under the floors (`airfield::grass_free`, below).

**The model** (`tools/airfield/make_airfield.py`, same helpers as the station's; `blender -b --python tools/airfield/make_airfield.py`, 3 s) -> `levels/city/airfield/airfield.mesh` (161k triangles, 30 MB text), `.col`, `.nav`, `.blend`. Blender space X east, Y north; game = (X + 1200, Z + 66, -Y - 450).
- Runway: concrete slabs with joints, rubber deposits past the aiming points, edge lines, centre line (30 m / 20 m), 12 threshold stripes and a bar, designations 09 / 27 (Blender font letters lying on the ground), aiming points at 300 m, touchdown zone bars at 150 / 450 / 600 m, yellow chevrons on the blast pads; lights: elevated edge lights every 60 m on the paving's edge, green threshold / red end bars, inset approach lights and a crossbar on the blast pads, PAPI boxes 300 m in; a windsock at each end.
- Taxiways (asphalt): yellow centre lines with a lead-off curve onto the runway, edge lines, hold lines (two solid, two dashed) 75 m from the runway's centre line, red holding-position signs "09-27", yellow taxiway signs A / B, blue edge lights every 30 m. Apron: six numbered stands with lead-in lines and stop bars, a no-parking hatch, five floodlight masts.
- Hangar: arched roof on steel ribs, clad side walls with a band of translucent panels, an arched front header ("HANGAR 1"), six door leaves stacked open, painted bays, high-bay lamps, a workshop along the back (benches, red tool chests, pegboards), a parts rack with crates, oil drums, yellow work stands, an engine on a trolley; two aircraft inside, two on the apron (pieces of the patrol aircraft's own model, made with the streamed parts).
- Control tower: a concrete shaft, a cab with leaning glass, a balcony, consoles and screens inside, an antenna mast, a radar dish and a green beacon on the roof.
- Operations building (80 x 22 m, rendered concrete, a window band): lobby with reception desk and flags, a pilots' ready room (leather sofas round a table, a television, a coffee bar, a fridge and water cooler, 14 lockers, a schedule board, the window to the apron), a briefing room (40 seats with writing tablets facing a projection screen, map boards, a lectern, a weather board, a clock), a mission planning room (a map table with chairs, charts, a printer, a safe), a locker room (lockers with helmets, benches), an operations office (eight desks with two screens each, a radio rack, a status screen), a kit store (racks); ceiling panels in every room, carpets, a roof with plant.
- The gate: the road (two lanes, edge lines, dashed centre, a stop line and STOP, speed bumps, a zebra crossing) with a rounded mouth on the coast road; a guard house (glass all round, desk, monitor, radio, key cabinet, chair), a traffic island with two red-and-white barrier arms down, sliding gates stacked open, pillars with lamps, an "AIR BASE / AUTHORISED PERSONNEL ONLY" board, a sandbag post. The fence: 2.4 m weld mesh on posts every 3 m with three strands of barbed wire on outriggers, all round the field (3.4 km).
- (The vehicles: see "Vehicles and the parked aircraft's gear" below.) Cones; street lamps along the road and the car park; car park bays with wheel stops.
- Materials: the `a_*` rows of `kAfMats` in `airfield.cpp` - existing scanned / made texture sets only (24 concrete, 27 polished concrete, 28 board-marked concrete, 38 asphalt, 40 ribbed cladding, 26 oak, 29 fabric), no new slots. The runway's and taxiways' lamps are drawn four times as bright as the material says and still dimmed by day (`emissive.a` 1.25, read in `castle_mesh.cpp`).

**The engine** (`levels/city/code/airfield.cpp`, state `vk_engine/state/airfield.h`):
- `airfield_init` (from `place_launch_site`, rocket.cpp): reads `airfield.col` (14 kB): roofs into `shelters_` (rain stays out), grass-free rectangles and the paving beyond the home tile into `home_grass_cuts_`, paved pads into `drive_pads_` (cars drive on the paving's height); colliders, lamps, room lights and aircraft stands are kept.
- **Streamed** (`airfield_poll`, game_loop after `shop_poll`): within 2.6 km of the field (home's chart) the mesh is read and dressed on a worker thread (about 1 s), made into GPU parts four a frame, swapped in (`hw_gen_` bumped); beyond 3.3 km the parts are retired (12 frames) and freed. `airfield_parts` (castle_mesh.cpp `mesh_parts_now`). Colliders only while the model is in: `airfield_colliders()`, taken by the walker (props.cpp `rebuild_tick_aabbs`) and by a car's obstacles (jeep.cpp; the fence comes in 60 m boxes because a car skips boxes longer than 800 m). Not in the physics world's static bodies.
- Lights: at night the floodlights, lamps and room lights join the lamps near the eye (`airfield_lamps_near`, descriptors.cpp); by day the six nearest room lights within 60 m light the rooms (`airfield_room_lights`), as the station's do.
- **People** (`levels/city/airfield/airfield.nav`, written by the script; `npc_->add_site` in npc_world.cpp; only while a player is within 430 m, as every added site): guards at the gate (new role `Guard`: at the barrier and the road, arms crossed or looking down the road, now and then on the guard house's chair; dressed as soldiers), ground crew (`Crew`: at the jets, the trucks, the workshop, in groups on the apron and in the hangar - an airbase's groups are crew, not visitors), pilots (new role `Pilot`: a third of the briefing seats, else coffee, the window, the boards, the ready room's sofas), operations staff at the desks (`Desk`, keyboards from the nav's seat aims), four on the way between the buildings (`Floater`: the "terrace" spots outside). 40 people; `npc::kMaxAgents` 160 -> 200, `kMaxNpcBytes` 4 + 200 x 28, `npc_gone_` / `npc_nodriver_` 200, **protocol 14**.
- **Aircraft** (`airfield_jets_tick`, `airfield_fly`, `airfield_take_home`; hooks in spacejets.cpp `tick_spacejet`): two of the patrol aircraft are based here (`SpacejetFlight::home_base`, mode `JetMode::Base`, `base_phase`): lined up on 09's threshold, a take-off roll at 7 m/s2, rotation at 78 m/s, a climb-out east over the coast, then the patrol AI (sorties); after their sorties (`choose_next`) they come home - to a fix 5.5 km out over the sea on the extended centre line, a 3 degree glide to 27's aiming point, a flare, the rollout, a taxi back to the western end, a turn on the runway, 40 s, and they take off again. Not more than two; none lines up while another is on the runway or on final. The patrol areas are the castle, **the airfield** (the launch site stood for "the airbase" until now) and the sea. A based aircraft is not taken out after 300 s.
- Hooks: `VIBE_NO_AIRFIELD=1` (no model, people or aircraft; the ground stays), `VIBE_LOG_AIRFIELD=1`, `VIBE_AIRFIELD_JET_SOON=1` (first departure after 3 s), `VIBE_AIRFIELD_JET_LAND=1` (one aircraft starts over the sea, coming home), `VIBE_AIRFIELD_SEARCH=1`. `VIBE_DUMP_MAP` now shades woods dark green.

**Looked at** (one still each, 1280 x 720, summer, clear): the field from the air; the gate from the access road; the hangar from the apron (crew with toolboxes in front); the briefing room (pilots seated, the screen); the runway at night from over its east end; a take-off logged (`climb-out at (811, 78, -330), 92 m/s`, `on patrol` at x 1852, 286 m up); a whole landing cycle logged with `VIBE_AIRFIELD_JET_LAND=1` (final entered 5.3 km out on the centre line, touch-down at x 943 at 72 m/s, rollout, taxi back, turn round, lined up, take-off roll; the rollout was then shortened to 4.5 m/s2 and the turn moved onto the runway - not run again). At night the threshold, end, approach and floodlights read; the edge-light rows along the runway hardly do from 1 km (small points). Measured: the model in at 340k triangles (with four aircraft), read and dressed in about 1 s on the worker; NPC steps 0.11 ms a frame with 185 agents.

**Not done / not checked**: the access road is a mesh on the terrace, not a road line of the highway system (a second junction needs `hw_jn` to become a list) - the coast road's edge line runs on across the mouth; no stop sign at the mouth; frame time with the field in view not measured; the fence's weld mesh is thin strips (it reads as a faint grey at a distance); interiors are lit by emissive ceilings and room lights only - the ops building's corridor and the hangar's back are dim; the landing seen in the log only (below), never on screen; people walking between the buildings, the guards' poses, anybody sitting on the guard house chair - not looked at; multiplayer (protocol 14, the bigger NPC message) not run on two machines; the cut slopes round the terrace are steep (60 m blend for up to 60 m of cut) and show rock; driving onto the runway from the coast road not tried; the unit tests not rebuilt / run.
- **Follow-up, the river's white (same day)**: the large white strokes over the bend below the 700 m rapid were the RAPID's tail (`terrain_rm_main_water.glsl`, "THE RIVER'S RAPIDS"; found with `VIBE_RM_SKIP=8388608` - b = the B term over the whole reach - and `134217728+67108864`): standing-wave crests ruled straight across the river 5.5 m apart for 55 m, foam lines and B = 0.18 over that tail. Now the tail dies by 30 m, the crests are short (patches across, over the fast line, white only in the first ~15 m), the foam lines thinner and fainter (0.45, 45 m), the face breaks white in tongues instead of a bank-to-bank sheet, and the river's B anywhere is gated by its Froude number (`smoothstep(0.5, 0.85, U / sqrt(g d))`: smooth deep runs carry none). The edge line on running water is a quarter (it lay as a flat white strip over the point bars' thin water). The solver's body foam is drawn at half (`water_solver.comp`, the render picture). Riffle clusters' key stones are sized by the depth to stand out of the water (0.2 - 0.95 m deep). The stream's gravel strip: patches of ~3 - 8 m (two octaves). The grass mask's slope (`terrain_textures.cpp`) takes the steeper of the forward and backward difference (a cut's lip read flat on its -x / -z side) - it did NOT remove the vertical streaks on the castle lane's cut face above the river (not SSDM, not the lane's wall stones: `VIBE_NO_SSDM=1` / `VIBE_NO_LANE_ROCKS=1` leave them; cause not found). `[scatter] river boulders ...` now lists the clusters' positions.
- **Leftovers of the river / airfield rounds (2026-11-27, late)**:
  - *Wading foam as a honeycomb.* `terrain_rm_water.glsl wt_foam_tex_at` (T of the solver's white) was cell walls (Voronoi F2 - F1) - a regular lattice of near-equal cells that read as a mesh round a wader. T is now noise only, in the current's frame: streaks long along the flow and bent by a slow warp, ridged-noise veins (two sizes, domain-warped: irregular froth walls), coarse clumps (rafts and holes, 3 - 4 m), a fine fizz; octaves rotated against each other, stretched by the current's speed as before. Same two-phase advection and far mean. (`wt_cells_aniso` is left unused; the shore / river lace `wt_foam_lace` still uses `foam_cells`.)
  - *Streaky cliff under the castle lane's wall* - the cause: the patch mesh (`terrain_patches.cpp`) cannot follow a face steeper than its vertex spacing (a bank cut sheer); it draws it as a slope a spacing wide, and `rm_patch_hit` put each of its pixels on the formula straight above or below - the ground pass (which rebuilds the point as `ro + rd t`) then took the normal of the flat ground at the face's top or foot and its baked top-down material: a metre of meadow stretched down the face. (The lite build shows it plainly: green teeth hanging down the face.) Now, where the mesh is more than 30 cm off the formula AND the ground at the mesh's own scale is steep (`rm_patch_coarse_n`: the lite heights' slope over 2 % of the distance, 0.4 - 4 m; normal.y < 0.7), the point stays on the mesh (moved back along the ray out of the formula's ground, so nothing reads it as buried) and gets a weight (`g_patch_steep` = smoothstep(0.3, 0.8, mesh-off-formula) x steepness, per pixel; the hit record's y is 3 + 0.5 w): the ground pass blends the normal toward the mesh-scale one by it and works the material out per pixel where it is above 0 (not from the bake) - the cliff's rock laid along the wall. The sun and sky light and every shadow term are the ordinary ones. (A first version used an on/off flag and skipped the self-shadow march - but the march's default is FULL shadow, so the face went black, with a stepped edge.) Tried first and dropped: putting the point on the formula along the ray (the formula's close relief on a near-vertical face is a heightfield stretched down it: finer stripes, and missed crossings let the water behind show through).
  - *More than one junction; the airfield's mouth.* `highway.h Junction` has a kind: `kLane` (a road line leaves: the castle lane, as before) and `kMouth` (somebody else's paving leaves - the airfield's access road, a model on its terrace): the paving's union with rounded corners out to 12 m (`kJnMouthU`), the coast road's edge line broken across the mouth, the stop line at 4.80 - 5.25 m from the highway's centre line on the half that drives up to it only (`stop_side`), a stop sign (10 m in, 1.3 m off the paving; boxes for cars and bolts), no lamp / reflector post / rail in the mouth; its ground is left to the airfield's terrace. `highway::junctions()` lists them (`build`: the lane's, then the mouth found where the coast road crosses the gate's z); `junction_lane_h` / `junction_ad` take the junction. Shaders: `scene.hw_jn[8]` (two records of four; `SceneUBO` 13136 bytes), `rm_jn_kind(r)`, loops over `RM_JN_MAX` in `rm_highway` (ground: lanes only), `rm_hw_ad`, `rm_hw_jn_surface`. The model's own stop line at the mouth is gone (`make_airfield.py`; model regenerated). Log: `highway: a mouth (the airfield's road) at ...`. `VIBE_NO_JUNCTION=1` / `VIBE_NO_AIRFIELD=1`: no mouth.
  - *Operations building*: the 80 m corridor has a light for the shader every 16 m (it had one in its middle; `make_airfield.py`, 26 room lights now).
  - *Hook* `VIBE_AIRFIELD_SHOT_ROLLOUT=<s>` (`airfield.cpp airfield_jets_tick`): a test copy's screenshot waits until a based aircraft has rolled out for s seconds (with `VIBE_AIRFIELD_JET_LAND=1`; logs `[airfield] the picture: ...`). The screenshot ends the run, so the rollout's end needs a run of its own (long `--frames`, no screenshot before it).
  - *Looked at* (one still each, 1280 x 720): the river at `774.5 20.8 502.3` (yaw 0.889, pitch -0.164) - the white round the wader is soft irregular streaks, no cells (it is fainter than the cell walls were); the lane's cut face from the river (`369.6 21.05 537.3`, yaw 2.791) - no vertical streaks, the face is lit rock like the rock beside it, no edge between them (`terrain_hit` 0.09 ms, `w_terrain_raymarch` 1.18 - 1.23 ms against 1.07 - 1.16 ms with the first version in the same view, other sessions on the GPU); the airfield's mouth from the coast road (`1541 67.9 -410`, yaw -0.507) - the edge line broken across the mouth, the stop bar on the half that drives up, the stop sign; the landing (`VIBE_AIRFIELD_SHOT_ROLLOUT=4` from `650 71 -285`): the aircraft on the runway at x 690, 54 m/s; logged separately: touch-down x 943 at 72 m/s, rollout ended at x 369 (on the runway; it begins at x 180) at 9 m/s, taxi back; the apron in front of the hangar - concrete throughout, no grass through it; the operations corridor - lit along its length. J of the mouth: x 1534.8, 66.8 m (the model assumes 1534 and 66.35 at its mouth: a step of up to ~0.3 m between the highway's asphalt and the model's paving is possible - not looked at close). Not checked: cost of the steep-face rule (extra formula reads on flagged pixels only), the faces at night, a car through the mouth, the lane junction after the change (same code path, record 0).
- **Tumbling water at the rapids and steep sheets (2026-11-27)** (`terrain_rm_main_water.glsl`, "TUMBLING WATER"; `water_spray.cpp`). A `churn` weight (0..1) from the flow data the water already has: the river's rapids (the face's lower half, the glassy tongue above it left smooth, and the hydraulic jump 2 - 15 m below, in patches over the fast line, gated by speed, less in the calm margins), the stream's step faces (by the tongues), the feet of its steps (`wt_st.foot`) and its fast steep sheets (speed 1.2 - 3.5 m/s). Where it is above 0: lumps 0.25 - 0.6 m in the course's frame on their own 1 s two-phase cycle carried at 1.35 x the current (the broken surface races down; what a pixel cannot show goes into the glint's width), a slow surge of the patch; boils in the jump (one per 1.8 m cell, drifting at half the current, rising and spreading to ~0.6 m over 2.2 s, their middles clear, foam pushed to their rims); the white broken by a carried breakup noise (holes and clumps) on the lumps' tops; and `wt_aer` - the body under it pale green-white (albedo toward 0.62 / 0.70 / 0.68) and opaque (sigma x up to 13). No white outside `churn` - the removed strokes below the rapids stay removed. Spray: the river's rapids now throw droplets off the foot's fast middle and a faint low mist (by speed and width), and the feet of the stream's steep runs (slope > 1/8 onto one under 0.6 of it) throw droplets. Off: `VIBE_NO_TUMBLE=1` (`water_wet` bit 65536, and the spray). Seen (one look each, 1280 x 720): the 1250 m rapid from 18 m below (`VIBE_TEST_AT_RIVER=1268,4,2.2,1250,0,1`) - a broken pale churned band across the fast line, lumpy, no ruled strokes; the stream from the bank (`795 48.5 398`, yaw 2.475, pitch -0.5) - broken white over the steep reach with dark rock gaps. Cost: `w_terrain_raymarch` 1.42 - 1.49 ms with, 1.42 - 1.47 ms with `VIBE_NO_TUMBLE=1` at the river view (one run each: within noise); stream view 0.72 - 0.73 ms (no run without). `[spray]` at the river view: 4 emitters, ~45 droplets, 2 - 8 puffs. NOT checked: the motion (stills only), the boils close up, the 700 / 1800 m rapids, the mist on screen, the stream's step faces close.
- **Streaked chutes (2026-12-01)** (`terrain_rm_main_water.glsl` "STREAKED CHUTES"; `terrain_rm_water.glsl wt_flow_streaks`). The owner: the stream's steep last reach was "very white because it's steep - more streak-like water, like a waterfall, following the foam's direction". On a sheet steeper than ~1 in 8 (full from 1 in 2.5; `st_k`, not a step's face) the white is no longer the cascade's all-over froth and the tumbling lumps: it is the waterfall sheet's strand pattern (`wt_flow_streaks` - three sizes, 30 / 8 / 3 cm across, ~10 x longer along, each faded to its mean where a pixel is wider), laid in the course's frame and carried down it at 1.15 x the water's speed in two phases (2 s cycle, contrast kept across the blend). White on the strands (`st_mask`), dark clear water between them (the aerated body `wt_aer` and the tumbling white follow the strands; the T x B froth is cut to a quarter there); the strands groove the surface across. The waterfall's sheet calls the same function (its time-of-flight coordinate, unchanged look).
- **The stone bridge's deck displaced; the castle road's stones match their colours (2026-12-01)**. (1) The deck (`game/level.cpp append_stone_bridge`, mesh `road`, slot 14 = the paving set) had `relief` 0.5 but no `ssdm`: only masonry slots 1 / 4 get a displacement from `relief` (`castle_mesh.cpp`), so it was drawn flat with a parallax march. It now has `LevelMesh::ssdm` 0.065 m - the castle road's 6.5 cm - and `ssdm_height.frag` reads the paving set's height (normal alpha = `PavingStones142_SSDM.png`) with the deck's own UVs. (2) The road's stones marched as relief round the eye (`terrain_rm_heightfield.glsl`, patch terrain) read the scan WITHOUT the rows' domain warp that the colour adds - raised stones up to ~40 cm off the drawn ones ("as if the wrong texture was used"). The warp is one function now, `rm_road_warp` (`terrain_rm_noise_road.glsl`), used by both. (3) The scan's joints are pale sand mortar and its stones mostly dark, so the colour's luminance detail drew light lines where the height map has its joints; the colour now darkens the joints by the same height (`terrain_rm_main_light.glsl` "Road"). (4) The paving's colour is one function, `rp_cobble_colour` (`shaders/road_paving.glsl`: sandy limestone, the scan's grain, joints by height, stone-to-stone tones), used by the ground's road and by the deck (`cube_main_surfaces.glsl`, mesh parts with slot 14) - the deck had the scan's raw dark field stones. **Test trap**: a test shot taken while the landscape shader is still compiling (`[pipeline] ... the landscape took N s` AFTER `screenshot captured` in the log) shows the stand-in shader, whose road is a flat blue-white surface with no cobbles - it looks like snow; take the shot after the build is done.

### The airfield: no grass on the paving; vehicles and the parked aircraft's gear (2026-11-27, later)

The owner: "here and there grass on the airfield. the firetruck is really low poly and floating. make in blender".

- **Why grass grew there and the fire tender floated**: (1) the forecourt (car park, the tower's foot, the way to the operations building - `kPaved[6]`) was in the ground rule's list of paved rectangles, so the ground there lies 40 cm down, but the model had NO paving over it: grass grew in the dip and the vehicles stood on air 40 cm over it. `make_airfield.py` now paves it (concrete, with a car pad). (2) The long tufts in the home tile come from the rules picture (`ScatterSet::tuft_rules`), which knew nothing of the airfield.
- **One rule for every kind of grass** (`airfield::grass_free(x, z)` in `engine/airfield.h`): on any paved rectangle and 1.2 m round it, and under the floors (`kFloors`: the hangar, the operations building, the guard house and sandbag post, the road's mouth). Read by: the home tile's lawn mask (`terrain_textures.cpp`, each texel and its four neighbours - the mask is read bilinearly), `ScatterParams::blocked` (`scatter.h`: the long tufts' rules picture and every scattered plant, flower, stone), the near ground's bake beyond the home tile (`veg_stream.cpp wv_nf_poll`: its alpha, which the GPU tufts, the turf and the raymarched lawn read). Streamed trees and bushes keep 12 m off the terrace (`in_home`), home trees, boulders and bushes 25 m (`world_props.cpp`). The paving cuts that `airfield_init` used to push into `home_grass_cuts_` are gone (one source).
- **The vehicles** (`tools/airfield/make_vehicles.py` -> `levels/city/airfield/vehicles.mesh` 164k triangles / 30 MB, `vehicles.col`; the primitives are copied from `tools/truck/make_truck.py`): an airport crash tender (6x6; lugged tyres on disc rims with nuts and a hub; a four-door crew cab built from panels round glass, with dash, gauges, a screen, the steering wheel, six seats, breathing sets; a roof turret on a pedestal and a bumper turret; twelve roller-shutter lockers with frames, slats and bars; diamond-plate roof deck with rails, a ladder and suction hoses; a rear pump panel with gauges and valves, two hose reels, a rear ladder, chevrons; light bar, beacons, head, indicator, tail and work lights; reflective striping and lettering; mirrors, steps, mud flaps, tanks, axles, chassis), two refuellers (cab-over 6x4 with twin rear tyres, an elliptical tank with dished ends and bands, catwalk with rails, manlids, a rear pump cabinet with a hose reel and meters, side lockers, extinguishers, placards, warnings), a tow tractor with roll cage, seat, ballast, hazard stripes and its tow bar on its own wheels. All stand with their tyres' lowest point on the paving's top (kPaveTop, 4 cm over the terrace level - the paving is the one height source). The two cargo trucks are the game's own truck model (`assets/truck/body.mesh`, `wheel.mesh`), placed by `airfield.cpp` on the forecourt with the same height (its `s_*` / `j_*` materials have rows of their own in `kAfMats`, olive).
- **The parked aircraft** stand on landing gear: the script imports the aircraft's model, finds its underside with rays, and builds under each of the four stands a nose and two main legs (oleo, torque links, axle, twin wheels, gear door, chocks, a red tag) and a boarding ladder; `vehicles.col` says how high the aircraft stand (`jetlift`, 1.05 m) and `airfield.cpp` lifts the model by that. The flying aircraft of the field get the same gear (`jetgear.mesh`, built under a stand at the origin and taken back into the model's own glTF frame, `jetgear.txt` its legs' length): drawn with the aircraft's model matrix in the jets' pass (`airfield_draw_jet_gear`, called from world_render.cpp), down on the ground and on final (from 9 km), raised over 4 s once 12 m clear after take-off (it slides up into the body, `SpacejetFlight::gear_up`), and the aircraft stand on it (ground height + lift).
- Materials `v_*` in `kAfMats` (the paint uses the cars' paint mode -6, chrome -4).
- **Every parked aircraft is flyable (2026-12-01)**. The owner: "jets outside the hangar are white and untextured. and we cannot fly them". Cause: only stands 0..1 (the hangar's) held flyable live flights; the two on the apron were baked into the streamed static model in WORLD space with their glTF base colour (white) - the paint (`jet_livery`, id -9) is laid on in the model's OWN space, so it cannot be put on a baked copy. Now `airfield_flyable_count` = every stand (up to `net::kMaxPlanes` = 4; more stands log a warning and stay empty), the bake of parked aircraft is gone, and each stand's aircraft is a `SpacejetFlight` (pilot.cpp `pilot_keep_planes`): painted, shadowed as parts within 350 m, boarded with the use key (E, as a car) within 7 m, flown with the one flight model (there is one aircraft type), left where it stops, made again on its stand 20 s after a crash, replicated as planes 0..3 (protocol unchanged - `kMaxPlanes` was already 4; a machine on an older build still draws the two apron aircraft baked AND as the other's flights). The gear, chocks and ladder baked under the stands (`make_vehicles.py jet_gear` for the stands; vehicles.mesh 164k -> 126k triangles, their four colliders) are gone too: the flight draws its own gear, and the baked ones stayed behind when it taxied away. Hook: `VIBE_TEST_PILOT=<frame>,<auto>,<plane>` - plane -1 boards the parked aircraft nearest the player; auto 2 taxis it from its stand onto the runway's centre line (toward the end with more runway), lines up and takes off as auto 1 (log `[pilot] test: lined up at x ...`).
- **Looked at** (one still each): the crash tender from its front quarter on the forecourt (on the paving, no grass round it); a refueller close; a runway edge in the home tile. **Not checked**: the tow tractor and the aircraft's gear close up; the cab interiors through the glass; the cargo trucks close (their wheels' orientation is taken from the truck's car.json, not looked at); frame time with 600k triangles of airfield in view (was 340k).

- **One aircraft on the runway at a time** (`airfield_fly`, `others(phases)`): a departure appears (lined up) only while nobody is lined up, rolling, on final, rolling out, taxiing back or turning round; a lined-up aircraft does not start its roll while one is on final or rolling out toward it; an inbound aircraft is cleared onto final only with the runway free - otherwise it extends: back out to the turn-in point 10 km over the sea and round again (logged with `VIBE_LOG_AIRFIELD`: "the runway is not free - extends its approach"). Not seen happen (it needs two of them at once).
- **The road's mouth on the coast road** (the highway's `Junction kMouth`, at x 1534.8, 66.76): the model's road now ends on the terrace at x 1505 (`kPaved[5]`), and its last 18 m (to the junction's own paving, `kJnMouthU` from J) are laid by `airfield_init` 4 cm over the ground as it is drawn (the ground function with its octaves and close relief, as the control house's path) and come down to it over their last 0.8 m - flush with whatever the coast road's height is (the first ramp was made in Blender from a guessed 66.35 and met the road 34 cm low). Car pads every 2 m; no grass there (`kFloors[3]`). Seen once from beside it: no step; the model's asphalt is darker than the highway's.
- **Frame time** (1280 x 720, RTX 4080, from the runway's west end along the field, the whole base in view, an aircraft on its gear): the static mesh pass `w_castle` 1.12 - 1.17 ms with the airfield, 0.33 - 0.35 ms with `VIBE_NO_AIRFIELD=1`, the sum of the passes 9.25 against 5.6 - 5.9 (the rest of that difference is spread over passes the airfield does not draw in - not attributed). So DETAIL BY DISTANCE (`af_draw_dist`): the vehicles and the aircraft's gear (450 m), the parked aircraft (700 m), the fence's mesh and sandbags (320 m), posts and masts (650 m), the rooms' furniture, floors, linings and lights (260 m) are cut into 128 m tiles (a material's part used to span the whole field and was never culled: 72 parts -> 278) and left out beyond their distance (in at it, out 15 % beyond; `hw_gen_` bumped on a change); the paving, the shells, the lamps are always drawn. `VIBE_AIRFIELD_LOD=0`: all always. The measurement after it was spoilt (two other sessions' test games and the owner's game on the GPU at once: sum 74 ms) - NOT measured.

### The aircraft: exhaust and afterburner, wheels and struts, shadows (2026-11-27, night)

The owner: "make a more realistic exhaust in the plane. much nicer flame with afterburn effect. when landing its disabled. when taking off enable. also let the tires rotate realistically. use physics. also make the planes cast and receive shadows when close enough".

- **Engine state** (`airfield.cpp airfield_jet_state`, every aircraft every frame; `SpacejetFlight::thr`, `ab`): the field's own - lined up idle, the take-off roll and the climb-out in afterburner (it fades to dry thrust 150 m up), inbound cruise, final / rollout / taxi idle with the afterburner out (put out in a third of a second once it is on final); the patrol aircraft cruise and light it in a hard pull (over 4.5 g) or a loop. Lit in 0.4 s, out in 2 s.
- **Exhaust** (`airfield_jet_fx`, called from fx.cpp's ribbons in place of the old single afterburner streak): per nozzle (two, from the model's own "VENT" pieces: model x +-0.42, y 0.85, z 6.16) a hot core in the nozzle (dull orange at idle, white-yellow at full power); dry thrust a short faint glow; with the afterburner a plume in eight pieces tapering behind it, blue-violet at the nozzle to orange to dark red, flickering, its length by throttle and afterburner, and five shock diamonds - bright standing rings fading down it. Heat shimmer behind every aircraft within 250 m (`airfield_heat_sources`, read by lens_fx.cpp with the cars'), by thrust; at night an afterburning aircraft is a lamp 3 m behind its tail (`airfield_lamps_near`). Looked at at dusk (engine run-up, `VIBE_AIRFIELD_RUNUP=1`): the bloom of the plume swamped its shape; its brightness was lowered after that look and not looked at again.
- **Wheels and struts** (the field's aircraft; the gear now in parts - `jetgear.mesh` groups `u_` the legs' tops, `lN_` leg N's lower part, `wN_` its wheels; `jetgear.txt` the three axles and wheel radii, written by make_vehicles.py): on the ground a wheel turns at ground speed / radius, reached in a tenth of a second (so a touch-down spins it up from nothing); in the air it runs down (bearing drag; quicker once the gear goes up). Each strut a spring and a damper (k 160, c 15): compressed by the weight on the wheels (nose 7 cm, mains 11 cm), more on the nose under the brakes, the sink speed put into the main struts at touch-down; the body sits down on them and pitches by the difference (`airfield_body_xf`), each lower leg slides up by its compression and the wheels turn about their axles (`airfield_gear_xf`). The nose wheel steers through the turn round. A touch-down puts tyre smoke at the main wheels (`AirfieldState::puffs`, drawn with the exhaust).
- **Shadows** (`airfield_jet_instances`, `airfield_jet_parts`): an aircraft within 350 m of the eye (four at most; not one flashing from a hit or going down) is drawn as MESH PARTS - the model's six primitives and the gear's 23 groups, each made once with a ray-tracing structure in the model's own frame and placed each frame by `CastleMeshGpu::xf` (shared structures, instance transforms only, no rebuild of a structure) - so it is drawn into the G-buffer and the sun's shadow map and traced like any mesh part: it casts and takes shadows; the jets' own pass leaves it out (`as_parts`). The ray-tracing structure's signature takes `airfield_jet_signature()` (a new one every frame while one is near). They go FIRST in `mesh_parts_now`: the structure holds 8192 instances and was full (`VIBE_LOG_TLAS=1`: 8192 of 8192 with some 6000 mesh parts, the rock formations' thousands among them) by the time the airfield's parts came - a jet at the end cast no traced shadow (other parts past the cap still do not: not this round's). Farther than 350 m: the jets' pass as before, no cost. The parked aircraft were mesh parts already. Measured (1280 x 720, an aircraft 35 m off): `uploads_tlas` 0.05 - 0.06 ms (0.05 without), `w_castle` 0.15 ms; the structure is rebuilt every frame while an aircraft is near. `VIBE_NO_JET_SHADOWS=1`: never as parts.
- Hooks: `VIBE_AIRFIELD_RUNUP=1` (the lined-up aircraft holds on its brakes in full afterburner), `VIBE_AIRFIELD_ROLLOUT=<frame>` (an aircraft put on runway 27 just after touch-down at that frame), `VIBE_LOG_TLAS=1` (rt.cpp: instances used). NOTE for test runs: the owner's settings have `aircraft_enabled = 0` - no aircraft at all unless the test's copy of the settings turns it on.
- **Not checked**: the take-off roll itself on screen (the run-up stands for it); the wheels turning and the struts in motion (stills only); the touch-down smoke; the heat shimmer behind an aircraft; night lighting from the plume on the aircraft; a patrol aircraft's afterburner in a pull.

- **The afterburner, second round** (same day): the "ball of light over the aircraft" was not the flame - it was the aircraft's VAPOUR TRAIL: sampled every 40 ms also while the aircraft stood lined up, its growing puffs piled up behind the tail into a white ball, lit by the plume's lamp. No vapour trail now from an aircraft on its wheels or under 50 m/s (props.cpp, the trail sample). The flame itself is now its own kind of ribbon (`fx.cpp` builder `flame`, `fx_ribbon.frag` kind 9: a soft-edged translucent body with a thin bright core, its output capped at 2 so the glare takes only a little of it - the glow beam's x3.2 core had blown it into a blob): per nozzle a narrow cone on the engine's axis (the model's own +z through its matrix, so on the struts it pitches with the body), D = 0.36 m, at most 1.7 D wide, 4 - 7 m by throttle, blue-violet to orange to dark red in 22 pieces with a flicker each, and six shock diamonds 0.85 D apart, fading. The plume's lamp is under it, 1.1 m below the body. Looked at from the side at dusk at 25 m and from behind: a narrow flame from the tail, the diamonds as points, the runway lit under it; no ball.
- **The ray-tracing structure** (rt.cpp, 2026-11-27): it holds `tlas_max_instances_` instances and was full every frame at 8192 - the trees and rocks (up to 7000) took all but 1024, and of some 6000 mesh parts most were left out (no traced shadow, silently). Now: **16384** (`VIBE_TLAS_MAX=<n>` to try another; measured at the airfield, an aircraft near so the structure is built every frame: the `uploads_tlas` pass 0.07 - 0.08 ms at 8192, 0.08 - 0.10 at 16384, 0.08 - 0.11 at 32768 - no measurable difference); **a budget**: the mesh parts are kept room for before the trees and rocks (up to half the structure, re-read when their count moves by 64), then 1024 for the rest; **by priority** when the mesh parts do not all fit: those that look biggest from the camera (bounding radius / distance) first; the aircraft near the eye always first. `VIBE_LOG_TLAS=1` logs every 120 frames the instances per kind: at the airfield 1 static, 7000 trees and rocks, 6040 mesh parts - of which home's castle 147, the highway's objects 54, the rock formations 1841, the airfield 66 (its far detail left out), and some 3900 the cars' parts (`jeep_draw_`, a car is many parts) - all taken at 16384 (at 8192 with the budget: 3081 trees and rocks, 4794 mesh parts by priority). Left for the rock formations' side (rock_formations*.cpp - not changed here): merge each cell's formations into one structure (one instance a cell instead of one a piece) - 1841 instances become a few dozen.

## Rooms: interior surfaces and fittings (2026-11-29)

- **Texture slots 48..52** (`kTexInterior`, `vk_engine.h`; loaded by the `ot` loop in `world_textures.cpp`): painted plaster, suspended-ceiling tiles, leather, painted sheet metal, wood veneer - 2K, tiling, each with a height map, made by `tools/airfield/make_interior_tex.py` (`blender -b --python ...`) into `levels/city/airfield/tex/`. `kTextureCount` is 53: the count is repeated in `cube.frag`, `lsd_capture.frag`, `terrain_raymarch.frag`, `terrain_patch.vert`, `water_grid.vert`, `wm_cache.frag`, `deferred_lighting.frag` (`LP_TEX_COUNT`) and `light_port.cpp`.
- **The airfield's rooms** use them through `kAfMats` (`airfield.cpp`): walls, ceilings, desks, sofas, lockers, consoles. `interior_details()` in `tools/airfield/make_airfield.py` adds door frames with open leaves and exit signs, radiators under the window bands, plants, benches, drinks machines, notice boards, fire extinguishers, bins, a clock, ceiling grilles.
- **The ground under the buildings' floors lies 40 cm down** like the ground under the paving (`airfield.h kPaved` rows 8..10 = `world_map.glsl wm_af_p` - keep in step): a floor is 20 cm over the terrace and the ground's close relief (stones to 17 cm) and its plants came up through it.
- (2026-11-29, later) **Tools in the hands** (`npc_world.cpp carry::kBroom / kRake / kWand`, `Shown::tool`): a broom, a rake - a shaft through both posed hands down to the ground - and a marshaller's two wands along the forearms; chosen by the clip that plays (`wk_sweep_b`, `wk_rake`, `st_signals` on style 11), placed from `animator->model()` after the pose, drawn after the carried things. Spot kinds `sweep` / `rake` / `marshal` / `drill` (styles 9 / 10 / 11 / 8; `npc.cpp spot_manner`, the ground crew's plan; `make_airfield.py nav()`). **The hangar** (`hangar_tech()`): a glossy sealed floor (`a_hfloor`, the car paint's gloss), scanning gantries, floor lights, consoles, avionics racks, a robot arm, a light table, power carts, drones, cable trays. **The service station's ceiling** (`make_gasstation.py services()`): a dark deck (`g_ceiling` on the plaster texture) with ducts, sprinkler lines, a cable tray and conduits under it; its walls and seats and the pavilion's walls use the room textures (48, 50).

## Power station surface finish

The two cooling towers share the shaded concrete material `p_conc_t` across all three mesh levels. The 70 m spotlights light their bases up close. From across the bay the shells stay dark at night, with the red obstruction lights still visible. Check the `power_clear` view at dusk and at night. The separate containment drums keep their own lighting.

The cooling towers and reactor containment buildings use continuous weathering across
the curved shells. The near and middle models generated by `tools/power/make_station.py`
omit the old opaque strips. The rim, structural ribs, pour lines and marks beneath
openings remain. Keep the original random sequence when changing the generator so
unrelated detail, placement and collisions stay put. Use `--output-dir` to compare a
fresh export in a scratch directory with a copy of the package manifest.

`shaders/cube_main_surfaces.glsl` samples the concrete and cladding (slots 63 and 64)
through `nk_detail` in `nuke_finish.glsl`. Subtracting a blurred version of the tile
retains the fine grain and suppresses repeated patches of grime. Scale the contrast
of both colour and normal detail down as the texture footprint grows.
`nk_surface` varies the tone in three dimensions relative to the station. The
surface normal only weights moisture on walls. It does not set the noise coordinates.

## Bus shelters and timber fences

`tools/bus/make_stop.py` exports the kerb, paving and anchor plates as permanent geometry.
Each detachable mesh group has a material and an assembly name separated by `__`.
`engine/stop_damage.h` maps those names to local contact boxes. `bus_place` registers
both served stops and the other stops in road packages. Each stop has a stable block of
32 IDs under `Source::Shelter`. The draw list, player collision, ragdoll proxies and
vehicle obstacles all check the same break state. Events and late joins use PropBreak.

Bullets use the material groups in `assets/bus/stop.mesh`. The shelter pass clips
the shot at the nearest triangle before testing objects farther down its path.
The road pass leaves out the shelter's vehicle boxes and resolves any closer
obstruction before applying damage. The decal stays in the struck part's frame
as it falls. Marks share the moving decal budget and expire after 90 seconds.
The lamp head, ceiling strip and route display lose power individually. The
route case can pull free. Repeated hits within 18 cm on a main post, bench
leg or bin base accumulate damage. Impacts on trim and boards leave the
supports intact. When a corner gives way under fire, the roof load tips
the assembly outward about its lower edge to clear the canopy. While
debris moves, the physics simulation includes the raised paving, bench
and bin. These use the same temporary collision shapes as ragdolls.
The session keeps support damage locally and replicates
power loss and falls. A loose shelter part uses the same collision layer as
a ragdoll. The mesh sweep supplies a single bounded impulse, so a tracer
can't launch it. Use `VIBE_LOG_BREAK=1` for part, local hit and material.

The five toughened panes share the glass fragment budget and shatter sound. Losing a
corner releases its attached glazing. Two failed corners release the remaining frame
and canopy. A bench, bin, timetable or lamp can come loose independently. The larger
parts use gravity, angular velocity and continuous collision detection. Pieces share
a temporary terrain patch when their paths fit inside it.

The 484 Shoreside garden panels use three sections of five pickets per span. The rails
split at the board seams and the end sections keep the posts. Losing both ends releases
the centre. The standing layout still supplies the navigation bake. The simulation
removes the individual walking and physics boxes as each section breaks.

Run `--tests=break,physics` for assembly names, pane bounds, support failure, car clearance,
rotated walking and ragdoll collisions, and a released roof settling under gravity.

## Distance and physics work

Use distance to the player in three dimensions for simulation. A visible object can still be outside interaction range. Keep motion continuous on the way back in and leave the 120 Hz physics clock intact for nearby contacts.

- [Gannet Rock and Shoreside](../../src/engine/gannet_boats.h) start full physics inside 150 m and release bodies beyond 200 m. The closer of the dock and the container berth determines distance. The host includes fresh remote players. In the middle range each hull follows one water sample at 6 Hz, filtered between samples. Rope endpoints follow the hull, with an approximate sag. Wave motion fades from 380 to 530 m. The renderer returns to the authored transforms past 620 m and resumes within 540 m.
- [Speedboats](../../src/engine/speedboat.h) at their moorings wake within 140 m and release beyond 200 m. Slow moored boats beyond 65 m sample water and bottom at 15 Hz. Boats under way and remote replicas retain the previous 420/480 m range. The local driver always has full physics.
- [Traffic](../../src/npc/car_ride.h) follows each wheel every frame inside 130 m. Up to 220 m it reuses road heights relative to the moving lane for up to 50 ms, then up to 100 ms out to 320 m. Movement of a metre, a turn, an elevation change, flight or a new vehicle assignment forces fresh samples. [Vehicle placement](../../src/engine/vk_engine/jeep.cpp) still advances springs and shows motion every frame. In solo play, the last parked car sheds its surrounding collision models after it sleeps beyond 225 m. Returning within 175 m or waking the car restores them. Live collision pairs and pending impacts remain protected.
- [Static streaming](../../src/engine/static_cells.h) drops a body's request only when the player's urgent and prefetch circles both contain the corresponding circles of the body. The keep band has identical padding. A fast projectile or distant body still requests its own support.

## Physics streaming cost

On 2026-12-19 the physics step stopped walking the full static and rock catalogues.
`PhysicsWorld::static_stream` gathers the player, awake bodies, sleeping props and sleeping
ragdoll roots before the step. It reuses the previous grid for identical positions and radii.
When something moves, `static_cells::needs` refreshes distances and reports changes to the
strongest request for each 128 m cell. Only changes to that footprint, edited geometry,
worker completions, newly available mesh pieces, expiry or a freed body slot require another
pass over the local keys. Keep the synchronous urgent path for new and fast bodies.

Each group records its own keys. Replacing a group preserves equal lists and invalidates
changed cells with a unique revision, including when a key is erased and reused. The worker
queue drops obsolete requests. A result can install only while its revision is outstanding
and the cell is still within reach. A cell emptied by an edit loses its body immediately.

The two resident sets track only installed bodies. Leaving the 64 m keep band starts a
10 second grace period. Re-entry cancels it. At the body limit the streamer can reclaim
cells outside all keep bands early. If every slot is still needed, it waits for space or a
change in demand before retrying. The 2,048 body limit and simulation rate are unchanged.

Run `--tests=static_cells` for correctness and `--tests=static_scaling` for timings.
The benchmark holds 25 live cells while increasing the remote catalogue from 256 to 32,768
total cells. On the development PC the moving request went from 4.70–490.90 µs per call
before this change to 0.53–0.55 µs after it (medians). A 96 m jump changing the footprint
on every call took 1.05–1.10 µs. These timings exclude shape construction and warm-up.

## Static colliders by cell (2026-12-01)

`src/engine/static_cells.h` (the arithmetic, tests in `tests/test_static_cells.cpp`), `PhysicsWorld::static_set_group /
static_remove_at / static_stream` (`physics_world.cpp`, "THE STATIC WORLD BY CELL"), `VulkanEngine::phys_stream_tick` (world.cpp,
called in the frame before `jeep_tick`).
- Every solid box of the world that Jolt has (the level's brushes, the castle's towers, buildings, the stone bridge's and the
  highway bridges' / flyovers' decks and parapets, the trunks, a loaded site) is handed over in **groups** (`kStaticWorld`,
  `kStaticVegetation`, `kStaticSite`) and kept in **128 m cells**. A cell is **one static body** (a compound of all its boxes,
  with its own bounding-volume tree) only while something needs it; out of reach it is destroyed. Was: a body per box for the
  level and its buildings (~900) plus every trunk / bridge cell for good (257) - 1160 of Jolt's 2048 bodies at start-up, and the
  flyovers overran them (commit 78e5e17).
- **Who needs it**: the player (512 m: a bolt is aimed 400 m; the cells within 64 m + 0.25 s of his speed are there at once) and
  every body of the physics world that moves - crates, bolts, sparks, ragdolls, the car, the cage car's body - which
  `static_stream` finds itself (`want` 24 m + 1 s of its speed, `urgent` 6 m + 0.1 s; the speed capped at 400 m/s - a
  kinematic car put somewhere new reported km/s for a step, asked for the whole world and took 90 ms).
- Measured once (VIBE_LOG_PHYS, test position held, no car driven, no shots): interchange (1480, 1600) - bodies 1390 -> 150,
  static shapes 5.7 -> 0.4 MB, 10 of 266 cells live, step avg 0.06-0.18 ms old / 0.10-0.30 new (noise level, nothing moving),
  longest stream call 0.6 ms; stone bridge (48, 302) - bodies 1466 -> 286, 7.0 -> 4.0 MB, 70 cells live, step 0.14-0.27 old /
  0.14-0.15 new, longest stream call 1.0 ms. Start-up: no static body is made before the first frame. A cell is freed only beyond `want` + 64 m.
- **Where it is built**: a worker thread, nearest first; a cell needed now (`urgent`) that the worker has not delivered is built
  on the spot. A changed cell (a group replaced: the forest re-planted, a site loaded) keeps its old body until the new one is in.
  Removals that must be seen at once (a tree blown down: `static_remove_at`; a pane broken: `remove_static_box`) rebuild a live
  cell at once.
- **A cell's body belongs to its cell, nobody else removes it (2026-12-07, the crash flying up fast on the test PC).** A cell
  holding one box is a bare box body at that box's centre, and `remove_static_box` took it as if it were a box of its own: the
  cell kept the dead BodyID, and when the cell was freed or rebuilt it destroyed that id - by then the slot of the box added
  in its place (`roadside_break.cpp track_seat` moves the race track's things that way). Jolt reuses the last freed slot first
  and its `DestroyBody` does not check the sequence number, so a body still in the broadphase was freed and the next step's
  tree rebuild read the freed slot on a physics worker (`QuadTree::BuildTree`, read of 0x5EB). Now bodies made by
  `add_static_box(es)` carry the user data `kLooseStaticBox` and `remove_static_box` removes only those; a box in a cell is
  taken out of the cell's list and the cell rebuilt by its owner. Test `tests/test_static_remove.cpp` ([static_cells]).
  Rule: a BodyID is destroyed only by the code that keeps it.
- **A crash stack without the PDB (2026-12-07).** `crash_handler.cpp` prints each frame as `vibe.exe+0x<offset>` (and the exe's
  link stamp + image size at start-up); the nearest export's name it printed before ("ffxGetCommandListVK +0x...") is worthless.
  To resolve one from another PC: build the same commit (a clean worktree builds the same code layout - compare the section
  sizes with `dumpbin /headers`), then `dumpbin /pdata` finds the function holding each offset and `dumpbin /disasm
  /linenumbers /range:<0x140000000+offset>` names it with the PDB.
- **A hang's stacks (2026-12-09).** `VIBE_HANG_DUMP=<s>`: a run still going after `<s>` seconds logs every thread's stack
  (`crash_handler.cpp dump_all_threads`) and ends with exit code 7. It found the intermittent start-up hang ("GPU idle
  while the texture cache writes", 1 start in ~15): a test window that came up minimised waited for ever in
  `recreate_swapchain` (`apply_render_scale` in `init`, a saved render scale or HDR setting) - its test-run rule read
  `opts_`, which `run()` only sets after `init()`. It also asks `Window::player_launch` now (known from main).
- Static never tests static (layers: `ObjectVsBPFilterImpl`, NON_MOVING only against the MOVING broadphase layer - so it was
  before). Rays (bolts, sound, glass, blood), the car's wheels and the cage car's queries go through Jolt's broadphase, which
  holds the live cells: nothing else to ask.
- **The rock formations** are in the same cells (`static_set_meshes`, handed the whole placement list by `rock_formations_gpu.cpp`
  whenever it changes; only cells whose list changed are rebuilt): a cell's rocks are a second body of that cell (the rock's
  friction 0.8), sub-shapes the shared piece meshes turned and scaled. A piece whose mesh is still being built is added when it
  is there. Was a body per formation within reach of the player.
- The stream runs once a frame (`phys_stream_tick`) and again before every physics step with the same places (a car teleported, a
  bolt fired since: its cells are there before the step). A cell is let go only 10 s after nothing needed it (a parked car that
  woke and slept made its cell come and go). Boxes thinner than 1 mm are left out, as Jolt's box settings refuse them.
- Not in cells: the home tile's heightfield, the car's ground patch and obstacle set (jeep.cpp `jeep_feed_world`: still a copy of
  `world_.aabbs` within 70 m, one compound, friction 0.03, wheels do not stand on it - kept as it was), the voxel tower, corpse props.
- Checked 2026-12-01 (`VIBE_LOG_PHYS` prints the car twice a second: wheels' contact, height over `car_ground`; `VIBE_LOG_BOLT` a
  line per bolt the physics stops): the commuters' ramp R4 (a flyover, line 2) driven from its start up onto the deck at 71 m -
  four wheels down, 0.00 - 0.08 m over `car_ground` all the way (the run ended at point 90 of 356); R1's first 300 m the same;
  bolts at the stone bridge's deck and the castle's keep all stopped by the physics on the aim ray.
- **The stone bridge's deck had no physics at all** (level.cpp `append_stone_bridge`: the walker gets a smooth floor from
  `stone_bridge_deck_height`, Jolt only the parapets' columns and the abutments' tops 0.45 m under the road). A car stood on the
  abutments and fell into the river over the first arch at (64, 317) - with the old layout too. Now world.cpp hands the deck to the
  cells as triangles (`static_set_triangles`, 296 of them from the same height function, 0.5 m apart, 8 cm wider than the road
  each side). Checked: the car driven over from the east end stays on all four wheels at 39.5 m (21 m over the river bed) end to
  end and drives off the west end onto the lane.
- `VIBE_LOG_PHYS=1`: every 2 s `[phys] bodies ... static shapes ... step avg/max` and `[phys] static cells L of T live ... longest
  stream call`; `[phys] vehicle obstacles: N boxes in X ms` per rebuild. (`VIBE_STATIC_BODIES_OLD`, the old way - a body per box, no bridge decks - was taken out 2026-12-05.)

## The hospital and the ambulances (2026-12-01)

- **The hospital** (`tools/hospital/make_hospital.py` -> `assets/hospital/hospital.mesh|.col`, 124 k triangles; placed in
  `rocket.cpp` after the tower, the same way): a ward block of seven floors (bays of 2.7 m = half a room of
  `interior_window.glsl`, so its windows use the tower's material `g_t_window`, -7: uv = room x 0.5 a bay, floor), a helipad on
  its roof (deck on posts, circle, H, edge lights, safety shelf, stair, windsock), the emergency wing with a drive-through
  AMBULANCE BAY under a canopy (lit EMERGENCY sign), the ambulance station (ten bays), a car park, a sign pylon. Its plot
  `kHospitalRect` (terrain.h) lies north of the tower's and touches it; the tower's terrace runs on over both (`wm::tower` /
  `wm_tower` take the nearer of the two rectangles - keep in step), the tower's forest cut too. Its road: `highway.cpp`
  `build_south_highway`, "the hospital's road" - a side road like the tower's from the south highway's nearest point to the
  gate in the middle of the plot's east edge (s from 65000). `cluster_draw.cpp` keeps its parts out of the clusters as the
  tower's. `VIBE_NO_HOSPITAL=1`: no hospital, no road, no ambulances.
- **The medics' ways** are lines of `hospital.col` (`bay x y z yaw` x 10, `out`, `in`, `stop x y z yaw`, `apron`, `door`; read
  by `medic_hospital_line`).
- **The paving is solid** (2026-12-01, the owner: "in the parking lot of the hospital I am walking inside the concrete"). The
  plots lie at `kTowerGround` (66 - 0.45 = 65.55), the drawn slabs reach from -0.7 to +0.06 (asphalt) / +0.08 (the station's
  floor) / +0.16 (the hospital's pavers) / +0.20 (the tower's plaza). Cars, people and ragdolls stood on the `pad` lines
  (`car_ground` / `people_ground`), but the player and the physics world stand only on the terrain and the colliders, and
  the slabs had none: the player walked 51 - 65 cm under the drawn top. Now `rocket.cpp paved_colliders` makes every level
  pad of `tower.col` / `hospital.col` a box from -0.7 to its top as well (tiles of at most 32 m, for the physics cells), in
  `world_.aabbs`; the car's obstacle set leaves such floors out as before. The hospital's walks round the ward block and beside
  the ambulance station had no pads at all: `make_hospital.py` writes them now (five lines, added to `hospital.col` by hand -
  the mesh is unchanged). Measured (`VIBE_LOG_FEET`): the player's feet 66.060 on the car park's 66.060; the road at the gate
  66.054 against the slab's 66.060. The same for every other loader of `pad` lines: the service station (forecourt 6 - 10 cm,
  feet now 41.885 on 41.885), the officers' houses' drives (10 - 35 cm, now 0), the airfield (its paving on the 0.4 m dip,
  `airfield.h kDip`: 44 cm, now 0 - into `A.cols`, the airfield's streamed colliders), the castle car park's gate apron (48 cm;
  a box at T - 0.06 as its slab's). The tower's lobby floor (+0.22 on the plaza's +0.20) is a pad of its own now
  (`make_tower.py`, added to `tower.col` by hand). The launch site's slab already had its box. The SLOPING pads (the
  station's ramp to the road, a house's drive end, the airfield's road and its end strips: 15 - 44 cm over the land) cannot be
  boxes: for the physics they are triangles in the static cells (`world.cpp phys_stream_tick`, group
  `PhysicsWorld::kStaticPaving`, pieces of at most 8 m, sent again whenever `drive_pads_` changes - the airfield's come later),
  for the player a floor as the stone bridge's deck (`internal.h sloped_pad_top`, in `game_loop.cpp ground_at` and
  `anim_ground_height`). Checked: `VIBE_FEET_PADS` - every pad of the world within 2 cm of what the player stands on or
  under something higher drawn there (a kerb, the land where a ramp meets it), except the castle car park's +0.06 (its slab's
  box is 6 cm under on purpose); the jeep (`VIBE_TEST_JEEP_AT=1660,550,1.5708 VIBE_TEST_JEEP=0.4 VIBE_LOG_PHYS=1`) drives
  from the coast road up the station's ramp at 6.5 m/s, four wheels down, within 4 cm of `car_ground`.
  Hooks: `VIBE_LOG_FEET=1` (game_loop_test.cpp: every 60 frames the player's feet against the terrain, the pad's top, the
  highest collider's top, `people_ground`, `car_ground`; `VIBE_FEET_AT="x,z;x,z"`: the same once at those points;
  `VIBE_FEET_PADS=1`: once, every pad of the world - how far its top lies over what the player stands on, worst of 5 points).
- **The service** (`npc/medic.h|.cpp`, vibe_core, no renderer / physics / network; fixed 0.1 s steps): ten ambulances
  ready in their bays; `report(pos, Dead|Wounded)` makes a case, the dispatcher gives it to the nearest free ambulance (one in
  its bay, or one driving home empty, which turns round). The ambulance plans its whole drive at once (bay -> apron -> gate ->
  the road graph -> the road point nearest the body, pulled over 1.6 m; 8 m further on for each ambulance already standing there) - smoothed, with the speed planned along it (bends at
  3.2 m/s2 sideways, braking 4.5 m/s2 back from every slower point; 22 m/s with the siren, 15 home, 6 on the plot) - and
  drives it with siren and lights; two paramedics carry a stretcher from the back doors to the body (walking 1.55 m/s, to
  somebody wounded running), load it (9 s; the case is closed: `take_done` - the game removes the body) or treat him (14 s),
  carry it back, stow it, drive home without the siren to the stop under the canopy, carry the stretcher in through the
  doors, come out, drive on to the apron and back into the bay. Replication: `serialize` (~650 bytes: phases, places, crew,
  stretchers, the last closed cases) / `apply` + blending, like `npc::World`. Tests: `tests/test_medic.cpp`.
- **Drawn between steps** (2026-12-01, "ambulances and lorries move in steps while the game runs smoothly"): `Medic::units`
  and `Quarry::units` gave the last 0.1 s step's state as is on the host / alone (only a replica blended), so the
  ambulances and the tipper lorries - and the steering, lean and dip `npc_cars_place` works out from their per-frame
  moves - went in 10 Hz steps. Now each step keeps the units before it (`before`) and `units` blends from them to the
  last by `acc / kDt` (place, yaw, speed; crew and stretchers; load and tip), as `npc::World::views` does for the
  traffic and the commuters; ground fitting stays per frame in `npc_cars_place`. `npc::World::views`' "jumped, no
  blend" limit is no longer a flat 8 m but grows with the car's speed and the gap (a replica's quarter-second gap at
  47 m/s is 12 m). Hook: `VIBE_LOG_NPC_SMOOTH=1` (npc_world.cpp: per shown driving NPC car, the drawn speed's mean,
  spread std/mean, least and most over 120 frames).
- **The road graph** (`npc/road_graph.h|.cpp`): every highway line (the course closed, the castle lane, the south highway, the
  ramps, the side roads) as nodes ~8 m apart, joined where a line's open end lies within 25 m of another (160 m when nothing is
  nearer); Dijkstra; (2026-12-26: over the STEPS from node to node, so that turning back on the road can cost 1500 m extra - by nodes alone the
  shortest way onto a ramp was past its mouth and round on the spot; a line that comes in BESIDE a road, a ramp, joins it by an
  S and not by a corner 3 to 6 m to its side; a side road drawn to the middle of the road it meets is cut back to that road's
  edge; test `[roadgraph]`: no way over the home roads steps sideways) `lane_points` puts a route on the right-hand lane (1.9 m on the highways, 1.4 on the side roads, the middle
  of a ramp or the one-lane castle lane). Ramps are ONE-WAY (2026-12-01; `medic_world.cpp` / `quarry.cpp` give them in their
  driving order from `highway::ramp_line`, R4 and R3 reversed): no route takes one against the traffic. For
  anything else that must drive somewhere by road.
- **Routes stay on the asphalt** (2026-12-01, the owner: "ambulances coming from the skyscraper go through the terrain at
  the intersection"). Causes: (1) every open line end was joined to the nearest NODE of any other line within 25 m, else
  160 m - so the tower's and the hospital's side roads' far ends, at their car parks' gates, were joined across the land to
  the highway 70 m east, a shortcut Dijkstra took; (2) a T was a square corner between nodes up to 4 m along the highway,
  and the drives' smoothing (`make_drive`, three passes of a +-7.5 m mean) cut it over the verge. Now (`road_graph.cpp`):
  an end joins only a road it TOUCHES (within the two asphalt half widths + 1.5 m of the other's centre line, `LineIn::half_w`
  = 5.5 x the line's width, and within 3.5 m in height); there it gets a TURN for each way along the other road that is not
  a U-turn - a curve every ~3 m along a quadratic Bezier from the end, cornered at the end's foot on the other's centre line,
  to a node put on it 10 m (a square T) .. 30 m (a merge) from the foot; the lane offset goes over along it. An end at the
  other's end is joined straight; an end that touches nothing stays open. A one-way line only gets the turns its way allows.
  `make_drive` (medic, quarry) smooths with +-2.5 m now. The commuters' pure-pursuit look-ahead (`commute.cpp step_drive`)
  is cut so the path turns no more than ~17 degrees up to the target. Check: `RoadGraph::off_road` (every edge sampled
  every metre against every line's asphalt; logged at start with each end's join under `VIBE_LOG_MEDIC` /
  `VIBE_LOG_ROADFIT`); test `tests/test_medic.cpp` "every edge lies on a road". Hook `VIBE_LOG_ROADFIT=1`
  (`medic_world.cpp road_fit_log`): every NPC car passing within 45 m of the tower's or hospital's T - how far its middle
  comes beyond the asphalt (`highway::nearest`), worst per pass. `highway::hospital_road_line()` is new.
  Route log: `RoadGraph::routes / no_routes / backwards_steps` (every 2 s under `VIBE_LOG_MEDIC` / `VIBE_LOG_QUARRY`), and a
  warning `[medic] / [quarry] no legal route from .. to ..` whenever a drive finds no legal way. NOTHING THEN DRIVES ACROSS
  THE LAND (`RoadGraph::route_toward`: the way to the reachable road point nearest the goal instead): an ambulance with no
  legal way to a case hands it to the next free one (the dispatcher tries them nearest first; none: the case is given up);
  an ambulance or a lorry with no legal way home / to its drop drives to that nearest point and stands there (`stranded`)
  until no player sees it (`VehicleSpace::seen`, 350 m), then is put back in its bay / comes in again at the yard, empty.
  Test: `test_medic.cpp` "a goal with no legal way".
- **In the game** (`vk_engine/people/medic_world.cpp`, state `vk_engine/state/medic.h`): every body that falls (`corpse_spawn`:
  players, NPC people, soldiers) is reported (`medic_corpse_fell`; `Corpse::medic_case`); a body with an open case is not
  cleared after 25 s (`medic_keeps_corpse`, at most 15 min; on a client 10 min); the bodies' places follow the ragdoll. The
  ambulances are NPC cars of the kind `kAmbulance` (`npc/car_kinds.h`, share 0; `tools/ambulance/make_ambulance.py` = the van
  with a livery, beacons, AMBULANCE lettering; a pool of ten models, never lent to other cars), style `kCarAmbulance` (npc.h);
  their views follow the NPC world's from `npc::kMaxViews` on (car k at first + 3k, its crew + 1, + 2; padded with hidden
  nobodies), so the car pool, the people's bodies and the light bars (`police_place`: 2 + 10 bars, an ambulance's both blue) treat
  them as NPCs; the siren sounds while one drives out (`siren_audio_tick`, every view now). The stretchers: three parts each in
  `jeep_draw_` (frame, mattress, a body under a sheet when loaded). The traffic keeps clear of them (`medic_obstacles`).
  Multiplayer: protocol 19, `kMsgMedic` four times a second from the host; a client removes the body nearest a closed case.
- **Wounded** (2026-12-01, later): a person of the NPC world hit in an arm or a leg (the ragdoll part nearest the hit is a
  limb, `kParts` 3 .. 10) is only WOUNDED: he falls as before (the NPC world lets him go as it does the dead: `kill`) and lies
  hurt, his case is `Wounded` - the paramedics run to him, treat him 14 s, take him on the stretcher and drive back WITH the
  siren at full speed. Players and soldiers always die. `VIBE_MEDIC_WOUND_ALL=1`: every NPC who falls is only wounded.
- **Facade depth**: windows 42 cm deep in the wall with a bronze surround, deep aluminium fins on the east and west faces,
  balconies (slab, glass balustrade, rail) on the south and north faces, a stone plinth, two brick stair cores on the north
  face, cooling towers, a louvred plant screen and a mast on the roof, solar panels on the wing, the canopy's beams, capitals,
  rooflight, gutter and downpipes (`detail()`).
- **Nobody but a soldier holds a rifle** (2026-12-01, "the medical personnel running towards the dead have guns"): `npc_pose`
  armed whoever ran (`Pose::Run`) - meant for the soldiers on their run, it also armed a paramedic running to somebody wounded
  and a commuter running away scared. Now the rifle goes with the dress: running and `Dress::Soldier`. The paramedics carry a
  defibrillator case and a medical bag (`Item::Toolbox`, `Item::Bag`).
- **Uniforms**: the paramedics are `npc::Dress::Medic` (npc.h): `people_look` gives a high-vis yellow-green jacket and dark green
  trousers and sets the look's row 3 a to -1, which `shaders/people.glsl people_medic_bands` reads: two silver reflective
  bands round the jacket, two round the legs, at fixed heights in the body's own space.
- **Not done / not checked**: a wounded person lies still as the dead do (no hurt clip, no sitting up); the paramedics do not avoid things and walk straight; the ambulance
  does not avoid the traffic (the traffic avoids it); seen in two stills only.
- Hooks: `VIBE_LOG_MEDIC=1`, `VIBE_TEST_MEDIC=<frame>[,<0 dead|1 wounded>[,<m ahead>]]`, `VIBE_MEDIC_CAM=1|hold|walk` (the eye by the work - walk: by the stretcher being carried to it -  when the paramedics reach a body), `VIBE_NO_MEDIC=1`, speed `VIBE_NPC_FAST`. A body: `VIBE_TEST_RAGDOLL=<frame>` (the player's own).

## The sandstone quarry and its lorries (2026-12-01)

The owner: "The sandstone area - can you make it a lorry site / mining site." The white sandstone country west of the
castle (round (-460, 420)) now has a working open-pit quarry.
- **The ground** (`src/engine/quarry.h` `quarry::ground`, GLSL twin `shaders/quarry_region.glsl` `qr_ground` - KEEP IN
  STEP; in `terrain.cpp wm::height` after the airfield, `world_map.glsl wm_height`, `terrain_rm_noise_road.glsl rm_world_h`;
  cut into the home tile's bake and baseline in `world.cpp` as the airfield's terrace): a hillside pit, floor x -590..-480,
  z 400..470 at kF = 92 m; seven benches round it (a 6 m face over 2 m, a 7 m ledge), then a 3:1 cut back to the land -
  the natural ground cuts them off where it is lower, so the pit is open to the north-east; filled up to the floor's level
  round the floor where the land is lower; an in-pit ramp along the south wall (12 m up over 90 m, on fill with a 1.4:1
  bank); the works yard x -475..-340, z 355..420 level at kF (30 m blend). Material: `getMaterial` gives the floor, yard
  and ramp (`qr_haul`) compacted pale dust with wheel tracks; cut faces (`qr_fresh`) lose the varnish and get the drill
  holes' half-barrels every 0.75 m (`qr_face_key`, called at the end of `sand_strata_key`). Nothing else stands in the pit
  and yard (`quarry::clear_of`: rock formations, cliff walls, sandstone boulders - `rock_formations_gpu.cpp keep_out`;
  trees, bushes - `world_props.cpp`); the rim keeps its boulders. The ground stays with `VIBE_NO_QUARRY`.
- **The haul road rerouted, a DIRT road (2026-12-01, later the same day; replaces the bullet below where they differ)**: no T on the castle lane and no bridge - out of the gate eastward, 50 m on a right turn (south), through the hills to a T on the course's southern stretch at (-305, 1914), 1670 m. Least-cost plan as before (water and the yard / pit dear), its height the mean of the land's lower and upper 10 % envelopes (cuts through crests, fill across hollows; steepest 10.9 %). Its width class is `highway::kDirtK` (0.47, 5.2 m): `terrain_rm_main_ground.glsl hw_dirt` knows the class and lays NO asphalt or paint (`hw_pave` 0) - gravel and earth from edge to edge, two dark wheel tracks 1.9 m apart (`terrain_rm_main_light.glsl`). The lorries' second drop is no longer the tower's side road (they queued in front of the houses) but a point 55 % round the course. Looked at once from the air at both ends. Not checked: driving it, the lorries' whole loop on it, guard rails at the T, winter.
- **The haul road** (`highway.cpp build_quarry_road`, `highway::quarry_road_line()`): a road line of two narrow lanes
  (6 m) from a T on the castle lane (its point nearest the quarry, at ~(173, 368), on the river's west side - no bridge) up
  to the yard's gate (-340, 390) at kF; planned as the south highway (least-cost stations, 10 % cones on the fixed ends).
  576 m, steepest 10.4 %. In the road graph by itself (every line is). `VIBE_NO_QUARRY_ROAD=1`: none. Not in the
  commuters' lane graph (they do not go there).
- **The works** (`tools/quarry/make_quarry.py` -> `assets/quarry/quarry.mesh|.col|.nav`, 54 k triangles, 3 s): jaw
  crusher with hopper, walkways, flywheels, motor; control cabin; three-deck screen tower; conveyors (truss, idlers, belt
  with sand, walkway, trestles - none in the lorries' lanes); three cone stockpiles on radial stackers; site office of
  stacked portacabins with a stair, a container store, a sign; weighbridge with its office and traffic lights; bunded
  diesel tank; seven floodlight masts; a 40 t tracked excavator at the south-west face, a rigid haul truck under it, two
  wheel loaders; cut blocks on pallets; spoil heaps and raw blocks on the floor. Materials `q_*` in `levels/city/code/quarry.cpp`
  `kQMats` (existing slots only). Streamed as the airfield (`quarry_poll`: in within 1.6 km, out beyond 2.1 km);
  colliders while in; the floodlights (and the cabins' lamps) join the lamp list at night (`quarry_lamps_near`,
  descriptors.cpp); roofs in `shelters_`.
- **The lorries** (`npc/quarry.h|.cpp`, vibe_core, no renderer / network; 0.1 s steps): 10 tippers (`VIBE_QUARRY_LORRIES`)
  run a loop - in by road, along the yard's in-lane (z 388), round its west end, to the loading bay (-445, 400) queueing
  behind each other (a lorry keeps 9.5 m behind any lorry ahead on its line), four buckets in 44 s (`Unit::load`), over the
  weighbridge (8 s stop), out by road to a drop (the far end of the south highway; the tower's side road), pulled over,
  tipped (22 s: `Unit::tip`, the load out), back. Every drive planned up front on the road graph between the yard's ways,
  speeds planned along it (medic's way). Some begin in the yard (one loading, two queued, one on the weighbridge), the rest
  spread along their drives. Shown as NPC cars of the new kind `kTipper` (`npc/car_kinds.h`, `car_look` now % 23;
  `tools/tipper/make_tipper.py` = the truck's cab and chassis with a steel tipper body; a pool of 10 never lent to others;
  orange); its engine sound is the bus's straight six (`assets/sounds/engines/tipper.txt`, `assets/engine_sim/tipper.mr`).
  The load: one drawn part a lorry (`quarry_place_loads`, a sand heap on the lent model's body, pressed flat as it goes).
  Network: host-authoritative, `kMsgQuarry` four times a second, **protocol 21**. The traffic keeps clear of them
  (`quarry_obstacles`).
- **Workers**: `quarry.nav` is an NPC added site with `dress worker` - everybody there is `npc::Dress::Worker`
  (`player_body.cpp people_look`: high-vis orange jacket with the reflective bands, dark trousers, the helmet as a white or
  yellow hard hat - `people.glsl` colours region 8 from L2 when L3.a = -2).
- **Sound and dust**: the crusher is a world sound (`WorldSound::stream_start`, synthesised `CrusherSynth` in quarry.cpp,
  within 600 m). Dust (GPU particles) off the lorries' wheels on the yard / pit ground, where the bucket pours, where a
  load is tipped, at the crusher and the screen.
- Hooks: `VIBE_NO_QUARRY=1`, `VIBE_LOG_QUARRY=1` (streaming; every 5 s every lorry), `VIBE_QUARRY_LORRIES=<n>`,
  `VIBE_NO_QUARRY_ROAD=1`, `VIBE_QUARRY_TEST_TIP=1` (the only drop on the castle lane's verge 300 m from the T, lorry 4
  put 45 m short of it), `VIBE_QUARRY_CAM=tip` (the eye put beside a lorry in mid-pour, the lorries then stand still).
- **Polish round (same day)**: the working ground's colour is `qr_grit` (quarry_region.glsl: buff grit at three scales,
  two darker compacted wheel paths along each lane and along the floor's way to the face, damp patches, oil stains round
  the plant, the loader's bay, the fuel tank and the weighbridge), laid by `getMaterial` and again in the light pass over
  the scan's tint (which had brightened it toward white). The stockpiles are heaps, not cones (`make_quarry.py
  stockpile`: angle harmonics and a ripple down the slope, a flared toe, a rounded crown, bucket bites on the loading side,
  spilled lumps at the foot; the concrete scan's grain in sand colours). THE TIPPER TIPS: `make_tipper.py` splits the
  body off `body.mesh` into `tipbody.mesh` and `tailgate.mesh`; `quarry_place_loads` draws them for every lorry with a
  lent model and every players' tipper - the body turned 52 degrees about its rear pivot, the tailgate hanging plumb from
  its top hinge and swinging out 32 degrees as the load pushes, the ram (barrel and rod) from the chassis to the body's
  front, the heap pressed flat and sliding back; grit (Debris particles) pours off the tail with dust; a heap is left at
  the drop (a ring of 16). After tipping a THREE-POINT TURN (forward on left lock 65 degrees, back on right lock 75,
  forward 40, a second's pause at each leg's end; `Drive::reverse`). ONE-LANE ROADS (the castle lane): the lorries keep
  1.5 m right of its middle (its shoulder), and where two meet head on within 90 m the empty one (else the higher
  number) stops where it is until the other is past, which goes by at 2.5 m/s (`npc/quarry.cpp meet_limit`,
  `QuarrySite::narrow`; the log says "WAITING"). No marked passing bays are built into the road.

## The launch site's ground equipment, the apron's rim, brushed metal (2026-12-03)

The owner: "make the fuel tanks reflective material ... some kind of real texture", "improve the piping and other stuff that is on the launchpad. make also the edge of the concrete slab nicer", "make various metal surfaces in kitchens on fuel station of brushed material".

- **Where it is made**: `tools/rocket/pad_kit.py` (new; `make_rocket.py` exec()s it and calls `build_pad_kit()`) -> `assets/rocket/site.mesh` and `assets/rocket/site.col` (new: the equipment's colliders, read by `place_launch_site`; the hand-typed tank and pump-house boxes are gone from `rocket.cpp`). `blender -b --python tools/rocket/make_rocket.py`. Its places are tied to `levels/city/places/launch_site/site.nav`: nothing lower than 2.6 m crosses a way of the crew, the deflector's walls end inside the 14 m ring round the mount.
- **Zones and fine detail**: a group in `site.mesh` is a material or `<zone>.<material>` (`rocket.cpp dress`). Each zone is a mesh part of its own: its own box, its own LOD levels, the contribution cull. A zone named `d<metres>_<name>` is FINE DETAIL (`LevelMesh::show_m`, `CastleMeshGpu::show_m`): bolts, nameplates and their lettering, gauges (70 m), the channel's gratings (110 m), jacket bands and clamp rams (140 m), ladders, cages, handrails, the lightning wire (240 - 260 m) are not drawn beyond that distance from their box (`part_lod.h part_far_cut`, the one rule of both draw paths; test `[mesh_lod][show]`). Unlike the station's detail layer the file is not streamed: the site is home's content and is in memory from the start (117 000 triangles, 256 parts; fine detail is 62 000 of them). Fine-detail parts stay in the ray-traced scene when they are not drawn.
- **The tank farm** (south-west corner): four upright cryogenic vessels (LOX-101 / 102, LNG-201 / 202: a skirt on a base ring with 20 anchor bolts on chairs, closing bands, a manway with a davit, a level column and its dial, a fill line with a flange, an actuated valve and a frosted stub that dives into a covered trench, a vent stack and two relief valves on the head, an earthing strap, a nameplate, a four-colour hazard diamond, stencilled letters), a walkway along their heads with a caged ladder, two lying liquid-nitrogen vessels on saddles (manway platform, ladder, relief valves, withdrawal line up to the rack), a sphere of nitrogen gas on six braced legs, the pump house with door, louvres and sign, chequer-plate trench covers from every vessel to the rack, two lightning masts with a catenary wire over the farm.
- **Their material** (`shaders/metal_finish.glsl`, texture index -24 `tank_clad`, -25 `tank_white`): no texture file - the jacket's sheets (2.4 m courses, 3 m sheets, staggered), the lapped seams, each sheet a little out of flat (what breaks the mirror image the way thin cladding does), the mill's lines round the shell, run-off under the seams, dust at the foot are worked out in the shader from the uv in metres, so they are sharp at any distance and cost no memory. The jacket is a metal (F0 0.74) of MATERIAL 15 (below): it takes the lighting pass's reflection ray, so the sky, the ground, the rocket and the neighbouring vessels are in it. The paint (-25) is a glossy dielectric (roughness 0.24): it mirrors at grazing angles only.
- **The pipe rack** (two tiers, the lower beam 2.7 m over the apron; from the farm east, then north to the tower): jacketed LOX and methane lines with nested expansion loops, flanges with bolts, actuated valves, frost at the oxygen line's flanges; the red deluge main from the pump house; a cable tray and three small gas lines on the upper tier down to a purge panel. The cryogenic lines go on up the tower's south-west leg and along the service arm to the vehicle. **Deluge**: the main up a leg to the table's ring, a ring on the ground round the mount (a straight piece past the tower's foot) with nine risers and nozzles. **Flame deflector**: a steel scoop under the mount that turns the exhaust east, between two legs, blast walls beyond them, hatching on the ground before its mouth. Six electrical cabinets west of the tower with names and warning signs, eight hydrants between bollards, a ram behind each hold-down clamp.
- **The apron's rim**: a 12 cm chamfer (not where the car park's asphalt lies against it), a drainage channel 1.25 m inside the edge with a grating, sealed expansion joints every 20 m both ways (the 4 m slabs' joints are in the texture), a yellow border with black bars, and a gravel skirt 1.7 m wide that falls from 15 cm under the top into the ground (the ground's relief comes up through its outer part, so there is no straight line where it ends); the grass is cut 1.5 m out from the edge (`home_grass_cuts_`). **Soot and tyre marks** are in the concrete's shader (`metal_finish.glsl mf_pad_marks`, slot 24, from the place in the world - the pad's centre is typed there: keep in step with `terrain.h kLaunchSiteX / Z`): a ring under the mount, a plume east of the deflector's mouth, two lanes of tyre marks from the car park's side.
- **BRUSHED METAL, material 15** (`shaders/metal_finish.glsl` writes it in `cube.frag`, `shaders/metal_finish_light.glsl` lights it in `deferred_lighting.frag`). A mesh part asks for it with texture index -21 (`g_brushed`: the brush along uv v on level faces, level on upright ones), -22 (`g_brushed_u`: along u), -23 (`g_brushed_c`: turned - circles round the uv's origin on level faces; the station script's `cyl` and `UVC` give such parts a uv from their centre), -24 (the vessels' jacket). The brush direction is taken from the uv's screen derivatives (no tangents in the vertex format) and stored in `gbuffer1.b` as `class * 256 + angle` (8 bits over half a turn, in the frame of the STORED normal - `people_gbuf.glsl people_frame`, as hair does); the class picks the two roughnesses (along the brush / across it: jacket 0.12 / 0.26, kitchen steel 0.12 / 0.40). Lighting: an anisotropic GGX distribution for the sun and every lamp (the highlight is drawn out ACROSS the brush lines), the reflection ray's half vector drawn from the same lobe (what it mirrors is smeared the same way), fine lines in colour and normal that fade out before they are finer than a pixel. Under a roof the ray's hit is lit by sun and sky only, so steel in a lit room mirrored a dark one: for material 15 the ray's light is scaled by the pixel's sky visibility and each lamp adds F0 x 0.5 of its light as what the room throws back. Rule: a new brushed part needs uvs in metres (the scripts' planar uvs are) - nothing else.
- **Where it is used at the station** (`tools/gasstation/make_gasstation.py`): the kitchen's cook line and a new splashback behind it, the fryers, the hood, the pass shelf, the fridges, the sink, a pan and a lidded pot (turned); the back bar's top and its coffee machines; in the shop the hot-dog roller, the coffee machines' trays, bases and back plates, the frames and kick strips of the drinks fridges, a plate under each till; outside the pumps' fascia band, the bins' lids (turned), kick plates on the doors.
- **Measured** (1280x720, noon, one game copy, the frame's GPU passes in ms, before -> after): by the tank farm `w_castle` 0.07 -> 0.09, `deferred_lighting` 0.38 -> 0.46, sum 4.87 -> 5.02; by the pipe rack 0.09 -> 0.12, 0.42 -> 0.53, sum 4.33 -> 4.30; at the apron's rim 0.17 -> 0.17, 0.28 -> 0.32, sum 5.62 -> 5.54; in the diner's kitchen 0.12 -> 0.13, 0.82 -> 0.75, sum 4.51 -> 4.35; in the shop 0.08 -> 0.11, 1.08 -> 0.98, sum 4.96 -> 4.80. `uploads_tlas` 0.12 - 0.14 in all of them, as before. The sums move by more than these passes between two runs (plants, clouds): what the work costs is the lighting pass's 0.04 - 0.11 ms at the launch site.
- **Not done / open**: no vapour from the vents (frost sleeves only); the floodlight masts are the old ones; the hood's underside and the splashback under it stay near black (no lamp reaches them and the reflection ray's hit has no lamp light); the smallest line of a nameplate breaks up in the mesh's LOD; `tools/gasstation/make_station_detail.py` was not touched.

## The tank farm's instruments and fittings: the equipment kit (2026-12-04)

- **What is there now** (`tools/rocket/gse_kit.py`, new; `make_rocket.py` exec()s it after `pad_kit.py`, which calls into it): at each upright vessel an INSTRUMENT RAIL at 1.6 m - a tapping with a root valve, three gauges on gauge cocks (bezel with screws, a domed glass of the game's glass material, a dial face with scale, figures, unit, class line, green band and red line, needle and hub, stem with hex nut), a digital level indicator (emissive digits, cable gland, conduit), a drain with its plug on a chain, tag plates; a LEVEL SIGHT GLASS with scale and float at the level column; the fill VALVE as a globe valve (cast body, bolted bonnet, yoke, threaded stem, packing gland, diaphragm actuator with nameplate and positioner, or a spoked handwheel); FLANGES as pairs round a gasket with studs, nuts and washers, weld beads at the hubs; U-bolts and shoes where the lines lie on the rack; cladding bands with buckles; brass valve tags on chains; a bulkhead WORK LAMP over the instruments and one by the level column (`site.lights` kind `work`: `rocket.cpp` kind 3, `lights.cpp` a 12 m spot down the shell, `fx.cpp` a small glow by night) - the mast floodlights point at the mount and never reached the farm.
- **Materials - the route taken**: the scene's 53 texture slots are full, so the kit has ONE ATLAS of its own, bound as a 2D array at scene set binding 68 (`vk_engine/terrain/kit_atlas.cpp`, `shaders/gse_kit.glsl`; not a texture slot). `assets/rocket/kit_c.png` (colour), `kit_n.png` (normal), `kit_m.png` (roughness, metal, occlusion), 2048 x 1024, packed at load into two layers (colour + roughness; normal xy + metal + occlusion), mips made on the CPU: 21.3 MB of video memory. The atlas is PAINTED by the script (`paint_atlas`, numpy inside Blender, the lettering rasterised from the font's outlines), not baked from a high-poly model: five dial faces, sixteen plates and tags, flange faces with their bolt circles (what a flange is beyond 16 m), weld bead, cladding band, sight-glass scale. `VIBE_KIT_NO_ATLAS=1` for the script: geometry only, the three files stay. Texture index -26 = the atlas (the part's uv is the place in it; the normal map's frame from the uv's screen derivatives); -27 painted steel, -28 zinc-plated fasteners, -29 cast steel are worked out from the place in the world (chips to primer and rust, the rain's run-off, dust on top, grime underneath) and cost no memory. Materials in `rocket.cpp kMats`: `gse_kit`, `gse_p_*`, `gse_zinc`, `gse_cast`, `gse_brass`, `gse_rubber`, `gse_lcd`.
- **Three tiers of detail**, by the zones' distance rule (above): the base piece (always: bodies, pipes, the flange with its baked bolt circle), `d70_` (gauges, plates, tags, simple bolt heads; gone beyond 70 m), `d16_` (`fine_of`: chamfered hex nuts, washers, thread ends, screw heads, chain links, buckles; gone beyond 16 m - the d70 bolt it stands over is smaller and stays inside it). Each part still has its own index-list LODs.
- **Numbers**: `site.mesh` 116 321 -> 341 461 triangles (256 -> 398 parts; 20.8 -> 60.5 MB as text): 163 862 in the 16 m tier, 77 120 in the 70 m tier, 13 852 on the atlas. Cost, measured with the GPU shared with a running game (so only the comparison counts), held views at the vessels, 1280 x 720: `w_castle` 0.08 -> 0.07..0.10 ms, `deferred_lighting` 1.8..2.1 -> 1.7..2.2 ms, the frame's sum 18.8..19.6 -> 14.5..21.9 ms: no difference outside the noise. NOT measured: load time of the larger text mesh, and the fine tier's share of the ray-traced scene's memory (all tiers are in the acceleration structure).
- **Rules**: a new instrument goes through `gse_kit.py`'s helpers (`gauge`, `readout`, `level_glass`, `flange_pair`, `valve_body`, `u_bolt`, `tag_plate`, `stud_end`); new lettering is a new region in `AT` / `PLATES` and one more run of the script - never a new texture slot. A lathe profile going up at a constant radius faces outward; a top face is given outer to inner.
- **Not done**: no thermometer of its own shape (the temperature gauge is a dial), no insulation rivets, the lying vessels and the sphere got only a gauge and flanges, the dial lettering goes soft nearer than about half a metre (a dial is 370 texels across), the vessels' own jacket material is as it was (its sparkle in shade is not from this round). No unit tests: the round is asset script and shader.

## Road repair approaches

The map and radar read active jobs from the same crew snapshots as the vehicles. A warning triangle marks the damaged stretch from dispatch through cone collection. Hover over it on the map for the current task. The static depot keeps its cone symbol. Returning crews and idle vehicles have no warning marker.

`people/works_board.h` builds a reusable portable board with the road sign alphabet and reflective panels. When the tipper comes within 90 metres of the hole, `works_world.cpp` looks along the connected road in both directions for a level verge. It tries 116 metres on a highway or 78 metres on smaller roads first, then looks nearby to clear crossings, bridges and permanent signs. Each board faces approaching drivers on their right. An approach with no suitable site gets no board. The warning lights alternate until collection ends. Placement is cached by job and needs no extra messages between machines.

In `src/npc/works.cpp`, the convoy waits at stop lines and leaves the lead tipper room to turn. Drivers check the gap between yielding cars with the same swept outlines used for overtaking. On highways the tipper moves toward the centre line before easing back toward its stop. A vehicle returning to base can use the gap between stationary cars. After four seconds behind a stopped car the returning tipper can ask for space until traffic moves. This does not allow overtaking in the opposing lane. When the crew leaves, the roller gives the pickup up to eighteen seconds to finish turning. After twelve seconds at a standstill on the final approach, a driver within twelve metres of the assigned parking spot can stop there. The crew plans the next manoeuvre from the actual position. If the pickup has already parked in front of the roller, the roller can wait behind it and begin its first pass from there. The red light, occupied parking spot and two queues are covered by the `[works][pass]` cases in `tests/test_works.cpp`.

## Active roadworks

The repair team's tipper triggers advance warnings as it comes within 90 m of the job.
While the crew sets up and the tipper turns, the boards show STOP. Traffic approaching
from either end brakes to leave room for the truck. Drivers already inside can clear
the site. For holes under 3 m in radius the STOP panels disappear as the tipper
starts reversing. On larger repairs the roller needs both lanes, so the panels
stay up until its last pass. The 30 km/h limit stays up until the crew has
collected the cones and boarded the pickup.

- `npc/works.cpp` uses the incoming lane to place the first five cones. The taper
  shortens near a sharp turn. The tipper stays on its side of the road unless the
  vehicle sweep finds room to pass a queue. The crew leaves a late roller time to
  get past the taper before setting those cones down. The pickup follows the
  tipper into the final junction. On the way home, vehicles leave room in
  the depot aisle for the one ahead to reverse into its bay.
- `npc/vehicle_space.cpp` holds one temporary restriction per team. Traffic, commuters
  and quarry lorries use the lowest applicable speed. The approach check compares
  direction, distance across the road and height along the grade. The player retains
  throttle control. The zone exists only in the simulation and is rebuilt from the job.
- `engine/vk_engine/people/works_board.h` generates the signs and amber lenses.
  `works_world.cpp` uses the replicated crew phase for the signs and the deployed
  cone mask for lights. The lamps pulse from the outside of each approach inward.
- `tests/test_works.cpp` exercises both directions, stacked roads, overlapping jobs,
  turning space, the bend before the repair and the lifetime of the restriction.
  For a live check near the depot use `VIBE_TEST_CRATER=400,1481.5,2100,0.9`
  with `VIBE_LOG_WORKS=1` and `VIBE_WORKS_SHOTS=build/trshot/works`.

## The road works: the depot, the repair teams (2026-12-04)

The owner: "a hole in the road gets a repair team - a dump truck with sand, a road roller, construction workers; a construction yard with an office near the big highway intersection from which the teams are dispatched; on the central behaviour system; server-side compatible later."

- **Where the code is**: `npc/works.h|.cpp` (vibe_core: the job queue and the teams' story - no renderer, no network; tests `tests/test_works.cpp` `[works]`), `server/server.h` `Server::attach(npc::Works*)` / `step_works` (in `Server::step` after the lorries), `engine/works_depot.h` (the depot's place as numbers), `vk_engine/places/works_depot.cpp` (the depot's model, streamed), `vk_engine/people/works_world.cpp` (the teams in the game: reports, views, what is drawn, what they do to the ground), `vk_engine/state/works.h`, `security_world.cpp` `works_fill_crater` / `crater_filled`, `engine/highway.cpp` (the depot's road), `tools/works/make_depot.py`, `tools/works/make_roller.py` -> **`levels/city/works/`** (a new asset folder: a release must ship it).
- **2026-12-22, the depot remodelled** (the owner: "improve modeling there a lot", "tools and storage items, furniture much higher quality"). Same layout, bays, gate, doors, seats and people's ways; 389,699 triangles (66,511 before), two thirds of them in `@<metres>` groups drawn only close by. `tools/works/make_depot.py` runs two more files: `depot_detail.py` (helpers for chamfers, profiles, turned parts and hoses; wheel loader, paver, trailers, compressor, skip; the buildings' dressing; kerbs, drains, patches) and `depot_goods.py` (furniture, tools, racking, drums, office rooms). The yard is asphalt (slot 38) and its markings are paint (`depot.paint`). The room lamps burn by day too, within 17 m (`roomlights .. night near 17`). Set `DEPOT_OUT=<folder>` (with the present `depot.col` copied in) for a trial build with preview pictures; then run `vibe_navbake` and `vibe_placepack --far 1000` on the package.
- **The depot** (`works_depot`, home.places: a terrace at 53 m east of the south highway, 300 m south of where the interchange's ramps have come together; `works_depot_paving` keeps the ground and the grass under the slab): a 72 x 52 m fenced yard with a sliding gate, an office (reception, mess corner, a manager's room, a WC - four doors of the one door system, `levels/city/works/depot.doors`, a row in `doors.cpp kSites`), a four-bay shed, an asphalt plant (silo, cold bins, belt, dryer drum, stack, control cabin), material bays (sand, gravel, millings), a loader, a compressor, signs, floodlights, six marked bays for the teams. 66 500 triangles, 45 parts, streamed in within 900 m and given back beyond 1.3 km; its people are a site of the NPC world (`depot.nav`, `dress worker`). Materials: the quarry's `q_*` (`quarry_dress`) and eleven `w_*` of its own (`works_depot.cpp kWMats`) - existing texture slots only. `depot.col` has three records of its own: `bay x y z yaw`, `gate x y z`, `officedoor`.
- **Its road**: two narrow lanes (6 m) square off the south highway at (1472, 2023) and 66 m down to the gate (5.5 %), a `kSideMouth` record at the highway and a `kEnd` record at the slab. **All twelve junction records (`kJnMax`) are in use now**: the next junction needs the list made longer (the four places named at `kJnMax`).
- **The queue** (`WorksQueue`): a hole is reported once (`Works::report` - `works_world.cpp` looks through the session's craters every second and reports each one deeper than `npc::kHoleMinDepth` whose bowl reaches a road's asphalt, with the road's class - 3 a highway, 2 a side road, 1 a lane or dirt road - and, every second, how many vehicles stand within 90 m of it). The heaviest job goes first: `1000 x class + 20 x queue + seconds waited`; among equals the nearest. A job no road reaches is held back two minutes. Two teams (`Works::kTeams`).
- **A team's story** (`Works::Phase`; every line of it is logged as `[works]`): the tipper, the roller and the crew's pickup leave their bays five seconds apart, by road (`RoadGraph`, as the lorries); the roller and the pickup stop pulled over on the lane's right-hand strip 38 m and 50 m before the hole, the tipper 24 m before it; the crew of three gets out and sets ten cones (a taper behind the pickup, along the hole's far side, across the lane beyond it); the tipper makes a three-point turn in the road and backs to the hole's edge, a man waving it back; it tips (the hole fills in quarters: the stored ground is raised, `works_fill_crater` - the region tile's crater shape is linear in its depth, so the same shape with a negative depth takes it away, on a worker, in the session's tiles only); it drives home for a new load; two men rake at three places each round the rim, the last quarter goes in; the roller rolls three lanes over it, forward and back; the patch is laid (`Works::patches`: a mesh of dark asphalt on the ground as it then is, cut where the asphalt ends), the hole's record goes (`crater_filled`: the mud, the hazard, the broken asphalt), the cones are collected, `VehicleSpace::road_repaired` opens every lane closed within 45 m + the hole, and the roller and the pickup turn round and drive home - or straight on to the next job, where the tipper meets them with a load from the depot. At home each backs into its bay.
- **Among the others**: every vehicle of theirs is in the one space of all vehicles (`VSys::Works`: vehicles under 1000, cones from 1000), follows what is on its way, brakes for people (`people_step`), is never moved into anything (the guard) - except into its own cones and, once the fill is level, over its own hole. **The hole stays a hazard to everybody else until the roller is done** (the record keeps a depth over `kHoleMinDepth` while the ground is already level): nobody drives over fresh fill or through the crew. The crew on foot are people in the space (keys 210000 +: nothing drives into them); they walk along the verge, never through the lane. A vehicle that cannot go on for 90 s out of sight is put at its way's end where that is free; in sight it waits four minutes, then gives that leg up and the work goes on (`Works::gave_up`, logged).
- **What is drawn**: the tipper and the pickup are NPC cars of the pool (`works_views`: kinds `kTipper` and `kPickup`; the tipper's body, tailgate, load and ram are the quarry's - `quarry_place_loads` asks `works_tipper`); the roller is the game's own (`works_place`: two halves about its joint, each on the ground under its drum, the drums turning with the way driven, its driver a seated worker); a flashing amber bar on the pickup's roof and the cones and tools in its bed; the cones on the road; a cone, a rake or a shovel in the crew's hands; the loose fill in the hole; dust and grit while the load pours. Workers are `npc::Dress::Worker` (high-vis, hard hats).
- **Network**: host-authoritative, `kMsgWorks` four times a second to clients within 600 m (once a second to 2.1 km, every four seconds beyond: `srv_send_fleet` fleet 3), **protocol 31**. The block holds each team's vehicles, crew, cones, the hole and its fill, and the last sixteen patches - so a machine that joins late raises the hole's ground by what the fill says, and takes away the holes the patches name (`srv_crater_filled`: a repaired hole is no longer in the list a late joiner is told). Every machine works the ground's changes out from the states (the authority too): there is no event to lose.
- **Measured** (`VIBE_LOG_WORKS`, 1280 x 720, one team at work in the rush-hour scene): `step_works` 0.001 - 0.006 ms a frame on average, 0.34 ms at most (the frame a way is planned). A whole job 150 m by road from the depot at `VIBE_WORKS_FAST=3`: 43 s to the hole, about 70 s of work.
- **Seen** (the south highway by the depot, `VIBE_TEST_BOMB=400,1481.5,2100,0.9 VIBE_WORKS_FAST=3 VIBE_NPC_FAST=2 VIBE_WORKS_CAM=1 VIBE_WORKS_SHOTS=build/trshot/repair1_w`): `repair1_w_0_2.png` the team arriving and the cones going out; `repair1_w_3_5.png` the tipper's body up at the hole, the crew with rake and shovel, the police car and its flares behind; `repair1_w_5_7.png` the fill level, the traffic waiting, the roller coming; `repair1_w_7_9.png` the dark patch, the roller turned for home, the road open. The depot: `repair1_d1.png` (from its road), `repair1_d2.png` (the yard), `repair1_d3.png` (the office and the gate), `repair1_d4.png` (the mouth on the highway).
- **Hooks**: `VIBE_NO_WORKS_DEPOT=1` (no road, model or teams), `VIBE_NO_WORKS=1` (no teams), `VIBE_LOG_WORKS=1`, `VIBE_WORKS_FAST=<k>` (the work k times as fast; the driving goes with `VIBE_NPC_FAST`), `VIBE_WORKS_TEAMS=<n>`, `VIBE_WORKS_CAM=1` (the eye beside the hole when the tipper comes), `VIBE_WORKS_SHOTS=<prefix>` (a picture a little into each phase).
- **Not done / open**: (1) holes in HOME'S OWN HEIGHT GRID (the castle lane inside the home tile) get no team - `craters.cpp` writes that grid one way only; (2) a hole in the OTHER lane is worked from the team's own lane: the tipper backs across the road and both lanes are in the way for a while - the team does not yet go round to come up the hole's own lane; (3) the roller cannot be driven by a player (the pickup and the tipper can since 2026-12-05) and nothing strikes or damages the roller (it is no car of the pool: no physics body, no engine sound, no head lamps' light; the beacons are bright surfaces, not lamps); (4) no raking or shovelling animation exists - the crew stands with busy hands (`Pose::Work`) and the tool is held before the body, not in a hand bone; missing clips: rake, shovel, set down / pick up a cone, wave a lorry back; (5) the tipper carries the quarry's sand heap (one load fills any hole) and the pickup's colour is a paint of the pool, not a works livery; (6) the works' vehicles do not go round a SECOND hole on their way (they wait at it, then give the leg up) - on their way to a job they pass what stands since 2026-12-05; (7) a late joiner and a client were checked in the unit test (`serialize` / `apply`) - no two-machine run was made; (8) the fence is modelled as thin strips (it shimmers far off), the yard gate stands open and cannot be moved; (9) the off-road checks of the ambulances and the police (`medic_world.cpp`, `security_world.cpp`) do not know the depot's colliders; (10) a small dent can stay at the patch's edge until the stored ground's last correction has come from its worker.

## Shoreside's beach, the beach bar and their people (2026-12-06)

A sandy bay below Shoreside's bluff: world x 2018..2104, z 2625..2795 (place `beach` in `levels/city/world/home.places`, origin 2018 / 23.0 / 2667; the location menu's "The beach"). Way down: a timber stairway from Shoreside's car park along z = 2667.

| what | where |
|---|---|
| the ground | one `ground slope` stamp (23.0 m at x 2018, 1 in 20 since 2026-12-07 - 1 in 15 before) - the shader and the CPU read the same line, so the sand is right as drawn and collides; the sea meets it near x 2080 (2064 before). Under the sea the `ground feature beach_shore` (place `beach_shore`; `engine/beach.h shore_ground`, `shaders/beach_shore.glsl`) bends it down into the deep |
| the sand's look | `shaders/beach_place.glsl` (`beach_sand`: the bay's mask, ragged edge), used by `sandstone_region.glsl`, `terrain_rm_main_ground.glsl`, `terrain_rm_main_light.glsl` (paler dry sand, the damp band) and `tuft_place.comp` (no grass on it); footprints on the sand: `render/environment.cpp` with `engine/beach.h` |
| numbers shared by C++ | `src/engine/beach.h` (origin, slope, the sand's box; a test holds them against the level file) |
| the model | `tools/beach/make_beach.py` + `beach_lib.py` (Blender), `dressing.py` (2026-12-07: lanterns, neon, the info board, decoration, the dunes) write `assets/beach/beach.mesh / .col / .nav / .blend`: stairway, boardwalk, the deck and the bar "The Tideline" (thatch roof, counter, stools, back bar with bottles, fridges, taps, menu boards, lamps, string lights, lounge tables, stage, planters), cabins, showers, lifeguard's tower with a flag, volleyball court, pier, sunbeds and parasols, towels, windbreaks, boats, kayaks, surf rack, rocks, dunes with marram, rope fences; the way-down lanterns and festoons, two neon signs, the info board, driftwood, rescue posts, flags, a net rack, deck chairs, a paddle-board rack, kegs and crates, potted palms |
| the loader | `levels/city/code/beach.cpp` (`place_beach`, called after `place_gasstation`): material table, `d<metres>_` detail zones, `sway_` cloth, colliders, night lamps, the roof's shelter, plants. No new texture slots: 7 rock, 10 sand, 17 weathered timber, 26 oak boards, 29 woven fabric. It streams as every registered place does (state/place_stream.h) |
| the people | `src/npc/beach_day.h` (the pure rule: who is there at which hour, how weather thins them), `npc.cpp` populate (a site with `sunbed` seats: 1 bartender, 1 lifeguard, 26 day guests, 8 evening guests - role `Bather`, dress `Beach`), `npc_people.cpp` "THE BEACH" (`beach_step`, `think_beach`, `beach_away`) |

Rules:
- **What friends do together** (2026-12-22; the owner: "better behaviour, little groups, various activities"). `src/npc/beach_life.h` (pure: the kinds, their hours and weather, the wire, the games' clock) and `src/npc/npc_beach_life.cpp` (who goes along). Day guests come as friends (those of one car; on foot by threes). One proposes an **outing** - volleyball two against two, a flying disc, sitting in a ring on towels, building at a sandcastle, splashing, standing chest-deep in the sea, a walk along the water and back - its friends are called, whoever is there first waits, it begins when all have come (at most `kWait`), and ends for all together. What nobody has done for a while comes sooner; with `kBusy` guests at something nobody proposes more, so 10 or so lie in the sun at any time. When a player comes near, a few outings are already under way.
  - *The games follow one clock* as the tennis courts do: a hand is where the ball is on every machine, nothing but the clock is sent. `beach_paths.inl` (the players' footwork, where hands meet the ball and the disc) is written from the cooked clips: `VIBE_WRITE_BEACH_PATHS=1 vibe_anim_tests "[beachlife]"`, then build again. The ball and the disc are drawn by `npc_world.cpp` from `people/beach_play.h`, their meshes are in `people/sports_kit.h`. No ball flies unless all four play.
  - *Those who lie in the sun move*: `engine/lying_pose.h` `living` - a hand from the belly to the bed, a knee up or down, every half a minute. One in three rubs in sun cream before lying down.
  - *Places*: `make_beach.py` `beach_life()`, called last. Spots of one group stand together in `beach.nav`, in order. Towels and court lines lie 6 - 8 cm over `ground()`: dry sand is drawn 3 - 5 cm over the ground the physics has.
- **The sand people walk on** (2026-12-22): `beach_place.glsl` `beach_use` says where (before the bar, between the beds, to the sea, the court, along the water); there `beach_profile.glsl` `beach_trodden` lays old rounded footprints instead of wind ripples, and stones, weed and driftwood stay away. The heaps of grey stones on the open sand were rings round buried outcrops (`tuft_place.comp`: the bay's rule now comes after them). Shade is warm, not olive green: a parasol counted as leaves and passed green light down (`terrain_rm_main_gi.glsl` `bay_sky`). The bed under the sea is pale sand, without silt or weed (`terrain_rm_main_water.glsl` `bay_bed`).
- **Hours.** Day guests arrive 8:45 - 12:15 and leave 16:15 - 19:30; evening guests 16:30 - 19:00 until 21:30 - 23:30; the bartender 9:30 - 23:45; the lifeguard 9:00 - 19:00. In rain (`World::set_fair_weather`, from the sky's rain) one day guest in four comes.
- **Nobody vanishes on the sand.** Who is not there is hidden at the nav's `bch_town` node (the car park). He appears there and walks down; when his hours end he finishes what he does (a sitter gets up as anybody does), walks up the stairs and is hidden there. Only when the site wakes because a player came near is he put where he would be by then.
- **Node names carry the site's prefix** (`bch_`): a nav node's name is looked up among all sites' nodes.
- **Generic visitors are not added** to a site with sunbeds (its `group` / `watch` spots are the guests').
- `npc::kMaxAgents` is 276 (230 before the beach; its 36 people and its guests' 6 cars): the commuters' view numbers start there, so two players need the same build - **protocol 42**.
- Clips are the existing ones: the bar-stool and table sets, standing talkers, the exercise set on the court, `wk_mix` / `wk_slice` / `till` for the bartender (stand style 12). Lying on a sunbed or a towel is a held pose (below).

### Second pass (2026-12-06, evening): cars, lying down, music, the night, detail

- **The guests' cars** (`src/npc/beach_cars.h` the pure geometry, `src/npc/npc_beach.cpp` the driving, `npc_world.cpp npc_beach_cars_set` the ways). Of the 26 day guests 12 come in 4 cars and of the 8 evening guests 6 in 2 (`beach_day.h`: `kDayCars`, `kEveningCars`, `kCarSeats`, `car_of`; who shares a car shares its hours). A car is an agent of the NPC world (`b_car`) that drives a given line as a site's car does (`OnPath`): it comes into the world at the top of Shoreside's road by the south highway when no player is within 110 m of that point, drives down the road's lane, along the north street, left into the car park's aisle and nose first into a bay; its people get out at its doors (`Act::CarExit`), walk the aisle to the stairs (nav `bch_pk`, linked to shoreside.nav's `e0`) and down. When their hours end they walk back, get in (`EnterCar`), the car backs out with its tail to the dead end and drives the same way out; at the top of the road it leaves the world once no player is near. When the site wakes with people already on the sand their cars stand in their bays.
  - *Which bays*: `beachcars::usable` - a bay a car can both turn into and back out of (room for the run-in before it, a car's length behind it before the dead end): 6 of the car park's 15. A guest's car takes every second of them (`guest_bay`: 4 bays) - a car turning in or backing out swings its nose over the bay beside it, and the vehicles' guard lets no outline touch another: beside a parked car it stood half in its bay for good. `places/residential.cpp` keeps the usable bays and the one beside them at either end free of the quarter's own parked cars (same function, `resi::kParkMouthX / kParkMouthZ / kParkLength / kBayPitch`). A car that finds no bay free comes later; its people wait at home.
  - *Backing out*: the turn in mirrored, the rear axle only 0.3 m beyond the aisle's middle (`kBackSwing`): its tail stays clear of the cars opposite. ONE AT A TIME: a car does not leave its bay while another of the guests' cars moves within 100 m of the car park's mouth (two backing at once stood there for good).
  - *Who walks*: the other guests, the bartender and the lifeguard live in the quarter. They walk Shoreside's north street to the gate (node `w0`, `beach_gate`) and 120 m on up the road's edge (`BeachCarSetup::walk`): there, out of the quarter's sight, they appear and go, and only while no player is within `kBeachSeen` = 45 m of that point; somebody who cannot go yet stands there with his phone. Without the cars' setup (`VIBE_NO_BEACH_CARS`) they appear and go at the gate.
  - Not done: the commuters' system (`commute.cpp`) was not given a second car park - the guests' cars are their own small state machine (`BcHome / Coming / Standing / Leaving / AtEnd`). They do not go on along the highway: they end at the top of Shoreside's road.
- **Lying down** (`npc_world.cpp`, the seated branch): a `sunbed` seat is sit style 5, a `towel` seat style 6. No clip: the seat pose with the hip frame tipped back (36 degrees on a sunbed, 64 on a towel), the trunk leaning further at the spine (`seat_back`), the heels on the mattress by the leg IK (`seat_feet`; one leg a little drawn up on one in three), the hands on the belly or beside the hips.
- **The bar's music** (`levels/city/code/beach_music.cpp`): `assets/music/low_tide_bossa.wav` (`tools/music/make_music.py -- beach`: a slow bossa, 85 s, 24 kHz mono, every note synthesised; playlist line `beachbar`) loops from the stage's speakers (`beach.col` `sound`) while the bar is open (9:30 - 23:45, the hour the beach's people keep). One stream of the spatialiser: full within 4 m, gone by 110 m; read on a worker within 150 m, given back beyond 190 m; 2 s fade when the bar opens or closes. Not sent over the network.

- **The beach's seats are its guests' own**: `World::Impl::free_place` (the first site's people) skips the places of a site with sunbeds. Before, the station's locals began the day on the beach bar's stools.
- **Rain on the sand** (`shaders/terrain_rm_main_gi.glsl`): the bay's sand drains - it darkens, but takes no puddles and no runnels (the flat beach was one mirror in a shower).
- **Crowd rule, as everywhere**: a blast within 2.5 km alarms the beach's people too (they get up and look); with the aircraft's bombs on in the settings this happens often.
- **Beachwear.** No swimwear exists among the MakeHuman assets, so `tools/character/make_people.py` "THE BEACH" makes it from what there is, in tiles the atlas already has (the atlas is not rewritten): men's builds 1, 2, 6 get `swim` (bare chest, board shorts = the suit's trousers cut above the knee), `swimtee` (the T-shirt ending under the shorts' waistband) and `bar` (shirt, trousers, shoes and a short black bib apron made of the garment's own front faces pushed out 7 mm); women's builds 3..5 get `bikini` (a bandeau cut from the sports top + briefs) and `swimsuit` (one piece). Briefs and the one-piece are PAINTED ON: the body's own faces pushed out 3 mm and the same faces cut from the skin (`body_piece`), so nothing shows through in any pose; a piece's top edge is levelled (`hems`), because an edge along the faces is a saw. Skin under the cut garments is a copy of the body with the covered faces cut, not MPFB's mask of the whole garment. Everybody but the bartender is barefoot. `blender -b soldier.blend --python tools/character/make_people.py -- <mh_assets> <out> beach` writes only these 45 files (13.3 MB, 40 s); copy them to `assets/character`. Engine: `state/people.h` outfits 9..13 (`kOutfitSwim, SwimTee, Bar, Bikini, Swimsuit`), `player_body.cpp people_look` `Dress::Beach`: men 62 % bare-chested, women bikini / swimsuit / shorts / summer dress 46 / 30 / 14 / 10 %, half the beach's people women, a beach man never on build 0. THE STAFF are told by the look byte (`npc.cpp` populate: bit 7 staff, bit 3 the bartender): the lifeguard a yellow T-shirt over red shorts or a red swimsuit, the bartender a white shirt, dark trousers and the apron, or a white blouse and black skirt. Cost: about 18.5 MB of video memory for the 45 meshes. Not done: sunglasses, hats, flip-flops, straps on the swimsuit.
- **Lamps.** A `light` line of `beach.col` carries a kind (0 lantern on a post, 1 hanging lamp under the thatch, 2 the string lights' pool, 3 a table's lantern). The beach's lamps are not in `lamp_lights_`: `levels/city/code/beach.cpp beach_lights_add` (called from `lights.cpp light_list_gather`) adds each as a small warm light of its kind (reach 9 - 10 m, power 3 - 4; a table's lantern is an unshadowed glow). As road lanterns (power 5, 34 m) the air's share of twenty of them was a pale blocky cloud over the bar. Bulbs are 4 cm at emissive 2.2.
- **Seats.** A `sunbed` seat is on the mattress 0.22 m foot-ward of the hinge, facing the foot end, every backrest at 32 degrees; `towel` seats lie on 2 m towels; stools follow the station's rule (seat 0.78, counter edge 0.47 m in front, rail at 0.18).
- **Sand.** The slope runs at the same 1 in 15 to 11.4 m at x 2190 (three more discs; `beach.h` and `kBeachSandBox` in step) so the shelf's end is deep; the sand's colour ends where the grass begins (`smoothstep(0.12, 0.45, beach_sand)` against tuft_place's 0.25); wind ripples within 14 m. Open: from the bluff a pale arc still shows in the sea at the stamp's rim. (Found and fixed 2026-12-07: "The beach, second round" below - the slope is 1 in 20 now and the bed under the sea is the shoreface feature.)
- **Detail.** Counter (taps, blender, bar mats, shakers, cutting board, garnish tray, ice bucket, glasses, napkins, menu cards, tea lights), back bar (bottles with printed labels - "The bar's bottle labels" below - fairy lights), stool pads, cushions, fringe on the eaves, things by the sunbeds and three sand fences are in `d<metres>_` zones; 299,000 triangles.

Hook: `VIBE_TEST_BEACH_FULL=1` puts one outing of every kind on the beach, without end (pictures).

Hooks: `VIBE_TEST_BEACH=<hour>[,<fair>[,<hours a minute>]]` (the third number lets that clock run: a morning's arrivals or an evening's leaving in one run), `VIBE_LOG_BEACH` (also: every beach person and car on Shoreside's terrace with what it does; the music), `VIBE_NO_BEACH`, `VIBE_NO_BEACH_CARS`, `VIBE_NO_BEACH_MUSIC`. Tests: `tests/test_beach.cpp`, tag `[beach]` (the bays, the turn in and out, a day with cars: nobody and no car appears or vanishes anywhere but at the gate, a door or the top of the road).

Not there yet: the guests swimming (the player can: gameplay.md "Swimming"); the guests' cars joining the highway's traffic.

### The bar's thatched roof (2026-12-06, night)

The owner: "in the new beach bar. the roof. can you make it of high quality straw / grass." The roof is a model of its own: `tools/beach/bar_roof.py` (exec'd by `make_beach.py`; `bar()` calls `bar_roof()`, `write_bar_roof()` takes its groups out of the model) -> `assets/beach/bar_roof.mesh`, read by `place_beach` after `beach.mesh`. The old roof (flat sheets with the woven-fabric scan, sawn rafters, a reed ceiling) is gone from `beach.mesh`; the shelter line in `beach.col` is unchanged (rain stays out as before; the old roof had no collider either).

- **Geometry** (87 900 triangles within 14 m, 80 100 to 40 m, 64 400 to 45 m, 49 600 beyond - and that part has the usual index-list LODs): round rafters and four hip rafters, bamboo purlins every half metre with their nodes, a rope turn at each of the 324 crossings (zone `d14_`); the thatch's closed underside in strips that bulge between the purlins; the thatch in COURSES 0.4 m apart, each standing 12 cm proud of the one below, cut into bundles 8 - 17 cm wide with their own length, lift, slanted lower edge and two or three points; an EAVE of 28 cm of packed straw seen end-on in three uneven layers; loose stalks lying on the courses (`d45_`); the FRINGE at the eave - single stalks and broader blades hanging over its face (`d40_`, `sway_straw`: cube.vert's wind sway, weight in uv.x, the stalk's key in uv.y); the ridge and the four hips as SHEAVES bound one over the other with rope ties; crossed poles over the ridge.
- **Material: no texture, no slot** (`shaders/thatch_finish.glsl`, called in `cube.frag` after `gse_kit.glsl`; the pattern of the tank jacket's finish). Texture index -30 = stalks worked out from the uv in metres (u across the stalks, v along them): 4 mm stalks, 2 cm bundles, 7 cm clumps, each layer fading out before it is finer than a pixel; every stalk its own tone, dark slits, a normal over each stalk's round back (frame from the uv's screen derivatives), damp streaks. -33 = the same on a course: v is "metres above the bundle's lower edge + 2" inside a 16 m cell of its own, so the tips are bleached, the part under the next course darker (the bands a thatched roof shows from afar), and the cell's number gives every bundle its tone (golden / bleached / weathered) - ONE mesh part for all bundles. -31 = straw seen end-on (cut ends, some hollow). -32 = one hanging or loose stalk: one tone per stalk from the key in uv.y, and flagged as foliage in the G-buffer so the lighting pass gives it the leaves' wrap and the light through a thin stalk against the sun. Materials in `beach.cpp kBMats`: `straw`, `straw_s`, `straw_u`, `straw_end`, `bamboo` (slot 17, tinted); `sway_straw` becomes -32.
- **RULE - few parts**: every mesh part is one more ray-tracing structure, and the roof's parts all fill the same box, so a ray near the roof goes through each of them. With 19 parts (three straw tints, four fringe zones ...) the view straight up at the ceiling cost 0.9 ms more than the old roof; with 9 parts 0.45 ms. Tones therefore come from the shader (the uv's cell, the stalk's key), not from more materials. For the same reason a course is only 1.25 steps long (what lies hidden under the next course is only work for rays).
- **Measured** (1280 x 720, render scale 0.5, noon unless said, one game copy, the last `gpu-passes` lines, old roof -> new; `light_vis` / `deferred_lighting` / sum in ms): the whole bar from the deck 0.99 / 0.89 / 6.79 -> 0.97 / 0.93 / 6.91; 2.5 m under the east eave 0.46 / 0.86 / 4.88 -> 0.53 / 1.02 / 5.13; behind the counter looking straight up 0.48 / 1.00 / 3.77 -> 0.59 / 1.21 / 4.23; the bar at 22 h 1.33 / 1.13 / 8.50 -> 1.34 / 1.19 / 8.37; from 80 m out at sea 0.96 / 0.70 / 8.78 -> 0.92 / 0.70 / 8.84. `w_castle` (the mesh pass with the finish's shader) is within 0.05 ms everywhere.
- **The sign** "THE TIDELINE" on the east slope stands 0.22 m higher (the thatch is 0.3 m thick there).
- Pictures: `build/trshot/thatch_*.png` (`thatch_old_*`: the roof before).
- **Not done / open**: the wind in the fringe was not watched moving (stills only); the fringe (15 700 triangles) sways, so it has no LODs and is simply not drawn beyond 40 m; all tiers are in the ray-traced scene; the parasols' small straw cones (`thatch_cone`) still use the old cloth-scan material; the party kit's light string along the east eave (`make_party.py`, x 11.92, 2.42 m over the deck) now runs inside the lower edge of the thicker eave - it should hang about 0.15 m lower.

### The Tideline night set

From 21:45 to 22:54 the DJ plays *After Current*, a minimal techno instrumental imported on 2026-12-22. The `house` slot keeps the existing light palette, dancers, stage speakers and six-second transitions. Heavy rain keeps the lounge track on.

The source recording runs 195 seconds. The loop uses 96 bars at 128 BPM, with a one-bar blend into the matching passage three minutes later. At 32 kHz the beat spans exactly 15,000 frames. The decoded loop starts at frame 16,000 and ends just before 5,776,000. Its measured level is -16.7 LUFS with a true peak of -4.6 dBTP. The generation ID and measurements are in `assets/music/beach_party.txt`.

Keep the index alongside `assets/music/after_current.ogg`. The music tools preserve the imported peak slot when rebuilding the programme. The older Undertow render is a fallback for rebuilding an index without a peak recording.

### Third pass (2026-12-06, night): the bar's evening - music, lights, a crowd

The owner: "In the evening make music and nice lights at the bar. Make sure people gather around. Nice lighting effects. Different kinds of music."

- **The rules** are `engine/beach_party.h` (pure; tests `[beach]`): the programme, a track's index line, the place in a loop by a clock, the beat, the deck (one track into the next), the lights' colours and movements, the dance. `engine/vk_engine/state/beach_party.h` is what this frame plays (`beach_party_now()`: slot, beat, energy, level).
- **The programme** (`kProgramme`, hours of the clock the beach's people keep): day 9:30 (level 0.42) - sunset 18:45 (0.70) - tropical 19:45 (0.92) - funk 20:45 (1.0) - house 21:45 (1.0) - closing 22:54 (0.62) - off at 23:45. In the rain (`fair < 0.35`) no set: the day's track stays, the DJ does not come.
- **The tracks** are listed in `assets/music/beach_party.txt`. The evening set includes Amber Hour, Papaya Parade, Boardwalk Strut, After Current and Last Lantern. All five are stereo Ogg Vorbis at 32 kHz, decoded by `AudioEngine::decode_file`. Each file has half a second before and a second after its loop; the player keeps the loop only. The day's track (since 2026-12-10) is `lounge_day.ogg`, a generated lounge track (relaxed electronic jazz house, 118 bpm, a 220 s loop) made a seamless loop by `tools/music/bar_day_track.py <song>` (beats found, the loop cut on the bar grid where the music matches its start and closed with a one-bar fade, levelled to -16.5 dBFS RMS, the `track day` line written); by day it also sinks a further 8 dB between 18 m and 60 m from the speakers (`Music::lounge`). The old `low_tide_bossa.wav` is only the fallback when the index is missing (a WAV day track is still closed with a one-bar equal-power fade over its seam).
- **The player** (`levels/city/code/beach_music.cpp`): two streams through the spatialiser - the stage's two speakers, left and right - mixed by one reader each from the samples (two tracks during a change: equal power over `kCrossS` = 6 s, the outgoing one closing a low-pass). Loaded on a worker, the next track a little before its hour; freed beyond 380 m.
- **The same for everybody**: WHICH track is the game's hour (the host's on a LAN); WHERE in its loop is the session's clock modulo the loop's length (alone: a real clock - not the frames' sum, the sound card plays in real time). Nothing is sent. Checked every 2 s, set again when 0.12 s off. The beat is counted from the same place, so lights and dancers agree between machines.
- **The kit** (`tools/beach/make_party.py`): `assets/beach/party.mesh` (what stands still: truss over the stage, lamp housings, the DJ's decks, ten torches and two fire bowls on the sand), `party_dyn.mesh` (what moves or changes colour) and `party.col` (colliders and where each lamp is). `beach.nav` got the spots: `dance` 18, `order` 2, `queue` 2, `roof` 8, `fire` 8, more `group` and `rail`.
- **The rig** (`levels/city/code/beach.cpp` "THE EVENING"): `beach_party_tick` (each head's aim and colour, the washes, the ball's specks, strips, twinkle, flames, the moving parts' transforms and glow, flame particles), `beach_party_parts` (through `signals_parts`), `party_lights_add` (the real lamps), `beach_party_fx` (called from `fx.cpp`).
  - *Real lamps*: 45 at the evening's height on top of the bar's own 25 - 4 moving heads (spots, the only ones with a shadow ray), 6 washes, 10 mirror-ball specks, 10 along the strips, 10 torches, 2 fire bowls, 3 safety lamps. All but the heads are of the cheap class (`kVlSprite`).
  - *Beams* are cards in the air, not fog-volume lights: `fx_ribbon.frag` kind 15 - soft across, uneven like haze, fading in front of whatever they meet and near the eye. The fog volume picks one lamp a cell at random; a rig of ten in it was the pale cloud the second pass took out.
  - *Smooth*: a colour holds for one, two or four bars and goes over in a quarter bar; the swell on the beat rises over a sixth of a beat and never drops under 0.72; a test walks eight bars frame by frame for jumps.
  - *Hours*: the show comes up from 18:30 over an hour and a quarter (times the night), torches and bowls are lit at 18:30, everything is out at 23:45 but three safety lamps and the posts' lanterns at half strength (`beach_bar_lamps`: the bar's own lit parts too - `castle_mesh.cpp`).
- **The crowd** (`npc/beach_day.h`): 30 evening guests (8 before), a DJ (`Who::Dj`, 18:30 to closing), the bartender: 32 at the height. They come from 18:00, all are there 21:15 .. 22:30, the last leaves by 23:42. `npc::kMaxAgents` 276 -> 300, **protocol 43**. `think_beach` Evening: order a drink at the counter (`order`: a cup in the hand), dance (`dance_share(hours)`: 12 % at sunset, 58 % at the height, 22 % in the last hour; 60 .. 150 s at a time), the rail, a stool, a table, the fires, under the thatch, a group turned to the stage. In the rain: stools, under the thatch, the counter - half of them come.
- **The dance** had no clip until the fourth pass below (the clip set had none, and `src/anim` is another session's): stand styles 13 (dancer) and 14 (DJ) get `dance_pose` / `dj_pose` through the animator's own inputs in `npc_world.cpp` - the body's shift and turn on the model's place, `crouch` for the knees, `aim_yaw` for the shoulders, the hands' targets (`hold_*`), a look point for the nod. Five ways of dancing, a person keeps one for eight bars and goes into the next over two beats; size and lag are his own.
- **Measured** (1280x720, the deck at 21:40, 32 people in view; RTX build of the day): the bar at night without people or show 5.84 ms GPU / 7.11 ms frame; with the crowd 6.37 / 7.62; with crowd and show 6.60 / 7.85. Update (CPU) stays at 0.5 ms.
- **Known**: the crowd rule holds here too - a blast anywhere near stops the dance for half a minute. Nobody listened to the tracks: levels, seams, tempo and spectrum were measured (`beach_party.txt`'s comments).

Hooks: `VIBE_NO_BEACH_SHOW` (no rig lights, beams, flames), `VIBE_NO_BEACH_DANCE`, `VIBE_NO_BEACH_MUSIC`, `VIBE_LOG_BEACH` (also: once a second the track, beat, level and what the bar's people do).

### Fourth pass (2026-12-07): dance clips on the beat, groups that talk

The owner: "make at least 20 animations for dancing" and "in the bar also let people or groups stand together and have some kind of interaction".

- **21 dance clips** (`dance_*` in `assets/character/soldier.qanim`; text to motion, chosen and cooked as docs/animation/actions.md "Dancing and groups at the bar" says): calm (body roll, head nod, hip sway, salsa basic, slow sway, step touch, two-step, arms swaying overhead), groove (arm roll, disco point, bounce with a drink, shimmy, side step with claps, spin, sprinkler, twist), peak (arm waves, claps over the head, jumping with the hands up, kick step, shuffle). Every one is a closed loop of 2 - 8 beats cooked at 120 a minute with frame 0 on a beat, the feet on the floor and its stances pinned (`anim/offline/beat_loop.h`, cook `--dance`; tests `[loop]`). They are the soldier's skeleton like every clip, so all five builds get them (`body_push_pose`).
- **The rules** are `engine/bar_crowd.h` (pure; tests `[barcrowd]`), called once a frame from `npc_world.cpp` "THE BAR'S CROWD" for the people shown; nothing is sent (no protocol change): every machine has the same views and the same beat.
  - *The floor* (`assign_dances`): clip time = the track's beats x 0.5 x m (m = 1, 1/2 or 2, whichever is nearest the clip's own pace - never more than 1.41 x off it), so a step lands on the beat of whatever plays (83, 107, 117, 123, 71 a minute). Each dancer keeps a dance for 4 or 8 bars (his own), changes on a bar line at moments of his own, starts the loop at a beat of his own and is a twentieth of a beat late at most (his own); the programme's slot gives the levels' shares (sunset 70 % calm, the funk and house hours 40 % peak, closing only calm); nobody within 1.9 m has the same dance (the lower number chooses first). The DJ keeps the rule-made `dj_pose`; without the clips (an old asset, `VIBE_NO_DANCE_CLIPS`) the dancers do `dance_pose` as before.
  - *The groups* (`plan_groups`): the bar's people in beach dress who stand with others (spot style 6: `group`, `roof`, ...) within 2.3 m of each other (a chain) are a group. They turn to its middle (eased, 2.5 a second; back to the NPC engine's yaw when it is over); one talks at a time (`grp_talk_a` / `grp_talk_b`, turns of 5 - 8 s, the talker by the group's own dice), the others play `grp_listen` and look at him, a third of turns begin with the listeners laughing (`grp_laugh`), a listener with a glass takes a sip; every 48 s (the group's own moment) a toast: everybody with a glass raises it toward the middle (`carry::carried` moved there, a touch at 1.25 s), then drinks. Who has just come (stood under 3.2 s) greets the nearest one already there - a handshake (both right hands to the middle between them, three pumps: the hold layer) or, one time in three, a hug (both step 0.3 - 0.5 m in, the free arms round the other's back; a glass stays in its hand: a one-armed hug); the two face each other. Who leaves a group waves as he goes, and the nearest of it waves back (`Gesture::Wave`).
  - The talkers' clips stand upright (trunk lean 2 - 7 degrees against 16 - 17 for the old `st_laugh_*` the bar's standing talkers played); the people on the STOOLS still play `bar_talk` / `bar_idle` (30 / 22 degrees) - the hunched backs at the counter are not fixed by this.
- **Cost**: per dancer and talker one clip sampled, as any NPC with a clip; the frame's planning is O(n^2) over the shown dancers / group people (at most 64 each; 18 + ~12 at the height). Not timed separately.
- Pictures (`build/trshot`): `dance_peak_s0..s2`, `dance_peak` (the floor at 21:36, 0.2 s apart), `dance_floor`, `dance_close_<dance>` (arm_wave, jump_hands, side_clap, sprinkler, disco_point), `dance_group_s0..s3` / `dance_group` and `dance_groupA_*` (a group of three, toasting and drinking), contact sheets `dance_clip_<name>` (6 frames over each loop, stick figures).
- **Not done / open**: the motion was judged in stills and contact sheets only; the generated dances repeat weakly beat by beat (the loop and its length are exact, the accent inside it is where the hips are lowest); a hug and a handshake are hands placed by rule over a standing clip, the bodies do not meet exactly; nobody dances in couples; the greeting happens when a newcomer arrives, the leaving is a wave while walking (the NPC engine does not wait for a goodbye).

Hooks: `VIBE_NO_DANCE_CLIPS` (the bar's people as before: the rule-made dance, the talking hand), `VIBE_TEST_DANCE=<clip>` (every dancer that dance), `VIBE_TEST_BAR_TOAST=<s>` (the groups toast every <s> seconds and all have a glass), `VIBE_NPC_CAM=dance` / `group2` (the eye on a dancer / on one of a group).

### The bar's bottle labels (2026-12-06, late)

The owner: "make the bottles in the bar all have real high quality labels." Every bottle of the back bar, the work top and the fridges carries a printed label of one of 18 invented brands (rum, gin, whisky, vodka, tequila, liqueurs, two beers, two wines; names and designs made up - no real brand).

```
blender -b --python tools/beach/make_labels.py -- <folder with l00.png .. l17.png>   ->  tools/beach/labels_sheet.png   (only for new pictures)
blender -b --python tools/shop/make_goods.py     ->  levels/city/shop/goods.png (the sheet pasted in)
blender -b --python tools/beach/make_beach.py    ->  assets/beach/beach.mesh
```

- **No new texture, no new slot**: the goods atlas (slot `kTexGoods`, 4096 x 4096, loaded anyway) had 15 of its 64 blocks free. The labels are there: cells of 384 x 512 px (the print 368 x 496, its edge repeated 8 px round it for the mip levels), nine in the row at y 3072 from x 512, ten at y 3584 - one cell is spare. `make_goods.py` stops with a message if the goods ever grow into block 49. The atlas goes through the texture cook as before (block-compressed, all mips).
- **`tools/beach/labels.py`** is the one table: per brand its name, the paper put under a picture that came with clear parts, its glass, its cap and the bottle shapes it is sold in; `label_cell` / `label_uv`. `make_labels.py` scales the pictures by area (in linear light) into `labels_sheet.png` - the pictures themselves (880 x 1168, 33 MB, from an image generator) are not in the repository; the sheet is what is kept.
- **The bottles** (`make_beach.py`: `bottle`, `square_bottle`, `beer_bottle`, `label_arc`): a label is 12 triangles on a round bottle (an arc as wide as the print's shape makes it, smooth normals), 2 on a square one, 8 on a beer in the fridge, all of the ONE material `label` (`levels/city/code/beach.cpp`: `kTexGoods`, tile 1 = the uv as written) in the zone `d30_bar` - one group, one draw, shown within 30 m, streamed with the place. Round bottles went from 8 to 12 sides. Brands come in turn from a shuffled bag per shape, so a shelf shows them all. New glass `glass_k` (dark) and `glass_o` (orange).
- **Rule**: the labels have their own random stream (`RL`); the old calls on `R` in these functions are kept with their results unused, so `beach.col`, `beach.nav`, `bar_roof.mesh` and the rest of the model came out byte for byte the same. Another brand: a picture `l18.png`, a line in `LABELS`, the three scripts.
- **What is in them** (the owner, same evening: "the bottles have no liquid in them - they look empty"). Glass is drawn after the lighting over a copy of the frame (`render/glass.cpp`), so a drink is plain SOLID geometry inside the glass: it is in the depth and lit as anything, and the glass pass tints and bends it - it cannot sort wrongly, and a second glass layer would not show (glass is not in the copy the glass reads). `make_beach.py liquid()`: the glass's own profile drawn in to 93 %, cut flat at the fill level, 8 sides (4 in a square bottle, 6 in a beer). `fill_level()`: full to the foot of the neck; about one open bottle in four is part-used (25 - 90 % of the body); wine and beer are full. No draw of its own: the drink is part of the `label` material, its colour a 64 px tile of the spare cell (`labels.py LIQUIDS`, `liquid_uv` - every vertex reads the tile's middle; `make_labels.py` paints the tiles). Per brand: amber (whisky, aged rum), gold (rested tequila), dark (black rum, coffee liqueur), orange, green, red, pale blue (the coastal gin), beer, white and red wine. **`clear`** (vodka, white rum, tequila blanco, the botanical gin) is its surface and a 4 mm rim alone: a clear drink shows by its level, a solid body would be milk. The glasses: a guest's tumbler has two fingers of whisky, a cocktail glass a coloured drink (`glass(c, kind, empty)`; the bartender's clean glasses and the hanging ones stay empty; the tall drinks had theirs).
- Cost: 15,000 triangles more (314.1k; 1,800 the labels, the rest the drinks - within 30 m only), no memory (the atlas was there), nothing per frame; two more groups (`d30_bar.label`, and `d30_deck.label` for the tables' glasses).

### No grass on a boardwalk: ground cover footprints (2026-12-06, late)

The owner: "the road from beachfront to town has grass over it. make some kind of algorithmic rule that when there is wooden road there is no grass. must be scalable." The stairway from Shoreside's car park down the bluff (west of the sand: x 1951.5 - 2018 at z 2667) stood in the turf - blades through the treads, the upper flight hidden.

**THE RULE** (`engine/ground_cover.h`, no engine types; tests `tests/test_ground_cover.cpp`, tag `[cover]`): whatever is BUILT ON the ground to be walked on - a boardwalk, a plank path, timber stairs, a deck, a pier, a platform - declares its FOOTPRINT, and no grass, turf, flower, heath or litter grows on a footprint nor within `cover::kMargin` (0.3 m) of its edge. No rule names a place and no place is listed in a rule: the grass asks a registry, the place's own data fills it.

- **Who declares**: the model's sidecar (`<model>.col`) or a site's file (`<id>.site`, `engine/site_store.h` - what a server sends) - one line a footprint, `deck <x0> <z0> <x1> <z1> <width>`: a strip `width` wide along that line, square ends, in the place's own coordinates. Any direction: a diagonal walk is one line. Nobody types the numbers for a model: `tools/beach/beach_lib.py DECK(x0, y0, x1, y1)` is called BY the functions that lay planks, treads and decks (`planks`, `stairway`, `deck`, `steps_run`), through the script's own transform - a walk that is modelled is declared. A new model script: call `DECK` where it lays a walk and write `DECKS` as beach.col's are written.
- **Who reads it**: the place's loader gives every line of its file to `cover::parse_line` and the strips to a `cover::Footprints` under its own name - `cover::home().set("beach", strips)` (`levels/city/code/beach.cpp`); the site slot: `cover::site().set("site", ...)` in `load_site`, `remove` in `unload_site`. A place that is given back takes its footprints with it; the registry's `serial()` goes up with every change.
- **Who asks**: (1) beyond the home tile, the near ground's bake (`veg_stream.cpp wv_nf_poll`): `gather()` the strips that touch the 512 m window, and after the bake's rows are made `cover::cut_alpha` writes alpha 0 into every texel within `cover::bake_reach(1 m)` of a strip. EVERY kind of grass out there reads that alpha, at every distance it is drawn at (`tuft_place.comp`: the long tufts, the turf and its far ring, the flower field, the heath's kinds, the litter; `grass_raymarch.frag`: the lawn), so there is nothing to pop; in the pictures no grass shadow was left on the treads either. A changed serial makes the bake again - the old one stays in use until the new one lands. (2) Inside the home tile: the lawn mask (`terrain_textures.cpp`, each strip's own texels) and every scattered plant and the long tufts' rules picture (`scatter.h ScatterParams::blocked` -> `cover::home().covered`). *RULE*: a loader that registers footprints after start-up inside the home tile must have the lawn mask made again (`init_grass_mask_texture`); nothing does so yet - all of home's sidecars are read before the vegetation.
- **Why a quarter and three quarters** (`bake_reach`): the bake is 1 m a texel, read bilinearly, and a blade may stand where the interpolated alpha is over 0.25. A texel is therefore cut when its middle is within margin + 0.75 texel of a strip; then no point on the walk or in its margin is over 0.25 wherever the walk falls between two rows (the test goes through ten alignments), and the bare band beside a walk is 0.3 - 1.3 m by its place on the grid. (The first version cut within the margin alone: the test found alpha 0.45 on a plank's end.)
- **Cost, and why it is the same with a thousand places**: the registry is a 64 m grid of strip numbers - `covered()` looks at the strips of one cell, `gather()` at the cells of its box (test: 10 000 far places, the question at a walk still looks at 1 strip). Nothing runs per frame: the cut is part of the bake's background job (made again when the camera has moved 72 m), and costs the strips' own area in texels - not strips x texels. At the stairway (1280 x 720, `VIBE_LOG_GRASS=1 VIBE_PROF_ALWAYS=1`, one run each, the last three `gpu-passes` lines): `w_g_turf` 1.65 - 1.73 ms without the cut, 1.52 - 1.59 ms with it (24 958 -> 23 948 clumps: the ones that stood in the stairs); `c_place_turf_far` 0.07 both.
- **What is covered now** (the 8 `deck` lines of `assets/beach/beach.col`): the plank path from the car park and the stairway down the bluff (one strip, 66.5 x 1.7 m - the one that was overgrown), the boardwalk on the sand and its branch, the bar's deck (18 x 24 m) and its two flights of steps, the pier and its head. The last six lie on the bay's sand, where nothing grew already (`beach_sand`); they are declared all the same, so they stay bare if the sand's edge moves. Not through this rule, and bare by their own: the office's timber deck (inside its terrace's `nograss` rectangle), the buildings' plots and slabs (`nograss` lines -> `home_grass_cuts_`, axis-aligned boxes - the older, hand-declared kind), road bridges (the roads' own rules).
- **Hook**: `VIBE_NO_DECK_CUT=1` - the footprints are not cut out of the bake (a before / after picture).
- **Seen** (`build/trshot/deckgrass_before_* / after_*`): the stairway from 15 m beside it and from the sand 20 - 90 m off, the bench path from on it, the bar's deck. **Found, not fixed** (the model's, `make_beach.py`; `deckgrass_after_near.png`) (fixed 2026-12-07, "The beach, second round"): on the first metres from the car park the plank path does not show - only the last metres before the stair head do. With the grass gone a bare strip of earth with grit lies there instead of planks. Likely cause, not measured: the script's height profile starts at x 1966 and is taken as level west of it, and the drawn ground there is higher than the planks.
- **Not done**: trees and bushes are not asked (a streamed bush can still stand in a walk: the woods have their own `clear trees` claims); `nograss` rectangles and `home_grass_cuts_` were not moved onto the registry (they work; one mechanism would be tidier); a site file's `deck` cuts the grass but draws nothing - a site has no walk models yet.


### The beach, second round (2026-12-07): lanterns, neon, info board, dressing, a bigger car park, a wider beach, the sea in front of it, the dunes

The owner's list (agent "beach"). The model's new parts are `tools/beach/dressing.py` (exec'd by `make_beach.py`, its own random stream `RD`, so nothing older moved); run `blender -b --python tools/beach/make_beach.py` and `make_party.py` (the slope changed) after any change of the ground's numbers.

- **The sea in front of the beach (10b: "elevated ... a weird light part of the sea circled around it").** Measured first (`VIBE_DUMP_MAP` now also prints the water's level beside the ground's heights: `[map] level z ...`): the level there is the sea's (19.9 m) everywhere - not a raised water. The ground was the cause: the natural coast plunges (20 m under the sea 15 m off the bluff, 55 m down 150 m out) and the `ground slope`, carried on under the water by six discs, laid a sand PLATFORM in that deep water - level with the beach's slope out to the discs' rim 7 m down, then a 38 m wall inside its 12 m blend. The swell calms over shallows (`terrain_rm_water.glsl wt_swell_shore`: it fades by the depth over 2 + 39 S m), so the platform read as a calm, pale plate and its wall as a sharp light ring. Fix, root first: the slope's outline now ends 8 m beyond the waterline (`kRect`, 0.4 m down; the discs are gone) and **`ground feature beach_shore`** (place `beach_shore` after `beach` in `home.places`, shader number 2; CPU `engine/beach.h shore_ground`, GPU `shaders/beach_shore.glsl bs_ground`, included by `world_map.glsl` - KEEP IN STEP) carries the bed on as a shoreface: the slope bent down from `kShoreX` by `kShoreK (x - kShoreX)^2` (1.6 m deep 5 m out, 5 m at 10 m, 17 m at 20 m - as steep as the natural coast beside the bay, so the calm strip in front of the beach is as narrow as theirs), taken where it lies ABOVE the ground under it (max) - it meets the natural bed about 30 m down and never digs below it; across the bay's ends it fades out over the slope's side blend. Tried first and dropped: a gentle curve under the platform (min) - the plate stayed, only smaller, and beyond its rim the curve dug a trench under the natural bed. The model's `ground()` has the same curve (the pier's piles reach the bed). Tests `[beach]`: never digs, monotone, no wall (its fall grows by < 5 cm per half metre over a blend like home's there), shallow where people paddle, deep 50 m out, the natural bed where it is lower.
- **The shallow band's hard outline (2026-12-07, second pass; the owner, from above: a pale shallow-water band round the beach whose outer edge is a hard straight-sided outline).** Two causes. (1) THE SEA'S COAST FADE: the swell and the wind sea calm toward a coast by its distance, read as depth / the bed's slope (`ww_shore_dist`) and taken only within 60 m of depth (`terrain_raymarch.frag` sea hit, `water_grid.vert`, CPU `water_fx.cpp water_swell_height`). That is a distance only on an even slope: where the bed bends - the curve above meeting the natural bed in a max, a steep coast - it jumps, and at the 60 m cut the fade went from a fraction to 1 at once. Calm water reflects the sky smoothly and reads pale: a calm plate with a hard edge. Now the fade is also by the depth (`max(dk, smoothstep(25, 55, depth))`: deep water feels no coast) in all three, and (2) the surf's fronts, placed by the same depth / slope, are kept to shallow water (`water_surf.glsl su_at`, CPU `surf_eta`: faded out from 3 H0 + 1 to 6 H0 + 2 m down - a wave shoals and breaks where the water is a few of its heights deep; they had been drawn over 10 - 50 m of water where the bed bends, in rings). (3) THE SHAPE: the steep curve (5 m down 10 m out) showed the sand through the water over a 10 m strip that ended in a line, and its ends were a 15 m blend - straight sides. Now one smooth curve, gentle near the shore and ever steeper (`kShoreA d^2 + kShoreC d^3`: 4.2 m deep 30 m out, 12.7 at 60 m, 32 at 90 m - the sand fades out of sight over ~45 m), meeting the natural bed in a SMOOTH max (`kShoreSoft` 12 m, only from 40 m out; to nothing over the outline's last 15 m), and toward the bay's ends it sinks away (`kShoreEndDrop`, more the further out) over 80 m. One curve, not a shelf and a drop: depth / slope stays even across it, so the calming shows no ring. Tests `[beach]` changed with it: 30 m out between 2.5 and 6 m deep, 60 m out over 6.5 m, no fall steeper than 1 in 3 where the bed is still seen, the ends sink at no more than 0.25 m a metre. Pictures: `seafx_beach_top` (before) / `seafx_beach_top_after`, `seafx_beach_low`.
- **A wider beach (10).** The sunbeds' seaward row stood 0.77 m over still water, within the tide (0.3 m) and the swash (up to 0.6 m). The slope is now 1 in 20 (`ground slope 23 at 2018 2667 to 11.4 at 2250 2667`; `beach.h kSlopeLowX` 2250, `make_beach.py` / `make_party.py` `SLOPE`): the waterline lies 62 m out (46 before), the dry sand is 16 m wider, the beds' seaward row stands 1.37 m over still water - above the tide and the gale's swash together - and the rocks at the bay's ends stand on the sand's edge. Everything on the sand is the script's, on the same line (regenerated).
- **Lanterns on the way down (5).** `path_lights`: 18 posts - weathered poles with a rope lashing, an arm and a paper lantern in a cage of bamboo ribs (`paper`: a warm glow from dusk; a 38 cm woven shade first read as a clay pot) - on alternate sides of the plank path on the bench (the festoon zig-zags over it), every 14 treads down the stairway's south side, along the boardwalk's north side and the branch to the bar's north steps; between them festoon strings (black cable, a socket and a 4 cm warm bulb every half metre, the bar's `bulb` material: lit from dusk, out when the bar closes like the bar's own). Each post is a cheap light of its own (`beach.col light ... 4`: reach 7 m, `kVlSprite` - no shadow ray): 17 more cheap lights at night.
- **The name in neon (6).** `neon_sign` + a stroke font for capitals (`NEON_FONT`: lines and arcs as the glass is bent) and a wave mark: 8.5 mm glass tubes 7 cm off a dark navy board on clear standoffs, dark electrode housings where a stroke ends. Two signs: over the front eave facing the sea ("THE / TIDELINE / BEACH BAR", where the driftwood board with painted letters was) and on a new timber gateway over the branch walk to the north steps, facing the boardwalk and the stairs (what you see coming down from the car park). Materials `neon_p` / `neon_c` / `neon_a` (pink, cyan, amber; the cores under ~1.7 - brighter, the tone mapping drew them white) and THEIR GLOW ON THE BOARD: two flat bands along every stroke just off the board (`_h1` 5 cm, `_h2` 13 cm, dim): a 1.7 cm tube is under a pixel from 20 m, and from the beach only the vertical strokes were left as dotted lines - the letters are read from afar by the bands, without a bloom blob. **How lit**: each sign's box is a `neon` line in `beach.col`; `beach_bar_lamps` (castle_mesh.cpp asks it for every lit part) answers a part inside a box with `g_neon_k`: 0 by day, struck when the bar is open and it is getting dark (night > 0.22) - 2.8 s of flicker (lit or not by a hash of the time in 70 ms steps, lit more often the longer it has been on), then steady; out at closing. Two cheap lights a sign in the tubes' colours (kinds 5 pink, 6 cyan: reach 4.5 m) light the board and what is round it.
- **The info board (7).** `info_board` at the foot of the stairs, facing the boardwalk: a timber frame under a shingled roof, a navy header ("SHORESIDE BEACH"), three printed panels - BEACH RULES and FLAGS (five flag pictures: red over yellow, red, yellow, chequered, orange windsock); RIP CURRENTS (a picture of a rip and the swim-parallel way out) and SHARKS (a fin); ROCKET LAUNCHES (a rocket; the launch site down the coast, the horn, the zone, debris on the sand) and DID YOU KNOW? - a footer with the hours, and a small arrow board to the bar. **Letters and pictures are geometry, not a texture** (sign_lib.py: the font's outlines filled with triangles; pictures from its flat shapes): no texture slot was free (all 53 are taken - one more would grow every sampler array) and the goods atlas has no room, and geometry is sharp at any distance. The small print (3 cm capitals, readable from about 2 m) is drawn with the curves in fewer steps (`RES = 1`: a third of the triangles) and only within 25 m (`d25_board`, 45 600 triangles); headings within 60 m. The old small sign there is gone (its rules are on the board).
- **Dressing (8).** Driftwood logs at the dunes' foot, three rescue posts (a roofed box, a ring, a throw line), two flagpoles with the red-over-yellow flags (the lifeguarded area's ends, as the board explains; they sway), a fisherman's drying rack by the boats (a net of green cords 10 cm apart - `net_cords`; a sheet of the cord's colour read as a black wall - with cork floats, a crate of glass floats, oars, a rope coil, lobster pots), three striped deck chairs at the quiet end, a paddle-board rack with paddles in a barrel by the surf rack, kegs and crates of bottles behind the bar's back wall, four big terracotta pots with palms (`pot palm`) at the stairs' foot and along the boardwalk. All part of the streamed place, with the model's index-list LODs.
- **The car park (9).** Its aisle runs on north out of the quarter's terrace to a dead end 49 m from the mouth (23 m before): `make_shoreside.py PARK_END` (85; `residential.h kParkLength` 49 - keep in step), bays on both sides all the way (35, 15 before), four more lamps, a fence along its west side and its end, the hedge east of it opened where the beach's plank path leaves. Its ground is the place `shoreside_park` (`ground flat 48.5 blend 20`, woods and trees cleared; the paving's sink runs on under it). Of the bays 26 can be turned into and backed out of (`beachcars::usable`; 6 before), 14 are guests' bays (`guest_bay`: every second one). **More people come by car**: `beach_day.h kDayCars` 7 (4), `kEveningCars` 5 (2) - 21 of the 26 day guests and 15 of the 30 evening guests, so **`npc::kMaxAgents` 336 (330) and protocol 45**. The three people who stood chatting in the aisle by its mouth (a `group` spot of `shoreside.nav`, in the cars' way) stand on the grass by the plank path's start now. Test `[beach]`: the bays as `street.col` has them, 26 usable, 14 guests' bays, enough for every car; the day with cars (they park, their people walk down, the day's cars leave and the evening's come, nobody and no car appears or vanishes anywhere but at the gate, a door or the top of the road) with the 12 cars.
- **The plank path at the car park (known flaw of the first round).** Its boards lay 9.5 cm over the bench, so the first metres were under the ground as drawn (its relief, the paving's feather). It stands on short posts now, boards 26.5 cm over the bench, coming down to the treads' height over the last 4 m before the stair head; a step at the car park's end.
- **The dunes (30: "like artificial balls").** `dune_field`: one heightfield along the bluff's foot (two stretches, north and south of the bar) instead of a row of lumpy balls - four long ridges whose crest wanders (two sines along the beach), each a raised-cosine profile with a long gentle windward slope to the sea (3 x height + 1 m) and a short steep lee to the bluff (1.75 x height + 0.45 m, about 35 degrees), saddles where the wind broke through, small grass-held hummocks in front with a sand tail to the lee, wind ripples (0.85 m, 1.6 cm, a little bent) on the windward faces, faded out where it meets the bluff and the rope fence. 0.3 x 0.45 m grid, 11 000 triangles, crests up to 2.4 m, the dunes' painted `sand` a paler colour now (0.58, 0.52, 0.40: the dry sand at their foot - the old one drew them as a brown bank); marram (`plant grass`) in clumps, thick on the crests and windward tops, thin on the lee; colliders: 2 m cells under the surface. The sand fences' drift "blobs" are gone; the fences stand a little further out, the dune's foot over their lower boards.
- **Two engine rules changed on the way**: (1) a LIT part (`full_emissive`: lamps, bulbs, neon) gets no coarser index lists (`castle_mesh.cpp make_mesh_part` and the start-up asks) - the simplifier took whole strokes of the neon away from 20 m on (`VIBE_NO_MESH_LOD=1` showed the sign whole); lit parts are small, so the triangles that costs are few. (2) `kGpuStamps` 32 -> 40, `kGpuShapes` 96 -> 104 (`engine/world_places.h`, `shaders/scene_ubo.glsl stamp_*`): the shoreface and the car park's north end together with the place packages (the engine round's demo pavilion) were one entry more than the list held (`tests/test_place_package.cpp`); the discs the beach gave up freed shapes, not entries.
- **Cost**: the model 421 000 triangles (309 000 before: the board's small print 45 600 within 25 m, the dressing 21 300, the neon 12 300, the lanterns and festoons 11 600, the dunes 11 000), 51 lamps in `beach.col` (25 before: the lanterns' 17 and the signs' 4 are cheap lights, kVlSprite). Not measured per pass.
- **Seen** (`build/trshot/beach_*.png`): `seaB_before` / `seaB_after` and `ring_before` / `ring_after` (the sea from above), `low_before` / `low_after` (the beach from a low angle with the waves), `dunes_before` / `dunes_after`, `path_dusk`, `neon_beach`, `neon_gate`, `board_whole`, `board_close`, `decor_nets`, `carpark`, `pathstart`.

## The power station and the power lines (2026-12-06)

The owner: "make a high quality nuclear power station, a few miles east of airfield. also make powerlines. make them high quality. the power station must also be high security premises."

- **Where, and why not east**: east of the airfield is open sea - the coast runs north-south 250 m beyond the runway's end, and 600 m out the bed is 45 m under zero. The station stands on the coast **3.5 km north-north-east of the airfield**: plot x 1565..1845, z -4060..-3460 (place `power_station` in `levels/city/world/home.places`, origin 1705 / 30 / -3760; `engine/power_station.h` - keep in step), a terrace at 30 m cut into the seaward slope (the hill behind gives way over 70 m), its east edge a sea wall with the cooling water's intake and outfall in the sea. `power_station_paving` sinks the ground 0.4 m under the plot, which is paved from fence to fence (a drive pad and `paved_colliders`, as the works depot's yard). **From the airfield's ground the hills hide the towers** - what stands over them is the steam; from the air and from the coast road north of the airfield the whole station shows.
- **Where the code is**: `engine/power_station.h` (the place as numbers), `engine/power_line.h` (the lines' rules - no engine types; tests `tests/test_power_line.cpp`, tag `[power]`), `levels/city/code/power_station.cpp` (the station: streamed model, far version, lights, steam), `vk_engine/places/power_lines.cpp` (towers, wires, yards), `vk_engine/state/power.h`, `engine/highway.cpp build_power_road`, `places/gates.cpp` (its booms), `npc_world.cpp` (its people's site), `fx.cpp` + `render/post_fx.cpp` + `shaders/power_wire.*` + `fx_volume.frag` kind 3. Models: `tools/power/make_station.py`, `make_pylons.py`, the helpers both `exec`: `power_lib.py` -> **`levels/city/power/`** (a new asset folder: a release must ship it) - `station.mesh|.col|.nav`, `station_far.mesh`, `pylons.mesh|.def`. The lines: **`levels/city/world/home.powerlines`**.
- **The station's model** (310 000 triangles, 700 parts in 97 zones; a group is `<zone>.<material>[@<metres>]` - a zone is culled and gets its levels of detail by itself, the suffix is `LevelMesh::show_m`, kept to four distances because every distance of a material in a zone is a part of its own): two 150 m natural-draught cooling towers (a hyperboloid shell in ONE piece - a first version in alternate lifts of two materials opened up in its coarser levels and showed the dark inside -, the formwork's lifts as fine lines, rain streaks and lime runs, the ring of diagonal columns over the air inlet, basins, the circulating water pipes), two reactor buildings (drum and dome, tendon buttresses, the equipment hatch, a number), the turbine hall (tall windows, ridge ventilators, the rotor door), steam tunnels, auxiliary buildings, a 110 m vent stack, the fuel store, two diesel houses, the pump house, tanks, pipe bridges, two generator transformers between fire walls with their unit transformers, the 400 kV switchyard (two busbars on post insulators, four bays with breakers and disconnectors, the line gantry), workshops, the administration building, a visitor centre and car park on the public forecourt, floodlight masts, signs (stroke letters from `power_lib.py text`, the radiation trefoil from `trefoil`). Materials: `kPMats` in `power_station.cpp` - existing texture slots only (24 concrete, 40 cladding, painted, bare steel, the mirror for still water).
- **Streaming**: `power_init` reads only `station.col` at start (641 boxes into the level's own collider list - a walker, a car, an aircraft and the server find the place solid at any distance; lights, roofs, the towers' mouths). The model is read on a worker within 1.5 km of the plot, made into parts 6 or 24 000 triangles a frame (uploads and ray-tracing builds not waited for), swapped in (1.5 - 2.2 s from asked to whole), given back beyond 1.9 km. **The far version** (`station_far.mesh`, 2 100 triangles: towers, domes, stack, hall, the plot) is made on the first frame and drawn whenever the model is not in. `VIBE_POWER_FAR_ONLY=1` shows it from close by.
- **The steam** (`power_fx`, called from `fx.cpp render_fx`): over each tower twelve volumes of the fx pass (`fx_volume.frag` kind 3: white, not darkened by the fog volume's sun visibility - that is unknown 150 m up and kilometres off -, its shaded side pale), each born at the mouth, rising 500 m in two minutes, widening and leaning out to sea - a closed form of the time, no state. The aviation lights (46: the towers' mouths and waists, the stack, the domes) are glow sprites that fall with the square of the distance beyond 500 m, a twentieth as bright by day. `VIBE_NO_POWER_STEAM=1`.
- **Security**: a double fence round everything but the forecourt - the inner one 3.6 m with a razor coil, the outer 3.2 m with barbed wire on Y arms, both set in a concrete kerb, 8 m of raked sand between, warning signs every 40 m, a camera mast every 48 m - all solid (a box a fence run); seven guard towers; floodlight masts along the ring road; anti-vehicle blocks as a chicane on the approach, bollards, wedge barriers in the road; **the lock**: a sliding gate in the outer fence (a model, stood open), the gatehouse and canopy, and on the inner fence's line a boom each way of the one gate system (`gates.cpp`: `pair("the power station, in", ...)`, checked 5 s, no tailgating) - a boom that is down is a bar on its lane for every system's vehicles, exactly as the airbase's. Its people are an added site of the NPC world (`station.nav`, added LAST so everybody else keeps his number): 21 soldiers on `guard` spots (the lock, under the towers, along the ring road - they change posts as the airfield's gate guards do), ground crew at the plant, two on the way. They are soldiers of the one crowd system (`npc/crowd.h`: what a soldier does at shots, blasts and bodies) - not tried here; **there is no alarm of its own**, and nothing stops a player on foot at the gate.
- **Network**: `npc::kMaxAgents` 300 -> 330 (its 30 people: the commuters' view numbers begin 30 later) and two booms more, so **protocol 44**.
- **Its road** (`build_power_road`): two narrow lanes off the course's north side at (908, -1726) - a `kSideMouth` record, the sixteenth and last of `kJnMax` - 2 155 m through the hills and along the shore to the plot's south edge, found leg by leg between the way points of `power_station::kRoadVia` as the quarry's haul road is, held to 9 % (14 % over its last 9 m, where it turns onto the plot). No `kEnd` record: the plot's paving is the model's own material. **The next junction needs `kJnMax` raised** (the four places named there).
- **The lines are data** (`levels/city/world/home.powerlines`, `power::parse`): `substation <id> <x> <z> <quarter turns>`, `line <id> <trunk|branch>` with `gantry` / `sub <id> <a|b>` / `p <x> <z>` (a way point: a tension tower) / `cable` (the next leg is buried: a terminal tower at both ends) / `balls` .. `plain` (aerial marker balls on the earth wire). A line that is not understood refuses the file with its number. **The rule that stands the towers** (`power::place`): tower by tower along a leg - the next stands as far on as the land lets it (the even share of what is left at most, so no span is longer than the class's: 340 m trunk, 215 m branch; nearer where the wires would come too near the ground between: a ridge gets a tower), on the highest free spot of that reach's last third - not in water, on a road or under a flyover, in a place (`Ground::blocked`); then every span's catenary is held against the ground (8.5 m trunk, 6 m branch; 4 m more over a road or a bridge's deck, 3 m more over water): the lower tower becomes a tall one, and where that is not enough a tower more is stood where the wires hang lowest. All of it numbers: home's three lines are placed in 80 - 120 ms at start (most of it the question "is a flyover's deck here" asked of every road line; a level with thousands of towers would place them on a worker).
- **Home's lines**: the NORTH TRUNK (14 towers, 3.0 km) from the switchyard's gantry west over the fences, along the hills west of the shore road, over that road and down the strip between the road loop and the sea to its last tower north of the airfield, marker balls on its last legs; from there a buried cable to the airfield's yard (on the bench beside the coast road, 175 m off the runway's line and below its level), on under the approach and along the coast road - the hills beside that road are no ground for towers; the RIVER CROSSING (3 towers) from the river's north bank over the river and the castle lane to the launch site's yard on the west rim of its terrace; the SHORESIDE BRANCH (18 towers, 2.1 km) round the launch site, over the interchange's west arm and the south highway to Shoreside's yard north of the quarter's road. Two of the three yards stand on terraces of their own (`power_sub_airfield`, `power_sub_shoreside` in home.places). **Keep lines out of the home tile**: its ground is a stored grid the placing does not read (the trees' layer blocks towers there).
- **Towers** (`make_pylons.py`): a 46 m double-circuit lattice tower - four legs, K and cross bracing, three cross-arms a side as trusses, cap-and-pin insulator strings with grading rings, the earth wire's peak, a climbing guard on every leg, step bolts, number and danger plates, concrete feet 5 m deep (the ground under a tower is seldom level; 8 200 triangles) -, a tall one (58 m, a beacon) and an angle / terminal one (tension strings, jumper loops); the branch's are the same at 0.62. They are KINDS of an object field (`places/objects.cpp`: meshes, levels and ray-tracing structure once however many stand; 512 m cells within 7 km). Added to the object fields for this: **a part's own distances** - `show_m > 0` drawn only within, `< 0` only beyond, times the object's size - so a tower's lattice (8 000 triangles) is drawn within 450 m and its SILHOUETTE (156) beyond. Solid: 1 078 boxes in the level's list (legs, body by height, cross-arms cut along their length). Their feet and the yards are ground cover footprints (`cover::home().set("power_lines", ...)`: no grass through the concrete).
- **Wires** follow `power::Catenary` with fixed samples per span. `power_lines_fx` keeps the six conductor pairs, their spacers and the earth wire within 1.8 km, fading from 700 m. As a pair approaches one display pixel of separation, its strands converge and one fades out. `engine/power_wire.h` sets the spacing, radii and sampling rule. `fx.cpp` uploads centrelines to the frame's FX buffer. `post_fx_run` draws them once in display-sized HDR after temporal reconstruction and motion blur, before glare and tone mapping. `shaders/power_wire.vert` expands each strip around an unjittered centre and `power_wire.frag` filters subpixel coverage and checks visibility against the jittered scene depth. `VIBE_POWER_WIRES_THIN=1` shows unfiltered physical widths. Nearby tubes are for ray-traced shadows. Aircraft collisions use `power_wire_hit` independently of the visible strips.
- **Measured** (RTX 4080, 1280 x 720 test window, the per-pass profiler's last six lines and the frame's CPU line, each view with and with `VIBE_NO_POWER=1`, one run each): standing at the gate 4.0 ms GPU / 5.6 ms CPU frame against 6.2 / 6.1 without (the bare terrace's ground and grass cost more than the paving that covers them); from the airfield's east end looking at it 7.6 / 7.3 against 7.5 / 7.2 (`fx` 0.38 against 0.11 ms: steam and wires); flying along the trunk at 60 m/s (2 100 frames) a run's mean 9.0 against 8.6 ms, CPU 8.1 against 7.8; flying at the station from 2 km (its 700 parts come in) 9.4 against 8.0, CPU 7.7 against 6.2. **No frame over the hitch log's limit in any of the runs** but the screenshot's. Video memory: 9 MB more engine allocations at the first view (3 551 against 3 542 MB: the far version and the towers' kinds); the station's model while it is in was not measured by itself (by its data: 310 000 triangles, some 40 MB of vertices and indices with their levels, and its ray-tracing structures).
- **Second pass (2026-12-07): the steam as one body, towers that fade, wires that are seen.** (1) *The steam read as a stack of balls*: the smoke's density carves a ball out of every volume and the puffs stood further apart than their radius at the mouth. Now `fx_volume.frag` kind 3 has a density of its own - soft from the middle to the rim, the billows only ruffling it - and the fourteen volumes a tower overlap all the way up (a puff rises slowly at the mouth, where it is small, and faster as it widens: never further from the next than half its radius), thinning toward the top; a volume's "age" carries how much it is night (a third of its light then: a dim column against the stars). **Two things found on the way**: the fog volume's fog is not asked for steam (it is made for what stands in it near the ground - the steam has its own distance haze), and a sunlit white cloud at the smoke's own strength is far over the picture's white: the local tone mapping (`ltm_strength`, on by default) then presses the whole column to one flat grey - its light is 0.64 of the smoke's. With local tone mapping on the column is still light grey rather than white (`ltm_strength = 0` shows it white); that is the tone mapping's doing with every large bright thing against the sky. (2) *The towers popped at 450 m*: an object's part with a distance of its own (`show_m`) now changes over 0.85 .. 1.15 of that distance in a dithered cross-fade - `ObjDraw::fade`, the share of its pixels drawn, through the batched parts' own screen-door dither (`part_batch.glsl part_lod_dither_drop`, `PartInst::lod_fade`): the lattice thins out while the silhouette fills in. For every object field's kinds, not the towers alone. (3) *Wires were gone beyond 600 m*: a ribbon's opacity is never under `kWireFloor` (0.22; the earth wire 0.13) within `kWireKeep` (1.5 km) and fades from there to `kWireReach` (2.4 km) - thin dark lines to a kilometre and a half, still 2.6 pixels wide with the tent across, so nothing crawls. Cost, measured (RTX 4080, 1280 x 720, at the gate looking up at both columns - they fill a third of the picture): the fx pass 0.47 ms against 0.13 with `VIBE_NO_POWER_STEAM=1`. It was 3.3 ms with the smoke's own march: the steam has 14 steps instead of 40 (its density is smooth), three octaves, no domain warp and one shadow tap. From the airfield's end the fx pass is 0.38 against 0.12 ms without the power content, as before. Seen: `build/trshot/power2_*.png`.
- **Hooks**: `VIBE_NO_POWER=1` (no station, road, lines, people; the terraces stay), `VIBE_LOG_POWER=1` (streaming, every support, short spans, what the wires cost), `VIBE_POWER_FAR_ONLY=1`, `VIBE_NO_POWER_STEAM=1`, `VIBE_NO_POWER_WIRES=1`, `VIBE_POWER_WIRES_THIN=1`. `VIBE_DUMP_MAP` shows the lines, the towers (tall ones red), the yards and the plot (drawn into the plan's file at the end of `power_lines_init`: the plan is written before the places are made).
- **Seen** (`build/trshot/power_*.png`): `overview_air`, `gate`, `guard` (the lock from the forecourt), `towers`, `reactor`, `switchyard`, `night`, `landmark_airfield` (the steam over the hills from the runway's end), `landmark_air` (from 330 m over the airfield), `pylon`, `pylon_foot`, `line`, `wires_far`, `substation`.
- **Not done / open**: (1) no patrol vehicle on the ring road, no workers' cars or lorries with the station as their destination, and whether the traffic takes the new road by itself was not looked at; (2) the sliding gate is a model that stands open - the booms are what holds a vehicle; a player's car is not held by a boom, as at every gate; (3) no wooden distribution poles for the last stretch; (4) the guards have no behaviour of their own at this site (no challenge, no alarm); (5) an aircraft against a wire or a tower was not flown - the test is the unit test of `span_hit` and the same box test every building has; (6) NPC aircraft do not know the towers; (7) the towers' lattice is swapped for its silhouette at 450 m without a cross-fade; (8) the steam is a column of round volumes - from near its puffs read as balls; (9) the test window's local tone mapping draws a bright band round everything dark against the sky - wires and towers too; (10) the line placing runs on the main thread at start; (11) the buildings have no interiors and no doors that open (2026-12-19: the turbine hall and its annex have, below).

### The power station's insides (2026-12-19, agent "nuclear")

The owner: "much more high detailed: textures, objects, etc., buildings, interiors. It must be hyper realistic." The turbine hall and the electrical annex along its west side can now be walked into.

- **Where**: `tools/power/station_inside.py` (exec'd by `make_station.py` after `power_lib.py`). Every group it makes is in a zone `ih_*` (the hall) or `ia_*` (the annex); `make_station.py` writes those groups to **`station_in.mesh`** and everything else to `station.mesh` as before.
- **Streaming rule**: `place.pkg` `box hall`, `stream inside station_in.mesh read 160 free 220 below 60 from hall after main`, `detail inside in 110 out 130 from hall with near draw inside:*` - the inside (67 000 triangles, 141 groups, nearly all `@80` / `@200`) is read only near the hall and never from the air (the shopping centre's rule). The shell's doorways are in the main model: from further off you see into a dark doorway.
- **The shells are not solid boxes any more**: `hall_colliders` writes wall boxes (0.3 m) with gaps at the doorways, the hall's roof as a slab, the annex's upper floor as one solid block over its 3.6 m ceiling, the corridor wall and room walls (0.2 m). Plant you would walk into is solid (pedestal, casings, generator, pumps, cabinets, lockers, benches, desks, battery racks, pipe stands); the turbine pedestal (1.4 m) has steps of 0.2 m at both ends and handrails as colliders round its deck. Doorways: the hall's south personnel door (1.6 m), hall <-> annex corridor (2.0 m), the annex's west STAFF ENTRANCE into the change room (1.4 m), and a 1.2 m doorway from the corridor into each room. The other doors stay painted leaves.
- **Levels and grouping (the rule for this place)**: four files, all streamed by the package loader, nothing at start-up.
  | level | file | triangles | drawn | read / freed |
  |---|---|---|---|---|
  | inside (a detail on near) | `station_in.mesh` | 66 700 | within 110 - 130 m of the hall's box, not from above 60 m over it | 160 / 220 m |
  | near | `station.mesh` | 309 700 in 112 zones, 837 parts | to 1 400 - 1 700 m | 1 500 / 1 900 m |
  | mid | `station_mid.mesh` | 65 300, 24 parts | to 4 500 - 5 000 m | 5 500 / 6 500 m |
  | far | `station_far.mesh` | 2 100 | beyond | 14 / 16 km |
  A ZONE is a cluster by area (a building, a fence run, a bay of the switchyard) and outside vs inside (`ih_*` / `ia_*`); each zone-material is one part with the engine's pregenerated index-list levels and the contribution cull. Small detail sits in the zone's `@80` / `@200` / `@500` groups (`power_lib.gname`): dropped first with distance. The middle level is made by the same builders (full towers, reactors, stack) with the near model's groups under 500 m left out, the rest as blocks.
  **Instancing**: not done here. The package model's repeated parts (fence posts, insulators, mast lights, valves) are merged per zone and material - one draw per part, batched - not GPU instances. Real instancing would mean moving them to object-field kinds (as the pylons) or `design`/`plot` (quarter turns only); left open.
- **Round 2 (2026-12-19): textures, weathering, exterior detail, instanced fittings.**
  - *Its own textures* (`tools/power/make_station_tex.py` -> `levels/city/places/power_station/tex/`, slots **63 - 66** =
    `VulkanEngine::kTexNuclear`; `kTextureCount` 63 -> 67, so `cube.frag`, `deferred_lighting.frag LP_TEX_COUNT`,
    `lsd_capture.frag`, `scatter.frag`, `nm_height.glsl`, `part_imp_bake.frag`, `light_port.cpp` and `nheight::kMaxSlots`
    (64 -> 72) moved with it; loaded in `world_textures.cpp` next to the shopping centre's, the normal map made from
    `<name>_h.png`): 63 cast concrete (4 m: 1 m formwork lifts, 2 m panels, tie holes, rain streaks, efflorescence), 64
    profiled steel cladding (2 m: a trapezoid rib every 0.2 m in the relief, fixings, lap joint, chips, rust spots), 65
    open-mesh grating (1 m; the holes near-black - no alpha test on package parts), 66 the control room's screens (eight
    cells: primary circuit, steam and feed, trends, alarms, core map, one-line, a mimic board, a camera view).
  - *World-space weathering* (`shaders/nuke_finish.glsl`, called from `cube.frag` for slots 63 / 64): blotches of
    8 - 40 m, streaks down walls, efflorescence on concrete, rust bleed on steel - colour only, no new material id, so
    `lv_lit_material` is untouched. A tile never shows twice the same on a tower's shell.
  - *Materials*: the concrete family on 63, the cladding family (and the roofs) on 64, `p_grate` on 65, the screens and
    the panel boards (`p_board`) on 66 with their own uv (`power_lib.quad_uv`, `station_inside.screen_quad`).
  - *Exterior detail* (`tools/power/station_detail.py`): the hall's gutters, corner and plinth flashings, panel laps, a
    roller door on the north gable and the rotor door's guides and coil box, bollards; the cooling towers' formwork
    lifts every metre, a rim walkway with handrail, soot at the mouth, the fill's columns inside the inlet; the reactors'
    personnel airlocks (door, lamp, trefoil), pipe-bridge portals, more streaks, a splash band; kerbs and gullies along
    the inner roads, road lamps, shipping containers, ten staff bays by the administration (parked game cars). The
    hall's windows have glass seen from inside (`p_glass_in`, the inside's stream).
  - *Control room*: the panel uprights show the mimic board, the large displays and every desk screen show the atlas,
    raised access floor (tile joints, air tiles, skirting), rounded desk edges, mice, log sheets, cable runs, chairs with
    casters, armrests and headrests, a clock with marks and hands, ceiling air grilles.
  - **Instancing (designs on plots)**: the floodlight masts (36), the road lamps (10) and the camera poles (32) are three
    designs (`mast`, `lamp`, `cctv`: `.mesh` + `.col` with the collider and the lamp) and 78 `plot` lines between the
    `# PLOTS BEGIN / END` markers of `place.pkg` (written by the script). One model each on the GPU; sets `s` within 450 m,
    `p` (lens frames, glands, bolts, step bolts) within 160 m, `l1` the bare pole within 1 300 m, `l2` a stick beyond.
    Quarter turns only: an aim is the nearest of the four ways. NOT instanced: fence posts (part of each fence run's
    mesh), insulators (part of the switchyard's breakers and posts), valves - moving them would mean a design per kind
    with its own turn rule for every one of hundreds of single parts; they stay merged per zone.
- **The hall's light (round 2, the root cause of the dark hall)**: a room lamp (`lightin`) reaches 12 m
  (`state/lights.h kRoomSpotReach`): the high-bays 25 m up lit nothing at ANY strength (tried 2.6, 5, 80). The light
  that reaches the floor now comes from 9 - 15 m: a wall luminaire on every column at 9 m (`spot`, aimed in and down,
  5.0), a `wash` over each side aisle at 10 m and over the turbine set at 15.5 m (unshadowed sprites, 5.0), a `sky`
  portal at the foot of every window at 10 m (the daylight, 1.5). The high-bays in the roof are what is seen. The floor
  is a neutral light grey (`p_floor` 0.90 0.90 0.87, was green-grey). Pictures `nuclear2_c_hall` (before the fix),
  `nuclear2_f_hall` (after). Rule for any tall interior here: no room lamp higher than ~10 m over what it must light.
- **Round 3 (2026-12-19): density, stairs, rooms, wear, night.** Scripts `tools/power/station_props.py` (yard,
  buildings, wear, night) and `tools/power/station_inside3.py` (the hall's and the annex's things), both exec'd by
  `make_station.py`; everything small in the 80 / 200 m groups of its area's zone.
  - *Yard*: the workshop's yard (forklift, pallets with boxes / sacks / drums, a drum store, the gas-bottle cage, two
    cable drums, a skip, a tube scaffold on the workshop's north wall); two site cabins, a bike rack with bikes, a
    smoking shelter, benches and bins south of the hall; eight hydrants; a fire-water tank; a 30 m met mast (anemometers,
    vanes, guys, a beacon); the emergency siren pole; a heavy-haul trailer with a spent-fuel cask by the fuel store; six
    more staff bays (game cars) by the diesel houses.
  - *Buildings*: every `door()` now has a canopy, a card reader with its lamp, an intercom and a door number (from 101);
    every `building()` lightning rods on its corners and moss / splash dirt at its north foot; every `louvre()` the dirt
    the air leaves below it; pipe racks colour bands and flow arrows every 6 m; roof plant (air handlers, ducts, cable
    ladder, antenna) on the annex, the administration and the pump house; a walkable external stair to the
    administration's first floor; controlled-area and PPE signs; big building numbers.
  - *Hall*: a WALKABLE stair (0.19 m risers, colliders) to the valve gallery, which is solid now (grating, rail, a
    landing); tool cabinets, instrument racks with gauges, hose coils, the laydown area (crates, a spare LP blade set on
    a stand, chain barriers), a workshop corner (benches with vices, a pillar drill, a cabinet), the lube oil skid,
    drip trays under the feed pumps, tags on the valves, insulation jacket bands on the main steam lines.
  - *Annex*: the battery room is y 70 - 95; a BREAK ROOM y 95 - 119 (tables, chairs, a counter with sink and coffee
    machine, a fridge, a vending machine, a notice board, a clock); a WALKABLE stair in the corridor to an UPPER LOBBY
    over the break room (3.6 m, its own floor, walls, ceiling, lamp, the door to the offices, a guard rail round the
    opening; `UP_Y`, `STAIR_Y0`, `UP_STAIR_TOP`, `UP_CEIL` in `station_inside.py`, the upper floor's colliders cut to
    match); the HEALTH-PHYSICS CHECKPOINT in the change room (two portal monitors, two turnstiles); in the control room
    binders on a shelf, mugs, procedures, a status board of alarm tiles, a whiteboard, a kitchenette.
  - *Wear*: oil spots, asphalt patches, tyre wear in the gate's lanes, worn walkways and oil in the hall (decals 4 - 5 mm
    over the ground).
  - *Night*: the outdoor lamps' glass is a warm white (`p_lamp_w`); four floodlights round each dome (`light` lines,
    their housings on the ground); the lit windows and the aviation lights as before. Picture `nuclear2_g_nightwide`.
  - *The grating has alpha*: `grating.png`'s alpha is the bars; `cube_main_surfaces.glsl` cuts the holes for texture
    slot 65 while a bar is wider than ~1/3 pixel (further off the plate stays whole: the mips' alpha would open every
    hole). Its shadow and the traced scene keep the plate whole.
  - *Hall light, round 3*: wall luminaires on every OTHER column (8.0), the side washes 8.0 at x -38 / -12; the blue
    cast gone - the steel (`p_steel_b`) and the turbine casings (`p_tg`, `p_tg_d`) are grey-green now.
  - *Navtiles rebaked* (`build_nuclear/vibe_navbake levels/city/places/power_station`: 966 boxes, 202 tiles): the hall and
    the annex are walkable for the NPC world's navmesh now.
- **Round 4 (2026-12-19): the night, the hall's floor, the file size.**
  - *Why the dome floods barely showed*: they were all-round `light` lamps 0.5 m off the wall - a lamp of that kind
    lights a small patch round itself. Fixed in the data, per light: NIGHT SPOTS with their own reach (`lightin .. spot
    dx dy dz in out night reach <m>`, place_package.h RoomLamp - the existing per-light option, max 96 m): four per dome
    aimed in and up at the drum (reach 45), four per cooling tower at its foot (reach 70), one per floodlight mast aimed
    out and down (a pool, reach 40), two on the name board. They are room lamps: drawn within 60 - 90 m of each.
  - The domes' drums (`p_conc_wd`) keep their warm night lighting in every detail level.
    The name board's letters and board glow at night (`p_sign_*`, `night room`).
  - *Not done*: the steam plume lit from below (it is `power_station.cpp`'s fx volume - code, not data).
  - *The hall's south-west floor*: two more washes over the first bay (x -38 / -30, y -22, 10 m, 10.0).
  - *station.mesh was 53.7 MB* (over the host's 50 MB advice): `power_lib.write_mesh` now writes through
    `tools/mesh/mesh_parts.py MeshParts` (the rule of loading-and-streaming.md "A model's text in parts"): `station.mesh`
    42.4 MB (first line `parts 2`) + `station.2.mesh` 11.5 MB, LF line ends. A release must ship both.
  - *Looked at and fixed*: the bike rack's hoops (round 50 mm tube on ground rails - they read as scribbles), the cask
    trailer's tractor (a cab-over: chassis, cab, windscreen and side glass, grille, bumper, headlamps, mirrors, exhaust
    stack, fifth-wheel deck - it was one red box).
  - Pictures: `nuclear4b_3.png` (night, the road at 300 m), `nuclear4b_4.png` (night, 1.5 km), `nuclear4_6.png` (the
    dome's foot at night), `nuclear4b_1.png` (the hall), `nuclear4_2.png` / `nuclear4_3.png` (people corner, cask).
- **Walls with holes**: `wall_holes` / `wall_in` / `shell_faces` draw a face with rectangular openings (a face looks to the right of a -> b; outer shells counter-clockwise, inner skins clockwise seen from above). The hall's inner skin keeps the tall windows open (no glass from inside: the view out).
- **What is inside**. The hall: inner cladding with a dado, a lined roof, blue steel columns, runway girders and rails, roof trusses, cable trays with cables, an overhead crane (two box girders, end carriages, crab, hoist, ropes, hook, SWL plates); the turbine-generator set on its pedestal (front standard, stop and control valves with actuators, a double-shell HP casing with its joint flange and bolts, three double-flow LP casings with ribs, bolts and labels, crossover pipes with flanges, bearing pedestals with oil feeds, the generator with ribs and coolers, the exciter, the phase busbars into the floor), four main steam lines in through the east wall, feed pumps (motor, coupling guard, pump, discharge with a valve), wall pipe runs (feed water, cooling water, fire main) with stands, flanges and gate valves with hand-wheels, a valve gallery grating with rails and two caged ladders, local control cabinets with indicators and danger plates, extinguishers and hose reels, floor markings (walkways, hazard stripes at the rotor door and the laydown area, drains), signs (hearing protection, hot surfaces, exit, authorised persons), 32 high-bay lamps. The annex: a corridor (vinyl, ceiling tiles, light panels, notice boards, fire points, exit signs), the change room (rows of lockers with vents, handles and name cards, benches, basins, a mirror, hard hats and coveralls), the switchgear room (three rows of cubicles with indicators, yellow keep-out lines, trays), the MAIN CONTROL ROOM (panel walls on two sides - desk-boards, mimic lines, indicator lamps, meters, large displays -, six operator desks with three screens each and chairs, the shift supervisor's desk on a step with four screens, lit ceiling coffers, a clock, the unit's state board), the battery room (two-tier racks of cells).
- **Light**: lamps are `lightin` lines; `roomlights` became `60 90` (by day too, each lamp fading 60 - 90 m; was `110 150 night`), so the rooms are lit by day. Panels, screens and indicators are `glow .. day` materials (`p_lamp_in`, `p_panel_lt`, `p_screen*`, `p_led_*`, `p_exit`).
- **Materials**: the new `material` lines of `place.pkg` (existing slots only: 24 concrete, 26 oak, 29 fabric, 40 cladding, 48 plaster, 49 ceiling tile, 51 painted metal; -1 painted, -4 mirror). No new textures.
- **Not done / open**: the navtiles were not baked again (the hall is no longer a solid collider in `station.col`, but `power_station.navtiles` still has it blocked - nobody is sent inside); no stairs to the valve gallery or the annex's upper floor (ladders are dressing); the exterior (towers, domes, switchyard) is unchanged apart from the doorways; no weathering textures of its own (rain streaks are the existing quads); the windows have no glass seen from inside.

## The airfield round (2026-12-07): the spotters' viewpoint, lights at the mouth, the forecourt's floor, the staff car park, tow trucks

The owner, five items (agent "airfield"): (18) "the other dirt road near the airfield has a dead end. that's good. at the dead
end make a plane-spotting location: a little take-away caravan where you can buy something, a parking spot, some people
spotting etc. make it high quality." (20) "the entrance to the airfield is causing major traffic jams. add traffic lights.
same intersection as at the skyscraper." (21) "the ground is coming through the floor in front of the airfield entrance
building." (25) "on the airfield cars are driving to the airplanes. not good. add a car park where cars park and people walk
to their offices or hangars." (26) "some cars can ghost through other cars. tow trucks for example." **Protocol 46.**

### The plane spotters' viewpoint (item 18)

- The hill track (`highway.cpp build_hill_track`) ends at (1069, 98, -163) above the airfield. The gravel terrace
  occupies x 1052.5 .. 1088, z -198 .. -165.5. The level ground extends 1 m past the brow to keep the runway
  visible from the fence, 3.5 m at the two front corners under the boulders and 4 m on the other sides.
  The bank drops 32 m toward the runway. With `blend 27 rough 0.5`, even its longest slope ends before
  the runway strip at z -250.
- `spotting_paving` lowers the ground 40 cm beneath the entire slab. The ground rises over the next 50 cm
  under the gravel fringe. The fringe meets the slab at the same height so the view from the fence has no gap.
- **A place package** (the rule of the engine round): `levels/city/places/spotting/` - `place.pkg` (a working copy: no checksums),
  `spotting.places`, `spotting.mesh` (30 752 triangles; groups `<zone>.<material>`, the menu's letters, the cups, the bulbs
  as fine detail `d40_` / `d60_`), `spotting.col` (63 boxes, 5 lamps, 3 roofs, the gravel and the viewing step as walks - no
  grass), `spotting.nav`. All made by `tools/spotting/make_spotting.py` (`blender -b --python ...`, 3 s). The places stream
  gives it its far version and levels; nothing of it is loaded by code of its own.
- **What stands there**: a food caravan "FINAL APPROACH" (cream over mint, rounded roof and ends, chrome trim; its serving
  hatch to the east with the flap raised on struts and a red-and-white scalloped canvas awning on two poles; a stainless
  counter outside on brackets, a coffee machine, a hot plate, a till and cups inside, shelves of tins, a fridge, a light strip;
  windows, a door with two alu steps; two wheels in arches, an A-frame drawbar with a jockey wheel and two gas bottles, corner
  steadies on pads), a chalkboard MENU with its prices beside the hatch (engine/spotting.h `kMenu` - keep in step), an
  A-board "OPEN", three bar stools; four picnic tables (one under a parasol), two benches facing the runway, three litter
  bins, two portable toilets, a water butt; the fence on the brow (timber posts and rails, a handrail to lean on, weld mesh
  behind), two alu step ladders and a raised timber viewing step at it, an information board ("RUNWAY 09 / 27"), a windsock;
  the parking: four bays nose east with sleeper wheel stops and posts, a P sign, a lamp; a sign at the way in ("SPOTTERS'
  VIEWPOINT" under an aircraft cut-out); festoon lights from the caravan to two poles over the tables.
- **Buying** (`levels/city/code/spotting.cpp`, numbers `engine/spotting.h`, tests `[spotting]`): on foot within 2.6 m of the
  counter the HUD offers "E  BUY COFFEE $3"; E buys it - the price comes off THE ONE WALLET, the race game's cash
  (`player_cash()` in `race_game.cpp`; it now starts with `mg::kPocketMoney` = $20, so there is something to spend before a
  race is won; the amount stands top right in the HUD - `ui_gamehud.cpp`, since 2026-12-07 without the word CASH) - "YOU BOUGHT A COFFEE - $3" for four
  seconds, and the next press offers the next thing on the board. Too little cash: it says so, nothing is taken. Each
  machine's own (not replicated).
- **Its people** (`npc_world.cpp`: the package's nav added to the NPC world as every site, LAST - everybody else keeps his
  number): a VENDOR in the caravan (new role `Vendor`, the bartender's clips: the machine, slicing, the till), SPOTTERS (new
  role `Spotter`) on three of every four places at the fence, on both ladders and on the step: looking far toward the runway
  (the spot's aim), most with BINOCULARS or a CAMERA (new items 8 and 9, `npc::Item`; drawn from the box and the cylinder,
  `carry::kBinoculars` / `kCamera`, held at the waist in the right hand and raised to the eyes in both hands 60 % of the time),
  some with a coffee; now and then one goes to the counter, a picnic seat or a group. Up to 19 people: **`npc::kMaxAgents`
  336 -> 366** (the world was full - at 330 then, 336 since the beach's cars - the viewpoint's people were not made at all).
- **Its cars**: three PLAYERS' cars (an estate, a hatchback, a saloon) in its bays (`jeep.cpp` "THE SPOTTERS' CARS", after
  every other car): enterable, driven, solid, on the network; their models are shared with the other cars of their kind.
- Hooks: `VIBE_NO_SPOTTING=1` (no people, no cars; the package's model stays - `VIBE_NO_PLACE_PACKAGES=1` takes it),
  `VIBE_TEST_SPOT_BUY=<frame>[,<n>]` (n purchases from that frame on). (A screenshot never shows the HUD - the prompt and the "YOU BOUGHT" line were checked in the log: `[spotting]`.)

### The ground through the floor before the operations building (item 21)

- **Found** (`airfield_floor_before.png`, from the forecourt toward the lobby's door): green clods and grass in a dark band between the
  forecourt and the building. **The cause**: the forecourt's paving (`make_airfield.py apron_things`) ended at Blender Y 38
  (game z -488) and the building's slab begins at OY0 - 0.4 = 40.6 (z -490.6): a 2.6 m strip right before the door was bare
  terrace, and as the ground's sunk rectangles (`kPaved` / `home.places airfield_paving`) ended at the same lines it was not
  sunk either - its close relief and its plants came up there. **Fixed by its rule**: the forecourt is paved up to the slab
  (`paving(CONC, 100, -14, 240, OY0 - 0.4)`, its drive pad too) and its sunk rectangle runs to z -490.6 in BOTH lists
  (`airfield.h kPaved[6]`, `home.places`). `airfield_floor_after.png`: concrete up to the step, nothing through it.

### The staff car park (item 25)

- **Why cars drove to the aircraft**: 80 % of the commuters LIVE at the airfield (`npc_world.cpp commute_setup`, the home
  "airfield", share 0.8) - their "garage" was the end of the base's road, x 1312, at the corner of taxiway A and the apron.
  Every car that came home drove up to there and stood until nobody saw it; every car that left appeared there.
- **Now: a home may have a car park of its own** (`npc.h CommuteSetup::Bay::home` / `walk`, `CommuteSetup::walks`;
  `npc/commute.cpp` "HOME'S OWN CAR PARK"; test `[npc][commute][staff]`): a commuter of such a home drives home INTO one of
  its bays (reserved when he leaves work, `Car::bay2`), gets out, walks to his door and is home - his car stands in the bay
  while anybody sees it (`kWatch`, 160 m), then it is gone. He leaves home from his car when it still stands there (out of his door to it,
  backs out - one at a time within 11 m, and only with nobody driving the aisle within 12 m of where he backs to: LOOK
  BEFORE YOU BACK OUT, which the tower's car park now has too), else from the garage as before (a car put into a free bay for
  him to walk out to doubled the moves in the one aisle - at the airfield's rate it locked). A home whose car park is full
  (or that has none) uses its garage as before. A car parked at home can be taken by a player (`can_take`).
- **The airfield's**: on the forecourt between the road and the operations building (`airfield.h kStaff*`,
  `make_airfield.py staff_car_park` - keep in step): one way round - IN at X 210 (a right turn off the lane in), WEST along the
  aisle at Y 12, OUT at X 128 (a left turn across the lane in, onto the lane out - it gives way). 46 bays (two rows of 24 at
  2.6 m, nose first, sleeper-style wheel stops, painted lines; a gap in the north row for the walk to the lobby, a zebra
  across the aisle), one-way arrows, "STAFF" on the way in, a STAFF PARKING sign, two lamps. Their people walk to the
  operations building's lobby (the bays east of X 166), the tower's door (X 152 .. 166) or the hangar's door across the apron
  (the west end) and go in. The garage, for a full car park only, is the road's end at x 1322 (not 1312 by the taxiway).
  The crash tender that stood in the south row stands west of it now (`make_vehicles.py` SPOTS, `vehicles.spots`).
- **The first layout locked**: in at the west end and out at the east one, the way out crossed the lane in where the queue
  for the car park stood - the queue waited for the aisle, the aisle for the way out, the way out for the queue
  (`af_jam1`: a commuter on the way out stood 105 s). Out DOWNSTREAM of the way in, no queue stands where it crosses.

### Traffic lights at the airfield's mouth (item 20)

- **The same junction as the tower's** (`signals.cpp`: the tower's code became `junction(name, centre, southbound way,
  side road's point 11 m in, its way in, its lane's offset, phase of each approach)`, called for "tower" and for "airfield" -
  the coast road's `Junction kMouth` with `kTagAirfield`): three poles with mast arms, stop lines 18 m back on the coast road
  and 11 m in on the side road, the red bars for every system, the traffic centre's phases (the highway, then the side
  road), its report (`VIBE_LOG_TRAFFIC`), replicated by name as every light. The airfield's turns on the commuters' graph
  give way only without lights (`npc_world.cpp`, `base-mouth-out`; the left turn in still gives way to the oncoming lane).
  `VIBE_NO_AIRFIELD_SIGNALS=1`: no lights there. `VIBE_LOG_SIGNALS` logs every junction now (it logged the first only).
- **Measured** (the jam meter at the mouth - new `VIBE_JAM_AT=<x>,<z>[;...]`: vehicles standing within 150 m of a place,
  every 10 s - with `VIBE_NPC_FAST=4`, the eye 50 m north-east of the mouth at 17:30, 14 000 frames = 650 s of NPC time,
  one run each; through-put: the scanner's second boom and the way out's boom rising, `VIBE_LOG_GATES`):

  | run | mean standing | most | longest stand | in through the gate | out |
  |---|---|---|---|---|---|
  | before (no lights, the garage by the taxiway) | 4.8 | 19 | 66 s | 40 | 73 |
  | split phases + first staff car park (in at the west end) | 9.9 | 29 | 121 s | 40 | 44 |
  | ... car park in at the east end | 17.7 | 31 | 570 s | 27 | 44 |
  | ... + look before you back out, footpaths, leave by the garage | 6.8 | 24 | 178 s | 26 | 72 |
  | **the tower's phases (as delivered)** | **6.7** | **20** | **31 s** | **42** | **64** |

  Traced on the way: the left turn in gave way in the single northbound lane with the northbound traffic queued behind it
  (before); the staff car park's aisle locked (two cars backing out across the aisle into each other; a car backing out
  and one driving the aisle; drivers walking the aisle behind a car that backs) and its queue ran back over the road to the
  gate; with split phases a southbound car caught in the middle at the change held the way out, which merges into its lane.
  The longest wait at the mouth is half of what it was; the mean count of standing cars is higher - cars now wait at a red
  light instead of creeping into gaps. NOT changed: the gate's lock (the scanner: one car between its booms, 1.2 s + 5 s
  of checks - about one car in 14 s; its queue stayed short in these runs).

### Tow trucks that ghost (item 26)

- **The cause: the road works were in nobody's space.** `vehicle_space_world.cpp vspace_tick` gave the one space of all
  vehicles to the NPC world, the ambulances and the lorries - not to the road works (`npc::Works`: the repair teams' tipper,
  roller, pickup and van, and the two recovery trucks). Only the server module's own loop (`server.cpp`, the stand-alone
  server) did, and the game does not run that loop. So in the game the works' vehicles were never put into the space and
  their own guard (`if (space)`) was off: they drove through every car and every car through them, and nobody made way for
  their sirens. Found with a new check, `VIBE_LOG_OVERLAP_DRAWN=1` (`views_overlap_check`: the same overlap test on what is
  DRAWN, within 250 m of the eye, with what the space holds there): a recovery truck drawn through commuters passing it at
  22 m/s while `VIBE_LOG_OVERLAP` (the space) said 0 - and no recovery truck in the space at all. Fixed: `vspace_tick` gives
  the space to the works as to the others.
- **Seen after** (`VIBE_TEST_CAR_KILL`, `VIBE_WORKS_CAM`, 8 400 frames): the truck in the space, the commuters stop for it
  and it for them; `airfield_tow_waits.png` - the truck with the wreck on its bed waits in the queue behind a car and a lorry.
  The recovery itself finished as before (out, back up, tilt, winch, level) but took longer (99 s to the wreck instead of 50:
  it no longer drives through the queue), and on the way home it stood four minutes behind traffic once and gave that leg up
  (its own rule; it goes on from where it stands - no jump). Left in the drawn check: a wreck on the winch 0.3 m into a car
  standing beside it (the winch drags the wreck without a guard of its own), and the commuter's dead car and its carried view
  drawn at one place for the moment of the hand-over.
- **Also** (`npc_step.cpp show`, "NEVER SHOWN IN ANOTHER VEHICLE"): a car of the NPC world stepped every few steps (MEDIUM
  0.2 s, FAR 1 s) is shown moving over its interval, up to a second behind its true place, while the other systems' vehicles
  are shown where they are; a car whose shown outline would overlap another vehicle's true outline is shown where it is.
- NOT checked: the repair teams at a hole now that they are in the space (they wait for traffic and traffic for them -
  `[works]` unit tests pass; not run in the game); a LAN client.

### Files, rules

- New: `levels/city/places/spotting/` (**a new asset folder - a release must ship it**), `tools/spotting/make_spotting.py`,
  `engine/spotting.h`, `levels/city/code/spotting.cpp`, `tests/test_spotting.cpp`. Changed models: `levels/city/airfield/airfield.mesh`
  / `.col` / `.nav` (the forecourt to the slab, the staff car park), `vehicles.spots` (the crash tender).
- **Protocol 46**: `npc::kMaxAgents` 366, items 8 / 9, three players' cars more, the staff car park's cars, a junction more.
- Rules: **a car park's way out never crosses its own queue** (out downstream of the way in); **nobody backs out of a bay
  while another backs out within 11 m or a car drives the aisle within 12 m of where he backs to**; **what is drawn of a car
  never overlaps another vehicle's true outline**; **every system that moves vehicles is given the one space in `vspace_tick`** (a
  system the game steps through the server module is not given it by that module's loop).
- Pictures (`build/trshot/`): `airfield_spot_*` (the viewpoint), `airfield_floor_before.png` / `_after.png`,
  `airfield_lights.png`, `airfield_staffpark.png`, `airfield_tow_waits.png`, `airfield_tow_wreck.png`.

## The airfield's mouth, second round: a deadlock at the turn, the bus stops, the left-turn pocket measured and left out; cars in the spotters' gravel (2026-12-07, agent "pocket")

The owner (again): "the entrance to the airfield is causing major traffic jams. add traffic lights. same intersection as at
the skyscraper." The lights (above, "Traffic lights at the airfield's mouth") halved the longest wait but the queue grew;
the plan was a left-turn pocket (follow-up a of "the ground round"). It was built whole, measured, and LEFT OUT - it made
things worse (below). What was found on the way, by tracing one stuck car at a time (`VIBE_TRACE_CAR`, `VIBE_LOG_COMMUTE`,
`VIBE_LOG_TRAFFIC`), is kept:

- **A DEADLOCK AT THE TURN.** The world's traffic (`npc_traffic.cpp`) knew the commuters only on the course's own lanes
  (`Commute::on_course`), not on a lane that leaves or joins it. A southbound car drove up to a car turning left in front
  of it, the guard (vehicle space) stopped it against the turner, and the turner waited for the southbound lane to be
  clear - for good (`car 200 ... held by another vehicle = traffic 60 ... gap 0.1`; nobody got into the airfield: 1 car
  through the gate in 470 s). Two rules now:
  - `Commute::beside_course` - the commuters on a lane that leaves or joins the course (each such lane keeps, per point,
    the course's metres within 15 m: `Lane::cs_hint`) are found on the road as the obstacles are (`locate` with that hint)
    and are things of the traffic's list like any other: it slows and stops for a car turning across in front of it.
  - **Where a car waits to cross a lane** (`Commute::Impl::stop_clear`, `Lane::Conflict::u_stop`): where its way CROSSES
    the lane it gives way to (more than 20 degrees there), it waits where its whole body (4.8 x 2 m) is still 1.8 m from
    that lane's middle - never nearer the place than the old 5 m, never more than 14 m back (none there: the 5 m). Its
    nose stood over the middle of the road. A merge keeps the 5 m.
- **THE BUS STOPPED INSIDE THE JUNCTION.** The airfield's two bus stops stood 12 m either side of the junction's middle:
  the northbound bus loaded past its stop line, in the box, and the southbound cars swung out round their bus into the
  middle of the road where the left turn waits. The place is now `kAirfieldStopNorth` (70 m) north along the road
  (`highway_furniture.cpp bus_stop_hints`, `internal.h`): the northbound stop well beyond the junction, the southbound one
  well before its stop line. Who gets out walks to the gate as before (70 m more).
- **FOR WHOEVER MEASURES THERE: the eye is a person.** A test eye held over the road is a player ON FOOT in the vehicle
  space where it stands, however high - the cars stop for "him". The first top-down pictures had the eye over the box and
  half the queue was the eye's. Hold a measuring eye beside the road (35 m east of it: `player_pos 1569 75 -465`).

### Measured (the jam meter at the mouth, as in the first round: `VIBE_JAM_AT=1534,-430 VIBE_LOG_JAM=1 VIBE_LOG_GATES=1
`VIBE_NPC_FAST=4`, the eye 50 m north-east of the mouth, 14 000 frames; the figures up to 440 s of NPC time, every run
there; in / out: the scanner's second boom / the way out's boom rising. The NPC world is deterministic - the same run
twice gives the same figures, so a second sample is a run at another hour)

  | run | mean standing | most | longest stand | in through the gate | out |
  |---|---|---|---|---|---|
  | before (origin/main ee1fd8bf), 17:30 | 16.9 | 31 | 124 s | 1 | 59 |
  | before, 17:15 | 17.2 | 33 | 126 s | 1 | 59 |
  | **as delivered** (the deadlock's two rules, the bus stops moved), 17:30 | **21.6** | **46** | **98 s** | **24** | **56** |
  | **as delivered**, 17:15 | **20.6** | **37** | **85 s** | **29** | **61** |
  | the same in the pocket's build with the pocket off (`VIBE_NO_AIRFIELD_POCKET=1`), 17:30 / 17:15 | 20.7 / 20.9 | 37 / 43 | 86 / 76 s | 29 / 29 | 61 / 61 |
  | ... with the left-turn pocket, 17:30 / 17:15 | 22.2 / 22.3 | 41 / 43 | 103 / 105 s | 19 / 20 | 59 / 60 |
  | gate's booms open (`VIBE_NO_GATES=1`), no pocket | 1.7 | 8 | 15 s | (no booms) | |
  | gate's booms open, with the pocket | 7.8 | 37 | 51 s | (no booms) | |

  Read: before, nobody got in (the turn's deadlock); now 24 - 29 cars get in and the longest stand is down by a third -
  but more cars stand at the mouth at a time, because the cars that used to wait in the deadlock far back now queue at
  the gate and at the lights.

**The gate is the limit now**: with the turn's deadlock gone the left turns in are as many as the scanner lets through
(one car between its booms, 1.2 s + 5 s of checks: a car every 14 - 20 s), its queue runs back from the gate over the
access road into the junction, and the turners waiting for room stand in the junction's box ("2 - 3 in the middle" in
every phase of `VIBE_LOG_TRAFFIC`; each change of phase waits up to 15 s for the middle). With the booms open
(`VIBE_NO_GATES=1`) the mouth all but empties (mean 1.7 standing, the longest 15 s). NOT changed here (a follow-up: a second scanner lane, or the staff - who live there - let in
without the full check).

### The left-turn pocket, as built and left out (`build/trshot/pocket_top.png`, `pocket_seat.png`)

The whole of it was handed over as a separate patch with the agent's report (against ee1fd8bf) - for the day the gate is
no longer the limit. What it was, for whoever tries again:
- the road: a `kBay` record with `hs[4] != 0` (`is_pocket`) - the coast road widened by a lane on the east side from 10 m
  past the junction to 100 m before it, 45 m tapers; everything that goes by the paving's distance moved out as for a bus
  bay; the paint in `road_field.glsl rm_pocket` (edge line moved out, the pocket's line opening from the centre line,
  dashed then solid, two left-turn arrows, a hatched island beyond the junction);
- every driving system's through lane moved out by a MAP between lane coordinates and the ground (`npc/road_widen.h`:
  `lat` stays the language of following and passing; `lane_at`, `locate` and the step's own "where am I" go through the
  map; the commuters' course lanes, the road graph, the bus stops' kerbs too);
- what stands in the pocket is in neither lane's way on the ground but in BOTH in lane coordinates (3.8 m apart, a car
  counts ~2.35 m as its way): it had to be left out of the traffic's list, and nobody might leave his lane near a pocket
  (no passing, no turning round) - two special rules the pocket needs and the plain road does not;
- the turn in began in the pocket where the taper starts; the lights got a stop line and a bar for the pocket and moved
  the through lane's pole out.
**Why it does not help here**: the turners' rate is the gate's, not the junction's. The pocket stores the queue (it was
full end to end in `pocket_top.png`) but cannot empty it faster, and the through lane's cars meet the same red and the same
box. Measured worse in every figure than the same fixes without it (table).

### The spotters' cars in the gravel

- The owner: "saw some cars in the spotting place parked inside the concrete." **The cause**: the spotters' terrace is a
  place package whose ground is sunk 40 cm under its gravel (`spotting_paving`, as every paved place); a parked car is put
  on `car_ground` - the ground, the drive pads, bridges, bus stops - and the package had no drive pad: the three cars
  stood on the sunk ground, 45 cm into the gravel. **Fixed by the rule the airfield and the quarter already follow**: a
  package's sidecar may have `pad x0 z0 x1 z1 h0 h1` lines (`place_packages.cpp`: a drive pad and solid paving,
  `paved_colliders`; `place_package.h`), and `make_spotting.py` writes one for the gravel (its top, 5 cm over the
  terrace). The airfield's vehicles (its own `pad` lines) and the hill track's pull-out cars (on the track's ground, not
  sunk) stood right already. Picture: `pocket_spotcars.png`.
- Rule: **a package's paving that cars stand or drive on is a `pad` in its sidecar** (a sunk ground under it is not the
  surface).

## The airbase's gate plaza and its bus station (2026-12-27)

The owner: "at the airport we also need 4 lane exit and entry", "more checkpoints to enter the airfield", "add a bus station in front of
the airfield, so the bus stop can be removed", "make the bus station larger, more buses can stop". **This replaces the gate, the staff lane
and the two stops of the three rounds before and after this section**; the junction: [roads.md](roads.md) "The airbase's junction".

**The package `levels/city/places/airfield_gate`**, one script: `tools/airfield/make_air_gate.py`. It reads its measures from
`src/engine/gate_junction.h` and `src/engine/bus_station.h` - those are the only places they stand - and runs the hotel plaza's functions
in other finishes.

- **Vehicle inspection (2026-12-28).** The corner south of the ways out, inside the gates, is paved: four bays (C1 - C4), a
  hatched corner, a kerb, a board and a lamp (`tools/airfield/make_airfield.py` `inspection`). Before, only the fan's triangle
  was paved while the ground is lowered under its whole rectangle (`airfield.h` kPaved): a bare hollow lay beside it.
- **The gates**: four in, each with a guard in a booth and a scanner (3.5 s a car), four out. Everybody goes through them: there is no lane for
  the staff any more, and no second fence with a lock behind it. The booms, scanners and lane lights are the game's (`places/gates.cpp`,
  `levels/city/signal/lane_*.mesh`), eight more barriers of the kind the hotel has.
- **The bus station**: a ring round a green, driven one way, the platform on its OUTSIDE - on the right of every bus, and nobody on foot
  crosses the buses' way. Three bays along the fence (1 - 3, to the north), three opposite (4 - 6, to the south), a passing lane
  inside them, a walk round the north end, and a way on through the fence with two frames and a guard. Eight buses run (`bus_line.cpp`).
- **The buses** (`npc/npc_bus_station.cpp`): a bus takes the first free bay of its own side, else one of the other side; with none free it drives
  on. It stands until it is as far behind the one before it as a lap's share (75 - 200 s): so the buses stay spread over the island. Out of the
  bay and into the road it asks the car parks' director for the ground.
- **Who rides** waits at the platform of his way, spread along it, and boards only a bus he can still walk to. When his bus had to stand
  opposite he walks round the north end.
- **What it is built of** (`tools/airfield/bus_station_kit.py`, run by the script): gull-wing roofs with an underside of oak slats, a round metal nose,
  zinc trays with standing seams and solar modules on top, on cast columns with four arms each; halls of glass with seats, heaters and a terrazzo
  floor; a coffee point with its machines, cups and stools; benches, bins, bicycle racks, ticket machines, posters, kerbs of single stones, gullies,
  lamp masts; the guards' booths, a room each with desk, screens and chair, and the frames people walk through. Round things are lathed or swept, edges are
  rounded: 290,000 triangles in `gate.mesh`, 310,000 more in `station.mesh`.
- **What that costs far away: nothing.** A group whose name ends in `@<metres>` is a small thing: it goes into `station.mesh`, a stream of its own (read
  at 230 m, freed at 290 m), is drawn only within those metres, and is left out of the model for the distance.
- **Its surfaces**: five texture slots, `kTexBusStation` 89 - 93 (`kTextureCount` 94): granite, terrazzo, oak and zinc from CC0 scans of ambientcg.com
  (Granite005A, Terrazzo005, Wood058, Metal046A), and a sheet of pictures (travel posters, the island's real map, the machines' fronts, the ticket screen, the menu).
  `tools/airfield/make_station_tex.py <folder with the scans> <vibe_roadbake.exe>` writes them to `tex/`; the map is drawn from the game's own heights and roads. A
  `<name>_h.png` beside a picture of a place is its height.
- **The boards are live** (`levels/city/code/bus_boards.cpp`, `World::bus_due`; font `levels/city/signal/board.font`, made by `tools/signal/make_board_font.py`): the next
  buses, their bay and the minutes left, from where the buses really are; a sign at every bay for its own bus; the clock's hands. A place asks for one with
  a mark `board` (`engine/place_marks.h`). Written anew only when the words change, and only on the boards somebody can see.
- **The coast road's bank** comes down into the station's corner, and a wall holds it, up to 5 m high. Two places sink the ground from
  inside the wall (`airfield_gate_wall`, `_wall_deep` in `airfield_gate.places`): the road's shelf is laid over a place's own ground and takes back
  up to two thirds of it, so the sink is far deeper than the bank is high. It goes down under a paved ledge behind the wall. The wall's height
  is asked for, not calculated: the script writes `tools/airfield/air_gate_bank.ask`, `vibe_roadbake --at` answers (`air_gate_bank.txt`), the script reads that.
- **To change it**: the header, `vibe_roadbake`, the script (twice when the wall moved, see its "THE COAST ROAD'S BANK"), `vibe_roadbake` again (the
  packages are among its inputs), `vibe_placepack levels/city/places/airfield_gate --far 800`, `vibe_navbake levels/city/places/airfield_gate`, the
  server's level (`VIBE_DUMP_LEVEL`). Then `[hotel]`, `[busstation]`, `[places]`, and some days of traffic.
- Tests: `tests/test_gate_junction.cpp` `[busstation]`: the lines join the road's lanes, no bend sharper than a bus drives, all of it paved, every
  bay reached and left with buses in all the others, the ground asked for ends in the passing lane.

**What stood still, and why** (13 worlds of 2 to 7 days, `vibe_server --traffic`):

- *A bus pulling out behind one that waits at the road*: each one's ground touched the other's. Whose ground ends right behind somebody who goes
  the same way waits for him, not he for that one (`ParkDirector::touches_given`).
- *A bus on its way over the lanes in, stopped by the corner of a car that waited beside its ground.* The traffic's outline of a bus is
  narrower than the bus: over the road it asks for its true width and a hand's breadth.
- *Two buses side by side in the bend.* The ground of the bay beside the bend ended while the bus was still 2 m beside the passing lane: one that came
  past stopped for that ground, with its tail in the way. **A ground ends where the car is IN the lane, not beside it.**
- *The bus was a lorry to the traffic*: 6.3 m long, and it is 8.9 m. `npc/car_kinds.h car_body` gives its true length.

## The airfield's mouth, third round: the staff lane, a quicker way out (2026-12-07, agent "gate"; replaced on 2026-12-27)

The owner (a third time): "the entrance to the airfield is causing major traffic jams." After the second round the limit
was the gate's scanner (one car between two booms, 1.2 s + 5 s of checks: a car every 14 - 20 s); its queue ran back
over the access road into the junction. **Protocol 47.**

- **THE STAFF LANE** (`make_airfield.py staff_lane`, `engine/airfield.h kStaffLane*`, `places/gates.cpp`, `npc_world.cpp`;
  a switch then put the gate back as before): a second lane in, north of the road - its middle at
  z -440, 3.5 m wide. It leaves the lane in over a taper (x 1500 -> 1485), runs past a traffic island between the two
  lanes (the scanner's north leg and masts stand on it; a yellow top, black bands at its nose, bollards, a sign "STAFF /
  BADGE - VISITORS / SCAN") to its OWN BOOTH and BOOM at x 1438, inside the fence: a glazed guard booth on the island
  level with the driver's window (a guard stands in it - the gate guard's spot that stood on the old island moved
  there), a badge reader on a post at the kerb, the boom's housing, a canopy 4.8 m up over booth and lane with lights
  and "STAFF - BADGE" on its face, STAFF / BADGE and arrows on the lane, a stop line. The check: `kStaffCheckS` 3.5 s,
  one boom, nobody follows another through. Past the boom the lane runs on over the forecourt straight into the staff
  car park's way in (it joins the aisle 11 m in); a merge back onto the lane in, past the booths, is for the garage.
  The fence's opening is 4 m wider (`GATE_Y1`, the north sliding gate moved), the access road's terrace reaches z -444
  (`kTerrace[2]`, `home.places airfield_terrace`), the lane's paving is sunk as all paving (`kPaved[10]`,
  `airfield_paving`). The boom: `levels/city/signal/boom_staff.mesh` (4 m, `make_gate.py`).
- **WHO TAKES IT**: the commuters who live at the airfield (all the airfield's commuters) - the planner goes by time,
  and the lane in (`base-in`) is driven at 8 m/s now (11 before: the base's road), so every route home runs
  `base-mouth-in > base-in (10 m) > staff-lane > staff-park`. The scanner stays for everybody else: players, and
  whoever has no badge.
- **THE WAY OUT** (`npc/gate.h kGateOutCheckS` 0.5 s, `tailgate`): whoever leaves was checked on the way in; a loop
  lifts the boom and it stays up for the car that follows. At 1.5 s and no tailgating it let a car out every 7 - 8 s
  - at the evening's rate that was all it could (55 - 59 out in 440 s, the same as its capacity).
- **A count of who goes through** (`GateBarrier::through`, logged "`<boom>: through, n`" with `VIBE_LOG_GATES`): the
  booms' rising no longer counts cars where a boom stays up.
- Tests `[gate]`: a queue driven through a gate for five minutes - the scanner's lock lets 20 cars through, the staff
  lane's boom 40; the way out 56 cars in two minutes (22 at the old check).
- **THE LIGHTS IN SPLIT PHASES** (`signals.cpp`, `npc_world.cpp`): the northbound approach together with the way out, then the southbound. **Why** (found
  with the staff lane in, the gate no longer the limit, the mouth still at 14 standing - traced with
  `VIBE_TRACE_CAR` and a trace of the world's car that held it): the first commuter home of the evening turned left
  in the tower's phases, opposed - it waits for a gap INSIDE the box, its nose toward the southbound lane (one
  northbound lane, no pocket: nowhere else to wait). The southbound bus pulled off its stop 70 m north
  (`kAirfieldStopNorth`), came on at 12 m/s, met the turner and stopped ON its way; each waited for the other until
  the turner gave up after 104 s and turned round (its own jam rule), the northbound traffic standing behind it,
  and the way out - merging past them - waiting too (the out-turner that stood 113 s at 08:00). The same deadlock
  was in every run of both earlier rounds (`commuter 187 at (1538, -421)`, the first 100 s); it is why nobody got
  through the gate for the first 160 s. In split phases the left turn in is never opposed: it goes with its own
  green and does not stop in the box. (The first round measured split phases worse - with the gate the limit and
  the turn's deadlock not yet found; a southbound car caught in the middle at the change held the way out. Not seen
  in these runs: the longest stand at the mouth is 13 s.)
- **Rule**: a left turn across the other lane with nowhere to wait outside the box gets its own phase.

### Measured (as in the second round: `VIBE_JAM_AT=1534,-430 VIBE_LOG_JAM=1 VIBE_LOG_GATES=1 VIBE_NPC_FAST=4`, the eye 50 m north-east of the mouth BESIDE the road, 14 000 frames, up to 440 s of NPC time; in / out: cars under the scanner's second boom + the staff lane's boom / under the way out's boom; one run each - the NPC world is deterministic)

  | run | mean standing | most | longest stand | in (scanner + staff) | out |
  |---|---|---|---|---|---|
  | before (origin/main 8247e283), 17:30 | 20.7 | 36 | 103 s | 21 + 0 | 55 |
  | before, 08:00 | 21.4 | 43 | 222 s | 14 + 0 | 59 |
  | staff lane + quick way out, the tower's phases, 17:30 | 14.0 | 40 | 71 s | 0 + 32 | 68 |
  | ... 08:00 | 19.6 | 40 | 100 s | 2 + 26 | 75 |
  | split phases + quick way out, NO staff lane, 17:30 | 3.2 | 9 | 13 s | 34 + 0 | 93 |
  | **as delivered** (staff lane, quick way out, split phases), 17:30 | **0.6** | **4** | **13 s** | **0 + 30** | **97** |
  | **as delivered**, 08:00 | **0.7** | **6** | **13 s** | **0 + 29** | **124** |

  Read: the big change is the lights - the deadlock at the turn, not the gate, held the mouth most of the time; with
  it gone even the scanner alone keeps up with the evening (34 in, most 9 standing, its queue at the gate). The staff
  lane halves the standing again and keeps the queue on the access road short (its queue holds 7 cars from the boom
  to the taper, the scanner's 6 more beside it; neither reached the junction in these runs). Out: 97 - 124 (55 - 59)
  - cars that had waited behind the turn's deadlock now get out. `VIBE_LOG_OVERLAP=1` in the delivered runs: no pair
  of vehicles overlapped (three pairs of the ground crew and the parked aircraft, as before).
- Pictures (`build/trshot/`): `gate_lanes.png` (the gate from the north-east: the staff lane's queue, its booth and
  canopy, a pickup through its boom, a van in the scanner lane), `gate_junction.png` (the mouth flowing, 17:30),
  `gate_before_mouth.png` / `gate_after_mouth.png` (the measuring eye at the end of the 17:30 runs).
- NOT checked: a LAN client (protocol 47: one boom more by name, nothing else on the wire changes shape); a player's car
  in the staff lane (the boom rises for any vehicle - it checks no badge); the garage's merge lane (`staff-lane-out`)
  was not seen used in these runs; the guard in the booth was not looked at from close by.

## Kestrel Court: the shopping centre by the interchange (2026-12-09)

**SINCE 2026-12-11 the plot is 50 m further south (origin (1358.5, 70.5, 1734.5)), the layout is turned half round (the
building along the north edge, looking south), and its roads are `mall/main` from the crossroads with the road works
depot's road on the south highway and `mall/west` off the coast road: "Kestrel Court moved 50 m south ..." below. The
positions, edges and roads named in the sections from here to there are those before.**

**Since the same day the centre is a place package, `levels/city/places/mall/` - see "Places as data: the place package
format" below. `engine/mall.h`, `vk_engine/places/mall.cpp`, `highway.cpp build_mall_road`, the tests `[mall]` and the
hooks `VIBE_*MALL*` named in this section are gone; what they held is the package's files (the table there). The rest
of this section - where it stands and why, the model, the measurements - stands.**

The owner: "Can you make a shopping center at the place where I am now. Near the intersection, big one. Make high
quality one. Use Blender. Make various quality levels. And optimize it for large levels." (agent "mall"). All shop
names are invented.

- **Where, and why there** (`engine/mall.h`, numbers only; tests `[mall]`). The owner stood at (1206, 1601): a hollow at
  60 - 67 m, 60 m south of the coast road just west of the interchange, under the power line (x 1250). Right east of
  it lies the one level piece of land by the interchange - a plateau at 68 - 74 m between the power line, the ramp
  that leaves the coast road for the south highway (it curves round the plateau's north-east) and the south highway
  (`VIBE_DUMP_MAP` showed it). The plot is that plateau: **156 m x 162 m, origin (1350, 70.5, 1685)**, its nearest
  edge 66 m from where the owner stood, 30 m clear of the ramp, 22 m of the power line, on no road, water or other
  place. Places `mall` (`ground flat 70.5 blend 30`, sooner toward the ramp; rocks, props, trees and woods kept off)
  and `mall_paving` (40 cm lower under the paving: the plot is paved from edge to edge). The building stands along the
  south edge and looks NORTH over its car park to the coast road and the interchange; the pylon sign stands at the
  north-east corner, toward the highways.
- **Its road** (SINCE 2026-12-10 TWO ROADS, `mall/main` and `mall/east`, with pavements, crossings and a bus stop: "Kestrel Court's entrances" below; what follows is the first road, gone now) (`highway.cpp build_mall_road`; `highway::mall_road_line()`): two narrow lanes drawn by the field, as
  every side road - from the coast road's south side at (1209, 1549), 70 m west of the ramp's nose, square off it,
  then up and round to the east through `mall::kRoadVia` (clear of the power line's tower) to the gate at the plot's
  north-west corner, 92 m at 6.8 %. Two junction records: a `kSideMouth` on the coast road and a `kEnd` at the
  plot (its asphalt is a mesh), 18 of 32 in use. No traffic is routed onto it.
- **The model** is made by `tools/mall/make_mall.py` (Blender) into `assets/mall/`. The script's frame has the front
  toward -Y; the game's is that turned half round (game x = -X, z = Y). **One code path makes all three levels**
  (`LOD`; `upto(n)`: also in the coarser models up to n; `only(n)`), so the coarse models are the same walls with less
  on them:
  - *near* (`mall.mesh`, groups `s.<material>[@<metres>]` and `p.`): the mall of 120 m x 64 m - a brick base and
    ribbed cladding, pilasters, a parapet with a coping, a glass porch 9.5 m high under a sign wall with the centre's
    name, a canopy on steel posts along the front, six shop windows with shallow dressed displays and sign panels over
    the canopy, two anchor stores with their names on the front and the side walls, a loading dock at the back
    (platform, three roller doors, canopy, steps, bumpers, bins, pallets), the roof with its long glazed roof light,
    six air handling units with ducts, a chiller compound, vents; INSIDE (the shell's): the entrance hall, a concourse
    88 m long under the roof light, twelve shop fronts (glass either side of an open doorway, a sign panel over it),
    the anchors' fronts across the concourse's ends, the food court open to it. The car park (`p.`): 284 marked bays in
    six rows, kerbed islands with trees and 17 lamp masts, eight trolley shelters with nested trolleys, arrows, a
    crossing, wide bays with a blue field by the doors, the plaza's bollards, benches, bins, planters, bike stands and
    flag poles; the pylon sign (17 m, the name lit, four panels). 18 600 + 9 700 triangles in 84 parts. A group's
    `@<metres>` is `LevelMesh::show_m`: bay lines 150 m, kerbs 220, masts 260, glazing bars 200, trolleys 70 ...
  - *mid* (`l1.`, in the same file): plain walls, the glazing as quads that glow at night, the canopy, the roof's
    large boxes, the big signs as letters and the shops' as lit bars, the asphalt and the islands as sheets, the
    lamp heads, the pylon; the parked cars as two boxes each, merged by paint (made at load: `m_car_boxes`). 7 600
    triangles in 36 parts.
  - *far* (`mall_far.mesh`, `l2.`): the building as a box under its roof, the front's glass as two lit bands, the
    porch, the sign wall, the canopy, the asphalt, the pylon. **100 triangles in 7 parts.**
  - *the shops' dressing* (`mall_in.mesh`, `i.`): shelving with goods, tables, counters with tills, clothes rails,
    mannequins, the displays in the windows, the food court (three counters with lit menu boards, twelve tables,
    48 chairs), the cafe kiosk in the hall, the concourse's benches round planters, pots, banners, an information
    stand, the lamps, every shop's lit name. 48 300 triangles in 66 parts.
  - `mall.col`: 514 colliders, 36 lamps outside and 27 inside, 5 roofs, 3 pads, the planting (`plant tree`,
    `planter`, `pot`: the garden rule fills them), the bays (`bay x y z yaw toward`), `building`, `gate`.
    `mall.nav`: seats, nodes and group spots for shoppers (not used yet: below).
  - No texture of its own: every surface is a slot the game has (brick 37, cladding 40, asphalt 38, pavers 41,
    checker tile 39, plaster 48, ceiling tile 49 ...; glass is the game's glass, -3). Signs are letters of
    Blender's font as geometry.
- **In the game**: `vk_engine/places/mall.cpp`. **Nothing of the models is made at start-up** - only `mall.col` is
  read (42 kB): the colliders go into the level's own list (a walker, a car and the server find the place solid at any
  distance), lamps, roofs, pads, the grass cut, the planting, and which bays have a car. Three files, each read on a
  worker (`jobs::Background`, the levels of detail made there too) and made into GPU parts six a frame within 2 ms:
  the far model within 7 km (given back beyond 8), the near and mid models within 900 m (1 150), the dressing within
  180 m of the building (260). **What is drawn** goes by the distance to the plot's box with slack both ways
  (`mall::pick_level`): near within 170 m (out 195), mid to 650 m (720), far beyond; the dressing within 75 m of the
  building (90). What is not drawn is not in the ray-tracing structure (`++hw_gen_` on a change). The far cards
  (`part_impostor.cpp`) see its parts as every place's.
- **Parked cars**: about two bays in five (`mall::bay_taken`: 18 % in the far rows to 60 % by the doors, the same
  every run; 96 cars) hold one of the game's car models - copies of a kind's parts as at Shoreside (`resi_read_car_parts`
  hands a kind over), solid, in the one space of all vehicles as parked (`VSys::Hazard` keys from 0x810000) while the
  model is in. All of them are drawn with the near model (measured: the 31 beyond 60 m cost 0.07 ms - index levels and
  the batcher).
- **Night**: the signs are self-lit parts (the renderer dims a lit part to a coloured panel by day; the ones inside
  are as bright by day); the masts and wall lamps are real lamps (`mall_lamps_near`), the lamps inside too, day and
  night, each fading out between 60 and 90 m (`mall_room_lights`); the coarse models' glass glows, the walls, floors
  and ceilings inside take a warm glow, the lamp heads go from a pale lens to their night strength.
- **Shoppers: left out.** People are agents of the NPC world, whose table (`npc::kMaxAgents`) has been raised with the
  protocol every time a site got people; a site for the mall needs the same. `assets/mall/mall.nav` is written and
  ready for that round.
- **Measured** (RTX 4080, 1280 x 720, `gpu-passes` sum, the median of the last 12 lines, `VIBE_NO_NPC=1`, 13:00, one
  run each, against the same view with `VIBE_NO_MALL=1`; another agent's test runs shared the machine):

  | view | with | without | what is drawn |
  |---|---|---|---|
  | the car park's middle, looking at the front | 6.54 | 4.54 | near: 84 parts + the dressing 66 + 96 cars |
  | 150 m north, across the interchange | 5.57 | 5.24 | near |
  | 300 m | 8.37 | 8.30 | mid: 36 parts, 7 600 triangles |
  | 600 m | 12.35 | 12.35 | mid |
  | 2 km north, from 190 m up (four runs each) | 12.95 - 13.42 | 12.62 - 12.89 | far: 7 parts, 100 triangles (+0.02 in the mesh pass) |

  From close most of the difference is not the model's triangles: the view is full of mesh surfaces, which take
  shadow and occlusion rays (`light_vis` 1.6 against 0.25 ms on bare ground) and lighting (1.0 against 0.4). The
  trees were the largest single item: 102 of them cost 1.5 ms (rays through leaves; `VIBE_NO_GARDEN=1`: 5.36 against
  6.88), so the script plants 57. The parked cars: 0.24 ms for all 96.
  **Found at 2 km: a junction record costs the terrain's march about 0.2 ms in a view that is all land from the
  air**, wherever the junction is. The far model is 0.02 ms there; the 0.3 - 0.5 ms are `terrain_hit` (7.3 -> 7.8),
  and they follow the number of junction records, not the mall: with `VIBE_NO_SIDE_MOUTH=1` (13 records with and
  without the mall) the sums were 12.08 with and 12.54 without; 16 records (no mall) 12.62 - 12.89; 18 (the mall's
  mouth and end) 12.95 - 13.42. `road_field.glsl` walks every record at every evaluation of the road's ground - the
  same shape as the ground shapes' list (the engine round, section 2). **Plan** (not done here: the terrain shader
  and its bake's key, `highway_jn_key.h`): give the shader only the records near the camera, or a cell look-up.
  In the 600 m view from the ground (woods, `terrain_hit` 1.1 ms) the centre costs nothing that can be measured.
- **Rules**: (1) the numbers in `engine/mall.h`, `home.places` and `make_mall.py` are held together by the tests
  `[mall]` (the place's origin and rectangle, the building's box, the gate, every bay on the asphalt and apart, every
  collider on the plot); (2) a thin strip (bay lines) gets NO index levels - a simplifier folds it away at the first
  level; its own distance cuts it (`m_make_lods`); (3) `max` is a macro where windows.h came first: `(std::max)` in a
  header the engine includes.
- Hooks: `VIBE_NO_MALL=1` (no centre and no road; the terrace stays), `VIBE_LOG_MALL=1` (streaming and every change
  of what is drawn, with part and triangle counts), `VIBE_MALL_LOD=0|1|2` (near, mid, far whatever the distance),
  `VIBE_MALL_NO_INSIDE=1`, `VIBE_MALL_NO_CARS=1`. New asset folder: **`assets/mall/`** (a release must ship it).
  Pictures `build/trshot/mall_*.png`.
- **Not done / not checked**: no doors that move (the entrance stands open); no walk test of the inside as Shoreside's
  houses have (the concourse, two shops and the food court were looked at, not walked by the hook); the anchors and
  the shops are dressed rooms 6 - 8 m deep, not whole stores; one storey; no people; the second machine (AMD) not
  run; seen from the coast road the plot lies 6 m higher, so the car park is hidden there and the signs carry it.

### Kestrel Court inside: a designed galleria and atrium, real shops, people (2026-12-10, agent "mall2")

The owner: "Make the stores in the shopping mall much more high detail with actual interior, high poly objects with high
res textures. Also people walking around." and, the same round, "Make the floor of the shopping mall some fancy black
granite that is reflective. Must be an architectural masterpiece with well thought interior lighting and design."

```
blender -b --python tools/mall/make_mall_tex.py    ->  levels/city/places/mall/tex/granite(_h).png 2048, atlas(_h).png 4096   (9 s)
blender -b --python tools/mall/make_mall_kit.py    ->  levels/city/places/mall/mall.kit                                    (3 s)
blender -b --python tools/mall/make_mall.py        ->  mall.mesh, mall_in.mesh + mall_in.2.mesh (in parts: tools/mesh/mesh_parts.py),
                                                       mall_far.mesh, mall.col, mall.nav, mall.shelf                   (6 s)
```

- **The public space** (`tools/mall/mall_inside.py`, read by `make_mall.py` into its namespace - it uses that script's
  writers, levels and sets): the concourse is a skylit GALLERIA - its ceiling raised to 7.4 m, a glass BARREL VAULT
  (8 m span, 2 m rise, 84 m) on white steel ribs every 4 m with purlins and tie rods, springing from curbs at 8.3 m; a
  linear COVE of light along both curbs washes up the vault; downlights every 2.44 m in the soffits; bronze-clad PIERS
  between the shops with a vertical slot of light; OAK SLATS over the shop fronts on a dark backing; every shop's FASCIA
  in its colour with its lit name and a line of light under its bronze lip; hanging blade signs (the atlas' signs, lit),
  two directory totems (the centre's plan on a screen), planters of black granite with bronze rims and benches of oak
  slats on bronze frames, planted urns, bins. The entrance hall is a double-height ATRIUM: oak slat walls with a cove
  at their foot, a COFFERED ceiling at 7.6 m round a hipped GLASS LANTERN (10 x 15 m, ridge at 11 m), and in its
  middle a POOL (black granite ring, bronze lip, eight uplights) with 'Updraft' - two brushed steel ribbons climbing
  4.3 m round each other to a polished sphere - and a ring of oak benches round it. The FLOOR of the galleria, the
  atrium, the porch and the department store's walk is polished BLACK GRANITE (`granite`, slot 57).
- **The shops** (`tools/mall/mall_shops.py`): every unit is a room you walk into through its 3.2 m doorway - its own
  floor (oak, white tile, polished concrete, soft vinyl), a ceiling at the glass' head (4.2 m) with downlights or light
  panels, two tracks of spots aimed at the side walls, lamps (`lightin`), its fixtures, a CASH DESK with a till (a
  clerk's place behind it, a queue before it). A unit south of the galleria is 20 m deep and has its car park window at
  its back: a 2.6 m partition stands 1.6 m inside the glass, a plinth for the window's display before it. What each holds:
  PELLO SHOES (shoe walls of slanted ledges, a wall of shoe boxes, leather try-on benches with floor mirrors, two marble
  plinths), MIRU BOOKS (walnut bookcases round the walls and in two double runs, tables of new books face up, a reading
  armchair and lamp), TANDEM SPORT and SALTLINE SURF (mannequins on plinths, double rows of garment rails, side rails,
  tables of folded tops, three fitting rooms with curtains, mirrors, a poster; surfboards on the wall), LUMO OPTIC
  (walls of spectacles on glass ledges, fitting desks with mirrors and stools, an eye test room: chair, phoropter, the
  chart), DAPPLE KIDS (toy shelving in yellow, gondolas of toy boxes, a play table with stools, a giant teddy), QUILL &
  INK (oak shelving of stationery, tables), NOOKERY HOME (a living room on a rug: sofa, armchairs, a low table with
  vases, a floor lamp; a dining table with chairs and pendants; shelves of household things), VOLTWORKS (a wall of eight
  televisions and three more each side - the atlas' screens, lit -, display tables of phones, tablets, laptops,
  headphones), SORREL PHARMACY (wall and gondola shelving of medicine and cosmetics, a dispensary counter with drawers
  behind it and two tills, the lit green cross, a consultation booth). BIGBARN FOODS, the supermarket anchor (15 x 63 m):
  long lines of light, 21 bays of wall FRIDGES with glass doors and lit canopies, 16 double GONDOLAS in aisles with end
  caps and hanging aisle numbers, wall shelving, produce stands of fruit in crates, three CHECKOUTS (belt, scanner,
  screen, card reader, bagging shelf), twelve nested wire TROLLEYS. FERNLEY & ROOK, the department store: rows of rails,
  mannequins on marble plinths, tables of folded tops, a beauty hall of glass counters, a shoe wall, five fitting rooms.
  The FOOD COURT: oak baffles under its ceiling, three counters (NOODLE YARD, BUN & EMBER, GELATO GIRO - since 2026-12-10 LANTERN NOODLES, EMBER & BUN, HEARTH & CRUMB: "Kestrel Court's brand") with lit menu
  boards (the atlas' menus), curved glass display cases of pastries, steel kitchens with hoods, pans, a grill, a fryer,
  gelato tubs and an espresso machine each, twelve marble and oak tables with four cafe chairs (bent steel, oak seat and
  back) and a pendant over each. The COPPER KETTLE cafe in the atrium: a U-shaped counter, an espresso machine and
  grinder, a pastry case, its chalk menu on a bronze frame, pendants, four tables.
- **Props are templates** (`tools/mall/mall_geo.py`): bevelled boxes (radius and steps on every edge and corner),
  lathes with smooth normals from the profile, tubes along paths (rails, chair frames, trolley wires, the sculpture),
  ellipsoids, tori, quads with an atlas picture; a template is made once and placed many times (`placed`, `put_at`).
- **Products are instanced by the game** (`vk_engine/places/shop_goods.cpp`, the mart's system made general): a SITE is
  a shelf file at a place - the service station's, and the centre's `pkg:mall/mall.shelf` (1 616 shelf lines, written by
  `make_mall.py`'s `shelf()`) at the place `mall` - filled when the eye first comes within its reach (no longer at start-up;
  160 m for the centre); a KIT is a product file with its atlas - the mart's `goods.kit` (kTexGoods) and the centre's
  `mall.kit` (192 products in three levels: garments on hangers in four cuts and 16 cloths, folded tops, pairs of shoes,
  shoe and toy boxes, teddies, 40 books spine out and 16 face up, phones and tablets on stands, laptops, headphones,
  spectacles, medicine packs, bottles and tubes; 33 800 / 22 200 / 11 100 triangles a level over all of them; kTexMall + 1).
  New shelf kinds: `rail` / `rail_coat` / `rail_short` (garments hung along the rail, each turned to face along it),
  `books`, `covers`, `stationery`, `shoes`, `shoebox`, `toys`, `devices`, `glasses`, `pharma`, `beauty`, `folds` (stacks
  of 2 - 5), `household`, `drinks`. Bins are per site AND atlas; the centre's bins are fine detail: none beyond 30 m of the
  eye (`Site::bin_far`), levels 0 / 1 / 2 by 5 / 12 m as the mart's.
- **Detail**: the dressing is six REGIONS in `mall_in.mesh` (`i<region>.<material>@<m>`): the shops south of the galleria
  (`iS`), north of it (`iN`), the galleria with the atrium (`ic`), the supermarket (`iW`), the department store (`iE`), the
  food court (`iF`) - each material of each region its own part (culled, its index levels by its own distance), 235 parts.
  (The script makes a set a shop - `iS0` .. `iN3`, `ia` - and joins them at the end: 390 parts took the world past the
  ray-tracing structure's room for mesh parts, below.) Distances: food, cups, fruit, pastries 25 m;
  small lamps and kit 30 - 40 m; furniture 50 - 70 m; fixtures 80 - 120 m; the vault's ribs and signs 200 m. The whole
  file is still the `inside` stream (read within 180 m, drawn within 75 m of the building); the rooms' floors, walls and
  ceilings are the shell (`s`, the near level), so a shop seen through its window from the car park is a room, not a hole.
- **Textures** (two new slots, `kTexMall` 57 / 58; `kTerrainMatCount` 52, `kTextureCount` 59 in `vk_engine.h`,
  `cube.frag`, `deferred_lighting.frag` `LP_TEX_COUNT`, `lsd_capture.frag`, `nm_height.glsl`, `part_imp_bake.frag`,
  `light_port.cpp`; the terrain shaders' smaller arrays are untouched): `granite.png` painted from periodic noise
  (seamless by construction: speckled feldspar, a few quartz grains and glints, faint long veins, a little tone per tile,
  2 mm joints sunk in its height), roughness 0.07 (`cube_surface_helpers.glsl surface_rough_metal`, case 57) - the
  lighting pass's reflection ray makes it a mirror of the fronts and lamps; `atlas.png` holds four menu boards, two
  television pictures and six posters made with an image model (`tools/mall/src_img/m00..m11.png`, 0.75 credits each, all
  names invented, no real brand) and, painted in numpy with the goods' stroke letters (`make_goods.py`'s helpers, read,
  not copied): a SALE screen, the centre's directory, 16 cloths, 128 book spines, 16 covers, shoe and toy boxes, medicine
  packs, eight signs, small device screens, an eye chart, colour swatches. Loaded in `world_textures.cpp` (label
  `shop/mall_*`: streamed by need as the goods' atlas).
- **Materials** (`place.pkg`): `granite` (+ `s.granite` with a little of the rooms' night light), `atlas`, `atlas_lit`
  (self-lit by day: menus, screens, signs), `bronze` and `brushed` (the brushed metal finish -21), `marble`, `terrazzo`,
  `conc_pol`, `ceramic_*` (slot 27, polished: roughness 0.14), `oak`, `oak_l`, `oak_floor`, `walnut`, `wall_w`, `ceil_w`,
  `floor_sm`, `tile_w_f`, `vinyl_k` (each floor and wall with its `s.` night variant), `lamp_cove`, `lamp_spot`, `mirror`,
  `water`, `pool`, `steel_b`, `steel_w`, `rubber`, fabrics, paints, food and fruit.
- **People** (`npc/npc_people.cpp`, `npc/npc.cpp`, `npc/npc_impl.h`; `vk_engine/npc_world.cpp` adds `pkg:mall/mall.nav` at
  the place's origin, after the spotters' viewpoint): two roles - `Clerk` (Dress::Office; on its till's `clerk` spot 2 - 7
  minutes at a time, style 12 - the vendor's till clips -, now and then a minute tidying goods) and `Shopper` (civilians:
  `browse` spots before the goods 46 %, a shop `window` 12 %, a `queue` at a till 12 %, a `chair` 14 %, a `bench` 8 %, a
  `group` - each with a bag, a phone or a coffee now and then). The nav: 20 clerk spots (every shop's till, three
  checkouts, the department store's desk and beauty hall, three food counters, the cafe), 139 browse, 28 queue, 20 window,
  11 group spots, 64 chairs, 38 benches; `shoppers 28` (a new nav line); nodes at every shop's door and down its walk
  (each layout keeps that walk clear), a node in every supermarket aisle. 56 people in all (20 clerks, 28 shoppers, 8 in
  the groups). They are an added site's: there only while a player is near. **Agents: none were free** (366 in use - 806
  views with the commuters' 440) and there is no rule that lends agents of far sites, so `npc::kMaxAgents` 366 -> 422 and
  **the protocol 48 -> 49** (`net_state.h`). Dress: no shop uniform garment was made (the made-garment pipeline is a cook
  of its own) - the clerks wear the office people's clothes, so they read as staff.
- **Found and fixed on the way**: `World::Impl::free_place` (the first site's people's seats and spots: the station's
  locals and travellers) took a free seat of the kind ANYWHERE but the beach - the centre's 102 chairs and benches (and
  Shoreside's benches) were "free" for the station's people a kilometre away. It takes only the first site's places now
  (the added sites use `free_in_zone`). Test `[mall]` checks that the station's people are where they were without the
  centre.
- **Tests**: `[mall]` (tests/test_npc.cpp): the package's nav as an added site - the agents it adds (a clerk a till, 28
  shoppers, the groups' talkers) within `kMaxAgents`, the first site unchanged, everybody inside the building or on its
  plaza for ten minutes, the tills manned, shoppers walking, seated and queueing.
- **Measured** (RTX 4080, 1280 x 720 test window, the owner's settings - render scale 0.5, FSR 3.1 -, 13:00 and 22:00, NPCs
  on, `gpu-passes` sum, the median of a view's 20 lines, run 2 of 2, `build/trshot/mall2_run2.log`): entrance hall 6.1 ms,
  the atrium's pool 6.2, the galleria from the crossing 7.0 / from its end 6.8, the vault 5.6, the shops 4.9 - 7.1 (fashion
  7.0, books 7.1, shoes 6.9, electronics 5.3, pharmacy 5.1, kids 6.2, optician 6.5, home 4.9), the department store 5.2;
  at night entrance 6.1, galleria 6.9. The concourse measured 6.34 - 6.39 before (2026-12-09, NPCs off): **the designed
  inside costs about as much as the old one at this resolution**; of it `w_castle` (the mesh pass) 0.2 - 0.4 ms,
  `light_vis` 0.7 - 1.6, `deferred_lighting` 1.4 - 2.4. **Not measured at 1440p** (the test window is 720p by rule); the
  passes that grow with pixels (the two lighting passes) would be about four times as many pixels.
  **Found: past the ray-tracing structure's room the frame's ray passes cost ten times as much.** In both runs, in the
  food court and the supermarket (and the first minute at the entrance), `light_vis` went from ~1 to 10 - 12 ms and
  `deferred_lighting` from ~2 to 9 - 12 (sum 22 - 28 ms) - EXACTLY while `rt.cpp`'s mesh-part candidates were more than
  the room left after the trees (`VIBE_LOG_TLAS=1`: "mesh parts 9187 of 9280 .. 10165 taken (room 9187)"; every view
  with all parts taken was 5 - 7 ms, every view with some left out 22 - 31). The pick of what to leave out (`-(r / d)`,
  the smallest-looking first) is the engine's, not the centre's; why leaving some parts out makes the rays ten times
  dearer was not found (a guess: a part left out lets rays that it stopped run on through the whole world's
  structure). Done here: the centre's parts cut - the dressing's sets joined into six regions (390 -> 235 parts, after
  run 2: not yet measured in the game) and the products' bins 6 m (`Site::bin_m`: ~170 -> ~50 drawn). **Open, for the
  engine**: a world that grows past ~9 200 mesh parts near the eye anywhere hits this; look at what `parts_pick` leaves
  out (log the left-out parts' names) and at `mesh_reserve`'s hysteresis.
  Products drawn near the centre: 0.6 - 1.4 M triangles in 100 - 200 bins (`VIBE_LOG_SHOP=1`); the fill of 112 000
  products took 0.75 s on the frame thread in run 1 - on a worker since.
- **Rules**: a template's normals are its own (smooth); a picture's uv is the atlas' (`mall_atlas.py` is the one layout
  both scripts import - add a cell there, paint it in `make_mall_tex.py`); a prop that people walk round must leave the
  shop's walk clear (`shop_common`'s `aisle`); a shelf line is a front edge, a facing, a depth and a clear height in the
  game's frame (`shelf()` converts); a new product category needs a `wants` line in `shop_goods.cpp`.
- **New asset files** (the package folder ships whole): `levels/city/places/mall/tex/` (granite, granite_h, atlas, atlas_h),
  `mall.kit`, `mall.shelf`, `mall_in.2.mesh`; sources `tools/mall/src_img/`.

### Kestrel Court at night: spot lamps, a black granite that takes light, why the floor mirrors nothing at night (2026-12-10, agent "mallnight")

The owner (same round): "fancy black granite that is reflective ... well thought interior lighting". By day good; at night
the floor was pure black - no pools of light, hardly a reflection of the lit shop windows (`mallnight_r1_4`, `_5`, `_6`).
- **Spot lamps in the place package format** (`engine/place_package.h RoomLamp`, `parse_lightin`; test `[package]`): a
  sidecar's `lightin x y z [strength] [spot dx dy dz <inner> <outer>]` - the axis and the cone's half angles in degrees.
  `package_stream.cpp` keeps axis and cones beside each room lamp (a plot's turned with the plot); `pkg_stream_room_lights`
  hands a spot straight to the lamp list (`state/lights.h light_list_add_room_spot`: the room lamp's white light x
  `kRoomLampPower` 2.1, with the axis and cones, reach `kRoomSpotReach` 12 m, the windowed inverse square from 8 m) instead
  of a slot of the scene block. **No shader changed**: the lamp list always had spots (`light_list.glsl vl_at` - the cone
  is part of the light's value, so the shadow ray, the lamps' shadow filter's unshadowed / blocked split, `vl_weight` /
  `light_vis_pick` and the light tree's cone bounds all see it; the car beams and pad floodlights use it). Without the
  list's pick (`VIBE_OLD_LIGHTS`, `lp_lamp_pick` off) a spot goes into the slots as an all-round lamp, as before; the slots'
  readers (froxel fog, grass, the ground's passes) never see spots. **Rule: a spot's reach is 12 m** - the light tree is a
  range query by reach; at the room lamp's 34 m every pixel of the concourse met all 72 spots (+0.8 - 1.0 ms). Mount a
  spot no higher than ~10 m over what it lights.
- **The centre's lights** (`tools/mall/mall_inside.py`, `make_mall.py light_in(.., spot=)`): 36 soffit spots (every other
  downlight, the two rows staggered, half angles 6 / 14 degrees, tipped 8 degrees onto the walk), 10 spots under the
  vault's rib crowns down the middle (6 / 12), 10 narrow accent spots from the vault's curbs onto the opposite shops'
  fascias (6 / 12); in the atrium four onto 'Updraft' (8 / 14) and twelve floor spots by the slat walls (6 / 14). The old
  all-round lamps there are a low fill (galleria 1.0 -> 0.3, atrium 1.2 / 1.0 -> 0.5 / 0.4). Round 1's 12 / 24-degree
  cones overlapped into an even grey carpet at 4.9 m spacing.
- **The granite** (`make_mall_tex.py`, `-- --only granite` makes it alone): base sRGB 0.085 -> 0.14 (linear ~0.02), the
  feldspar speckle a little stronger, the joints 0.06. (Round 1's 0.225 / linear 0.045 read as grey stone by day.)
- **Why the floor mirrors nothing at night - the engine's, not the centre's** (for the lighting owner): the lighting pass's
  reflection ray (`deferred_lighting.frag`, "Ray-traced glossy reflections") lights what it hits with the sky's ambient and
  the sun only (`refl = halb * hl`) - no lamps, no `own` / `night room` light, and no glow: the materials table has an
  emissive column but every mesh part is written with zero (`rt.cpp write_instance(.., glm::vec3(0.0f), false, ..)`), and
  self-lit parts (`emissive.a > 0.5`: signs, lamp lenses) and glass (-3) are not in the ray-tracing structure at all. So at
  night a ray from the granite into a shop window goes through the glass and finds the shop's goods lit by a black sky.
  The screen march (`lp_screen_march`, last frame's lit picture) would catch what is on screen, but it is off in the
  owner's settings and reaches only `clamp(cam_dist * 0.5, 4, 40)` m. Nothing in the package's data can change that.
- **Seen** (RTX 4080, the owner's settings, 1280 x 720 window, `VIBE_TEST_TOD_JUMP=6000:22` for the night views; views
  2 galleria by day, 4 galleria at 22:00, 5 the floor by a shop at night, 6 the atrium at night; `mallnight_r1_*` before,
  `_r2_*` round 1, `_r3_*` round 2): by day the floor is black polished stone mirroring the fronts and the vault, as before;
  at night separate pools of light run down the galleria in a rhythm (`_r3_4`, `_r3_5`). In the atrium the floor pools are
  faint (`_r3_6`); the sculpture is lit. The floor still mirrors almost nothing at night (above).
- **Cost** (`gpu-passes` sum, median of a view's ~34 lines, before -> round 2; round 2 was built on a newer main, with the
  navigation round): galleria by day 7.66 -> 7.99 ms, at night 7.78 -> 8.18, the floor view 8.65 -> 9.31, the atrium at
  night 7.65 -> 8.31, the atrium from its side 8.83 -> 9.83. The galleria within 0.5 ms; the atrium's views 0.7 - 1.0 over
  (`deferred_lighting_main` +0.5 - 0.8) - not taken apart (the two builds differ by more than this work).

### Kestrel Court leftovers: slats as a picture, fewer atrium lamps (2026-12-10, agent "mallfix")

Data only (`tools/mall/mall_inside.py`, `make_mall_tex.py`, `mall_atlas.py`, `place.pkg`, the atlas, `mall_in.2.mesh`,
`mall.col`); no code, no collider changed, so the navmesh was not baked again.
- **Oak slats are a mip-mapped picture** (`mall_inside.py slat_panel`, material `oak_slat` on the atlas, slot 58; the
  picture is `mall_atlas.SLATS`, painted by `make_mall_tex.py slats()` from the game's own oak into the atlas' free
  corner, periodic both ways, with its height for the normal map). The galleria's slats (3.7 m over the eye) are the
  picture at every distance, one part. The atrium's are geometry within 2 m (`SLAT_NEAR`) and the picture beyond
  (`@-2`), in stretches of 2.2 m of ONE wall (with both walls in a part the eye was always "near"). `oak_far` is unused.
  Seen in stills (`mallfix_before_*` / `mallfix_after_*`: 7 galleria, 9 along the atrium's wall, 10, 16, 18): no moire.
  **Not seen in motion. The atrium's walls read darker and browner than the geometry did** (face-on the gap is 56 % of
  the picture; real slats hide their gaps at an angle) - widen the slat in `slats()` (`SW`) or lighten the gap if wanted.
- **The atrium's lamps: 18 -> 10** (one fill up in the lantern, three spots on 'Updraft', six floor spots 6.0 at 6 / 12
  degrees). Cost, `gpu-passes` median, 640 x 360 inside, one run each on the same build: the atrium at night 4.85 -> 4.68
  ms, from its side 5.01 -> 4.87, its floor 4.85 -> 4.67 (`deferred_lighting_main` -0.07 to -0.15).
  **The floor's pools did NOT become distinct** (`mallfix_after_16`, `_18`): the granite is still too dark for a pool at
  the night exposure, as "polish" found; the white glint of the old fill before one's feet is gone. Open.
- **Fascia accents** 6 / 12 -> 4 / 8 degrees, aimed 25 cm higher: meant for the door jambs that flare white at night
  (`mallfix_before_20`); **they flare the same after** (`mallfix_after_20`) - the cause is not these spots. Open.
- The galleria's night views measured 0.4 ms MORE after (4.71 -> 5.11) with lighting lower: other passes appear in the
  after run's lines (culling, occlusion) - run to run, not this data; not taken apart.

### Kestrel Court's entrances: two roads, pavements, crossings, a bus stop (2026-12-10, agent "mallroad")

The owner: "The entrance to the shopping mall must be much more serious. Also from the other side as well (direction
residential town). Including stoplights etc." - then: pavements for pedestrians, zebra crossings, a bus stop on the
other side. Before: one 6 m road of 92 m at 6.8 % from the coast road at (1209, 1549) to the plot's north-west corner.

**The roads** (`levels/city/places/mall/mall.roads`, built by the package road builder; ids are stable):

| id | from | leaves at | arrives | width | length, grade | chainage |
|---|---|---|---|---|---|---|
| `mall/main` | `course`, south side | (1263.1, 1535.3), heading (0.26, 0.97) | north edge (1290, 70.56, 1604), heading south | 11 m (the coast road's own section) | 68 m, 3.0 % on average, steepest 4.6 %, level for its last 9 m | 170 000 |
| `mall/east` | `south`, west side | (1504.6, 1668.5), heading (-1.00, -0.06) | east edge (1428, 70.56, 1675.1), heading west | 7 m | 71 m, level (0.1 %) | 174 000 |

- *Why there.* From x = 1080 east both shoulders of the coast road are the interchange's slip lanes (sheets of
  asphalt 3.7 - 8.3 m from the centre line), and from x = 1275 the ramp to the south highway has left the road: the main
  mouth is at x = 1263, the last place before the ramp's nose, where the coast road is 4 m higher than at the old mouth
  (68.5 m against 64.3) - that, and 68 m of road in a long S, is what took the grade from 6.8 % to 3 %. The slip lane
  that passes the mouth is the junction's deceleration lane. The east road leaves the south highway just south of the
  interchange, at the bend's apex where the highway runs due south, and passes UNDER the flyover of the ramp from the
  coast road (deck at 76.5 m over a road at 70.6); it enters the car park in line with the road before the centre's
  front. Toward Shoreside that is the cleanest link: the depot's road is 260 m further south behind a 78 m knoll,
  Shoreside's own road 900 m.
- *The format gained two general things* (`engine/place_roads.h`, tests `[pkglevels]` "a roads file"): `mouth <r>` -
  the corners of a road's mouth on the road it leaves, rounded to r metres instead of 4 (`Junction::flare` of a
  `kSideMouth` record, at most 14.5 m less the road's half width: the record's box; `highway.cpp junction_ad` and its
  twin `road_field.glsl rm_jn_rr` / `rm_jn_ad`, record `[3].y`); and a block `busstop <name>` (`on <road>`, `at <x> <z>`,
  `bay`, `dest <x> <y> <z>`) - below. `kBuilderVersion` 2. **Junction records: 22 of 32 in use** (19 before: each of
  the two roads a `kSideMouth` and a `kEnd`, the bus stop a `kBay`; the old road's two are gone).
- *No ground shapes were added*: both roads' cuttings and fills are the road system's own shelf (the main road cuts
  1 - 3 m through the rise north of the plot, the east road lies on the land), and they meet the plot's terrace at its
  level - the slab's edge dives under the ground's asphalt at both gates as at every `kEnd` join (`road_joins`).

**What stands along them is the package's model** - `tools/mall/mall_roads.py`, read by `make_mall.py` as its other
parts. It does not copy the roads: it ASKS THE ROAD BUILDER, through two new switches of `vibe_roadbake` - `--print`
(every road's centre line and every junction record as text) and `--at <file>` (the ground's height, roads and places'
shapes included, at given points). The script runs once without heights to learn which points it stands on, asks for
them, and builds again. So a road moved in `mall.roads` moves pavements, paint and marks with it: **run order after a
change to mall.roads: build (`bld.sh <name> --all`), `vibe_roadbake`, Blender `make_mall.py`, `vibe_navbake
levels/city/places/mall`.** `$VIBE_ROADBAKE` names the exe, else the newest `build*/vibe_roadbake.exe`.
  - `pavement(road, s0, s1, side, d0, drops, ...)`: a kerbed pavement 2.4 m wide, 12 cm over the road's edge, lying on
    the ground across (so a cutting's foot does not come through it), kerb dropped where a crossing lands (with a
    tactile strip), run down to the paving at a gate; its boxes in the sidecar are what people walk on and what the
    navmesh is baked from. `zebra`, `paint` (a patch of paint laid on the ground's asphalt, 2.5 cm over it), `arrow`,
    `street_lamp`, `direction_sign`, `mark`.
  - `junction_set`: what each entrance gets - pavements, a zebra one car's length back from the public road, the stop
    line of the way out behind it, an arrow on each lane, and the marks. The ground itself paints each road's edge
    lines, the main road's centre line and the give-way dashes at the mouths.
  - *Main entrance*: pavements both sides (the west one goes round the mouth's corner to the coast road's edge), a
    second zebra on the level stretch before the gate, and before that a kerbed SPLITTER ISLAND in the middle of the
    road with the entrance sign (a dark slab, the centre's name lit on both faces) and a keep-right post; four lamps,
    a direction board for the coast road's eastbound traffic, seven trees on the verges.
  - *East entrance*: a pavement along the south side to the plot, a stub on the north side for the zebra's landing,
    two lamps, a board for the south highway's southbound traffic, five trees.
  - *In the car park* (`park_walks`; `make_mall.py`): the old gate at the north-west corner is gone; the ring road
    joins both gates (no dead end). A MARKED WALKWAY from the main gate's east pavement to the plaza - one column of
    bays given up (278 bays, were 284), zebras over the ring road and every aisle, a hatched lane between the bays,
    the islands opened where it passes; the plaza runs on east to the ring road, where a zebra lands from the east
    road's pavement; give-way bars for who drives out at both gates.

**The bus stop** (`busstop coast` in mall.roads). Opposite the main entrance there is no sound place: the far shoulder
is the ramp from the south highway coming down on its bank, the near one the exit lane. The stop stands where the slip
lanes end, at (1036, 1582) on the coast road, 230 m west: a lay-by either side (a `kBay` record - paving, kerbs and
footways are the road system's, as at the mine's stop), the game's own stop model at each kerb (shelter, bench, pole,
timetable, lamp: `assets/bus/stop.mesh`), a zebra between the two stops with a stop line either way and kerb ramps, and
a pavement along the coast road's south side back to the main entrance - behind the slip lane (8.8 m from the centre
line), then behind the lay-by's footway.
  - `highway::bus_places()` lists the stops from data (id, the place on the centre line, bay, where who gets out
    goes); `highway_furniture.cpp` adds them to the signs' `bus_stop` points. `rocket.cpp` stands the stop model at
    a place the NPC world does not serve, by the NPC world's own rule for the kerb - so it stands there either way.
  - The stop lies 235 m from the plot, where the package's near model is never drawn (`place.pkg` `level near`): the
    pavement to it, its lamps, the zebra and the stop lines are in the MID model too (`upto(1)`), and the pavement
    has `nograss` rectangles in the sidecar (beyond a road's verge the grass is the land's). Both were added after the
    last picture and are not looked at: in that picture the zebra was missing and grass stood through the pavers.
  - **No bus stops there yet.** The buses' places are code (`npc_world.cpp set_bus`, `bus_stop_hints`); a fourth place
    brings seven commuters and so a larger `kMaxAgents` and a new network protocol - left to whoever owns the traffic.
    To serve it: append `highway::bus_places()` to the stops, dests and bays given to `set_bus`.

**Marks for whoever stands signals and handles crossings** - lines of `mall.col` (plot frame: x east, y up, z south
from the origin (1350, 70.5, 1685); yaw as everywhere, forward = (sin, ., -cos)); the loaders skip them:
`mark signal <x> <y> <z> <yaw> <name>` (a pole's foot; yaw: the way the traffic it faces drives, for `:walk` the way
across), `mark stopline <x> <y> <z> <yaw> <width> <name>` (its middle, the way the traffic drives),
`mark crossing <x> <y> <z> <yaw> <metres across the road> <width> <name>` (its middle, the way one walks),
`mark busstop <x> <y> <z> <yaw> <name>` (the kerb's middle, the way the bus drives). Since the third round (below): a
`mark crossing` with an island in its middle ends in the word `refuge`, a signal's yaw is the way the traffic it controls
drives for every pole, and `<junction>:far` is a pole on the public road's far verge. The airfield's two zebras (the
only other crossings in the world: painted in its model, on its own paving) have `mark crossing` lines in
`airfield.col` in the same form.

**Not done / open**: no signal heads (the marks are for them) and no traffic routing onto either road; no zebra across
the coast road AT the main entrance (nothing sound to walk to: the one at the bus stop is the crossing); one lane each
way on the main road with a splitter island, not two lanes each way (a road of the system is one carriageway; wider
would need a second line or a mesh); the kerbs at the lay-bys are not dropped at the zebra (they are the road
system's: a wedge of kerb stone ramps up to them); the main road's pavements leave a strip of verge between the
asphalt's edge and the kerb where the ground's edge dust shows; nobody walked or drove any of it in play.

### Kestrel Court's traffic, lights and crossings (2026-12-10, agent "cross")

The owner: "the entrance to the shopping mall must be much more serious, also from the other side, including stoplights"
and "think of AI when someone wants to cross the road. No blocking situations and no harm to people, and people should
cross the road when possible."

**Traffic onto the two roads** (`vk_engine/npc_world.cpp commute_setup`, "THE SHOPPING CENTRE"; `engine/mall_park.h`).
- A quarter of the commuters (`CommuteSetup::work_share`, 250 by default, were 220) go to the shopping centre instead of
  the tower: `CommuteSetup::Bay::work` 1, a commuter's `work` for good; their stay is 0.4 of a working day's.
- Lanes: `mall-main-in / -out` (the lanes' distance from the middle is where the place marks its stop line),
  `mall-east-in / -out`, and at each mouth `-right-in`, `-left-in` (gives way to the oncoming lane), `-right-out`,
  `-left-out` (give way only without lights). Which entrance a car takes is the planner's: the quicker way from where
  it is - from the coast road the main road, from the south highway the east road, and the same going home.
- The car park: the ring road ONE WAY (`mall-ring-west`: the north leg westward and the west leg south, on to the road
  before the front; `mall-ring-east`: that road eastward and the east leg north), the gates' four connectors (in: giving
  way to the ring), and per half aisle a lane in and a lane out 1.4 m either side of its middle (`mall-aisle-w1-in` ..).
  **The model's aisles are closed at both ends by kerbed islands** (the middle ones carry trees): a half aisle is
  entered and left over its OUTER end island - cars drive over 2 m of kerb and mulch there. Open item for the model.
  (Done the same day, agent "mall3": every aisle is open at both ends - "Kestrel Court, third round" below.)
- `Bay::aisle_out`: the lane a car backs out on to when it is not the one it came by (a dead-end aisle). `Bay::via_aisle`:
  a walk of its own, reached along the aisle. The west half's drivers walk the marked walkway (its zebras over every
  aisle), the east half's the middle lane to the crossing before the doors.
- Of every five bays along a row three are kept free of the package's own parked cars (`place_bay_reserved`, id `mall`):
  the middle one is a visitor's, its neighbours stay empty.
- **Shoreside is a third home** (`shore-in / -out` on its road, the four turns at its mouth; traffic lights
  there since 2026-12-26; share 0.3 against the airfield's 0.8 and the station's 0.2): its people drive south to the tower or north to
  the shopping centre, which they enter by the east road and leave by it - the east junction's traffic. If the graph
  is not usable with it, the commuters are set up without it (`npc_commute_set`). `VIBE_NO_SHORE_COMMUTE=1`.
- Two things learnt in the runs: two turn lanes that END AT ONE POINT of a lane join each other's end, not the lane
  (`commute.cpp find_join` takes the nearest lane) - the turns in end 6 m apart, the turns out begin 6 m apart; and a
  turn into an aisle must be over before the first bay (a curve that ran on swept the outermost bay, and a parked
  car there held every car that came - the two outermost bays of a row are kept free as well).
- `VIBE_NO_MALL_TRAFFIC=1`: as before (nobody drives there, every bay may have a parked car).

**Lights at both junctions** (`vk_engine/places/signals.cpp` "THE SHOPPING CENTRE'S TWO JUNCTIONS"; the centre:
`npc/traffic_centre.h`). Junctions `mall-main` (coast road) and `mall-east` (south highway), three phases:
0 the public road both ways (the rest; the walkers over the side road have green with it), 1 THE PROTECTED TURN (the
way whose turn into the side road crosses the oncoming lane goes alone - called when its lane stands at green for 4 s,
or somebody stands in the middle), 2 the side road out (called by who waits). Amber 3 s, all red 2 s and until the
middle is empty and nobody walks on the zebra (15 s at most).
- The centre gained: `TcApproach::also` (the other phases an approach has green in), `turn` (the phase called when its
  queue stands at green), `half` (a lane with a slip lane beside it), `TcJunction::walkers / ped_wait`
  (`TrafficCentre::ped`, told by the crossings), a way that keeps its green into the next phase shows no amber and the
  all red does not wait for the middle.
- Poles at the place's `mark signal` lines (the way out's, two corner poles a junction); stop lines on the public road
  20 m before the mouth's middle, painted here; a lane with one of the interchange's slip lanes beside it gets one bar
  across both. The walkers' heads (`mark signal <name>:walk`) are made in code: a post, a head, a red and a green figure.
- `VIBE_NO_MALL_SIGNALS=1`: none there.

**Crossings** (`npc/crossing.h` the decisions and the controller, `npc/crossing.cpp` what it measures;
`vk_engine/places/crossings.cpp` the game's half; tests `tests/test_crossing.cpp`, tag `[crossing]`).
Every `mark crossing` of a place's sidecar (`engine/place_marks.h`) is a crossing: the shopping centre's (13: two at the
junctions' lights, the gate's, seven in the car park, the bus stop's over the coast road) and the airfield's two.
- *One controller on the one space of all vehicles* (stepped with the lights: `server::Server::step_lights`). It sees
  every vehicle and everybody on foot there; nothing of the systems that drive is touched.
- *Who drives is held by a BAR* before the zebra, the red lights' own means (an `npc::Obstacle` 64000 + k and a box
  `VSys::None` in the space): laid only before a car that can still stop (`cx_can_stop`: 0.7 s, 3.2 m/s2, 2 m to
  spare) and only while somebody waits at the kerb or is on the zebra - the PLAYER too (seen in the space; a player
  within 1.3 m of the kerb at a zebra is somebody waiting). A car that cannot stop is let through.
- *Who walks asks* (`Crossings::may_step`, from `npc_people.cpp walk_toward / walk_ground` and `commute.cpp walk_on`):
  let off the kerb only when every approach is safe - no car, a car held that can stop, or a gap of the crossing time
  + 2 s (`cx_gap_ok`). Else he stands at the kerb and is counted as waiting. On the zebra he walks 1.7 m/s and is never
  stopped by the controller.
- *Fairness* (`CxFair`): the walkers cross as a platoon; nobody new steps off after 10 s while a car waits; then the
  cars have 6 s; a walker who has waited 12 s gets the next gap whatever the cars' run.
- *Keep clear*: a car is held before a zebra while the lane beyond it is full. A vehicle standing on one for 8 s is
  logged and the walkers are let go round it (they walk through no vehicle); somebody on one for 24 s is logged, the
  cars stay held.
- *Sirens*: no bar, nobody steps off.
- *With lights* (the junctions' two): walkers step off on their green only (`cx_walk_green`); a car turning over the
  zebra gives way to who is on it; the centre's all red waits for them.
- *One lane for both ways* (a car park's aisle, under 9 m): each side's bar spans the road; a bar is lifted while a
  car of the other way is coming off the zebra toward it.
- *Paths*: a road's asphalt costs a walker 5 x (was 3 x), a zebra 1 x (`crossing_at` in the world's tiles, a floor of
  boxes in a package's bake: `nav_file.cpp col_boxes`) - paths route over a zebra within a sensible detour.
- No rule of the police or the guards makes crossing a road an offence (none was there; none added).
- `VIBE_NO_CROSSINGS=1`, `VIBE_LOG_CROSSINGS=1` (every 30 s a line per crossing used).

**The bus** stops at the centre's stop (`highway::bus_places()` appended to `set_bus`; `VIBE_NO_MALL_BUS=1`): a fourth
place, seven riders more - `npc::kMaxAgents` 429, **protocol 52**. Its riders walk a way of their own
(`npc::World::set_bus_routes`, built by `crossings.cpp mall_bus_routes` from the pavements' boxes in the sidecar): from
the far stop over the stop's zebra, east along the coast road's pavement, down the entrance road's west pavement, over
the zebra before the gate, along the car park's walkway and the plaza to the doors, where they are indoors for their stay.

**Measured** (2026-12-10, three runs at `VIBE_NPC_FAST=4`, 08:00, the eye held at each place in turn; the last one
19 minutes of NPC time; `VIBE_LOG_TRAFFIC`, `VIBE_LOG_CROSSINGS`, `VIBE_LOG_JAM` with `VIBE_JAM_AT` at both junctions, the
car park and the bus stop; pictures `build/trshot/cross1_v_*.png` .. `cross3_v_*.png`):
- through the junctions: `mall-main` 6.0 vehicles a minute (near way 24, far way 60, way out 33 in 19.5 min), `mall-east`
  3.5 (far way 61, way out 8; nobody came down its near way). The main junction changed phase 21 times for the way out
  (12 "ran empty", 9 at its longest green), once for a siren and once for the protected turn; the east one 8 times.
- the longest stand of a car: 5 s within 150 m of the main junction outside a red light's wait, the worst mean wait on a
  way out 19 s (main) / 7 s (east); in the car park 50 s (a queue behind a car turning into a bay at an aisle's mouth -
  the bays nearest the mouths are no visitors' bays since: `mall_park::bay_commuter`, not run again).
- the crossings: 156 walked over the car park's zebras (the road before the front 47, the doors' 36, the aisles' 67),
  cars held 45 times; the longest wait of a walker 4 s, of a car at a zebra 4 s. With THE PLAYER standing on the bus
  stop's zebra a car and a lorry stood before the stop line for as long as he stood there (46 s) and drove on when he
  left (`cross3_v_0.png`).
- Seen: the poles and heads at both junctions, the walkers' heads green with the main phase (`cross1_v_1.png`,
  `cross3_v_3.png`), cars on the ring road and in the aisles, drivers on the walkway (`cross3_v_4.png`).
- NOT seen in the game: a bus's riders on their way to the doors (nobody had ridden to the centre's stop within a
  run; the test `[bus][crossing]` walks them over a zebra and back), a walker at the junctions' zebras (nobody's way
  leads over them yet), the protected turn at the east junction, a LAN client.
- (Third round, below: the aisles are open, the far verges have a `:far` mark each, the signal marks' yaw is the traffic's.)
- Open: the car park's aisles need openings at their ends in the model (cars drive over the end islands' kerbs);
  the walkers of the east half cross the middle islands' ends by a tree; a pole of each junction's far way stands on
  the near side's corner, its mast arm away from the road (no mark on the far verge: slip lanes there); the lights'
  `next` phase is not sent to a client, which shows amber where the host keeps a way green into the next phase; the
  commuters' plan lines call every destination "tower".

### Kestrel Court, third round: open aisles, refuges, the signs and windows, the lamps (2026-12-10, agents "mall3", "mall4")

Data only - `tools/mall/*.py`, `place.pkg`, `mall.roads` and what they make (`mall.mesh`, `mall_in*.mesh`,
`mall_far.mesh`, `mall.col`, `mall.shelf`, the atlas), `mall.navtiles` (`vibe_navbake`) and `levels/city/world/home.roadnet`
(`vibe_roadbake`; `[roadbake]` passes). No engine code, no protocol change.

**For the traffic** (marks and bays in `mall.col`, plot frame as above):
- *The aisles are open at both ends.* The islands between the rows end square with the bays (`island(.., ends=False)`)
  and every block of bays ends in a CAP (`make_mall.py cap_island`): a kerbed island as long as the rows it ends, 2 m
  out from the last bay, its two outer corners rounded to 1.5 m. Nothing stands across an aisle's mouth on the ring
  road's legs or on the middle lane; the caps by the middle lane carry a tree, those by the ring road none.
- *Bays*: the 278 places as before; each car stands 15 cm back from the bay's middle toward the aisle (the longest
  car is 5.3 m in a 5 m bay: centred, its nose stood in the island's kerb). The row islands' trees stand ON BAY LINES
  (bays 2, 9, 16, 23 of a half on the lamp islands, 6 and 17 on the others) - never before a car's nose. The visitors'
  rule (`mall_park.h`) is untouched and still matches the bays' x (`kBay0` 6.78, pitch 2.56).
- *Signals*: every `mark signal` yaw is the way the traffic its head controls drives (`<j>:out` was the way in). At
  both junctions the corner pole UPSTREAM of the mouth on the side road's side is the near way's, the other corner's
  the far way's, and `<j>:far` is a new pole on the public road's far verge 19 m upstream of the mouth for the far way
  (`mall_roads.py junction_poles`): `main:far` 5.95 m from the coast road's centre line (the deck of the ramp from the
  south highway is 45 cm beyond), `east:far` 9.2 m from the south highway's (beyond the slip lane).
- *Refuges*: `mark crossing .. refuge` (`engine/place_marks.h` reads it) on three zebras, each with a kerbed island
  1.2 m wide (main gate 1.6 m) either side of the zebra, the zebra at the road's level between them, a yellow tactile
  strip in the gap and a keep-right post at the outer nose: the bus stop's 16.6 m over the coast road (islands 4.6 m
  long, the stop lines shortened to end 0.8 m from the middle), `main` by the coast road (11 m: an island from 3 m
  before the zebra - a turn in from the coast road is over by then - and one 4 m beyond, past the way out's stop line,
  which ends 0.8 m from the middle), `main:gate` (the splitter island now has a nose beyond the zebra). The lay-bys'
  kerbs at the bus stop zebra are still the road system's (a wedge of kerb stone ramps up to them). The navmesh was baked again (`vibe_navbake` lays a floor along every crossing).
- *The pavements' kerbs* stand 35 cm inside the road's nominal edge (`KERB_IN`): the ground's asphalt ends in a strip
  of edge dust short of its width, and with the kerb outside it a strip of verge showed between.
- *The east road* (`mall.roads`): the via 7 m south 16 m after the square-off (the wiggle) is two vias making one even
  diagonal of 40 m into the gate.

**Seen from outside**: KESTREL COURT stands on a dark fascia on the glass porch's front edge (it was on the sign wall
6 m behind, where the porch's head bar and roof edge cut across the letters); the two shop signs next to the porch end
3.5 m short of it (the glass box stood before them); the anchor stores' window band has a dark reveal and lit posters
behind the glass; each shop's car park window is a 1.5 m display box (back wall in the shop's colour, lit at night,
three posters, a plinth and risers with the shop's goods, mannequins or plinths); the car park asphalt 0.78 -> 0.86
(it read darker than the roads at both gates).

**Inside**: the shops' back is a full-height wall 1.62 m in from the car park glass (the 2.6 m partition let the trees
and sky show over it); the toy shop's gondolas have three levels (a toy box did not fit the fourth's 28 cm); track
lights and their cans are `lampcan`, a self-lit black - not in the ray-tracing structure, so no dark smudge beside
each can; the room lamps hang 1.3 m under the ceiling (0.5 m burnt a disc on the ceiling over each); the electronics
shop's floor is honed concrete `conc_mat` (the polished one mirrored its lamp as a white blob); the shop fronts' frames
and jambs are `bronze_p`, a satin paint (the brushed metal streaked every spot into a white flare at night); the
atrium's six floor spots are 9.0 at 5 / 10 degrees, each over a round INLAY of lighter granite 2.6 m across in a
bronze ring (`granite_l`) - the pool lies on the stone that takes it; the slat picture's slat is 40 of 64 pixels (was
28) and the near slats 6.8 cm of 11.

### Kestrel Court's brand: logos on every sign, in one atlas (2026-12-10, agent "brand")

The owner: "nice logos and branding for the shopping centre, also shown outside". The artwork (generated; every name
invented) is `tools/mall/brand_src/` - per unit `<slug>_mark.png` (1024^2), `_mark_light`, `_word_dark` (2048 x 512 lockup),
`_word_light`, and the centre's `kestrel_court_pylon.png` / `_banner.png` (opaque, gold frame on charcoal); its
`README.txt` lists every file. It was first put in `levels/city/places/mall/tex/brand/`; moved to `tools/` because the package
folder ships whole and the game reads only the packed atlas (as the menu pictures' sources, `tools/mall/src_img/`). Not
in Git LFS: 14 MB of sources a script reads, as `src_img` (16 MB) - the tree's LFS is for files the game loads.

```
blender -b --python tools/mall/make_brand_tex.py   ->  levels/city/places/mall/tex/brand.png 4096^2   (2.5 min)
blender -b --python tools/mall/make_mall_tex.py -- --only atlas   (the menu boards' headers - below)
blender -b --python tools/mall/make_mall.py ; vibe_navbake levels/city/places/mall   (the totems and the portal are solid)
```

- **One texture, slot 59** (`kTexMall + 2`; `kTerrainMatCount` 53, `kTextureCount` 60 in `vk_engine.h`, `cube.frag`,
  `deferred_lighting.frag LP_TEX_COUNT`, `lsd_capture.frag`, `nm_height.glsl`, `part_imp_bake.frag`, `light_port.cpp`;
  `world_textures.cpp` loads it with the granite and the atlas, label `shop/mall_brand`: streamed by need, mip-mapped and
  BC7 in the texture cache as every picture; no normal map - a self-lit part is not shaded). Layout: `tools/mall/mall_brand.py`
  (imported by the packer and by the model scripts, as `mall_atlas.py`): the centre's and the anchors' wordmarks
  2048 x 512, the shops' 1024 x 256, 17 marks 512^2 (with a margin), the pylon 512 x 1536, the centre's banner and two
  shop banners (Saltline, Dapple: made by the packer in the banner's likeness - frame, mark, the name cut from its lockup)
  512 x 1280.
- **Why opaque cells, no alpha**: a self-lit textured part (`cube.frag`: `emissive.a > 0.5` with a texture slot) writes
  `texture * tint` as its light and has no alpha test (only the vegetation's cards cut). So the packer composites each
  light-on-dark picture onto its charcoal panel (#1E1E20, area-scaled in premultiplied colour) and the sign quad IS the
  panel: lit letters on dark, the panel's 0.013 x tint stays dark at night, the logo glows. The dark-on-light versions are
  not packed (no sign of the centre is dark on light).
- **Materials** (`place.pkg`): `brand` (out of doors: tint 2.4, `glow 0 0 0` - by day the renderer shows a self-lit part
  at 0.45, a white letter ~1.1, as the old letters) and `brand_d` (indoors, `day`: 1.35 day and night). The quads:
  `mall_inside.py brand_quad / brand_face` (a picture looking along any horizontal direction, never mirrored).
- **Where**: the porch fascia (now charcoal `panel_k`): the KESTREL COURT lockup 2.7 x 10.8 m; the anchors' fronts their
  wordmarks 2.2 m over the entrances and on their side walls 2.8 m on a charcoal board; the six shops' bands over the canopy
  (charcoal now) their wordmarks 1.4 m; INSIDE every shop's fascia (charcoal) its wordmark 1.06 m and a BLADE SIGN with its
  mark (0.8 m square, both faces, bronze frame, on a steel arm 4.35 - 5.15 m up by the front's left pier); the anchors'
  fascias 1.26 m; the supermarket's back wall over the gap between its fridge runs 2.1 x 8.4 m, facing the doors; the
  food court's three counters LANTERN NOODLES, EMBER & BUN and HEARTH & CRUMB (were Noodle Yard, Bun & Ember, Gelato Giro;
  the third is a bakery: loaves where the gelato tubs were) their wordmarks over the menus, and the boards' pictures a
  charcoal header with the wordmark (`make_mall_tex.py menu_header`); Hearth & Crumb's board is painted there
  (`bakery_menu`: breads, pastries, drinks); the Copper Kettle kiosk its wordmark on a charcoal panel over the bar. OUT
  OF DOORS: the 17 m pylon at the plot's corner is the pylon picture 4 x 12 m both faces (was letters on four panels); a
  TOTEM at each junction (`mall_roads.py totem`: the pylon picture 2.4 x 7.2 m both faces, a steel frame on a stone plinth,
  its faces along the public road) - main: 13 m down the main road, 11.6 m west of it; east: in the mouth's south corner
  (s 4.5, 11.5 m south) - the flyover of `interchange/r3` crosses the east road at s 8 - 15 (deck 6.7 m over it) and
  would hide it from the highway further in; a PORTAL over the east road 5 m before the gate (`gate_portal`: two steel
  posts beyond the pavements, a beam with the lockup both faces, 5.0 m clear); the main gate's island sign the centre's
  banner on both faces (a blue P under it); the two direction boards the centre's mark at their left (boards 1 m longer);
  the 17 car park masts two banners each, across the aisles' way, 4.2 - 6.2 m up: the centre's, and on every other mast
  a shop's on the other side. The mid model has the facade's, the pylon's, the totems' and the portal's; the far model
  the porch's lockup and the pylon's picture.
- **Cost**: the groups (mesh parts) went DOWN - 420 -> 413 (`mall.mesh` 136 -> 130, `mall_in.mesh` 174 -> 171, `mall_in.2.mesh`
  103 -> 105, the far model 7): the font's letters of every sign (tens of thousands of triangles) are 2 triangles a sign
  now, in one `brand` / `brand_d` group a set. The one texture: 4096^2 (BC7 ~22 MB with its mips in video memory, streamed
  with the shop's pictures). Measured (RTX 4080, the owner's settings - render scale 0.5, FSR -, 1280 x 720 test window,
  NPCs on, `gpu frame` median of a view's ~10 lines; one run on main b3082b5f's build, one on this; the same 36 views,
  12 of them warm-up; `build/trshot/brand_before.log` / `brand_after.log` of the two worktrees), before -> after, ms:
  by day the front 3.79 -> 3.78, the front's west end 3.68 -> 3.59, the car park (banners) 3.92 -> 3.91, the galleria 4.75 ->
  4.69, the food court 4.23 -> 4.16, the atrium 4.44 -> 4.37, the supermarket 3.76 -> 3.62; at 22:00 the front 4.15 -> 4.02,
  the car park 4.52 -> 4.39, the galleria 5.03 -> 4.71, the food court 4.47 -> 4.26, the atrium 4.67 -> 4.60. Nothing dearer;
  the small gains are fewer triangles and run to run. (The day views out by the roads were taken while the after run's
  terrain shader was still compiling - roads missing from the ground in the pictures - so their times are not compared.)
- **Not done / open**: (1) the galleria's PIERS: one list of party walls served both sides, so the south side's walls (x -32,
  -20, 20, 32) stood in the middle of the north shops' fronts - before their names and in Voltworks' and Saltline's
  doorways; each side now has its own (`mall_inside.py galleria`, 6 piers fewer, navmesh baked again) - made after the
  last run, NOT seen in the game. (2) The day pictures of the two entrances were taken before the ground's shader had
  compiled (the night ones are right); no third run was allowed. (3) The 17 m pylon's and the totems' pictures are mostly
  charcoal: from 75 m at night the pylon reads as a dark slab with small lit logos - brighter artwork (a lit field behind
  the lockup) would carry further. (4) The far model's two brand quads are not checked from far. (5) No LAN client,
  no AMD PC. (6) Only the light-on-dark artwork is used; the shops' fascias are all charcoal (their own colours stay on the
  window displays) - a coloured fascia would need the picture's panel in that colour (a cell a colour) or alpha in the
  self-lit path.

### Kestrel Court's traffic after the third round: far poles, refuges, open aisles, squared bays (2026-12-10, agent "cross2")

The traffic's side of the third round's data (above). No protocol change, no road builder change (`kBuilderVersion` as it was).

- **Lights** (`places/signals.cpp` `mall_junction`): the far way's head stands on `<j>:far` (the far verge, 1 m past its
  stop line, 20 m before the mouth's middle); the corner pole past the mouth carries a SECOND HEAD of the far way
  (`Rep`: drawn with the approach's light, no bar of its own); the near way's head on the corner upstream. Every head
  faces along its mark's yaw (a mark more than 45 degrees off the lane's way is warned about and the lane's way used).
  The setup logs per head how far past its stop line and how far right of the lane's middle it stands. The far way's
  stop line is laid a metre before its far pole (the pole is ~19 m up the road along the bend; at the east junction a
  line at 20 m had the head 1.4 m before it): now both far heads 1.0 m past their lines; the near ways' heads stand on
  the upstream corner 11.6 m (main) / 14.3 m (east) past theirs (the line stays 20 m out: the right turn in begins 14 m
  before the mouth), the way out's 0.3 m before its painted line.
- **Seen** (2026-12-11, two runs, `VIBE_NPC_FAST` 4 and 6; `build/trshot/cross2_*.png`): the east junction's far head on
  the far verge with the second head on the corner; the bus over the coast road's zebra beside the island, clear of it
  (`cross2_w_2.png`); the main junction's and the gate's refuges; cars in the aisles through the openings. Two walkers
  over the gate's refuge (log), none caught in a picture; no park rung happened in a car park in either run.
- **Keep the box clear at the junctions** (`npc/traffic_centre.h` `TcApproach::keep_clear`, set for the public road's
  two ways at both mall junctions): a way is held at its line - its light green or not - while somebody stands in the
  lane straight on beyond the middle with his tail within a car's length of the box's edge, and its first car can still
  stop (`TrafficCentre::keep_clear`; the server lays the light's bar for it). Held so, its queue does not count as a
  turn held at green (no protected turn is called for it). The way out of the side road has two exits and is not held.
  `VIBE_NO_KEEP_CLEAR=1`: off. Not written to a server level file (a dedicated server's junctions have it off). Test
  `[crossing][traffic_centre]` "keep the box clear".
- **Refuges** (`npc/crossing.h` REFUGES, `crossing.cpp`): a `refuge` crossing is two halves. Half 0 is the one by the
  walk's back kerb (approach 1 drives there), half 1 approach 0's. Each half has its walkers (people within its
  carriageway, the leaves given for it), its waiting (`Wait::side`: the half he asks to step into), its fairness
  (`fair[h]`), its gap acceptance over its own width (`across / 2 - kCxIsle`) and its yield decision for its own
  approach only. Who stands within `kCxIsle` (0.6 m) of the middle is on the island: out of both lanes, counted as
  nobody's walker; an NPC there asks for the far half (`may_step`: off the island), the player there is somebody waiting
  for both. A leave is for one half; a crossing is counted once (from the kerb). `Crossings::walk_half`. Tests
  `[crossing]` "a refuge: ..." (three).
- **The bus stop's island** (`npc::World::set_islands`, `npc_impl.h kIslandPush` 0.3, `kIslandEase` 30 m): the course's
  lanes run 2.2 m from the middle beside the coast road's refuge (the zebra and 5 m either way), eased in over 30 m, and
  nobody's `lat_want` there is less (no passing over the middle at an island). The road builder is untouched - the
  lanes of the NPC traffic and the bus are the traffic's own offset from the centre line (`kLane`), so nothing is baked.
  Only the NPC world's traffic and buses: the lorries and ambulances (`quarry.cpp`, `medic.cpp`) keep their own lines.
- **The car park** (`engine/mall_park.h`): every half aisle is entered through its outer opening - the lanes' curves
  were already where the openings now are (they used to cross the end islands there); between a car's middle and the
  caps' kerbs 1.85 m at the closest. The middle lane's openings are left to the walkers. The visitors' bays keep the
  rule `bay_slot % 5 == 2 && bay_slot < 20` (slots 2, 7, 12, 17: the first 19 m inside a mouth).
- **A car across a bay line** (the tour's): two causes in `npc/commute.cpp`. (1) THE JAM LADDER's park rung parked
  "off the lane" - in a car park that is a row of bays, and the car stood along the aisle over two of them. In a car park
  (a commuters' bay within 30 m) the rung now asks only for a FREE BAY on its own place and heading (`park_bay`, held
  until the car is gone; none free: no park, the ladder's other rungs). (2) At the end of the way into a bay the car is
  squared up on the bay's place - unless something stood there, when it stayed as it came to rest for good: now
  `square_into` tries again every 1 - 2 s while the car stands parked (`square_t`). And where a visitor's car stands is
  the bay's own middle across and `kCarFromAisle` (5.6 m) from the aisle's middle along it, not the file's point.
- **For the model's owner** (not changed here: the mall's data is the other session's): `make_mall.py` writes each bay's
  point 15 cm toward the ISLAND (`y0 + BAY_L / 2 - nose * 0.15`; e.g. the north row's -69.65 against its middle -69.5,
  the aisle at -63.75), not toward the aisle as its comment says - with the file's yaw (looking at the aisle) that is 15 cm
  BACK for a car parked facing the aisle, i.e. its tail toward the island's kerb. The commuters no longer use the point.

### Kestrel Court moved 50 m south and turned to face its new main entrance, a crossroads with the depot's road (2026-12-11, agent "mall4")

The owner: "Move the entire shopping centre 50 m more towards the skyscraper. Make the entrance at the same place as the
roadworks company, other side. Then reorganise it a bit better." **Data and the model, plus the code that held the old
places by name or by number** (listed below); `kBuilderVersion` unchanged (no builder code changed: the roads are data,
part of the bake's inputs), no network protocol change.

**Where.** The tower is at (1768, 4096): 50 m that way from (1350, 1685) is (+8.5, +49.3); taken as (+8.5, +49.5) so
that the plot's middle is exact in floats (the test asks `at` = the rectangle's middle). Origin **(1358.5, 70.5,
1734.5)**, shape `rect 1280.5 1653.5 1436.5 1815.5`. The land there averages 70.7 m (61 - 80: the hollow under the power
line to the west, a knoll in the south-east corner), so the terrace stays at 70.5 (blend 30, north 18, east 20). Checked
against: the power line (x 1250 to its angle tower at (1250, 1780), then diagonally to (1420, 1960)) - the west edge is
30 m from it, the diagonal passes 2 m off the plot's south-west corner (wires overhead, the corner is car park and the
pylon sign moved to the other corner); the ramp interchange/r3 (x 1465 at z 1790 - 1835) 28 m east of the east edge; the
south highway 50 m east; nothing else within 30 m. No adjustment of the 50 m was needed.

**Turned half round.** The building stands along the NORTH edge and looks SOUTH over the car park to the main gate. The
script's frame is unchanged; only the mapping to the game's frame changed (`make_mall.py gp`: game x = X, z = -Y, was x =
-X, z = Y), so every wall, shop, lamp, shelf, seat and the three levels of detail are the same model. Every writer that
spelled the old mapping out (`seat`, `plant`, `pot`, `planter`, `gyaw`, the sidecar's boxes, lamps, roofs, pads, bays,
`mall_inside.py gpt/gdir/node/spot`, the seats in `mall_shops.py`, `mall_roads.py S/Wd/Sdir`) uses the new one.
`place.pkg` `box building -60 -72 60 -8`. `engine/mall_park.h` keeps the car park's numbers as drawn (the old frame) and
says where they lie: `to_plot` / `from_plot` (both axes times `kTurn` = -1) - the commuters' lanes (`npc_world.cpp`), the
bays kept free (`residential.cpp place_bay_reserved`) go through it.

**The roads** (`mall.roads`; chainages kept):

| id | from | leaves at | arrives | width | length, grade |
|---|---|---|---|---|---|
| `mall/main` | `south`, west side | (1472.1, 56.7, 2022.9) - THE SAME POINT as `works_depot/access` (`leave 1491 2025` both): a crossroads | south edge (1418.5, 70.56, 1815.5), heading north | 11 m, mouth 8 | 249 m, 5.6 % on average, steepest 7.3 % |
| `mall/west` | `course`, south side | (1263.0, 68.5, 1535.3) (the old main road's mouth) | west edge (1280.5, 70.56, 1744.4), heading east | 7 m, mouth 6 | 218 m, 0.9 % |

- *The main road's way*: 30 m square off the highway, round a bend of ~25 m to the north, then north 15 - 20 m west of
  the highway's centre line, over the ridge between the depot and the plot (z 1900 - 1940) in the cutting the highway
  makes there, and north-west to the gate. The land west of the highway rises to 77 - 87 m; the lowest way over the
  ridge is beside the highway: there the road lies up to **12 m below the land** (z 1913 - 1928; the highway beside it
  is in an 8 m cut). Elsewhere cuts of 2 - 6 m. Clear of r3 (25 m) and of the power line's angle tower at (1420, 1960)
  (38 m).
- *The second entrance* is the old main road's mouth on the coast road, now 7 m wide, running south between the plot and
  the power line (15 - 19 m from the line; fills of up to 4 m where the land falls toward the hollow) and in at the west
  gate - the old east gate's place in the turned layout, by the road before the front. The old east road off the south
  highway is gone. Junction records: 22 of 32 (as before).
- `vibe_roadbake` run (`home.roadnet` written; `--check`: today's inputs), `[roadbake]` passes, `far_is_plain()` holds.

**The crossroads' furniture and marks** (`mall_roads.py crossroads`, `junction_set`, `junction_poles`; everything at
the junction is in the MID model too - it is 210 m from the plot, beyond the near model's distance):
- the centre's arm (`main`): pavements both sides round the 8 m corners, a zebra with a REFUGE 18 - 21 m from the
  highway's middle, the stop line of the way out behind it, arrows; the splitter island, the entrance sign and the
  gate's zebra before the gate as before; the totem on the north-west corner; direction boards 70 m before the crossroads
  on the highway's verges for both ways; trees.
- the highway's north arm: a zebra with a refuge 15 - 18 m north of the middle, pavements on both verges from the
  corners to it, `mark crossing .. main:north refuge` and two `main:north:walk` heads.
- the depot's arm: a zebra 15 - 18 m from the middle, the stop line, a pavement on its north side to the depot's gate (a
  stub on its south side). Its marks are in **`works_depot/depot.col`, in the depot's frame**: `stopline access`,
  `signal access:out`, `crossing access`, two `access:walk`, `access:corner_near` / `access:corner_far` (no `:far`: the
  centre's arm's corners stand there). `make_mall.py` replaces the `mark` lines there; `tools/works/make_depot.py` keeps
  them when it writes the file again.
- the centre's side in `mall.col`: `stopline main`, `signal main:out`, `crossing main .. refuge`, two `main:walk`,
  **`main:corner_near` / `main:corner_far`** (the corner poles are named by role now - were `corner_west/east`,
  `corner_north/south`), `main:far` (the east verge, 19 m south), and the highway's two stop lines `stopline main:sb` /
  `main:nb` 20 m out (where signals.cpp lays them; for a four-arm controller).
- the west entrance (`west`): the same set as the old east road had (`west`, `west:out`, `west:walk`, `west:corner_near/far`,
  `west:far` on the coast road's far verge), the totem in its mouth's east corner, the portal over it before the gate, a
  board for the coast road's eastbound traffic.
- **The bus stop** stays on the coast road (the buses run there only) with its zebra, refuge, stop lines and lay-bys; its
  pavement now ends at the west entrance. **The way from the stop to the doors is data**: `mark walk <x> <y> <z> 0 bus`
  lines in order (`engine/place_marks.h` kind `walk`): along the pavement, over the west road's zebra at its mouth, down
  its east pavement, over the ring road at the west gate (`park:west`), along the plaza to the doors. `crossings.cpp
  mall_bus_routes` reads them (it read the pavements' boxes and the car park's numbers before). The riders' destination
  is 9 m inside the doors on the north side (`npc_world.cpp`, `kTurn`).

**Reorganised** (the turned layout is the logical one for an entrance from the south: arriving cars meet the car park
first, the doors face them, the loading dock is at the back toward the coast road): the main gate is at the car park's
south-east corner on the ring road, the MARKED WALKWAY (zebras over every aisle) runs from the main road's west pavement
straight to the plaza; the west gate lands by the plaza's west end, where its zebra crosses the ring road; the PYLON
SIGN stands by the main gate in the south-east corner, facing along the south highway (it would have stood under the
power line in the turned south-west corner). The car park's islands, caps, bays (278), lamps, trees and trolley
shelters, the plaza, the building and its inside are the same model. **Bays**: each bay's point now lies 15 cm from the
bay's middle toward the AISLE as the comment always said (it lay toward the island: "cross2"'s finding).

**Code that followed** (the other session's areas - to re-check, below): `npc_world.cpp commute_setup` (roads by the new
ids, each mouth on its own public road, the layout through `to_plot`, lane names `mall-west-*`, `mall-gate-west-*`),
`signals.cpp` (`mall-main` on the south highway with `main:corner_near/far`, `mall-west` on the coast road),
`crossings.cpp` (`west` -> `mall-west`, the bus route from the marks), `residential.cpp` (`from_plot`), `place_marks.h`
(`walk`). Tests: `[pkglevels]` (south and west gates, bays south of the plaza, boxes down to the crossroads), `[npc][mall]`
(the building north of the origin).

**For the other session to re-check** (nothing of this was run in the game here):
- the crossroads runs as a T (`mall_junction("mall-main", "main", B, ...)`): the depot's arm has no head and no phase -
  its marks (`access*` in depot.col) wait for a four-arm controller; the north-arm zebra (`main:north`) is a plain zebra
  inside the signalled box; the highway's stop lines are still laid by code at 20 m (the marks `main:sb/nb` say the same);
  `crossings.cpp` does not read depot.col yet (the depot's zebra is painted but not controlled).
- the commuters: lane joins at both mouths (the main mouth now on the south highway's `sb`/`nb`, the west one on the coast
  road's piece), the gates' connectors after the turn, keep-clear at both junctions, the share of who uses which entrance
  (Shoreside's people now come in by the main road, the coast's by the west one).
- the bus riders' way (new marks), the bus stop's refuge on the course (unchanged).
- `VIBE_LOG_TRAFFIC`/`JAM` at the crossroads: the main road's first 30 m bend and 7 % climb with the depot's lorries
  crossing.

### The crossroads runs as one: four arms, five phases (2026-12-11, agent "mallx"; protocol 54)

The re-check list above, done. **The plan** is one function, `npc/crossing.h cx_plan` (signals.cpp gives it the approaches
in its order: the near way - the side road on its right -, the far way, the side road's way out, the other side road's way
out; a T has three, a crossroads four):

| phase | green | walkers' green |
|---|---|---|
| 0 `kPhMain` | the highway both ways (the turns in give way: the left turn to the oncoming lane, every turn to the zebra) | over the centre's road (`main`) and the depot's (`access`) |
| 1 `kPhTurn` | the far way (northbound) alone: its left turn into the centre | - |
| 2 `kPhSide` | the centre's way out alone | over the highway's north arm (`main:north`; the left turn out onto it gives way) |
| 3 `kPhTurn2` | the near way (southbound) alone: its left turn into the depot | - |
| 4 `kPhSide2` | the depot's way out alone | over the north arm (the right turn out onto it gives way) |

The two side roads never go together (their turns out would cross), nor do the two protected turns. A protected turn is
called as before (its lane stands at green), and for somebody standing IN the middle it is now his own way's turn - the
approach with a turn whose way he faces most (`TcJunction::box_dir`; a T has one such approach, a crossroads two, and the
wrong one gave the oncoming stream he waited for its green alone). The next phase is the one with the longest queue PLUS a
vehicle for every `kAge` (10) s it has waited (`TcJunction::waited`): with five phases a walker's call kept one side road a
car ahead of the other, which never won (found by the ten-minute test). Keep-clear (`VIBE_NO_KEEP_CLEAR`) on the highway's
two ways as before.

**The zebras**: `CrossingDef::walk_phases` / `kCxWalkSide` (phase 0) / `kCxWalkMain` (phases 2 and 4); a walker waiting
for a green he does not have calls his zebra's first phase (`cx_walk_call`). All of a junction's zebras tell the centre
ONCE a step, together (`Crossings::tick` -> `TrafficCentre::ped(j, on, waiting, call)`; before, each zebra overwrote the
others' count - harmless with one zebra a junction). The all-red waits for anybody on any of them. `crossings.cpp` reads
the depot's sidecar too (`depot_arm_marks`: only while `works_depot/access` is a road - VIBE_NO_WORKS_DEPOT: a T again).

**The heads**: the depot's way out on `access:out`; the corner poles `access:corner_near` / `access:corner_far` carry a
second head of whichever highway way they face; walkers' heads on `main:walk`, `main:north:walk` and `access:walk`, each
green with its zebra's phases. A `<mk>:near` mark (a pole on the near way's own verge a metre past its stop line, as
`<mk>:far` for the far way) carries the near way's head when a place has one, its corner pole then a second head; without
it the corner pole carries it (at the crossroads 11.7 m past the line). The highway's stop lines are laid at the marks `main:sb` / `main:nb` (any `stopline
<mk>:*` within 30 m of the middle facing that way; 20 m by code where there is none - the coast road's junction).

**Which entrance**: the planner's, by time, as before - each commuter is sent the quicker way from where he comes. Seen
in the game (two runs, `VIBE_LOG_COMMUTE`): Shoreside's people come in by the main road (the left turn from the
northbound way, its protected turn when it holds the lane) and leave by it; the airfield's come in by the main road TOO -
down the ramp R3 and the south highway - and leave by the west road. The reason is the car park, not the roads: the ring
is one way, and the west gate joins its east leg (layout) a few metres past aisle e3's way in, so from the west gate every
bay but e1 / e2's is most of a lap at 5 m/s away; the ramp and the highway are quicker. A west gate that fed the ring
before e3 needs the place's road to arrive elsewhere (or the ring the other way round) - the owner's call.
**Bays beside the marked walkway** (slot 18 of the layout's west half: slot 17's) are no visitor's any more
(`mall_park::beside_walk`): a car backing out of one waited for a walker on the walkway who waited for it, with the
aisle's queue behind them (run 2: 8 "stuck" lines on aisle w2). The
test `[npc][commute][mall]` holds it on an L of a road with a gate off each leg (each home takes its own leg's gate, though
the other gate's turns are there). Tests: `[crossroads]` (the plan against a conflict model of the arms' order - no two
greens that cross unless the highway's two ways in phase 0 with a left turn giving way, no walkers' green with traffic
driving straight over them; ten minutes with a queue everywhere; both protected turns, also from the middle; the zebras'
calls; keep-clear).

**Files**: `levels/city/places/mall/` (mall.places, mall.roads, place.pkg, mall.col, mall.mesh, mall_in.mesh,
mall_in.2.mesh, mall_far.mesh, mall.nav, mall.shelf, mall.navtiles), `levels/city/places/works_depot/depot.col` (marks
added), `levels/city/world/home.roadnet`. The far model is the script's own `l2` (no `vibe_placepack --far`). Plans (top-down,
made from the road builder and the sidecars, not the game): `build/trshot/mall4_plan_before.png`, `mall4_plan_after.png`,
`mall4_plan_cross.png`, `mall4_plan_gate.png`, `mall4_plan_west.png`.

### Kestrel Court: marks, paint, the west gate (2026-12-11, agent "mall5")

All through `tools/mall/make_mall.py` (+ `mall_roads.py`); no builder code changed (`kBuilderVersion` as it was), no network protocol change.

**Marks** (`mall.col`): `mark signal .. main:near` - the southbound (near) way's own pole on the highway's WEST verge, 9 m from the centre line, a metre past the `main:sb` stop line, its yaw that way's drive there (`junction_poles(.., near=True)`; the mirror of `main:far`; signals.cpp uses it when it is there). The `mark walk .. bus` points INSIDE the plot give their surface: the asphalt (0.06) on the leg's zebra, the plaza (0.20) from there to the doors (`walk_mark(.., y)`; they gave the ground under the paving + 0.12, which lies 40 cm lower: -0.28 / -0.04 .. -0.12).

**The markings are paint** (`levels/city/places/mall/mall.paint`, `paint mall.paint` in place.pkg; section "Painted markings"): 332 lines (312 bay lines, the stop and give-way lines, the walkway's yellow edges, the blue bays' fields as wide blue lines with `order -1`), 5 wheelchair symbols, 28 arrows, 13 zebras, 5 hatched polygons (the walkway's four stretches between the bays, the yellow hatch before the dock; 64 a layer). `make_mall.py`: `mp_rect` (a rectangle on the plot's paving), `mp_on()` (paint is written once, with the near model); `mall_roads.py`: `zebra`, `stop_bar`, `arrow` on a road as the builder made it (`ppt`: a point on its surface in the package's frame). Taken out of the models: 1 286 triangles of the near model (`p.line@110`, `p.line@150`, `p.line_b@150`, the dock's `p.line_y@150`), 426 of the mid model (`l1.line`: the junctions' zebras - paint is drawn by its own range, a zebra's bars to 750 m); the far model had none. The materials `line` and `line_b` are gone from place.pkg. KEPT AS MESH (`line_y`): the studded strips at dropped kerbs and in the refuges' gaps (paving, not paint), the dock doors' yellow edges (on a wall). Every zebra is given the engine's way - yaw the way one WALKS, `length` the road's width, `width` the crossing's along the road - so its bars lie along the traffic as the model's did; THE CROSSING BEFORE THE DOORS was drawn with its bars along the walk (a ladder turned a quarter) and is a proper zebra now. THE AISLES' ARROWS were three rows of single arrows 0.75 m from the bays' ends, pointing ways no lane runs; now one on each of an aisle's two lanes, the way `npc_world.cpp` drives them (the lane nearer the building east, the other west). A package whose manifest names a missing file is refused whole, its roads with it - and the script asks the road builder for those roads: `roads_read` writes an empty paint file first when there is none. Tests `[paint]` (tests/test_paint_places.cpp): every package's file parses and bakes; the centre's has its zebras, arrows, wheelchairs and 5 polygons, and no model of it has a `line` / `line_b` group.

**The west gate moved 11 m north** (the other session's finding, section "The crossroads runs as one": the west gate joined the ring's leg just past the first aisle's way in, so most bays were a lap away and the planner sent everyone by the main road). With a one-way ring and two gates the best a second gate can do is feed the ring half a lap from the first: then every aisle is within ~0.6 of a lap of either gate, the nearer half at once. The main gate feeds the east half's aisles (the layout's `w`), so the west gate must feed the leg BEFORE the west half's first aisle - the one by the plaza (`e3`), whose way in begins where the ring's corner off the front road ends. So the road arrives NORTH of the front road: `mall.roads` `road west` `arrive 1280.5 70.56 1733.4` (was 1744.4; its approach: the table of the junction check below), `GATE_E_Y = 1.1` (plot z -1.1), `engine/mall_park.h kWestGateZ`. Who comes in turns south down the leg with all three aisles ahead; who leaves comes off the front road, 10 m north up the leg's inner side (the leg is two-way between the front road and the gate, 8.5 m of asphalt) and out; the two never cross. The walkers' zebra over the leg (`park:west`, plot z -5.9) lies north of the gate as before - no car drives there - and lands on the plaza's west end, which runs on north to it (`EXT_Y1`; the bed beside the building begins there); one edge tree left the gate's mouth. `vibe_roadbake` run (`home.roadnet` written, `--check`: today's inputs), `vibe_navbake levels/city/places/mall` run.
- *The lanes* (`npc_world.cpp commute_setup`, the least that keeps the game in step with the model - the other session's to judge): `mall-gate-west-in` turns onto the leg at `kWestInJoinZ`, runs down it 1.5 m beside the ring's own line (`kWestInX`) and merges with the ring past aisle e3's mouth; NEW `mall-gate-west-e3`: its own turn into aisle e3's lane in (the ring's turn into e3 begins where the ring's corner ends, so the two cannot share it); `mall-gate-west-out` leaves the front road at x 66 (layout), round the plaza's end, up `kWestOutX` and out. No lane's name or direction changed; the ring, the aisles and the main gate are as they were.
- **For the other session to re-check**: the three lanes above in the game (`VIBE_LOG_COMMUTE`: who takes the west gate now; the joins of `mall-gate-west-in` / `-e3` - `find_join` takes the nearest lane: in the one run that logged the graph, with 0.9 m and the lane's end blended onto the ring, `mall-aisle-e3-in` began on `mall-gate-west-in` INSTEAD of the ring - the main gate's cars had no way into e3; the lane now keeps 1.5 m off and ends on the ring's own line, NOT run again); `mall_bus_routes` over the moved zebra; the `main:near` head. Seen while reading, not changed and not checked in the game: the half aisles' ways in end their curve with the tangent `glm::vec2(-sx, 0)` (`cm_curve(in, G2(sx * 70.3f, zi), ..)`) - a WORLD direction that was right before the layout was turned (`kTurn`); the layout's way there is `kTurn * -sx`. If so every car hooks at an aisle's mouth.

**The two tall rocks below the main gate** were no strays and "no rocks on roads" (`road_clear.h`, f5bdce8d) does not take them: the lanes' rule (`rock_formations.cpp place_lanes`, "the gates first") stands ONE ARCH and ONE GATE OF PILLARS, 9 - 11 m high, beside EVERY road of the network that is long enough, on the most level ground near 36 % and 72 % of its length, beyond the verge on purpose - made for the castle lane. `VIBE_LOG_ROCKS=1` named them: on `mall/main` `gate arch` at (1416.0, 1860.8) and `gate pillars` at (1438.5, 1834.0), either side of the road 20 - 45 m below the gate; on `mall/west` an arch and pillars at (1253 - 1257, 1621 - 1630). Fixed in data: `mall.places` `place mall_approach` - two rectangles along the two roads, `clear rocks 6` (the rule asks the `rocks` layer with each piece's footprint; with a road's whole usable stretch claimed it finds no other place for them). The small roadside piles in those corridors go with them. Every other road of the network still gets its arch and pillars by the same rule (the south highway, the depot's road ..): a rule's matter, not this place's.

**The junction check's three arms** (`vibe_roadbake --junctions --strict`: they were its KNOWN list, `junction_check.cpp known()` - now empty; road and model changed together, the model follows the roads by itself: `mall_roads.py` asks the builder for them):

| arm | was | now (`mall.roads`) | measured |
|---|---|---|---|
| `mall/main` at the crossroads | a 6.3 m bend 25 m from the crossroads, then 15 m beside the highway; width 0.15 m/m, twist 0.020, step 0.11 | `square 7 20` (straight to 20 m from the highway's middle), a right-hand bend of 30 m to the north and on to the north-east, a left-hand bend of 30 m back north by z 1945, then the old line beside the highway | r_min 27.7 (>= 25), straight 14.0 (>= 12), dw 0.10, twist 0.009, step 0.030 |
| `mall/west` at the coast road | bent from the edge on, straight 5.5 m | `square 7 22` | straight 17.5, r_min 40.7 |
| `mall/west` at its gate | a 5.3 m bend 10 m before the gate, straight 3.5 m | 12 m of straight into the gate after a bend of 14 m (the plot-end limit is 12); for it the road swings west to x 1254.5 before the gate | r_min 19.3 (>= 12), straight 8.5 (>= 4; the ruler counts what is within 4 degrees of the gate's way) |

What the main road's new line costs: its bend lies up to 50 m west of the highway, where the slope is higher - A CUT OF UP TO 14 M (land 74.4 m, road 60.2 m at (1425, 1979); the old line had 12 m by the ridge), and it passes 16 m from the power line's angle tower at (1420, 1960) (was 38 m; the tower stands at the cut's top). The west road's swing lies 4.5 m from the power line's wires (overhead; the towers keep 18 m off a road by their own rule) on a fill of 4.5 m. `place mall_approach` (no rocks) covers the new lines; its west rectangles reach the power line only where the road keeps the towers off already (a tower keeps out of what claims the `rocks` layer). NOT SEEN IN THE GAME: both game runs were before this change - the cut, the tower by it and the pavements round the new bends are checked by numbers only (the strict check, `--at` heights).

**The inside is not read from the air** (`place.pkg`: `stream inside .. below 90`; `place_package.h Stream::below`, `pkg_levels::read_distance`, `package_stream.cpp`; tests `[pkglevels]`). The stream was read whenever the eye was within 180 m of the building's box - height over its top counted as distance, so an aircraft 100 - 170 m over the roof read 276 parts / 405 000 triangles and the frame they landed in took 20 - 25 ms. `below <m>`: a stream is read only while the eye is no more than <m> over its box's `top`; higher, its distance counts as at least `read` plus the metres over the limit (never read; one that is in is given back (free - read) m over the limit - no flicker at it). 90 = the `out` of the `shops` detail, the only thing that draws the stream: whoever is near enough to see the inside through the vault's or the lantern's glass (within 75 - 90 m of the box) still has it. A walker, a car and a low pass (under 104 m over the terrace) read it as before. Not run in the game.

## Parts of the world from outside: where the game looks (2026-12-25)

The owner: "we want to load parts of the world from external source. with data files ... analyse that everything is following same
system". The format is the place package below; this is where packages come from (`engine/world_sources.h`, tests `[sources]`), later ones
winning over earlier ones of the same version:

1. `levels/city/places` - the game's own. 2. The cache - what a remote sent before. 3. **`worlds/`** beside the game: a folder dropped in there
is in the world at the next start. 4. **`world_sources.txt`** beside the game: `folder <path>`, `remote <url>`, `without <id>`; a line that
is not understood is named in the log and skipped. 5. `VIBE_PLACE_PACKAGES`, `VIBE_PLACE_REMOTE` (tests; the remote there wins).

What did not follow the one system, and does now:

- **People.** The places with people were a list of ids in `npc_world.cpp`. A package from outside (`place_fetch::from_outside`) now brings
  its own with its `nav` line, added last so that everybody else keeps his number, and they walk by its `navmesh` when it has one.
- **A newer copy of one of the game's places** brought its walls and not its people: `pkg:` paths went to the copy, `levels/city/places/<id>/..`
  paths did not. `res::` now sends both to the copy (`resource.cpp newer_copy`), and the readers of `.nav` files ask it.
- **Doors of a remote's package.** `doors.cpp` opened every record at the start; one that was not fetched yet counted as refused for the
  rest of the run. It is left until it has arrived, and an absent manifest of a remote is asked for again.
- **A package that arrives while the game runs** was missing from `place_package::records()`, which is what doors, map and traffic read.

Still so: roads and people of a package that arrives in the middle of a run come at the next start; one remote at a time; two players must
have the same packages (nothing compares them yet).

## Places as data: the place package format (2026-12-09, agent "pkg")

The owner: "Are all these locations part of our engine streaming core? We should not have hardcoded stuff in our
engine. It should be scalable ... Sections that are lazy loaded depending on coordinates. Overwriting procedural
terrain." **A place is a folder of data**; the engine has one loader for all of them and names none. This section is
the format's specification - what a level designer writes - and the state of the move from hand-written loaders.

### The specification (format 2; `engine/place_package.h` is the reader, tests `[package]` `[pkglevels]`)

A package is a folder `levels/city/places/<id>/` (shipped), `cache:places/<id>/` (fetched) or one named by
`VIBE_PLACE_PACKAGES`. Every file is text, one statement a line, `#` starts a comment, lengths in metres.

| file | what | syntax |
|---|---|---|
| `place.pkg` | the manifest: what the package holds, what is drawn at which distance, its materials | below |
| `<x>.places` | **the ground**: the place's outline, what it asks of the rules round it (`clear rocks 10`), where its model stands (`at`), and the shapes it lays over the procedural terrain (`ground flat / slope / sink`, `woods`); `ground stored blend <m>` + `at <x> stored <z>` for a place that stands on the level's stored heights (the home tile: Step M) | `engine/world_places.h`; home coordinates |
| `<x>.mesh` | models: groups `mesh <set>.<material>[@<metres>] <triangles>` then corners `x y z nx ny nz u v`, from the place's `at` (x east, y up, z south) | `game/level.h load_mesh_groups` |
| `<x>.col` | the sidecar, from the place's `at`: `box x0 y0 z0 x1 y1 z1` (solid), `light x y z` (a lamp at night), `lightin x y z [strength] [spot dx dy dz inner outer]` (a lamp inside, day and night; `spot`: a spot lamp - its axis and the half angles of its cone in degrees, `place_package.h RoomLamp`, since 2026-12-10), `shelter x0 z0 x1 z1 top [clear]` (a roof: no rain or snow under it), `pad x0 z0 x1 z1 h0 h1` (paving cars drive and stand on), `bay x y z yaw toward` (a parking bay; `toward` 0 the far rows .. 1 by the doors), `nograss x0 z0 x1 z1`, `planter` / `pot` / `plant` (`engine/garden.h`), `deck` (a walk: `engine/ground_cover.h`), `zone <set> x0 y0 z0 x1 y1 z1 <m>` (that set's groups are drawn only within <m> of that box). Lines it does not know are skipped (a script may write notes: `building`, `gate`) | |
| `<x>.roads` | its roads into the network: `road <name>`, `width <m>`, `leave <x> <z>` (the main road's point nearest this: a T), `via <x> <z>` .., `arrive <x> <y> <z>` (the gate, at that height), `end <m>` (paving takes over there, that wide) | `engine/place_roads.h`; home coordinates |
| `<x>.nav` | where people sit, stand and walk (kept; a package's people need an NPC site, see "not data yet") | |
| `<x>.traffic` | who drives here and when, the ways round the car park, the walk to the door ("A place's traffic") | |

<a id="a-places-traffic"></a>**A place's traffic** (2026-12-27; `engine/place_traffic.h` holds the format line by line, tests `[placetraffic]`). A car park with a road to it
gets visitors and staff by a file of a dozen lines, no code: `name`, `for` (what people come for), `open`, `stay`, `staff`, the `road` or `line` that
leads here and the one it leaves, one or more `way`s (one-way lanes in plot metres; corners are rounded by the reader), the `walk` to the door, and which
bays (`take`). How to draw the ways, learned with the first six:

- In on the right-hand side and out on the other, so that no two ways cross: the hospital's first drawing had them the wrong way round and cars waited for one another in
  its mouth. Two ways that must meet: one `gives`; of two that both give, the higher rank waits.
- A corner needs a radius of 5 m, a turn right round 10 m of width. A road that arrives at an angle carries that angle on: straighten it with a point some 10 m in.
- An aisle with one end has a way in and a way back (`back <way>`). The way passes a bay at 3.5 to 9.5 m, at a right angle.
- The test drives a car's outline along every way and says what it touches and where. Then `vibe_server --traffic 2.7 <seed> near log` shows whether it flows.

A package from outside may bring one; its roads and its traffic come at the next start. `VIBE_NO_PLACE_TRAFFIC=1` leaves all of them out.

**The manifest**:

```
vibe-place 2                      the format (a newer one is refused: an old build does not guess)
id <word>                         its name: its files are pkg:<id>/<file>; its place in <x>.places has the same id
version <n>                       of two copies of an id the higher stands (a tie: the fetched one)
places <file>   col <file>   roads <file>   nav <file>   traffic <file>
box <name> <x0> <z0> <x1> <z1> [top <y>]
                                  a box on the ground in the place's frame; `plot` is always there (the outline).
                                  `box plot ..` gives it in the manifest: for a place whose outline is a rule in
                                  code (`shape code`: a pit, an airfield), the box its distances count from
stream <name> <file> read <m> free <m> [from <box>] [after <stream>] [below <m>]
                                  a model file: read on a worker within `read` of the box, given back beyond `free`;
                                  `below <m>`: not read from the air - only while the eye is no more than <m> over
                                  the box's `top` (pkg_levels::read_distance; 2026-12-11, the shopping centre's inside)
level <name> [in <m> out <m>] draw <stream>:<set>[,<set>..] .. [cars] [carboxes]
                                  the detail levels, NEAREST FIRST; the last has no distances
detail <name> in <m> out <m> [from <box>] with <level> draw <stream>:<set>..
                                  more on top of a level (a building's dressing), by the distance to its own box
parked take <far> <near> with <stream>
                                  the game's car models on the sidecar's bays (the share taken: far rows .. by the doors)
roomlights <fade0> <fade1> [from <box>] [night [near <m>] | near <m>]
                                  the sidecar's `lightin` lamps while the nearest level is drawn (`night`: only at night, as lanterns within fade1)
material <name> <slot> <r> <g> <b> [tile <m>] [glow <r> <g> <b>] [own <r> <g> <b>] [day] [nolod] [near <m>] [blast] [point <k>] [relief <0..1>] [ssdm <m>] [inside <shade 0..1> <x> <y> <z>]
         [night window <r> <g> <b> | room <r> <g> <b> | lamp <off> <on>]
design <name> model <file> col <file> [rooms <file>] [doors <file>]
plot <design> <mirror 0|1> <colours> <quarter turns> <x> <y> <z> [<number>]
plots read <m> free <m> shell <set> <in> <out> props <set> <in> <out> plain <set> <in> <out> box <set>
      [rooms <in> <out> <read> <free>]
colour <set> <material> <slot> <r> <g> <b>
                                  DESIGNS ON PLOTS (below); a level line says `plots` (each plot at its own level)
                                  or `merged` (all plots as one far model); a material `night windows <group> <strength>`
stream .. joins                   the model's paving is fitted at the road joins it reaches
parked .. within <in> <out>       each parked car is drawn by its own distance
file <path> <bytes> <fnv1a64>     with these the package is SEALED: every file must match, or none of it is used
```

- **Designs on plots** (`engine/place_plots.h`, tests `[plots]`): for a place that is one building many times - a
  street of houses, a row of sheds, a holiday park. A `design` is a model in ITS OWN frame (x to the right seen from
  the front, z toward the front, origin on the front edge) with the sets the `plots` line names - shell, props, plain
  walls, a box - a sidecar in the same frame, perhaps its rooms (a file of their own) and its doors. A `plot` puts one
  somewhere: moved, turned by QUARTER TURNS (never by an angle: a box stays a box, so every collider, roof, pad,
  grass cut, lawn, bed, lamp and planting line of the design's sidecar is carried to the plot exactly, and its `park`
  line becomes a bay on its drive), mirrored or not (the mirror image is made when the design is read: x turned over
  and the triangles' winding with it), in a colour set (`colour`: a tint and a slot per material, per instance).
  A design is on the GPU once - vertices, index levels, ray-tracing structure - and once more mirrored; a plot is a
  kept record per part with its own matrix and colours (kept, not made each frame: a record made again would start
  its cross-fade again). WHAT IS DRAWN OF ONE PLOT goes by the distance to its own box, with slack: shell, props on
  top, rooms within their distance of its roofs, the plain model, the box. A level that says `merged` draws the boxes
  of all plots as ONE model merged by material, colour and lit window tone (made by the reading worker). At night a
  plot lights two or three of the four window groups (`night windows`), which ones and in which tone by its number;
  one plot in six is "away": one lit group, a tenth of the rooms' light through its glass, its room lamps off until
  somebody walks in. What is not drawn is not in the ray-tracing structure.
  Hook: `VIBE_PLACE_PLOT_LOD=<id>:<n>` (every plot at 0 shell + props / 1 plain / 2 box).
- A sidecar also takes `mown x0 z0 x1 z1` (short grass) and `bed x y z  x y z  width` (where a player lies down).

- **Detail levels** are models of the whole place made by its author (the same walls with less on them), not a
  simplifier's guess: a far model of a few hundred triangles read from kilometres away, a plain model, the full
  model, a dressing file. Each `stream` has its own read / free distances, each `level` its own in / out with slack
  (`pkg_levels::pick_level`: a point between `in` and `out` keeps the level it has - no flicker). The reader checks
  that a level's file is read from beyond the level's `in` (it must be in before it is wanted). While a level's file
  is still being read the nearest coarser level that is in stands in for it. Inside every level each group still has
  its own cut-off (`@<metres>` in its name) and the index levels the engine makes on the reading worker.
- **Materials**: `<slot>` is a texture slot of the game (negative: a finish - -1 painted, -2 bare steel, -3 glass,
  -4 chrome, -8 a silvered mirror with a sharp image: a room's flat mirror only); `glow` self-lit all over (a sign, a lamp's lens; dimmed by day unless `day`), `own` a little light of
  its own (a lit room's wall). `night`: what the night does - `window`: a coarse model's glass lights up; `room`: the
  walls gain that light; `lamp`: its glow goes from `off` x to `on` x its own. A name `<set>.<material>` is that
  set's groups only. `nolod`: no coarser index levels (10 cm strips fold away in a simplifier).
- **Parked cars** are instances: one copy of each car model's parts, a matrix and a paint per car; solid from
  start-up (the sidecar), in the vehicle space while their models are in; `carboxes` draws them as two boxes each,
  merged by paint (nine parts for a car park), in a coarser level.
- **A package without `stream` lines** (format 1: `model <file>`, groups `<zone>.<material>`, a zone `d<m>_` fine
  detail) goes into the level's meshes and through the places stream (`state/place_stream.h`), which makes its far
  version itself. (Step 2 below: no longer - every package is streamed by the one loader.)

### In the engine

`vk_engine/places/package_stream.cpp` is the one loader (it was `mall.cpp`): `pkg_stream_init` (from
`place_packages`, at start-up: the sidecars - colliders into the level's list, so a place is solid at any distance:
**collision before the picture**), `pkg_stream_poll` (every frame: each stream's life Out -> Reading (a worker,
`jobs::Background`) -> Building (6 parts a frame within 2 ms) -> In -> given back 12 frames after it left; what is
drawn is kept as a list per package, made again only when something changed), `pkg_stream_parts` (what is drawn is
what is in the ray-tracing structure - **not drawn = not traced**), `pkg_stream_lamps_near`,
`pkg_stream_room_lights`. `engine/highway.cpp build_package_roads` builds every package's `roads` with the network
(a side-mouth junction record where it leaves the main road, an end record at the gate).

**What stays code**: behaviour - a gate that opens, steam, music, lorries, doors - in a file of its own that finds
its place by id (`places::home().find("<id>")`), as `levels/city/code/spotting.cpp` does. The cars' models and paints, the
garden's plants and the texture slots are the game's, named by the data.

Hooks, each taking package ids with commas (or `all`): `VIBE_NO_PLACE=<id>` (the package is not there at all: no
ground shape, no model, no road), `VIBE_LOG_PLACE=<id>` (streaming and every change of what is drawn),
`VIBE_PLACE_LOD=<id>:<n>` (level n whatever the distance), `VIBE_PLACE_NO_DETAIL=<id>`, `VIBE_PLACE_NO_CARS=<id>`.
(They replace `VIBE_NO_MALL`, `VIBE_LOG_MALL`, `VIBE_MALL_LOD`, `VIBE_MALL_NO_INSIDE`, `VIBE_MALL_NO_CARS`.)

### Step 1: the shopping centre is `levels/city/places/mall/`

`mall.cpp`, `engine/mall.h` and `highway.cpp build_mall_road` are gone. What they held is in the package:

| was code | is data |
|---|---|
| `mall.h` origin, plot, building box | `mall.places` (`at`, `shape rect`), `place.pkg` `box building` |
| `mall.h` kNearIn .. kInsideFree, `pick_level` | `place.pkg` `stream` / `level` / `detail` lines; the rule itself is `pkg_levels::pick_level` for any number of levels |
| `kMMats` (68 materials), which glow at night | `place.pkg` `material` lines with `glow` / `own` / `day` / `night` / `nolod` |
| `bay_taken` 0.18 + 0.42 x toward | `parked take 0.18 0.60 with main` |
| room lights' 60 - 90 m | `roomlights 60 90 from building` |
| the plot's no-grass box, the roofs' snow margin | `mall.col` `nograss`, the sixth number of `shelter` |
| `build_mall_road` (kRoadFrom, kRoadVia, the gate) | `mall.roads` |
| the `mall` / `mall_paving` blocks in `home.places` | `mall.places` |

A release ships package folders unchanged (`tools/release/stage.sh` takes `git ls-files assets`: nothing to add
there; **`assets/mall/` is no more, `levels/city/places/mall/` is new**).

**Measured** (RTX 4080, 1280 x 720, `gpu-passes` sum, the median of the last 12 lines, `VIBE_NO_NPC=1`, 13:00 - the
night view 22:00 -, one run each, the mall commit 0a063924 against the package; another agent's runs shared the
machine): the pictures are the same (`build/trshot/pkg_0_base_*.png` / `pkg_1_*.png`: mean difference 2 - 7 of 765
a pixel, the trees' sway and the sky), the log's counts are the same (486 colliders, 36 + 27 lamps, 284 bays with 96
cars, 18 junction records).

| view | loader in code | package |
|---|---|---|
| the car park, looking at the front (1300, 73.5, 1652) | 5.95 | 5.89 |
| inside the concourse (1338, 72.4, 1720) | 6.34 | 6.39 |
| the front at night | 7.67 | 7.54 |
| 300 m north, 40 m up: the mid model | 9.39 | 9.43 |
| 2 km north, 190 m up: the far model | 12.53 | 12.50 |

**Not data yet** (step 1 leaves these): a package's people (`nav`: an NPC site sizes the network's tables -
`npc::kMaxAgents`, protocol); the car models' list and the paints (the game's); a road is built at start-up with the
whole network and takes one or two of the `highway::kJnMax` junction records, and only the kind "leaves the main
road, ends at a gate" exists; the sidecar is read at start-up (it feeds lists - colliders, garden, no-grass boxes -
that are made once).

### Step 2: nothing far away costs at start-up; packages are found by coordinates

- **Every package is streamed now** - also one with plain `model` lines (format 1: the demo pavilion): each model
  becomes a file read within 480 m of the plot and given back beyond 620 m (`place_package.h kModelRead`), one
  level, NO far stand-in (the log says so). `place_packages()` reads no model any more; a package's parts are no
  longer in the level's meshes (`world_.meshes`) and the places stream (`state/place_stream.h`) no longer reads them
  at start-up to make a far version. (So the sentence above about packages without `stream` lines is history.)
- **The far stand-in is made when the package is made**: `vibe_placepack <package folder> [--far <metres>]`
  (`tools/place_pkg/placepack_main.cpp`, a build target) reads what the nearest level draws, dresses it by the
  manifest, runs `far_model::build` (the coarsest level within a thousandth of the distance, no fine detail, no
  glass, nothing under about a pixel, merged by material) and writes `<id>_far.mesh`, groups `far.<material>`; it
  prints the `stream` / `level` lines for the manifest. The plane spotters' terrace: 5 818 of 30 752 triangles in 28
  parts, read from 6 km; its model (5.4 MB of text) only within 620 m. **Rule: after a script has written a
  package's model again, run `vibe_placepack` again.**
- **A sealed package's models are checked by the worker that reads them** (`place_package::verify_file`), not at
  start-up, where only the small files (manifest, places, sidecar, roads) are checked and the models must exist. A
  model that fails its checksum is refused when it is first wanted (logged; the place stays without it).
- **The index** (`engine/place_index.h`; tests `[placeindex]`): each package leaves one record - id, box, the
  farthest any of its files is kept from - listed in every SECTOR of level 12 (`engine/sector.h`: cells of about
  2.4 km, the planet's own grid, the same from every chart) within that reach. The loader asks it for the eye's
  sector when the eye has moved 24 m (one hash look-up, an exact test of that sector's records) and polls only what
  it returned - the ACTIVE SET - every frame; `pkg_stream_parts`, the lamps and the room lights go over the active
  set too. A package that leaves the set is polled as "out of reach" until all it held is given back (a jump by the
  travel menu). In another chart than home's nothing is active (a place's coordinates are home's, as the level's
  own places: the same limit as before; the index itself is by sector and does not care).
- **The level's ground shapes at this scale** (`world_places.cpp`): the packages' place blocks are parsed in ONE
  parse (each used to be probed on top of everything before it); `Registry::fill_gpu` - which sorted every shape of
  the level by distance every frame - takes all of them without a sort while they fit (home's level) and else
  finds the nearest through the registry's grid, rings of cells outward from the camera, only when the camera has
  moved 16 m (the same shapes as the sort gives: a test compares them); the grid's ids are 32 bits (16 bits held
  65 535 shapes).

**Measured** (the same machine and view as above - the mall's car park -; `VIBE_BENCH_PLACES=<n>[,<km>]`: n made-up
packages scattered over 60 x 60 km round home, each an index record, a loader slot and a ground shape, no model;
`VIBE_LOG_PLACE_COST=1` logs the loader's time on the frame thread every 600 frames):

| packages in the level | level file read + ground shapes indexed | index made | loader a frame | within reach | start-up to the first picture | GPU sum |
|---|---|---|---|---|---|---|
| 2 (the mall, the terrace) | 2.7 - 4.5 ms | 0.0 ms | 0.9 - 1.0 us | 2 | 12.37 s | 5.91 ms |
| 102 | 3.8 ms | 0.7 ms | 1.1 us | 3 | 12.34 s | 5.93 |
| 5 002 | 50 ms | 31.5 ms | 3.2 - 3.4 us | 55 | 12.52 s | 5.91 |

A frame costs what is within reach (55 slots polled: 3 microseconds), not what the level holds. Start-up grows by
16 microseconds a package (the level text's parse and the sectors each record is listed in). Before, for these two
packages: `[packages] placed in` 127 ms the first time (the terrace's model read and cooked) and 2 ms from the
mesh cache after, plus its 67 parts' far versions in the places stream's start-up; the whole start-up did not change
measurably (12.37 s both). The terrace seen from 40 m and from 870 m: 6.83 / 9.83 ms against 6.86 / 9.80 before
(`build/trshot/pkg_2_spot_near.png`).

**What step 2 leaves** (honest list):
- A REAL package still costs at start-up: its manifest, its places file and its SIDECAR are read and parsed (the
  bench's made-up packages have no files). The sidecar feeds lists that are made once (the level's colliders
  `world_.aabbs`, whose tail is the vegetation's; the garden's spots; no-grass boxes; roofs) - reading it when the
  package comes within reach needs those to take late entries (a collider set of the packages' own, handed to the
  8 places that take the airfield's; a replant for the garden). For thousands of real packages: that, and ONE
  packed index file (id, version, box, reach, the places text) written by a tool, so that start-up opens one file.
- The shader's list holds 40 shapes: with more near, the farthest are flat on the GPU only (the log warns). Step 4.
- A package's road is built at start-up with the network (two junction records each).
- Places are drawn in home's chart only.

### The packed index and lazy sidecars: the plan (BUILT the same day: "Step F" below)

Asked for after step 2; left as a plan because it does not stay simple. What it takes, in order:
1. **One file, `cache:places.index`**, written by `vibe_placepack --index <places folder>` (and by the game when it
   is missing or older than a `place.pkg`): per package its id, version, folder, box, reach, its places text and its
   collider boxes. Start-up reads that one file; `place_package::active()` becomes a list of these records, and a
   package's manifest is parsed when the index first returns it (`place_index::Index::within`), on a worker.
   Touches: `discover()` (today every manifest is parsed and the small files checked), `highway.cpp
   build_package_roads` (needs each package's roads at start-up: the index must carry the road lines too) and the
   tests of `[package]`.
2. **Colliders from the index, as a set of the packages' own** (`pkg_colliders()`), handed to the consumers that
   take the airfield's set today (`jeep.cpp` car_ground, `medic_world.cpp`, `security_world.cpp` twice,
   `props.cpp`, `roadside_break.cpp`, `air_combat.cpp`, `pilot.cpp`, `game_loop_test.cpp`) and to the static cells
   (`game_loop.cpp`: `full.assign(world_.aabbs...)`). They cannot go into `world_.aabbs` late: its tail is the
   vegetation's and is cut off and written again at every replant (`veg_zones.cpp`).
3. **The other sidecar lines when the package comes within reach**: roofs and pads are read every frame (late
   entries are fine); no-grass boxes are picked up by the grass when their count changes (`grass_trail.cpp`); the
   GARDEN is turned into vegetation instances only at a replant (`veg_zones.cpp`) - a package with planting needs a
   replant of its cell when it arrives; `rocket.cpp` takes the roofs once at start-up for the launch site's rain.
Until then a real package costs its manifest, places file and sidecar at start-up (the mall: 0.5 ms).

### Step 3: the hand-written loaders become packages

**The beach** (`levels/city/places/beach/`, was `assets/beach/`; patch pkg_3_beach). The loader `place_beach` put three
models (60 MB of text) into the level's meshes at start-up. Now: `place.pkg` (85 materials - the table `kBMats` of
`beach.cpp` -, three files in the near level, the far stand-in `beach_far.mesh` made by `vibe_placepack`: 59 950 of
506 444 triangles in 61 parts), the sidecar read by the loader. Two general features came with it: a group
`sway_<material>` is cloth in the wind (the loader paints it; no index levels, not in a far stand-in), and
`lamps code` in a manifest leaves the sidecar's `light` lines to the place's own code.
**Stayed code** (`levels/city/code/beach.cpp`, hooked by the id `beach`): the lamps as small lights of five kinds and the neon
signs (how each kind shines and when the bar closes is behaviour), the two lamps over the counter, the evening's
rig and its moving parts (`party.col`, `party_dyn.mesh`, dressed by the manifest's materials), the music.
**Its ground stayed in `home.places`** (`beach`, `beach_shore`, `beach_stairway`): the sand is tied to Shoreside's
terrace there and the shore's bed is a rule in code - moving the blocks would change the order the shapes are laid in.
`VIBE_NO_BEACH=1` now means no people, no evening, no lamps of its own; the model goes with `VIBE_NO_PLACE=beach`.

**The road works depot and the quarry's works** (`levels/city/places/works_depot/`, `levels/city/places/quarry/`; were
`levels/city/works/depot.*`, `assets/quarry/`; patches pkg_3_depot, pkg_3_quarry). Each had its own streaming loader - a
copy of the same state machine - that read the whole model on a worker AT START-UP to make a far stand-in, and a
collider set of its own handed to eight consumers. Now:

| was code | is data |
|---|---|
| `works_poll` / `quarry_poll` (Out - Reading - Building - In, 900 / 1300 m and 1600 / 2100 m) | `stream` / `level` lines |
| the far stand-in made in the game at every start (the 12 MB model read for it) | `works_depot_far.mesh` (18 223 of 66 511 triangles), `quarry_far.mesh` (25 268 of 71 441), made by `vibe_placepack` |
| `kWMats`, `kQMats`, the floodlight faces' four-fold glow | `material` lines (`q_lamp_w .. glow 3.4 3.3 3.0 night lamp 4 4`) |
| `works_colliders()` / `quarry_colliders()` and their lines in jeep, props, medic, security, roadside_break | the sidecar's `box` lines in the level's colliders, as every package's (so also in the static cells) |
| `works_lamps_near` / `quarry_lamps_near` | the sidecar's `light` lines; the rooms' lamps by `roomlights 110 150 night` (`night` is new: by day they cost 0.3 ms of lighting in the yard for rooms nobody looks into) |
| the depot's slab as a drive pad, its no-grass box (`works_depot.h` half sizes) | `pad` and `nograss` lines of `depot.col` (written by `make_depot.py`) |
| the quarry's box for distances (`kSiteBox`) | `box plot -180 -40 90 90` - new: a manifest may give the plot, for a place whose outline is `shape code` |

**Stayed code**, hooked by the place's id: the repair teams and recovery trucks (`works_world.cpp`; `works_depot.cpp`
is 60 lines now: the teams' bays and gate from the package's sidecar, the asphalt patches), the quarry's lorries,
crusher sound and dust (`quarry.cpp`: `noise` lines of the sidecar; the sound no longer waits for the model, only
for the distance), both roads (the depot's leaves the SOUTH highway and the teams drive it by its line number; the
quarry's haul road is a least-cost search over the land - the roads format knows only "leaves the main road by given
points"), the people (`.nav`: an NPC site, see "not data yet"), the doors (the manifest's `doors <file>` since "Step O"; `doors.cpp kSites` named the file until then), and
the quarry's GROUND (`engine/quarry.h` + `shaders/quarry_region.glsl`: a pit is not a shape the ground blocks have).
`kQMats` stays in `quarry.cpp` for the race track's and the tyre walls' code-built parts (`quarry_dress`); the two
manifests each carry the yards' set (a package is whole in itself).
**Changed on purpose**: `VIBE_NO_WORKS_DEPOT` / `VIBE_NO_QUARRY` no longer take the model away: that is
`VIBE_NO_PLACE=works_depot` / `quarry`. `VIBE_LOG_WORKS` no longer logs the depot's streaming (`VIBE_LOG_PLACE`).

**Shoreside, the residential quarter** (`levels/city/places/shoreside/`, was `assets/residential/`; patch pkg_3_shoreside).
It had the largest loader of all (`places/residential.cpp`, 1 030 lines: its own streaming state machine twice,
instancing, level picking, the far model, the night, parked cars, a collider set handed to three consumers). It is a
package through the general feature **designs on plots** (the specification above): `make_shoreside.py` writes the
whole folder, the manifest included (its table `PKG`).

| was code | is data |
|---|---|
| `resi_poll`'s two state machines (the quarter 3.2 / 3.8 km, the rooms 170 / 260 m) | `stream main`, `plots read 3200 free 3800 .. rooms 28 36 170 260` |
| `resi::pick_level` and its constants (75 / 88, 380 / 430, props 110 / 128, rooms 28 / 36, merged 520 / 470) | the `plots` line, `level near in 470 out 520 .. plots cars`, `level far .. merged` |
| `house <design> ..` lines of `street.col`, `resi::Plot`, `to_site` / `matrix` | `plot` lines; the rule is `plots::to_site` / `matrix` for every package |
| `kRMats` (69 materials), `r_scheme` (four colour sets) | `material` and `colour` lines |
| the lit windows (`win_a..d`, `window_lit`), the walls' night glow, the lamp heads' day / night strength | `night windows <group> 2.2`, `night room ..`, `lamp.lamp .. night lamp 0.5 4` |
| the far model merged in `r_read` | a level's `merged` (the loader's worker makes it the same way) |
| the props cut into 32 m cells with a 110 m distance, in `r_read` | the script writes each cell as a group `p.<material>@110` |
| the house numbers placed from `digits.mesh` by the game | figures in the street's model (`p.number@38`), written by the script; `digits.mesh` is gone |
| `resi_colliders()` and its lines in jeep, props, roadside_break | the sidecars' boxes in the level's colliders, as every package's |
| `resi_lamps_near`, `resi_room_lights` (50 - 75 m, dark where nobody is home) | `light` lines; `roomlights 50 75` and the plots' rule |
| the parked cars' own instancing, 70 / 82 m | `parked take 0.47 0.745 with main within 70 82` - the same instancing as the shopping centre's |
| `road_joins::fit_mesh` on the street | `stream .. joins` |
| the beds, the mown lawns | sidecar lines every package may have (`bed`, `mown`) |
| the doors hung per plot in `doors.cpp` by reading `street.col` | `design .. doors <file>`: `doors.cpp` hangs every package's plots' doors (same names on the wire) |

**Stayed code**, hooked by the id `shoreside`: `places/residential.cpp` (250 lines) - `place_bay_reserved` (the car
park's bays the beach's guests drive into stay free of the quarter's own cars: `npc/beach_cars.h` geometry),
`resi_test_walk` (`VIBE_TEST_RESI_WALK`: the tours are the design sidecars' `walk` lines), and the game's car models
read for every package's parked cars. Its road down from the south highway (`highway.cpp`: it leaves the SOUTH
highway and the beach's guests drive it by its line number), its residents (`shoreside.nav`: an NPC site), the beach
guests' ways (`npc_world.cpp`, constants of `engine/residential.h`), the doors' paints per colour set (`doors.cpp
paint_of`), and its GROUND, which stays in `home.places` (`shoreside`, `shoreside_park`, `shoreside_paving`: the
beach's sand is tied to its terrace; the order key for ground blocks is a later step). `engine/residential.h` keeps
the place's constants and forwards its rules to `place_plots.h`; `[resi]` tests read the package's files.
**Changed on purpose**: which bays have a parked car, of which kind and colour, is now every package's rule
(`pkg_levels::bay_taken` / `bay_car`): the same share (three drives in four, half the car park less the guests'
bays), other individual cars - 18 where there were 20. `VIBE_NO_SHORESIDE` no longer takes the model away (it still
means no road, no residents, no guests' cars): that is `VIBE_NO_PLACE=shoreside`. `VIBE_LOG_SHORESIDE`,
`VIBE_SHORESIDE_LOD`, `VIBE_SHORESIDE_NO_ROOMS`, `VIBE_SHORESIDE_NO_CARS`, `VIBE_RESI_FRAME_LODS` are gone:
`VIBE_LOG_PLACE`, `VIBE_PLACE_LOD` / `VIBE_PLACE_PLOT_LOD`, `VIBE_PLACE_NO_DETAIL`, `VIBE_PLACE_NO_CARS`.
`levels/city/world/home.server.level` (a dump of the game, `VIBE_DUMP_LEVEL`) named the old `.nav` paths of this and
the earlier packages until it was written again the same day ("Step G" below).
**Measured** (RTX 4080, 1280 x 720, `gpu-passes` sum, the median of the last 12 lines, people and traffic ON, 13:00 -
the night view 22:00 -, origin/main 31fa8380 against the package, one run each but the 600 m view twice; another
agent's runs shared the machine). The log's counts are the same: 15 whole houses, 2 plain, props of 17, rooms of 7
standing on the north street; 17 plain at 150 m; the one far model 57 parts, 1 456 triangles at 600 m and 2 km; 107
doors on 17 plots. Pictures: `build/trshot/pkg_3_shoreside_*.png` with `_before` twins - the same but for the parked
cars (above).

| view | loader in code | package |
|---|---|---|
| on the north street, looking east (1900, 50.3, 2682) | 9.07 | 9.15 |
| the same at night | 9.92 | 10.02 |
| 150 m west, 33 m up: seventeen plain houses | 6.40 | 6.40 |
| 600 m west, 100 m up: the one far model | 4.27, 4.25 | 4.51, 4.30 |
| 2 km north, 200 m up | 7.75 | 7.75 |

**Honest list**: (1) between 110 m and 520 m the 75 cells of what stands along the street stay in the package's
drawn list and are cut by their own distance (`@110`) in the renderer, where the old loader left them off the list
(301 parts listed against 226 at 150 m; no cost that shows: 6.40 both). (2) The designs' models are still read from
3.2 km to make the far model on the worker, as before; `vibe_placepack` does not yet write a merged far file for
plots. (3) The colour sets' door paints are still `doors.cpp paint_of`. (4) `VIBE_TEST_RESI_WALK` was not run in the
game after the move (the unit test `[resi][walk]` walks every design against the package's sidecars and passes).


### Step 4: the last hand-written loaders - the power station, the airfield, the station's fine detail (2026-12-09, agent "pkgd")

After this step no place has a streaming state machine of its own: `grep "_poll()"` under `places/` finds the one
loader, and what is not a place (the roads' object fields, the power lines' wires, the shop's goods). Patch pkg_5_c.

**Three general features came with it** (specification above; `place_package.h`):
- a material's **`near <m>`**: its groups are fine detail, drawn only that near; a group of it wider than 256 m is
  cut into 128 m tiles by the reading worker (`package_stream.cpp p_cut_tiles`) - a fence round an airfield, the
  furniture of every room: one group a material spans the whole place, a tile is left out by its own distance. Such
  groups are not in a far stand-in (`vibe_placepack` reads the word too);
- a material's **`blast`**: its triangles stop a falling bomb while its file is in (`engine/blast_solids.h`; taken
  out again when the file is given back), and **`point <k>`**: an obstruction light's glow sprite;
- a glass material's **`inside <shade> <x> <y> <z>`** (2026-12-22): a tinted pane seen from the room behind it. The point,
  in the package's frame, lies in that room. While the eye is on the same side of the pane's wall as the point, the pane is
  drawn with this shade (0 clear, 1 the full privacy tint) instead of the shade its tint gives; from the other side nothing
  changes. It is for the panes of one wall: the part's first triangle gives the plane (`render/glass.cpp`
  `glass_set_inside`, `glass_draw_part`). A material without the word is drawn as before;
- a sidecar's **`zone <set> x0 y0 z0 x1 y1 z1 <m>`**: the groups of that set are drawn - and traced - only within
  that distance of that box, out 15 % beyond. (A `detail` line needs a file of its own and a level under it; a zone
  is a part of a file, any number of them.)
`VulkanEngine::place_colliders(id)` gives a package's own colliders, `place_drawn_near(id)` whether its nearest
level is drawn - for a place's behaviour code.

| was code | is data |
|---|---|
| `power_poll` (Out - Reading - Building - In, 1.5 / 1.9 km), the far model made on the first frame | `levels/city/places/power_station/place.pkg`: `stream far station_far.mesh read 14000 ..` (its author's far model, 2 134 triangles), `stream main .. read 1500 free 1900`, two levels |
| `kPMats` for the station, the floodlights' four-fold glow, `p_lamp_r`'s point lamp | `material` lines (`night lamp 4 4`, `point 0.6`); the table stays in `power_station.cpp` for the LINES' towers only |
| the station's colliders, floodlights, lamps under roofs, roofs in `power_init`; the plot's slab as a pad and a no-grass box from `power_station.h` half sizes | the sidecar (`pad`, `nograss` and a roof's sixth number now written by `make_station.py`), `roomlights 110 150 night` |
| `airfield_poll` (2.6 / 3.3 km), its far stand-in made in the game at every start from the 36 MB model | `levels/city/places/airfield/`: `airfield_far.mesh` (29 239 triangles, `vibe_placepack .. --far 3300`), two files in the near level (`airfield.mesh`, `vehicles.mesh`; `taxi_marks.mesh` until 2026-12-11, now paint) |
| `kAfMats` (116), `af_draw_dist` (which materials are drawn only near) and the 128 m tiles cut in the loader, `af_blast_shell`, the lamps' glow | `material` lines with `near 260 / 320 / 450 / 650`, `blast`, `night lamp 4 4` |
| `airfield_colliders()` and its lines in jeep, props, medic, security (twice), roadside_break, air_combat, pilot, the walk test | the sidecars' `box` and `pad` lines in the level's colliders, as every package's |
| `airfield_lamps_near` (the field's), `airfield_room_lights` (110 - 150 m) | `light` lines, `roomlights 110 150` |
| the field's box for distances (`kFieldBox`) | `box plot -1100 -175 315 200` |
| `stdet_poll`'s model half (170 / 230 m), the zones by distance, `stdet_parts` | `levels/city/places/service_station/`: one level, `stream detail detail.mesh read 170 free 230`, the sidecar's ten `zone` lines |
| the detail's 33 materials out of `rocket.cpp kMats` | `material` lines |

**Stayed code**, hooked by the place's id: the power station's steam, the aviation lights' glow from far, the
gate's booms, where the lines leave (`tower`, `beacon`, `gate`, `line` of its sidecar; `power_station.cpp` is 240
lines, 90 of them the lines' material table), its road (a least-cost way: step E), its people. The airfield's
aircraft - stands (`jet`, `jetlift`), the based patrol, gear, exhaust -, its taxi ways (`levels/city/airfield/taxi.net`,
which with `jetgear.*`, `vehicles.spots` and `tex/` stays in `levels/city/airfield/`: they are the aircraft's and the
game's vehicles', not the place's model), and THE ROAD'S LAST STRETCH to the coast road: a mesh the game lays on
the ground as it is drawn, at the junction's own height - a model file cannot hold it; it is two small parts of
`airfield.cpp`, on the card while the field is within 2.6 km. The station's jukebox and radio (`sound` lines).
The service station's OWN model (`levels/city/gasstation`, 43 MB) is still the level's, read at start-up by
`rocket.cpp place_gasstation` - as the launch site, the pavilion, the officers' houses, the tower, the hospital and
the chapel are: they have no state machine to remove, but they are places named in code and read at start-up
(the next step for "no place in the engine": each a package with a far stand-in; the tower's lifts, the hospital's
ambulances, the pumps and the shop's goods stay behaviour by id).
**Changed on purpose**: `VIBE_NO_AIRFIELD` / `VIBE_NO_POWER` no longer take the model away (`VIBE_NO_PLACE=airfield`
/ `power_station`); `VIBE_AIRFIELD_LOD`, `VIBE_NO_FAR_STANDIN`, `VIBE_POWER_FAR_ONLY`, `VIBE_NO_STATION_DETAIL`,
`VIBE_STATION_DETAIL_ALL` are gone (`VIBE_PLACE_LOD=<id>:<n>`; level 0 forced also shows every zone). The power
station's far model is read within 14 km (it was always there). Near-only parts of the airfield are cut by the
renderer's own distance test (`part_far_cut`, no slack) where the old loader took them off the drawn list with
15 % slack.

**Measured** (RTX 4080, 1280 x 720, `gpu-passes` sum, the median of the last 12 lines, people and traffic ON, 13:00 -
night 22:00 -, origin/main e7f2ccd9 against the packages, one run each; another agent's runs shared the machine).
Pictures `build/trshot/pkg_5_<place>_<view>.png` with `_before` twins: the same but for what moves (grass, trees,
steam, people - mean difference 0.4 - 5 of 765 a pixel; 16 - 18 where the grass in the wind fills the view).

| view | loader in code | package |
|---|---|---|
| power station, at the gate (1765, 32, -3500) | 4.54 | 4.48 |
| the same at night | 5.06 | 4.97 |
| power station from 2.4 km, 190 m up: the far model | 6.16 | 6.22 |
| airfield, on the apron before the hangar (1180, 67.8, -480) | 5.88 | 5.94 |
| the same at night | 6.14 | 6.30 |
| airfield from 350 m, 45 m up | 6.47 | 6.45 |
| airfield from 3.5 km, 330 m up: the far stand-in (two runs each: the runs differ more than the builds) | 8.52, 9.02 | 8.88, 8.68 |
| in the station's diner (1601, 43.5, 535) | 8.11 | 8.07 |
| the same at night | 9.38 | 9.42 |
| the station from 125 m | 7.93 | 7.94 |

Start-up: the nine packages' sidecars and the index in 10.7 ms; the airfield's 36 MB model is no longer read at
start-up for its far stand-in (a worker's second, not the frame thread's).
**Not verified**: a bomb on the hangar's roof in the game (the unit test of `blast_solids` passes; the loader now
feeds it); the jukebox by ear; the Blender scripts were edited for the new folders and sidecar lines but not run.

### Step D: the ground's order key; a package's ground blocks in its own folder (2026-12-09, agent "pkgd")

A ground shape is laid over what the shapes before it made (a paving's sink on its terrace, the beach's sand on the
quarter's bench above it), so their SEQUENCE is part of the level. It was the position of the block in
`home.places` - which is why the beach's, Shoreside's, the depot's, the quarry's, the airfield's and the power
station's blocks had to stay there when their places became packages. Now a place says it: **`order <n>`**
(`engine/world_places.h`; lower first, 0 when not given, the same number: as written - a package's blocks after
the level's own, packages by id). `Registry::parse` sorts the shapes by it (a stable sort), and the shader's lists
(`fill_gpu_grid`: a cell's list, since "Step H") are in the same sequence: what the GPU is given is what the CPU walks.and the shader's list
(`fill_gpu`) is in the same sequence: what the GPU is given is what the CPU walks.

- Every block of home's level with a `ground` or `woods` line has a key, in steps of ten in the sequence it had
  (10 .. 240): a new place takes a number of its own, one that must lie ON another's ground a higher one.
- Moved out of `levels/city/world/home.places` into their packages (`places <file>` in each manifest):
  `levels/city/places/beach/beach.places` (beach, beach_shore, beach_stairway), `shoreside/shoreside.places`
  (shoreside, shoreside_park, shoreside_paving), `works_depot/depot.places`, `quarry/quarry.places` (quarry,
  quarry_ground), `power_station/station.places`, `airfield/airfield.places` (airfield, airfield_terrace,
  airfield_paving). `home.places` keeps the level's own fifteen places (the castle, the station, the launch site,
  the tower and hospital, the substations, the race track).
- **Changed on purpose**: `VIBE_NO_PLACE=<id>` now takes such a package's ground and claims away with it (as it
  always did for the shopping centre's): "the package is not there at all".
- **Tests** (`[places][order]`, `tests/home_level.h`): the three shapes of a terrace, its paving and an overlapping
  bench give the same ground and the same shader list in all six file orders; home's level with its packages read
  in the opposite order gives the same shapes in the same sequence; and THE GROUND ITSELF is pinned: the ground, the
  ground as drawn and the woods at 23 750 points over every shape's box, to the millimetre, as one number taken
  from origin/main e7f2ccd9 before anything moved (2073456741266315749) - it is the same after. The tests that read
  `home.places` (`[places]`, `[beach]`, `[resi]`, `[package]`) read home's level with its packages now
  (`test::home_level_text`).
- **Pictures**: `build/trshot/pkg_5_ground_<beach|depot|airfield|power|quarry|mall>.png`, `_before` twins and
  `_diff` (the difference x 8): a terrace edge of each. What the difference pictures show is the grass and the trees in the wind (mean difference 14 - 38 of 765 where plants fill the view): two runs of ONE build differ as much, so the pictures say "nothing structural moved" and no more - the proof that the ground is the same is the pinned number above.

### Step E: roads by name, every package's road as data (2026-12-09, agent "pkgd")

**Roads by name** (`engine/highway.h road_line(id)`, `road_id(line)`, `road_print(line)`): every road has a stable
id - `course`, `castle_lane`, `south`, `tower`, `hospital` for the level's own, `<package>/<road>` for a
package's (`works_depot/access`, `shoreside/access`, `quarry/haul`, `power_station/access`, `mall/access`). A line's
NUMBER is an accident of the order roads are built in (the shopping centre's and the power station's swapped in
this step: nobody saw it). `depot_road_line()` and its like are kept for their callers and answer from the same
variables. The log lists them: `[highway] road <id> line n, points, metres, print` - the print is the road's
points and metres as one number: the same number, the same road.

**The roads file** (`engine/place_roads.h`, the syntax is there; tests `[pkglevels]` "a roads file") now says:
`mouth <r>` and the block `busstop` (2026-12-10: "Kestrel Court's entrances"), `from course | south` (the road it leaves), `reach`, `square <m> <m> [<m>]` (its first points square off the
parent), `ease`, `chainage` (where its metres start: what stands along a road is placed by its metres, so with a
number of its own a road keeps its furniture when other packages come and go - a road without one still gets
170 000 + 4 000 x its place among those; roads are built in the order of their chainage), `surface dirt`, and a
SEARCHED plan: `search grade`, `water`, `avoid rect | disc`, `bends`, `profile clear / smooth / grade / pin
[again] [level]` - the cheapest way over the land between the points, its surface the land's own held to a grade.

| was code | is data |
|---|---|
| `build_quarry_road` (130 lines: the dynamic programme over 40 m stations, the yard, the castle and its car park to keep out of, the 10 % rule, level over water) | `levels/city/places/quarry/quarry.roads`: `road haul`, `surface dirt`, `search grade 0.06`, `water 1.0 4000`, three `avoid` lines, `profile .. grade 0.10 pin 26 level` |
| `build_power_road` (110 lines, the same programme leg by leg) and `power_station.h kRoadFrom / kRoadVia` | `levels/city/places/power_station/station.roads`: five `via`, `water 2.0 6000`, `water 5.0 300`, `profile .. grade 0.09 pin 30 again` |
| Shoreside's block of `build_south_highway`, `residential.h kRoadFrom / kRoadVia` | `levels/city/places/shoreside/shoreside.roads`: `from south`, `square 7 22 40`, five `via`, `ease 3 9`, `chainage 70000` |
| the depot's block of `build_south_highway`, `works_depot.h kRoadFrom` | `levels/city/places/works_depot/depot.roads`: `from south`, `square 7 20 30`, `chainage 75000` |

One builder makes all of them (`highway.cpp build_data_roads(parent)`: the south highway's right after it, the
course's after that). **The four roads are the same roads**: the game's log before and after has the same print for each - `shoreside/access` 2e9aff4eddb52bf5 (57 points, 210 m), `works_depot/access` a4ff0b8806901830 (19 points, 66 m), `quarry/haul` 5f6d8ec6d8c467e8 (457 points, 1 670 m), `power_station/access` 543dad3fdd1688de (567 points, 2 155 m) - and so have the course, the castle lane, the south highway, the tower's and the hospital's roads and `mall/access` (which is line 13 now and was 12: the power station's road is built before it, by chainage).
**Stayed code**, by the road's id: which hook leaves a road out (`road_off`: `VIBE_NO_QUARRY_ROAD`, `VIBE_NO_POWER`,
`VIBE_NO_SHORESIDE`, `VIBE_NO_WORKS_DEPOT`), and the JUNCTION RECORDS of these four - the haul road's dirt mouth
and the bus stop by it, the three side mouths and the road-end records - which are made by the lines that made them
before from variables the builder sets (the generic records of a package road would be the same for the three
asphalt ones, but their place in the record list would change; a dirt mouth and "a bus stop 75 m along" are not
statements of the format yet). The constants in `residential.h` / `works_depot.h` / `power_station.h` that other
code reads (the gates, the guests' ways) stay; a test keeps the files in step with them (`[pkglevels]`).
**Limits that stay**: every road is built at start-up with the network (two junction records each); a road can
leave `course` or `south` only (any named road would do for the builder; the `south` case reads the highway's own
stations, so a third parent needs its tangent rule looked at).

**The highways themselves as streamed data, per sector - the plan (not built)**:
1. BAKE, DON'T SEARCH: the course, the south highway, the interchange's ramps, the castle lane and the tracks are
   FOUND at every start (dynamic programmes over the land). A tool (`vibe_roadpack`, the game's own builders run
   once) writes each as a file: id, chainage base, width class, points with heights, flyover and ramp flags, its
   bridges' spans, its junction records. Start-up reads lines; the search becomes an author's step.
2. CUT BY SECTOR: each road's line is cut at the borders of the level-12 sectors (2.4 km, `engine/sector.h`) into
   segments, a file a sector (`roads/<sector>.roads`: road id, chainage range, points; one point of overlap).
3. THE SKELETON, WHOLE AND SMALL: one packed file for the level - per road its id, length, the sectors it runs
   through in order, its junctions as (road, chainage) pairs, a height every 32 m. Route planning (traffic, the
   repair teams, a sat-nav) and the far ground rule read only this; it is kilobytes for hundreds of kilometres.
4. THE API BY ID AND CHAINAGE: `nearest`, `line_at`, the furniture, the traffic and the network protocol speak
   (road id, metres) - step E's ids are the first half; line numbers go (`line_points(int)` has 40 callers).
5. STREAMING: `highway::` holds the segments of the sectors within reach (the place index's own rule: a sector's
   records in, a worker reads the file, the frame thread swaps); what leaves is given back.
6. THE GPU'S ROAD FIELD (one road a 4 m texel, baked once for the whole level today) becomes a window round the
   camera, re-baked a sector at a time when one arrives; the junction records (32 in a uniform block) become a
   list a sector, looked up by cell - the same change as the ground shapes' (`wm_stamps` into a storage buffer).
7. THE GROUND RULE: a road cuts its shelf into the land for every thread at any time (far traffic, the server).
   Loaded sectors answer exactly; the others from the skeleton's 32 m heights - so collision is before the
   picture there too, and the server loads the sectors its agents are in.
8. AGENTS: cars in loaded sectors drive the geometry; in the others they move along the skeleton by chainage
   (no steering), and are handed over at the border - this is the agent numbering by sector of "Limits".
9. ORDER OF WORK: (a) bake and load (no behaviour changes; start-up loses the search), (b) ids and chainage
   everywhere, (c) segments and streaming with the CPU side only, (d) the GPU window and junction lists.
10. TO MEASURE FIRST: what the search costs at start-up today, the field's bake time per sector, memory per km;
    RISKS: a junction on a sector border (it belongs to the sector of its node), float precision in far charts
    (segments in sector-local coordinates), and that the interchange's ramps are made relative to two parents.

### Step F: the packed index, lazy sidecars, colliders of their own, a package that arrives (2026-12-09, agent "pkgd")

What "The packed index and lazy sidecars: the plan" above asked for, built:

- **A record a package** (`place_package::Record`, `records()`): id, version, folder, its plot when the manifest
  gives one, its reach, whether it has doors to hang, and the TEXT of its places file and its roads file. Start-up
  works from records alone: the level's registry (`world_places.cpp home()`), the road network
  (`highway.cpp read_road_defs`) and the loader's slots and its index by sector (`pkg_slot_add`).
- **One file for a folder of packages**: `<folder>/places.index`, written by **`vibe_placepack --index <folder>`**
  (a head line; per package a line of numbers and its two texts as they are). A game that finds it reads that one
  file and opens NO package's folder at start-up. A folder without it is scanned as before - home's own nine
  packages are (working copies being authored: no index lies in the tree). `VIBE_PLACE_INDEX=0`: never used.
  **A release ships it** (2026-12-09, agent "shapes"): `tools/release/stage.sh` runs `vibe_placepack --index` over the
  STAGED `levels/city/places` and then `--check`; an index lying in the tree is never copied.
  **A stale index is not used** (`place_package::index_fresh`, format 2; before, only a manifest's VERSION was compared,
  and only when the package was opened - the level's ground and roads had come from the old index by then). At
  start-up the index is held to its folder: the same package folders (none added, none gone), each manifest's bytes
  (a signature in its record), each places and roads file the text the record carries - one to three small files a
  package read as they are, nothing parsed, no model or sidecar opened. Anything else: a line in the log saying what
  differs, and the folders are read one by one as if there were no index (an index of format 1 likewise). So an
  out-of-date index costs start-up time, never a wrong level. Cost: home's 9 packages 2.4 ms; the 5 000 of
  `make_bench.pl` 0.9 s (0.19 ms a package) on top of the 0.12 s below - where reading their folders costs 4.2 s.
  `vibe_placepack --check <folder>` asks the same question from the command line. Tests
  `tests/test_place_index_stale.cpp` (`[packed]`): a places file edited in as many bytes, a road, a manifest, a
  package that came, one that went, the old format.
- **A manifest is opened when it is first wanted** (`place_package::open(id)`, any thread, kept): by the worker
  that reads the package's sidecar, or by the place's own code (`open("airfield")`). `active()` - every package
  opened - is left for nobody in the engine.
- **Sidecars are lazy** (`package_stream.cpp p_side_read` on a worker, `pkg_side_apply` on the frame thread): read
  when the eye first comes within the package's reach. The packages within reach of where the game BEGINS are
  read at start-up as before - they are solid before the first frame and their planting is there for the first
  planting. What arrives late: roofs and pads (read every frame), no-grass and mown boxes (the grass picks them up),
  beds, walks, lamps, zones, bays and their parked cars - and PLANTING, which asks for a replant
  (`veg_replant_request_`: the home vegetation is planted again in the background; a pre-baked form would avoid
  that - not built). Not given back when the eye leaves: a sidecar's lists stay (kilobytes).
- **The packages' colliders are a set of their own** (`pkg_colliders()`, `pkg_colliders_gen()`): not in the
  level's list any more (whose tail is the vegetation's and is written again at every replant - nothing could be
  added late). Asked wherever the level's list is asked for what is solid: the walker's near set (`props.cpp`),
  the cars' obstacles and bays (`jeep.cpp`), getting in and out (`car_entry.cpp`), the medics and the security
  cars, the aircraft (`pilot.cpp`, `air_combat.cpp`), the roadside's breakables, the walk tests; and the physics
  has them as a static group of their own (`PhysicsWorld::kStaticPlaces`), made again when the set changes.
  NOT asked (they read the level's list only): the rock formations' keep-out (a package's `clear rocks` claim does
  that), glass sheets resting on thin boxes (`glass.cpp`), the race track's and tyre walls' own boxes.
- **A package that arrives while the game runs** (`VulkanEngine::pkg_stream_arrive(folder)`; hook
  `VIBE_TEST_PLACE_ARRIVE=<frame>:<folder>`): a record is made and mounted; `places::home_add` parses the whole
  level again with its blocks and SWAPS the registry (`home()` answers with the new one; the old stays alive for a
  thread in mid-query; the hot paths no longer keep a static reference); the boxes of its ground shapes are told
  to the baked ground and the patch terrain's bounds (`regions_box_changed`), the grass (`wv_nf_invalidate`) and
  the woods' cells (`wv_ground_changed`); a slot and an index record are made. Its sidecar and models then come
  as any package's. NOT taken late: its ROADS (the network is built once), its people (`nav`), its doors.

**Measured** (RTX 4080, 1280 x 720, one run each, people and traffic ON, `VIBE_LOG_PLACE_COST=1`; the 5 000 are
REAL packages ON DISK - `tools/place_pkg/make_bench.pl <folder> 5000 60` writes them: a manifest of two levels and
twelve materials, a places file with a ground shape, a sidecar of 40 colliders, lamps, a roof, a pad, two small
models; 129 MB, 25 000 files - given to the game with `VIBE_PLACE_PACKAGES=<folder>`; their packed index is 1.2 MB):

| | home's 9 packages | + 5 000 on disk, packed index | + 5 000 on disk, no index (`VIBE_PLACE_INDEX=0`) |
|---|---|---|---|
| records made and the level's registry parsed and indexed (`[places] .. read and indexed`) | 15 ms | 136 ms (5 034 places) | 4 173 ms |
| manifests read at start-up | 9 | 23 (home's, and the 14 within reach of the level's origin) | 5 009 |
| slots, the loader's index by sector, the first sidecars | 12 ms | 57 ms | 71 ms |
| the "world" stage of start-up (`[boot]`; the other stages - shaders, textures - vary more between runs than this) | +9.0 s | +7.2 s | +12.3 s |
| the loader on the frame thread, a frame (the mall's car park: 9 within reach) | 3 - 6 us | 6 - 8 us | 4 - 7 us |
| GPU sum, the same view | 12.53 ms | 12.22 ms | 11.66 ms |

With the index nothing of a far package is opened: 5 000 packages cost 0.12 s of start-up (the one file read, their
5 000 ground blocks parsed and indexed - 24 us a package) where reading their folders costs 4.2 s; a frame costs
what is within reach. **Among the far packages** (7.6 km west of home, 420 m up; `build/trshot/pkg_5_f_far.png`):
36 sidecars were read when the player was set down there, 37 packages within reach, their far models in 0.5 s, the
loader 6 - 8 us a frame, GPU sum 8.24 ms. **A package that arrives** (`VIBE_TEST_PLACE_ARRIVE=900:<folder>`, the
player 120 m from where it lands; `pkg_5_f_arrive.png`): 1.5 ms on the frame thread for the record, the level's
registry parsed again (35 places) and swapped, its shape's box told; then its sidecar, far and near models came in
within the next frames (0.02 s each) and it was drawn. NOT measured: an arrival into a level of 5 000 (the registry's
re-parse is then the 0.1 s above, on the frame thread as written - it belongs on a worker before that is used).
**Seen and not solved here**: 19.5 km from home the chart is no longer home's, and no place is active there at all
(the existing limit "places are drawn in home's chart only" - a package that far out is indexed and never drawn);
with 5 000 ground shapes the shader's list of 40 holds the nearest only (the log says so: the next step).
**Also fixed on the way**: `Registry::find` and the two-places-of-one-name check walked every place (12 million
comparisons for 5 000): a map and a set.


**What is still between this and a planet filled with data on demand** (the owner asked; the answer is: not yet):
- the shader's ground shapes are a list of 40 walked at every height (`wm_stamps`) - with more places near than
  fit, the farthest are flat on the GPU only. The next step, on purpose not in this round: the shapes in a
  storage buffer, looked up by cell.
- the level's REGISTRY holds every place of the level in memory and is parsed whole at start-up (50 ms for 5 000)
  and again for an arrival: for millions of places it must be by sector too (records of the sectors near, as the
  index's), with the claims' grid and the ground grid made a sector at a time.
- roads: built at start-up, searched, junction records in a uniform block (the plan above).
- places are drawn in home's chart only; coordinates are home's (a package far out on the planet needs its place
  in sector-local coordinates - `engine/sector.h` has the address, nothing uses it for places yet). (2026-12-10: drawn in any chart, kept from its own base - "Step J" below.)
- people and traffic are numbered for the network in fixed tables (`npc::kMaxAgents`), a place's `nav` is read at
  start-up; doors of designs on plots are hung at start-up.
- the level's own places (the service station's model, the launch site, the pavilion, the houses, the tower, the
  hospital, the chapel, the castle) are still code that reads models at start-up. (2026-12-10: all but the chapel and
  the castle are packages - "Step I" below.)

### Step I: the level's own places are packages - start-up reads no model (2026-12-10, agent "planet")

The owner: "Work on planet-scale loading. Ensure that we still have very strong performance." The places that were
still named in code and read WHOLE at start-up (`rocket.cpp`: the service station's model, 43 MB; the launch site's,
59 MB; the pavilion, the officers' houses, the tower, the hospital - each model read, dressed by the `kMats` table and
put into the level's meshes, each sidecar parsed by a loop of its own) are place packages now, streamed by the one
loader like every other:

| package | files (moved, `git mv`) | far stand-in (`vibe_placepack --far`) | near model read / given back | far read from |
|---|---|---|---|---|
| `office` (the pavilion) | `office.mesh`, `office.col` (was `levels/city/office/`) | 12 541 of 37 296 triangles | 480 / 620 m | 6 km |
| `houses` | `houses.mesh`, `houses.col` (was `assets/houses/`) | 7 908 of 10 802 | 480 / 620 m | 6 km |
| `service_station` (the detail's package, now with the model) | `gasstation.mesh` + `.2.mesh`, `gasstation.col` (was `levels/city/gasstation/`) | 40 019 of 297 772 | 700 / 900 m (the detail within 140 - 160 m) | 8 km |
| `hospital` | `hospital.mesh`, `hospital.col` (was `assets/hospital/`) | 76 715 of 125 812 | 800 / 1 000 m | 12 km |
| `tower` | `tower.mesh`, `tower.col` (was `assets/tower/`) | 137 194 of 150 948 (its glass rooms do not simplify) | 1 200 / 1 500 m | 20 km |
| `launch_site` | `site.mesh` + `.2.mesh`, `site.col` (was `assets/rocket/`) | 16 273 of 341 451 | 900 / 1 100 m | 15 km |

Each manifest's `material` lines are the rows of `rocket.cpp kMats` its model uses (the table stays in code for what is
still built there: the rocket, the control house, the car park, the signals). The places and their ground stay in
`levels/city/world/home.places` (the package finds its place by its id; `launch_site` got an `at`).

**What was code and is data now** (the sidecars, written by the Blender scripts - their output paths and these lines
changed with them, the scripts were NOT run):
- the code-written colliders of the launch site (apron, the mount's legs, the table's ring, the tower, the mast posts)
  -> `box` lines of `site.col` (`pad_kit.py write_site_col` writes them);
- the pavilion's hand-coded roof and grass cut -> `shelter` / `nograss` in `office.col`;
- each place's snow margin under its roofs (14 m the station, 6 the tower and hospital, 3 the villas) -> the sixth
  number of `shelter`;
- the ROOM LAMPS lit by day too (the pavilion's every lamp, the station's rooms west of x -8 under 3.2 m, the tower's
  lobby, the hospital's `lightin`) - two lists of their own in the engine (`office_lights_`, `station_lights_`) and
  a rule by position each - -> `lightin x y z 1.6` and a new manifest word: **`roomlights <f0> <f1> day`** = room
  lights by day only; at NIGHT they are lamps in rooms with the indoor lamps' low strength (`pkg_stream_lamps_near`'s
  `in_rooms`, `descriptors.cpp kIndoorLamp`) - what the two lists did. 1.6 x the room light's 2.1 = the 3.4 they had.

**Three general features came with it** (every package has them now):
- **breakable glass in packages** (`render/glass.cpp`): a glass group (material -3) of a file the nearest level draws
  is prepared on the worker that reads the file (`glass_prep_package`: its sheets, the bars the file's other triangles
  lay over them, its panes - what `glass_adopt` does for a level part), taken when the file is in
  (`glass_adopt_package`) and forgotten when it is given back (`glass_forget_package`: damage goes with it, the
  sheets' boxes are put back). The sheets' colliders are the packages' own (`pkg_glass_collider`: a looked-at sheet's
  box is kept out of the physics' group - bolts fly through glass -, a burst one's is moved away);
- **lit windows, signs and glazing** (`light_static_from_mesh`: the tower's and hospital's rooms, the station's neon,
  the pavilion's glass) are registered from the files of the nearest level as they come in (once each, as before);
- **a package lamp under a roof is a canopy lamp** (`descriptors.cpp lamp_power`): lamps not of the level's list were
  all given a street lamp's strength (16) - the station's canopy lamps as package lamps would have burnt the
  forecourt white. The shopping centre's lamps under its five roofs get the canopy's strength now too.

**Stayed code** (behaviour by id): `office_pos_` / `station_pos_` from the registry; the hospital's medics' ways
(`bay`/`out`/`in`/`stop`/`apron`/`door` lines of its sidecar - read at start-up through `pkg:hospital/hospital.col`, a
few hundred bytes, so that the ambulances have them from the first frame); the launch site's rocket, control house,
button and pad lights (`levels/city/places/launch_site/site.lights`); the doors (`doors.cpp kSites` named the `.doors` files until "Step O", 2026-12-13 - the manifests name them now -, which
stay in the old folders with the `.nav`, `.shelf` and textures). `VIBE_NO_TOWER` is gone (`VIBE_NO_PLACE=tower`);
`VIBE_NO_HOSPITAL=1` still means no road and no ambulances, the model is `VIBE_NO_PLACE=hospital`.
(2026-12-10, later: the chapel is a package, and the castle's blockers are listed - "Step M" below.)
**NOT a package yet: the chapel** (`game::append_church`): its pad is cut into the home tile's SOURCE heights at
start-up, its stones have relief (the package format has no `relief`), its graves are laid on that height map - it is
home tile content (2 km round the castle), and the castle with it.

**What changes on screen**: the cluster hierarchy of the level's meshes (`cluster_lod.h`) no longer takes these
models; they have the package path's index levels and far stand-ins (as every other package). Within the near
distances nothing should differ; beyond them the far stand-in is drawn (the tower's barely simpler: its glass rooms).
The glass of a package can be shot only while its near model is in (within 480 - 1 200 m), as the level's within its
levels.

**Measured** (RTX 4080, a hidden 1 280 x 720 test window, the owner's settings with 14:00 and clear weather pinned,
`VIBE_NO_NPC=1`, ONE run a build - `VIBE_TEST_VIEWS`, 1 500 frames a view, the `gpu-passes` sum and the `[cpu]` frame at
each view's end; before = origin/main bfa54c63, after = this round's build, which also had 420 made-up packages far
away loaded, see Step J; pictures `build/trshot/planet_before_<n>.png` / `planet_after_<n>.png`):

| view | GPU sum before -> after | CPU frame before -> after | packages within reach, the loader a frame |
|---|---|---|---|
| the service station from 125 m north (1616, 44, 420) | 8.71 -> 8.86 ms | 10.19 -> 10.53 ms | 9 -> 14, 3 -> 5 us |
| the launch site from 170 m (1500, 38, 1000) | 8.12 -> 8.12 | 10.87 -> 9.26 | 8 -> 14, 5 -> 5 us |
| the tower from 380 m, the hospital before it (1768, 120, 3720) | 8.76 -> 8.92 | 10.44 -> 10.36 | 8 -> 14, 6 -> 9 us |
| 2.3 km north of the tower, 300 m up: far stand-ins (1650, 300, 1800) | 7.57 -> 7.70 | 9.85 -> 9.84 | 9 -> 15, 7 -> 9 us |

The same within the runs' noise (+0.0 to +0.16 ms GPU). START-UP: the `[boot] world` stage 32.3 s -> 25.3 s and the first
picture at 52.6 -> 43.4 s (one run each, other agents' builds on the machine: the stages swing by seconds between runs;
what is certain is that the five models - 1.7 s of reading and dressing on the frame thread in the log before, and their
share of the level's GPU parts made at start - are no longer read at start-up). **The price, seen**: at the FIRST start
after this change the files are cooked (`mesh_pack`) on the reading worker while everything else streams in - the
station's near model came 6.3 s after it was asked for, the tower's far stand-in 16 s (the tower was missing from the
horizon in the first view's picture, `planet_after_0.png`, there in `planet_before_0.png`); a later start reads the
cooked copies. Colliders were there from the first frame (the sidecars). **Not looked into**: the diner's interior
reads darker through its glass from 125 m in `planet_after_0` than in `planet_before_0` (the package glass in the glass
pass, or the room lights' distances); the glass not shot at in the game (the unit tests of the pane finder are the
level path's); the lamps at night not looked at.


### Step J: places in any chart (2026-12-10, agent "planet")

Until now a place package was drawn in home's chart only: 12 km from home (19.5 from the airfield) the engine leaves
home's chart for a near chart round the player (globe.h "Small coordinates"), and every package was then "out of
reach" - a place 50 or 200 km out was indexed and never drawn. Now **a package is carried into whatever chart the
engine is in** (`engine/place_frame.h`, tests `[placeframe]`):

- **Its frame**: its base (`at`, home coordinates - an address of the whole planet) is carried over the planet in doubles
  (`globe::to_planet` / `to_chart`), and its axes are turned from home's at that point into the chart's there
  (`frame_at`). `PackageStreamState::Pkg::X` (model -> chart) and `Xi`, made again when `globe::chart_serial()` changes.
  In home's chart X is the translation by the base - exactly what a package was before.
- **Its model is kept from its base**: the reading worker takes the base off every corner (after the road joins, the
  128 m tiles and the glass were worked out where the model stands), and each part is placed by its transform
  (`CastleMeshGpu::xf` = X; the plots' copies X x their plot's matrix; the parked cars X x their bay's). So its numbers
  are small wherever on the planet it stands - a float holds a corner 200 km out to the millimetre, not to 1.5 cm.
  A chart change places every part again (a matrix each, `PackageStreamState::frame`): nothing is read or rebuilt.
- **Everything else of a package stays in its own terms** (home coordinates near its base: its boxes, plots, zones,
  bays, lamps): the eye is carried INTO them once a package a frame (`Pkg::to_home`), and what goes out - its lamps,
  its room lights - is carried back (`to_chart`). Its colliders: in home's chart the set itself; in another the set's
  copy, each box carried by its package's frame (`pkg_colliders`, made when the chart or the set changed; the physics'
  group with it: `pkg_colliders_gen` counts chart changes too).
- **The active set is asked in every chart**: the index was by sector already (`place_index.h`); the "home's chart
  only" gates are gone from the loader, its parts, lamps, room lights and `place_drawn_near`.

(2026-12-10, later: all of the following is carried now - "Step L" below.)
**What does not follow a package outside home's chart yet** (the lists they feed are home's, used in home's chart only):
its roofs (rain and snow), drive pads, no-grass and mown boxes, garden, beds and walks; its breakable glass (drawn as
plain glass there - the panes are worked out in home coordinates); its static lit windows (`light_static_from_mesh`);
its ground shapes far out (Step H's windows are home coordinates round the camera). And `place_colliders(id)` (a
place's own code) answers in home's chart only. Each is a list to carry the same way when a far place needs it.

Test hooks: `VIBE_TEST_VIEWS` takes a view `H<x>,<y>,<z>,<yaw>,<pitch>` in HOME coordinates anywhere on the planet -
the camera is carried there as a travel jump: home's chart, then a near chart round the spot (`[test] view <n>: home
(x, z) is (..) in the chart`). `tools/place_pkg/make_bench.pl <out> <n> <km> <ring from km> [<height>]`: the packages on
a ring round home (50 to 200 km: `make_bench.pl out 400 200 50 900`).

**Measured** (the same run as Step I's "after"; `VIBE_PLACE_PACKAGES` = 400 made-up packages on a ring 50 - 200 km
from home, `make_bench.pl out 400 200 50 900`): the camera carried 166 km out (home (-155 279, 58 140) became
(-1 679, 13 340) of a near chart), `bench_00002` 220 m away read and drawn there in 0.01 s - far level, then near
(`planet_after_4.png`: the box over the land) -, then 50 km out the same for `bench_00030`, each given back when the
camera left. GPU sum there 4.2 / 3.5 ms (open land); the loader 1 - 2 us a frame (1 - 2 packages within reach of 435).
Start-up with the 420 extra packages: the level's registry 357 ms (456 places; the index's freshness check is most
of it). Test-script flaw of that run: its last view was written in chart numbers, not `H`, so it was taken in the far
chart - its numbers are not a view of home.


### Step K: an arrival is prepared on a worker (2026-12-10, agent "planet")

`pkg_stream_arrive(folder)` queued the work on the frame thread: the folder's files read (`add_folder`) and the whole
level parsed again with the new blocks (`places::home_add`) - 0.1 s in a level of 5 000 places. Now the slow half runs
on a worker (`places::home_prepare`: parses, swaps nothing) and the frame thread only puts it in place
(`places::home_commit`, `pkg_arrive_poll`: the registry swapped, the ground's boxes told, the slot made). Arrivals queue
and are prepared one at a time (each is parsed on top of the one before; a prepared one whose level changed meanwhile
is refused by `home_commit` - a test `[arrive]`). The log line says both times.

**Still NOT taken late** (on purpose, with the reason): its ROADS - the network is built once at start-up and its road
field, junction records and furniture are baked for the whole level (the way out is the streamed highways of the plan
in step E: a package's road would then be one more road of its sectors); its PEOPLE (`nav`) - the NPC world is
populated once and its agents are numbered for the network (`npc::kMaxAgents`, the protocol: another session's subject,
and the plan in "Limits that block a much larger world"); the DOORS of its designs - hung at start-up and named on the
wire (`doors.cpp`): a door hung late needs a name every machine agrees on (its package id and number), a protocol
change.

**Measured** (RTX 4080, one run: the 5 000 made-up packages of `make_bench.pl out 5000 60` with their packed index, the
demo pavilion arriving at frame 900 - `VIBE_TEST_PLACE_ARRIVE`): **117 ms on a worker** (its folder read, the level of
5 038 places parsed again), **0.98 ms on the frame thread** (the registry swapped, three ground boxes told, the slot);
its model in 0.03 s after (106 m away) and given back when the camera left. The loader a frame at the pavilion: 23 us
with 41 packages within reach of 5 016.


### Step L: a far package carries the rest of its sidecar (2026-12-10, agent "planet2")

Step J drew a package's model, lamps and colliders in any chart; "what does not follow a package outside home's chart
yet" was the rest of its sidecar and its ground. Now all of it goes through the package's frame (`engine/place_frame.h`):

- **Roofs, paved pads, grass cuts, lawns, beds, walks: the engine's lists are the CHART's** (`package_stream.cpp
  pkg_lists_sync`). `shelters_`, `drive_pads_`, `home_grass_cuts_`, `home_grass_mown_`, the beds (`player/sleep.cpp`)
  and the walks (`engine/ground_cover.h`) were home coordinates, read by some twenty callers - most of them without
  asking which chart they were in, so home's launch pad stood, as numbers, in every near chart too. Rather than a second
  set of lists and a second loop in every caller: whenever the chart changes (`globe_enter`) or a sidecar comes, the
  loader takes ITS block out of each list and writes it again - every package whose sidecar is in, each rectangle carried
  by its package's frame (`place_frame::rect_to_chart`: the box round the four carried corners; a chart's axes are turned
  against home's by under a degree 100 km out) - and home's own entries (what code laid: the launch pad, the airfield's
  aprons) are set aside while the engine is in another chart and put back in home's. In home's chart the numbers are
  the sidecar's own, as before; in another chart only the packages within 24 km of the eye are listed. The callers are
  unchanged, except that the three that keep something MADE from the lists ask `pkg_lists_gen()` (the physics' ramp
  triangles in `world.cpp`, the car's ground patch in `jeep.cpp`, the soil's paving in `grass_trail.cpp` - they compared
  list sizes), and the "home's chart only" gates are gone from `shelters_near` and the grass bake (`veg_stream.cpp`).
  The walks of a far package are in a registry of their own, `cover::carried()`, written again with the chart.
  **Limit**: a sloping pad keeps its slope along the chart's x (right while the axes are turned by a degree, not on the
  far side of the planet); a bed somebody lies in keeps the list as it is until he is up.
- **Planting**: a package within `globe::kHomeNear` (12 km) of home is planted with home's vegetation, as before. FURTHER
  OUT its planters, pots and plants stand in the streamed woods' cells (`veg_stream.cpp wv_plants_set` /
  `generate_cell`): filed by 128 m cell in home coordinates as the trees are, so they stand in every chart, and drawn
  by the same path (culling, levels of detail, ray tracing). They are live with their cell's bushes - within 260 m.
- **Breakable glass in any chart** (`render/glass.cpp`): a package's glass is found by the reading worker in the MODEL's
  own terms and kept so - sheets, panes, the panes' mesh - and carried into the chart by its part's transform
  (`GlassState::in_chart`; the pane mesh is drawn with `gpu->xf`, a damaged pane's corner and edges are the carried
  sheet's - `glass_pane.vert` builds the position from them). A shot, a blast, the walker's pane boxes and the pieces all
  work where the sheet is in the chart; its collider stays the packages' own (`pkg_colliders_own`, home coordinates).
  The pieces in the air and on the floor are chart coordinates: a change of chart clears them. Home's own glass (the
  level's meshes) is home's chart's, as before.
- **The model is never moved to where it stands** (a fix found on the way): the reading worker added the base to every
  corner (for the road joins, the tiles and the glass) and took it off again - a float 200 km out holds 1.6 cm, so the
  round trip snapped every corner of a far model to a 1.6 cm grid. Now the model stays counted from its base from the
  file to the GPU; only a `joins` stream is moved to home coordinates for the fit and back (roads are near home).
- **Lit windows, signs and glazing at night** (`render/lights.cpp light_static_from_mesh`): a package's lights are kept
  in its model's terms with its slot and carried by `VulkanEngine::pkg_frame` each night frame, in any chart, while the
  package is within reach; home's own stay home coordinates, home's chart only.
- **Its ground shapes in any chart** (`world_places.h GpuGround`, `place_frame::ground_frame`, `ground_shapes.cpp`,
  `world_map.glsl`): the two windows of cells are round the camera wherever on the planet it is. Until now a height
  outside home's chart asked the shapes only within 130 km of home (the ring), through home coordinates formed in a
  float (1.6 cm steps 200 km out - a blend's slope then steps too, and the normal with it); beyond the ring a place had
  no terrace at all. Now the block has an ORIGIN OF ITS OWN - whole coarse cells (512 m) near the camera's home
  coordinates, so taking it off a float is exact and a cell's number from it is its home number less the origin's -
  and everything in it is counted from there: the cells, each record's box, line and outlines. A height asks with a
  LOCAL point: at home (origin 0, identity) the block and the shader's answer are what they were; in another chart
  `wm_gs_chart(wp)` takes the chart point to the windows' coordinates through two rows in the block's head
  (`(h0 - origin) + J (p - wp0)`, J and h0 taken at the camera when the windows are made - the mapping `globe::Ring`
  takes at a chart's anchor, here for any chart). `rm_world_h` asks `wm_stamps_l(h, wm_gs_chart(wp))` in every chart
  that is not home's; the CPU (`terrain.cpp world_ground_height_impl`) asks the registry at the point's exact home
  coordinates, in every chart. The woods' mask (`wm_level_woods`) is in the far formula too (`wm_forest_globe`,
  `terrain.cpp forest_globe`). The windows are made again when the chart changes.
  **Limit**: the registry itself holds shapes as floats in home coordinates (an outline 200 km out is given to 1.6 cm,
  5 000 km out to half a metre) - a planet of places needs it by sector (the plan in "What is still between this and
  a planet").
- `place_colliders(id)` (a place's own code) still answers in home's chart only; doors are hung in home's chart only
  (`doors.cpp wdoor_tick`).

**Tests** (`[placeframe]`): the ground of a terrace, a ramp and a pit 50, 120 and 200 km out through the cells of the
chart round them - the shader's walk at a chart point against the registry at that point's exact home coordinates, 1 395
points a place, within 3 cm (the linear frame; the numbers in the block all under 70 km) - and at home the block
unchanged (origin 0, the same ground); a pad's rectangle carried into the chart 50 - 200 km out holds every point of it
within 5 cm and grows by under a metre; `[cells]` as before (the home block is the same bytes but for the identity
rows in its head). `tools/place_pkg/make_far_demo.pl <folder> <x> <y> <z>` writes a package with everything a sidecar
can hold (a glass front, a roof, a pad and a ramp, a grass cut, a lawn, a bed, planters, a walk, lamps, a terrace).

**Measured** (RTX 4080, a hidden 1 280 x 720 test window, `VIBE_NO_NPC=1`, 14:00, ONE run a build with other agents'
builds and runs on the machine; before = origin/main 6adf44ea, after = this round; both with the 5 000 packages of
`make_bench.pl out 5000 60` and their packed index; 2 000 frames a view, the marks at each view's end):

| | before | after |
|---|---|---|
| the level's registry read and indexed (5 036 / 5 037 places; the index's freshness check is most of it) | 4 714 ms | 3 283 ms |
| slots, the first sidecars | 102.5 ms | 84.3 ms |
| the `[boot] world` stage / first frame | +29.9 s / 49.9 s | +16.9 s / 34.1 s (the stages swing by many seconds between runs) |
| the loader a frame at the service station (15 / 16 within reach), eleven readings | 5.4 - 11.2 us | 5.8 - 9.1 us |
| ... 7.6 km west among the bench packages (41 / 43) | 17.8 - 21.8 us | 10.5 - 15.7 us |
| `terrain_hit` / GPU sum: the service station (four readings) | 1.13 - 1.15 / 8.86 - 8.95 ms | 1.15 - 1.17 / 8.93 - 9.20 |
| ... among the bench packages | 0.61 / 6.29 | 0.64 / 6.43 |
| ... 300 m up, 2.3 km north of the tower | 3.27 / 7.39 | 3.73 / 7.87 |
| ... the chapel from 22 m | 1.19 / 13.14 | 1.26 / 14.05 |

The loader and start-up are not worse. THE MARCH WAS: +0.02 ms on the ground, **+0.46 ms from the air** - at home every
height took its point through `wm_gs_chart` (two rows read from the buffer, two dot products) although the frame is the
identity there. Fixed AFTER these runs, and again at the rebase onto 2094c6f9: home's branch of `rm_world_h` is main's own code (with
the hit pass's way out far from every road, `highway::far_is_plain`), the point given as it is; only another chart's
branch goes through `wm_gs_chart`. One run after that (`planet2_r.log`, the same air view, the machine busy with other
agents and the changed shaders compiling for 512 s of it): `terrain_hit` 3.27 - 3.39 ms. **There is no run of main at
that view in the same session, so whether this equals main's is NOT established** - an A/B of `terrain_hit` at one
view, main against this, is still to do.
**The far package, seen** (`make_far_demo.pl` at home (150 000, 420, 20 000); the camera carried there, a near chart 151 km
out; `build/trshot/planet2_far_0.png` / `_1.png`): its sidecar read on arrival (16 colliders, a roof, 2 pads, 4 garden
lines, a walk, a no-grass box), the hall drawn with its stone relief, its glass taken (8 panes, 4 colliders) and a pane
BURST by the test shot - 180 pieces that came to rest on the slab at 420.0 m, in the chart's coordinates; the ground
shapes' windows made there (2 shapes, 130 us); the loader 1.5 - 2.9 us a frame. **A badly chosen test site**: the land
there is sea bed (-47 m), so the terrace is a 467 m step - the picture does not show whether the drawn ground follows
the shape as the unit test says it must. NOT seen in the picture: the planters' plants (wv_plants_set), the lawn. NOT
looked at: night (lamps, lit glazing), rain under the roof, a car on the pad, the bed.

### Step M: the chapel is a package; what the format gained; why the castle is not one (2026-12-10, agent "planet2")

**The chapel** (`game::append_church`: its model read at start-up into the level's meshes, its materials a table in
code, its colliders typed in, its pad a block of `world.cpp` with its numbers) is `levels/city/places/chapel/`: `place.pkg`,
`church.mesh` (moved from `levels/city/church/`), `chapel_far.mesh` (`vibe_placepack levels/city/places/chapel --far 420`),
`chapel.col` (the fourteen colliders), `chapel.places`. Two things the format lacked, added as general features:

- **`relief <0..1>` and `ssdm <metres>` on a `material` line** (`place_package.h Material`): how deep the surface's
  height texture is taken - the parallax relief and, for the wall textures with a height picture, the screen-space
  displacement that stands the stones out (`castle_mesh.cpp make_mesh_part` derives it from the relief, or takes
  `ssdm` outright). Every package's surfaces were flat (`relief` forced to 0). The chapel's walls say `relief 0.75`,
  its steps 0.10, its flags 0.30, the rest 1 (what the level's meshes had by default).
- **A place on the level's STORED heights** (`world_places.h`): `ground stored blend <m>` is a note, not a shape -
  nothing is laid over the formula; the place's outline is levelled IN the stored heights when they are made
  (`world.cpp`: for every place with the note, the home tile's height map gets the pad at the mean height under the
  outline's middle, eased back over the blend - the rule of `ground flat`, the chapel's own block made general) - and
  `at <x> stored <z>`: the model stands on that ground (`Place::at_stored`; the loader reads the height when it makes
  the slot). A package that says so RELIES on the tile's heights: it is home-tile content.

Behaviour stays code by the place's id (`church_pos_` / `church_placed_`, from the pad and the package's record): the
graveyard (laid stone by stone on the height map), the candles' light and the lantern, the lawn kept off its floor, its
door (`levels/city/places/chapel/chapel.doors`), the vegetation's keep-outs. `game::append_church` stays for the SITES' chapels
(`sites.cpp`), reading the model from the package's folder. **What changes on screen**: beyond 340 - 420 m the chapel
is its far stand-in (it was in the level's cluster hierarchy); its glass group is drawn as before (it is not material
-3). `VIBE_NO_PLACE=chapel`: no chapel, no pad.

**The castle is NOT a package, and should not be forced into one.** What blocks:
- it is not a model: `game::make_arena()` BUILDS it in code as the level itself - `world_.brushes` (boxes), with the
  round towers, roofs and arch as mesh parts beside them. There is no file to move;
- its walls are drawn by the brush path, not the mesh path: per-brush box relief with exposed-face masks made on the
  CPU and inflated render boxes (`level.cpp to_render_aabb`, the SPOM / SSDM walls). A package draws mesh parts only;
  turning the walls into a mesh loses the silhouette relief that path exists for (six earlier attempts failed at seams);
- everything indexes the level's lists with the brushes first: `world_.aabbs` mirrors `brushes` (the glass, the
  physics, the walker's near set start at `world_.brushes.size()`), 39 uses in 10 files;
- its ground is the height map's plateau (`HeightmapParams::plateau_*`), the castle road, the bridge and the lamp posts
  are laid from it at start-up, and the whole is lifted by the plateau's height after it is built.
The way there, when wanted: (1) `make_arena` run once at the author's desk writing a `.mesh` for the mesh parts and a
`brushes` sidecar (box, material, face masks) - a NEW stream kind the loader hands to the brush renderer; (2) the
level's lists split so that brushes are a set of their own (as the packages' colliders became); (3) the plateau as a
`ground stored` place. Each is a round of its own.

**Seen** (`build/trshot/planet2_after_6.png`, the chapel from 22 m; `planet2_before_6.png` is the code's chapel): on its pad (26.56 m, where the code
put it), stone with relief, its door hung, 26 gravestones, the lantern. Its far stand-in came 2.9 s after the first
frame (cooked at the first start), its near model 0.96 s after it was asked for. Not compared pixel by pixel with the
chapel of before.

### Step N: late arrival - doors, people, roads (2026-12-10, agent "planet2")

An arriving package (`pkg_stream_arrive`) took no doors, no people, no roads (Step K). What was done, and what the
owners of the network and of the roads must provide for the rest:

- **Doors: hung late, on this machine only** (`doors.cpp wdoor_package_arrived`, called when the arrived package's
  sidecar is in). A door's key on the wire is 12 bits of its name, with clashes settled over ALL the names in sorted
  order (`server/world.h unique_name_ids`; `kIdMax` 4096 is the whole key space) - one name more can move a key that
  is in use, and two machines that got two packages in different order would settle a clash differently. So a late
  door gets NO key (`0xFFFF`: not told, not asked for): the host and a machine alone open and shut it; on a client it
  is there and shut, and its key is not sent to the host. Nothing on the network is renumbered. (Doors are hung in
  home's chart only, as all doors.)
- **People: not taken late - it cannot be done without the NPC numbering.** A site's people are numbered when the NPC
  world is populated (`npc::World::add_site` is "after load_site, before populate"; agents are indices under
  `npc::kMaxAgents` = 422, which sizes the network's packets and the renderer's per-number state).

**Late arrival: what the network must provide** (the other session's: NPC numbering, protocol):
1. *Doors.* Either (a) a key that needs no settling - the wire's door id widened from 12 bits to a 32-bit hash of the
   door's name (`<package id> <plot number> #<n>`, as `doors.cpp` names them), so a key depends on its own name only;
   or (b) within 12 bits, a reserved range for late doors and an ordered `PackageArrived` message from the host (below)
   so every machine settles clashes in the same order. Then `doors.cpp` gives late doors `server::late_door_key(name)`
   instead of `0xFFFF`, and nothing else changes here.
2. *People.* `bool npc::World::add_site_late(const std::string& nav_text, glm::vec3 origin, uint32_t site_key, int*
   first_agent, int* count)`: a site added AFTER populate, its people taken from a pool of agent numbers reserved for
   late sites (say the last 64 under `kMaxAgents`, or a second range above it - the numbering's owner decides), handed
   out by `site_key` (a hash of the package id) so that host and clients give the same site the same numbers; and
   `void remove_site_late(uint32_t site_key)` when the package is given back. The loader would call it from
   `pkg_side_apply` for an arrived package that names a `nav` file (the text is in the package: `res::read`).
3. *The arrival itself on the wire*: a reliable, ordered event `PackageArrived { package id, version }` from the host
   (a protocol bump), so that every machine mounts the same packages in the same order; a client then calls
   `pkg_stream_arrive(cache folder)` (with `VIBE_PLACE_REMOTE` its files come by `place_fetch`).

**Late arrival: what the roads must provide** (agent "roads": `highway.cpp`, the road bake and streaming):
`bool highway::add_package_roads(std::string_view package_id, std::string_view roads_text, std::string* error)` -
callable after `highway::build`, on a worker: the package's roads (`engine/place_roads.h`, the text is in its record)
laid as `build_package_roads` lays them at start-up (the T at `leave`, the gate's end record), added to the lines, the
cell index, the junction records and the road field's bake for the cells they touch, without renumbering an existing
line (`road_line(name)` of every other road stays) - and `highway::remove_package_roads(package_id)`. It should return
the boxes whose ground changed (the shelf), which `pkg_arrive_poll` already tells to the ground bake, the woods and
the grass (`regions_box_changed`, `wv_ground_changed`). Until then an arriving package's `roads` file is read into its
record and not built (a line in the log says so).

**Run** (the measurement run of Step L, `VIBE_TEST_PLACE_ARRIVE=900:tests/data/place_pkg/pavilion` in the level of 5 037
places): arrived as before this round - 108.8 ms on a worker, its model in 0.31 s. That package has no doors: **the late
doors were never run in the game** (no package with designs' doors exists outside the level to arrive).

### Step O: a place's side files are its package's - doors, people, shelves, lights (2026-12-13, agent "pkg1")

The owner: "make all objects go through our loading system". An inventory found what is still outside it; this is
batch 1 of 6, the loose files. **The package format's number stays 2** - three more `(kind, file)` lines like `nav`.

- **What moved** (out of the old asset folders, into `levels/city/places/<id>/`, each named by its manifest):

  | package | `doors` | `nav` | `shelf` | `lights` |
  |---|---|---|---|---|
  | `service_station` | `station.doors` (9) | `gasstation.nav` | `gasstation.shelf` (86) | |
  | `office` | `office.doors` (4) | `office.nav` | | |
  | `houses` | `villas.doors` (4) | | | |
  | `launch_site` | `site.doors` (1) | `site.nav` | | `site.lights` (72) |
  | `tower` | `tower.doors` (2) | | | |
  | `hospital` | `hospital.doors` (12) | `people.nav` | | |
  | `chapel` | `chapel.doors` (1) | | | |

  The airfield's, the quarry's and the works depot's `.doors` and the shopping centre's `mall.shelf` were in their
  packages already but not in their manifests: named now too (so a package fetched from a server brings them -
  `Package::named_files`). `assets/houses`, `assets/tower` and `assets/hospital` are gone; `levels/city/gasstation`, `office`,
  `rocket` and `church` keep what is not a place's side file (textures, the rocket's and the house's models, the graves).
  The building scripts write to the package folders. A release ships every tracked file under `assets/`
  (`tools/release/stage.sh` has no list of folders), so nothing changed there.
- **The manifest** (`engine/place_package.h`): `doors <file>` (several allowed: `Package::files_of`), `shelf <file>`,
  `lights <file>`. `Record::doors` is true for a package with a `doors` file as well as for one with designs' doors:
  start-up opens only those manifests.
- **Doors** (`places/doors.cpp`): the table `kSites` - twelve rows of a file's path, a place's name and a position
  to fall back on - is gone. One loop over the packages' records hangs each `doors` file at the place's `at` of the
  level file (`at .. stored ..`: on the stored heights, as its model - the chapel), then the designs' doors on their
  plots; a package that arrives late goes through the same function. A door's name is `<package id> #<n>` (the pump
  house's were `pad #0`, now `launch_site #0`; keys on the wire are made of the names on both sides alike - the
  protocol is unchanged). STILL IN CODE, one row: the castle keep's (`levels/city/doors/castle.doors`) - the castle is
  not a package. (The control house's was the other for a few hours: the package `control_house` since "Step P",
  its door `control_house #0`.)
- **Shelves** (`places/shop_goods.cpp`): the mart's and the shopping centre's shelf files by `file_of("shelf")`.
  **Lights** (`levels/city/code/rocket.cpp`): the pad's by `file_of("lights")`.
- **People** (`npc_world.cpp`, `people/nav_glue.cpp`, `people/ragdoll.cpp` - the other session's files): only the path
  strings of the five moved `.nav` files changed. The sites are still added by name and in a fixed order in
  `npc_world.cpp` (a site's people are numbered in the order the sites are added); reading them from the manifests'
  `nav` lines is that session's to do. `gate.nav` (the launch gate's guards, in the gate's frame) and `house.doors`
  lie in `levels/city/places/launch_site/` but are NOT named by its manifest: a line there means "at the pad".
- **No position in code stands in for the level file**: `places::Registry::origin(id)` (no fallback: `(0, 0, 0)` and
  one line in the log when the level has no such place) replaces `origin(id, <constants>)` in `rocket.cpp` (office,
  service station, hospital), `station_detail.cpp`, `jeep.cpp` (hospital, airfield), `airfield.cpp`, `beach.cpp`,
  `quarry.cpp`, `power_station.cpp`, `residential.cpp`, `works_depot.cpp`. THE CONSTANTS THEMSELVES STAY, because rules
  read them, not as fallbacks: `kStationX/Z/H`, `kStationRect`, `kStationEdge` (the road's ground beside the station -
  `highway.cpp` and its shader twin `terrain_rm_noise_road.glsl`; the forecourt's stains, the plants' and the river's
  keep-outs), `kTowerX/Z/H`, `kTowerGround`, `kTowerRect`, `kHospitalX/Z`, `kHospitalRect` (the side roads' plan and
  joints in `highway.cpp`, the terrace `wm_tower` and its shader twin, the car park's bays in `npc_world.cpp`, the
  signals, the cluster cull), `kLaunchSite*` (the pad's apron, fence, car park and control house are code: batch 2),
  and the `kOrigin*` of `engine/airfield.h`, `beach.h`, `quarry.h`, `power_station.h`, `residential.h`, `works_depot.h`
  (ground rules, derived constants, and fallbacks in `npc_world.cpp` / `crossings.cpp`, which are the other session's).
  `tests/test_world_places.cpp` holds the level file to those constants.
- **Tests** `[pkgside]` (`tests/test_package_levels.cpp`): the three lines parse; every place has the doors, sites,
  shelves and lights it had before the move, counted then, each in its manifest; a package with doors has an `at`
  and a record that says so; no file under `src/`, `tools/`, `tests/` or `shaders/` names a retired path.
- **Left for the next batches**: the people's sites by the manifests' `nav` lines. (The control house, the launch
  site's car park, fence and gate, the castle's car park and the pit: "Step P" below, the same day.)

### Step P: the places that were built in code at every start are packages (2026-12-13, agent "pkg2")

Batch 2 of "make all objects go through our loading system": four things `rocket.cpp` and `race_game.cpp` built box
by box at every start, on the ground as the road builder and the land's formula give it.

| what | was | now |
|---|---|---|
| the control house, its slab and gravel path | `place_house` (12 colliders typed in), `place_house_path` | `levels/city/places/control_house`: `house.mesh` (moved from `assets/rocket`), `house.col`, `path.mesh`, `path.col`, `house.doors` |
| the launch site's car park, access road and its mouth, the fence | `place_parking` (270 lines) | `levels/city/places/launch_car_park`: `car_park.mesh`, `road.mesh` (`joins`), `fence.mesh` (a `detail`), `car_park.col`, `car_park.paint` |
| the site's gate building | `place_parking` | `levels/city/places/launch_gate`: `gate.mesh` (moved from `levels/city/signal/gate_site.mesh`), `gate.col`, `gate.nav` |
| the castle car park's slab, kerbs, bell mouth, lamps, board | `place_castle_parking` | the package it had: `slab.mesh` (`joins`), `kerbs.mesh`, `slab.col` beside the stops, bays and paint |
| the mini game's ring and the pit | `minigame_place` | `levels/city/places/race_pit`: `pit.mesh` (the piece turned along the pit lane), `ring.mesh`, `pit.col` |

- **The author's tool is that code**: `vibe_placeauthor [<place> ..]` (`tools/place_pkg/author_main.cpp`; it links the
  engine as `vibe_roadbake` does, so the roads and the land it fits things to are the game's own). It writes each
  package's `.mesh`, `.col`, `.paint` and `<id>.places` from the place's `at` and prints the manifest's `material`
  lines from the game's tables (`rocket.cpp kMats`, `quarry.cpp kQMats`); the manifests are kept by hand. RUN IT AGAIN
  after a change to the road builder, the land's formula, the level file, the track or one of the models, then
  `vibe_placepack <folder> --far 800` for the far stand-ins and `vibe_roadbake` (a package's places are inputs of the
  road bake). It builds for the settings' defaults: water 20.9 m, 18 octaves of ground (the code read the player's
  own settings - a ground detail setting other than the default moved the path and the road a few centimetres).
- **The format gained one word**: `pad x0 z0 x1 z1 h0 h1 open` - paving cars drive on that the loader does NOT make
  solid tile by tile: its solid is the sidecar's own boxes, as deep and as high as the code had them (the castle
  slab's solid top lies 6 cm under the lane the ground draws over its edge). The launch site's apron is such a pad in
  `launch_site/site.col` now, with its `nograss` line (they were two lines of the car park's code).
- **Marks in a sidecar** (lines the loader skips, read by the place's own code): `button x y z` in `house.col` (the
  launch button's top: `rocket.cpp`), `frame`, `size`, `slab`, `lane`, `spot <name> x z yaw` and `circle` in
  `race_pit/pit.col` (`race_game.cpp`: which way the pit lies, where drivers, crew and pickup stand). The car park's
  `bay` lines are the players' cars' bays (`parking_bays_`). The gate is a place of its own, so `launch_gate_` -
  what the other session's `gates.cpp` and `npc_world.cpp` go by - is simply the level's `at` of `launch_gate`.
- **What is left in `rocket.cpp`** of the site: `place_house` stands the control house's model and sidecar on a site
  of another planet (`sites.cpp`); `place_launch_site` reads the places and marks. `terrain.h`'s `kLaunchSite*` is no
  longer read by `rocket.cpp` at all - the pad's position is the level's. The constants stay for the rules that read
  them: the coast road's plan (`highway.cpp`), the terrace and its shader twin (`terrain.cpp`, `world_map.glsl`),
  the flower field and the planting's keep-outs, and the author's tool. `kCastlePark` stays for the terrace
  (`world.cpp`) and the tool.
- **Far stand-ins**: every one of the five has a `<id>_far.mesh` (the old code's meshes went through the places
  stream, which made far versions itself). The fence - 30 000 triangles of thin bars - is a `detail`, drawn within
  800 m only.
- **Seen before against after** in a game on the test machine (`VIBE_DUMP_SOLIDS`, new: every 500 frames the
  level's and the packages' colliders, the pads, grass cuts, lamps, bays, roofs and the launch site's marks to a
  file): 497 + 36 + 137 solid boxes round the launch site, the castle's car park and the pit, the same boxes to the
  centimetre; 64 + 1 pads, 55 + 1 grass cuts, 42 bays, the gate, the house and the button where they were. The seven
  lamps are the packages' `light` lines (they light at night as every package's). One thing looks different: the
  access road's edge lines round the mouth's corners are paint now and show on the coast road's asphalt - as a mesh
  they were fitted under it.
- **Tests** `[pkgcode]` (`tests/test_package_levels.cpp`): each package holds the solids, bays, lamps and marks the
  code made, counted on the day; the places and marks stand where the code had them; an open pad lies beside the
  box that is its solid. `[pkgside]` knows the control house's doors and the gate's guards in their new packages.
- **Not done**: the people's sites are still added by name in `npc_world.cpp` (the gate's moved with one path
  string); `levels/city/track/pit.mesh` / `pit.col` stay where `make_pit.py` writes them, as the tool's source - the game
  no longer reads them; the new packages have no navmesh (`vibe_navbake`) - people walked there by their sites
  before, and still do.
- **Next (the dirt track; done the same day: "Step Q")**: `levels/city/code/race_track.cpp` still sets the track's walls, boards, posts, bales, gantry and
  paddock in code, and `race_track::delta` is its ground. As a package it needs what the pit needed and more: a model
  that follows a line (the tool can bake it - `vibe_placeauthor` already loads the track), the tyre walls and what
  breaks as data, the grid slots and gates as marks, and the track's ground as the package's own `ground` rule or a
  streamed height tile.

### Step Q: the dirt race track - what stands is a package, what breaks is a list, its ground ships as tiles (2026-12-13, agent "pkg2")

Batch 3. `levels/city/code/race_track.cpp place_race_track` put every piece of the track's kit on the ground at every start,
merged what stands into two sets of meshes for the places stream, handed what breaks to `roadside_break.cpp` and the
tyre walls to `tyre_walls.cpp`, painted the grid, and made the track's ground - banks, berms, jumps - as height
tiles for the session on a worker.

- **What stands** - the gantry, stands, tents, sheds, trailers, race control, the floodlight masts - is the place
  package `levels/city/places/race_track` (`along.mesh`, `paddock.mesh`, `track.col`: 49 boxes and 6 lamps;
  `track.paint`: the start line, each grid slot's bar and number; `race_track_far.mesh`). The level's place
  `race_track` (home.places) has an `at` for it.
- **What breaks and the tyre walls stay behaviour, fed from the sidecar**: `track.col` lists them as marks in the
  order the code made them (a breakable's number is its id on the network - the protocol is unchanged):
  `loose <source> <kind> <piece> <x> <y> <z> <fx> <fz> <solid> <lift>` (945: posts, boards, bales, cones, drums,
  hoardings, fences, poles, crates, pallets; y is the lowest ground under the piece's footprint) and
  `tyres <x> <z> <fx> <fz> <side>` (192 pieces of 2.4 m). `place_race_track` is now 60 lines: it reads those lines,
  gives each loose one the kit's piece (`levels/city/track/kit.mesh`, `dress.mesh` - still the breakables' models) and its
  walkers' box, and hands each tyre piece over with the ground as it is.
- **The grid and the gates are marks too**: `slot <x> <y> <z> <yaw>` (8, pole first), `course <lap> <the line's s>
  <gates>`, `gate <k> <x> <z>` (12). `race_game.cpp` reads `slot` and `course`; a test holds them to the track's own
  rules (`race_track::grid_slots`, `race::course_of`), which stand in when the package is not there.
- **The ground: height tiles that ship** (`levels/city/regions`, new: three `h_2-14-*.vht` of 513 x 513 samples and their
  coarser copies, 3.2 MB). The place format's ground rules (`ground flat / slope / sink / stored`) cannot say a
  berm; the region system's tiles can, the code already wrote exactly these tiles into the store's session at every
  start, and the streamer finds a file as it found those. So the tool writes them once (the land's own ground has
  no stored tile there: the tile is the track's delta). A test compares every sample of the three tiles with
  `race_track::delta` on the tiles' own 1.2 m grid: identical (a tile's edge samples may be its neighbour's, a
  sixty-fourth of a metre). KNOWN EDGES: `VIBE_NO_TRACK=1` no longer takes the banks away (the tiles are files); a
  tile of the same sector in a player's region cache would stand in front of the shipped one - nothing writes one
  today (craters are the session's).
- **The tool**: `vibe_placeauthor race_track` (the code, moved: `tools/place_pkg/author_main.cpp`). Run it again when
  `home.track`, the land or the kit change, then `vibe_placepack levels/city/places/race_track --far 800` and
  `vibe_roadbake`.
- **Hooks that went**: `VIBE_NO_TRACK_DRESS` and, for the track, `VIBE_NO_BREAK` / `VIBE_TYRES_OLD` (they merged the
  loose pieces and the old solid tyre walls into the track's mesh at start-up: there is no start-up build to switch).
- **`state/place_stream.h` is not retired**: the castle (2 parts, built in `game/level.cpp`) still goes through the
  places stream. It is its last user.
- **Tests** `[pkgcode][track]`: the counts above; the slots, course and gates against the track's rules; every
  breakable's line well-formed; the shipped tiles against the delta.

### Step R: the castle's surroundings are packages (2026-12-13, agent "pkg4")

Batch 4. `places/world.cpp init_world` put the castle's four lamp posts, seven outpost towers, the stone bridge with a
lantern at each end, a lamp post about every 50 m of the castle road, the graveyard and the chapel's lantern into the
level at every start, on the home tile's stored heights and along the castle road (`game/level.cpp append_*`), and
`vehicles/aa.cpp` searched the same ground for the anti-aircraft vehicles.

- **What it became**: the package `levels/city/places/castle_grounds` (`at` the castle's middle on the plateau, 0 22 0):
  `bridge.mesh` (the stone bridge's masonry, dressed stone and cobbles: 9 300 triangles, 1.6 MB), `grounds.col` (its 1593
  parapet and pier boxes, and the marks below), a far stand-in; and `levels/city/places/castle_outpost_1 .. 7`, a tower each
  (`tower.mesh`, `tower.col`: 8 boxes, `at` its base point). Every package has its `.places` block; none claims or
  shapes ground (no `ground stored` was needed: they stood on the ground as it is).
- **Behaviour stays code, fed from castle_grounds' marks in the old order** (`world.cpp castle_grounds_marks`,
  `aa.cpp place_aa_vehicles`):
  - `lamp_post <x> <y> <z> <arm x> <arm z> <seed> <snap>` (13) and `grave <model> <x> <z> <yaw> <lean> <lean dir> <sink>
    <scale> <u> <v>` (26): the game builds the timber lamp posts and the gravestones as it did at every start
    (`game::append_lamp_post`; `game::append_graves`, the second half of `append_graveyard` - its first half,
    `graveyard_layout`, is the tool's: the same random calls in the same order), in the same order, so each is still a
    `Level::Loose` that a bomb's crater collapses into a falling body (`craters.cpp drop_loose_objects`), each lantern a
    road lantern (`lamp_lights_`). The stones are instances of `levels/city/church/graves.mesh`'s ten models; a post with
    `snap 1` and every stone stand on the ground as it is at load. (The first cut of this step baked them into the
    package - a 43 MB, 249 000-triangle `graves.mesh` and lamp posts that no crater could topple; taken back the same
    day.) The collapse is not replicated (each machine collapses what its own crater reaches; the crater is), so
    nothing of the protocol depends on the order - it is kept anyway;
  - `stone_bridge <a> <b> <width>`: the deck's ends - the walker's floor (`game::stone_bridge_deck_height`), the
    physics' deck triangles, the piers in the river (`river_piers_stone_bridge`, water_fx.cpp), the sound, the woods and
    grass kept off it. The bridge's boxes are the package's now (`bridge_col_begin_/end_` are empty);
  - `aa <kind> <x> <y> <z> <body yaw> <turret yaw> <gun pitch> <cooldown> <radar>`: the five vehicles in the old order
    (aa_'s order is the sight states'); their hull boxes are still added to the level by `place_aa_vehicles`;
  - the towers' keep-out (`outposts_`): every place `castle_outpost_*`'s `at`.
- **The author's input is the game's own ground**: the stored heights after every cut (a saved sculpt
  `assets/level1_heights.bin`, the river, the stream, the shelves, the chapel's pad) and the castle road are the
  game's start-up, not something a tool can make. `VIBE_DUMP_HOME_GROUND=<file>` writes them where the castle's
  surroundings were placed (`engine/home_ground_dump.h`; 67 MB at `terrain_heightmap_scale = 2`), and
  `vibe_placeauthor castle_grounds castle_outposts --ground <file>` runs the old placement on it (bit-identical on a
  second run). Run it again (and `vibe_placepack <dir> --far 800`, `vibe_roadbake`) when the ground, the castle road or
  a model changes.
- **A release has no saved sculpt** (`tools/release/stage.sh` drops it). Measured (`--other <file>`: a second dump, the
  ground under every placed thing in both): the dev ground with the sculpt and the ground without it differ in one
  patch north of the castle (40 600 cells over 5 cm, up to 16.2 m at (4, -27)) and by 0.000 m under every tower (the
  base and 8 points 3 m round it), the bridge (9 points along the deck), every lamp post, gravestone and vehicle. So the
  bake stands on the release's ground as well, and no `snap` is needed for the packages; the lamp posts and stones are
  put on the live ground at load anyway. If the sculpt or the placement ever reaches into that patch, measure again.
- **Kept for the castle (batch 5)**: `game::make_arena` (the castle's brushes and two mesh parts, its `lamp_spots`
  - read by the tool now, not the game), the plateau lift, the courtyard sink, `kCastleSink` / `kPlateauH` in the
  physics heightfield, the castle road (`make_castle_road`, `carve_heights`, the chapel spur) - the castle lane, the
  grass and the scatter still read `castle_road_` - and `state/place_stream.h` (the castle's two parts).
- **Tests** `[pkgcode][castle]`: the counts above, the bridge's length and width, the posts' arms, the vehicles' kinds
  and ring, seven towers 210 .. 560 m out and 150 m apart.

### A scene's clear: parked cars and the NPC world's people out of a story scene's picture (2026-12-13, agent "pkg2")

A story scene is filmed where the world goes on: the castle car park's bays are filled with parked cars by the package
loader, people of the NPC world walk over the tower's plaza. A scene says what it wants out of its picture
(`game/story_seq.h`; the rule, free of the engine: `engine/scene_clear.h`):

```
clear package <id> [cars] [people]
clear box <x> <y> <z> <hx> <hy> <hz> [cars] [people]
```

- `package`: that place package - the parked cars its loader put on its bays, and the NPC world's people and cars on
  its plot (the manifest's `box plot`, else the level's outline of the place; from 30 m under its `at` to 400 m over).
- `box`: a box in the WORLD (home coordinates, not the scene's frame): its middle and its half sizes. Any package's
  parked cars that stand in it, and the NPC world's people and cars in it.
- `cars` / `people`: only those; neither word: both. `cars` means the parked cars AND the NPC world's cars.
- Any number of lines. They hold from the scene's start to its end or skip; then everything is back, where it is by
  then. Examples: `clear package castle_car_park` (the flashback's car park empty but for the scene's own car),
  `clear box 1768 67 4096 60 25 60 people` (nobody on the tower's plaza and in its lobby; the cars stay).
- **Nothing is removed.** A cleared parked car is not drawn and not in the vehicles' space, so nothing meets it
  (`package_stream.cpp`: `scene_clear_set`, and `pkg_stream_poll` at its next turn). A cleared person or car of the
  NPC world is HIDDEN where its views are made (`npc::World::set_scene_clear`, honoured in `views()`): it goes on
  living, its number and its id on the network stay, the world's own state and what it sends know nothing of it.
  Scenes are solo: nothing is replicated, the protocol is unchanged.
- NOT cleared: the ambulances, the quarry's lorries, the road works' teams and the race's people (their views are
  added by the engine after the NPC world's), players' own cars, a place's lamps and models. A hidden walker is still
  where he is: he can step out of the box into the picture - make the box a few metres larger than the frame.
- `story.cpp` calls `scene_clear_set(seq.clears)` in `story_start` and `scene_clear_set({})` in `story_stop`.
- Tests `[sceneclear]` (`tests/test_scene_clear.cpp`): the statement and its errors; the castle car park's bays as
  shipped have no car while a package or a box clears them and have them again after; the NPC world hides who is in
  a box, removes nobody, and shows them again.

### The streamed highways: measured, the bake planned in detail (2026-12-10, agent "planet"; NOT built)
(2026-12-10, agent "roads": (a) and (b) are built - "Highways as data: the bake, and roads by id" below.)

The plan of step E ("The highways themselves as streamed data, per sector") asks to measure first. `highway::build`
now logs what the network costs (`[highway] the network: ..`): `774 ms to build (732 ms the lines - the searches and the roads from data -, 42 ms their index and bridges), 18 lines,
27.6 km, 7 908 points; 127 KB in the lines + 341 KB the cell index = 17 KB a km` (RTX 4080 machine, home's level). With
5 000 places in the level the same network took 2 731 ms (2 723 the lines): the searches ask the ground's height at
every station, and the ground asks the places - so the search's cost grows with the level, one more reason to bake it
. What a bake has to hold - every piece of
`highway.cpp`'s state that `build` makes, so that a file restores it without a search:
- per line (`Line`): its points (x, y, z) and metres, width class `k`, `ramp`, `square0`, `flip`, the `fly` and `sheet`
  flags, and its id (`g_named`) - the road's print (`print_of`) is the check that the file IS the road;
- `g_jns` (the junction records, in their order: the shader's list), `g_jn`, `g_junction`;
- the spans (`g_spans`, `g_fly_spans`: bridges and flyovers), `g_ramp_box`;
- the special points the game asks by name: the lane's end, the mine's stop, the
  hill track's pull-out, `g_south_pts` / `g_south_hs` (what a package road leaving `south` reads), `g_south_info`,
  `g_tightest`, the line numbers of every named road (`g_*_road`, `g_track_*`, `g_hill_track`);
- NOT the cell index (`g_grid`, `index_line`: made from the lines when they are read) and not the GPU field (baked
  from the lines, as now).
Then the order of step E holds: (a) `vibe_roadpack` = the game's `build` run once at the author's desk and the state
above written per road (`levels/city/world/roads/<id>.road`) with a whole-level skeleton (ids, lengths, junctions as
(road, chainage), a height every 32 m); the game reads the files and `build` only when they are missing or their
inputs changed (the land's formula version, the place packages' roads); a test compares every road's print and every
junction record with a fresh build. (b) ids everywhere: `line_points(int)`'s 40 callers take a road id. (c) per
sector of level 12: the lines cut at sector borders with one point of overlap, a junction belonging to its node's
sector; `highway::` holding only the sectors within reach, read by the place index's rule on a worker. (d) the road
field and the junction records as a window round the camera, as the ground shapes' cells (Step H).
Why not built in this round: the state is some forty variables with rules of their own (the interchange's ramps are
made relative to two parents, the package roads read the south highway's stations), and a bake that is not
bit-for-bit the same road is worse than the search it replaces; the round went to the places' own steps (I, J, K).

### Highways as data: the bake, and roads by id (2026-12-10, agent "roads"; steps (a) and (b) of the plan above)

**The bake** (`engine/highway_roadnet.h`, the code in `highway.cpp` under "THE BAKE"; tool `tools/roads/roadbake_main.cpp`
-> `vibe_roadbake`; file `levels/city/world/home.roadnet`, 137 KB, tracked). `highway::build` first reads the file; it
searches only when the file is missing or is not a bake of today's inputs, with a warning in the log that says why
(`[highway] the baked road network .. is not used - <why>: the roads are searched`).
- **What the file holds**: every variable `build` sets that a query reads - per line its points, metres, width class,
  `fly` / `sheet` / `ramp` / `square0` / `flip`; the spans and the flyovers' spans; the ramps' box; the junction records
  in the shaders' order and the castle lane's own; the road ids; the special points (`g_junction`, the tightest bend,
  the lane's end, the tower's gate, the mine's stop and its bay, the quarry's and the hill track's T and way out, the
  pull-out, the south highway's stations and its numbers, the interchange's lengths and lines, the package roads,
  the track's lines and its T) - as their exact bits, field by field (no struct copied whole: padding). NOT the cell
  index (made from the lines when they are read, 1 ms) and not the GPU field (baked from the lines as before).
- **One walk for both ways**: `walk(io)` visits every variable in one order for the writer and the reader, so the two
  cannot drift apart. **Rule: a new variable that `build` sets and a query reads goes into `walk()`, and
  `kBuilderVersion` is bumped.**
- **Staleness - the signature** (`roadnet::inputs`): `kBuilderVersion`, the water level (bits), the values of every
  hook that changes what `build` makes (`kBakeHooks`; a test holds highway.cpp's `getenv` calls to that list),
  `home.places`, every place package's id, places text and roads text (from the records - no package folder is
  opened), `home.track`. 0.2 ms for home's 9 packages, 1.0 ms for 5 000. **Rule: bump `kBuilderVersion` when the
  builder or the land's formula (terrain.cpp, the world model) would make another road from the same inputs**, then
  run `vibe_roadbake` from the project root. Forgetting it is caught: the test `[roadbake]` fails when the shipped
  file claims today's inputs and is not today's search.
- **The tool**: `vibe_roadbake [--water <m>] [--out <file>]` runs the game's own `build` (it links `vibe_engine`: the
  same objects as the game), writes the file, reads it back into a fresh network and compares the two bit for bit
  before it keeps it. `--check`: is the file a bake of today's inputs, and is it today's search (exit 0)?
  The water level is the settings' default, 20.9 m: a player with another water level gets a search (as before).
- **A release** (`tools/release/stage.sh`) bakes it again inside the staged tree, after the places' packed index: its
  signature is the release's own.
- **Hooks**: `VIBE_ROAD_BAKE=0` always search; `VIBE_ROAD_BAKE_VERIFY=1` search (timed), then read the file (timed),
  compare the two states in the log, go on with the file's.
- **Bit for bit, not within an epsilon**: the builder is deterministic (no threads, no `/fp:fast`, the same objects),
  so the comparison is of bytes everywhere: the tool's write-and-read-back, the unit test's search (compiled into
  `vibe_tests`) against the shipped file, and the game's own search against the file (`VIBE_ROAD_BAKE_VERIFY=1`,
  "BIT FOR BIT .. 137 028 bytes of state"). The road prints of step E are unchanged (`shoreside/access` 2e9aff4eddb52bf5,
  `quarry/haul` 5f6d8ec6d8c467e8, `power_station/access` 543dad3fdd1688de ..). Not the case for the ship build
  (`/GL /LTCG` may inline differently): it never searches unless the file is stale, and then its own search is used.
- **Tests** (`tests/test_road_bake.cpp`, `[roadbake]`, 0.2 s): a searched network written and read back is the same
  state and answers `nearest`, `distance`, `ground`, `deck`, `on_line`, `on_dirt`, `in_track_works` alike at ~1 000
  points; a bake for another water level or a damaged one is refused and changes nothing; the shipped file (above);
  the signature moves with the water level and a hook; every `getenv` of highway.cpp is in the signature's list.
  `vibe_tests` now compiles `highway.cpp`, `terrain.cpp`, `mesh.cpp`, `vma_impl.cpp` (the land under the builder;
  `test_water_course.cpp`'s stand-in for `world_river_distance` went: the real one is linked).

**Measured** (RTX 4080 machine, home's level, one game run `VIBE_ROAD_BAKE_VERIFY=1`, `build/trshot/roads_a.log`; the
tool for the 5 000 places of `make_bench.pl`):

| | searched (before) | read from the bake (after) |
|---|---|---|
| the network at start-up, in the game | 230.5 ms (this run; 774 ms in the planet round's run - the search's cost varies with what else the machine does at start-up) | 2.5 ms (read, checksum, signature, the cell index) |
| the same in `vibe_roadbake`, home's level | 162 ms | 1.7 ms (signature 0.2 ms) |
| with 5 000 place packages (their records already read, as the game has them) | 266 ms | 3.2 ms (signature 1.0 ms) |

The start-up no longer depends on the number of places beyond hashing their texts (about 0.2 us a package). The GPU and
the frame are untouched: the state is the same bytes, so the field, the junction records and the furniture are the
same (the three views of the run - on the course by the launch pad, over the interchange and the shopping centre, the
castle lane by the hill track's mouth: terrain_patches 0.39 / 0.31 / 0.40 ms, terrain_hit 0.92 / 1.11 / 0.71 ms,
w_terrain_ground 1.08 / 1.30 / 2.59 ms; pictures `build/trshot/roads_step1_view0..2.png`). There is no road streamer
yet, so no per-frame CPU of one to measure.

**Roads by id and chainage** (step (b); `highway.h` "ROADS BY ID AND CHAINAGE"): every line has an id now - the ramps
`interchange/r1`, `r2`, `r4`, `r3` (in `ramp_line`'s order), `hill_track`, `track/loop`, `track/access`, `track/pit`
besides step E's; a line nobody named would be `line/<n>` with a warning. New: `RoadAt` (id, chainage, signed distance,
height), `road_ids()`, `road_nearest()`, `road_point(id, s)`, `road_range(id)`, `road_width(id)`, `road_points(id)`.
The old functions stay and answer the same (tested: each id against its line, `road_point` against `point_on`,
`road_nearest` against `nearest`, the named functions against `road_line`). Converted to ids: `highway_furniture.cpp`
(the mine stop's T), `join_shots.cpp`, `bridges.cpp road_probe_log`, `signals.cpp`. Left on line numbers on purpose:
the road signs' names (`highway_furniture.cpp`: `home.signs` names roads `tower_road`, `quarry_road`, `ramp0`.. - its
own scheme), and every caller of the traffic, police, towing, medics, works and map code (another session's).
**Still on line numbers** (for whoever moves them): `npc_world.cpp`, `jeep.cpp`, `people/medic_world.cpp`,
`people/security_world.cpp`, `people/works_world.cpp`, `people/vehicle_space_world.cpp`, `people/npc_hits.cpp`,
`places/gates.cpp`, `levels/city/code/tow_yard.cpp`, `levels/city/code/quarry.cpp`, `ui/ui_map.cpp`, `nature/rock_formations.cpp`,
`places/lane_edge.cpp`, `terrain/terrain_textures.cpp`, `terrain/grass_trail.cpp`, `places/power_lines.cpp`,
`levels/city/code/rocket.cpp`, `levels/city/code/airfield.cpp`, `car_smoke.cpp`, `render/blood_fluid_gpu.cpp`. Most iterate every line
(`line_count` / `line_points`) - geometry, where a number is an index and harmless; the ones that pick ONE road by a
named function (`tower_road_line`, `quarry_road_line`, `ramp_line`, `track_lines` ..) are the ones to move first.

**Not done: (c) and (d)** - the per-sector segment files, the skeleton, streaming on workers, the GPU window and the
junction lists by cell, agents by chainage beyond loaded sectors. Why: (a) and (b) are the ground they stand on, and
cutting the network by sector touches the traffic's road graph, which is built from whole lines at start-up
(`npc_world.cpp`, another session's) - that has to speak (id, chainage) first. What (c) needs from the bake: the walk
per road (one road's lines, spans and records), which `walk()` makes easy to split; junction records belong to the
sector of their J point.
**Known limits**: one file for the level (not per road: simple, 137 KB); a player whose settings have another water
level searches; `cache:places` packages (fetched ones) change the signature, so such a player searches too; the bake
does not cover `world.cpp`'s log lines about the junctions (they read the loaded state).

### On-demand download of place packages: a minimal working version (2026-12-10, agent "planet")

`engine/place_fetch.h/.cpp` (tests `[fetch]`). **`VIBE_PLACE_REMOTE=<base URL>`**: a folder of place packages that is
not on this machine - `file:///C:/folder` (a local folder standing in for a server: what was tested) or
`http://host[:port]/path` (a plain GET through WinHTTP: written, NOT tested). It holds what a shipped places folder
holds: `places.index` and a folder a package.
- **Start-up**: the remote's `places.index` is fetched into `cache:places/places.index` and its records
  are the run's (`make_records`: a remote's index is not held to the cache's folders - `index_fresh` - since they fill in
  later; a sealed package is checked file by file instead). Its ground shapes and roads are in the index, so the land
  is right before a file of it is here.
- **In the game**: a package of the remote within reach whose folder is not complete in the cache (`.complete`, written
  last) is FETCHED before its sidecar is read: the loader collects such packages by distance and starts the nearest,
  two at a time, each on a worker (`place_fetch::ensure_package`: the manifest, then every file it names and every
  `file` line, each written to `.part` and renamed - whole or not at all -, a sealed file checked against its size and
  fnv1a64). Then the sidecar and the models come as any package's. The frame thread starts jobs and reads their state;
  it never waits. Until a package is here it is NOTHING (no stand-in: the index holds no model).
- (2026-12-10, later: the list below is done for a local remote - "Hardened", after "Tested".)
- **What it is not yet** (the plan's later steps): a far stand-in in the index line (a few hundred triangles, so a place
  seen from far exists before its folder); a bounded cache (least recently near first); a newer version in the
  remote's index replacing a cached folder (today a complete folder is kept); retries after a failed fetch (a package
  that failed stays out for the run); a model in parts (`x.2.mesh`) of an UNSEALED package (a sealed one lists them);
  HTTPS. Nothing is uploaded anywhere.

**Tested** (the run of Step J: `VIBE_PLACE_REMOTE=file:///<folder>` with 20 made-up packages 40 - 60 km out, none in the
cache): the index fetched at start-up; the camera carried 42 km out beside `remote_00004` - not in the cache -, which was
fetched (14.8 KB, 7.8 ms on a worker, 220 m from its plot), read and drawn. The `http://` path was NOT run.

**Hardened (2026-12-10, agent "planet2"; `engine/place_fetch.h`, tests `tests/test_place_fetch.cpp` `[fetch]`)** - the
list of "what it is not yet" above, done, for a LOCAL remote only (nothing was published; the http path was run against
a server the unit test starts and stops on 127.0.0.1):
- **A far stand-in named in the index.** A record carries the model files of the package's LAST level
  (`Record::far_files`; an index line's `far a.mesh,b.mesh` after its fifteen fields - a reader of before skips it, the
  index's format number is unchanged). A package now comes IN TWO STEPS, each a job on a worker: (1) when the eye comes
  within its reach, its manifest, its small files (places, sidecars, roads, nav) and the stand-in's files - one job of
  a few small files, after which the place is solid and seen from kilometres away (`.standin`); (2) when the eye comes
  within the `read` distance of a file that is not here, the rest (`.complete`). Before, the whole folder was fetched
  as soon as the eye was within the far model's reach. A partly fetched folder opens as a package
  (`place_package::verify`: with `.standin` and no `.complete`, a model that is not here is not missed; it is checked
  by the worker that reads it). An index line is not trusted with paths: only files the manifest names are fetched.
- **Retries with a back-off** (`place_fetch::Retry`): a package whose fetch failed is out again and tried when its wait
  is over - 2 s, 4, 8 .. 60 s while it stays within reach; a failure that does not mend by waiting (not on the server,
  a checksum that does not match, a manifest that does not parse) every 5 minutes. Before: out for the run.
- **A bounded cache, least recently used first** (`pick_evictions`, `evict`; `VIBE_PLACE_CACHE_MB`, default 4096): after
  a fetch the cache's folders are measured (once a run, then kept up) and the ones wanted longest ago (`.used`, touched
  when a package is wanted) are deleted until it fits; what this run has used is never deleted.
- **A newer version replaces a cached folder**: the markers hold the version they were fetched as; the index's record
  says another, and the folder is fetched again - built beside it (`<name>.new`) and put in place whole, so the old
  one stands until the new one is all here (and stays if the fetch fails).
- **The port is always the URL's own** (after a machine ran out of TCP ports while these tests ran - its port 80 is
  forwarded elsewhere; no connect to port 80 was found in this code or its tests, which always named a high port, but the
  client DID fall back to 80 for a URL without one): `http://host:port/path` - a URL without a port is refused, redirects
  are not followed, at most two requests are open at once (`kMaxConnections`); the test's server binds a port the
  system picks (checked >= 1024) and the client is given that port.
- **HTTPS**: the same request with WinHTTP's secure flag (`https://host[:port]/path`, port 443). Written; NOT run (no
  server to run it against - nothing was published). Every request has timeouts (4 s to resolve, 4 s to connect, 8 s
  to send, 15 s to receive); 127.0.0.1 / localhost never go through a proxy.
- **No stall on the frame thread in any failure**: the frame thread no longer asks anything of a remote package's
  folder (it asked `complete()` - two file-system questions a package a frame); it starts jobs, reads their state and
  the retry clock. A job checks `place_fetch::cancel()` between files (shutdown waits for the request under way, at
  most its timeouts). START-UP still fetches the remote's index before the level is made (its ground and roads are in
  it): a server that does not answer costs start-up the connect timeout, then the cached index is used.

**Tests**: the retry rule (the waits, the cap, the hopeless kind); the eviction rule (oldest first, never one in use,
the same answer for equal ages); two steps over `file://` (the stand-in is under 2 KB and without the near model, the
folder opens as a package, the rest comes, a second ask fetches nothing; version 2 in the index replaces version 1;
a version the remote does not have leaves the old folder; a package the remote does not have is refused whole; a path
slipped into an index line is not fetched); the cache on disk (four folders of 66 KB under a bound of 200 KB: the
oldest goes; under a bound of 1 KB everything not in use goes; what went comes again); **http against a server of the
test's own on 127.0.0.1** (the index; a 200 KB file byte for byte; a 404 named as such; a sidecar that answers 503
twice - the package comes in at the third try, 2 s and 4 s later by the test's clock, with nothing half made in
between; the stand-in's step does not ask for the near model; the server gone: "no answer" within the timeouts and the
cached package still whole).

**Run in the game** (one run, `VIBE_PLACE_REMOTE=http://127.0.0.1:18431`, a file server of the test's own on this
machine that refused each manifest twice; 20 packages 40 - 60 km out, an empty cache; `build/trshot/planet2_http_0.png`):
the index fetched at start-up; the camera carried 43 km out beside `bench_00000`; two fetches refused (HTTP 503: again
in 2 s, then 4 s - the loader 0.8 us a frame meanwhile), the third brought the stand-in and small files (3.4 KB in four
requests, 90 ms on a worker) and the far model was drawn 0.08 s later; the rest (11.4 KB) came in 5 ms and the near model
after it. The loader 1.0 - 1.9 us a frame. A flaw seen: the step for the rest was started a second time (it found
nothing to fetch). NOT run: https; eviction and a version change in the game (unit tests only); a server that hangs
mid-answer.

### Step G: the server's level written again (2026-12-09, agent "pkgd")

`levels/city/world/home.server.level` is the game's dump of today (`VIBE_DUMP_LEVEL`): the eleven sites' `.nav` paths
are the packages' (`levels/city/places/<id>/..`). **It did not load**: a site's path went through the same word / name
rule as a name does - every `_` came back a space - so `levels/city/places/works_depot/depot.nav` was looked for as
"works depot" and the server stopped ("the level could not be built"). A path is written as it is now, a space as
`%20` (`server/level.cpp path_word / path_name`; the round-trip test `[server]` has a path with a space and one
with an underscore). `vibe_server levels/city/world/home.server.level 10 3`: 160 entities, three
clients told, "the NPC world took 100 steps and is sane".

### Step H: ground shapes by cell - no list in the shader (2026-12-09, agent "shapes")

The last fixed limit of the places in the shaders (the list above, "Limits that block a much larger world"): `wm_stamps`
walked a list in the scene constants - the nearest 40 shapes of 104 outlines - at EVERY height the terrain works out
(each march step, each shadow step, each texel of the bake). The cost of a height grew with the list, and a level
with more places than the list held had the farthest drawn flat.

**Now** (`engine/world_places.h` `GpuGround`, `Registry::fill_gpu_grid`; `vk_engine/terrain/ground_shapes.cpp`;
`shaders/world_map.glsl` `GroundShapes`, scene binding 78, a storage buffer in GPU memory):

- **Two windows of 128 x 128 cells round the camera**, in home coordinates, the cells WORLD-ANCHORED: 64 m cells
  (reach 3.3 - 4.6 km) and 512 m cells (26 - 37 km). A cell's number is `floor(position / size)` with sizes that are
  powers of two: the same number on the CPU and in the shader to the last bit, so there is no "which side of the
  border" to disagree about. A cell is one word: where its list starts, and how many entries (8 bits).
- **A cell's list**: the shapes whose box touches the cell, in the level's laying order (`order`, then as written -
  `Registry::stamps()` is in that order). A shape changes nothing outside its box, and the shader still tests the box,
  so the cell's list gives exactly what the walk over every shape gives - also for a shape that spans hundreds of
  cells (it is in each of their lists), also on a border.
- **The records**: one for each shape within the coarse window, shared by both windows' lists; the same numbers the
  scene constants carried (box, level / blend, kind, slope or sides, then two vec4 an outline).
- **A height asks ONE cell** - the fine window's when the point is inside it, else the coarse one's - and walks its
  few shapes. Open country is one look-up and no loop. `wm_level_woods` reads the same cell.
- **Far places do not pop**: the coarse window holds the SAME exact shapes (a shape is a few numbers, there is no
  coarser copy to make), only more of them a cell - a place seen from 5 km or 20 km has its terrace, drawn from the
  same record. Beyond both windows (26 km and more from the camera) the ground is the formula's: a 100 m terrace is
  a few pixels there and differs from the land by metres. A third, coarser window would be the same code with a
  larger number - not built, nothing asks for it.
- **When it is written**: the windows move in steps of 16 cells when the camera is more than 12 cells from their
  middle (about every kilometre of travel for the fine one), and when the level's registry is swapped (a package
  that arrived: `home_add`). Then - not every frame - the lists and records are made (`fill_gpu_grid`: home's level
  90 us, 5 000 places 1.2 ms) and copied into the buffer with the frame's other uploads
  (`record_ground_shapes_upload`, a staging buffer a frame in flight, a barrier either side). The scene block is 5.9 KB
  smaller (`stamp_*` are gone from it).
- **Limits left**: a cell's list holds 255 shapes (its word's 8 bits; more are dropped, counted and warned), the
  buffer 262 144 vec4 of lists and records (4 MB, `kMaxV`: some 30 000 shapes within 26 km) - when that does not fit
  the coarse window is left out, then everything, with a warning. `Registry`'s own grid on the CPU is unchanged.
- **The CPU and the shader agree**: `Registry::ground_gpu` / `woods_gpu` are the shader's two functions line by line
  over the same words. Tests `[cells]` (`tests/test_world_places.cpp`): a made-up level of 400 shapes of every kind
  (flat, slope, sink, by-side blends, broken edges, woods, two outlines, order keys; a tenth of them hundreds of
  metres to kilometres wide), six cameras - 62 760 points, among them points ON cell borders of both windows and a
  float's step either side, corners of four cells, every tenth shape's box edges, and the fine window's edge - the
  cells' ground against the walk over all shapes (done there by registries of one place each, laid in order), to a
  millimetre; beyond the coarse window the land's. Home's level at the 23 750 points of the ground's print, four
  cameras: the cells' ground is the ground as drawn (and no 64 m cell of home holds more than 16 shapes); the print
  itself is unchanged (2073456741266315749). `[placeindex]`: 5 000 places - each has its ground in the cells, at
  most 6 in a 64 m cell.
- `VIBE_LOG_GROUND_SHAPES=1`: a line each time the windows are made - shapes, the camera's cell, the fullest cells,
  bytes, microseconds.

**Measured** on the AMD test machine (RX 9070 XT, FSR 3.1 path: the owner was playing on the main PC), a 2560 x 1440
window, the owner's settings with noon and clear weather pinned (render scale 0.5 -> the FSR floor, 77 %), the camera
held, 1 500 frames a run, the log's last `gpu-passes` line; three runs each, before (c31a3f4a) / after. ms:

| view | `terrain_hit` (the march; before -> after) | `w_terrain_ground` | sum of all passes |
|---|---|---|---|
| the beach, on the ground (4 shapes in the camera's cell) | 0.98 0.98 -> 0.84 0.84 | 1.13 1.12 -> 1.14 1.13 | 11.98 11.95 -> 11.79 11.77 |
| open country 5 km from home (no shape in its cell) | 1.66 1.66 1.64 -> 1.15 1.15 1.15 | 1.07 1.09 1.06 -> 1.01 1.01 1.01 | 15.17 15.17 15.07 -> 14.54 14.54 14.56 |
| the mall by the interchange | 1.23 1.19 1.20 -> 0.91 0.91 0.89 | 0.91 0.93 0.92 -> 0.89 0.89 0.90 | 9.76 9.74 9.74 -> 9.40 9.41 9.42 |
| the far view (125 m up over the mall, toward the beach and the horizon: the far march) | 1.46 1.46 1.46 -> 1.07 1.06 1.07 | 1.03 1.02 1.03 -> 0.95 0.94 0.95 | 9.53 9.55 9.59 -> 9.02 9.01 9.06 |
| flying, the eye at 330 m (the air bake on) | 3.51 3.54 3.51 -> 2.74 2.74 2.71 | 1.23 1.24 1.25 -> 1.07 1.07 1.07 | 10.79 10.83 10.87 -> 9.72 9.73 9.76 |
| the same, `VIBE_AIR_BAKE=0` | 3.50 3.52 3.51 -> 2.74 2.73 2.73 | 2.19 2.18 2.20 -> 1.89 1.89 1.90 | 11.77 11.77 11.84 -> 10.55 10.58 10.61 |
| `VIBE_BENCH_PLACES=5000`: the beach / open country / flying (one run each) | 0.99 / 1.67 / 3.59 -> 0.82 / 1.17 / 2.77 | 1.22 / 1.09 / 1.25 -> 1.19 / 1.00 / 1.07 | 12.11 / 15.20 / 10.97 -> 11.83 / 14.58 / 9.82 |

(The beach has two runs each: one run of each build stopped in its first second - a start-up stall on that machine that
the build BEFORE this change has too, at the same line of the log. `VIBE_HANG_DUMP` shows the main thread in the frame
generation library's present, inside the video driver: `amd_fidelityfx_framegeneration_vk.dll` -> `amdvlk64.dll`. Not
this step's; about one start in eight there.) Nowhere slower; the march
is 0.14 to 0.8 ms faster, most where it is longest (from the air: it paid the list's 37 box tests at every step, also
over open country - now a step outside every shape's cell is one look-up). The air bake still pays: the ground pass
1.07 ms with it, 1.89 without (1.24 / 2.19 before). With 5 000 places the cost is what it is with home's 37 (+0.0 to
0.1 ms in the sum): 5 037 of the level's 5 038 shapes are in the buffer (the one left out is `unseen`), at most 7 in
a 64 m cell and 10 in a 512 m cell, 647 KB; the build before had the nearest 40 and said "4997 ground shapes more than
the terrain shader's list holds". Making the windows: 0.09 ms for home, 1.2 ms for 5 000 places, about once a
kilometre travelled. Pictures `build/trshot/pkg_4_*_before.png` / `_after.png` (the same ground; from the air with
the bake on and off).

**On the owner's card** (the main PC, the upscaler he plays with, a hidden 1280 x 720 test window, his settings, noon
and clear weather pinned; ONE run a build that stands at each view for 3 000 frames - `VIBE_TEST_VIEWS`, below -
both builds at 5f47f41a; one reading a view, so only the terrain's own marks are compared: the sum moves by
0.3 ms between runs with the people and cars in view). ms, before -> after:

| view | `terrain_hit` | `w_terrain_ground` | sum |
|---|---|---|---|
| the beach | 0.22 -> 0.19 | 0.29 -> 0.29 | 4.03 .. 4.49 -> 3.99 .. 4.34 |
| open country | 0.80 -> 0.53 | 0.23 -> 0.21 | 4.63 -> 4.24 |
| the mall | 0.27 -> 0.22 | 0.24 -> 0.22 | 3.61 -> 4.00 (other passes: the terrain's marks are lower) |
| the far view | 0.88 -> 0.59 | 0.36 -> 0.31 | 4.74 -> 3.77 |
| flying at 330 m, the air bake on | 1.35 -> 1.15 | 0.53 -> 0.48 | 4.98 -> 4.66 |
| 5 000 places: the beach / open country / the far view / flying | 0.22 / 0.83 / 0.87 / 1.31 -> 0.18 / 0.55 / 0.63 / 1.26 | 0.30 / 0.22 / 0.74 / 0.53 -> 0.29 / 0.21 / 0.74 / 0.48 | 4.07 / 4.59 / 6.34 / 4.95 -> 4.28 / 4.27 / 6.08 / 4.80 |

The same picture as on the AMD card, smaller in a small window: the march is faster in every view, the ground pass
the same or a little faster, 5 000 places cost what 37 do. Not measured there: flying with `VIBE_AIR_BAKE=0`, and
more than one reading a view (the owner: fewer test runs).

`VIBE_TEST_VIEWS=<frames>:<x>,<y>,<z>,<yaw>,<pitch>/<x>,..` (new, `game_loop_test.cpp`): the held camera stands at
each view in turn for that many frames and the log has `[test] view <n> ends` followed by the passes' times - several
views measured in one run, without a cold start a view. NOTE for such a run: the terrain's full shader took three
minutes to compile on the first run after this change (the run ended before it was in use; the game waits for it at
exit and saves it) - measure on the run after.


**The baked ground's key is unchanged** (`terrain_bake_signature`): it never held the shapes. What is in the buffer
for a point does not depend on where the camera is (the same record through either window), so moving the windows
changes no baked texel; a package that arrives is told by its boxes as before (`regions_box_changed` ->
`terrain_bake_redraw`).

**The road junction records** (`highway::kJnMax` 32 in the scene block) are NOT moved to cells: it does not fall out
of this. The shapes' walk is one function (`wm_stamps`); the junctions are read in several loops of
`road_field.glsl` and `terrain_rm_noise_road.glsl` (`rm_highway`), each with its own use of a record (four vec4, the
metres along the road counted from the road field's reference). What it would take: a box a junction record (its
reach on the ground, from `highway.cpp`), the records in this buffer with a second word a cell (or a second cell
array, +131 KB), those loops rewritten to walk the cell's list, and the bake's junction key (`highway_jn_key.h`) kept
as it is. Worth doing when a level has more junctions than a view can afford at 0.2 ms each from the air; today the
loops stop at the first empty record.

## The police station and the prison (2026-12-13, agent "station")

The owner: "we need a police station near the residential area. Make a high quality one in Blender. With a police car
park. A prison as well. Connect it to the highway." It is a PLACE PACKAGE and nothing else: `levels/city/places/police_station/`
(a new asset folder: a release ships it), made by `tools/police_station/make_police_station.py`, read by the one loader.
No engine file names it but the map's row and `engine/police_station.h` (constants and the anchors' reader, for whoever
writes behaviour there). **No behaviour was written**: no police car parks there yet, nobody is booked.

- **Where** (`police.places`): the plot is x 1802 - 1912, z 2275 - 2435 (110 m east-west, 160 m north-south), its middle
  `at 1857 55 2355`, 190 m north of Shoreside's north edge, in the hollow between the south highway's ridge and the coast.
  Why there: the land between the highway and Shoreside itself falls 18 m in 130 m and holds Shoreside's road; west of
  the highway are hills of 80 - 95 m; south of Shoreside the land falls 10 m in 60 m. The hollow's floor is level within
  3 m over 160 x 90 m (50 - 53 m), its shoulders 57 - 60 m: ONE terrace at 55 m (cut 3 - 5 m at the two ends, fill 3 - 5 m
  in the middle), `blend 30`. It is clear of the power line to Shoreside's substation (the line's tower at 1770, 2390 is
  32 m west of the plot, the substation 52 m south), of every road, place and stream. Claims: `clear rocks 12`,
  `clear props 4`, `clear trees 8`, `woods 8 30`; under the slab the ground is sunk 40 cm (`police_station_paving`, tags
  `roadside` `paving`), the sidecar has one `pad` over the whole plot and a `nograss` box 40 cm wider - no grass, stone
  or tree on the paving.
- **The model** (`police.mesh`, 100 100 triangles in 36 zones with the perimeter fence of round 2; `police_far.mesh`, 260 triangles, drawn beyond 900 m and
  read from 6 km): designed with its road coming in from the design's south and TURNED by quarter turns to the world
  (`TURN = 3`: the road comes from the west; a box stays a box). The plot's spine road runs east from the road's end.
  *North half, the police station*: two storeys, 36 x 16 m - brick below, cladding above, a dark panelled entrance bay
  60 cm proud with the lit POLICE sign, a glazed front with its sliding doors standing open, a canopy on two posts, the
  blue lamp; window frames, sills, a plinth, a band course, parapet cappings, downpipes; on the roof a plant room, three
  air handlers, ducts, vents, a dish. The closed rooms' windows are material -7 (the shader's rooms). INSIDE (set `st_in`,
  drawn within 70 m - `zone`): the lobby with the booking desk (a counter with a glass screen and a hatch, two screens,
  chairs, cabinets), a waiting row of five seats, a notice board; a corridor with three holding cells (barred fronts,
  the barred doors standing open into the cell, a bunk, a steel toilet). A garage wing of three roller doors (shut) faces
  the car park. Before the station: a plaza with bollards, benches, the flagpole, the visitors' strip of nine bays
  (`parking.col` `bay`: parked cars of the loader, about half of them), a totem sign by the spine. Behind it: THE POLICE
  CAR PARK, fenced (welded mesh, three strands), ten marked and numbered bays, a sliding gate (open, on its rail) and a
  barrier (raised) on the spine, lamp posts, a 24 m lattice mast with dishes and a red lamp.
  *South half, the prison*: a wall 5.2 m high (buttresses every 8 m, a capping) with a mesh of 1.1 m and a razor coil
  on it, wall lamps outside; a gatehouse with a vehicle lock through it (both sliding gates open beside their portals,
  a barrier, a signal), a visitors' door; a cell block of two storeys with barred windows and a stair tower - INSIDE
  (set `pr_in`, within 70 m) its ground floor's lobby and a landing between two rows of four cells (double bunks, toilet,
  shelf, the barred doors open); a service block (kitchen, workshops); the exercise yard - a court with its lines (paint)
  and two hoops inside a 4 m fence, benches, a pull-up frame; two watch towers (a glazed cabin on a shaft, a railed
  deck, searchlights); five floodlight masts.
  Lamps: 36 `light` (night) and 24 `lightin` (rooms, by day too; `roomlights 70 100`). Markings are `police.paint`
  (64 items, one hatch). 440 colliders (fences and bars are `see`); `police_station.navtiles` baked by `vibe_navbake`.
- **THE ANCHORS** - the model's promise to the behaviour's author. Lines of `police.col`: `anchor <name> x y z yaw` in
  the place's frame (yaw in radians, forward = (sin yaw, ., -cos yaw)); `police_station::parse_anchors(text, place.at)` /
  `find` / `numbered` read them. World coordinates (x, z) and the way faced:

  | anchor | where | what |
  |---|---|---|
  | `police_bay_0` .. `9` | (1903.6, 2285.6) .. (1903.6, 2310.8), 2.8 m apart, facing east | the police cars' bays: the car's middle, nose in |
  | `garage_bay_0` .. `2` | (1873.0, 2296 / 2301 / 2306), facing west | before the three roller doors, nose to the door |
  | `entry_in` / `entry_out` | (1805.0, 2356.8) east / (1805.0, 2353.2) west | the two lanes where the public road ends |
  | `spine_station` / `spine_prison` / `spine_yard` | (1827 / 1859 / 1885, 2356.8) east | on the spine abreast of the turn to the forecourt / the prison's lane / the car park's gate |
  | `visitor_strip` | (1828.5, 2325.0) north | the aisle before the visitors' bays |
  | `yard_gate_in` / `yard_gate_out` | (1887.6, 2347.0) north / (1884.4, 2347.0) south | the car park's gateway, each lane |
  | `yard_lane_in` / `yard_lane_out` | (1887.6, 2331.0) north / (1884.4, 2331.0) south | 16 m inside the gate |
  | `station_door` / `station_lobby` | (1843.4, 2311.0) / (1846.6, 2311.0) east | outside the entrance, facing in / inside |
  | `booking_desk` / `booking_officer` | (1849.1, 2310.7) east / (1851.4, 2310.7) west | before the desk's hatch / behind it |
  | `station_cells_door` | (1846.3, 2317.8) south | the start of the cells' corridor |
  | `station_cell_0` .. `2` | (1849.1, 2318.7 / 2322.6 / 2326.4) west | in a holding cell, facing its door |
  | `station_release` | (1839.5, 2311.0) west | on the plaza |
  | `prison_gate` / `prison_gate_out` | (1860.2, 2363.0) south / (1862.8, 2363.0) north | before the vehicle lock, the lane in / out |
  | `prison_sally` / `prison_gate_inner` | (1861.5, 2372.0) / (1861.5, 2382.0) south | inside the lock / in the compound beyond it |
  | `prison_block_door` / `prison_block_lobby` | (1893.0, 2392.0) / (1893.0, 2394.2) south | the cell block's door / its lobby |
  | `prison_cell_0` .. `7` | (1889.7, 2396.7 .. 2409.5) east, (1896.3, 2396.7 .. 2409.5) west | in a cell, facing its door |
  | `prison_yard` / `prison_yard_gate` | (1830.0, 2382.5) / (1828.6, 2394.2) | the court's middle / the gap in its fence |
  | `prison_visitors_door` / `release` | (1868.1, 2364.3) / (1868.1, 2362.0) north | the gatehouse's door / where a freed prisoner stands, outside the wall |

  Heights: the pad is 55.06, asphalt 55.09, a floor 55.075. RULE: a new anchor of the script's is named in the header's
  list and in the test's (`[police_station]` counts them).
- **Its road** (`police.roads`, `police_station/access`, chainage 80 000): two narrow lanes (6 m) off the south highway
  at (1626.9, 2366.0), square for 22 m, a bend of 45 m radius, straight for its last 60 m into the middle of the plot's
  west edge at 55.09 m (`end 40`: a kEnd record). 173 m, 7.5 % on average, 9.8 % at its steepest (Shoreside's: 7.8 / 10.2).
  A T with a side-mouth record (the generic one of the packages' roads): the side road gives way (`road default`), the
  highway's edge line is broken across the mouth by the ground's rule, and it is the way to `dest police` ("Police",
  `name`: a board where one arrives). `vibe_roadbake` written (`home.roadnet`; `home.paint` unchanged), `--check`: the
  same network bit for bit; `--junctions --strict`: 34 arms, 0 break a limit - its side arm: 90 degrees, tightest bend
  45.3 m, straight 18 m, step 1.4 cm, signed; its end: step 1.2 cm. `kBuilderVersion` not bumped (the builder is as it
  was; a package's roads are in the bake's signature). No slip lane: it is a side road that stops at the highway, as
  Shoreside's and the depot's (rule 1 of the standard is for lanes that leave or join at speed).
- **The map**: `game/world_map.h` `Poi::Police` (a shield, dark blue; the last kind before `Count`), the place
  `police_station` is "Police station and prison", rank 1; the legend has it.
- **Tests** `[police_station]` (`tests/test_police_station.cpp`): the package loads and stands where the header says,
  one pad and a no-grass box over the plot; every promised anchor exists, once, on the paving (within 4 cm over the
  pad), inside the plot, a standing man there in no collider; every cell is closed in on three sides; the ten police
  bays, the three garage places and the visitors' bays hold a car's outline that touches no collider and no other bay;
  the road's file ends at the plot's edge and, from the shipped bake, both its arms keep the junction check. `[places]`:
  the plot joined the places made after the code's lists, the ground's print is the new one.
- **To make it again**: Blender `make_police_station.py`, `vibe_navbake levels/city/places/police_station`; after a change of
  `police.places` / `police.roads`: `vibe_roadbake`, then `--check` and `--junctions --strict`.
- **Open**: (1) the gates, barriers, roller doors and cell doors do not move - a gate that opens for a police car is
  code by the place's id, as `gates.cpp`'s booms; there are no hung doors (`.doors`): every doorway one walks through is
  an opening; (2) no people (no `nav` site: an NPC site sizes the network's tables) and no police cars on the bays;
  (3) the upper floors, the garage, the gatehouse's rooms and the east half of the cell block are closed volumes;
  (4) the traffic does not know the road (`commute` has no lane into it - nothing drives there by itself);
  (5) looked at in the game on the test PC only, with a build without the upscaler SDK at render scale 1.

### Round 2 (2026-12-13, agent "station"): a fence round the whole plot; a plot's asphalt mirrors more; `slab`

The owner: "put a nice fence around the police station and prison" and "more specular on the asphalt used around
building plots".

- **The perimeter fence** (`make_police_station.py perimeter()`; zones `pf_*`): round the WHOLE plot a metre inside its
  edge (the prison's wall and the car park's own fence stand inside it) - a dark steel palisade of 2.3 m on a concrete
  plinth of 25 cm: posts every 2.75 m, two rails, pointed pales 15 cm apart (`k_pal`, `nolod`;   drawn within 500 m - at 150 m their cut-off drew arcs along the fence; the far model has the plinth), heavier corner posts. Where
  the public road ends: A VEHICLE GATE of 8.4 m between brick piers with stone caps and a lamp each, its two leaves
  standing OPEN along the spine's edges, and A WALKERS' GATE of 1.6 m beside it (open) with pavers from it along the
  spine to the forecourt; a name board on the fence beside the gate (POLICE STATION / SHORESIDE PRISON). The visitors'
  strip is reached through the open gate as before. Colliders: one `see` box a run, the piers, the leaves (454 in all);
  the navmesh baked again. The sidecar says where it is: `pfence x0 z0 x1 z1 h` a run, `pgate <vehicle|walk> x y z yaw
  width` a gateway (the vehicle gate's middle is the road's end, (1803, 2355) in the world). ANCHORS UNCHANGED (50,
  the same names and places). Test `[police_station]` "the perimeter fence closes the plot ...": the runs lie on the
  rectangle, are solid every half metre, runs + gateways are the whole rectangle, both gateways are free across their
  width, the entry lanes drive through the vehicle gate a car's half width clear of its posts, no anchor is outside.
  100 100 triangles now (75 500 before; 21 000 of the fence's are the pales).
- **White letters are `k_text`, `nolod`** (the script's `text()`): among a zone's other white things the engine's coarser
  index levels folded the strokes - the gate board's second line read as scribble from 25 m. `k_letters` is `nolod` too.
- **The flag is cloth** (`sway_k_flag` / `sway_k_flag_w`: the loader's `sway_` rule, the wind's weight in uv.x as the
  beach's flags): as plain quads it was drawn as two crossing slivers.
- **`slab`: a package on its own slab is not pasted into the ground** (`engine/place_package.h`: the manifest's
  statement `slab`, or `clean` on one material; `LevelMesh::clean` -> `CastleMeshGpu::clean` -> `tex_params.w = -1`,
  the cars' own mark: `castle_mesh.cpp mesh_part_consts`). CAUSE of the green strips at the prison wall's foot and on
  the door at the end of the wing's landing: the paste into the ground (`shaders/ground_paste.glsl`) asks the ground's
  height and material UNDER a wall's foot - the baked ground round the camera, which does not know a paving's sink -
  and found the plot's hidden terrace 6 - 30 cm under every wall that stands on the slab: its 22 cm zone drew that
  ground's grass on the foot of every side face it does not take for a room (a roof overhead AND a wall within 8 m in
  front: the door at the end of a 17 m landing fails the second). A deeper sink (1 m, tried) changed nothing - the
  height it reads is not the sunk one. Every other paved package has the same strips where a wall meets its slab; they
  can say `slab` too (not done here: not looked at).
- **A PLOT'S ASPHALT MIRRORS MORE** (`shaders/road_mesh.glsl road_mesh_plot_gloss`; `VIBE_NO_PLOT_SHEEN=1`: as before).
  *How it is set*: asphalt on a mesh - an up-facing face of texture slots 32 / 38: this plot, the hospital's, the
  tower's, the houses', the service station's, the shopping centre's, Shoreside's streets, the airfield's aprons - is
  material 16: its colour, grain and GLOSS come from the ground's own road functions (`road_field.glsl rm_hw_asphalt`),
  the gloss goes to the lighting pass in the roughness channel (`0.70 - 0.45 x gloss`) and `road_sheen.glsl` makes the
  sun's glint and the sky's sheen from it. Away from every road a mesh's asphalt took the gloss "beyond a road's edge":
  the plain grain's 0.22 everywhere - the faintest a road has, evenly: a matt sheet. *Now*, away from roads, a plot's
  own gloss in world space: 0.37 on average - sheets of some 20 m and 4 m that are older or newer (+-0.07), soft
  wandering bands of some 3 m where cars run (up to +0.09), the stones' polished tops close by (+-0.05, gone by 25 m);
  never over 0.55 (roughness 0.45: road_sheen's sky share at grazing 0.30 - worn asphalt, no mirror). Nothing in it is
  finer than a pixel beyond 25 m: no sparkle, nothing for the temporal filters to crawl on. *Under a LAMP*: a road's
  asphalt takes no highlight from lamps (ground and mesh alike, so that they agree at a join); a plot's now does - the
  lamp's streak from the surface without its grain, as strong as the plot is smoother than the road's plain grain,
  capped at half the lamp's light (`deferred_lighting.frag`, the lamps' loop). Which pixels are a plot's travels in
  the LOWEST BIT of the roughness channel's ten (`road_plot_rough`), as the car paint's codes do.
  *The roads are as they were*: the ground draws them with its own functions (not touched), and a mesh's asphalt
  within 18 m of a road's line keeps the road's gloss (the plot's comes in between 18 and 36 m) - no step at a join.
  *Not asphalt*: the power station's roads are the CONCRETE set (slot 24, cast slabs with
  joints) lit as a plain mesh - left as they are; making them asphalt would change what they are.
- **Pictures** (the test PC, a build without the upscaler SDK, render scale 1; before = the same build with
  `VIBE_NO_PLOT_SHEEN=1`): `build/trshot/station2_*`.

## The police station's gameplay: cars that live there, its people, BUSTED (2026-12-13, agent "stationplay")

The owner: "police cars live at the station, people there, an arrest takes you to it" - and, for the arrest, "as in the
reference game": a caption, a fade, hours pass, you stand outside the station, weapons and some money gone, your car left
behind. Everything is made of the package's ANCHORS (`engine/police_station.h`); no coordinate of the place is in code.

- **Files.** `npc/station_fleet.h` (no engine types: the ways and bays made of the anchors, one car a bay, the shifts,
  the people's site text) - `npc/npc_station.cpp` (World::Impl's part: the police cars' `depot` states) -
  `game/custody.h` (the arrest's rules and its run) - `vk_engine/people/custody_world.cpp` (the game's side: the anchors
  found by the package's `res::` name, `police_station_setup` before populate, the arrest, the HUD's data, the hooks) -
  `assets/police/station_people.nav` (a NEW asset folder: a release ships it). Tests `[station_play]`, `[custody]`.
- **The cars** (`npc::World::set_police_station`, `station::Setup`): four police cars more are made standing in the bays
  (open bays 1, 4, 7; every third in a garage place), each with its officer; made before the added sites' people (the world is full at npc::kMaxAgents: whoever is made last is left out). Every police car
  (the traffic's two, the hunt's, these four) has a `depot` state: 0 on its beat - 1 on its way home (THE POLICE OFF THE
  COURSE's own call without a siren; `route_off_course` adds the plot's way into its bay to the road's way:
  `depot_add_way`) - 2 on the plot - 3 in its bay (`call_route` 8) - 4 backing out (9; the rear axle follows
  `station::way_back`) - 5 driving out (10; `station::way_out`, then by the roads to its beat - `call_route` 4 - or to a
  call - 2). A patrol lasts 5 - 9 minutes (`station::patrol_s`, by the car's number), a rest 3.3 - 7 (`rest_s`); after a
  call a car drives home at the next chance (`depot_due`). A bay is asked for BEFORE a car sets out (`station::Bays`:
  one car a bay) and given back when it has left the plot. `police_units` says a car in its bay is able: the hunt takes
  the nearest unit, so near the station they come from it (`police_send` on a car in its bay: it backs out and leaves
  through the gate with its siren). On the plot a car answers no call and is not stopped or moved by the hunt.
  THE WAYS: `in` = entry_in, spine_station, spine_prison, the corner into the gateway, yard_gate_in, yard_lane_in, then
  on to abreast of the bay and a quarter turn into it (6.5 m); `way_back` = straight back along the bay's line and an
  eighth of a turn (5.5 m) so that it ends beside the lanes, clear of the lane in - the same 3.5 m of room north of every
  bay (the fence is 6.6 m from bay 0); `way_out` = over to yard_lane_out, yard_gate_out, the corner on to the spine's
  other lane, entry_out. RULES: every metre is `step_route`'s driving (what is on its way is followed or waited for,
  the guard has the last word - no ghosting); the test holds every way of every bay to the package's colliders (a car's
  outline every 0.4 m), to the plot, to both gate anchors and to a turning circle over 4.2 m. Whoever moves an anchor
  gets a failing test, not a car in a fence.
- **The people**: the site `assets/police/station_people.nav` IS `station::site_text(anchors)` - `[station_play][people]`
  compares the file to it and `VIBE_WRITE_STATION_NAV=1` on the unit tests writes it again (a file, not text given at
  start-up, because the headless server's level reads sites by path and the navmesh is switched on per file). Its kinds
  (`npc.cpp` populate, `npc_people.cpp` think_zone): `cop_desk` the booking officer, `cop_post` three prison guards,
  `cop_walk` where two officers on their rounds stop (door, lobby, desk, cells' door, car park, plaza) - role `Copper`:
  the police uniform (`npc.h is_police`), so wanted_world.cpp treats them as officers on foot (they warn, arrest, fire);
  `inmate` six places in the yard for four inmates by day (07:30 - 19:00; in a cell at night), `inmate_cell` two who keep
  to their cells - role `Inmate`, dressed as `Dress::Technician` (work clothes: there is no prison uniform); `watch`
  three places for two visitors. They walk by the package's navmesh (`nav_glue.cpp`). 14 people + 4 cars + 4 officers:
  `npc::kMaxAgents` 429 -> 451, **protocol 59**.
- **BUSTED** (`game/custody.h`): the host decides where he wakes up (`decide`: the station's plaza `station_release`;
  from four stars `release` outside the prison's wall) and tells his machine (`net::Event::Custody`, the host's word
  only). His machine runs `custody::Run`: BUSTED 2.6 s (keys taken, the picture dimmed grey, the caption) - fade - a
  5 s look at the booking desk, facing the officer, his line as text - put outside, black 1 s, fade in. On release
  the fine is 10 % of his money, capped at $1000. Six hours pass in solo play. His car, when
  it stands in a lane, is reported to the recovery trucks as soon as he is gone (`tow_yard_hurry`; the authority's own
  player - a client's car waits the tow yard's two minutes). Nobody is kept: no cell time, no skip, no escape rule.
  Without the package (or `VIBE_NO_STATION_PLAY=1`) the player pays the fine on the spot.
- **Inventory loss** (2026-12-17). Arrest, including a fine on the spot, and death clear the affected player's
  weapons, ammunition, tablet and flashlight. Reloading stops immediately. The wallet follows the existing fine
  rules. `Resume` records the empty inventory with the rest of the solo checkpoint. Release and Continue keep it
  empty. Restart and a fresh Free Roam give the player starter equipment.
  The [AR glasses](vehicles.md#vehicle-access-through-ar) keep their on/off state through death and arrest.
  The grave accent key works even when the player resumes with an empty inventory.
- **Hooks**: `VIBE_TEST_ARREST=<frame>[,<stars>]`, `VIBE_STATION_TOUR=1` (one run, eight pictures), `VIBE_LOG_STATION=1`,
  `VIBE_NO_STATION_PLAY=1`, `VIBE_WRITE_STATION_NAV=1` (unit tests).
- **Open issues** include the caption's grey veil, the text-only booking dialogue, the headless server's missing
  fleet origin, static gates and barriers, inmate uniforms, delayed towing for clients and abrupt transfers
  to the station as seen by other players.

### Police station weapons

The MR-7, service pistol and Rook sit on the filing cabinets behind reception. Walk around the end of the
counter, look at a stand and press Use (E by default). Each gun comes with a full magazine. The stand empties
for this player. The weapon bar and wheel show only owned items. The story starts without the standard kit.
Death or arrest clears the inventory and restocks the stands. Continue restores the collected guns and the
corresponding empty stands from the solo checkpoint.

`engine/police_station.h` defines the stands and the reach test in station coordinates. `places/props.cpp`
draws the existing gun meshes on the stands within 18 metres. `people/custody_world.cpp` uses the same
target for the prompt and the interaction. `game/inventory.h` records a player's starter kit and station
pickups. The optional fields in `game/resume.h` accept older saves.

## The tower's inside: working lifts, floor 33, Ritler's apartment (2026-12-13, agent "station")

The owner (the story's intro): "He steps out of the bus. Walks into the skyscraper. Takes the elevator to a mid level
floor and enters his apartment." - and "the tower as home". All of it is the place package `levels/city/places/tower`
(`tools/tower/make_tower.py`, which now runs `tools/tower/tower_inside.py`), one small behaviour file and one header.

- **What was there**: a 288 m shell (72 floors of 4 m, 46 m across narrowing to 36 m, TURNED 0.6 degrees a floor) of
  shader windows (material -7: nothing behind a pane); a lobby of one room 44 x 44 x 11 m - desk, onyx wall, lounges,
  automatic sliding doors -, six lift fronts painted on one solid block; plaza and car park. Nothing above 12 m.
- **The lobby's lifts** (`tower_inside.py lobby_core`): the core is the block behind and, before it, a slab 2.6 m deep
  the six fronts are cut in. Every front has REAL doors now - pairs of the door kit's new leaf `lift` (brushed steel,
  no handle, no glass: `tools/doors/make_doors.py d_lift`; `levels/city/doors/kit.mesh` gained it, nothing else in the kit
  changed). Four fronts are out of service: a locked pair, a dark recess of half a metre behind. Two - either side of
  the desk, shafts 2 and 3 - are working lifts: a car (steel panels, a mirror, a handrail, a lit ceiling, a floor
  indicator, the buttons' panel), a landing pair and a car pair of leaves. Plus a MAIL WALL (5 x 8 brass boxes) on the
  core's face north of the lifts, a brass inlay before each bank, lit call buttons on the two in service.
- **Floor 33** (132.0 m over the lobby's slab; the facade there is turned 18 degrees): built SQUARE TO THE WORLD inside
  the turned plate, because colliders are boxes - a lift hall north-south before the two lifts, a corridor east from
  its north end, eight more doors (three flats on the hall, two on the corridor, a stair door, a service door, the
  flat's bathroom: all LOCKED - nothing is built behind them), carpet, panelled walls, lit ceiling panels, brass
  numbers 3301 .. 3306. **Ritler's apartment (3304)**: 12.4 m wide between two of the facade's posts on the NORTH
  face - the face looks 18 degrees west of north: over the whole island toward the castle, the sea to its right -,
  6.8 to 10.8 m deep, 3.6 m high: five bays (13 m) of REAL GLASS in the facade's own plane (`make_tower.py shaft`:
  those five panes of floor 33 are `g_glass`, not the shader's), a sill along it; a kitchen corner (an L of cabinets,
  stone top, hob, sink, a tall fridge, a bar with two stools and three pendants), a television, sofa, low table,
  armchair, floor lamp, a dining table with two chairs, the desk at the window with its lamp, the bed with a night
  table, a wardrobe, the bathroom (a closed room, its door locked), warm lamps (`g_a_lampw`, 11 room lamps). The
  sleep system's `bed` line is there: E at the bed sleeps.
- **How it is drawn** (the tower's far look and cost do not change): `hall.*` (the hall, the corridor, the two upper
  cars) is drawn within 60 m of its box, `apt.*` (the furniture) within 90 m (`tower.col` `zone`). The apartment's
  SHELL - floor, ceiling, three walls, the sill: 20 triangles - has no set: it is what the five panes show from
  outside at any distance the model is drawn at, and its materials take the rooms' warm light at night (`night room`).
  The far model (`tower_far.mesh`) is as it was.
- **THE LIFT IS TWO CARS, NOT A MOVING ONE** (`engine/tower.h`: the rule, `tower::step`, tested; `levels/city/code/tower.cpp`:
  who feeds it). A working shaft has a car at the lobby and a car at floor 33, one plan, 132.000 m apart. Whoever
  stands in a car when its doors have shut (after they were open once: `armed`) is carried: 0.6 s shut, 6 s "ride"
  (a line on the HUD), then the game puts him at the same spot of the other car and presses the key at its doors.
  Stay in until they shut again and it goes back. Each machine carries ITS OWN player (two in one car both go);
  nothing new goes over the wire - the leaves are the door system's (host-decided, replicated as every door), the
  player's place is his own: **no protocol change**. The authority gives a stop's four leaves one wish (the door
  system moves each leaf by itself: the key at one leaf, a leaf that shuts itself after 5 s). FREE PLAY: E at a lift's
  doors opens them (that is the call), walk in, wait. A SCENE: `tower_lift_press(tower::kStoryShaft, 0)`, walk to
  `lift_car`, wait until `tower_lift_at()` is 1 and not riding, walk `floor_lift` -> `corridor_1..3` ->
  `apartment_door` -> `apartment_inside`. NPCs do not ride.
  *What a truly moving car would take* (not built, not faked): a collider that moves and carries - the level's
  colliders are static boxes, `platform_carry.h` carries on vehicle bodies only - for the player, NPCs and bodies; a
  shaft with doors on the floors between; the car's place shared between machines (a protocol change).
  *Added 2026-12-13 ("tower2")*: the hum, the indicators that count, buttons one presses - "The lifts' signs, buttons
  and hum" below.
- **THE ANCHORS** (`tower.col`: `anchor <name> x y z yaw`, the place's frame - add the place's `at` (1768, 66, 4096);
  `tower::parse_anchors` / `find`; yaw in radians, forward = (sin yaw, ., -cos yaw)). In the place's frame (x, y, z):

  | anchor | place's frame | faces |
  |---|---|---|
  | `lobby_door` / `lobby_inside` | (-26.8, 0.20, 0) / (-32.0, 0.22, 0) | west |
  | `lobby_desk` / `lobby_mail` | (-54.7, 0.22, 0) / (-58.5, 0.22, -21.3) | west |
  | `lobby_lift` / `lobby_lift_b` | (-58.4, 0.22, -11.4) / (-58.4, 0.22, 9.2) | west |
  | `lift_car` / `lift_car_b` | (-61.35, 0.22, -11.4) / (-61.35, 0.22, 9.2) | east |
  | `floor_car` / `floor_car_b` | (-61.35, 132.22, -11.4) / (-61.35, 132.22, 9.2) | east |
  | `floor_lift` / `floor_lift_b` | (-58.4, 132.22, -11.4) / (-58.4, 132.22, 9.2) | west |
  | `corridor_1` / `corridor_2` / `corridor_3` | (-57.8 / -55.5 / -54.0, 132.22, -11.6) | east, east, north |
  | `apartment_door` / `apartment_inside` | (-54.0, 132.22, -12.6) / (-54.0, 132.22, -15.2) | north |
  | `apartment_spawn` | (-53.6, 132.22, -16.8) | north |
  | `apartment_window` | (-50.1, 132.22, -22.5) | 18 degrees west of north, out of the glass |
  | `apartment_bed` / `apartment_desk` / `apartment_sofa` | (-49.1, 132.22, -19.8) / (-53.4, 132.22, -19.9) / (-55.8, 132.22, -18.6) | east / north / west |

  The story's lift is shaft 3 (`tower::kStoryShaft`; the `_b` names are shaft 2). `tower.col` also has `lift <shaft>
  <stop> x y z` (a car's middle) and the `bed`.
- **Home** (`levels/city/code/tower.cpp tower_home`): the setting `home_tower = 1` (the settings file; off by default - the spawn
  does not change silently) makes "Reset" (`reset_player`) put the player at `apartment_spawn`; the hook
  `VIBE_HOME=tower` starts a run there.
- **Hooks**: `VIBE_HOME=tower`, `VIBE_LOG_TOWER=1` (every step of a ride), `VIBE_TEST_LIFT=<frame>` (the player is put
  in the story's car at the lobby and its doors are opened: they shut, he rides).
- **Tests** `[tower]` (`tests/test_tower.cpp`): every anchor exists once, on a floor (a collider's top or a pad), a
  standing man there in no collider, the upper ones on floor 33; the window anchor looks north with glass before it;
  the doors' file through the manifest's `doors` line - 2 automatic entrance leaves, 8 locked lift leaves, 16 working
  ones (four at each car's front, on the car's floor, a pair that meets in the middle),   floor 33 between `apartment_door` and `apartment_inside`; a shaft's two cars in one plan, 132 m apart; the ride's
  rule step by step; and ON THE BAKED NAVMESH a path entrance -> desk, entrance -> lift, into the car, and car ->
  landing -> corridor -> door -> flat -> window / bed / desk, each on one floor.
- **Scene cues** (`levels/city/code/tower.cpp`): `tower_cue("lobby_lift" | "lift_car" | "floor_lift" | "floor_car" | "apartment_door", open)`
  opens or shuts by name (the authority sets the leaves' wish; a client presses the key where they differ). And a
  scene's STANDING ACTOR (the player's body in a scene: `story_player_seat` + `story_player_stands`, as the automatic
  doors take him since the intro's round 3) is a cue by himself: within 2.4 m before a lift's doors they open, once he
  stands in the car they shut on him, his flat's door opens within 1.8 m and shuts when he is 2.6 m past it.
- **The lobby's core wall, "black speckle"** (the story session's crop): two causes were there, both removed, neither
  SEEN to be the one. (1) The lounge's plant pot on the lifts' side stood on the line from the lounge's lamps to the
  lift fronts: its leaves' shadow, one lamp ray a pixel, lies on that wall as black flakes in an upright band - the
  pot now stands 4.6 m toward the side glass (`make_tower.py`). (2) The paste into the ground took the lobby for
  outdoors (its ceiling is 11 m up; the rule asks a roof within 4 m) and laid the hidden ground's earth on the walls'
  feet: the package says `slab` now. My own lobby pictures (no fill light) showed no black flakes before either change.
- **The duffel bag** (`tools/props/make_duffel.py` -> `assets/props/duffel/`: `duffel.mesh`, 758 triangles, and
  `duffel.txt` - size, colours, `grip` the hand-carry point over the two handles with the hand's axis and up, `rest`
  its height set down, `strap` the shoulder strap's rings). A MODEL AND ITS DATA ONLY: nothing draws it yet. Giving,
  carrying and dropping it is the carry system's (`npc_world.cpp carry`: things in hands are built from boxes and
  cylinders there, held by the animator's hold layer) and the scene body's - not wired in this round.
- **To make it again**: Blender `tools/doors/make_doors.py` (only when the kit changes; write its files with LF),
  Blender `tools/tower/make_tower.py` (`TOWER_PREVIEW=<folder>`: pictures of the inside), `vibe_navbake
  levels/city/places/tower`. `make_tower.py`'s output folder was the deleted `assets/tower`: it is the package now.
- **The lifts' signs, buttons and hum (2026-12-13, agent "tower2")** (`engine/tower.h` the rules, tested; `levels/city/code/tower.cpp`;
  `engine/lift_synth.h`). `tower.col` gains `liftsign <shaft> <stop> <kind> x y z nx nz w h` (an indicator's face: 0 over
  the landing doors, 1 over the car's doors inside, 2 the car's panel) and `liftbtn <shaft> <stop> <kind> <floor> x y z nx
  nz` (0 a landing's call plate, 1 a panel button; floor: the stop it asks for, -1 not served), written by
  `tower_inside.py`. INDICATORS: seven-segment glyphs in amber (built once as small lit parts: per sign the tens "1".."3",
  the units "L", "0".."9", two arrows - three drawn at most, within 30 m on the same floor: `tower_parts`, chained from
  `signals_parts`). They show where the shaft's car "is" (the stop whose doors opened last) and COUNT during a ride -
  this machine's own ride, or a scene's (the actor's car shut on him: `scene_car`; the indicators, the hum and the parts
  go on while a scene plays, only the ride itself is not the player's then - round 8's rule). `tower::ride_floor`:
  still for the first and last second, the floors evenly between. BUTTONS: the one the eye aims at within 1.6 m
  (`tower::pick_button`), E presses it (`tower_use`, before the doors in game_loop.cpp's chain; its prompt in
  `tower_hud`, the doors' prompt gives way): a call opens that stop's doors; in the car the other floor's shuts them and
  the car leaves once they stand shut (also when he came in through shut doors), its own floor's opens them; the two
  middle buttons say NOT IN SERVICE. "L" and "33" are lit labels beside the panel's buttons. No buttons in a scene.
  HUM: a stream of the world's sound while riding (motor 50 - 58 Hz with harmonics, the shaft's air rising with speed),
  eased in and out; a chime (the beep) on arrival, a click per button. Nothing new on the wire.
- **Button anchors, a finger's press and the buttons' lights (2026-12-13, agent "press")** (`engine/tower.h`,
  `levels/city/code/tower.cpp`, `engine/press_motion.h`; tests `[press]`). `tower.col` gains `button <name> x y z nx ny nz` - a point
  on a button's face and its outward normal, on the story lift's (shaft 3) `liftbtn` faces: `lobby_call` (-59.921 1.180
  -12.860, n +x), `car_button_L` / `car_button_33` (-60.460 1.280 / 1.640 -10.369, n -z), `floor_call` (-59.921 133.180
  -12.860), `car33_button_L` / `car33_button_33` (-60.460 133.280 / 133.640 -10.369). Added BY HAND at the file's end:
  `tower_inside.py` does not write them yet - a regenerated `tower.col` must keep them (or the script must emit them).
  Readers `tower::parse_button_anchors`, `find_button`, `button_of` (the `liftbtn` an anchor sits on), `press_spot` (where
  to stand: 0.42 m out, 0.22 m to the button's left, facing it). `tower_press(name)` (a scene's finger) and E
  (`tower_use`) both go to `tower_button(i, by_scene)`: the same doors as before, and the button LIGHTS (`tower::Lamp`: an
  amber square over its face, one part per button, `tower_parts`): a call (or a car's own-floor button) goes out when its
  stop's doors stand open, a car's other-floor button when the ride it started is over (seen riding, then not), at most
  20 s. In a scene the car button also starts the indicators' ride (`scene_car`). A scene that has any `press` for the
  player's body takes the story lift's doors off his proximity cue (no open within 2.4 m, no shut as he comes in): the
  buttons open and shut them. Free play: E lights the button; the press motion is not played for E (not done).
- **A ride of any length; cued doors hold (2026-12-14, agent "press2")** (`engine/tower.h`, `levels/city/code/tower.cpp`; tests
  `[press2]`). `tower::ride_floor(from, to, t, len)`: the still ends are a sixth of the ride (1 s of the 6 s one), the
  counting scaled between, so the indicator shows the target floor on arrival. A scene's ride is as long as the scene
  says: from the actor's car shutting on him to his next placing act (`st::next_place_in`, `story_player_next_place`;
  the intro's 83.4 -> 86.0 is 2.6 s, it counted 19 .. 27 before); at its end the shaft "is" at the other stop. A DOOR
  CUED BY NAME (`tower_cue`, `act t door <name> open|close`) now holds against the actor's nearness rule
  (`tower::DoorCue`, `door_rule`): a cued open until he has come within reach and gone past (the flat: 1.8 / 2.6 m; a
  lift's doors: 2.4 / 3.0 m from the car's front) or a cued close; a cued close until a cued open or until he has gone
  beyond reach and comes back. Before, the flat door cued open at 91.4 with him 3 m off was shut again the next frame.
  The cues are cleared when the scene ends.
- **Speckle on metal, measured (tower2, AMD / FSR path)**: the highlight-through-the-filter change above did not visibly
  change the lift (pictures `build/trshot/tower2_day_1` vs `tower2_old_day_1`); the larger part is the ONE GLOSSY
  REFLECTION RAY a pixel (`deferred_lighting.frag`, "Ray-traced glossy reflections"), which only Ray Reconstruction
  denoises. On the path without RR it now takes stratified values (the lamps' golden-ratio IGN, not white noise) and a
  roughness-aware firefly hold (a sample above 4 x the spot's own light - bounce + ambient - is held there from roughness
  0.25 up; mirrors under 0.08 untouched): the grain is finer and weaker (`tower2_after_day_1`), NOT gone. What would end it:
  a specular denoiser for the non-RR path (a temporal accumulation of the reflection, as the GI's), not built.
- **The white band in the window view (tower2, measured, NOT fixed)**: it is the SKY, not the glass, the facade or the
  clouds - the same band shows from the car park at ground level (`tower2_old_day_8`) and with the clouds off
  (`tower2_nocl_*`); its pixels are clipped (255, 255, 255) and the blue channel is already at 254 twelve degrees up: the
  last few degrees over the horizon pass the tone curve's white at the fixed exposure the owner plays with. From the ground
  hills and trees hide it; from floor 33 nothing does. A luminance roll-off of the sky in `compose.frag atmo_sky` was
  tried and changed nothing in the picture (so the clipping comes after it: exposure / local tone mapping / the FSR path's
  sky fill) - taken out again. FOUND AND FIXED (2026-12-13, agent "render"): it is the HDR10 OUTPUT (`hdr_output = 1`, the
  owner's setting; compose.frag's HDR branch), not the sky, the exposure or a pass before - "The sky is not an HDR highlight"
  below.
- **The sky is not an HDR highlight (2026-12-13, agent "render").** compose.frag's HDR10 branch expands the SDR picture's
  highlights toward the display peak, y / (1 - (1 - 1 / P) y^4) on luminance (P = peak / paper: 1000 / 200 = 5). It is meant
  for lamps, glints and the sun; the clear sky over the horizon sits at y 0.85 - 0.97 of the SDR curve, a broad smooth area
  whose channels are already at 1, and came out at 2 - 5 x paper white: one flat white band of several hundred nits over the
  last ten degrees. The screenshots (screenshot.cpp: paper-relative, clipped above paper white) showed it as (255, 255, 255).
  Why nothing upstream changed it: every edit before the tone curve only moved values the expansion then pushed over the
  peak anyway (and a stage probe in compose's 8-bit branch never ran: the HDR branch returns before it). Now the sky's share of
  a pixel keeps its SDR grading (P = 1, paper-relative); only the sun and the glow within ~6 degrees of it are expanded.
  Geometry, SDR output and the sun are unchanged. Pictures `build/trshot/render_sky_before_*` / `render_sky_after_*` (car
  park and floor 33, noon and low sun, AMD PC, the owner's settings in the first person), `render_sky_after_sdr_*` (SDR).
  Cost: none measurable (a dot product for sky pixels).
- **The car's ceiling** (the story's wish, round 8: it bloomed over the actor's head): the panel is `g_l_ceil` (a third
  of `g_light`'s glow, a smaller diffuser) and its lamp 0.6 instead of 0.9.
- **The apartment furnished (tower2)**: upholstery is SCULPTED (`soft` in `tower_inside.py`: rounded rings under a
  subdivision - swelling cushions, a leaning back) - the sofa (base, arms, back, two seat and two back cushions, scatter
  cushions, legs), the armchair the same, the bed (frame on legs, an upholstered headboard, a mattress, a duvet over the
  sides, the sheet folded back, pillows, a throw), dining chairs with soft seats; rugs with a woven border and fringes;
  a plant in a pot by the window (its own leaves, a collider: the navmesh was baked again); three pictures; pleated
  curtains at both ends of the glass on a rail; the kitchen's cabinet doors and handles, a splashback, an oven under the
  hob, the hob's rings, a tap with a spout, the fridge's two doors and handles, a kettle, a board, a bowl of fruit. New
  materials in `place.pkg` (`g_a_head`, `g_a_cushion*`, `g_a_throw`, `g_a_rug2`, `g_a_curtain`, `g_a_pot`, `g_plant*`,
  `g_a_canvas`, `g_a_art1..3`, `g_a_oven`, `g_l_ceil`). The `apt` set went from ~3.0 k to ~15 k triangles, still drawn
  within 90 m only; the colliders are the boxes they were (+ the pot).
- **Round 3 (2026-12-13, agent "tower3")**. The owner: "from outside Ritler's room looks different than the others. It's
  illuminated also in day. Make other rooms also visible" and "make the corridor on floor 33 much more highly detailed".
  - *His window by day*: the apartment's lamps were `lightin` lamps of a `roomlights .. day` package - on by day - and its
    shades glowed by day (`g_a_lampw ... day`). New sidecar word `lightin .. night` (`place_package::RoomLamp::night_only`,
    tests `[package]`; `pkg_stream_room_lights` skips such a lamp while `P.night < 0.5`): the apartment's eight lamps carry
    it, its shades are night-lit only. Its five panes are `g_t_glass` (a `-3` pane tinted by `glass_shade` to three
    quarters, near `interior_window.glsl kIwGlassT`) instead of the lobby's clear `g_glass`. Frames and fins were already
    the facade's own.
  - *The other rooms* (`shaders/interior_window.glsl`): floors 3..14 offices, 15+ flats (one floor in five stays
    offices). A flat's room is a living room, a bedroom or a kitchen-diner by its hash: back-wall furnishing (TV and
    cabinet, headboard and pictures, kitchen runs), boards and a rug, downlights, a picture or a wardrobe on a side
    wall, and furniture as planes parallel to the glass (sofa back, armchair, floor lamp; bed foot, bedside lamp; table,
    chairs, pendant; plants by the glass) that parallax against the walls. Curtains (pleated, some half drawn), sheers,
    office blinds. Light: by day the daylight falls off from the glass inward, lamps on in 4 %; at night a third of the
    flats and a fifth of the offices are lit, each by its lamp's pool (fall-off from the lamp's spot in the box), a few
    dark living rooms have a TV's blue light. `interior_window_room_mean` (the far fade and the far card) follows.
  - *The corridor* (`tower_inside.py corridor_detail`, set `hall`, within 60 m): skirting, oak wainscot with stiles,
    mouldings and a chair rail, casings, peepholes and bell pushes at the flats' doors, a cove with a line of light,
    16 downlights with REAL spot lamps (`lightin .. spot 0 -1 0 28 62`, replacing the seven flush panels), 11 brass
    sconces (small lamps), a red runner with a gold border, six pictures, a console with a lamp, the lift hall's bench
    (the mirror was there), four planted pots (`pot` lines: garden.h), an extinguisher cabinet, an exit sign over the
    stair door. No window at the corridor's end: both ends are neighbours' flats. `hall` grew by ~15 k triangles;
    new materials `g_h_*` in place.pkg. Navmesh rebaked (bench, pots, console).
  - Test hook: `VIBE_TEST_VIEWS` takes a sixth number per view, the clock's hour there (day, dusk, night in one run).
  - *Round 3b (2026-12-14, "tower3b")*: a sidecar `lightin` that lies inside a `zone` box is lit only while that zone is
    drawn (`package_stream.cpp` `room_light_zone`, `room_light_shown`; every package, both the day and the night lamp
    paths) - before, a package's room lamps were in the lamp list within `roomlights`' 110 m of the WHOLE plot. The
    corridor has 9 real downlights (spot 34/72 deg, 0.9) out of 16 lenses; the sconces and the console lamp are lit shades
    only. The tower's `roomlights` is no longer `day`: at night the lamps stay room lamps (spots, through the lamp-shadow
    filter) instead of low lanterns, which had left the corridor's carpet grainy. `hall.g_ceiling` is pale (the lobby's
    dark ceiling read black over the corridor by day). The facade's lit-window lights (`render/lights.cpp`) follow the
    shader's new rule (a third of the flats, a fifth of the offices). `tower_inside.py` writes the story lift's six
    `button` anchors (agent "press" placed them by hand). Measured on the RX 9070 XT, 1280 x 720, against a965cc61, per
    view: plaza 11.90 -> 11.59 ms, 2 km 11.81 -> 11.70, corridor 11.80 -> 11.56, apartment (day) 11.74 -> 11.62.
  - `tower_far.mesh` was NOT made again: glass is never in a far stand-in, and `vibe_placepack --far` now takes the
    interiors' sets in too (+20 k triangles never seen from 1 km) - a set filter in placepack is the open item.
  - *Light round (2026-12-14, "towerlight")*: two new last words for a sidecar's `lightin .. spot ..` (`place_package.h`
    RoomLamp, `package_stream.cpp pkg_stream_room_lights`, `state/lights.h light_list_add_room_spot`; tests `[package]`):
    **`sky`** - A WINDOW'S SKY LIGHT (a sky portal): on by day only, scaled by (1 - the package's night factor), the sky's
    hue (`sky_portal_tint`: 60 % of the way from the room white to the sky colour, same luminance), a source 0.5 m round
    (soft shadows), shadowed through the lamp filter like any lamp. The apartment has five, one 40 cm inside each bay at
    135.2 m, aimed into the room and down (0.25, -0.6, 0.76), cone 45/80 deg, strength 0.8; its five recessed ceiling
    lamps are no longer `night` (on by day too). Before, by day the flat was lit by the few bounce rays that found the
    window: a cave at normal exposure. **`wash`** - A COVE'S WASH: the spot is a light SPRITE (unshadowed, diffuse,
    summed exactly - no shadow ray, no pick, no grain); 18 under the hall's and corridor's cove (0.3, aimed up and in,
    60/85 deg) light the ceiling, which read dark by day and night. Cost (RTX 4080, no upscaler, 1280 x 720,
    `deferred_lighting_main`): apartment by day 1.72 - 1.95 ms, corridor 1.62 - 1.84 ms; RX 9070 XT, FSR: apartment by day 3.05 -> 4.27 ms, corridor by day 3.48 -> 4.02, at night 5.35 -> 5.29, lobby 4.69 -> 4.61 (one run each). Pictures
    `build/trshot/towerlight_nvb_*` (before) / `towerlight_nva_*` (after), `towerlight_amdb_*` / `towerlight_amda_*`.
    **The lobby core's black speckle (round 2, "towerlight2")**: it lay in the glossy core's highlight lobes of the
    chandeliers' lamps (stretched vertically - the story's Ray Reconstruction picture showed bands). Found by switching
    terms in one run (shader hot reload between views, RR path): it stays with the lamps' shadow rays off, with the
    reflection ray replaced by its gradient and with the reflection's self-lit hits off; it goes with the lamps'
    HIGHLIGHT off. The cause: the light pick (`light_list.glsl vl_weight`) weighed every lamp by a fixed lobe (diffuse +
    0.04 x GGX of alpha^2 0.09) - on a dark glossy surface (albedo ~0.25) the chandeliers' highlights are most of what
    it shows of them, but they were weighed as diffuse light: those lamps fell to the pick of "the rest" (one pixel in a
    few, scaled up, capped) - lit and black pixels. Now (`VL_SPEC_LOBE`, defined in `deferred_lighting.frag` and
    `light_vis_pick.comp` only - the ground's and the fog's text is unchanged) the weight is the pixel's own lobe from
    the G-buffer (`vl_lobe_from_gbuffer`: diffuse albedo, F0, roughness^4 floored at 0.01; plain lit surfaces - not
    the ground, people, car paint, signs, brushed metal, leaves): lamp luminance x (N.L x albedo / pi + F0 x D / (4 N.V)).
    The highlights' lamps are now the exactly shaded ones where they are bright. Both passes call the same function (the
    pick's stored weight is divided by it at the taking pixel). Bounce and reflection hits keep the fixed lobe
    (`vl_lobe_off`). Clean on both paths: `build/trshot/towerlight_r2nv_1` (before, RR) / `towerlight2_nv_1`, `_3`
    (after, RR), `towerlight2_amd_1` (FSR). Cost: lobby `deferred_lighting_main` 0.49 -> 0.49 ms (RTX 4080, RR), 4.69 ->
    4.41 (RX 9070 XT).
    The plaster (`world_textures.cpp`, slot 48: every painted wall and plain ceiling) takes its relief at 0.45 instead of
    1.2: its roller stipple stood out of every lamp-lit wall as a speckle. Still open: the night window's mirror image
    (`glass_common.glsl glass_ssr`) - streaks of hit / fallback on the path without RR (a per-pixel jitter of the march
    was tried and turned them into grain on FSR; not kept).
    A worktree build with the upscalers: its `external/FidelityFX-SDK`, `external/FidelityFX-FSR2` (empty submodule
    folders) and `external/streamline` (downloaded, untracked) made junctions to the main tree's (`mklink /J`), then a
    fresh `bld.sh <name>`: the build copies the DLLs next to its exe.
  - *Round 3 (2026-12-14, "towerlight3")*: the intro's lift shots (77 - 83 s, `env .. sun 7 60`) still had big dark patches
    with ragged, speckled edges on the lift core. Not the stone: its texture (slot 27, `levels/city/office/tex/floor.png`) is
    an even pale grey with soft clouding. They are the SUN's shadows: at 7 degrees from the east-north-east the morning sun
    crosses the lobby through its glass and lays the facade's fins and frames on the core 30 m in. Their penumbrae were
    1 - 2 m wide: `dl_vis.glsl dl_sun_trace` widened the shadow cone's ANGLE with the blocker's distance (up to 6x the
    softness) on top of the width a constant angle already gives - a field of one-ray samples Ray Reconstruction could
    not settle. Now the cone eases from 6x to 1.5x the softness for blockers 12 - 30 m off (the sun's disc is ~0.6x the
    owner's 0.008). Holds for every object's sun shadow from a far blocker (the ground's own shadows, `terrain_rm_main_light.glsl`,
    are untouched). Pictures (RR, the scene replayed: `VIBE_STORY=intro VIBE_STORY_AT=76.5 VIBE_STORY_SHOTS=78.5,80.2,81.2,82.2`):
    before `build/trshot/story12_s1` / `_s2` / `_s3`, after `towerlight3_after_s0` .. `_s3`: crisp sun bands, a thin
    stippled fringe left. Cost: the ray count is the same (lobby `deferred_lighting_main` 0.60, `light_vis` 0.16 ms).
  - *The apartment's door, window and sink (2026-12-14, "aptfix")*; the owner, playing in the flat: a gap at the door, a
    flickering door frame, "one big window", a sink with no hole and a tap the wrong way, the wall opposite the window
    flickering. All in `tools/tower/tower_inside.py` (+ one call in `make_tower.py shaft`) and the package made again:
    - **The gap**: under every doorway of floor 33 nothing spanned the wall's 20 cm - the carpet ends at one face, the
      flat's floor at the other, and the kit's own threshold is 12 cm deep (none under Ritler's pair: no kit frame). Now
      `wall()` lays an oak SADDLE under each doorway (not a lift's - the car's floor runs under the wall there): across
      the wall and 3 cm onto each floor, 4 mm proud (in no floor's plane), down to the slab's foot. Not a collider.
    - **The flicker round the door**: Ritler's hand-made frame stood INSIDE the wall's opening, so its jambs' inner
      faces lay in the wall's end faces and its head's underside in the lintel's - the same planes, the same way round:
      z-fighting. The wall's opening is now the frame's outside (TX-2.88 .. TX-1.12, 2.18 m) and the jambs collide in its
      place. The same fault over both lift doors on floor 33: the car's ceiling ran under the hall wall's lintel (one
      plane at 2.41 m) - it now stops at the wall. The corridor's other casings, the kit frames and the lift fronts' brass
      have no shared plane (checked by their numbers).
    - **The window** (`apt_bay`): each of the five bays is three panes of the tinted glass, split where the facade's two
      sunshade blades cross it outside (+2.075 / +3.075 m over the slab: the drawn windows of the other bays are one pane
      a bay between the fins, cut by the same blades), and on the room's side a bronze frame (`g_t_frame`): a mullion at
      each post (7 x 8.5 cm), two transoms and a head (7 cm, 6 cm deep), a bottom rail on the oak sill, and an opening
      sash with a lever in the top light. All of it follows the bay's leaning quad (the twist) and stands 5 mm behind the
      glass's plane. Shell geometry (no set): +650 triangles, seen through the glass from outside too.
    - **The sink**: the stone top is cut round a steel basin 56 x 38 cm, 22 cm deep (a bottom, four walls, a lip on the
      stone, a drain), the cabinet under it is lower; the tap stands at the back edge, its arm and outlet over the basin's
      middle (it stood at the front pointing at the wall). The cabinet run's collider is the one box it was.
    - **The wall opposite the window** (`package_stream.cpp`, the `sky` kind): the five sky portals are LIGHT SPRITES now
      (as `wash`: no shadow ray, not in the list's random pick, summed exactly). Shadowed 0.5 m sources a few metres from a
      pale wall gave it a soft penumbra of a few rays a pixel plus a pick that changed per frame - noise Ray
      Reconstruction could not hold still. A window's daylight loses no sharp shadow by it. Without the shadow ray a sky
      portal also reaches through the flat's south wall into the corridor by day (12 m reach, the cone's edge): a faint
      cool tint on the corridor's floor by the north wall. `VIBE_TEST_SKY_OLD=<frame>`: the old shadowed portals until
      that frame (a before / after in one run).
    - Anchors, buttons, colliders' count (226 -> 228: the two jambs) and the navmesh's walkable floor are as they were.

## Weathered timber (the pier, the harbour's jetties)

Texture index -77 (`shaders/timber_finish.glsl`, called in `cube.frag`) draws boards, beams and piles that have stood by the sea for years: growth
bands with the fibre proud, checks, knots, silvered tops, water stains, salt, green growth low down, dark wet wood at the water. The mesh gives its uv
in metres with u along the grain, so no picture is stretched or repeated, and every pattern fades before it is finer than a pixel.
The beach's pier is `tools/beach/pier_kit.py` (run by `make_beach.py`); it keeps the plain pier's colliders, seats and lamps. The harbour's jetties and
floating pontoons are in `tools/harbor/harbor_kit.py`. Timber, painted steel, metal, glass and plastic take no weed or lichen from the shore's tidal
rule (`cube.frag`, `made`), and a boat's parts (`CastleMeshGpu::afloat`) no wet band either.

## Afterglow, the party centre (2026-12-22)

On the north side of the coast road, 1 km west of the shopping centre towards the volcano: a car park of 195 bays, a plaza with a fountain, and a
building of three floors - twelve bowling lanes, an arcade and a pool room at the ground, the club UNDERTOW in the cellar with a street door of its own,
the bar-restaurant EMBERLINE with a roof terrace on top. The package is `levels/city/places/afterglow`; travel spot `afterglow`.

- **The model**: `tools/party/make_party.py` (Blender; `party_kit.py`, `_props`, `_shell`, `_rooms`, `_bowling`, `_club`, `_show`, `_top`), pictures by `make_party_tex.py`.
  Afterwards `vibe_placepack levels/city/places/afterglow --far 700`, `vibe_navbake levels/city/places/afterglow`, and `vibe_roadbake` when `.places` or `.roads`
  changed. The sets stream by distance and by box (`building`, `cellar`): the club's room is only drawn from within it.
- **What it costs elsewhere** (2026-12-22): nothing but its far version (31 parts, 11 000 triangles within 700 m and beyond as one more far place). `party_tick` returns at once
  beyond 190 m (people, lanes, lamps, fog, sound: all under `P.there`), the rooms are given back by the package stream, and its pictures drop to their
  small levels: a texture put under a label `place/..` follows need by itself (`tex_stream_gpu.cpp`). A new place keeps to the same three rules. To check:
  `VIBE_LOG_PLACES=1 VIBE_LOG_TEX_STREAM=1 VIBE_TEST_TRAVEL=1200:15`, and `+party` in the log's `[cpuprof]` lines.
- **The layout check**: `blender -b --python tools/party/check_layout.py [-- plan.ppm]` (6 s, builds no mesh) names what stands in something else, what stands in a
  way through (`WAYS_THROUGH` in `party_rooms.py`), and people nobody can walk to; it can write a plan of each floor. Run it before `make_party.py` after any
  move. A thing's front looks to its frame's -y: a bench at `s` (-1, 1) beside a table is turned by `-s * pi / 2`, not `+s`.
- **Below, round the hall** (`party_rooms.py`): the foyer behind the street door, the stair in a shaft of its own under a sloping ceiling, the lobby with the
  cloakroom and the seats, the toilets on both sides of the stair. `art(frame, k, width, z)` hangs one of the ten pictures of `tex/gallery.jpg`.
- **The ground**: the club stands in a pit the terrace cuts 6.9 m deep (`afterglow_cellar`). The paved plot is one `deck` footprint: nothing grows on it.
  The access road starts opposite the shooting range's: a crossroads. `GATE` in `party_shell.py` is where it arrives.
- **Texture slots** 73 - 79 (`kTexParty`): lane boards, carpet, glazed tile, velvet, wall paintings, and a sheet of 25 cells (posters, arcade screens, food), 79 the wall pictures (eight upright 2:3, two wide 2:1).
- **The rules** are `engine/party_centre.h` (no engine types, `tests/test_party_centre.cpp` [party]): the rig file, opening hours (hall and restaurant
  11:00 - 02:00, club 20:00 - 04:00, its door staff from 19:30), how many of the guests are there at an hour, the pins, the score, the dances.
- **What lives** is `levels/city/code/party_centre.cpp`. Up to 288 people at `hotel_cast::party` on (their line of the rig is their number), hidden when
  they are not there at that hour or cannot be seen from the eye's floor; the nearest 64 are drawn (40 anywhere else in the world: `party_crowd`). Poses: `people/party_play.h`, clips
  `party_motion.qanim`. A shot sends that floor's people out through the doors along the navmesh.
- **Who works a bar** (role `shake`; five in the club, four at the restaurant's island, one on the terrace) goes a round of 30 s on his stretch: shakes, walks to the tap,
  draws a beer, turns to the shelves, brings the glass, sets it down (`party::barman_at`). The hands and the shaker or glass in them come from `partyplay::bar`.
- **A lane** follows one clock: throw, roll, fall, machine, 19 s a ball. The pins are simulated in 2 ms steps from the moment the ball arrives, from
  numbers that follow from the lane and the clock - every machine on a LAN sees the same pins fall and nothing is sent. The bowler's hand and the ball
  come from the same curve (`party::swing`).
- **The player bowls** on a lane without guests (5, 6 and 10): the use key takes a ball, the look aims, the key again throws with the meter's power; ten
  frames with the usual score. The weapon goes out of his hands while he is at the lane and comes back when he leaves it; the ball lies in both hands, and the throw is the
  guests' (`party_player_bowl`, `partyplay::own_bowler`; through his own eyes the ball is held higher, where he sees it).
- **The records** are `engine/party_show.h` `kWarmUp` (house, 20:00 - 21:00, `afterglow_club1..3.ogg`) and `kPeak` (techno until it shuts,
  `afterglow_techno1..4.ogg`): file, tempo, and the bars where the breakdown, the build and the drop begin. `tools/party/techno_cut.py` cuts them to whole
  bars, shortens and lifts the breakdown and adds the riser and the snare roll; it prints those bars. One room's music at a time.
- **The light show** is `party::look_at(record, beats)`: a look for eight bars (sweep, red, blue, red-blue flash, lasers, black light, strobe, smoke) in the
  record's own order; the breakdown is smoke, the build a strobe that quickens, half a beat of black, the drop everything at once. Lamps, beams, strobes,
  laser fans, the lit floor, the LED wall and the rings all read the one `Show`. The strobe never exceeds four flashes a beat; the setting `club_strobe`
  (menu "strobe lights in the club", 0 - 100 %) scales it, under a quarter it is a soft swell. `tests/test_party_show.cpp` [party].
- **Shadows below** (2026-12-22): the heads, washes, strobes and the still lamps each trace a shadow ray; only the light that fills the room (thrown back by the
  walls, the floor, the screen) has none. In the club and the restaurant the nearest 48 people are in the ray-traced scene (`kRtBodies`; 10 elsewhere).
- **Black light**: `lights::black_light()` (0..1) goes to `VlRegion::head4.w`; `deferred_lighting.frag` "BLACK LIGHT" makes white cloth and loud dyes glow.
  Cord, tape and paint that glow are the groups `uva..uvc` of `afterglow_dyn.mesh` (`tools/party/party_show.py`, also the fixtures).
- **Smoke**: two fog machines (`fog` lines of the rig) feed the car smoke's fluid volume while the player is in the club (`club_smoke`). `smokevol::Inputs::room`
  - *2026-12-22*: a machine shoots a blast of 1.6 s every 5 s straight out over the floor (up to 18 m/s at the nozzle, three sources in line that hold the jet up); between blasts it only leaks.
- **The club's people (2026-12-22)**: `engine/party_floor.h` (tests `[party][floor]`). The `dance` people of the rig are dealt into groups of one to five; a goal from the beat (his place in the ring, whom he looks at, one in the middle while the rest clap, round once, to the bar and back with a glass, over to another group) and a step that walks there round others, the columns and the player. `kMoves` has 25 dances in kinds; which kind goes with the record's part (`energy_of`); hands go up only in the first eight bars after a drop, a third of the floor. The view carries the move in `act_t` (`pack_move`). Groups that stand and talk: `club_rich` in `tools/party/party_dj.py`.
- **The DJ (2026-12-22)**: `engine/party_dj.h` (tests `[party][dj]`): every eight beats each hand takes a knob, a fader, a platter, play, his headphones or the desk's edge; the knobs, faders and platters (dynamic model `dj_*`) follow the hand and keep their value. The desk is `tools/party/party_dj.py` - the same numbers in both files. His headphones are drawn on the head joint in `npc_world.cpp`.
- **Dancing yourself (2026-12-22)**: E on the lit floor (`party_use`), E again the next move, walking off ends it; the camera goes behind the body while it lasts, and who dances near you turns to you. Other players see it since 2026-12-23: the move goes in the byte that names a seat (`net_state.h`), read as a dance for who sits on none; `party_dance_of` poses it. Test: `VIBE_TEST_PARTY_DANCE=<frame>`.
  turns off wind, sun and sky and hands `smoke_march.frag` up to 16 of the club's lamps with their cones, so beams stand in the smoke.
- **The club, second look (2026-12-23)**:
  - *The smoke is a jet.* `smokevol::Inputs` `jet_*`: along the nozzle's line `smoke_fluid.comp` holds air speed and density to the profile of a free jet (narrow and fast at the machine, wide
    and slow over the floor); past the jet's head the fluid takes over. A lamp in each nozzle lights the blast.
  - *The DJ's hands.* `party_dj.h` gives each hand a job (record, knob, fader, crossfader, start, headphones, edge, up, pitch) and a grasp; `hold_grasp` / `hold_tap` of the hold layer put the
    fingertips on the thing. The targets come from the desk's own frame. `VIBE_LOG_PARTY=1` logs `[dj]`, how far the fingertips are from it (3 cm on the near half, up to 14 cm for the far knobs).
  - *Hands that do something (2026-12-24; the owner: "animations of hands and fingers at the dj in the club is bad ... same for people at the dancefloor").* Measured first
    (`tests/anim/test_animator.cpp` `[hands]`): the DJ's fingertips were 3.4 cm beside the control on average and up to 25 cm, thumb and finger never nearer than 5 cm, and a
    grasp changed in one frame. Now 0.3 cm on average, 2.2 cm between thumb and finger. `hold_shaped` (`anim/hold_layer.cpp`): the fingers and the point of the hand that is on the
    control go over to the next grasp together, the hand opens before it takes something (`hold_open`), the trunk leans in for what the arm is short of, and `player_body.cpp`
    puts the tips on it again with the drawn body's own fingers. `party_dj.h`: a knob is twisted there, half back and there again, a fader pushed in two goes, the cross-fader cut on
    the beat; he stands `kCloser` nearer. He keeps his fingers (level 1) from anywhere on the floor.
  - *The dancers' hands (2026-12-24).* `engine/party_hands.h` (tests `[party][hands]`): the dance clips have no fingers, everybody had one still half-curled hand. Each hand has a pair of
    shapes by the kind of dance and the person (easy, open, half closed, fist, ring, flat, snap), another every eight beats: closing on the kick, snapping on two and four, or opening one
    finger after another in the slow ones; the wrist gives with it and the fingers trail behind a hand that is thrown (`free_hands`, `character_animator.cpp action()`).
    `VIBE_NPC_CAM=dj,1.35,15,1.85,1.1` looks down on the DJ's hands, `club<k>` is a dancer; `VIBE_TEST_HAND_DUMP=<file>` (the animation test) writes the joints of every kind of hand.
  - *The desk*: two turntables with arm, strobe dots and records with a label that turns, two players and a mixer (`dj_*` parts, `tools/party/party_dj.py`).
  - *Guests of the house*: two sofas, bottles and ropes behind the desk; people of kind `kHouseGuest` in evening dress.
  - *Shut*: the cleaners' lamps are on (`party_lights_add_all`, called by day too since then: `lights.cpp` returned before it).
  - *Speed* (1632 x 860, half resolution upscaled, full floor): 7.7 ms of GPU time a frame, 2.8 of it the lighting pass. In the cellar (`party_sealed`) the sun map, the plants' wind and the trails
    are not worked out: about 0.5 ms. Measured at full resolution with ray reconstruction the lighting is 7.4 ms, 2.8 of it the glossy rays.
  - *The bar* has the beach bar's bottles, and glasses, taps, a till, a coffee machine, ice, fruit and tools (`party_props.py`). The crowd's cheering is off in the club.
- Hooks: `VIBE_NO_PARTY`, `VIBE_LOG_PARTY`, `VIBE_TEST_PARTY_BOWL`, `VIBE_TEST_PARTY_LOOK`; `VIBE_SHOT_CAM=cuts,...` takes many viewpoints in one run.

- **Dark, and people against the light** (2026-12-23, evening; `party_show.h`, `party_centre.cpp`). The dark looks have next to no standing light: `Show::still` and `Show::floor` go down to 0.02 and 0, and the hall's own neon goes with them (`party_cellar_lamps()`, read by `castle_mesh.cpp`). What there is comes from behind: `Show::back`, three lamps behind the booth in the smoke volume and in the scene, so the crowd stands as outlines against lit smoke. The bar and the DJ keep a small light of their own.
- **Smoke without grain** (`smoke_march.frag`, `smoke_up.frag`): in a room the ray starts lie in a 4 x 4 pattern and the upsample averages exactly one pattern. A blast fades in over 1.2 s and out over 2 s. It used to vanish with its lamps.
- **The floor** (`party_floor.h`): dancers keep 0.80 m, somebody who walks 0.66 m. Whoever makes no way for half a second stays where they are for some seconds, and nobody leaves the room. 16 techno moves (`club_motion.qanim`). The DJ nods on the kick, tilts an ear to the headphones and looks round (`party_dj.h`). Up to 128 people are drawn in full (`kNpcBodies`).
