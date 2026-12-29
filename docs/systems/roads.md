# Roads

[Architecture overview](../ARCHITECTURE.md)

## Kestrel Court interchange

The Coast Road and South Highway have three approaches to the interchange. Each has a pair of overhead boards and lane arrows, with an amber exit tab above the ramp lane. The sign positions follow the ends of R1, R3 and R2 in the road bake. R3 runs against the order of its points. The raised ramps use amber lenses on the existing railing brackets so the bends are visible at night.

The mall package draws `junction.mesh` at both near and mid distances. Its `junction.col` holds the supports, overhead clearances and lights. The two sections in `mall.paint` let the junction generator keep the car park and crossing markings intact. To rebuild after moving the roads, run these commands from the repository root with the road builder available.

```powershell
blender -b -t 4 --python-exit-code 1 --python tools/mall/make_mall.py -- --junction-only
build/vibe_navbake.exe levels/city/places/mall
bash tools/dev/bld.sh --tests=roadbake
```

At the signals, `mall/main` and `works_depot/access` meet the highway at the same point. A single side road normally reconstructs the highway up to eight metres behind its opening. At a crossroads this could replace the opposite entrance with verge. The road field stores the wider arm’s half width in `hw_jn[4*r+3].w` for both paved arms. A positive value restricts each arm to its side for both surface and paint and leaves a gap in the through lines for the yellow box. A T-junction keeps zero. The test checks the two records, the tower T-junction, overhead clearance and the exit markings against the road network.

### Flyovers, piers and walls

[flyover_kit.h](../../src/engine/vk_engine/places/flyover_kit.h) builds the raised ramps (span kind 1) since 22 December 2026. [bridges.cpp](../../src/engine/vk_engine/places/bridges.cpp) calls it for each span.

- Each deck is a slab on four precast I-beams, with cross beams over the piers and half way along each bay. The beams reach 1.35 m under the crown, the depth of the old box girder, so the clearance over a road has not changed.
- A sloped concrete barrier 0.84 m high carries a tube rail at 1.13 m. The amber lenses sit on its road face every 8 m. The collider is a thin box inside the barrier.
- A pier has a round column, a hammerhead, a bearing under each beam, a footing and a drain pipe. The column and head are solid. The head stays narrow where it would come within 5.2 m above another road or ramp.
- Steel expansion joints cross the paving at every third pier.
- The retaining walls keep their shape and collider, with a coping and the same rail on top.
- **A pair of walls registers its footprint** (`bridges.cpp place_ramp_walls`, cover set `ramp_walls`, 2026-12-29): from the ramp's edge to the middle of the wall no stone or plant of the bank behind is placed. Before that a boulder of the bank stuck out through the concrete.
- **A climbing ramp's open side** (`bridges.cpp place_ramp_sides`, 2026-12-29): from a gore's nose to the first metre of its wall a ramp lies 0.3 to 1 m over the land beside it, too low for a wall with a parapet. There the land stood up against the asphalt as a steep strip, black in the shade. Now a low concrete face with 45 cm of coping, from the asphalt's edge down into the land; made after the walls and the gores, where neither stands (`[ramp sides]` in the log: 4 of them, 52 m).

[bridge_finish.glsl](../../shaders/bridge_finish.glsl) draws the concrete (texture index -71) and the galvanised steel (-72). It reads metres along the road and metres below the rain edge from the uv. Panel joints, runs of dirt, rust under the posts and tyre scuffs all fade before they are finer than a pixel. The concrete's own grain (pinholes, board marks, the cement's skin) is a scan of a cast wall since 29 December 2026: slot 95 `kTexCast`, `assets/terrain_pbr/Concrete046`, made by `tools/textures/make_cast_scan.py`, which divides the scan's stains out so that no tile comes back; each panel or pour reads its own piece of it. It took the place of five noise functions a pixel.

Each span has its own meshes, so a flyover out of sight is not drawn. `VIBE_OLD_FLYOVERS=1` brings back the box girders for a comparison. The `[flyover]` tests check that nothing stands on the asphalt, the beams keep the clearance and the faces look outward.

### Signal placement

The exit lane on the approach from Bruna Pass extends past the ordinary Coast Road shoulder. The west signal at Kestrel Court stands 9.35 m from the centreline, behind the barrier. Both repeaters stand back along the access road. The mall generator writes these positions into `mall.col`.

At setup, [signal_plan.h](../../src/engine/signal_plan.h) checks each base and service cabinet against the built paving, including ramps, bus bays and junction corners. A low cabinet can fit under an elevated ramp. A mast must clear the deck. If a road moves under a post, setup searches up to 6 m toward the verge before creating the model and collider. Stop lines, lane directions and traffic phases keep their positions. With no safe location, setup logs the conflict and omits the affected secondary head or unsited junction.

The `signals` tests check all 29 sites before automatic correction and reproduce the old west post blocking the exit lane.

### Distance boards

The [sign planner](../../src/engine/road_signs.h) leaves at least 120 m
between advance and confirmation boards for the same traffic. It measures
along the road, including the closing segment of a loop. A tight bend or
a nearby parallel road therefore does not hide a useful sign.

Confirmation boards drop destinations already covered within 250 m by an
advance board or turn sign, or within 300 m by another confirmation board.
The planner compares names across all rows and skips empty boards.
At closely spaced exits it keeps the name and arrow at each turn and
checks the supports again before using the smaller panel.

### Road sign supports

The centre of a direction board can be on the verge while one of its posts
stands on the asphalt. During setup, [road_post.h](../../src/engine/road_post.h)
checks each support against the highway paving and the separate Bruna Pass
survey. The check allows for the car collision box and the panel overhang.
The board can move up to 3 m towards its own verge in 25 cm steps. Both
posts then take their ground heights from the new location.

If a site has no usable ground, the sign planner tries the next permitted
position along the road. This also applies to single posts such as speed
limits. Fixed signs retain their authored station. Use `VIBE_LOG_SIGNS=1`
to check the final positions of signposts, junction stop signs and street
lamps. The log lists coordinates for any post that still touches paving.

## Highway wear and dirt tracks

The highway and bridge deck share `rm_hw_asphalt` in [road_field.glsl](../../shaders/road_field.glsl).
Each tyre pair follows the same gentle drift. Fatigue cracks form in short sections of a
wheel path. A repair masks the older cracks underneath. The smoother wheel
paths and tar seals reflect more sky than dry aggregate. Rain still supplies its own film.

On wet pavement, `road_wet_visibility` in [road_sheen.glsl](../../shaders/road_sheen.glsl)
accounts for rough asphalt hiding shallow water at low angles. Both the terrain and
mesh shaders use the reflected direction before the sky lookup clamps it to the horizon.
This only attenuates the reflected sky. The sun glint and lamp streaks keep their own
lobes. Both shaders measure lighting contrast on paint against an asphalt albedo of
0.15. Check `bridge1_a` in the wet x8 view and `lane_mouth` in the night l8 view
with the join tool below. Paint in the centre of the dipped beam can still clip.

On a full-width highway a 36 cm band of milled grooves starts outside the white edge line.
The cuts repeat every 40 cm with a crossing gap every 12 m. They stop at bus bays and fade
out at junctions. The shader changes colour, gloss and displacement only. Driving, grip and
collision still follow the existing road surface. Narrow lanes, tracks and separately marked
mesh decks keep their own edges.

The camera pass calls `rm_hw_grain` after reading the terrain cache and on mesh asphalt
using the same world coordinates. It fades fine aggregate and chips in the paint as they
become smaller than a pixel. On dirt roads, the final paving mask selects both the normal
and height. The verge keeps the loose stones on the crown and out of the compressed ruts.

For comparison, use `VIBE_SHOT_WAIT_FULL=1` with
`VIBE_TEST_VIEWS=305:-434.38,68.95,-1859.13,-1.53,-0.25,13/-433,69.2,-1864.23,1.77,-0.72,10/-305,49.9,1900,0,-0.30,13/-296,53.5,1903,3.68,-0.42,15`.
The views cover the highway, shoulder, dirt road and its junction.

### Potholes

A bit over a quarter of the 53 m stretches of a lane have a pothole, in one of the two wheel
tracks. Where they lie comes from integers alone, in `rm_hw_hole` (road_field.glsl) and in
`hole_in` ([road_wear.h](../../src/engine/road_wear.h)): the same numbers on the card and on
the processor, so a wheel drops into the hole that is drawn. `highway::pothole` gives the depth
(22 to 45 mm) and the slope at a point of a road. The player's wheels get it from the callback of
`set_road_surface`, after the height of the sound road (`car_ground.cpp`). Traffic within 70 m of
the eye goes through at half the depth (`traffic_cars.cpp`).

There are none within the box of a junction, on bridges and ramps, on dirt roads and on the race
circuit. Keep `rm_hw_jn_roads` and `highway::pothole` in step on that. On a road of one lane a hole is 0.8 m from the middle, on two lanes 1.1 or 2.8 m (`highway::one_lane`,
the same rule in `rm_hw_asphalt`: under 8.25 m wide is one lane, but 6.5 m is two narrow ones, painted as the
roads between places are, so that the way west and the mountain road are one road). A road's metres are counted
from its own middle (`own_reference`). A line of 16.7 km or more has no such fixed point, so its
potholes would be drawn and not felt. `VIBE_NO_POTHOLES=1` leaves them out under the player's wheels. `VIBE_LOG_POTHOLES=1`
logs where every one of them is (`highway::potholes`).

## Close-up road surfaces

The terrain hit pass and the surface shader share `rm_ground_relief_keep` in [terrain_rm_heightfield.glsl](../../shaders/terrain_rm_heightfield.glsl). The mask follows road width, bays and junction corners. Loose ground relief stays at zero through 5.8 road units to cover the uneven asphalt edge, then fades in across the shoulder. The circuit gravel beds keep their wider exclusion.

`rm_patch_hit` checks the mask once before tracing nearby loose stones. The castle road has a separate pass for its laid cobbles. `calcNormal` in [terrain_rm_shading_helpers.glsl](../../shaders/terrain_rm_shading_helpers.glsl) reuses the centre height sample's mask so a hidden stone also loses its shading and shadow. The road material still supplies aggregate, wear, cracks and potholes.

For a visual check use `VIBE_SHOT_WAIT_FULL=1 VIBE_TEST_VIEWS=93:-434.38,68.95,-1859.13,-1.53,-0.25` at 1920 × 1080. The white centre dash in the foreground should lie flat and the adjacent cracked asphalt should have no conical peaks.

## River clearance at the hill track

At the hill-track crossing off Castle Lane, around (952, 457), the bridge spans the river while the road field marks the channel as empty. The four surrounding texels store distances of either −64 or +64 according to the side of the road. Filtering across a sign change produces every value in between. The old check for empty cells stopped at 34, leaving two narrow ridges because the cut track can still raise the ground out to 0.96 × 64 road units.

`shaders/road_field.glsl` checks the four samples throughout the range of `rm_cut_carve`. When all four mark empty ground it returns the full distance immediately, matching `highway.cpp`'s `ground_but`. Cells containing actual road samples keep the existing junction and ramp rules.

The CPU ground query also reads the signs and interpolated road width where the two roads meet. When every sample is more than 16.5 road units from a centre line, it blends distance magnitudes. Interpolating opposite signs placed rocks and plants above the river. The `roadbake` test samples the channel every 25 cm with a flat 18 m bed. Before the fix it rose to 30.48 m at (932, 462). The maximum remaining fill is 2.4 mm, below one stored height step.

After the terrain and water pipelines have compiled, run `bash tools/perf/views.sh rivercheck "hill_bridge hill_channel" VIBE_TEST_HIDE=1`. The two views keep the camera above the water at a fixed height. Check for an open channel between the concrete piers. The wheel probe tests road continuity above the river and cannot catch a wall below the deck.

## Northbank Circuit

The public access road ends in visitor parking. Two aisles serve 192 spaces in sectors A through D. Use the signed pedestrian gaps or stop in the right lane of checkpoint 01 or 02 to enter the paddock. Each arm checks a stopped car for 1.2 seconds. The adjoining lane serves traffic in the other direction.

- [Parking layout](../../tools/track/northbank_parking.py) runs inside the circuit generator. It writes the model, projected lines and signs on the ground, collision boxes and bays in one pass. The package streams parked cars within 165 m and releases them past 195 m.
- [Checkpoint positions](../../src/engine/northbank_parking.h) drive the booths and the server-controlled [arms](../../src/engine/vk_engine/places/gates.cpp). Each closed arm contributes one box to the nearby road obstacles. The vehicle refreshes those boxes when an arm clears its lane or closes again.

