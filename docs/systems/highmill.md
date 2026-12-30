# Neo City, the city of towers beside the old mill (2026-12-29)

(The owner named it on the same day; until then it was Highmill, and its folder, files and the names in the code still are.)

The owner asked for a small city of skyscrapers where the mill stands, about 1 x 1 km, of high quality and quick to draw. It began with one
finished block of four towers. Having seen it they asked for **a district four times as large: more buildings, bends in the streets, a passage,
a futuristic city with a touch of cyberpunk, modern and artistic**. That is what stands here now, about 430 x 460 m. The mill stays, as part of
the city's park. On 2026-12-30 it grew to the full square kilometre: three quarters on the hills round it, and a lookout on the road from home (below).

It is a place of files only (`assets/sectors/highmill/`, hosted as `hosting-a-sector.md` tells), 550 m east of the mill, on the valley floor
where the road from home comes down: home coordinates (-22700, 49.6, -2257), the origin of everything below (x east, z south).

## How it is made

Everything comes from `tools/planet/make_highmill.py` (no Blender, under a minute for all), the ground under the roads from `vibe_sectors`:

| File | What is in it |
|---|---|
| `highmill_plan.py` | **the plan**: the four streets, the plots, the passage's line, the paving's outer edge. Everything else follows from it |
| `highmill_lib.py` | what the makers share: levels of detail, walls, belts, ribs, lobbies, plants |
| `highmill_first.py` | the first four towers |
| `highmill_neon.py` | the six of the district; screens, ribbons, lines of light, coloured lamps |
| `highmill_arcade.py` | the passage: vault, gallery, bridges, shop fronts |
| `highmill_shops.py` | what stands behind those fronts: thirty rooms of ten kinds |
| `highmill_lobby.py` | what stands in the towers' lobbies: lifts, the art over them, desks, seats |
| `highmill_street.py` | what stands on the squares: food stall, terrace, shelter, electric pods, bikes and scooters, info pillars and vending machines |
| `highmill_fine.py` | the small things on what others made: the passage's lanterns, cables, tables and trees, awnings and units on fronts, a roof's machines, gutters, gratings, strings of lamps |
| `highmill_screens.py` | the great screens that play a film, and where such a film goes in a wall; `screen_films.sh` makes their files |
| `highmill_air.py` | the craft that fly between the towers, and their lanes; run by itself it measures how far each lane stays from every wall |
| `highmill_sound.py` | where the loops of its soundscape sound from (`sounds`); `tools/sound/city_sounds.py` makes the loops |
| `highmill_ground.py` | paving, trees, beds, street lamps, pool, the works of art, and the people's ways (`nav`) |

After a change of a tower: `make_highmill.py <design>`, then `vibe_sectors overview assets/sectors` for the view from afar. After a change of the plan, in this
order: `make_highmill.py streets plots`; `vibe_sectors roads assets/sectors/highmill`; `make_highmill.py ground nav`; `vibe_sectors link assets/sectors
highmill:south:last brook-farm` when the south street moved; the overview.

## What stands there

| Design | What it is | Triangles near / to 1.2 km / beyond |
|---|---|---|
| `twist` (2x) | 268 m, a rounded square of glass that turns 80 degrees on its way up; fins on every bay, a line of light up each corner | 62,000 / 2,100 / 1,100 |
| `lattice` (2x) | 172 m, glass in a cage of steel diagonals that come down to the paving as its columns | 10,000 / 4,400 / 100 |
| `lantern` | 204 m, limestone in steps, piers between dark windows, planted terraces, a lantern that glows at night | 19,000 / 2,800 |
| `waves` (2x) | 112 m, flats behind white balconies whose edge runs in waves; washed in violet and cyan at night | 55,800 / 6,600 / 280 |
| `needle` | 342 m, the landmark: a slender shaft of glass, two bands of steel with a line of light that wind up it out of the paving, two lenses to look out of | 26,800 / 3,700 / 1,300 |
| `blade` (2x) | 226 m, a dark crystal: six sides folded into triangles, the fold that climbs round it drawn in neon, two facets are walls of light | 1,700 / 500 / 300 |
| `stack` (2x) | 141 m, six houses on top of each other, none straight over the one below: a line of light in every joint, gardens on the ledges, two walls are screens | 18,100 / 900 / 600 |
| `gate` | 124 m, two dark towers, a bridge with a garden between them, an arch of light below | 24,000 / 1,800 / 1,200 |
| `loop` | 112 m, a building with a hole; the hole's inside is a river of light | 5,400 / 1,400 / 400 |
| `capsule` | 92 m, a dark mast full of cabins with one round window each, in several colours | 22,000 / 3,500 / 900 |
| `arcade` | **the passage** (below) | 103,000 / 4,600 / 500 |
| `shops` | **its thirty shops** (below), all of it part `p` | 334,000 / - / - |
| `ground` | paving, 202 trees, 97 street lamps, 111 low ones, 35 beds and groves | 105,100 / 4,500 / 1,300 |

