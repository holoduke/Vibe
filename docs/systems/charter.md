# The charter: three aircraft between home's airfield and Neo City's (2026-12-30)

The owner: "We also need an airport near Neo City. With charter flights to Vibe City. We have 1 airplane. I think 3 airplanes going to and from would be nice. Also make sure
the airplane has super nice physics when taking off and landing. [..] Modern and artistic. Modern architectural masterpiece. High quality objects."

Three GH-08 (the model: [places.md](places.md#gh-08-regional-jet)) are always there somewhere: at a stand, on the taxiways, on a runway, over the mountains. One may get in at
either end, take a seat by a window, doze until the descent, jump out with a parachute, or stay in and see the other city come up. A flight takes about ten minutes.

## Where to find what

| What | File |
|---|---|
| The aircraft as a body with weight: wing, legs, tyres, brakes, fans, wind | `src/npc/jet_body.h/.cpp` |
| Who flies it: run-up, rotate, the way, the glide path, flare, rollout, go-around | `src/npc/jet_pilot.h/.cpp` |
| The way over the ground: painted lines, pushback, speed in the bends | `src/npc/ground_way.h/.cpp` |
| The three of them: who goes when, the runways, the ways and stands (`CharterMap`) | `src/npc/charter.h/.cpp` |
| Who is in one: stairs, cabin, passengers and their walks, at both ends | `src/npc/regional.h`, `src/npc/timed_way.h` |
| In the world: the player at the door, in the aisle, in a seat; jolts, tyre smoke | `src/engine/vk_engine/places/charter_world.cpp` |
| What is seen of them: flaps, gear, stairs, colours, lamps, landing light | `src/engine/vk_engine/places/charter_draw.cpp` |
| Neo City's field at work: runway lamps, the angle lights, the flight boards | `src/engine/vk_engine/places/charter_field.cpp` |
| Their system in the engine | `src/engine/vk_engine/systems/charter.h` (`CharterSys`) |
| The airfield as a place: runway, taxiways, apron, paint, masts, the road's fork | `tools/planet/neo_airport.py` → `assets/sectors/neo-airfield`, `neo-airfield-bed`, `neo-fork` |
| The hall and the tower | `tools/planet/neo_airhall.py` → `assets/kits/neo/airhall.*`, `airtower.*` |
| The streets before them, the garden, who walks there | `Airport` in `tools/planet/neo_plan.py`, made by `make_neo.py neo-airport` → `assets/sectors/neo-airport` |
| Tests | `tests/test_charter.cpp` (`[charter]`), `tests/test_taxi.cpp` |

## How they fly

Nothing says "now it is in the air". `JetBody` adds up forces 240 times a second:

- **The wing** lifts with the square of the speed through the air (wind and gusts included), more with flaps, less with spoilers, more again close to the ground; past the
  stall it lets go. Nose, tail and fin turn the body, damped as air damps it.
- **The legs** are springs with oil in them. As the wing takes the weight they stretch; at the touch they give and come back once. The tyres are spun up by the runway: that
  rubbing is the smoke, and the squeal.
- **The fans** need seconds to come up. Reversers and brakes push the nose down on its leg.

`JetPilot` has hands only: throttle, stick, pedals, levers. At 52 m/s it raises the nose three degrees a second and lets the wheels leave when they leave; it banks 22
degrees in the corners; it comes down a path of three degrees with its nose into the wind, takes the sinking off over the last metres and turns the nose straight before the main
wheels touch. In six winds from every side the wheels meet the runway at 0.5 to 0.8 m/s (a good landing; a passenger feels it, no more).

**What moves on it.** Flaps, spoilers, ailerons, elevator and rudder stand where the pilot's hands put them (`CharterSys::parts`, `charter_draw.cpp`). They are grey on a white wing, and go
further for the first bit of the stick, or nobody would see them work in calm air. As it leaves the stand the flaps come out and the pilot tries each control once all the way to both sides
(`CharterLine::drive`); into a turn the plates on the lower wing help; the spoilers stand up at the touch; flaps and spoilers go in on the way to the stand, and there the elevator sinks as the
pressure goes.

Aboard, the view leans with the cabin and the seat gives: `CharterSys::nudge_` is a spring the cabin's own acceleration throws. A step of the three together costs 4 to 5 µs a frame.

**Who may go.** Home has one stand and one way to it: an aircraft comes down only while no other is on the ground there, and flies rings over the land north of the field
until then. Neo City has three stands and sends the next one off so that home is free when it gets there. The runway at home is shared with the taxi fleet
(`npc::step_charter`, `airfield_service.h`). Somebody on the runway: the landing is broken off (`go_around`) and flown again.

**Which chart.** Home's coordinates reach 16 km; Neo City's field lies 23.9 km from the start. `CharterSys::holds_chart` keeps home's chart for whoever is aboard, or by the field
(`places/charts.cpp`), so nothing moves under a passenger's feet on the way.

**The passengers are in two worlds.** Neo City's people are a world of their own (`places/sector_people.cpp`) that takes over from home's as the wheels touch. A world whose places have a
`spot marshal` (home's apron) or a `spot gate` (Neo City's hall) keeps places for the same eight passengers, the same looks, and `World::set_regional` puts them where the timetable has them:
nobody in the cabin goes missing. In another chart than home's they are hidden.

**One clock.** Either the town's traffic moves the line on or the frame does, never both (`CharterTurn`, `charter.h`). For a day both did, and everything of the charter went twice as fast as it
should: the walkers' feet slid, and `[npc-slide]` below showed why (told 1.42 m/s, went 2.83).

**In a network game** the charter flies on the host's machine only; the others do not see it (as before with the one jet).

## The airport

Its middle is `Regional::neo` = (-23940, 59.54, 400) in home coordinates (x east, z south), three kilometres south-west of the city, 38.6 m over the sea. Keep `neo_airport.py`,
`neo_airhall.py` (`GATES`, `DOOR`, `HALL`), `Regional` (`gateX`, `gateApart`, `hallX`) and `CharterMap` in step: a test walks the passengers from their seats in the hall to the stairs.

- **The airfield** (`neo-airfield`): runway 36/18, 45 x 1700 m, a taxiway beside it, an apron of concrete slabs with three stands. The markings are real paint (`marks.paint`,
  `src/engine/paint.h`) close by and thin mesh from the air. All paving lies on its own slab (`slab` in `place.pkg`) over land that is lower there: a hosted place has one block of
  ground, so that hollow is a place of its own, `neo-airfield-bed`.
- **Its light by night**: the masts are `lightin … spot … night` lines of `ground.col` (`roomlights 550 700`); the hall's own lamps burn to 400 m, beyond that its glass does (`hall_far`).
- **Its lamps** are lines in `ground.col` that `charter_field.cpp` reads: `rwy_light x y z colour way strength`, `papi x y z k`, `flood x y z way`, `warn x y z`. They are points of
  light seen from 9 km; the approach's flash runs to the runway twice a second; the four boxes beside it show two white and two red to who is on the path of three degrees.
- **The hall** (`airhall`): one roof of 112 x 280 m, two shells that open along the spine, on columns that widen into it; on the apron's side it comes down in three tongues over the
  gates. Inside: desks, lanes, gardens with trees, round seats, a café, the whale of Neo City's square on a curved wall. Its film moved into the kit (`assets/kits/neo/film/whale.mp4`).
- **The boards** say which flights are really on their way (`CharterSys::boards_tick`): GH 801, 803, 805 to Vibe City, 802, 804, 806 from there. `mark board` in `airhall.col` tells where one hangs.
- **The road**: `neo-airport:gate` to `neo-fork:stub`, 1.4 km, laid by `vibe_sectors link` (`assets/sectors/neo-airport-road`), to the road between Neo City and Brook Farm.

### The purple round it

`tools/planet/neo_purple.py` holds all of it, in the airport quarter's frame; `make_neo.py neo-airport package ground` writes it into the place's files. Nothing of it is in the game itself.

- **Ribbons of heath** (`RIBBONS` -> `heath` lines of `place.pkg`): round the forecourt, through the south meadow, along the far side of the runway, between runway and taxiway on either side
  of the city's name, on the banks beside the wing. Violet plumes and heather close by, the colour of the ground beyond ([hosting-a-sector.md](hosting-a-sector.md) "Purple heath and coloured leaves").
- **Trees with violet, plum and lilac leaves** (`tone`): on the forecourt four in five, by kind and place; every fifth stays green, or the violet is no colour any more. Copses in the meadow
  (`COPSES`) and an avenue to the gate (`AVENUE`) stand on the land as it lies (`plant … land`).
- **Lavender in the raised beds** (`shrub`), with violet grass and green box between.

A test (`tests/test_heath.cpp`, `[place]`) holds every ribbon off the paving of the airport and the airfield.

### The road there

The city's train stops under its forecourt: [highmill.md](highmill.md) "The train".

`tools/planet/neo_way.py` puts a line of slender masts along the 3.4 km from Neo City's last street lamp to the airport's first, one every 27 m, over the hills and past the fork
(`assets/sectors/neo-way`). A line of neon runs up the back of each, violet on the city's half, cyan on the airport's. They are street lamps like all others: lit at dusk, and a car that hits one
fells it (`src/engine/place_poles.h`). From afar and from the air their heads are a string of lights. Made again when the road has moved.

To make it again:

```
python tools/planet/make_neo.py kit airhall            # or airtower
python tools/planet/neo_airport.py                     # the airfield and the fork
python tools/planet/make_neo.py neo-airport            # the streets round the hall (a street moved: `streets package`, then `vibe_sectors roads assets/sectors/neo-airport`, then this)
vibe_sectors link assets/sectors neo-airport:gate:last neo-fork:stub:last neo-airport-road     # when one of the road's ends moved
vibe_sectors overview assets/sectors
vibe_sectors check assets/sectors
```

`vibe_sectors heights <x0> <z0> <x1> <z1> <step>` prints the land's natural height over the sea on a grid (home coordinates): how this site was found.

## To look at it

- `VIBE_TEST_CHARTER=<jet 0..2>,<home|neo|tohome|toneo|outhome|outneo>,<n>[,aboard|left|right]` puts one of them there: its visit's clock at n seconds, n metres to go to the runway, or
  n metres along its flight (negative: before the touchdown). `aboard`, `left`, `right`: the player is in it, in the aisle or in a seat.
- `VIBE_TEST_CHARTER_USE=<frame>,...` presses Use for him at those frames. `VIBE_LOG_CHARTER=1` prints each phase, and speed and sinking at the touch.
- `VIBE_LOG_NPC_ANIM=1` prints, every five seconds, how fast walkers go over the ground against what their animation is told and how far the standing foot slides (`[npc-slide]`; the charter's
  passengers apart from the rest).
- The film camera's mode `j` rides with the one `VIBE_TEST_CHARTER` names (`src/engine/film_cam.h`).