Take the signed junction off the power station road or select **Location → Northbank Circuit**. Enter the [Northbank Cup](racing-and-flight.md#northbank-cup) at the yellow marker beside the garages or drive east from the pit exit towards the cooling towers. The 4,946 m lap ranges from 41 to 113 m and climbs a total of 117 m. The 24 grid positions and both pit merges stay level on the 60 m straight. The 531 m pit lane rejoins beyond the control tower. The race uses the five lights on the HUD. The physical board and gantry lights are scenery.

The first sweep rises to 72 m, then drops 31 m into the basin. From there the cars climb nearly 58 m to East Ridge. The road dips into a saddle before the long left turn over Panorama, the highest point at 3,078 m into the lap. The next 974 m drop 63 m through the braking zone, around the hairpin and into a hollow. A final rise brings the cars back onto the straight.

The [road test](../../tests/test_road_bake.cpp) checks the total climb and local elevation changes, limits grades to 8%, and checks the change in gradient over consecutive 20 m intervals around the lap. The [terrain shapes](../../levels/city/places/northbank/circuit.places) support the slopes and clear the sightlines.

- [northbank.track](../../levels/city/world/northbank.track) defines the asphalt lap and its pit lane. Both come after the public lines in [highway.cpp](../../src/engine/highway.cpp). The 670 m [approach](../../levels/city/places/northbank/circuit.roads) branches off `power_station/access`. The timing line is at (680, 60, -3600), chainage 205000 m. Width class 0.98 gives 10.78 m of asphalt and solid edge lines in [road_field.glsl](../../shaders/road_field.glsl).
- The [place package](../../levels/city/places/northbank/place.pkg) streams the circuit, paddock and a distant silhouette. Its collision file also contains the sloped apron transition, light positions and grass clearance. The 16 raised kerb strips in [northbank.h](../../src/engine/northbank.h) share their lap distances and sides between the mesh and the ground under the tyres. The Blender script checks the inside edge at every metre against the baked centreline before export. The road test checks turn direction and compares the ground under both wheels across the local slope.
- The surfaces are the circuit's own (2026-12-29): [circuit_wear.glsl](../../shaders/circuit_wear.glsl) lays the asphalt in three passes of the paver, with rubber along the racing line, skid marks where the cars brake, crumbs and dust off the line, and wears the paint of kerbs and run-offs. The racing line comes from [make_racing_line.py](../../tools/track/make_racing_line.py): the line of least curvature within 4.05 m of the middle, with how hard the cars lean and brake, written to `shaders/northbank_line.glsl` (156 words for the lap). Run it after baking a changed track: `blender -b --factory-startup --python-exit-code 1 --python tools/track/make_racing_line.py -- build/vibe_roadbake.exe`. The chequered line and the 24 numbered slots are paint in the same shader (`circuit_start`), with the rubber the cars leave when they set off; as thin plates above the road they threw shadows. The verges out to the rail are a lawn cut so short that the ground's shader draws it whole; nothing is planted there (`northbank_surface.h kept_strip`, read by `nature/veg_stream.cpp`). The asphalt fills half of a driver's picture: whatever is added to `circuit_asphalt` is worked out only where it can show.
- [Guard rails](../../src/engine/northbank_rails.h) follow the `#rail` posts in `circuit.col`. Blender records the ground position and outward direction at each post. [Highway furniture](../../src/engine/vk_engine/places/highway_furniture.cpp) streams a continuous run at a time and uses the highway damage model. Circuit posts occupy the upper half of the 16-bit rail index. The visible ribs and car collision share the displaced endpoints. The `#block` records orient the fixed impact blocks at the marshal stations.
- Blender samples the eight gravel beds every 2 m. The mesh follows the bank with a rolled edge, and the loose chips sit on its triangles within 38 m of the camera. [The mesh shader](../../shaders/cube_main_surfaces.glsl) uses positive relief on the scanned gravel material (slot 33) for shallow rake marks along the turn. The [terrain shader](../../shaders/terrain_rm_heightfield.glsl) and [CPU height query](../../src/engine/terrain.cpp) grade the circuit shoulders through the rail line. The circuit's 0.98 width class packs to 250 in the road field. The [road test](../../tests/test_road_bake.cpp) checks that encoding and the inside, middle and outside of each gravel bed.
- After editing the layout, rebuild the road baker and run `build/vibe_roadbake.exe` from the repository root. Regenerate the three models and collision together with `blender -b --factory-startup --python-exit-code 1 --python tools/track/make_northbank.py -- build/vibe_roadbake.exe`. The script samples the baked centreline and ground. Check `vibe_roadbake --check`, `vibe_roadbake --junctions --strict` and the roadbake, places, track, package, signs and menu tests. The road test checks clearance against the shipped solids along each of the three routes.

## Breakable gates and roadside objects

The [gate sensor](../../src/npc/gate.h) measures speed across a lowered arm. A player car hitting it at 7 m/s or more breaks the arm in either direction. A car waiting for clearance keeps the usual check and lift sequence. Each lane stays open for at least 60 seconds after a break and resets once the approach, arm and departure area are clear. A broken arm releases the scanner interlock.

The [gate renderer](../../src/engine/vk_engine/places/gates.cpp) clears Northbank's stop box on a fast approach. Contact with the arm triggers the impact. The host sends lane state, signed speed and elapsed time through [server views](../../src/server/views.cpp). Each machine simulates the loose arm locally. A late arrival sees an arm on the ground.

[Roadside impacts](../../src/engine/vk_engine/places/roadside_break.cpp) use the depth in the direction of travel and limit the lever arm to the object's height. [Fracture](../../src/engine/prop_fracture.h) uses launch speed in the horizontal plane. Broad pickets split from 6 m/s, other timber from 10 m/s. The two clipped meshes keep their paint, move independently and carry mass in proportion to width. Nearby players receive the cut position with the car impact. The session keeps the second piece's resting pose locally. A distant fall can still use the single fallen model. Cones fold and barrels and bins dent visually, retaining their original rigid collision shapes.

The dirt track's [paddock awnings](../../src/engine/track_awning.h) use the original tent kit. The [package author](../../tools/place_pkg/author_main.cpp) appends them after the other loose items to keep their IDs stable. Each awning has four removable leg boxes and a raised canopy. A light hit can take out a single leg. A fast strike, loss of a second leg or a direct hit on the canopy releases the remaining braces. The folded roof gets a smaller box measured from its deformed vertices.

The `gate`, `break`, `track`, `package` and `server` tests cover approach direction, lane clearance, replication, fragment geometry, kit dimensions, momentum and spin. Use `VIBE_LOG_GATES=1` and `VIBE_LOG_BREAK=1` to check a drive. Leave traffic enabled for gate tests.

## Shared world objects

The models below are reused across locations. Keep the rendering and physics origins together when editing them.

- [Door kit](../../tools/doors/make_doors.py) builds the frame separately from the leaf. The raised panels and hardware follow the leaf when mirrored or opened. Only glazed rows cut through the backing.
- [Coast shuttle stops](../../tools/bus/make_stop.py) share one model. Keep the bench seat and kerb heights aligned with the passenger poses. [Traffic heads](../../tools/signal/make_signal.py) and [checkpoint arms](../../tools/signal/make_gate.py) have separate moving and lit parts.
- [Roadside objects](../../src/engine/vk_engine/places/highway_furniture.cpp) use the same mesh builders for standing and fallen pieces. [Signs](../../src/engine/vk_engine/sign_kit.h) use the front outline to close the folded edges of each board. [Pavements](../../src/engine/vk_engine/places/bridges.cpp) close each exposed end down to the verge.
- [Shoreside](../../tools/residential/make_shoreside.py) scales one timber panel to each garden span. [Dirt circuit props](../../tools/track/make_track_dress.py) share the origins of the breakable pieces in the track layout.

## Highways: roads from a line (2026-11-22)

A highway is a **centre line** - points 20 m apart, each with the height of the road's surface. Everything else is made from the line by rule. `src/engine/highway.h` (read its header first) / `highway.cpp`.
(Since 2026-12-10 the game READS the network the builder made at the author's desk - `levels/city/world/home.roadnet`, `engine/highway_roadnet.h`, `vibe_roadbake` - and searches only when that file is not a bake of today's inputs: "Highways as data: the bake", under "Places as data".)

- **Where the lines come from.** `highway::build()` (called from `world.cpp` once the water level is known) makes the one there is today, the **coast road**: it traces the contour of the landscape formula's land / sea value just above the waterline of the sea east of home (`world_continent_home`), 13 km each way from the launch pad, smooths it into a highway's curves (coves and headlands shorter than a few hundred metres are cut across) and gives it the height of the land under it: the natural ground with only car-length bumps smoothed off, never lower than 3 m over the water (coves are crossed on fill) and never steeper than 10 % along the road (`kGrade`; where the land is steeper the road climbs at that limit, cutting the top of the rise and filling its foot by equal measure), with crests and dips rounded. It runs at the pad's own level where it passes the pad's seaward edge. (Until 2026-11-22 the height was averaged over half a kilometre and held 8 - 15 m over the water: the road trenched 30 m deep through every headland.) A line from data (a file, a server) goes into the same table with `highway::add_line`. A spur to the pad is made only when the road passes more than 160 m from it (it does not).
- **The ground** is a shelf along the line: level to 8 m from the centre, met by the natural ground at 30 m - a cutting through a hill, fill over a hollow or a cove. CPU: `highway::ground()`, applied in `world_ground_height` (terrain.cpp), so physics, the near-field bake and everything placed on the land have it; `world_ground_height_natural` is the ground without it. Shader: `rm_highway` in `terrain_rm_noise_road.glsl`, applied in `rm_world_h`. Keep the two in step.
- **The field** is how the shader knows the lines without searching them: `highway::bake()` writes, for every 4 m of a 4096 m window round the camera, the signed distance to the nearest line, the road's height there and the metres along it (two 1024 x 1024 RGBA8 textures, normal-texture slots 30 and 31 = `kTexRoadField`). All three are linear across a straight stretch, so the bilinear read is exact - which is why markings 15 cm wide are sharp from a 4 m grid. `vk_engine/places/highway_field.cpp`: baked again when the camera has moved 600 m (`hw_poll`, main thread), uploaded with the frame (`record_hw_upload`), window and extent in `scene.hw_info` / `scene.hw_bbox`. Home's chart only, and not above 3 km.
- **The surface** (`terrain_rm_main_ground.glsl` `hw_*`, `terrain_rm_main_light.glsl`): asphalt to 5.5 m with wheel tracks, aggregate and sealed cracks, a broken centre line (3 m of every 12) and solid edge lines 3.75 m out, a gravel verge to 8 m. The close ground relief is off on the asphalt and grows back over the verge (`rm_ground_detail`; CPU twin `raymarch_ground_relief`).
- **What does not grow there:** woods (`world_forest`), grass (the near-field bake's alpha, `veg_stream.cpp`).
- **Cost** (RX 9070 XT, 2560x1440): nothing in the three benchmark views; standing on the road 11.8 ms on the open coast, 23.6 ms in its wooded stretch.
- **Not there yet:** the road is not drawn beyond its 2 km window (nor from orbit); it crosses the river's mouth and the coves as a solid causeway (no bridges); no rails, lamps or signs; the field is not baked in a site's chart; `water_level` changed at run time does not rebuild the line. The log prints where it runs at start-up (`highway: +250 m along: ...`).

**The road surface, made to look used (2026-11-22).** Scanned materials: asphalt `Asphalt031` (slot 32, `kTexAsphalt`) and roadside gravel `Gravel040` (slot 33, `kTexGravel`), both CC0 from ambientCG in `assets/terrain_pbr/`, loaded by `load_terrain_pbr_overrides`; `kTextureCount` is 34 (`vk_engine.h`, `cube.frag`, `kRmTextureCount` in `terrain_raymarch.frag`). `rm_hw_asphalt` (end of `terrain_rm_noise_road.glsl`) works in road coordinates (metres along, metres from the centre line): stretches aged differently, two polished wheel tracks a lane with an oil strip between, rectangular repair patches with tarred joints, sealed cracks across and along, dust toward the edge, thermoplastic markings chipped and worn. The relief is the scans' normal maps (`terrain_rm_main_ground.glsl`); the edge of the asphalt wanders and breaks. Sheen (`terrain_rm_main_gi.glsl`, after `col`): a sun highlight and sky reflection that grow toward grazing angles, stronger on the tracks and the tar. Rain puddles come from the terrain's own wet-ground code.

**Beside the road: streamed** (`vk_engine/places/highway_furniture.cpp`). A W-beam guard rail on posts every 4 m along the seaward side and reflector posts every 48 m on the landward side. Nothing of it exists at start-up. The road is cut into 300 m stretches; `hw_objects_poll` (once a frame, `game_loop.cpp`) makes a stretch's meshes and ray-tracing structures from the line when the camera comes within 1500 m of its middle - the nearest missing one, one a frame - and frees it beyond 1900 m, or when home's chart is left. Freed parts wait 12 frames before they are destroyed (frames in flight may still draw them) and nothing new is made while any wait - the rule a site's content follows (`sites.cpp`); `hw_gen_` is part of the TLAS signature (`rt.cpp`), and the parts are drawn through `mesh_parts_now()`. What is kept for the whole road is one small record per post position (`g_st`, made on first use). A new kind of roadside object goes into `build_stretch()`. Measured riding 9.6 km at 240 m/s (`VIBE_TEST_HIGHWAY_RIDE=240`, `VIBE_LOG_HIGHWAY=1`): 11 - 12 stretches alive at any time, no errors. No colliders yet.

Cost with all of it (RX 9070 XT, 2560x1440): the three benchmark views 24.7 / 20.9 / 28.0 ms (24.3 / 20.6 / 28.7 before the road; within run-to-run spread except about +0.3 ms in the terrain pass); on the road 12.1 ms on the open coast, 23.4 ms in the wooded stretch.

**Road signs, and a bus stop for the mine (2026-12-03).** Owner: "place signs next to the road with actual information. think of different signs" and "make also a busstop near exit to mining road".
- **What a sign says is worked out, not written down** (`engine/road_signs.h` - no engine types, `tests/test_road_signs.cpp` `[signs]`). The level's file `levels/city/world/home.signs` says what the roads are signed FOR: each road's limit and what its mouth gets (`road course speed 80 bends 350`), the destinations (`dest mine place quarry "Mine" name` - a place of `home.places`), notices `ahead` of a point (low-flying aircraft, a bus stop, services, a hospital), `enter` / `end` of a road (unpaved, dead end, parking, the mine's notice), `rocks <cut> <run>`, and `fixed` ones beside a model's own paving (the two gated sites' checkpoint warning and notice). From that, the centre lines (`highway::line_points`) and the registry, `road_signs::generate` makes the list: the roads are ONE GRAPH (`Net`: a side road's end joins the road it ends beside, the course is a ring, the interchange's ramps are one-way; a two-way road that ends where ramps leave is grade-separated - no mouth, no turn there), a destination is snapped to its road (or to its `turn` point: a model's entrance), and the distance on a board is the shortest way through the graph from the sign's foot plus the straight rest - rounded as signs round (`fmt_dist`: 50 m steps, then 100 m, then whole km). A **direction board** stands before every point where the shortest way to some destination leaves the road, for each way of travel (300 m before on a highway, a place's own `advance`; turns within 250 m share one board; up to two places straight on, four turns, nearest first); a **fingerpost** at the turn; a **board of distances** `confirm` metres past it; a **place-name board** where one arrives. **Limits** where a road is entered, past every junction and every 2.5 km; **stop / give way** on the side road before the main road's paving; **bends** from the line's curvature (tighter than the road's `bends` radius for 25 degrees or more; one sign for bends within 350 m); **falling rocks** where the land stands `cut` metres over the road 8 k + 7 m to its side for `run` metres (the land's own height, `world_ground_height_natural`).
- **Where a sign may stand** (the same function; the test "never in a junction, on a bridge ..."): on the right of the traffic it speaks to, facing it, 5.5 k + 1.5 m from the centre line (a board 1.9 / 2.7 m: beyond the verge), never on a span, in a junction's zone on either road, within 26 m of a bus bay, on another road's paving (ramps beside the highway) or in a `keep_clear` circle (the model mouths, the station's way in), never within `spacing` of another sign for the same traffic - a candidate is moved back up the road 10 m at a time (170 m at most), then left out - a fingerpost, which belongs AT its turn, first tries 6, 12 and 18 m nearer the turn (gap 20 m), then back up to 60 m but never past another junction; the same sign again within 300 m (a limit: 700 m) is left out. The log says how many of each kind, how many were moved and which were left out.
- **A sign is put together when its cell is streamed** (`vk_engine/sign_kit.h`, `highway_furniture.cpp` "ROAD SIGNS"). The kit `levels/city/signs/kit.mesh` (`tools/signs/make_signs.py`, shapes and lettering in `tools/signs/sign_lib.py`) holds FLAT PARTS: every ASCII character as triangles (the font's outline filled by Blender, capital height 1; Inter, OFL) with its advance, and plates and pictograms about 1 across (triangle, disc, octagon, arrow, bend, rocks, aircraft, barrier, pump, cutlery, bus, dead end). `sign_kit::layout` measures a sign (board from its lines, capital height 0.30 m on a highway and 0.20 m on a narrow road; plates 0.8 - 1.1 m, 72 % on narrow roads), `build` writes it into one mesh a colour (steel, white, black, red, blue, green, yellow: flat tints, layers 4 mm apart) in the world. TEXT IS GEOMETRY - sharp at any distance, no texture slot, and any text can be set at run time. Faces carry 10 % of their colour as light of their own (`kGlow`: the cheap stand-in for retroreflective sheeting; no headlamp term). Streamed with the roadside: `hw_chunks_` ids `kSignId + cell` (512 m cells, made within 1100 m - only when no road stretch is wanted that frame - freed beyond 1400 m), carried into a ring chart as the stop sign is. The foot stands on the ground as drawn (home tile heights, beyond it all octaves + `raymarch_ground_relief`); the board is measured from the road's surface; a sign whose ground is a bank over 1 m, a drop over 3.5 m or water is left out. Posts are solid for cars and bolts (`sign_post_boxes` in `hw_rail_boxes` / `hw_pole_boxes`).
- **The bus line takes any number of places** (`npc.cpp` "THE BUS": `bus_stop_to_leave(place, other)`, `Agent::cm_to`; there were two and "the other" was `1 - place`): a rider picks one of the other places, waits on the side whose bus has the short way there and gets out there; seven riders a place. The third place is worked out (`bus_stop_hints`, highway_furniture.cpp): 60 m along the coast road from where the mine's haul road leaves it, on the side where the ground beside the road is flatter; who gets out walks to the haul road's verge 30 m up it. The rail, lamps and posts leave the bays and the haul road's mouth free. **The stop's model** is new for all six stops (`tools/bus/make_stop.py` -> `assets/bus/stop.mesh`, the old footprint so `commuter_plan`'s waiting places hold): kerbed platform with a tactile strip, steel-and-glass shelter with a bench and a lit ceiling, the line's name on the roof edge, pole with a flag across the road's direction (bus, line number), the timetable under it toward the platform, a lit route panel on the shelter's end, a bin, a lamp - lettering as geometry.
- Hooks: `VIBE_LOG_SIGNS=1` (every sign: kind, place, the reader's yaw, text; what was left out), `VIBE_NO_SIGNS=1`, `VIBE_NO_MINE_STOP=1`. Not done: no headlamp retroreflection (a term in the mesh shader), signs are not knocked over by a car, the stop has no lay-by cut into the road (the bus halts in its lane at the kerb, as at the other stops), a sign's text is not localised, the checkpoint signs' places are `fixed` lines in the file (the access roads are models, not centre lines).
- **Signs round 2 (2026-12-03).** (0) **Reading them**: a sign's meshes keep NO coarser index levels (`highway_furniture.cpp`: `lod_levels = 0` for a sign cell) - lettering is geometry, and `mesh_lod.h`'s levels took triangles out of the letters from about 18 m, which is why boards could not be read; capitals 0.34 m on a highway and 0.24 m on a narrow road, a plate's text 0.21 m. (1) **Every junction gets its signs**: a candidate that finds no legal spot is no longer only moved back up the road. A direction or confirm board whose place moved has its distances worked out again from where it ends up (`Cand::redo`); a board may also be tried NEARER its turn (`toward`); a fingerpost for a left turn that has no room on the right stands on the far side of the road (`Sign::side = -1`, still facing its reader) and ignores its own destination's zone; where the main road ends in ramps the board shows the ramp as straight on; a turn that a direction board ahead already names is not said again by a confirm board ("said"); a side road that ends at a main road gets a T-board (left rows, then right). More than four turns overflow into a second board. The log's last line counts moved / dropped / said / again. (2) **Bends by speed, not by a fixed radius** (`road <name> bends auto`; `comfortable_pull`, `comfortable_kmh`, `advised_kmh`, `bend_warn_metres`, `find_bends`; tests `[signs][bends]`): the sideways pull a driver accepts falls with speed, a bend is signed where the speed it can be taken at comfortably is at least 10 km/h under the road's limit, the plate under the sign says that speed rounded down to 10, and the sign stands further before the bend the more speed has to be lost. On the coast road that is one bend (radius 187 m, "60 km/h"). (3) **Retroreflection**: a sign's faces carry albedo code -19, which `cube.frag` turns into material 14; the G-buffer path of `cube.frag` writes that id (both of its exits) and `rr_guides.comp` knows it; `deferred_lighting.frag` adds a narrow lobe back toward the lamp (`[retro]`, `pow(dot(light dir, view dir), 180)`) for the local lamps (headlamps) and the hand lamp - a sign flares when the light comes from where the eye is and not otherwise. `VIBE_NO_RETRO=1` for the comparison. (4) **A bus bay** is a junction record of kind 4 (`highway::kBay`; `kJnMax` is 5, `hw_jn[20]`): `bay_ad(ad, widen)` folds the widening out of the distance to the centre line, so the carriageway, its cross fall, shoulder and verge all move out by `bay_widen` (3 m deep, 20 m long, 14 m tapers; the same formula in `terrain_rm_noise_road.glsl` `rm_bay_w` / `rm_bay_ad` and in `highway.cpp` `ground_but` / `distance`, test `[bay]`); the verge beside it is half the depth wider, so the stop's platform stands on cut ground and no grass grows through it; the edge line is dashed across the bay, a kerb line runs along its back, kerb and footway are meshes of the roadside stretch (`highway_furniture.cpp`), signs keep 40 m clear. The mine's stop (now 75 m from the haul road) has one; `npc::set_bus(..., bays)` gives a stop its bay depth: the bus moves over while braking, stands 3.2 m further out and waits for a gap in its lane before leaving (test `[bus][bay]`). (5) **A paved side road's mouth** is kind 5 (`kSideMouth`, the Shoreside road on the south highway): the square mouth of kind 3 with the side road's own surface, the highway's edge line broken across it and give-way dashes across the leaving lane; no stop sign there. Hooks: `VIBE_NO_RETRO=1`, `VIBE_NO_BUS_BAY=1`, `VIBE_NO_SIDE_MOUTH=1`. Not done: only the mine's stop has a bay; the bay's kerb has no collider; the interchange's ramps carry no signs of their own.

**Bends (2026-11-22).** The plan of the coast road has a least radius (`kMinRadius` 160 m in `highway::build`: a part that turns harder is relaxed until it does not; the tightest bend of the route is 185 m, logged at start-up) and the line handed on is a Catmull-Rom curve through the 20 m points in 4 m pieces - with 20 m pieces the lane lines and the rail had a corner every 20 m. A post's direction is taken from the posts either side of it. There is no banking in bends.

- *2026-12-23, rails across side roads*: a guard rail stops where another road crosses its line (`places/highway_furniture.cpp` `other_road`; the coast course and the
  mountain pass). The lake road's own line starts on the pass's shoulder, 9 m from its middle, so the pass looks from the rail outwards. The log's `[rail]` lines name the places.

## Painted markings (2026-12-11)

The owner: "some road markings like lines and numbers are like meshes. shouldnt it be just paint?". Bay lines, stop lines, zebras, arrows, numbers and hatched areas are PAINT now: boxes projected down onto whatever the G-buffer holds there - the ground, a car park's slab, paving, a bridge deck - not triangles of a model. Files: the format and the bake `engine/paint.h/.cpp` (no engine types; tests `[paint]` in `tests/test_paint.cpp`), the engine's side `vk_engine/render/paint.cpp` + state `vk_engine/state/paint.h`, shaders `paint.glsl` (layout - keep `GpuPaintRec` the same) / `paint.vert` / `paint.frag`; frame.cpp "Pass 1c2", GPU mark `paint`.

- **The file** (`vibe-paint 1`, plain text; the full grammar is at the top of `engine/paint.h`). One per place package, named in its manifest by `paint <file>`, in the PACKAGE's frame (from its `at`, as the .col marks) and carried into any chart by the package's frame (`engine/place_frame.h`), so far packages work. One optional world file `levels/city/world/home.paint` in home coordinates (drawn while the engine is in home's chart). Items: `line`, `polyline`, `fill`, `hatch`, `zebra`, `arrow` (ahead, left, right, ahead_left, ahead_right, uturn), `text` (A-Z 0-9 - . / and spaces), `symbol` (wheelchair, bus, taxi, ev, parent); colours by name or `rgb R G B` (sRGB); options `wear W`, `order N`, `surface any`; a `wear_seed` header. Units and conventions the format leaves to the engine: a hatch's angle is from the frame's +x toward +z; zebra, arrow, text and symbol give their MIDDLE; a zebra's bars REPEAT ALONG its yaw (each bar lies across yaw, `width` long, `stripe` deep; `length` the whole along yaw) - for a crossing whose bars run with the walk, yaw is along the ROAD; text's `height` is the letters' (along yaw), each letter 4/7 of it wide, 5/7 of it from one to the next; an arrow is 0.6 x its length wide; a symbol a square `size` a side. The parser takes the whole file or nothing ("line N: why" in the log, `[paint] ... refused`).
- **The package**: `paint` is a manifest line like `navmesh`: in `named_files` (a remote package fetches it with the stand-in's files), in the packed index's signature (`record_sig` hashes the whole paint file: an edited paint file makes `index_fresh` refuse the index). While a package has NO paint file, the markings its model has as meshes stay drawn: conversion goes package by package, by the session that owns each.
- **The bake** (once per source): a stripe, a dash pattern or a zebra is a rectangle the shader draws itself (dashes and bars by a repeat along it, laid out from the middle for a zebra); a polygon (fill, hatch) gets a 64 x 64 tile of signed distance of the source's own (a hatch is that tile AND stripes the shader draws); letters, arrows and symbols point at the shared glyph tiles (a stroke font made in code, built at start-up). Signed distance keeps edges sharp close up; the shader smooths an edge over one pixel by the distance's own rate of change.
- **The atlas**: one R8 array 512 x 512 x 32. Layer 0 the shared glyphs; every other layer 64 tiles of one source. A source's layers go up on the next frames (4 a frame at most), and it is drawn once they are in; when its package goes, its layers are free.
- **The pass** runs before the GPU decals so rubber can cross lane markings. The renderer polls sources every 30 frames (`pkg_paint_list`: the packages whose sidecar is in) and when the chart changes; their boxes kept in drawing order (each item's `order`, then sources in the order they came, then the file's order); culled on the CPU (four side planes, each box's own draw range, its finest feature at least 0.2 px - see "Draw range" below); the G-buffer's colour and normal images copied (the shader reads the material id and the normal while it writes the G-buffer); ONE instanced draw of the boxes' back faces (36 vertices from the vertex index; one fragment a pixel, the eye inside a box or not). The fragment: depth -> world position -> the box's frame (height window +-0.5 m round the item's y, sheared along a sloping stripe), the shape's coverage, a faint wear (value noise, `wear` 0.15 by default: 5-15 % thinner), then blending: the G-buffer's colour (paint over it, alpha = coverage; the material id kept), its roughness the surface's held to 0.55 .. 0.8 (meshes 1 and 6, and a mesh's asphalt 16 whose channel holds the road's gloss as a roughness - not the mesh terrain's blue, the relief's light), and on the raymarched ground (material 8, lit already) its lit colour tinted by paint / 0.15 (as the decals tint it). What takes paint: materials 1, 3, 6, 8, 16; faces up (normal.y > 0.7) unless `surface any`; never people, car paint, metal, foliage, self-lit, water. Not in `terrain_raymarch.frag` (its water variant is at the SPIR-V ID limit); the public roads keep the road field's own paint.
- **Draw range (2026-12-11, "the runway is bare from the air")**: every item has one. `range R` (metres, after the required fields like the other options) sets it; without it it grows with the item's FINEST feature (`paint::feature_size`: a stripe's width, a zebra bar's depth, a letter's stroke = 0.13 x its height, an arrow's shaft = 0.08 x its length, a symbol's stroke 0.07 x its size, a fill's smaller side): 1500 x that, at least 320 m (the old fixed reach), at most 2.5 km (the near range - past it a place is its far stand-in). So a bay line (0.1 m) stays at 320 m, the runway's 0.9 m lines draw to 1.35 km, its threshold bars (1.8 m) and 8.3 m numbers to 2.5 / 1.7 km, without tagging. A box is also dropped while its finest feature is under 0.2 px at its nearest point. FAR PAINT STAYS STEADY: the shader's coverage is a box filter over the pixel (`band`): a stripe thinner than a pixel keeps its AMOUNT (a faint line one pixel wide), not the 0.5 that an edge's distance gave at its middle - those were bright dots that crawled under the jitter of TAA / RR; a repeat (dashes, zebra bars, hatch stripes) fades to its average (on / period) once a pixel spans the period; a glyph's coverage is held to its stroke's share once a texel is smaller than a sixth of a pixel. No mip chain needed.
- **Paint on a mesh's asphalt (2026-12-11, "white paint glares in sun on the airfield's road-in")**: the glare was the ground's CONTRAST CURVE that the deferred pass applies to material 16 (`deferred_lighting.frag`, "the raymarched ground's contrast curve about the brightness of average ground", `terrain_rm_contrast` 1.25): taken on the lit colour, white paint (albedo ~0.8, 6 x asphalt's) sat far above the pivot and was raised by up to 2 x. The curve now reads the brightness as asphalt's (albedo 0.15) under the same light: paint gets the road's own factor, as on the raymarched ground where paint tints the road's finished colour. Paint's roughness is no longer "x 0.8 of the surface" (a mirror on a smooth one) but the surface's held to 0.55 .. 0.8, on material 16 as well (its channel is the road gloss as a roughness, `road_mesh.glsl`: at most gloss 0.33, a dull sheen).
- **Code-laid markings** use the same `paint::Item`: `paint_code_set(name, items)` (home coordinates). The traffic lights' stop lines (`signals.cpp`: the tower's and the airfield's junctions, the mall's on the public road) are paint now; `VIBE_NO_PAINT=1` brings back their old mesh. The crossings' zebras are the packages' own (no code draws one).
- **The tow yard** (`tools/towyard/make_towyard.pl`) is the first package converted: its white strips are gone from the model; `tow_yard.paint` has the bay lines, bay numbers, the recovery truck's yellow box with TOW, the gate's yellow hatching and an arrow in.
- **The other places converted (2026-12-11, agent "paintconv")**. A Blender generator writes its paint through `tools/paint/paint_lib.py` (`p_line`, `p_polyline`, `p_rect` - a stripe along a rectangle's long side, cut every 40 m and at the knees of a sloping surface -, `p_fill`, `p_hatch`, `p_zebra`, `p_arrow`, `p_text`, `p_symbol`, `paint_write`; points in the package's frame, `pnt_b` turns Blender's), so the paint and the model come from the same numbers:
  - **airfield** (`make_airfield.py` section `field` + `make_taxi.py` section `taxi` of ONE file, `airfield.paint`: two scripts, one package - `paint_write(.., section=)` keeps the other's section). `mark()` / `mark_quad()` / ground `text()` in a paint colour write paint: runway edge and centre lines, threshold bars and stripes, 09 / 27, aiming points, touchdown zones, the blast pads' chevrons (12 fills), taxiway centre / edge / hold lines, lead-off curves, the apron's stand lines, stop bars, numbers and red bars, the road in, the staff lane (STAFF, BADGE, arrows, the island's gore lines), the staff car park (bays, dashed edges, arrows, the two zebras), and all of the taxi lanes' paint (the stream `taxi_marks.mesh` is gone). Kept in the model: slab joints and rubber (dark marks, not paint), the hangar's floor lines (its floor is `-6`, car paint - which paint never takes), paint on raised things (kerbs, wheel stops, bumps). The zebras are given turned a quarter (yaw east, `length` along the road) - the paint's zebra repeats its bars along its yaw, the model's crossings had their bars along the walk.
  - **hospital** (`make_hospital.py` -> `hospital.paint`): the car park's bays, six blue disabled bays with a wheelchair, the entry road's dashes, stop line and SLOW, the ambulance lane's yellow edges, stop bar and AMBULANCES ONLY, the station's bay lines and numbers. The helipad's markings (on the roof) stay in the model.
  - **power station** (`make_station.py` -> `station.paint`; `rect` / `dashes` in `p_line_w` / `p_line_y`): the internal roads' edge lines and dashed centres, the car park's bays, the stop line and STOP before the lock, the stripes before the anti-vehicle blocks. The wedge barriers' yellow edges (on steel) and the signs' `p_paint_*` stay in the model.
  - **castle car park** (`make_castle_parking.pl` -> `castle_car_park.paint`): the bay and head lines; `rocket.cpp place_castle_parking` lays its 22 boxes of paint only with `VIBE_NO_PAINT=1`.
  - **the dirt track's start line and grid** (`levels/city/code/race_track.cpp`, `paint_code_set("race_grid")`): it had no markings on the ground; now a white band across the track under the gantry and, at each grid slot, a bar ahead of the car's nose and the slot's number.
  - **the interchange** (`engine/road_paint.h/.cpp`; `vibe_roadbake` writes `levels/city/world/home.paint` beside `home.roadnet`, `--check` compares both; in `kBuilderVersion` 3): each ramp's two edge lines (broken on the side toward the road it lies on, while it lies on that road's paving) and a hatched gore where each ramp parts from or joins the course or the south highway. `bridges.cpp` lays no mesh lines on a ramp while the file is there (VIBE_NO_PAINT=1 brings them back). Test `[roadbake]`: the text parses and bakes, both lines of every ramp, a gore per end on a road, the shipped file is today's.
  - **the shopping centre** (`make_mall.py` + `mall_roads.py` -> `mall.paint`, agent "mall5"): section "Kestrel Court: marks, paint, the west gate".
  - The far stand-ins of the airfield and the hospital (they showed the markings) were made again with `vibe_placepack .. --far` (paint is not in a far stand-in; since the draw range below the runway's lines are drawn to 1.35 km, its numbers to 1.7 km).
  - Triangles taken out of the models: airfield 2 674 (+ the 1 177 of `taxi_marks.mesh`), hospital 9 192, power station 386, castle car park 220 (code), ramps' mesh lines (code); far stand-ins: hospital 4 819, airfield 1 263 net. Polygons (fill / hatch): airfield 12, home.paint 6, the rest 0 (64 a layer). `tests/test_paint_places.cpp` ([paint]) parses and bakes every package's paint file.
  - **Checked** (two runs on the AMD test PC, 1280 x 720): bays, numbers, wheelchairs, zebras, arrows, the runway's 27 / threshold / chevrons, the taxi lanes, the race grid's numbers and the ramps' edge lines crisp on the ground, none left in the models; from 230 m up the runway's paint as far as 320 m. **Flaws seen**: white paint on a mesh's asphalt (fixed the same day: "Paint on a mesh's asphalt" above) (the airfield's road in, material 16) is far brighter in the sun than on concrete or the ground - a glare round the zebra and the edge lines (the shading of material 16 under paint: render/paint.cpp, not the files); the interchange's gores lie on the verge the road builder leaves between the road's paving and the ramp (grass / dirt), so they show as pale stripes on the ground - paving the gore (highway.cpp) would be the fix, or `road_paint.cpp` without them.
- Hooks: `VIBE_NO_PAINT=1` (no paint at all), `VIBE_LOG_PAINT=1` (sources as they come and go; boxes drawn every 120 frames).
- **Checked** (two looks, 1280 x 720 test window, the tow yard): from 4 - 9 m the bay lines and numbers sharp on the gravel, the gravel's grain round them; from 25 m up, the eight numbered bays, the arrow in, the gate's yellow hatching, the old cars' short bay lines (the truck's box lies under the truck). GPU: the `paint` mark (copies + draw, 10 and 30 boxes on screen) stayed under the gpu-passes line's 0.05 ms floor in both views. Not checked: a package in a far chart, the stop lines on the raymarched road (material 8's tint), a full atlas.

## The south highway and its interchange (2026-11-30)

`src/engine/highway.cpp`: `build_south_highway` (line 2: from the course 730 m after the pad, south past the
tower's plot and 1.5 km on; its plan is a least-cost search over the land; a side road to the car park's gate)
and `build_interchange` (a three-leg directional interchange: four one-lane ramps, two of them flyovers).
Rules that came out of it:
- A span has a **kind** (`Span::kind`, `highway::span_kind`): 0 bridge over water, 1 flyover, 2 slip lane,
  3 cover. Kinds 1 and 2 are **not roads in the ground** (`Line::fly`): `nearest` and the baked field do not see
  them, so the road beneath keeps its shelf and paint. What drives on one asks by name (`on_line`, `deck_of`).
- **A ramp's surface is a mesh from end to end** (`Line::ramp`): a sheet of asphalt with its own lines on the
  ground (`Span::kind` 3, `vk_engine/places/bridges.cpp` `slab`), a deck where it flies. Two roads near each other
  cannot both be drawn from the field (one road per 4 m texel, read bilinearly: stair-stepped edges, tangled
  paint). In the field a ramp is a **shelf only** (written as verge, 5.7 and up: level gravel, no asphalt), and
  it **yields**: within `kMainFirst` (12 m) of a road that is not a ramp, the road has the texel.
- **On a road's shoulder a ramp lies in that road's slope** (2026-12-29, `city_roads.cpp build_interchange`, `Line::lean`, `highway::ramp_lean`).
  It was a level slab 4 cm over the road's crown: 5 to 9 cm over the asphalt beside it along the whole inner edge, and a ledge of 0.3 m in
  the ground where the shelf began (the mall's west entrance). Now its line drops with the road's 2 % and its sheet leans with it; it goes
  level where the two part and climbs only when it is clear of the road. `ramp_lean` is the one source: the sheet's five points across
  (`bridges.cpp`), the barrier's top, and the ground the wheels feel (`deck_of`) all ask it. The sheet begins `kRimIn` inside the road's
  asphalt, whose rim is dusty and broken; the wedge between the two (`ramp_gore.h`) is paved as far as the ramp stays level with the road.
  R4 comes down 8.4 m beside the coast road and moves onto its edge from J + 235 to J + 287; its lane ends at J + 350. The climbs are one
  even grade with bent ends (`grade`). R2 leans with the south highway to its very first point and 20 m on beside R4 (`before_B`): falling away from
  it, there was a gutter with a black slit between the two, and grass on the lane. Paving and arrows end where the two lie 0.5 / 0.35 m apart in height
  (`place_ramp_gores`, `road_paint.cpp kGoreStep`). `RampSurface` (bridges.cpp) is the height of a sheet at a point; the gores take theirs from it. The mall's pavement at its west entrance begins at the slip lane's far edge (`mall_roads.py slip_clear`:
  it lay across the lane); after a change of the ramps run `tools/mall/make_mall.py` again. A change here: raise `kBuilderVersion` and bake with `vibe_roadbake`.
  **The land between two ramps** (2026-12-29, `highway.cpp beside_lower_ramp`) follows the LOWER sheet, one field cell (4 m) round it and at most 0.5 m
  down: it followed the nearest, and between a high and a low ramp grass stood through the asphalt. Test `[rampland]`: the land as drawn, along every ramp.
  **The wheels feel the gores as well** (`road_walk::ramp_gore_at`, filled by `place_ramp_gores`; `car_ground.cpp`): at a wedge's end they fell 11 cm to the land under it.
  **Paint is some years old, and laid once** (2026-12-29, `state/paint.h kMostBack`, `shaders/paint.frag`): the files' white gave 0.83 of the light back, and
  every line on a mesh road burnt out with a halo; no colour gives more than 0.45 back now. On the ground the raymarch lights, paint is laid over a copy of the
  bare road instead of multiplied into what lies there: stripes that cross had a glaring dot on each crossing, and the road's own dashes shone through a solid line.
- **The south highway climbs before the hospital** (2026-12-29, `build_south_highway`). It followed the land 8 m below the hospital's plot, and the
  49 m of side road rose 31 %. Where that road leaves, the highway lies no lower than the side road can climb at about 10 %, and from there it goes on
  to the tower's gate at one even 2.3 %. The probe (`VIBE_LOG_ROAD_PROBE=1`) reads a grade over 20 % as "a step under a wheel".
- **Signs.** The field's distance is signed; a blend between texels of opposite signs passes through zero and
  reads as a road's middle. `rm_hw_dh` (terrain_rm_noise_road.glsl) guards it: four texels of both signs none
  of which is inside 5.6 are read without signs (the shelf stays, no asphalt). It tells a ramp by its width
  (> 0.39; the castle lane, 0.364, is left out) - keep a ramp's width over that. The south highway is written
  with its sign turned (`Line::flip`) and begins square (`Line::square0`).
- A flyover is a deck only where the land lies under it; where a hillside is higher it is a road in the ground.
- A car's ground on a sheet or a deck: `on_line` / `deck_of` (jeep.cpp patch).
Switches: `VIBE_NO_SOUTH_HIGHWAY`, `VIBE_NO_INTERCHANGE`.
- **The grade (2026-12-01).** The two fixed heights (the interchange's at the start, the car park's level abreast of
  the plot) are hard limits now: every point lies inside the 7.5 % cones standing on them, the land's own profile
  (under 7 %) clamped between. The blend used before let the grade reach 19 %. Line numbers for the rest of the
  engine: `highway::ramp_line(r)`, `highway::tower_road_line()`.

## Roads: low lamps, the roadside, the dirt road and its mouth (2026-12-03)

The owner: "in the night on the road with car with lamps there is much displacement at 40 meters. i dont think thats realistic", "improve roadside dirt", "the road from highway to mining is not a dirt road. make it".
- **Light that grazes the ground** (`terrain_rm_main_gi.glsl`, the lamp loop; CPU twin of the rule `engine/road_surface.h graze_cos`, `tests/test_road_surface.cpp`). The cause: a car's lamps stand 0.7 m over the road, so 40 m ahead their light meets it at 1 degree (cosine 0.017), and the lamp's cosine was taken with the FINE normal - the asphalt's scan, the gravel, the baked ground's texel normal - which turns by 0.1 and more from texel to texel: the lit road ran from black to seven times its mean, a sea in a storm. Real grains shade each other at that angle; the eye gets the mean. The rule (the low sun has had the same since 2026-12-01, part 3 of `terrain_rm_main_ground.glsl`): a local lamp's cosine comes from the surface WITHOUT its fine relief as the light gets low (macro cosine under 0.08: all of it; over 0.45 - a street lamp's pool, a floodlight - the fine normal as it was), the fine relief left as a modulation of at most +-30 %, gone by 70 m, no step anywhere. The surface without fine relief: `n_macro` (the landscape's own normal / the home tile's baked heights) where part 3 has one; for a baked pixel beyond the home tile the baked ground THREE LEVELS COARSER (`terrain_rm_bake.glsl rm_bake_macro_n`: two or three texture reads, only for a pixel a lamp reaches). RULE: whatever lights the ground from low over it uses the macro normal - never `dot(nor, ld)` alone.
- **The roadside** (`terrain_rm_main_ground.glsl`, the highway block: `hw_vout`, `hw_wear`, `hw_stone`, `hw_tuft`; colours in `terrain_rm_main_light.glsl`). It was one band of gravel from 5.5 to 8 with a noisy rim. Now, in every road's own measure (so for every width class and at every mouth, which give the same distance): the verge's OUTER EDGE wanders between 6.2 and 9.2 over some 9 m (`road_surface.h verge_edge` is the CPU's twin - KEEP IN STEP - and the grass is cut by it in `veg_stream.cpp` and `terrain_textures.cpp`: blades to the asphalt here, a broad shoulder there); the shoulder is gravel with earth through it in patches; a strip the wheels have pressed dark and low beside the asphalt, in stretches (its height under the asphalt's top, so the sheet's edge shows as a step); single pale stones a few centimetres across standing out of it (within 22 m); low growth back through the gravel in tufts toward the outer edge; and gravel kicked up onto the asphalt's last hand's width in patches, stone by stone (by the gravel scan's height). Nothing is laid out along the road's metres, all from tile noise of the position: no repetition, the same from every chart.
- **The quarry's haul road is a dirt road - close by too.** The cause of "is not a dirt road": the class was known (`highway::kDirtK`, `hw_dirt`) but the asphalt was taken away BEFORE the broken-edge blend, which put it back within 45 m of the eye - asphalt with edge lines wherever one stood on it, dirt only from afar. Now `hw_dbody` (the body inside a loose edge, +-0.35 m of wander) carries: compacted earth with gravel through it; two wheel ruts 1.9 m apart that wander together, pressed fine and dark and 4 cm lower (the height the screen-space displacement gets); hollows where a rut has worn through (dark, the lowest - the weather's puddles lie there by themselves, it reads the height); a stony crown with low growth in tufts in stretches; pale loose shoulders; no paint. A car on it (`highway::on_dirt`, `jeep.cpp`): the grip and rolling drag of rock (kind 4), dust off the wheels, ruts not rubber for skid marks, no squeal. NOT done: the ruts are not in the physics' ground (no bumps felt).
- **Its mouth on the highway: a third kind of junction** (`highway.h Junction::kDirtMouth`, `kJnMax` 2 -> 3, `scene.hw_jn[12]`; `terrain_rm_noise_road.glsl` kind 3; `VIBE_NO_DIRT_MOUTH=1`: none). The field holds one road a texel; in the mouth it mixed the highway's distance with the dirt road's of the other sign - streaks of asphalt across the dirt (the "ragged" mouth). Round J (u -8 .. 22 m, |v| < 16 m) the shaders now work BOTH roads out from the record (the side road leaves square and straight: the highway's distance is |u|; its sign and metres come in the record, `highway.cpp bake`): the paving's union with corners of 4 m, the highway's edge line broken across the mouth, no stop line, no paint - and an APRON: the highway's asphalt runs 3 - 5.5 m into the mouth, ragged, the earth lying on it stones first, dust and grit carried out over it and in a fan onto the highway's edge (`g_hw_apron`, `g_hw_spill`; `road_surface.h dirt_apron`). The road's line, shelf and heights are unchanged (lorries, the road graph and what stands beside it are as before); no post or rail across the mouth, no stop sign of its own (`highway_furniture.cpp`).
- **The mouth hands back to the field at its sides, and what was measured.** Kind 3 answers with its own highway only within 9 m of the dirt road's line and mixes into the field's highway by 15 m (`rm_jn_xh`, `wf`): the two differ by centimetres on a bend, and a hard box edge showed as a jog in the edge lines. Ruts are pressed dark with a pale pushed-out band beside them, hollows have a noisy rim, the shoulder's stones are 4 - 8 cm and dark (at 7 cells a metre they were pale blots). Cost (gpu-passes, 1280x720, render scale 0.5, standing on the dirt road): `w_terrain_ground` 0.73 ms before, 0.76 ms after; at night with lamps 0.99 ms before (chase view), 0.89 ms after (seat view) - taken while other games ran on the same machine, so read them as "no visible change", not as exact numbers; most of the material is paid once, in the baked ground. Checked by pictures at the mouth, on the dirt road, at the verge and at night; NOT checked: winter, the whole length of the road driven, the bumps are drawn only (physics does not feel ruts or hollows; a car on dirt raises dust and does not squeal).

## Roads, second look: turning round, police on every road, people hit, aircraft are solid (2026-12-03)

Closes what the bomb / security / hit-physics rounds of the same day left open. Code: `src/npc/turn_round.h` (new), `npc.cpp`, `commute.cpp`, `car_ride.h`, `security.cpp`; engine side `security_world.cpp`, `car_hits.cpp`, `combat.cpp`, `jeep.cpp`. Tests: `tests/test_turn_round.cpp` (`[turn]`), `test_security.cpp` (`[route]`, `[hole][turn]`, `[ride]`), `test_npc.cpp` (`[commute][hole]`).

- **The failing `[npc]` test (added sites)**: the officers of the police cars were made at the END of `World::populate`, after the added sites' people - every agent of an added site got another number, and "the first site is not changed by them" failed. They are made before the added sites' people again. Rule: whatever `populate` makes for the first site and the road comes BEFORE the added sites; added sites only ever append.
- **Turning round in the road (`npc/turn_round.h`)**: ONE decision for everything that drives a bicycle model. `turn_step` says each step which way to steer, whether to back, how fast, from where the vehicle is in the road's strip: forward on full lock toward the far side until the front would leave the asphalt, back on the other lock - no further than it needs: until the last forward arc ends inside the strip, by the far edge, which is the right-hand lane of the way back -, forward again. `turn_fits(width, length)`: only on a road wider than the vehicle is long (+1.2 m): a bus, or a car on a one-lane road, does not turn. The guard (`VehicleSpace::may_move`) keeps the last word: a refused move is told to the turn as `blocked` and it takes its next move from there. Never through another vehicle. The old jam turn and the police's turn were one full-lock arc 12 m across: off the asphalt on every road, and a guard's refusal half way left a car standing across the road.
- **Who turns, and when**: the traffic (`npc.cpp` Cruise, `begin_turn` / `turn_on`): the head of a queue at something that stands FOR GOOD (`Thing::forgood`: a hole, a body on the road, a car whose driver is dead) with no way round (`can_pass` false on both sides) turns after `kJamForGood` 19 s + twice its patience; at a jam of live cars as before (`kJamTurn`). The commuters (`commute.cpp` `begin_turn` / `step_turn`): 24 s (+ up to 6 by the car's number) held by something that `stands_for_good` and no strip free: it plans FIRST - another way to its goal with the blocked lane banned in `plan()`, else back home (to work: back to the car park) - and only then turns; no plan, no turn (it waits and is taken off the road out of sight, as before). Log: `[commute] car N turns round at ...`.
- **A body on the road** stands for good too: the engine puts the fallen in the vehicle space as people with keys from 300000 (`car_hits.cpp`); `commute.cpp fallen_at` and the traffic's `Thing::forgood` (obstacle ids 50000..59999) see them. A car stops for it, stands three seconds, then goes round it as round a wreck. Before, a queue stood behind a body until the ambulance had been.
- **People hit by cars and shots fired are incidents**: `car_hits.cpp npc_struck` -> `security_report(4 PersonHit, ...)` (severity by the closing speed), `combat.cpp fire_projectile` -> `security_report(2 ShotsFired, ...)`. Shots are filtered in `security_report`: only where a person of the NPC world is within 150 m to hear it, and a burst is one call (2 s / 60 m). `security.cpp`: a report merged into an open incident logs only when it changes something.
- **The police drive every road** (`World::set_road_lines`, given once by `security_world.cpp` from the highway's lines, as the ambulances get them): `police_send` takes a place on any road. On the course it is the old way. Off it: `route_call` plans over `RoadGraph` from the car's course position, the car leaves the course where its way does (`CarState::OnRoute`, `step_route`: the lane points of the path, the same guard), stops at the road point nearest the place, the officer walks the rest when it is within reach and the way is clear (`call_walks`), else stays by the car. Afterwards `route_back` drives it to the course again. A unit on its way back counts as free; a new call re-targets it (`route_retarget`).
- **A car's ride over a step (`car_ride.h`)**: the throw off the bump stop and the damper used the ground's rise of ONE frame: a 12 cm lip met at speed (a bridge deck's end, a paved pad) is 7 m/s in that frame, and commuters flew 1.5 m high near the interchange - this is how one came to stand sideways across the highway in a night picture. Now: the least rise of this step and the two before it (a slope lasts, a step does not; an average over 0.15 s was tried first and still left 3 m/s of one frame's 27). And WHICH ground (`jeep.cpp`, `ground_for` in the ride): `car_ground` knows no height - under a bridge it answers the deck, on a flyover the land beneath - so a car that passed such a place had its ground leap by the bridge's height and fall away again (`[ride] ... 5.73 m high`), and a landing harder than 5 m/s pushes the car back (`push_car`): it stood knocked in the road. The car's own height (its lane's) says which level it is on: where `car_ground` is more than 2.5 m from it, the deck of the line it is on (`highway::on_line` / `deck_of`) if that fits, else the lane's own height.
- **`VIBE_TEST_CAR_RUN` finds somebody** (`car_hits.cpp`): the hook asked for 20 m of ground level to 12 cm and no ray touched at 22 cm; nobody at the station passed, and the hook never got to a strike. A second pass takes a run whose ground has no step of more than 12 cm per half metre and is clear at bumper and chest height; when nobody is found the log says why (how many on foot, how many runs begin too high, meet something solid, cross a step). `VIBE_TEST_STEP_OUT` does nothing under `VIBE_TEST_HOLD` (the hold puts the player back each frame): run it without.
- **Aircraft on the ground are solid** (`jeep.cpp aircraft_boxes` / `aircraft_body`): every flight with `taxi >= 0` is a fuselage box and a wing box in its own frame; for the driven car they go in with the other cars' bodies (`vehicle_set_cars`, keys 5000+), for a player on foot as cut-up axis-aligned boxes like a car's (`jeep_player_colliders`). Not yet: the aircraft does not stop for a player or a car in its way, and a shove does not move it.
- **Roads, second look - what was seen, and what is open (2026-12-03, later).** Seen in the game: the driven car into a person at four speeds (`VIBE_TEST_CAR_RUN` at the launch site's car park: a bump at 6 km/h "he staggers, the car is stopped", knocked down at 9, thrown at 30, thrown and dead at 60; each a `person hit` incident with a unit sent); a player put in front of a commuter at 64 km/h is struck and dies (`VIBE_TEST_STEP_OUT`); NPC cars did strike people by themselves at `VIBE_NPC_FAST=4` (the police came, lights on, flares out); the driven car stops against a standing aircraft; a bomb's hole across the south highway by the tower's junction: unit 34 answers from 2.9 km (before: closed unanswered), commuters go round it over the grass (128 times in four minutes) and 32 turned round in the road and drove home. Commuters out round a hole who make no way turn back too (`prog_t`: the guard refuses each move, their speed is not nought), and a police car behind a queue stays one of the queue instead of calling the queue's tail the scene. **Open**: (1) at that hole the queue toward the tower does not clear - its head stands nose out, cars turn round one after another in a road full of cars, and the police car stays 140 m short behind them; off the course nobody makes way for a siren and the police car does not pass a queue. (2) No picture of a body over the bonnet (the hook's pictures show the car before and after). (3) The start-up crash seen once with this hook is not the hook: `tinyexr` writes through a null image when its allocation fails with many game copies running (`skybox.cpp load_exr`; log `build/trshot/fixa_crash_exr.log`) - not fixed, it has not come back with one copy at a time. (4) Lorries: no turning or backing on the haul road, no unit tests for `npc::Quarry`. (5) Cones at a scene: not made (flares are). (6) An aircraft does not stop for a car or a player in its way; on foot the aircraft's boxes are not tried in the game.
- **The queue at a hole, traced to ONE car (2026-12-03, round 2; `commute.cpp`).** The queue that "never cleared" had one cause, found by following the car at its head through the log (`VIBE_LOG_COMMUTE=1`): about a hundred cars had gone round the crater, then car 38 - a wide one, its way round 11 m out - was passed on the verge by the cars behind it while it tried to pull out, was carried to the hole's edge on its own line, and there could neither swing out nor turn: it began "goes round" and "turns round" 21 times each, and everything behind it stood (it is no wreck: nobody goes round IT). What changed, as rules:
  - **In turn.** Only the car with no vehicle before it on its way goes round (`first_along`); the next one follows it into the strip instead of waiting for the strip to be empty (`strip_free(..., hole)`: a vehicle ahead in the strip that moves the same way is followed) - a file goes round, not one car at a time; nobody pulls out while another is still on its way out beside or just ahead.
  - **Both directions at one strip take turns** (`HoleGate`, one per hole): after `kHoleRun` (4) cars of one direction, if the other direction asked for the strip in the last 3 s, the first holds back until they have gone (or 8 s).
  - **Room to swing out.** A car stops 12 m before a hole's edge (a wreck: 9). One that is nearer than `0.8 x how far over + 2 m` backs up along its way first (`back_left`), as far as the car behind lets it. Out round a hole and no way made in 6 s: the way round is given up, it backs 3 m and begins again - not "turn round" (that was the loop).
  - **A road is CLOSED only where there is no strip at all** - not where the strip is merely taken by something that moves. The head of the queue counts the looks that found no strip (24 s of them, `kTurnAfter`), then `note_block`: the place is in `blocks` and told to the traffic centre (`TrafficCentre::close_road`, in its report; `security_world.cpp` hands the centre over). From then on `plan()` routes no NEW trip past it; a driver at home stays there (he looks again in two minutes), one at work sits in his car and looks again every 20 s. Of the cars already queued only the LAST turns round (`last_in_queue`: nothing behind it on its lane within 16 m, for 3-5 s) - it has the room; then the next is the last. The head turns when it is alone. Every 5 s each closed place is looked at: the thing gone, the road is open again (`open_road`). A turn is told once per turn (`turn_said`).
  - **The stuck log says why**: `[at a hole: not its turn - a vehicle before it | the other direction's turn | the strip beside it is taken | no strip to drive | backing for room | going round; ...]`. Every 10 s each hole's gate logs `hole at (x, z): N queued within 500 m, M going round now, K gone round so far`.
  - Tests: `[npc][commute][hole][queue]` (20 commuters, a 9 m hole in their lane: they go round, nobody turns, nothing is closed, the queue is gone again and again), `[hole][turn]` now also: closed once, open again when the hole is taken away. Lesson for tests: with the course's own traffic in the same world its cars stand at the head of the commuters' queue - a test of the commuters' rule takes `populate(seed, 0)`.
- **Lorries at a hole (`quarry.cpp`)**: they went round already; one that has stood 30 s at a hole it cannot go round (`hole_t`) now makes its three-point turn where it stands (`turn_legs`, the legs of `plan_turn_home`) and drives away: loaded back to the yard (`plan_turn_home`), empty on to its drop and round again (`plan_turn_haul`; nothing is tipped by a lorry that came empty). Not on a one-lane road nor in the yard: there it waits as before. Tests `tests/test_quarry_hole.cpp` (`[quarry][hole]`: round a hole and tipped; walls both sides: turned away, back in the yard). A hazard box much larger than a crater (half 16 m) is not a case the tests can make: the lorry was hopped past it by the unseen-stuck rule.
- **Police past a queue, off the course too (`npc.cpp step_route`)**: on a call with the siren on, held up by something slow or standing, the car takes the first strip its look finds free for 45 m - the middle (where the others have made way), the other lane, the verge (where `set_solid` lets it) - backs up a little first when it stands close behind the last car, goes back to its lane when that is free beside it, and takes another strip when the one it took closes. At the scene it stands on the verge, clear of the lane (as on the course). It marks what its look met as in its way (`mark_in_way`). The commuters' side: a car that STANDS in a queue still moves over for a siren - it creeps up the room it has before the one ahead (`A QUEUE OPENS A LANE`). Test `[security][police][route][queue]`: twelve cars standing in the lane of the side road, the car gets past them to the place, touches nobody.
- **The sky's decode cannot take the game down (`engine/safe_call.h`, `skybox.cpp load_exr`)**: the EXR's header is read first and the decode is not started unless its memory can be had (`memory_to_spare`); the decode itself runs through `safe_call` (an access violation inside it ends the call, not the game). Either way the load has failed and the old fallback runs: the tone-mapped JPG, then the plain sky, with a log line. Rule: `safe_call` only round a self-contained piece of foreign code that has a fallback. Test `[safe]`.
- **`VIBE_TEST_HIT_SHOT=<frames>`** (`car_hits.cpp`): with a screenshot asked for, the picture is taken that many frames after the first strike of the run.
- **The queue at the crater by the tower's junction: what the game showed, and what is NOT solved (2026-12-03, round 2, end of day).** Five runs of the same scene (`VIBE_TEST_BOMB=300,1934,3975`, `VIBE_NPC_FAST=4`, logs `build/trshot/fixa_q1..q5.log`). Corrections to the bullet above: (1) **"in turn - only the first goes, a file follows" is taken back**: with one car held at the hole's edge everybody behind it was "not first" and stood (11 round in four minutes). Whoever is held by the hole and finds the strip free goes, as before; the gate between the two directions, the backing for room, the 12 m stop and the wider gap behind the head (`at_hole`, 7 m) stay. Two other ideas were tried in the game and thrown out the same day (cars behind a boxed-in car going round it from where they stood: seven at once on the grass, each in the other's way; the queue asked to back up car by car: everybody held for everybody). (2) **The real cause at THIS crater is the junction**: the commuters that turn in to the tower leave the highway exactly there. Their path bends left across the hole, so "11 m right of its line" is no way round for them - the guard refuses every try (`held by the guard (hole 1)`), and the first such car holds the lane. Cars that drive straight on go round (7.7 m right, over the grass: `fixa_q1.png`). After three failed tries the place counts as closed for good (`pass_fail`), the queue is taken down from its back and new trips plan another way or wait - which is right for the turning cars and wrong for the ones that only pass. **Open, the next step**: a way round must be planned as a PATH (leave the lane before the hole, round its edge, join the car's own route beyond it - for a turning car: join the side road), not as a sideways distance from a line; until then a hole at a junction keeps a queue. The gate's count `gone round so far` counts cars that got past, not tries.
- **Also seen in those runs**: the police unit reaches the crater in about a minute of game time (57-60 s; before: never), past the queue over the verge, and stands on the verge 37 m short with its lights, the flares out (`fixa_q4.log`, `fixa_q5.png`: by the sign, left of the road). After its hold it does not get away: its turn in the road finds no gap in the queue (`leaving` for the rest of the run) - open. A vehicle of the course's own traffic stood in the south highway's lane at (1883, 3700) in every run, 280 m before the crater, with commuters behind it (`held by another vehicle`): not followed up. Cones: not made.
- **Vehicles plan their way: ONE manoeuvre planner for every vehicle system (2026-12-03, round 3; `npc/manoeuvre.h`, `.cpp`, tests `[plan]`).** The owner: "ai of cars when they are stuck can be better ... make sure cars can reverse and correct and plan alternative routes. also maybe make a uturn in some cases ... no ghosting or teleporting." What was there: three hand-made drills (a sideways distance round a hole, a three-move turn between the road's edges, three fixed arcs for a lorry), each knowing only its own road. What is there now, and the rules:
  - **The planner.** A hybrid A\* over (x, z, heading in 64 steps, gear): moves of 0.9 m, straight or on an arc at half or full lock, forward or backward, by the vehicle's OWN turning circle (`CarGeom`: wheelbase, lock, outline; planned at 0.88 of the lock so the follower has steering left); the last stretch is an exact arc-straight-arc to the goal's pose. Backing costs 2.2 x, a change of gear 3 m, a surface its price (`kSurfRoad` 1 x, verge 1.5 x, grass 2.5 x, rough field 5 x; no-go never). The heuristic is a flood from the goal over the same surface prices, so the search knows the field is the long way before it has tried every pose on the asphalt. A car that already stands closer to something than a plan would bring it may make any move that gives it MORE room (how a wedged car gets free).
  - **The square it plans on** (`PlanGrid`, 0.4 m cells, a distance field for the outline test): the caller lays its roads on it (asphalt, verge, grass out to `kOffRoad`; a second, WIDE try adds rough field as far again), `paint_land` takes the land (`PlanLand`, given once by `security_world.cpp`: every collider as boxes, slopes over 0.45 no-go and over 0.22 rough, water), `block_space` stamps everything that STANDS in the one space of all vehicles (craters included); what moves is left to the driving.
  - **Driving a plan** (`man_step`): pure pursuit from the rear axle with the system's own bicycle model, a stop and 0.6 s at every change of gear, the look-ahead sweep for whatever comes onto the plan, and THE GUARD (`may_move`) has the last word at every step. A plan is never a licence to pass through anything; refused for 3 s or something standing on it for 4 s: the plan is given up and asked again from where the car stands.
  - **The budget.** `Manoeuvre::tick` spends 1500 search nodes a world step and paints one square a step; asks queue. A way that was driven is kept for its place (`prove` / `proven`: the queue behind takes the leader's way), and "no way here" is remembered 10 s (`no_way`) so the next in the queue does not search the same square. Counted in nodes, not milliseconds: the server module stays deterministic.
  - **Who asks what.** Commuters (`commute.cpp look_round`, `begin_turn`, the stuck diagnosis `stuck_decide`): round what stands for good, a turn in the road (also out of a long queue: 30 s and more before a known closure, two minutes and more without one, never at a red light's bar), back onto the route when wedged, boxed in or pushed more than 6 m off it (was: put back on the path). Traffic (`npc.cpp round_planned`, `turn_planned`): a car that has stood 3 s at something that will never move plans its way round (the course's own rule left a car that stopped 8 m short of a hole standing for good - it needed 9 m to pull out; THIS was "it not always happens"), and its turn in the road is a plan. Police off the course: the turn at a scene is a plan, begun in a gap or after 12 s regardless; the officer now reaches his door with a queue standing beside the car (he stood 0.3 m from it for good, and the unit never left). Lorries (`quarry.cpp`): at a hole on a ONE-LANE road a lorry backs along the way it came to the first two-lane stretch, turns there and drives the other way (test `[quarry][hole][turn]`).
  - **Seen while they move:** the views give a NEGATIVE speed while a car backs on a plan (reverse lamps follow it).
  - **Measured** (the junction by the tower, `VIBE_NPC_FAST=4`, 210 commuters + traffic): a plan that is found 1 - 5 ms (400 - 2000 nodes), a search that finds none 22 - 27 ms spread over 11 steps, the worst world step with planning in it 3.0 - 3.9 ms; a square painted in 2.9 ms (the wide one 5.5 - 8 ms - why it is the second try). In the unit tests 0.8 - 3 ms a plan.
  - **Seen in the game** (`build/trshot/ai_r1.png`, `ai_u1.png`): a 4.6 m crater in one lane - 37 cars round it on planned ways in the run, the queue between 1 and 30 as the two directions take turns; the 7.9 m crater at the tower's turn - NO way round exists there (the bank on one side, the cutting on the other: the wide square finds none either), the road is declared closed after the two tries, the queue turns round from its back on planned turns (43 in the run), the police unit comes, holds the scene and leaves again.
  - **Hooks:** `VIBE_LOG_PLAN=1` (every plan asked, found, driven, given up; a cost report every 30 s), `VIBE_SHOW_PLAN=1` (the plans being driven as rows of sparks), `VIBE_DUMP_PLAN=1` (the first three squares as letters in the log), `VIBE_NO_PLAN=1` (everything as before the planner), `VIBE_NO_PLAN_TURN=1` (traffic and police turn by the old drill). Tests: `[plan]` (10 cases: round a hole, a junction, backing first, a three-point turn in 9.2 m, a one-lane road, boxed in, surfaces, budget and proven ways, the diagnosis, and the server module stepped with a crater where the commuters turn off).
  - **Open:** ambulances (`medic.cpp`) and buses do not ask the planner yet (a bus needs its own wheelbase in `CarGeom`); a lorry's turn itself is still its three fixed arcs; about a quarter of the ways round are given up half way because something came to stand on them (asked again from there - it works, but it looks hesitant); a plan is not re-checked against a NEW crater while it is driven (the guard stops the car, then it asks again); squares are painted on the world's thread (3 - 8 ms once per ask): the next step is a job; "a car turns twice" was not traced.
- **People first, closed roads, claimed ways (2026-12-03, round 4; `npc/manoeuvre.h` `man_look`, `Manoeuvre::show`,
  `npc/commute.cpp`, `npc/npc.cpp`, `npc/medic.cpp`).** What was found: the people struck in car parks were NOT struck
  by a planned manoeuvre (the game now says so itself: `[strike] N: somebody on foot struck by <who> at (x, z),
  closing v - DRIVING A PLAN / not on a plan`, always on, from `VehicleSpace::take_strike_notes`); they were commuters
  at 13-18 km/h in the station's car park, into people who stepped off the kerb beside them. Rules since:
  (1) `man_look` is THE look of every planned manoeuvre (commuters, traffic, ambulances): a person on the way stops
  it 1.6 m short, anybody on foot within 6 m means a walk (1.4 m/s), one who WALKS toward the way within two seconds
  stops it; one who STANDS beside the way is passed at a walk (two who wait for each other stand for good - that was
  a real deadlock in the tests). The planner's cost grid gives people 0.7 m more than their body, at where they are
  and where they will be. Backing is 1.3 m/s, a planned way 2.0-4.5 m/s by surface. (2) A commuter that only
  DRIVES (`step_drive`, "PEOPLE FIRST") looks five times a second: anybody on foot within 8 m ahead and 4 m beside -
  2 m/s at most; one who walks onto its strip within 7 m - it stops. (3) A CLOSED road is closed PER LANE
  (`note_block` keeps place and lane; `block_ahead` asks only for the lanes of the car's own path): new trips route
  another way or wait at their bay, a car on its way asks every 2 s for another way from the lane it is on and takes
  it at the next join, else turns round where it is ("A ROAD CLOSED FURTHER ON"). Highway traffic keeps a `Closed`
  list (where `round_planned` found no way; 90 s, kept up by each new failure, gone with the thing) and turns
  70-260 m before it. (4) A way round that goes over the other lane puts a CLAIM BAR across that lane 7 m beyond
  its end (`show(vehicle, plan, true)`; a `VSys::None` box, removed with the plan, at the latest after 450 ticks):
  oncoming vehicles stop for it as at a contraflow. (5) Buses plan with their real outline (`vs_box_of`);
  ambulances plan a way on when held for 6 s on a call (`Medic::plan_step`, own wheelbase 3.3 m). Measured in the
  game (4x time, 5 min of frames): big crater at the tower turn - both lanes closed after 8 queue lines, queue 0 for
  the rest of the run, no strike; small crater - queue 0-10, 11 gone round, 9 of 44 ways given up, one strike (highway
  traffic at 25 km/h, not on a plan), and the road was marked closed after one failed plan although others got round. Open: lorries and police do not know closures (two lorries stand at the crater in `build/trshot/ai_r3.png`); traffic that only drives has no people-first cap yet; grid painting is still on the world
  thread (3 ms a square; it reads the vehicle space, which is not safe off it); the bus drives with the game's one
  wheelbase; a traffic car's planned turn held by somebody standing ON it is made again after 6 s.
- **Closing with care, one list of closed lanes, people first for every driver (2026-12-03, round 5;
  `npc/commute.cpp` `note_block`/`close_doubts`/`went_round`, `VehicleSpace::close_lane`, `Manoeuvre::note_round`,
  `people_cap`/`people_step` in `npc/manoeuvre.h`).** (1) A lane is no longer closed by one failed plan: the car that
  finds no way round leaves a DOUBT ("finds no way round ... not closed yet"); the lane closes when three cars found
  none over 10 s, or a minute has passed since the first, AND nobody of any system drove a way round there in the
  last minute (`since_round`). Somebody gets round a closed place: "road open again: somebody got round". The car
  that found none may turn for itself (`own_none`). A failed search is remembered 10 s, not a minute (the whole
  queue waited it out). (2) Closed lanes are ONE list in the vehicle space (place + the way the lane runs + who
  closed it): commuters and highway traffic write it, traffic (buses too, where a bus's length can turn) and the
  quarry's lorries read it - a lorry with a closed lane 50-300 m on its drive stops and makes its turn there
  (`turned_early`). Police on a call and ambulances still drive up; police off a call are traffic. (3) PEOPLE FIRST
  while only driving is one function for commuters, highway traffic and lorries: slower by anybody within 4 m of its
  line (a walk within 1.2 m of its flank, braking at 3 m/s2 before that), stopped 7 m short of one who walks onto
  its strip by the time it gets there (seen from 7 m beside, up to 70 m ahead), a walk past one who stands; stopped
  by it for 8 s it creeps at 0.6 m/s (people who cannot cross and a car stopped for them stood for good). At the
  station's mouths traffic is slowed by it, never stopped (its own look rules there). `VIBE_NO_PEOPLE_FIRST=1` (all
  off) / `=2` (off for all but commuters) for a count without it. (4) A claim bar is not put down while any vehicle
  is within 14 m of its place - the car that had just gone round stood at the next car's bar, that car behind it,
  for good (traced in a test); a bar goes after 450 ticks at the latest. Measured in the game (4x time, 9000
  frames, crater at the tower turn; `build/trshot/ai_s1.log`, `ai_s2.log`, `ai_s2.png`): small crater - 28 went
  round, 17 turned back (before: 11 and 58), 0 strikes, BUT the queue stood at 30-50 cars (before: under 10) - 42
  of 74 searches found no way; big crater - both lanes closed, queue 13 falling to 3, no lorry at the crater,
  0 strikes. Open: the small crater's queue (both directions need the one strip beside the hole and nothing makes
  them take turns - not proven); reopening seen in tests only (no hook removes a crater in the game); ambulances
  not on a call do not read the list; three cars were left on the verge beside the big crater.
- **The passage at a blockage, commuters struck as bodies (2026-12-03, round 6; `npc/traffic_centre.h` `TcPassages`
  + `tc_both`, carried by the planner: `Manoeuvre::passages()`; `Commute::push`).** PROVEN FIRST (`VIBE_DUMP_PLAN=<n>`
  now dumps twelve squares after the first n with the ticket, the car C, the goal G and what stands in the space -
  t traffic, c commuter, q lorry, B bar, p on foot, H hole): at the small crater the hole and its rim take the whole
  road, the only strip is the east verge, and a northbound and a southbound commuter stood nose to nose IN it
  (both "gives its plan up: something stands on it now" in the same tick); every search of the queue behind ran out
  of its 16000 nodes against the car standing in the strip. So: ONE direction holds the passage (`ask`: let in one
  after the other; `hold` every step while it drives its way round; the other side waits where it stands); the turn
  ends after 5 vehicles or 40 s when the other side waits, the other direction has it when the last one is out;
  the holder is given 12 s for its next car to move up; one that finds no way gives the turn up at once (`yield`).
  Only where the thing takes more than 1.5 m of BOTH directions' lanes (`tc_both`) - a hole in one lane is no
  contraflow (a ring road stood still in a test). Commuters and highway traffic ask; lorries do not yet.
  A BUSY PASSAGE: more than 8 commuters standing at it - its lanes are closed to NEW trips only (`Block::soft`: they
  route another way or wait at their bay; nobody turns round for it), free again at 3. STRUCK: `World::push_car`
  with a commuter's view number goes to `Commute::push` - the car slides and turns (the guard as ever), its driver
  stays on the brake 2-7 s, then asks the planner for a way back onto its route; 16 m/s or more: a wreck. No hazard
  lights (the view has no such flag). Ambulances not on a call stop 40-250 m before a closed lane. Measured in the
  game (own build folder, 4x, 9000 frames, `build/trshot/ai_t1.log`, `ai_t2.log`): small crater - 36 went round,
  6 turned back, 3 plans given up, 0 strikes, queue 13-31 (18 at the end; the target of under 10 is NOT reached -
  about two cars a minute get through, why so few is not traced yet); big crater - queue 13 falling to 0-6, 18 went
  round over the field, 38 turned back, 2 strikes (one highway car at 19 m/s at (1683, 768), not on a plan - the
  people rule did not slow it, cause not found).
- **Round 7: no needless step back, the way weighed again while it is driven, a contraflow that flows (2026-12-04; the owner: "I saw a car go round a hole when all was quiet, then stop, back up a little and continue - that was not needed. I want more alternative roads. Assess the situation more often").**
  - **The step back, its cause** (reproduced in `tests/test_manoeuvre.cpp` `[plan][smooth]`): a plan had ONE goal pose, the first free pose on the lane behind the thing - about 4 m past a crater's edge. The car's circle cannot swing back onto the lane that soon, so the search reached the pose with a 0.9 m step backward (19 of 50 ways in the old logs: "0.9 m backing, 2 changes of gear") and burned 12-16 thousand nodes on it, or failed. Rule: **a plan has further goals** (`PlanRequest::alt`, up to three: 4 / 9 / 15 m further along the lane; not for a turn in the road); the search ends at the first it reaches in one sweep (`Plan::goal_i`). Same crater: 0 changes of gear, 40 nodes instead of 16000.
  - **It looks again while it drives** (`man_reassess`, `plan_direct`, `man_cusp_ahead` in `npc/manoeuvre.cpp`; `npc/commute.cpp` `step_man`): every 0.3 s a car on a plan with a change of gear still ahead tries the exact arc-straight-arc way from where it is to the plan's end on the plan's own square (no search, no new square; a fresh square at most every 1.5 s, through the planner's budget). Free: it drives on and the step backward is dropped ("looks again: the way ahead is free"). `VIBE_NO_REASSESS=1` switches it off for a comparison.
  - **Without a stop**: a car that still rolls toward the thing (under 5.5 m/s, less than 16 m of room) asks its plan from the pose it will have and takes it up as it passes that place; before, every car came to a stand, then asked.
  - **The choice** (`npc/way_choice.h`, pure numbers, `tests/test_way_choice.cpp` `[way]`): round it on the right / on the left, wait, back up and come again, turn round in the road, another route - each priced in SECONDS LOST with the vehicle's half length, half width and turning circle (a lorry needs 20 m to swing out where a car needs 9, and more ground beside the thing), the ground's reach each side, what comes down the other lane, the queue ahead and how fast it gets through. The cheapest possible one wins; what is impossible says why. Wired in: a commuter further back on a road with a busy passage (re-route only when the detour costs less than the queue: log `[choice]`). NOT yet wired: the head of the queue (it still goes plan -> turn in its fixed order) and the traffic / lorries.
  - **The passage (`TcPassages`), traced with its new log line** (`[passage] ... has it now - why; the other side let N in and M got through in T s`): (1) the old gate's "four cars, then hold back 8 s" ran beside the passage and returned before the passage was asked - a car every 18 s; with plans the passage alone decides. (2) A head that knows there is no way for it gave the passage up only when its turn ran out: it yields at once (`yield`). (3) Lorries never asked: they ask, hold, and hold until they are back in their own lane; past the hole a lorry looks along the way it will drive, not along the lane it is still in. (4) A police car leaving the scene fell back on the turn drill and stood in the lane: off the course it waits and plans again. (5) A file is 8 (was 5), a way without a change of gear is driven at up to 6.5 m/s on asphalt (was 4.5), the waiting side counts as waiting for 5 s after its last ask (was 3).
  - **People first, two holes**: a car with its siren on was exempt ("whom everybody hears") - twice in two runs a police car at 20 m/s went through the people who cross the highway at (1675, 720). It brakes for people as every car does. Bus riders in their seats were boxes in the vehicle space with speed 0: no longer (`vs_publish_person`, cm_state 2). One who runs is looked at from further to the side (`people_cap`).
  - **Road events for whoever comes later** (repair teams, a central brain): `VehicleSpace::take_road_events` gives every lane closed / open again (place, direction, who noted it; logged as `[road] lane CLOSED / OPEN AGAIN`), `VehicleSpace::road_repaired(p, r)` opens every closed lane within r - the one call a repair team makes. `VIBE_TEST_FILL=<frame>` fills every crater in at that frame (the record and the hazard go; a hole stamped into stored ground stays drawn).
  - **Hooks**: `VIBE_TRACE_CAR=<n>` follows ONE commuter through the log - every change of what it does and of WHAT HOLDS IT (with the system, index and size of what is in the space there); `-2` the first car that plans a way round, `-3` the first that asks while it rolls. `VIBE_NO_REASSESS`, `VIBE_TEST_FILL`.
  - **The lorry plug** (traced with `VIBE_TRACE_CAR`): past the hole a lorry looked ahead along the lane it was still in - the other side's, where that side's head waits - and stopped nose to nose with it, its place in the passage run out or held for good; and a car that stands looks 14 m ahead, less than the room it is to keep before a hole, so it crept to 20 m whatever the rule said. Rules: a hole is seen from as far as the room it asks for (38 m at a contraflow, 12 m else); a lorry sets out only when the strip is free 26 m past the hole's end (the room it needs to steer back), else it gives its turn up.
  - **Measured** (the same scene each time: `VIBE_TEST_BOMB=300,1931.3,3952,0.9 VIBE_NPC_FAST=4`, 220 commuters at rush hour, 9000 frames; logs `build/trshot/ai_t1.log` before, `ai1_crater_queue.log` after): ways round with a step backward 19 of 50 -> 1 of 33 (the one car that stood 4 m from the bomb when it fell); search nodes 58494 for 12 asks -> 611 for 18; 15 ms a plan -> 1.3 ms (worst 2.6), worst planner tick 0.6 ms, the square 2.2 ms each (18 of them); the commuters' whole step with 220 cars 0.45 - 0.66 ms. The passage: one side held it up to 290 s -> it changes sides every 41 - 68 s to the end of the run; a file of 15 cars through in 74 s where one car went every 18 s; 37 cars through in the run (28 - 31 before). The queue at rush hour still grows to about 30 (two directions, one strip, 4 - 5 cars a turn): the contraflow's capacity, not a stand-still. With the crater filled in (`VIBE_TEST_FILL`) the queue of 32 was 6 after ten seconds and 2 after twenty.
  - **Open**: `way_choose` is not yet what the head of a queue and the traffic / lorries decide by; a bus or lorry has no planner geometry of its own (they go by the sideways rule); the turns at the contraflow are fixed (8 cars / 40 s), not set by the two queues' lengths; "without a stop" and the look-again were not seen firing in the crater scene (every car there meets a queue) - they are covered by unit tests only; a crater stamped into stored ground stays drawn after it is filled.
  - **2026-12-08, police cars that stood for good** (the owner: "police cars are sometimes blocking the traffic. They don't drive and are doing nothing"). Traced ONE car (`VIBE_TEST_INCIDENT=600,3,1962,4122 VIBE_NPC_FAST=5 VIBE_LOG_PLAN=1`, a temporary per-frame print of its state): after a scene by the tower's entrance it had to turn round for the way back (`call_route` 5); every planned turn came back "no way" (commuters queued round it) and point (4) above made it wait and plan again - 120 tickets in ten minutes, lights and siren off, in the road. Now (`npc_traffic.cpp` `turn_on`, `route_back`, `step_route`): two rounds of asking in one place (`Agent::turn_tries`), then `route_back` does not ask there again (`turn_fail_p`, 10 m): it DRIVES ON to a road point 25 m ahead and takes the way home from there when that way goes on forwards, else it BACKS UP its way to where the road is wider (`call_route` 6). On the way back a car that has not made 2 m in 90 s looks for its way again from where it is; out of every player's sight it is taken off the road instead (`car_leaves`) - never left in a lane. Same scene after: backed up, drove home, on the course 25 s after the scene. Not covered by a unit test (it needs the road graph and the commuters); the scene's own hold (90 - 180 s with the lights on, by design) is unchanged.

## Road joins, second look (2026-12-04)

The owner: "at some exits, like from the skyscraper's car park to the highway, there are still a few artifacts in the join. It must fit perfectly." Looked at from 2-10 m and from above (`build/trshot/fix1_j1*`, `fix1_t2..t8`, `fix1_g6`, `fix1_g8`). What was wrong had three roots, and they are rules now:

- **One asphalt (`vk_engine/road_tone.h`).** A road is drawn by the ground (the highway system) or by a mesh (an access road, a mouth, an apron, a bridge's deck). Every mesh road took a tint and a texture of its own choosing - the launch access road was a lighter grey than the coast road it joins, the airfield's last stretch a blotchy one. `kRoadMeshTint` / `kRoadMeshTile` with the asphalt texture `kTexAsphalt` are what a mesh road uses (`rocket.cpp` access road + mouth, `airfield.cpp` group `a_asph_road`, `signals.cpp` the tower gate's apron, `bridges.cpp`); the numbers were set against the ground-drawn road at noon, side by side.
- **The same sheen (`cube_surface_helpers.glsl` `surface_rough_metal`, texture ids 32 and 38).** The ground gives a highway a sheen (terrain shader, "A highway's sheen"); a mesh with the asphalt texture had the default roughness 0.78: under a low sun the join was a line between glossy and matt. Asphalt on a mesh is 0.50 (scanned asphalt 0.56).
- **A mesh road that meets a ground-drawn road needs a junction record (`highway.h Junction`, `kJnMax` 4 -> 6, `scene.hw_jn[24]`, `RM_JN_MAX` 6; `Junction::tag`).** The launch site's access road had none: the coast road's edge line ran unbroken across its mouth, and the mesh lapped 0.9 m onto the coast road to hide the ragged edge - a patch with a lip. It has a `kMouth` record now (`highway.cpp`, `kTagLaunch`; `VIBE_NO_LAUNCH_MOUTH=1` leaves it out, to compare): the ground paves the mouth and breaks the edge line, and the mesh ends a hand short of the coast road's edge (`rocket.cpp` `place_parking`, `lap`). `tag` says whose mouth a record is (`kTagAirfield`, `kTagLaunch`): who looks for "the mouth" asks for its own (`airfield.cpp`, `gates.cpp`, `world.cpp`).
- **Seen after**: the launch access mouth (`fix1_j1a.png`, `fix1_j1c.png` against `*_before.png`): one grey, no lip, the edge lines go round the corners, the coast road's line is open at the mouth. The airfield's mouth (`fix1_t3.png`): no blotches. Under a low sun (`fix1_j1e.png`) the mesh is still a shade darker and less violet than the ground-drawn road, and at THE TOWER CAR PARK'S GATE (`fix1_g6.png`, the join the owner named) the line under the portal is still there: the ground-drawn road mirrors the sky toward the horizon ("A highway's sheen", an explicit term in the terrain shader), the apron is a mesh lit by the deferred pass, and neither the tone nor a lower roughness (0.30 tried) gives it that mirror.
- **Not done**: the sheen itself on mesh asphalt - it needs a material id of its own for "road asphalt as a mesh" (`cube.frag` `mat_id`, as 14 is a sign's face) and the terrain's two sheen terms in `deferred_lighting.frag`; every pass that reads the id has to be checked for it. Until then a mesh road and a ground-drawn road differ at low angles. Also: the service station's forecourt edge (a dotted dark seam where the paving meets the ground-drawn way in, and the highway's edge line runs across the station's entry and exit: they need records like the launch mouth's, and room for them in `kJnMax`); the hospital road and the interchange ramps were not looked at this round. The castle lane, the Shoreside entry and the quarry's dirt mouth were looked at and left as they are.

## Road joins, third look (2026-12-04)

The owner: "het moet echt perfect aansluiten." What the second look left open, measured first.

- **A ruler for both programs that light a road (`shaders/road_probe.glsl`, included by `road_sheen.glsl`).** `VIBE_RM_SKIP=1342177280` (bits 2^30 + 2^28) draws the picture in 8 bands (the lit colour, the albedo, the sun, the sky's fill, the bounce, the sheen, the occlusion, the lamps), each as 16 threshold stripes a 160 px period: the terms as numbers, whatever the tone curve does. `+134217728` (2^27) makes the ground work every pixel out instead of reading its baked texture. `build/trshot/world3b_ruler.ps1 <png>` reads the stripes back.
- **The "sky fill weighs twice as much in the deferred pass" was not so.** At the tower's gate at noon (`world3b_p1.png` with the old rule, `world3b_p4.png` after): sun 1.625 on both; fill 0.563 on the ground and 0.549 on the mesh once it is switched back on; bounce 0.137 / 0.125; sheen 0.019 / 0.017; occlusion 1 / 1. The formula weighs the same. What differs is the ALBEDO: the ground's road, read from its baked texture, 0.055 - 0.058 where the mesh has 0.064 - 0.066 at the same place (`world3b_p5.png`: the ground drawn where the apron lay). The second look had dropped the fill on the mesh where bounce rays are traced to hide that: about right in the sun, a fifth to a third wrong in shade. The line is gone (`deferred_lighting.frag`, the road block).
- **Asphalt on a mesh now takes every step the ground takes** (`deferred_lighting.frag`, each marked KEEP IN STEP with `terrain_rm_main_gi.glsl`): the fill always; the occlusion on the whole pixel by 'AO final strength'; the raymarched ground's contrast curve; local lights without a highlight of their own and with the ground's rule for a lamp that grazes (the cosine of the surface without its grain); soaked 0.68 as the ground (was 0.58).
- **NOT solved: the albedo itself.** The ground worked out per pixel has 0.060 (`world3b_p3.png`), its baked texture 0.055 for the same place, the mesh 0.064 - 0.066. Not the block compression (`VIBE_GROUND_VT_RAW=1`, `world3b_p6.png`: the same 0.055). Suspects not yet tested: the baked texture is stored as a square root and filtered so (a filter over grain then reads low), the distance the bake hands `rm_hw_asphalt`, the mip each side samples the scan at. Until it is found a mesh's asphalt is 12 - 13 % brighter than the ground's beside it in every light (the old apron at noon 78/86/97 beside 69/76/86, `world3b_m_noon.png`; low sun 66/55/58 beside 59/49/51, `world3b_m_low.png`; from above at the launch mouth 90/97/108 beside 75/83/93, `world3b_tl.png`). Wet (`world3b_m_wet.png`) the mesh is the darker one, 37/43/54 beside 47/53/62: the ground's film mirrors the sky, the mesh's does not yet. Night with lamps: the picture was black (`world3b_m_night.png`), nothing measured.
- **The tower car park's gate**: rebuilt as a plaza with eight gates on 2026-12-27 ("The hotel's junction and its gate plaza" at the end).
- **A road that ends at a paved plot: `Junction::kEnd` (kind 7; `road_field.glsl` `rm_jn_open`, `road_mesh.glsl`).** A mesh's asphalt takes its place on the road from the highway's field: on a slab a road runs up to, the road's wheel tracks and dusty edges were drawn on as a fan round its end (`world3b_g4.png`, the same on the hospital's plot, its picture before was overwritten). Beyond the record's line a mesh's asphalt is open paving. Records for the tower road, the hospital's road and Shoreside's road. `VIBE_NO_ROAD_END=1`: none.
- **The highway's edge line across the service station's way in and out: `Junction::kGap` (kind 6).** In dashes across the opening, on the station's side only; nothing else (the model has its own corners and paint). `world3b_s1.png` against `world3b_s1_before.png` (`VIBE_NO_STATION_GAP=1`).
- **Twelve junction records** (`highway.h` `kJnMax`, `road_field.glsl` `RM_JN_MAX`, `scene.hw_jn[48]` in `scene_ubo.h` and `scene_ubo.glsl`, the size check in `helpers.cpp`; the network protocol is not touched). Ten are in use. The cost of the longer loops in the terrain pass was NOT measured.

| join | who draws each side | state |
|---|---|---|
| tower's gate plaza | ground to the plaza's edge, then the plaza's own model (`levels/city/places/tower_gate`) | the kerbs, the footways and the lanes' lines run on over the seam |
| hospital's road at its plot | ground, to the plot (mesh) | a `kEnd` record: the fan on the plot is gone (`world3b_th.png`); the road's lines end at the plot's edge |
| Shoreside's road at the quarter's gate | ground, to the streets (mesh) | a `kEnd` record added; NOT looked at (the small flares, the wedge of dirt at the left corner: open) |
| launch site's mouth on the coast road | ground / mesh (`kMouth`) | lines and corners right (`world3b_tl.png`); the mesh 18 % brighter from above |
| airfield's mouth | ground / mesh (`kMouth`) | the highway's dusty edge runs as a light band across the mouth, the mesh smoother (`world3b_ta.png`): open |
| service station's way in and out | ground / mesh (`kGap`) | edge line in dashes; a thin dark seam along the model's edge (`world3b_tst.png`): open |
| quarry's mouth | ground / ground (`kDirtMouth`) | fine from above (`world3b_tq.png`) |
| Shoreside's mouth on the south highway | ground / ground (`kSideMouth`) | fine from above (`world3b_ts.png`) |
| interchange: ramp feet and gores | ground / ground | NOT looked at |
| castle lane | ground / ground (`kLane`) | NOT looked at in this round |

Every picture above is from 20 - 25 m up or from eye height at noon unless named otherwise; the 2 - 10 m rounds at several angles and a low sun were made for the tower's gate only.

## Road joins, fourth look (2026-12-04)

What the third look left open, taken one by one (pictures `build/trshot/fix2_j_*`; sheets `fix2_sheetC1..C4.png`).

- **The pale band across a mouth and "the mesh a sixth brighter": the road's EDGE DUST (`road_field.glsl` `g_hw_dust`,
  `rm_hw_asphalt`).** The asphalt function lays grit in the pores from 4.2 m out of a road's centre line - a band to
  7.6 m, and a fifth of it for good beyond. At a mouth the paving runs on outward, so the band lay ACROSS the mouth
  (the airfield's "light band", the station's forecourt edge) and the fifth lay on everything beyond: a mouth's
  paving and every mesh's open asphalt took 5 - 11 % of a colour three times as bright as asphalt. Now: no edge dust
  in a junction's mouth (kinds 1, 2, 3, 5: the lane's width and the inside of its corners; kind 6, the station's
  opening, over its width), and none beyond the band on a mesh (`mk.x < 0`). Seen from above at noon: the airfield's
  mouth `fix2_j_ta.png` against `world3b_ta.png`, the station `fix2_j_tst.png` against `fix2_j_tst_before.png` - the
  band is gone in both, the mouths run into the road in one grey.
- **The launch mouth "18 % brighter from above" is not the material.** From 22 m up the access road measures
  94/101/111 beside the highway's 82/89/98 with AND without the mesh road surface (`VIBE_NO_ROAD_MESH=1`: the same
  numbers) - from there the launch site is drawn as its far version, which does not take `road_mesh_surface`. From
  eye height on the highway (`fix2_j_l1.png`, with `fix2_j_l1nm.png` = the old look to compare) the access road is
  the highway's own surface. NOT done: the far versions of places take the road surface too (`part far versions`,
  places stream).
- **The albedo numbers of the third look (0.064 against 0.055 - 0.058) were not reproduced as a material fault.**
  The ruler at the launch mouth from above gives the highway 0.070 from its baked texture and 0.065 per pixel
  (`fix2_j_r1.png`, `fix2_j_r2.png`; a car and the paint in the band); where a mesh takes the road surface it reads
  as the ground beside it at eye height. What was 10 - 16 % was the dust above. A clean number for both sides in
  one ruler band was NOT obtained.
- **Looked at for the first time** (eye height, noon): Shoreside's gate (`fix2_j_sgn.png`): the ground's road meets
  the quarter's street along a straight line; the street reads bluer and a shade lighter from there, with a small
  step at both corners - OPEN. Shoreside's mouth and the works depot's mouth on the south highway
  (`fix2_j_smn.png`, `fix2_j_dpn.png`, from the far verge, 15 m): paving, edge lines and give-way marks whole, no
  band; not seen from 2 - 10 m. The depot has its own `kSideMouth` record; all 12 slots are in use, none was added.

| join | state after this look |
|---|---|
| airfield's mouth | band gone (`fix2_j_ta.png`); not seen from 2 - 10 m after the change |
| service station's way in and out | band on the forecourt gone; the thin dark seam along the model's edge is still there (`fix2_j_tst.png`: the model's own edge, a lip in shade) - OPEN |
| launch site's mouth | one surface at eye height (`fix2_j_l1.png`); a dark wedge at the mesh's right corner; from above the far version is 14 % brighter - OPEN |
| Shoreside's gate | looked at: a line, a tone step, corner steps - OPEN |
| Shoreside's mouth, works depot's mouth | looked at from 15 m: fine; close up NOT looked at |
| interchange ramp feet and gores, castle lane | NOT looked at (the two pictures taken missed them: `fix2_j_gon.png` shows a flyover beside the road, `fix2_j_cln.png` a guard rail) |

NOT done in this look: wet (the mesh's film still does not mirror the sky: `terrain_rm_main_gi.glsl` "Rain" has
puddles and a sky mirror that `deferred_lighting.frag` material 16 lacks), night with lamps, low sun (the `*l.png`
pictures of this round were taken with the day's clock off and show noon again), second angles.

## Road joins, fifth look: measured (2026-12-04)

The owner: "het moet echt perfect aansluiten." Four looks argued from single pictures. This one measures.

- **The tool: `bash tools/dev/joins.sh <tag> [<only> [<lights> [<views>]]] [BUILD=<agent>] [VIBE_...=..]`.** The game itself
  goes round every join (`VIBE_JOIN_SHOTS=<light>:<prefix>:<only>:<views>`, `vk_engine/places/join_shots.cpp`): 3 m and
  8 m from the seam at eye height looking across it (`x3`, `x8`) and along it (`l3`, `l8`), and from 22 m above (`top`),
  in four lights - `noon`, `low` (18.6 h: the sun 5.7 degrees up, logged with every picture), `night` (23 h, a car's
  dipped beam standing on the seam's line 6 m off and shining along it), `wet` (the ground soaked). No traffic, no body.
  It waits for the full landscape shader. Pictures `build/trshot/<tag>_<join>_<light>_<view>.png`, the table
  `build/trshot/<tag>_table.md` (`tools/dev/joins.pl`, `--against <an earlier table>` puts that pass's verdict beside),
  contact sheets with the measured patches drawn in `build/trshot/<tag>_sheet_<join>_<x3|l3|far>.png`
  (`tools/dev/joins_sheet.ps1`). A full pass: four runs, some 28 minutes.
- **The table of joins is made by rule (`engine/road_joins.h` `table()`, tests `[joins]`)**: every junction record
  (a mouth, a gap, a road's end at a plot, a bus bay), every side road that leaves a highway without a record (the
  tower's, the hospital's), each ramp's two ends, each end of a bridge / flyover / sheet, the lane's and the haul
  road's ends, and `control` - a seam that is none, in the middle of a lane. 39 today. A new road or record is in
  the table by itself.
- **The numbers, per picture** (`road_joins.h`): `L` the level - the picture's colour in two patches 0.6 x 1.2 m, 1 m
  either side of the seam (the middle 60 % of their pixels: paint does not count), side B against A in per cent of
  linear luminance; `H` their difference in hue; `S` the step - the greatest jump of the brightness profile across
  the seam (30 cm against 30 cm, anywhere within 0.6 m of it); `D` the line - the darkest or brightest 10 cm stripe
  there against its two sides. The table takes `L`, `H` from the views along the seam and `S`, `D` from `l3` and `top`
  (both sides at one distance and angle; across the seam side B is seen flatter and mirrors more sky by nature).
  Tolerance 4 / 3 / 5 / 8 % - or 1.3 x what `control` shows in that light, where that is more: a road's own cracks,
  patches and wear give 10 % steps on plain road, and a join is right when it shows no more than the road does.
  WHAT THE NUMBERS DO NOT KNOW: a shadow that falls on one patch, paint that fills a patch, a patch that lies on a
  kerb or a verge because the table's seam is a metre off. Every "OUT" has to be looked at; the sheets are for that.
- **Cause 1, found by the tool: wet, asphalt on a mesh was BRIGHTER than dry.** Its wet look lowered the roughness
  channel - which holds the road's gloss for material 16 - so the sheen went up, while the ground's road beside it
  turned into a dark mirror: +85 .. +147 % at every mesh join. Now `deferred_lighting.frag` "A WET ROAD": the soaked
  sheet, the puddles in the hollows (`road_sheen.glsl road_puddle`, the ground's numbers and the same world noise,
  so a puddle runs on across the seam) and the sky's mirror with its sun glint, after the lighting as the ground
  does it; the drying rate is the ground's.
- **Cause 2: a mesh road's bounce light was twice the ground's under a low sun** (the ruler `VIBE_RM_SKIP=1342177280`
  with both sides in one band: 0.120 beside 0.063). The ground's tracer leaves the land out; the deferred pass's
  counts it. A mesh's asphalt takes the ground's estimate (the sky in the normal's direction x the occlusion):
  0.069 beside 0.063.
- **Cause 3: the beam in the flashlight slot - the nearest car's dipped beam, what a driver sees of his own road -
  took the grain's normal as it was**, on the ground: under one's own head lamps the road glittered like wet gravel
  and a mesh's asphalt beside it lay smooth. `road_sheen.glsl road_graze_ndl` is the one rule for every local light
  on the ground and on a mesh (it was written out three times, and missing for this beam).
- **Cause 4, geometry: a model's paving lay ON the road, a hand up** - a lip with a shadow under it, the black line
  along the station's way in, the straight step of Shoreside's street, the hospital's and the tower's slabs. THE RULE
  (`road_joins.h` "THE EDGE OF A MODEL'S PAVING AT A JOIN"): the ground draws the road through - `road_field.glsl`
  `rm_hw_ad`: a gap's opening (kind 6) is paved 1.6 m beyond the highway's edge, a road that ends at a slab (kind 7)
  ends SQUARE and runs 1.6 m on under it, its paint ending square at the line's end - and the model's paving DIVES
  UNDER IT: `road_joins::fit_mesh` (`vk_engine/road_join_fit.h`) cuts the model's faces at 1.0 / 0.6 / 0.2 m from the
  seam and takes the vertices down to 6 cm under the ground as drawn close by. Called where a model that reaches a
  road is loaded (`rocket.cpp` `fit_at_joins`: the station, the tower, the hospital, the launch road;
  `residential.cpp`: Shoreside's street). A new place calls it too. `VIBE_NO_JOIN_FIT=1`: as before. No junction
  record was added: all twelve are still in use.
- **The albedo question of the third look**, with both sides in one ruler band at the hospital's road end: the
  ruler's stripes are 0.01 wide at an albedo of 0.05 - it cannot settle 0.055 against 0.064. The pictures can: at
  noon, along the seam, the hospital's plot is within 2 % of the road, Shoreside's street within 5 %.

**What the two full passes say** (before: `build/trshot/j4b_*`, `j4_before_table.md`; after: `build/trshot/j4a_*`,
`j4_after_table.md`; the tower's gate after its fit: `j4t2_*`). By the strict rule NO join is "within" in all four
lights, before or after - and neither is a mesh road against itself (`launch_road`, one model both sides: -10 % at
noon with paint in a patch, +27 / -84 % wet across a puddle's edge). The verdict column is a list of what to look
at, not a pass mark; a single pair of patches is too small a sample on a surface with cracks, paint and puddles.
What it does show is each cause going: the numbers below are `L` along the seam (per cent), before -> after.

| join | sides | noon | low sun | night | wet | seen in the 3 m pictures after | open |
|---|---|---|---|---|---|---|---|
| control (no seam) | ground / ground | +2 -> +3 | +6 -> +6 | -9 -> -7 | +11 -> +11 | the method's own noise | - |
| hospital's road at its plot | ground / mesh | -7 -> -7 | +42 -> -14 | +10 -> +7 | +103 -> +2 | no lip, no line; the road ends square, its lines too (`j4a_sheet_hospital_end_x3.png`) | across the seam the plot still reads smoother than the road close by |
| Shoreside's gate | ground / mesh | -4 -> -4 | +52 -> +36 | +8 -> -6 | +83 -> (+16 in `j4g`, -90 in `j4a`: a puddle's edge in a patch) | the slab's straight step and corner steps are gone, the street comes out of the road (`j4g_sheet_shoreside_gate_x3.png`) | low sun: the street lighter and pinker |
| service station, way in / out (a, b) | ground / mesh | -18 -> -18, +16 -> -20 | +92 -> +53, +23 -> -32 | -31 -> -29, -7 -> +83 | +85 -> +13, +15 -> +46 | the black line along the model's edge is gone (`j4g_sheet_station_a_x3.png` against `j4b_sheet_station_a_x3.png`) | low sun: the mouth is a ramp that faces the sun, the road in front of it does not; night b: the beam's edge crosses a patch |
| launch site's mouth | ground / mesh | +74 -> +71 (give-way blocks fill patch B) | +68 -> +44 | +25 -> +30 | +112 -> +69 | one surface in the lane; no lip at its end (`j4g_sheet_launch_mouth_x3.png`) | the corner flares' rims over the verge; the far version from above was not looked at |
| tower car park's gate | ground / mesh | +111 -> +113 (patch B on the stop line) | +83 -> +82 | +60 -> +71 | +147 -> +135 | the slab's edge is fitted (`j4t2_sheet_tower_gate_x3.png` against `j4a_tower_gate_noon_x3.png`): the dark lip is thinner, a straight line across the road is STILL there | OPEN: the slab is a box with a side face; its edge needs the model's script |
| airfield's mouth | ground / mesh | +15 -> +10 | +59 -> +44 | -7 -> +16 | +104 -> -83 (puddles) | one surface at noon (`j4b_airfield_mouth_noon_l3.png`) | its edge is not fitted (own rule); low sun lighter |
| works depot's gate | ground / concrete slab | -100 | -118 | -146 | -139 | a road meeting a concrete yard: a real threshold, meant to differ | - |
| quarry's mouth, quarry's yard end | ground / dirt, dirt / mesh | +7, -6 | +15, -43 | -12, +4 | -67, -16 | asphalt against earth: meant to differ | not looked at close after |
| castle lane's mouth and end, tower's and hospital's mouths, Shoreside's and the depot's mouths, bus bays | ground / ground | -1 .. +22 (depot -41: paint) | -17 .. +26 | -35 .. +11 | -39 .. +16 | from above and at 8 m: paving, edge lines and give-way marks whole (`j4b_sheet_depot_mouth_far.png`) | the tower's and the hospital's mouths have no record (the field's raw union); night: one side nearer the lamp's beam edge |
| interchange: ramp feet (8) | ground / sheet | -38 .. +35 | -86 .. +90 | -63 .. +78 | wet +99 .. +121 -> +10 .. +31 | the table's seam lies a metre or two off the sheet's edge at most feet (tree shadows, the centre line in a patch): the wet numbers show the sheets taking the ground's wet road now | the feet's positions in the table; each foot close up |
| bridges' and flyovers' deck ends, sheets (10) | deck / ground, sheet / deck | -184 .. +197 | | | | patches on a kerb, a parapet, in a tree (`j4b_sheet_bridge3_a_far.png`: the camera stands in a crown); the castle lane's stone bridge shows a real change of tone at the deck's end | NOT judged: the table needs each deck's width and the seam's exact place; a deck's end wants an expansion joint as a model |

Not done, plainly: the low sun still divides mesh from ground at most mesh joins (the bounce is level now; what is
left is the sun itself - the ground's own march puts the road in shade where the deferred pass's shadow lets a
little sun by - and it was not run down); markings were only touched where a road ends at a slab; nothing was done
for the far versions of streamed places (the launch mouth from above); verge and grass overlays were looked at in
the pictures only (none crosses a mouth in them); the cost of the two extra branches in `rm_hw_ad` was not measured.
The tool's next step: several patch pairs along a seam instead of one, and seam places from the models' own edges.

## Roads round of 2026-12-05: bridge ends, decks as the physics feels them, the ramps' gaps, dirt roads, tyre tracks
- **The probe** (`places/bridges.cpp` `road_probe_log`, `VIBE_LOG_ROAD_PROBE=1`, called once from `highway_furniture.cpp`): walks every road line (the tracks' too) and logs each stretch where the land AS DRAWN (`lane_ground` + `raymarch_ground_relief`) stands more than 6 cm over the road's surface across its asphalt, and each step of more than 10 cm between two points 0.5 m apart on a wheel's track (`car_ground` and the decks). Before this round: 7 stretches, 13 steps; after: 6 small stretches (largest 0.45 m over 1 m, the race track's access road) and 3 steps (largest 0.17 m). Run it after any change to the road field, the shelf or the decks.
- **Mountain in the castle lane at its bridge, the bump at the station's bridge** (one cause): the field said "far" from the span's very end, so the road's shelf faded over the last 4 m texel BEFORE the deck began - a trench under the deck's 6 m overrun onto the land (`bridges.cpp` kOn) for a car, the hillside drawn over the deck's first metres for the eye; `deck()` too only began at the span's end. Now (`engine/bridge_deck.h` `field_far` / `on_deck`, `highway.cpp` `in_span_far` / `in_deck`): the field turns "far" 6 m inside a bridge over water (a quarter of a short one), and the deck answers for its overrun. `VIBE_OLD_BRIDGE_ENDS=1`: as before.
- **Decks as the physics feels them** (`bridge_deck.h` `collider_tris`, `bridges.cpp` `g_hw_deck_tris`, `world.cpp` with the stone bridge's static triangles): a deck's colliders were axis-aligned boxes round each metre - on a deck that turns and climbs (the interchange's ramps) their corners stood up to a hand over the road beside them: invisible kerbs and walls. Now the deck as drawn is triangles (asphalt with its cross-fall, kerbs, walkways, parapets, sides, underside), in the static world beside the stone bridge's. Tests `[roads][deck]` (< 2 mm off the drawn surface on any heading and grade; the old boxes stood > 10 cm over it). `VIBE_OLD_DECK_BOXES=1`: the boxes.
- **The ramps' 4 m gaps** (`highway.cpp` `deck_of`): a ramp's sheet spans and its flyover lie 4 m apart along the line; the car's deck stopped there and its ground fell to the land under the ramp (steps of 0.2 - 0.5 m). A segment between two deck segments now counts as deck.
- **Dirt roads** (`terrain_rm_main_ground.glsl` hw_dbody block, `_light.glsl`): loose stones thrown out of the ruts onto the crown and toward the loose edge (3 - 6 cm, with height, within 16 m), a washboard ripple a few mm across the ruts in stretches (not at a mouth: `g_hw_apron`), and past the loose edge the land's grass coming back soft instead of a gravel shoulder. Puddles lie in the hollows by themselves (the height).
- **Tyre tracks in the soil** (`engine/soil_tracks.h`, `shaders/track_soil.glsl`, `track_stamp.comp`, `track_rim.comp`, `terrain_rm_pebbles.glsl` `track_soil`, `terrain_rm_main_light.glsl`): the tracks' window round the player (post_fx.cpp, 64 m, 6.25 cm texels) keeps beside the snow's depth a WEAR per texel - a car's wheel adds about 1 a pass at any speed (0.73 walking pace .. 1.05 at 20 m/s), a foot 0.25, nothing standing; it fades with 600 s. The rut is 0.035 (1 - e^(-0.7 wear)) m deep (1.8 cm one pass, 3 cm three), a rim beside it; on soft ground only (earth, grass, dirt roads at 60 %, deeper - x 1.6 - in standing rain; not asphalt, paving, steep ground, water, snow). Drawn: darker packed earth, paler rim, walls in the normal within 30 m, the depth in the screen-space displacement within its reach. **Drawn only** - no car feels them (until [ruts 2026-12-05] below: felt, deeper, a CPU field). **Not replicated**: each client stamps the wheels of the cars it sees (grass_trail.cpp), so two players see the same ruts where both saw the cars pass. Tests `[roads][tracks]`.
- **Cost** (1280x720, render scale 0.5, the dirt access road to the race track filling the view, 2026-12-05 - with other agents' copies of the game on the GPU, so rough): the ground pass (`w_terrain_ground`) 0.32 ms without tyre tracks, 0.82 ms with two rings of ruts across a tenth of the screen; the passes up to `w_ssdm` 4.6 / 5.5 ms. The dirt road's stones and washboard are not switchable and were not measured apart. The deck triangles: 0 ms a frame (the static world's triangle group, built once).
- **Follow-up the same night: the probe's last spots, the ramps driven end to end.** Probe before / after: 6 stretches of land (0.07 - 0.45 m) and 3 steps (0.17 m) -> 1 stretch of 0.06 m (the hill track's first metre, its deck's tip under the lane's texels) and no step. What each was: the castle lane's junction and line 11 / 14 were the probe's own expectation (`highway.h` `line_surface` - the line's nearest point, not the one square across; `other_paving` - where the ground is another road's or the junction's, that one's surface); the hospital road's sstep profile and the castle lane's landing were too steep (`engine/road_profile.h` `eased_even`, `limit_to_fixed`, tests `[roads][profile]`); the cut track's deck now falls with its bed (`cut_track::fall`) and its line starts at the lane's crown; on the south highway's first 14 m (the lip of R1 and R4) the ramps lie at the highway's crown and R4 climbs nothing there (`on_B`: R4's only - R3 flies over those metres and sagged with it).
- **The ramps as a car feels them** (`highway.cpp` `deck_of`): the quick reject looked at a piece's first point only (a flyover's straight pieces are over 16 m long); a sheet over another road's asphalt goes over to that road's surface when it lies within 6 - 20 cm of it (a car on B taken as on a ramp struck the sheet's edge); its cross fall is the drawn deck's (it was 6 cm over it at the edge - a 10 cm edge when the car's ground took the deck in or left it out). The course's lamps, rails and reflector posts are left out under a flyover (`highway_furniture.cpp`): an 8 m lamp of the course stood through R3's and R4's decks and the test car hit its pole at 20 m/s.
- **Driven** (`VIBE_TEST_DRIVE=line:<line>:<from>:<to>[:<m/s>][/...]` - a road line's stretch as the route, legs one after another, no traffic needed: `VIBE_NO_NPC=1`; `[drive] done` now gives the worst jolt - the change of the body's vertical speed in a frame - and `[drive] a wall ahead` logs a face in the car's way): R1, R2, R3 and R4 at 20 m/s from the course onto the south highway and back, the coast road over the station's bridge at 28 m/s. Before: R3 thrown into the parapet (19.9 m/s, bumper off), R2 / R4 jolts 0.6 / 0.3 m/s and corner knocks of 5 - 6 m/s at the gores. After: no damage on any ramp, worst jolts R1 0.12, R2 0.39, R3 0.30, R4 0.37, the bridge 0.04 m/s.

## Junctions, measured: every mouth by rule, the tower's T, gores, pavements (2026-12-11, agent "junctions")

The owner: "make sure that all intersections everywhere are nice and correct, no weird bendings and morphing roads. Saw it
near the skyscraper"; then "do some rework between the parking lot and the road at the skyscraper. Make it flatter at the
intersection and add pavements at both sides of the road". Pictures `build/trshot/junctions_*_before.png` /
`_after.png` (from straight above, made by the road builder itself - `vibe_roadbake --picture`), `junctions_game_*.png`
(the game).

**The ruler: `engine/junction_check.h/.cpp`, `vibe_roadbake --junctions [--strict]`.** Every place where a road's end lies
within 4 m of another road's asphalt edge is an ARM (no list to keep: found from the lines - a road that is not a ramp is
preferred as what it meets), and so is a road's end at a plot (a `kEnd` record) and a model's mouth (`kMouth`, `kGap`: its
way only). Each arm is measured as the game has it: its centre line (heading, bends - a circle through points 4 m either
side), the paving across it every metre (`highway::distance`, the shaders' rule), the surface at both edges and the axis
every 0.5 m (`highway::ground`, a deck where there is one). Kinds: side (a paved road), dirt, lane (one lane: the castle
lane), merge (a ramp, or anything that meets under 30 deg: measured for its bends only - its surface is a sheet), end (at a
plot), mouth. The limits are in `junction_check.cpp` "THE LIMITS" with their reasons; in short, for a side road: meets at
60 deg or more, no bend under 25 m radius within 40 m, 12 m straight (within 4 deg) from the asphalt's edge, width changes
0.12 m/m at most and 0.6 m off its own, cross fall changes 1.5 %/m at most and does not swing side to side by 1.5 %, no
step (a second difference over 0.5 m) over 4.5 cm, the road met no tighter than 150 m within 16 m, and a JUNCTION RECORD
(`kSideMouth` / `kDirtMouth` / `kLane`) - without one the mouth is the field's raw union of two roads. **KNOWN** breaches
(`junction_check::known()`): arms whose fix moves a place's model laid along the road - reported, not failed. The
`[roadbake]` test runs the ruler on the searched network: no arm may break a limit. `--baked` looks at the bake in
`--out` as it is (an old builder's bake too: `roadnet::load(.., any_inputs)`), for a before / after; `--picture <x> <z>
<half> <px> <file.png> ..` draws the roads from above: paving, verge, the surface lit with a contour every 10 cm, centre
lines, junction records (red), arms that break a limit (magenta).

**Before -> after (32 arms; with today's limits 6 broke one, plus the 2 missing records; after: 0, 3 KNOWN - and since the same day, agent "mall5", 0 KNOWN: the shopping centre's three arms below were changed with its model, section "Kestrel Court: marks, paint, the west gate"; `known()` is empty):**

| arm | before | after / what changed |
|---|---|---|
| tower T (south highway) | no junction record: the paving the field's union (the side road's round tip lay on the highway, no corners, the edge line ran on across), 5 deg off square, smoothstep climb | (2026-12-27: with lanes of their own, see the last section) from the gate's FOOT on the highway, square and straight to the gate (`side_road` in `build_south_highway`; from the nearest 8 m station it would need an S), `kSideMouth` record with traffic-light flag (`stop_side = 2`: no give-way dashes, signals.cpp paints the stop line - `road_field.glsl`, `hw_jn[4r+3].z`), level first 14 m and last 12 m, even grade between eased over up to 12 m, points 2 m apart; pavements (below) |
| hospital T | no record, edge step 5.9 cm (a 12 % climb eased over 6 m between 4 m points) | the same rule as the tower: square, record, 2 m points, 12 m ease - step gone |
| Shoreside mouth | bends 17.8 m between 22 and 40 m | `square 7 22` (straight to 22 m, then a long bend) |
| Shoreside gate | 8.6 m bend 9 m before the gate | the last vias on a 12 m arc and 16 m straight (shoreside.roads; `residential.h kRoadVia`) |
| power station mouth | 11.4 m bend 32 m from the course | `square 7 70` in station.roads; the searched way smoothed from 15 m before to 15 m after the square stretch's end (was 30..60 m for all: the same for the default 45). The route beyond moves up to 58 m (the towers of the power lines are placed at start-up and keep off roads) |
| race track access T | a corner (4.2 m) 26 m from the T, steps of 43 cm, width jumping 2 m/m | a curve through its points (`curve_through`), 2 m points, heights by the curve's own metres; home.track's second and third access points moved north (2281, 2268) so it swings west on 70 m curves |
| mall/main (depot crossroads, west arm) | 6.3 m bend 25 m from the T, runs 15 m beside the south highway | KNOWN - unchanged: its pavements, island and crossings are the mall's model (mall_roads.py). Fix: move its first `via` west (a 25 m bend after 14 m straight), then build the model again |
| mall/west at the coast road | straight 5.5 m | KNOWN - unchanged (no `square`: the old curve); `square 7 22` would move its first 45 m by up to 0.8 m under the mall's model |
| mall/west at its gate | 5.4 m bend 10 m before the gate | KNOWN - the gate's approach is the mall's model |
| castle lane (both ends), quarry, hill track, depot (both ends), mall/main's end, the 8 ramp ends, south highway's start, track/pit, airfield / launch / station mouths | ok | ok, unchanged |

**Rules that came out of it** (`highway.cpp`):
- `curve_through(points, n_square, out, step)`: a drawn road's plan - Catmull-Rom, but its first `n_square` points have the
  square's own way, so the square stretch is a straight line and the bend after it starts ON it. Package roads: an explicit
  `square` is straight (two points: between them; three: to the second, the bend from the third as before - so the mall's
  and the depot's roads did not move); no `square` statement: the old curve.
- The tower's and the hospital's roads leave at the gate's foot on the highway (straight AND square), have `kSideMouth`
  records, and climb level-even-level. `kBuilderVersion` 4.
- The race track's access road: a curve, 2 m points, heights along the curve.

**Gores (`engine/ramp_gore.h`, laid by `bridges.cpp place_ramp_gores`)**: the wedge between a ramp's inner edge and the
road (or ramp) it parts from or joins is paved with the ramps' sheet asphalt while it is under `kGoreW` = 3 m wide (where
the hatched gore paint of `home.paint` ends too - `road_paint.cpp kGoreOpen`, keep in step), with a half-round nose where
it widens past that; at both surfaces' heights, 15 cm under each paving's edge; not where the two lie 0.5 m apart in height
(a flyover). The wedge between R1 and R4 where they become the south highway's two lanes is the same rule. Test `[gore]`.
`VIBE_NO_GORE_PAVING=1`: none.

**Pavements (`engine/road_walk.h`, laid by `bridges.cpp place_road_walks`)**: `road <name> .. walk <m>` in
`levels/city/world/home.signs` (road_signs.h `RoadRule::walk`) gives that road a 12 cm kerb 20 cm inside its asphalt's edge and a
footway `walk` m wide each side (paving texture 41, the tower's), round its mouth's corners (the `kSideMouth` record's
radius) and 6 m along the main road's edge; across the side road 2.5 m past the corners a crossing with the kerb dropped to
2 cm over 3 m (1 m ramps); ending 1 m short of the gate. A skirt runs from the footway's back down to the land. The tower
road has `walk 2.0`. Test `[walk]`. `VIBE_NO_ROAD_WALKS=1`: none. Not done: the footway is not in the colliders (12 cm:
people and cars stand on the road's ground under it); grass beyond the verge (4.4 m from the axis of a 6 m road) may show
at the footway's outer 0.2 m; no crossing paint (the signals' code paints the tower's stop line; a zebra would be
signals.cpp's).

**Open**: the cut slopes of two roads' shelves meet in a crease at every T (the field's one road a texel: the shelf is
the nearer road's) - a seam in the grass, not in the paving; the mall's three arms (KNOWN above) need the mall's model built
again with the road; the mouths' shelf seam measures up to 4 cm (side limit 4.5 cm).

## Roads after the traffic re-check: asphalt after a fast travel, pavements one stands on (2026-12-11, agent "roadfix")

Follow-ups of the junctions round and the shopping centre's, found by the traffic re-check above. Pictures
`build/trshot/roadfix_*.png`.

- **Roads drawn as grass after a jump** (`engine/road_field_window.h`, `places/highway_field.cpp hw_poll` /
  `hw_window_changed`; tests `[roadfield]`). *Seen* (the traffic re-check, warm shaders): a run whose held camera stood
  2.8 km from the settings' player position showed the tower's, the hospital's and Shoreside's roads AND the south
  highway as green ground for the whole run - the kerbs, the zebra and the lights standing in a meadow, while the grass
  itself kept off the road. *Cause*: two streamed windows that did not know of each other. The road field (4096 m round
  the eye) is baked again on a worker when the eye is 600 m from its middle and THE OLD WINDOW SERVES MEANWHILE - right
  for a drive (1448 m of it left), wrong for a jump: the old window does not hold the new place. Whatever the baked
  ground texture fills in those frames reads "no road"; and its hash, by the rule of 2026-12-05 ("what goes into that
  hash must not depend on where a streamed window happens to stand"), rightly does not change when the new field comes.
  So the pictures stay. How many levels are lost depends on how long the worker takes: three frames in a quiet moment
  (the far levels' strips and whatever level was being filled), every level when it is starved - a start-up, a place
  streaming in on every core. The same hole, smaller: the far levels (8 and 9: 3.9 and 7.9 km wide) reach beyond the
  field, so their far strips never had a road in them; and an eye that came down from above 3 km (no field up there)
  got a field without the ground being drawn again. *Two rules now*:
  (1) **a jump makes the field at once** - `road_field_window::step`: the eye 600 m from the window's middle: a worker,
  as before; 1000 m or more in one go (the travel menu, a test camera, a start elsewhere), or no window: on the frame's
  own thread, in the frame of the jump (tens of ms, in a frame that is a hitch anyway) - so the ground is never filled
  from a window that does not hold it;
  (2) **when a new road field is taken, the ground it holds road in (its `hw_bbox`) and the window before it did not
  hold is drawn again in the baked ground** - `road_field_window::redo_boxes` (at most four boxes: all of it when there
  was no window or none of it was held, the strips that came in after a drive) handed to `terrain_bake_redraw`, the
  path a region's height tile uses. A level still being filled starts again; boxes worth more than 3 M texels have
  the levels filled again at the usual rate. Cost on a drive: the two far levels' new strips once per 600 m.
  **Rule for whoever keeps what it read from a streamed window: hook the window's change, do not put the window in a
  hash.** `VIBE_ROAD_FIELD_NO_REDO=1`: both rules off (as before).
  *What was looked at*: with the rules on, a fast travel chapel -> tower (4.4 km) and four more moves of the held
  camera (2.4, 0.3, 0.5, 2.7 km) - asphalt everywhere (`roadfix_after_1.png` the tower's T from above, `_2`, `_3`, `_4`,
  `_5`); the log (`VIBE_LOG_TERRAIN_BAKE=1`) shows rule 2 at work: 418 000 and 428 000 texels of level 9 drawn again
  three frames after two of the jumps (those would have stayed roadless), level 8 started again. *NOT shown*: a
  before picture. The run made with the rules off (`roadfix_before_*.png`) was the first run after a terrain shader
  edit of this round: the landscape's full shader was still compiling (372 s) and the simple landscape, which draws
  no road at all, was what the pictures show - they prove nothing either way. A before / after with warm shaders
  (the hook above, the camera 2.8 km from the settings' position) is still to be made.
- **The pavements are solid** (`engine/road_walk.h Floor`, `bridges.cpp place_road_walks`, `road_walk_floor()`; test
  `[walk]` "a pavement is a floor"). The footway and kerb were a drawn mesh only: people stood on the road's ground 12 cm
  under the paving. Now the footway's top, as drawn (its fall along the road, the dropped kerb at the crossing), is a
  FLOOR: `people_ground` takes it (the NPCs' feet, the navigation's ground grid, poles stood "on the ground"), the
  player's floor (`game_loop.cpp ground_at`) and his feet (`player_body.cpp anim_ground_height`) take it, and its
  triangles with the kerb's face are in the static world (`g_hw_deck_tris`: a driven car's wheels climb or are held by
  the 12 cm kerb, a bolt strikes it, an NPC's foot ray finds it). Not boxes: a metre of sloping, slightly turned kerb as
  an axis-aligned box is a lip per metre, and small boxes fill the driven car's obstacle list (900). The placed cars
  (`car_ground`: NPC traffic) do not feel the kerb - they keep to their lanes. **Grass through the paving's outer 0.2 m**:
  the verge's no-grass band ends 4.4 m from a 6 m road's axis, the footway at 4.8 m; each footway segment is now a
  strip of the ground-cover registry (`cover::home().set("road_walks", ..)`, `engine/ground_cover.h`: no grass, turf,
  flower or litter on it or within 0.3 m).
- **The shopping centre's signal poles** (`tools/mall/mall_roads.py junction_poles`, `POLE_VERGE` 5.6 m; only
  `mall.col` changed - the model has no pole): `main:near` and `main:far` stood 9.0 m from the south highway's centre
  line, their heads 7 m right of the lane's middle, over the verge; at 5.6 m (10 cm off the asphalt) the 3.75 m mast arm
  reaches the lane's middle. `west:near` is new (the near way's head stood on the corner pole, 14 m past its stop
  line): the coast road's south verge, 19 m before the mouth, 5.6 m out. `west:far` stays at 5.95 m (a ramp's deck).
- **The heath and the race track's access road** (`engine/heath.h kAccess`, `heath_region.glsl kHeathAccess`): the
  heath was kept off the road's line of before the junctions round. The shader cannot read a file, so the line is
  still numbers in the two twins - home.track's five `access` points - but the test `[heath][track]` now holds them
  against the file, as it holds the lap's 33 points: the road moves, the test says so.
- **The runway's long lines to 2.5 km** (`tools/paint/paint_lib.py`: every `p_*` takes `range=<m>`;
  `make_airfield.py mark(.., far=RWY_FAR)`): the two edge lines and the centre line's 22 dashes carry `range 2500` in
  `airfield.paint` (by their 0.9 m they ended at 1.35 km, before the threshold bars and the numbers).
- **A ramp's sheet comes down onto the road it joins** (`bridges.cpp place_bridges`): a sheet lies 5 cm over the ground's road, and
  where it ended on the south highway's first metres that was a step with a shadow across the lanes. Over its last 8 m
  it comes down to 1 cm, as a deck's overrun does. `VIBE_SHEET_LIP=1`: as before. Seen (`roadfix_after_3.png`): no step
  across the lanes; the sheet's outer corner still stands out over the verge where the sheet is wider than the road
  under it (a dark edge 2 m long) - open.
- **Not checked in the game**: somebody standing on the footway (the floor is unit-tested, the picture shows the paving
  and no grass through it: `roadfix_after_2.png`); a car's wheel at the kerb; the runway's lines from 1.4 - 2.5 km (the
  picture taken, `roadfix_after_6.png`, is from too far: the airfield is its far stand-in there).
- **Not done**: the wavy lane lines on the coast road by the shopping centre's west mouth (the field's 4 m cells under
  two junction records and a ramp's merge - not cheap); no NPC route uses the footway yet (the traffic session's);
  the placed cars and the kerb (above).

## Exits and junctions: the standard, an inventory, what the bake now refuses (2026-12-12, agent "exits")

The owner: "every highway exit and junction must be clear and correct: a driver must be able to see where an exit
starts, where it goes, and drive it without surprises". Built on "Junctions, measured" above (the ruler, the gores,
the pavements) and the paint files. Pictures `build/trshot/exits_<name>_before.png` / `_after.png`: from straight above,
made by the road builder (`vibe_roadbake --picture`, which since this round also draws the ramps' sheets as their mesh
is laid and the paint of `home.paint`; `--baked --out <an older bake>` draws that bake with the paint file beside it).

**THE STANDARD** (what an exit, a merge or a junction of the level keeps; *checked*: `vibe_roadbake --junctions
--strict` and the `[roadbake]` test fail on it; *by rule*: one generator lays it for every such place; *by eye*: no
data to check it from yet):

| # | rule | how it is held |
|---|---|---|
| 1 | A lane that leaves or joins a through road (a slip lane) opens / closes over a TAPER of 50 m from the road's own edge line, and is 100 m long or more, taper included | *checked* (`Arm::slip / taper / lane`); the taper is `engine/ramp_taper.h`, used by the sheet's mesh, its paint and the check |
| 2 | A ramp has no bend under 40 m radius within 120 m of its end, and the road its lane lies on none under 150 m along the lane | *checked* (`kRampArm`, `kLaneRoadR`) |
| 3 | The wedge where a ramp parts from or joins its road is paved (`ramp_gore.h`) and painted with CHEVRONS, their point toward the traffic that comes at it; one gore a wedge | *by rule* (`road_paint.cpp`); the test holds two anchored halves a gore |
| 4 | Edge lines follow the real edges: a ramp's outer line runs out of the road's edge line along the taper; the line between a lane and its road is broken (4 m / 2 m); NO SOLID LINE ACROSS A MOUTH - a road's or a ramp's edge line is 1 m of every 2 across a side road's mouth and its corners | *checked* (`Arm::solid_across`: no solid line of `home.paint` in a mouth) + *by rule* (the ground's shader for the roads' own lines) |
| 5 | Lane lines run on through a mouth without a step: the road's lines in a mouth are laid along its BEND (`hw_jn[4r+2].w`), not along a chord | *by rule* (`road_field.glsl`, `highway.cpp bake`) |
| 6 | Every road that leaves a through road is the way to a DESTINATION of `home.signs` - the sign rules then stand a direction board before it and a fingerpost at it, and a confirming board after | *checked* (`Arm::signed_for`; `junction_check::destinations()`) |
| 7 | A side road gives way or stops where it meets its road (give-way dashes / a stop line by its junction record, the sign by `home.signs` `mouth`); a junction with lights has their stop lines | *checked* as "has a junction record" (the ruler of 2026-12-11) |
| 8 | Road signs keep 1.5 m clear of paving. Signal bases and cabinets stay outside the road and slip lanes. | Signs use `road_signs.h foot_clear`. [Signal placement](#signal-placement) checks both the authored and runtime positions. Other furniture needs visual review. |
| 9 | The ground is level across a joint: no step over 4.5 cm (side road), a ramp's sheet comes down to 1 cm over the road it ends on | *checked* for side roads, dirt roads, lanes and plot ends; a merge's sheet *by eye* |
| 10 | The NPC traffic's lanes are where the paint says: a lane leaving for a ramp has reached the ramp's middle 35 m in, inside the taper's paving | *by rule* (`commute.cpp kBlend` 35 m against `ramp_taper::kLen` 50 m: worked out, not run); the turns at mouths: `[roadfit]` |

**The chevrons one by one (2026-12-29).** They were two hatched halves of the wedge with their stripes counted along one straight direction: where a ramp bends away the wedge's
middle bends too, and the halves met half a metre beside each other. Now `road_paint.cpp` lays each as a polyline of three points, its point on the middle line, its arms out to the
two edges. And no verge grass on a gore's paving: the near-ground bake asks `ramp_gore_at` (`veg_stream.cpp`), else the two roads' verges met there with blades in the asphalt.
- **A ramp leans with its road through the whole paved wedge** (`city_roads.cpp`, `Line::lean`; `kBuilderVersion` 15). It let go of the road's slope from the first metre of the gap on;
  where it does not climb (R1's start, R2's end on the coast road) its inner edge sank under the road's verge, and grass lay over the last chevrons and the edge line. All of it to
  `ramp_gore::kGoreW` (3 m) now, its own crown 7 m further on.
- **The nose follows the land.** It was level: on a road that falls 7 % it stood 20 cm over the grass, on one that climbs it lay under it. It goes on at the wedge's own grade, 6 cm over
  the land at least, and its rim runs into it (`place_ramp_gores`).
- **A flyover overhead is not the road beside it**: `ramp_gore::find` gets the roads' heights (`Other::y`, `ramp_y`) and leaves out what lies over `kLevel` 1.5 m higher or lower, as
  `road_paint.cpp` does. The paint ends where the paving does (the gap's `kGoreOpen`, between two points of the ramp): at R2's end it ran on to the next point, 4 m into the grass.
- **A ramp has metres of its own** (`road_wear.h` `kRamp`: along it from its start, across it from its middle; `bridges.cpp`'s sheets, gores and wall fillets, read by `road_mesh.glsl`).
  Its wheel tracks, repairs and cracks run with it. By the world's place alone the shader asked the road field, whose nearest cell is the ramp's or the road's by turns.
- **A ramp's cell in the field carries the road beside it** (`highway.cpp`: within 16 m of a road, that road's metres, width and distance; a ramp is a shelf there and has no use for its
  own). The read between a road's cell and a ramp's ran from the one's metres to the other's, hundreds within 4 m: patches and seams drawn as pale threads along the asphalt's edge.
- **Weathered tar is dull** (`road_field.glsl`: the joints of repairs, sealed cracks; gloss 0.75 / 0.8 -> 0.42).

**THE INVENTORY** (34 places: the 32 arms of the ruler, the service station's two ways as one, the tower's car park).
"ok" = keeps the standard by the check and by the pictures there are; *game* = not looked at in the game this round.

| exit / junction | what failed | what changed | picture |
|---|---|---|---|
| R1 off the course (eastbound -> south), 208 m lane | began SQUARE at full width; plain hatch | taper; chevrons | `exits_r1r4_west`, `exits_mall_west` |
| R4 onto the course (south -> westbound), 152 m | ended square | taper (no gore: it comes down from its deck beside the road) | `exits_r1r4_west` |
| R2 off the south highway (northbound -> course east), 146 m | began square; **the south highway itself has a CORNER beside the lane** - 42 degrees in 16 m, 76 - 92 m from its start (a 22 m bend on a 100 km/h road; R2's lane turns with it at 24 m) | taper. The corner: an arc of 100 m since 2026-12-26 (below) | `exits_r2_south`, `exits_south_corner_before/_after/_proposed` |
| R2 onto the course (eastbound), 208 m | ended square | taper; chevrons | `exits_r2r3_east`, `exits_gore_r2_course` |
| R3 off the course (westbound -> south, the flyover) | its lane was 56 m, taper included; began square | begins 70 m earlier (`kR3Lane` 400): 126 m; taper; chevrons | `exits_r2r3_east`, `exits_gore_r3_course` |
| R3 onto the south highway (southbound) | lane 63 m; a KINK where it comes down onto it (a 6.5 m bend 60 m from its end); ended square | taper. Lands 175 m round, lane 116 m since 2026-12-26 (below) | `exits_r3_south` |
| R1 + R4 become the south highway's two lanes | two gores laid on each other at its start (R2's and R4's are one wedge) - as chevrons: crosses | one gore a wedge | `exits_south_start` |
| the shopping centre's west road on the course (lights) | THE SLIP LANE'S SOLID EDGE LINE RAN ACROSS ITS MOUTH (it leaves the course through R1's lane); the course's lines stepped 6 - 16 cm sideways at the mouth's box (a 706 m bend laid as a chord); no destination | the line is broken across the mouth; the lines follow the bend; `dest mall` | `exits_mall_west` |
| the crossroads: shopping centre's main road / works depot's road on the south highway (lights) | the highway's lines stepped 10 - 29 cm at the box (a 393 m bend); neither road a destination | the bend; `dest mall_main`, `dest depot` | *game* |
| Shoreside's road on the south highway | `shore-left-in` and `shore-left-out` (commuters' turns) each gave way to the other: a car stood until the 40 s rule | traffic lights since 2026-12-26 (below) | *game* |
| the tower's T (lights, pavements) | - | ok (stop lines, zebra, record: the rounds of 2026-12-11) | `jx_tower_top` (2026-12-11) |
| the tower's car park gate / exit | not judged: no data on it in the road network (the gate and the park's lanes are the tower's model and `commute_setup`) | - | *game* |
| the hospital's T | - | ok | - |
| the power station's road on the course | no destination | `dest power` (and its name board) | - |
| the race track's access road on the south highway (dirt) | no destination | `dest track` | - |
| the hill track on the castle lane (dirt) | no destination | `dest hilltrack` | - |
| the castle lane on the course; the quarry's haul road; the airfield's, launch site's and service station's mouths | - | ok (signed since 2026-12-03) | - |
| the roads' ends at their plots (castle car park, hospital, Shoreside, depot, shopping centre x 2), the track's pit lane | - | ok | - |

**What was built.**
- **The taper** (`engine/ramp_taper.h`; tests `[taper]`): where a ramp's end lies on a road's paving beside it (and still
  does 25 m on; not a lane OF the road - the two that become the south highway), the lane's outer edge line runs from
  the road's own edge line (5.1 m from its centre) to its place (26 cm inside the lane's full width) over 50 m, the
  asphalt 26 cm beyond it. Three users: the sheet's mesh (`bridges.cpp place_bridges`: a station's half widths
  `St::f`; `VIBE_NO_RAMP_TAPER=1`: square, as before), the paint (`road_paint.cpp`), the check. The ramp's LINE did not
  move: the cars' lanes, the shelf and the car's ground on the sheet are as they were; beyond the taper the shelf is
  the gravel the field draws under every ramp.
- **Chevrons** (`road_paint.cpp`; `engine/paint.h` `anchor X Z` - a hatch's stripes are counted from that point, so two
  hatches with mirrored angles meet stripe on stripe; the bake makes the hatch's box longer on one side until its middle
  lies whole spacings from the anchor - no change to the shader or the decal; test `[paint]` "a hatch's anchor"): a gore
  is two halves either side of its middle line, 45 degrees off the traffic's way.
- **A line across a mouth** (`road_paint.cpp in_mouth`): stations a metre apart within 40 m of a side road's junction
  record; a ramp's outer line inside the mouth (the side road's width and its corners) is `dash 1.0 1.0`.
- **The road's lines through a mouth follow its bend** (`highway.cpp bake` -> `hw_jn[4r+2].w`, `road_field.glsl
  rm_hw_jn_surface` `uc`): for a square mouth (kinds 3 and 5) the shader lays the road it leaves from the record - as a
  straight line through J, blended back to the field's curved distance between 9 and 15 m either side. On a bend that
  is a chord 30 m long with a step at both ends: 16 cm at the shopping centre's west mouth, 29 cm at the crossroads -
  one cause of "wavy lane lines" there (the other named on 2026-12-11, the field's cells under a ramp's merge, is not
  touched). The bend is measured as the field has that road (its signed distance 10 m either side of J on the tangent).
  The paving's edge and the ground are NOT changed (they stay with the chord: `rm_jn_xh`, `junction_ad`).
- **R3's lane off the course** is 70 m longer (`build_interchange kR3Lane`): points added at the ramp's far end only -
  its chainage, spans and deck are where they were.
- **Destinations** (`home.signs`): the shopping centre (two ways in, one name: a board shows a name once), the works
  depot, the race track, the power station, the hill track.
- **The check** (`junction_check.cpp`; `kBuilderVersion` 5; `home.roadnet` and `home.paint` baked again): rules 1, 2, 4,
  6 above. KNOWN (reported, not failed): `interchange/r2` at the south highway (see `junction_check.cpp known()`).
- **The corner, the landing and the lights (2026-12-26, `kBuilderVersion` 9).**
  - *The south highway's corner* (42 degrees in 16 m, 85 m after its start) is an arc of about 100 m, always
    (`build_south_highway`; it was the opt-in `VIBE_SOUTH_BEND`). Only the stretch before the bend is sampled again; every
    point after it stays where it was, so no `leave` further on snaps to another point. Cars that stood in the corner were
    clipped by the one behind and held each other: 8 - 9 waits of over 40 s on R2 in a rush hour, 2 after.
  - *R3's landing* (`build_interchange`): the flyover comes down 15 m beside the highway, runs along it and only then
    closes in. 175 m of radius where it was a 6.5 m kink, a merging lane of 116 m where it was 63. **Why 15 m**: at 10.5
    and 12 m the deck came down, rose again over the cutting's edge and came down a second time, its abutment on the
    highway's edge line. A ramp whose end direction alone is right can still come down ACROSS the lanes: the junction
    check does not see that; print the lines (`vibe_roadbake --print`) and look at the offset beside the highway.
  - *Its wall* (`bridges.cpp place_ramp_walls`): where the wall stands over 3 m out from the ramp its top is asphalt, a
    hard shoulder, with a metre of concrete before the parapet; a wall goes on across one or two stations that have none.
    A flyover's abutment is trimmed to stay 1.5 m off any other road's asphalt.
  - *No sign in a ramp's wall* (`highway_furniture.cpp in_ramp_wall`): a foot within 12 m of a ramp's line that lies
    higher than the road is not a place for a sign. A board stood in R3's wall, its back across the shoulder.
  - *Shoreside's mouth has traffic lights* (`signals.cpp` "shoreside", `signal_plan.h turner`; the record's
    `stop_side`): `VIBE_NO_SHORE_SIGNALS=1` gives the old give-way mouth back.
  - After moving any of these: bake, the junction recipe of the shopping centre (its painted EXIT lies on the slip lane),
    `vibe_navbake`, the server's level.

**Two turns that cross at a mouth without lights** (`src/npc`): `shore-left-in` and `shore-left-out` were both `minor`, and
`commute.cpp` gives a minor lane a conflict with EVERY lane it crosses, so each waited for the other. At Shoreside the lights
settled it; any other mouth without lights that gets both turns needs a rank between them.

**Not looked at in the game** (the owner was playing on this PC for the whole round and the test PC was off; every
picture of this round is the builder's): the tapers, chevrons and the broken line as drawn; the lines' bend term (a
terrain shader edit - the first run compiles); the new boards; a drive through R3 and R2; the tower's car park exit;
the mall's main road in its 14 m cutting by the power line's tower. **Open**: the KNOWN arm; the wedge of gravel
between a taper and the old square end is the field's shelf (level, 5 cm under the sheet) - if it reads as a patch,
narrow the ramp's shelf in the field by the same rule; the paving's edge in a mouth on a bend still follows the chord
(6 - 29 cm against the lines); arrows on the lanes and a board AT the gore (signs keep off ramps: `road_signs.h`).

## Lines that run through (2026-12-25)

The owner: "check if lines have no jitter at junctions (i see sometimes small bends and distortions)". What was wrong, and the rules now:

- **One place for the edge line**: 3.75 m from the centre line (x the road's width class), `ramp_taper::kRoadLine`, as `road_field.glsl rm_hw_asphalt` paints it. Bridge decks and ramps had it at 5.1 m: every bridge's edge lines stood 1.35 m beside the road's.
- **A ramp that becomes a lane of a road** (`ramp_taper.h Merge`: R1 and R4 where the south highway begins): its lines run in to the road's edge line and centre line over 34 m, solid, and its sheet and the gore between the two lie by the ROAD's cross fall (the sheets' inner edges lay under the ground). `kBuilderVersion` 7.
- **A square start** (`Line::square0`): the field's texels just behind it carry the road's own sign, or the shader's blend draws a scrap of road beside its corner.
- **Metres along a road** are written in the field from the MIDDLE of that road (`bake_field ref_of`): 24 bits of millimetres reach 8.4 km, and a road whose count starts at 40000 was cut off to one value - a solid centre line, no wear along it.
- **A side road's mouth**: its edge lines end short of the give-way dashes; its edge dust fades in beyond the mouth.
- **Pavements**: pavers (texture 41) are tinted 0.52 0.55 0.58 (an albedo of 0.2) in every `place.pkg` and in code, and matt underfoot; at 1.0 they burnt out to white beside the asphalt.

## The hotel's junction and its gate plaza (2026-12-27)

The tower's side road used to be 30 m of two-lane road to one gate. It is now a junction with a lane for every stream:

| | |
|---|---|
| the south highway, 56 m either side of the junction (eased in over 72 m) | 2.4 m wider each side: two lanes each way. Southbound the inner lane goes straight on and the outer waits to turn right into the hotel; northbound the inner waits to turn left and the outer goes straight on (it swings out and back, radius 230 m) |
| the hotel's road | two lanes in (from the south inner, from the north outer), two out (to the north inner, to the south outer). Past the junction each way out has the spare lane to get up to speed in, then merges |
| the plaza | four gates in (north of the axis: to the right as one drives in), four out; two gates to a road lane |

**One set of numbers: `engine/gate_junction.h`.** The road builder (a `kBay` record with `kTagLanes`: `highway::bay_widen`), the
ground's shader (`road_field.glsl`), the lanes (`engine/gate_lanes.h`), the paint (`engine/gate_paint.h`), the lights
(`signal_plan.h plan_lanes`, `places/signals.cpp`), the booms (`places/gates.cpp`) and the model (`tools/tower/make_gate_plaza.py`
reads the header) all go by it. To change it: the header, then `vibe_roadbake`, then the Blender script and
`vibe_placepack levels/city/places/tower_gate --far 800`. The car park's kerb is open for it in `make_tower.py` (`GATE_HALF`).

- **The lights** have six lanes and three phases: the highway straight on (with the walkers over the hotel's road), the left turn
  in, the way out. Three ways cross nobody's and count as `TcApproach::aside` (`npc/traffic_centre.h`): the northbound through
  lane (always green), the right turn in and the right turn out. Who drives there does not hold up the change of the lights.
- **The commuters** take the gates in turn: lanes of one `CommuteLane::bank` are one choice, and every planned trip passes the
  next of them.
- **Service vehicles** plan on the road graph, whose roads have one lane each way. A junction with more lanes gives it its WAYS
  (`RoadGraph::LineIn::way`, `service_sites::add_ways`): a route that passes a way's two ends takes the way's points between them.
- **Everything beside the road moves out with it**: pavements (`bridges.cpp`), road signs (`road_signs.h Input::widen`), masts;
  the junction check compares widths with the widening.
- Tests: `tests/test_gate_junction.cpp` (`[hotel]`): lanes on the paving without a kink, streams that never share a lane, lights
  that are never green together for ways that cross, a lane for each gate, the road graph's ways, the ambulances, the gates' turns.
- **Who comes from where**: the harbour is a home of the commuters since then (`island_traffic.cpp`, `CommuteSetup::Home::every`: every
  fifth of the tower's drivers), so that both turns in and both ways out are used. A home added like this has no share of the draw:
  the drivers of an older save keep theirs.
- **A save from before the lanes changed** names lanes by number. `Commute::restore_moving` keeps a trip only while its way lies on the
  lanes it names; the driver of any other is at home and sets out again.
- **A lane has to END where the next one begins.** `park-in` stopped a metre short of aisle-1, was bent to meet it, and lay 1.6 m off
  its line past aisle-2 - whose lane was then laid like a slip lane, a diagonal over the first bays: a car parked there held up all that came.
- `levels/city/world/home.server.level` holds the junction and the eight booms: written again with `VIBE_DUMP_LEVEL`.

### The airbase's junction: the same machine (2026-12-27, later)

The owner: "at the airport we also need 4 lane exit and entry, highway and the road, also more checkpoints". `engine/gate_sites.h`
lists the places with such a junction (`Who::Hotel`, `Who::Airbase`); the lanes, the road graph, the lights, the booms, the paint and
the tests go through that list. The third one is Shoreside's, without the gates (below).

- **The base's road is data now**: `levels/city/places/airfield/airfield.roads`, `lanes 2` (`place_roads.h`): two lanes each way and the
  main road widened round its mouth. Its last 200 m used to be a model of two lanes and its mouth a record of its own.
- **The coast road is a ring**, so its through traffic is the NPC world's (`npc_traffic.cpp`), which knows one lane each way:
  `npc::Road::Swing` moves that lane out round the one that waits to turn left (`gate_junction::swings`).
- **The widened road carries a wider shelf**: the land beside it rises further out. What is built there asks for the ground
  (`vibe_roadbake --at`), it does not work it out from the road's middle: that was 1.3 m wrong at the bus station.

### Shoreside's junction: the same lanes, no gates (2026-12-27, evening)

Three quarters of all waits over 40 s on the island were here: one lane out for both ways, and on the highway everybody stood behind
the one that waited to turn left in. `Who::Shoreside` in `engine/gate_sites.h`, `Site::gates` false.

- **The highway** is widened as at the hotel: a lane to wait in before the left turn, one that goes straight on beside it, and one to
  turn right from. The road leaves to the EAST, so `gate_lanes.h` counts in *near* (the side road on its right) and *far*, not in south
  and north.
- **The side road** is 6 m wide and stays so further on: a record of its own (`kFanWiden`, `kFanAt`) makes room for three lanes over its
  first 48 m - one in (3.0 m right of the middle), out to the left on the middle, out to the right 3.0 m -, eased into one each way
  until 66 m. Corners `kSideCorner` 11.4 m (a mouth's record holds 14.5 m from the axis).
- **The lights** (`signal_plan.h plan_lanes`, `Side`): as at the hotel, but the right turn in has red while the left turn in has green -
  both end on the one lane in.
- `Lanes::ways()` has a fifth way: straight on, the far way, so that a lorry or an ambulance does not stand in the waiting lane.
- Simulated (13 worlds, 7 days each, somebody near): waits over 40 s 926 -> 422, of them on the south highway 333 -> 0, at Shoreside's
  way out 294 -> 166 (the morning's queue; it moves). In the game, rush hour, three runs: 22 / 16 / 18 cars that waited long -> 4 / 2 / 3.