The towers are **designs on plots** (`plots`, `plot` in `place.pkg`): however many of one design stand in the city, it is in memory once. A plot
may be mirrored, turned by quarters and have **a colour set** (`colour <set> <material> <slot> r g b`): the second of each looks like another building.

- **The passage** runs in two bends from the cross street to the needle's square: glass vault, 30 shops of ten kinds behind real glass, a gallery
  above them, two bridges, three lines of light that wind along under the vault, gardens on the roofs of its houses.
- **The shops** (`highmill_shops.py`, 2026-12-30) are rooms one walks into: noodle bars with cooking arms, bars with a robot behind the counter, bookshops, fashion, florists,
  galleries, arcades, electronics, aquariums, robot shops. `RIGHT` / `LEFT` say which kind has which bay; a kind is one method of `Room`, whose frame is x along the
  passage, y up, z toward the viewer (`hw(z)`: the room narrows where the passage bends). People go in: `visitors(side, b)` gives the walking map its stools and the places
  where one stands and looks. A picture that lights itself is a textured material with `glow 0 0 0 day`; the sheets are those the game had.
  The drink machines against the piers and the café tables down the middle (`standing`) are made with the same bodies and pictures; they are in the passage's own model.
  Everything is in part `p`, so from further than 140 m it is not there. **Walls are dull on purpose**: smoother than 0.38 a surface asks for a mirror's ray at every pixel.
- **The lobbies** (`highmill_lobby.py`, 2026-12-30): each tower has its own art over the lifts (koi, paintings, a flow of light, a garden on the wall: `seed % 4`), a desk where a
  robot receives, seats under rings of light. Their lamps hang at 4.9 m, over desks and seats: right under a ceiling 12 m up they lit nothing and the halls were black at night.
  A lobby is 12,000 - 34,000 triangles in part `p` (not in the table above), the growing walls the dearest.
  **The food stalls** have painted backs and sides, a cook, and lamps of their own reach: a street lamp's light (`light`) 2.6 m over the ground burned it white. The same holds for the tram shelters and the charging bays: whatever hangs under a roof is an `up_light` turned down or a `glow_lamp`, never a `light` (since 2026-12-30 a low `light` is weaker by itself: `engine/lamp_strength.h`). A street lamp whose turn falls on a crossing stands beside it (`beside_crossing`), away from the nearest wall.
- **The cars** (2026-12-30, the owner: "make sure we don't have fake ugly cars in neo city that do not work"): every car on the ground is one of the game's own. Those that drive are the
  ring roads' traffic; those that stand are in the bays with a charger (`highmill_street.py pods`: nine rows of four, three of four taken), put there by the package's `parked` line and the
  design's `park` lines: got into, driven off, dented like any other. Until then small pod cars that were part of the model stood there. What is painted on a quarter's bays is `bays.mesh`,
  the stream its parked cars are read with (380 m); `bay_seed` picks which cars. No post and no tree stands where they come out (`highmill_ground.py before_bays`).
