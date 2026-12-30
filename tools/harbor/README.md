# Port Shoreside

From the hotel drive south along the coast highway. Take the eastbound side road at the first port junction. The staff parking and southern container stacks are on the right, with freight handling on the left. The four outdoor counters and dining terraces are at the south edge of the hotel car park. The light towers mark the entrance to the basin.

The Blender model uses east, north and height in metres from the top of the quay. The package uses east, height and south. Its origin and the access road endpoint must agree in height. The solid driving pad doubles as the walking surface. Keep the land stamp inside the breakwater so boats have water under them.

Regenerate from the repository root with a built checkout.

```powershell
blender -b -t 4 --python-exit-code 1 --python tools/harbor/make_harbor.py
build/vibe_placepack.exe levels/city/places/harbor --far 1200
build/vibe_navbake.exe levels/city/places/harbor
blender -b -t 4 --python-exit-code 1 --python tools/harbor/make_quayside.py
build/vibe_placepack.exe levels/city/places/quayside --far 1200
build/vibe_navbake.exe levels/city/places/quayside
build/vibe_roadbake.exe
build/vibe_roadbake.exe --check
```

The gantry shuttles one red container between the ship and the quay on a 60-second loop. The main mesh groups trolley, hoist and freight are animated in package_stream.cpp. Keep their anchor heights and stack positions in sync with src/engine/harbor_crane.h. The shore stacks and trailer stay fixed. Marea carries its own stack colliders. The two sailboats ride the waves alongside their landings. The military cargo ship comes in through the entrance and backs out on a five-minute cycle ([below](#the-military-cargo-ship-at-berth-03-2026-12-25)). Two electric forklifts carry pallets in fenced lanes. The forklifts and hoisted load are visual scenery. Parking uses the game's parked car system. The quayside counters face north towards the hotel. Walk around either side of a counter to enter the dining room. Waiters visit occupied tables. Changes to the generated seats and checkout anchors require a fresh navigation bake.

The four paint schemes are horizontal strips in harbor/cargo.png. The two Higgsfield sheets in quayside/art.png and quayside/shelves.png are indexed in reading order, with the upper 30 percent of each art quadrant used above the counter. Material slots 60 to 62 use the UVs exported by the Blender scripts.

## The harbour made again (2026-12-22)

`harbor_kit.py` holds every model of the port: the quay edge (nosing, ladders, chained rubber fenders, cast bollards), the pile jetties, the gantry crane, the coaster, the freight hall, the forklifts, the yachts, the fishing boat, the parked machines, the office cabins and the trades' corners. `make_harbor.py` places them. What is made inside `with fine('<zone>', metres)` goes to `detail.mesh`, a second layer that streams in at 260 m and draws each zone within its own distance; `detail.col` lists the zones.

- **The crane** stands on legs 20 m apart (y 35 and 55), so the 12 m box passes between them. The trolley carries the operator's cab. The groups trolley, hoist and freight still follow `src/engine/harbor_crane.h`.
- **Who drives**: `harbor_people_views` (`levels/city/code/harbor_life.cpp`) seats a worker on each forklift and one in the crane's cab.
- **The trades**: `harbor.nav` has the spot kinds `weld`, `fit` and `paint` beside `tech`, `sweep`, `marshal` and `group`. Each gives a pose, a clip and a tool in the hand (`npc_people.cpp` spot_manner, `npc_world.cpp` kTorch, kHammer, kRoller).
- **Sounds**: `assets/sounds/harbor/` (generated with Higgsfield, loops cross-faded). `harbor_life_tick` plays them where they come from: the crane and the forklifts by their speed, the ship's horn, the quay, the nearest welder and hammer. The files load when somebody comes within 900 m.

## Marea at berth 02

Harbour package version 3 separates `marea` and `marea_gear` from the quay. The [ship body](../../src/engine/harbor_ship.h) includes the hull, deckhouse and twelve container stacks. Keep its boxes in sync with `coaster()` in the [harbour kit](harbor_kit.py). Changes to the hull require regenerating the main, detail, collision, far and navigation files together.

[Marea's Blender parts](marea.py) use the ship frame in metres. The main mesh holds the profile, launch cabins, deck machinery, bridge and anchors. Keep the small fittings in `marea_gear` (60 m), `marea_gear_aft` (52 m) and `marea_gear_fore` (48 m). The package streamer applies the ship transform to these groups. The gangway and lines have separate transforms. Keep the top of the crane landing free of corrugations.

The hull uses [ship paint](../../shaders/ship_paint.glsl) at material index -78. Both sides use longitudinal position and height above the quay for UVs. Keep these coordinates continuous across courses so runoff and welds line up. The calm waterline is at -4.18 m. The UVs stay on the ship as it pitches and rolls.

The ship samples six pairs of points along its waterline. The spring and damping forces at these points let long swells lift the ship while short chop largely cancels out. A pair of horizontal restraints models the combined moorings. The four rendered lines and gangway follow the ship at one end and stay pinned to the quay at the other. The crane load follows the ship until lifted clear. Its wires stay anchored to the trolley.

The ship and the two yachts share the [distance rules for physics](../../docs/systems/places.md#distance-and-physics-work). Outside the interaction range the ships follow low-rate swell without rigid bodies. It runs locally on each peer. Only the two yachts use the mooring network packet. The [boat tests](../../tests/test_gannet_boats.cpp) cover wave response, deck motion, anchored endpoints, transfer and unloading.

## The military cargo ship at berth 03 (2026-12-25)

"Stannard", L 417: the ship that comes in through the heads every twelve minutes and lies at the jetty for eighty seconds. Her round (2026-12-26, `engine/cargo_ship.h Way`): in bow first, off the jetty astern, a swing to starboard in the middle of the basin on her thrusters, out through the heads bow first, a wide turn to port at sea. The marks in the basin leave her 2.5 m of room at the least; a new thing in the basin goes into the list of `tests/test_cargo_ship.cpp`. While she is not in line with the world's axes the player's step is taken in her own frame (`Turned`, `CargoShipState::walk`). She is not in the harbour's package: her model and her rules are files of their own.

```powershell
blender -b -t 4 --python-exit-code 1 --python tools/harbor/make_cargo_ship.py    # assets/boats/cargo_ship.mesh, .2.mesh, .col (seconds)
blender -b --python tools/harbor/make_ship_tex.py -- <folder of the raw pictures>   # levels/city/places/cargo_ship/tex (only for new pictures)
```

- **Model**: `make_cargo_ship.py` runs `cargo_ship_kit.py` (shapes, walls with openings, stairs, the writer), `_hull.py` (the lines, the shell, what is fixed to it), `_deck.py` (the deck, cranes, cargo, vehicles, the gun, the flight deck), `_house.py` (the superstructure, funnel, mast, boats) and `_inside.py` (vehicle hold, engine control room, mess with galley, crew cabin, wheelhouse, chart corner). Metres in her own frame: x to the bow, y to port, z up from the waterline; the game gets x, z, -y. 96 m long, 16.4 m broad, 4.6 m deep, four decks at 2.6, 7.0, 9.8 and 12.6 m.
- **Detail zones**: a group is `<zone>.<material>`; `d<metres>_<name>` is drawn within that many metres only. Everything else has its own levels of detail (`mesh_lod.h`). `ramp`, `scan1` and `scan2` are modelled round their pivots.
- **`cargo_ship.col`**: `box` what one walks on and against, `lamp` a light (`room` burns by day too, `deck` at night), `pivot` a radar scanner's axle.
- **Rules** (`src/engine/cargo_ship.h`, pure): her pose from the harbour's clock with a slow heave and roll, the ramp's angle for any tide, the boxes in the world. **Engine** (`levels/city/code/cargo_ship.cpp`): loading, drawing, the kinematic body for shots, crates and boats, the player's floor and carry, wash, exhaust, lamps.
- **Getting aboard**: `ship_jetty()` in `harbor_kit.py` is a jetty from the quay along her port side. Her vehicle door comes down onto it at 117 to 126 s of the clock and is up again at 179 s, six seconds before she moves. The horn sounds at 172 s. Who is aboard then sails with her.
- **Wake**: `ship_source` (`src/engine/speedboat_wake.h`) gives the local water solver a sixth hull; `ship_forcing` in `water_solver.comp` thrusts the water aside at the end that goes ahead and lays foam along her sides and astern. It lives in the solver's window, 50 m round the eye; from farther off there is only spray.
- **Paint**: texture slots 80 to 87 (`kTexShip`); `shaders/naval_finish.glsl` adds plates, welds, frames, runs of rust and the waterline from the UVs, which are ship metres.
- **Pictures**: `VIBE_TEST_ANIM_TIME` holds the harbour's clock: 150 at the jetty, 60 to 90 on the way in, 0 out at sea; `VIBE_TEST_ANIM_FROM` lets it run from there.
- **Tests**: `vibe_tests "[cargo_ship]"` (the opening, Marea, the ramp at every tide, the decks against the mesh, the walk from the ramp to the bridge).

Change her size only together with `kHalfLength`, `kHalfBeam`, the jetty and the tests: the breakwater's opening is 40 m, Marea's stern lies 5 m from her bow.

## Moored yachts

Alba is the red yacht at the southern jetty. Solveig is the blue one at the northern jetty. In harbour package version 2 the `alba` and `solveig` groups carry each entire hull and rig. The renderer instances `hawser.rope` along the four lines. Keep their 25 cm segment length in sync with [the vessel physics](../../src/engine/gannet_boats.h).

The [wave transmission function](../../shaders/harbor_waves.glsl) is shared by the CPU surface sampler, projected grid and ray intersection. The breakwaters admit 12% of the open-water amplitude at the jetties and gradually admit full swell towards the entrance. The mean level, tide and local wakes stay independent of this factor.

The boats sample water height and current at eight points. Wind, mooring tension and fender contact also act on each body. A player standing on the moving deck is carried by it. The [Blender kit](harbor_kit.py) leaves the hulls out of the static collision and navigation bake. If you move a landing or change the hull shape, update the berths, cleats, fenders and collision boxes in `setup_yacht` and `forces`. Rebuild the main, far and navigation files together. Run the [mooring tests](../../tests/test_gannet_boats.cpp) with the `boats` tag.

## Speedboat wakes

Each boat sends [its wetted hull and steering state](../../src/engine/speedboat_wake.h) to the [local water solver](../../shaders/water_solver.comp). A tapered pressure footprint displaces water along the hull. Two jets push opposite the outboards' thrust. The solver transports the resulting waves and foam through the same cells as the current and shore wash. Releasing the throttle leaves the hull wave while the propeller wash subsides.

The [model](make_speedboat.py) keeps the clamps on the transom. Each motor turns about its own pin. Each three-blade propeller then turns about the steered shaft, clockwise on starboard and counterclockwise on port when viewed from astern in forward gear. The [boat](../../src/engine/speedboat.h) uses engine speed and a 1.85 reduction for shaft speed. Each disc samples the water and bottom at its hub. A dry propeller spins freely and transfers no momentum. On the network the boat flags carry steering and signed drive alongside the existing engine speed.

Each wet propeller supplies a force on the boat and a reaction along its shaft to the surface layer. The solver distributes the reaction across a widening jet. Short-lived air bubbles leave the blades, slow into the sampled current and rise to the local waterline. The simulation resolves the bulk flow around each propeller. Individual blades are animated geometry.

Deep water wakes up in 3.2 m tiles around the recent track. The active area widens as waves travel away, then fades over the last half second of a seven-second history. The camera window is 102.4 m across. The projected grid and the close-up intersection use the same local height offset, limited to 32 cm down and 55 cm up. A hull that hops off a crest keeps its foam source for about half a second, so the trail thins there instead of ending in a straight edge. Spray leaves the water in two places on each side: a low sheet where the keel meets the surface and the drops off the chine. The harbour attenuates incoming swell independently.

Use the boat tests for coupling and track lifetime. With `VIBE_LOG_SOLVER=1` the game samples the water 5, 8, 12 and 16 m behind each active hull and logs the lowest and highest surface relative to the local level and the peak current. Per-shaft logs give the mean current in the jet from 0.4 to 1.6 m downstream. Positive means aft.

For a clear run from the harbour entrance, use `VIBE_TEST_BOAT=160,1,1,0.12,2` with the camera near (2350, 22, 4460). Test camera 2 follows from 24 m back. Camera 3 looks at the shafts under water. Camera 4 looks across the transom. Camera 5 looks back from the helm and camera 6 looks down into the cockpit. Camera 7 follows level with the hull from the side and camera 8 looks down on the trail from above. Camera 9 looks at the driver in the seat. Cameras 0 and 1 retain the normal berth and driving views. Use `VIBE_SHOT_CLOCK=1` to keep water and hull clocks together in captures.

The cockpit floor lies 2 cm below the design waterline. The [hull mask](../../shaders/speedboat_hull.glsl) clips the final water hit and water particles inside each drawn boat, including moored boats. It uses the same interpolated position, pitch, roll and heading as the model. The water simulation continues beneath the hull for buoyancy and wakes. When changing the deck or hull profile, check the idle cockpit with `VIBE_TEST_BOAT=160,1,0,0,6` at frame 305 and run the `boat` tests.

## The speedboats

Three open boats lie between the floating finger pontoons at the middle jetty (`finger_berths`; `src/engine/speedboat.h` kBerth). An aluminium gangway goes down to them from the jetty; the yachts have a narrow stage of their own (`landing`). Press the use key beside one to get in or out, then use the car's throttle, brake and steering controls. The physics is `src/engine/speedboat.h` (tests/test_speedboat.cpp), the game side `src/engine/vk_engine/vehicles/speedboat.cpp`, the model `tools/harbor/make_speedboat.py` -> `assets/boats/speedboat.mesh`. Two more lie at Gannet Rock's piers (2026-12-23, in place of the trawler and the launch that were scenery there). On a network a boat's state travels as an aircraft numbered 64 to 68 (protocol 74). Test hooks: `VIBE_TEST_BOAT=<frame>[,<boat>[,<throttle>[,<steer>[,<camera>]]]]`, `VIBE_LOG_BOAT=1`.

The inside is `tools/harbor/speedboat_cockpit.py` (2026-12-23): `pad` makes every cushion (rolled edges, sewn creases, piping, stitches), `dash` one moulding from side to side with the dials, the chart plotter and the switches on its flat face. A zone named `d<metres>_<name>` is drawn within that distance: the stitches 12 m, the instruments 40 m, the inside 160 m. The colours of hull, cushions and wings are per boat (`kPaint` in `vehicles/speedboat.cpp`). The cushion's top lies 13 cm under `kHelm`, as in the cars: move both together. Upholstery is material -79 (`shaders/forecourt_finish.glsl`), its grain laid by the part's own metres so that it stays on a boat that moves.

Look at a model outside the game with `blender -b --python tools/mesh/preview_mesh.py -- <file.mesh> <out.png> [size] [views]`.

## Quayside markets

The four shopfronts face the hotel car park. From west to east, Cafe Mare sells bread and coffee, Tide Bar serves drinks, Chandlery displays the catch on ice and Port Market has produce carts outside and two stepped displays inside. The prices and merchandise are scenery. Shoppers use the existing browsing and checkout behaviour.

`make_quayside.py` writes the building, parasols and solid stands to `quayside.mesh`. It loads `quayside_goods.py` for the fixtures and chalk lettering. Stock and price cards go into `stock.mesh`, which streams in at 135 m and draws within 68 m of the terrace. Keep those details out of collision and preserve the clear centre of each counter for the handover. `rear_wall` gives each shop its service door, lamp, vent and meter cabinet, and a strip with a downpipe closes the 4 cm joint between two shops. The walls are plaster: the far model carries the same material, so a change of it needs the `--far` run above as well, or the shops change colour on the way in.

The same table positions drive the model, seats and serving points. Keep the two side aisles clear of chairs and route them between the columns. The centre of Port Market stays open from the car park to the till. After changing the layout, run the three Quayside generation commands above and `bash tools/dev/bld.sh --tests=quayside`. This checks the authored paths and standing positions against the baked walking surface.