- **The ponds** (2026-12-30; the two lakes and the Heights' water, `lake` in `neo_plan.py`, too) are the finish `-87`, still water in a basin: roughness 0.03, nothing of the metal, nearly black - what is seen is what it mirrors
  (`shaders/cube_surface_helpers.glsl surface_rough_metal`). They were a dark plastic. The decks by them are boards (`deck`, set 17), not one grey slab.
- **The avenue** comes in from the road from home through a row of leaning neon frames. A koi of cloth and wire hangs over the pool; by the
  needle stands a garden of thin rods of light.
- **At eye level** each thing's small parts are in part `p` of its design (`place.pkg`: `props p 120 140 untraced`): there from 120 - 140 m, and none of it costs
  anything from further. **`untraced`: no ray meets them.** Each material of a design is one piece of the ray-traced scene, and in the passage all of them are as long as the
  passage: every ray went through thirty pieces of cables, slats and cups. Without them the passage costs 22.0 ms instead of 25.1, and looks the same. A thin thing seen from both sides (a parasol, a chair's shell) is `highmill_lib.cloth`: two faces lying on one another the loader's
  coarser levels take for nothing, and the chairs stood there without a seat.
- 160 people live there and walk the squares and the passage, more than half of them by night (`nightlife 0.55` in `highmill.nav`); the ring street has 12 cars. The south street is where the road to Brook Farm begins.

## The quarters on the hills (2026-12-30)

"Yes go" to the whole square kilometre, and: "the area doesn't need to be completely flat". So the city grew by three quarters, each a level terrace
of its own at the land's height there, with green slopes between them. Each is a place of its own (`city neo`: one city to its people), with its own
streets, ground, walking routes and people. (A fourth place made the same way, `neo-airport`, lies three kilometres south-west: [charter.md](charter.md).)

| place | where (from the city's middle) | what |
|---|---|---|
| `neo-lake` | south, (5, 0, 405), on the valley's level | two still waters in the hollows; between them `frame`, with the hills in it |
| `neo-north` | north-west, (-240, -5, -655), in the basin behind the mill's hill | the arena, and streets of narrow houses under lanterns |
| `neo-heights` | north-east, (236, 23, -456), on the plateau | `bloom` in its park, and the tallest towers round it |

- `tools/planet/neo_plan.py`: the plan of each (streets, towers, water, trees). `tools/planet/neo_towers.py`: fourteen new designs - bloom, sail, honey, terra,
  arena, spiral, halo, frame, pagoda, cocoon, hive and three rows of narrow houses. `tools/planet/make_neo.py`: writes it all.
- **No house twice** (2026-12-31; "buildings in Neo City are sometimes too repetitive .. they must be unique"). Every tower and every row of houses in the four quarters
  is a design of its own: 31 new ones stand where a design stood a second or third time (`tools/planet/neo_more.py`, `neo_more2.py`; plots in `highmill_plan.py` PLOTS and
  `neo_plan.py`). They differ in outline first (woven, fanned, stepped, folded, pierced, dissolving, wound), then in what they are made of (copper, brick, stone, terracotta,
  white steel, glass in five colours: `glass_t` `_h` `_k` `_s` `_r`), then in their light. One more plot is one more design. When making one:
  - Trees and hedges are the game's own plants (`plant()` in `neo_more.py` writes `plant` lines into the `.col`), some 5000 in all: real leaves, and cheaper than leaves of triangles.
  - What is thin (rails, rings, bars) goes in the set `p` (drawn within 120 m, not in the ray scene); `s` stays under some 35 000 triangles, `l1` under 10 000, `l2` under 5000.
  - A material with `glow` shows its own base colour when lit: a white one glows white whatever the glow says (the coral's `pore_a` `_m` `_v`).
  - A low tower costs more than a high one, seen from the hill: the open sky behind it has clouds in it.
  - Cost against the city as it was (GPU, 2560 x 1440, nine views): seven within -0.16 .. +0.14 ms, one +0.27, one (straight up between two towers, 6 ms) +0.46.
- **The kit** (`assets/kits/neo/`): every design that more than one quarter uses lies there once; a package names it with `pkg:neo_kit/<file>`.
- The road from home meets three places: the city's avenue (`highmill_plan.py` AVENUE) and the first point of the street `gate` of the northern two. When that road is
  made anew, move those three points onto it and remake their roads.

```
python tools/planet/make_neo.py neo-lake streets package           # its streets, then their asphalt:
build/vibe_sectors roads assets/sectors/neo-lake
python tools/planet/make_neo.py neo-lake                           # ground, walking routes, package (half a minute; the three can run side by side)
python tools/planet/make_neo.py kit [<design> ..]                  # the shared designs
build/vibe_sectors link assets/sectors neo-lake:south:last brook-farm highmill-brook-farm
build/vibe_sectors overview assets/sectors
```

## The train (2026-12-30)

A line on piers through all four quarters: past the towers of the valley, over the lakes, along the lantern streets, over the road from home where it comes into the city, through the
park on the Heights and down again - and from the lakes out over the country to the airport, where it goes under the ground, round a loop and back (the owner: "We should also have train going to
it. It should go underground at the airport"). 8.4 km once round, all one closed track. Five stations in the city with a stair and a lift, one under the airport with a platform between its two
tracks (two stops of the line), seven trains of three cars, one every hundred seconds. People take it, and so can you: walk in while its doors are open, walk through all of it, get off anywhere.

| Part | Where | Made by |
|---|---|---|
| The viaduct and the stations in the city | `assets/sectors/neo-viaduct` | `neo_line.py city` |
| Two tracks side by side over the country, a pier shaped like a cup every 36 m | `neo-rail` | `neo_line.py rail` |
| The trains, the platforms' doors, who waits there, the timetable | `neo-line` | `neo_line.py line` |
| The station under the airport, the tunnels, the loop | `neo-metro` | `neo_metro.py` |
| The wing over the tunnel's mouth, its water, the land before it | `neo-mouth` | `neo_metro.py` (`the_mouth`) |

- **The way there** (`ROUTE`, `RISE`: the middle between the two tracks and how high the rails lie): west out of the lakes, over the hills round the city where they are lowest, then straight
  over the valleys, up to 29 m above them. At 26 m/s there, 13 in the city, 8 round the loop (`paces()`; a point of the track says `pace`).
- **The wing over the tunnel's mouth** (2026-12-30, the owner: "make it architectural nice. Almost art", "don't like the gray wall"; `neo_metro.py the_wing`): one thing made forty-two times on either side,
  a white blade as thin as a leaf. All hangs on `t`, 0 at the terrace and 1 the last blade: `blade` is its middle line (a curve that goes from half an arch to a petal that leans back), `section` its breadth
  and how far it is turned about its own length. So at the terrace they lie over one another like scales and are a vault, further out they stand edge-on with the sky between them. Beside the vault its folds
  go on as a shell of flutes (`the_shell`) into two banks of grass: the land falls to the track in a hollow and meets the terrace's edge everywhere else, so there is no retaining wall. They stand in a plate
  of still water (`the_water`) that lies a hand over the meadow, not in a hole. By night a slow current of light runs through all of it: every line of light is the material `-96` with its coordinates out of one
  field (`current`), so that it is one current and not eighty; sixteen coloured lamps in the water's edge wash the blades, blue on the east, violet on the west. It costs nothing that shows: 8.0 - 9.3 ms a
  picture at 2560 x 1440 beside it, by day and by night, as the airport's other views. A place of its own because its lamps must burn to 520 m and the station's only to 40 m.
- **Under the airport** the rails lie 7.42 m below the paving. The land there is lowered under the paving only (`ground sink`), so nothing of it shows; the forecourt has two oval openings
  (`Airport.wells` in `neo_plan.py`), a stair in each, and the hall's own columns that stand there go on down to the platform. Two lifts are the way in and out of who waits (`neo_metro.waiting`).
  It is drawn only within 60 m of it (`detail below`), its lamps likewise; rain and snow fall in through the openings and nowhere else (`shelter`).

- `tools/planet/neo_line.py`: its line (`LINE`: x, z, height, stations), the viaduct, the stations. `python tools/planet/neo_line.py check` tells how steep and how tight it is and
  names everything that stands in its way: it reads every box of every sidecar of the city, the streets under it and the land. Run it after a tower or a street is moved.
- Its places have `"-"` for a name in the register: not places to travel to.
- The trains are parts of a model on a `track` (hosting-a-sector.md "A train, a cable car, a merry-go-round"): they follow the clock, no rule runs for them, and every machine of a
  game sees them in the same place. A train costs a matrix a car each frame.
- **A car** (`tools/planet/neo_train.py`): a shell with real windows, benches for 24 along the walls (20 with a cab), poles, loops, lines of light, screens over the doors and an open way
  from car to car. All of that within 150 m only (`@150`); from there dark panes stand in its windows (`@-150`). Its lamps burn all day: the panels in its ceiling light themselves
  (`glow .. day`), and two real lamps a car go with it (`lightin .. spot .. prop`; a test reads every such line, since one the game cannot read is passed over in silence) and light the walls, the benches and who sits there, without shadows; by day only for an eye within 20 m
  of them (the first lamp of a day's picture costs the lighting 0.9 ms).
- **Doors.** A car has four leaves' worth of parts (left and right, to the front and to the back), the platforms have doors of glass in their wall. Both are read off the track's clock
  (`door`, `by .. stop .. slide`): they open 0.8 s after it stands and are shut 1.6 s before it goes; no rule runs for them either. The platforms' doors are solid while they are shut.
- **Who rides** (`src/npc/npc_train_ride.cpp`, the ways in and out `src/npc/train_ride.h`): a `nav` for each platform (`write_people`) with `station <stop>` and `riders 18`. One comes out
  of the lift (its cabin stands level with the platform, half its front is the door; who goes home stands behind the other half), waits beside a doorway, on a bench or at the edge, lets
  everybody out first, goes in, sits down, rides to another station, gets off and goes home; later somebody else comes out of that lift. Two are never in a doorway at once. Aboard, his
  place follows from the line's clock and nothing else (`rider_place`), in a step of the world and in the picture between two of them: he does not lag behind his seat at 13 m/s. Where
  nobody is near a platform its people get on and off without being drawn doing so.
- **You aboard** (`vk_engine/places/train_walk.cpp`): while you are in a car your step is made in the car's own metres, against its floor, walls, benches and shut doors
  (`src/engine/train_cabin.h`), and you are then where the car is; you are drawn at the very moment of the clock the train is drawn at.
- The measures of a car - seats, doorways, floor - stand in three files that must agree: `neo_train.py`, `train_ride.h`, `train_cabin.h`.
- Another `WAIT` or `SPEED` moves the whole timetable: the film's camera meets a train at one moment of it (`PHASE`).
- The quarters' lamps keep 5.5 m from it (`train_by`): one right beside a pier burned it white. Its piers are grey (`pier`), its beam pale (`beam`), not the towers' white.
- Who walks in the city goes round its piers (`neo_line.pier_near`, asked by the makers of the `nav` files): after the line has moved, make the quarters' `nav` again.
- The quarters' trees keep off it (`highmill_ground.py under_the_train`), and so does the wood between them (`clear trees` in `neo-viaduct.places`, `neo-rail.places`).

## The lookout: the hill before the city (2026-12-30)

The owner: "when you approach Neo City the road goes uphill, then on the top you have a great view on the city itself", and once it stood there: "the hill must be higher, so you really
have a good view. The road must remain straight." So a long hill lies across its way (`neo-lookout`), 139 m over the city's streets, 1.8 km from its middle:

- **One straight line of 2.3 km** (`FOOT`, `DEG`, `CREST`, `END`): up behind the hill at 10 in 100, over the crest, down toward the city at 11.5 in 100. The hill itself hides the city until
  the last metres; then all of it lies there, dead ahead and below. The line is the one the road from home came along by itself, so it enters it without a bend.
- **The hill is made round the road, not the road over a hill**: `neo_lookout.py` has the line's heights (`rise`), lays a broad back under it that falls away to both sides with shoulders of
  its own (`SHOULDERS`), and writes the difference with the natural land as the place's own ground. The link is then led over it with `via` and `straight` (hosting-a-sector.md).
- On the crest, left of the road: a lay-by, and a terrace with a glass rail, telescopes, a plan of the city, food and tables, and a great frame of light with the city in it.
  Its trees stand well back (`clear trees`), so nothing grows before the view, and what faces the city falls away from there (`OPEN`: a lid on the hill, 7 in 100 down).
- **It is green to its top** though old snow lies from 122 m on everywhere else (`GREEN`; `climate` in its `place.pkg`, `engine/green_land.h`).
- A place on a hill of its own making stands at its levelled square and its tile together; `vibe_sectors check` knows that when its `at` has that height.

```
python tools/planet/neo_lookout.py hill      # the hill; prints the link command to run next (-v: its line and a map, build/neo_hill.png)
python tools/planet/neo_lookout.py           # the terrace; then `vibe_sectors roads assets/sectors/neo-lookout`, and this once more
```

## What flies

104 small craft and buses in eight lanes, 34 to 136 m up, between the towers and round them (2026-12-30). **A lane is a circle and all its craft are one
part of `air.mesh`**, which goes round the circle's middle: `prop air4 at -5 66 140 axis y spin -8.5` in `highmill.logic`. `spin` needs no rule and no step
of the logic: where a craft is follows from the clock alone, so the whole of it is eight matrices a frame, and two runs of a film agree on it. The
materials are `untraced`: no ray meets them.

The circles were looked for: `python tools/planet/highmill_air.py` lays every tower, screen and bridge out in cells of 2 m and says how near each lane
comes to one (7 m at least), and whether two lanes cross at one height. Run it after a new building. Their colours: `fly_*` in `place.pkg`.

**The dragon of lamps** (`highmill_air.py dragon()`): some 1,440 small lights in the shape of a dragon, 194 m up, once round the needle in 28 seconds. One
part again (`prop dragon ... spin`), shown by a rule of `highmill.logic` when the night has come and hidden by day. Its materials: `dr_*`.

## The light in the air at night

A city's lamps light the haze they stand in. Without that the sky behind the towers was as black as in the mountains, an unlit wall was the same black, and
a tower had no outline. `air <x> <y> <z> <radius> <height> <r> <g> <b>` in `place.pkg` lays a dome of light over a place, four at most: here the
streets' warm pink, the violet dome over the whole city, cyan and magenta off to the sides where the great screens hang.

`shaders/air_light.glsl` has the sum along a ray in closed form - no steps, no texture. It is added before the sky, to everything the haze is laid over
(`ground_haze.glsl`), in what the glass mirrors (`fg_outside`), so that the dark panes show the glow, and before the clouds and the far land that
`compose.frag` lays over the picture (`air_before`). It comes up with the night and between 5.3 and
3.8 km from the place (`package_stream.cpp pkg_air_light`); everywhere else it is one test a pixel. `VIBE_NO_AIR_LIGHT=1` leaves it out.

## Walls of light

Texture index **-96 .. -99** in `place.pkg` is a screen (`shaders/media_wall.glsl`, `facade_glass.h media_wall`): -96 light that flows, -97 a sign in an
invented script, -98 koi, -99 contour lines. All are worked out by the pixel, there is no film or picture behind them. `uv` counts metres (a sign: characters and
lines); whole 256s in `u` are the screen's number, so no two show the same. Close by the diodes are seen, from afar their mean. Mirrors and the
ray-traced scene get the wall's mean colour (`rt.cpp`). By day they are dimmed to stand in sunlight, at night they are weaker still.

**Light at night has to be weak to have a colour.** The exposure opens up after dark, and what is bright then goes white in the tonemapper. So
`night lamp <by day> <at night>` of the neon is 11 and 1, and wide soft bands on the towers' crowns carry the skyline's colour, not thin bright lines.
On a plot a material's `night window` and `night lamp` work as they do elsewhere (until 2026-12-29 a plot knew only its rooms' lights).

A lamp's line in a `.col` file may end in `reach <m> colour <r> <g> <b> [glow]`: a coloured one, and with `glow` a sprite of light without a shadow - what the
signs throw on the paving.

## What it sounds like

Seven loops, every sample of them made by `tools/sound/city_sounds.py` (no recordings), 2 MB together: music under the passage's roof (64 s, 90 beats a minute), a slower tune
in the towers' halls, the hum of streets and high traffic from all sides, woks and bowls at the six stalls and before the noodle bars, an arcade's machines at the doors of the
three game shops, the long pool, a sign's transformer at the passage's mouths. The passage's music and a hall's are never within hearing of each other: the landmark's hall
has a shorter reach for it. Where each stands: `make_highmill.py sounds` writes the `sound` lines of `place.pkg` (hosting-a-sector.md "Its sounds"); played by
`places/place_sounds.cpp`. Heard at 22 h, in each ear: the passage -29 dBFS, a hall -31, a stall's woks at its counter -35, the pool beside it -37, the hum -37 on the square and 12 dB less under a roof; the wind has -33 and -44 there.
It costs 0.02 ms a frame.

## Screens that play a film

Eight films of eight seconds that go round without a seam, on thirteen screens: a dragon and a rider over the first square, a whale, an oracle and a skull in flower on
the lattice towers, a robot cook and a flight between towers on the stacks, a swordsman and the skull again at the passage's two mouths. The clips were generated
(a still picture first, then a clip that begins and ends in it) and made into H.264 files without sound by `tools/planet/screen_films.sh`: 2.5 to 6 MB each.

- **In a place's manifest**: `film <file>.mp4` lines, at most eight; a material of slot **-100 shows the first, -101 the second** .. -107. `uv` of such a wall is 0..1 across and up.
  Two places that show the same film name one file, a kit's (`film pkg:neo_kit/film/ramen.mp4`: the valley and the Heights): it is read and kept once.
  A film is H.264, a side of 2048 at most, and is fetched like a model: when somebody comes near. So a place hosted elsewhere can have its own.
- **Reading** (`engine/video_play.h`, Windows' own decoder, loaded when the first film is needed) is done by one thread of low priority, a few pictures ahead: 1.6 ms a picture.
  **Playing** (`systems/live_screens.h`, `places/live_screens.cpp`): only screens **in view and within 900 m** go on; a film nobody has seen for 20 s is
  let go with its memory. The frame thread never waits for a picture: is the next one not there, the last one stays. **What goes to the card is as fine as the screen is
  seen**: the levels from one finer than the picture can show (0.7 MB a film on average instead of 4), and at most 9 MB in one picture of the game. Whole, with eight screens in view, that was 1.3 ms a frame.
- **Drawing** (`media_wall.glsl mw_film`): close by the three coloured bars of each lamp and the seams of the cabinets, further off the picture; now and then a tear of a few lines.
- **Its light**: a lamp's line that ends in `glow film <n>` has the mean colour of what film n shows now, so the paving before a screen changes with it. The same mean
  is what mirrors and the ray-traced scene get.
- `VIBE_NO_SCREENS=1` leaves them dark; the log's `[screens]` lines tell which films opened and what a picture took to read.

## The curtain wall: a facade without geometry

Texture index **-92 .. -95** in `place.pkg` is a wall of glass (`engine/facade_glass.h`, `shaders/facade_glass.glsl`): -92 silver blue, -93
bronze, -94 dark (between stone piers), -95 clear (flats). One quad may be a whole side of a tower. Its texture coordinates count the bays
(u) and the storeys (v, whole at the floor line); every pixel finds out whether it is frame, spandrel or pane.

- **Behind the pane** is a room (`interior_window.glsl interior_room`, the shader the home tower's windows have), other rooms on every storey;
  a storey in seven works late.
- **A storey under nought** (v -8 .. -7: the passage's houses at the street and above the shops) has no office but a room where something goes
  on (`fg_venue`): a bar with its bottles lit from behind, a gallery, a green lounge, a room to play in - by the room's number, each with its
  own neon. Arithmetic, as the offices are. Where a wall's bays are counted the other way round the rooms turn with it.
- **The mirror** is not drawn there. `cube.frag` leaves the light through the glass and marks the pixel (material 5, `gbuffer1.a` = 1, `.b` how
  much it mirrors head-on, `gbuffer0.rgb` the mirror's colour). `deferred_lighting.frag` adds what stands before the glass: beyond 260 m the
  sky as it is, with the real clouds, over the land (`facade_sky.glsl fg_outside`); within 190 m one ray a pixel (`refl_trace.comp`,
  `kRfFacade`), a true mirror without a lobe, so without grain. Between the two they fade into each other.
- **A tower in another tower's glass** (`fg_tower_seen`): a ray that meets a curtain wall gets the sky it mirrors in its turn, storey by storey,
  and its lit windows at night. `rt.cpp` marks such a part with 1000 in its material's `emissive.w`.
- Each pane hangs a few thousandths out of true; that breaks the picture up pane by pane, as on a real tower. It goes as a pane gets smaller
  than a few pixels.
- From afar rooms smaller than a pixel are taken together in clusters that stay about two pixels wide (`fg_clusters`), so that the windows of a
  city at night never melt into one even glow.
- The frame's light takes the daylight of the rooms, not the sun's: the wall does not know the next tower's shade.

In the ray-traced scene a curtain wall is a solid: it throws a shadow and stands in mirrors (`rt.cpp`).

## What it costs

GPU, 2560 x 1440, the usual settings (2026-12-29; `VIBE_TEST_VIEWS`, medians), against six places at home between 16.4 and 22.2 ms:

| From | 15 h | 22 h |
|---|---|---|
| the air, the whole district | 20.0 ms | 19.3 ms |
| the air, among the towers | 17.5 | 17.1 |
| the square, by the pool | 18.4 | 19.6 |
| the square's corner | 17.2 | 18.1 |
| the passage | 22.8 | 22.5 |
| under the gate's arch | 18.1 | 18.3 |
| the needle's square | 17.7 | 18.2 |

That is what the first block of four towers cost (17.5 - 19.8). The passage is the dearest: light through a glass roof, mirrors in floor and panes.

The craft, the dragon and the light in the air (2026-12-30) are not to be found in it: the air 19.1 ms at 22 h, the passage 22.3.

The shops as rooms (2026-12-30, 22 h, five places, before -> after): along the passage 22.4 -> 22.5 ms and 23.9 -> 24.0; right in front of a noodle bar
24.2 -> 25.3, a florist's 21.5 -> 23.5, an electronics shop 20.7 -> 21.8. What it costs is light on real walls where glowing panels stood; one lamp a shop.
The lobbies and the stalls (six places on the squares and before the glass, 22 h): 22.4 -> 22.3 ms, 22.7 -> 22.4, 22.3 -> 22.2, 22.0 -> 22.1, from the air 21.3 -> 21.4.

Four times as large (2026-12-30: the three quarters, the train, the hill; 15 h / 22 h, the last frames of each view): over the first square 19.8 / 19.3 ms, the square's corner 18.8 / 21.0, the south
square 17.6 / 17.8, the gate street 20.8 / 21.4, the needle's square 20.6 / 23.4, the avenue 18.4 / 21.0, the street of lanterns 18.3 / 19.8, the Heights 18.7 / 20.4, the Lake 19.0 / 22.1, the
terrace on the hill 18.1 / 18.9, the road down from it 20.5 / 19.6, the whole city from the air 20.4 / 19.0. Video memory 6.2 GB in all.

At home nothing changed: the same six places before and after, day and night, within 0.25 ms either way. Until somebody comes near only its card is there (`root.cards`).

## From far away

The far model is drawn from 1.7 to 6.2 km, its card's blocks beyond that ([places.md](places.md), "Places seen from far away"). **After a change of a
tower: `vibe_sectors overview assets/sectors`.** At night the lit rooms are drawn at every distance, taken together in clusters of about two pixels:
`fg_clusters` in the real glass, `fs_rooms` in the blocks. So a building with a curtain wall gets no baked far card (`part_imp_rules.h imp_keeps_group`): that has one
light for all its panes, and the towers stood as grey blocks from 1.5 km on.

**Coming in (2026-12-30):** a quarter's plain towers and boxes come first, then each design's walls and its shops by the distance to its nearest tower
([loading-and-streaming.md](loading-and-streaming.md), "Designs on plots come in one design at a time"). A design that is only seen from afar never
has its shops read. A new design needs nothing for it but its own files; one file for several designs would undo it.

## What it changed elsewhere

- **Blotches on walls beyond 24 m** (`dl_vis.glsl`, the far occlusion rays): their turn stood still on the surface, and Ray Reconstruction could
  not average it away. What is built gets another turn each frame when Ray Reconstruction is on.
- A lamp's line in a `.col` file may end in `warm` after `reach`: a floodlight that washes a facade in warm light instead of a sports field's cold one
  (`place_package.h RoomLamp::warm`, `package_stream.cpp`).
- `vibe_sectors link` keeps clear of another place by that place's own size, not by 400 m (`sector_link.cpp`).
- **A place's levelled ground stops at a neighbour's road** (`sector_roads_make.cpp Neighbours::undo`): the paved entrance filled the small valley the
  road from home runs through, and 60 m of that road lay under grass. Under a road named by `meets` the land stays what that road was made on, with a bank of 6 m.

## The satellite (2026-12-31)

"VIBE-1" hangs 64 km over the open sea before the home tower (2400, 64000, 4700 in home coordinates): 62 m from wing tip to wing tip, a body in crinkled gold foil, white radiators, five panels of cells a
side, a 9 m dish, booms and thrusters. The film comes down past it; in the game one meets it on the rocket's way up, or falling from space. `tools/planet/satellite.py` writes all of it
(`assets/sectors/satellite`, 60 000 triangles close by, 1 200 from afar).

It is a place like any other, with two differences. Its line in `root.sectors` says `high 64000`: only who is over 32 km up is told of it, so on the ground it costs nothing at all. Its `box plot` has a
`foot`, so that it is as far off from below as it is, and it gets no picture on the land. At that height a spot on the planet is known to 4 mm: what lies on something else in this model lies 2 cm over it.
