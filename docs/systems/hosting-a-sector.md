# Hosting a sector of your own

The planet is divided into sectors. Whatever stands in one of them can be yours: a folder of files on a server of your own. No
code, nothing to compile, no new version of the game. The game reads which sectors are taken and where they are kept from a
small text file, a **register**; when a player comes near, it fetches your place from your address, first a small far version,
then the rest, and runs what you wrote should happen there.

`assets/sectors/old-mill/` is a complete example: a windmill with turning sails, a door that opens for whoever comes, the miller's
family about their work, a lane with a few cars on it, and a shooting game that remembers your best time. Every file of it can be read in an editor.

## In five steps

All from the game's folder. `vibe_sectors` lies beside the game (`build/vibe_sectors.exe`).

1. **Find the spot.** `vibe_sectors flat <x> <z> 5` lists level ground within 5 km of a point (metres east and south of the
   start of the game), with the sector each lies in. `vibe_sectors villages <x> <z> 60` lists the villages the planet has there
   of itself.
2. **Begin with something that works.** `vibe_sectors new my-world 2-9-256-259 brook-farm` writes the village the planet would
   put in that sector as ordinary files, and the register that names it. Change what you like.
3. **Try it.** In `world_sources.txt` beside the game: `register my-world`. Start the game; your place is in the travel menu.
4. **Have it checked.** `vibe_sectors check my-world` says everything the game would say of it: what is missing, what is
   not understood and on which line, whether it comes in or stays out.
5. **Host it.** Put the folder on any web server that serves plain files, and give people one line:
   `register https://your.address/my-world`. To try that at home first: `vibe_sectors serve my-world`, then
   `register http://127.0.0.1:8123`.

A place that has changed gets a higher `version` in its `place.pkg` **and** in the register: players' copies are
renewed the next time they come near.

## The register: `root.sectors`

```
vibe-sectors 1
place   2-9-256-259 brook-farm 3 brook-farm name "Brook Farm"
place   2-9-257-259 harbour 1 https://somebody.else/places/harbour name "Little Harbour"
village 2-9-253-255 kind farm houses 24 name "Wetherstead"
empty   2-9-255-251
branch  2-6-31-32
branch  2-6-30-31 https://friends.example/north
overview root.cards
```

| Line | What it says |
|---|---|
| `place <sector> <id> <version> <address> [reach <m>] [high <m>] [name ".."]` | A place stands there. The address is a folder: beside this file, or a full address on any server. `high`: it hangs that far over the sea (a satellite) and is fetched by who is up there; its `box plot` then has a `foot`. |
| `road <sector> <id> <version> <address>` | A piece of a road between two places: `vibe_sectors link` writes these. |
| `village <sector> [kind oasis\|coast\|farm\|mountain] [houses n] [name ".."]` | The planet's own village, to your wishes. |
| `empty <sector>` | Leave this land alone. |
| `branch <sector> [<address>]` | The register for that part of the planet goes on in another file (`<sector>.sectors`), here or at an address - somebody else's. |
| `overview <file>` | How this file's places look from far away, all in one small file: see below. |

A branch is only read when a player is near it, so a register may hold as many places as you like. A file speaks for its own
sector and nothing outside it: whoever you give a branch can fill that ground, and nothing else.

### Seen from far away

Many places can be seen at once: from a hill, from an aeroplane, from space. Nobody's server is asked for a whole place for that. One
command makes a small picture of every place your register names - its colours from above, how high it stands, its lights at night - and
puts them together in one file beside the register:

```
vibe_sectors overview <folder>        # makes root.cards and adds the line `overview root.cards`
vibe_sectors card <place> look.ppm    # one place's picture, to look at
```

A place takes one or two KB in it, so one answer of the register covers hundreds of them. Run it again when a place changed. A place that
is not in it is simply not seen until a player is near.

| How far | What a player sees |
|---|---|
| to about 3.8 km | the place itself, in its own levels of detail |
| from there to 60 km | a very simple model: blocks in the place's own colours, coarser the further off |
| from high up and from space | a patch of colour on the land, and its lights at night |

## The place: a folder

| File | What is in it |
|---|---|
| `place.pkg` | What is drawn from how far, and out of which materials. All its lines: `src/engine/place_package.h` |
| `<name>.places` | Its ground: the outline, where its middle is, how the land is levelled, where trees and grass stay away: `src/engine/world_places.h` |
| `*.mesh` | Its models (text: `mesh <set>.<material> <triangles>`, then three corners a triangle: position, normal, texture). |
| `*.col` | What is solid, its lamps, its rooms. |
| `*.logic` | What happens there. |
| `*.nav` | Its people: where they walk, work, sit and live. |
| `*.roads` | Its roads and how many cars are about on them. `vibe_sectors roads` makes the roads of it. |
| `ground/*.vht` | Hills, valleys, a crater, a harbour basin: ground of your own. |

**Levels of detail.** The game never waits for a model. It shows the coarsest version it has until the finer one is in:

```
stream far  distant.mesh read 5400 free 6200
stream base house.mesh   read 900  free 1100
level near   in 170 out 190 draw base:*
level middle in 640 out 720 draw base:plain
level far    draw far:*
```

`stream` is a file and the distance at which it is fetched and given back; `level` says what is drawn from how near, the nearest
first. From space and from far off nothing of your place is fetched at all; its name stands in the travel menu from 52 km.

**Floors.** The land goes on under your model, with its own small bumps: a floor lies at least 20 cm above the levelled ground,
with a step or a ramp before the door. Lower than that, earth and stones come up through it.

**Ground of your own.** The land is a formula everywhere; yours can be laid over it. Draw it as a grey picture, or export it from any
terrain program (png or pgm, 16 bit if it can, north up), and

```
vibe_sectors ground my-world/brook-farm hills.png 1200 -10 60
```

lays it 1,200 m wide over your place: black digs 10 m down, white goes 60 m up, its edge comes down to the land by itself. The tool writes
the files, with two coarser copies for the distance, and names them in `place.pkg` (`heights`). Two more numbers move it east and
south. What is added goes on top of the land as your `.places` file levels it, so leave the ground under your buildings at nothing.
Ground sculpted in the game itself (menu, Terrain Edit, Region tiles) is taken over with
`vibe_sectors ground my-world/brook-farm from cache/regions`. Trees, grass, cars, feet and shadows follow it. The old mill's hill and bowl
were made this way: `tools/planet/make_mill_ground.pl`.

**Rocks and plants.** Lines in a `.col` file, in metres from the place's middle:

```
rock outcrop      12.5 0.0 -8.0  0.6 0.1 1.8          # piece, x y z, which way it looks and how far it leans (radians), size
plant juniper     10.0 0.1 -6.5  0.9 out              # kind, x y z, height
```

The rocks are the game's own, with their moss, their shadows and their solid surface: `outcrop`, `pile`, `stack`, `pillars`, `arch`, `cleft`, `overhang`,
`buttress`, `giant_whole`, `giant_tall`, `giant_slab`, `giant_split`, `boulder_l1` to `_l4`, `boulder_m1` to `_m4`, `boulder_s1` to `_s4`; size 1 is
a boulder of 3 m (l), 2 m (m) or 80 cm (s), an outcrop 6 m wide. A place may have 600. Wild plants: `silver_fir`, `spire_spruce`, `scots_pine`, `storm_pine`, `young_spruce`,
`young_fir`, `young_pine`, `juniper_tree`, `holly_tree`, `beech`, `alder`, `aspen`, `young_aspen`, `rowan`, `hawthorn`, `mountain_birch`, and the bushes `dwarf_pine`, `juniper`,
`gorse`, `hawthorn_bush`, `holly_bush`, `rowan_shoot`, `beech_shoot`. Garden plants: `src/engine/garden.h`. The rocks are drawn within 16 km of the city, and from a
car or an aircraft within 100 km.

**Out of the kit.** The planet's own villages are made of pieces every player already has: `pkg:village_kit/farm_a.mesh` and the
others in `assets/kits/village/`. A place that uses them has almost nothing to download. Every folder of `assets/kits/` can be named so: `pkg:neo_kit/twist.mesh`
is a tower of Neo City (`assets/kits/neo/`).

**Its sounds.** `sound <file> at <x> <y> <z>` in `place.pkg` is a loop (ogg or wav, five minutes at most) that sounds from there while somebody is near;
`at` may be said more than once - it is then heard from the nearest of them - and `along <x> <y> <z> <x> <y> <z> ..` makes it a line (a street, a stream) on which it
follows the listener. After that, as you need them: `level` (0 to 2), `full <m>` (as loud as it is within that), `hear <m>` (nothing beyond), `tone <Hz>` (a bar's music
through its glass: 900), `hours <from> <to>`, and `round` for what comes from all sides, like the hum of a city or a wood's wind (softer under a roof). Walls dampen it, distance and direction are the
game's. The eight loudest sound at once; a file is fetched when somebody comes within 40 m of hearing it. 64 lines at most, 64 points each.

## What happens there: rules

A `.logic` file is a page of rules. Each waits for something the game announces, and asks for something:

```
vibe-logic 1
area  yard  disc 2 4 32
area  stand box 9.3 4.6 12.8 7.9
prop  door  at -0.75 0 3.86 axis y
keep  visits = 0

on enter yard by player
  set visits = visits + 1
  title "THE OLD MILL" "visit {visits}"

on enter door by anyone
  turn door to 88 in 0.8

on use stand "RING THE BELL"
  sound beep at 0 9 0
```

| The game announces | |
|---|---|
| `start` | the place wakes for the first time |
| `enter` / `leave <area> [by player\|npc\|car\|anyone]` | somebody comes or goes |
| `use <area> "WORDS"` | the player presses the Use key there; the words stand on the screen |
| `area line box .. range` | not an event: a firing line. Shots from there frighten nobody and are no crime, unless somebody stands in the way |
| `hit <target>` | a shot strikes one of your targets (`value`: from how many metres) |
| `shot [in <area>]`, `explosion [in <area>]` | |
| `every <seconds>`, `hour <h>`, `morning`, `evening` | |
| `message <name>` | sent by one of your own rules, or by another place near by |

| A rule asks | |
|---|---|
| `say`, `title`, `task` | words on the screen (`{name}` puts a variable in) |
| `sound <name> [at x y z] [volume v]` | splash, beep, door, shut, locked, slide, garage, glass, crack, metal, bird, thunder, siren, laser, boom, shot |
| `effect spark\|dust\|smoke\|blast at x y z [size s]` | |
| `show`, `hide`, `move`, `turn <prop>` | a part of your model: the set of that name. `turn sails by 360 in 9 steady` goes round for ever |
| `heal <n>`, `send <message> [value v] [to "<place>"]` | |

Between them: `set`, `wait <seconds>`, `if / elseif / else / end`, `while / end`, `repeat <n> / end`, `stop`; numbers, `+ - * / %`,
comparisons, `and or not`, `random(a, b)`, `now`, `hour`, `night`, `rain`, `players in <area>`. A variable declared with `keep`
is remembered between sessions on the player's own machine. The full list: the head of `src/engine/sector_logic.h`.

A part that moves is solid where it stands still and not while it moves; give its box in the `.col` file the end `prop <name>`.

**A train, a cable car, a merry-go-round.** A part can follow a closed line by the clock alone; no rule runs for it, and every player sees it in the same spot:

```
track line speed 18 wait 14
  via  0 14 -120  60 14 -120 stop  140 16 -80  ..      # x y z, as many lines as it takes; `stop`: it stands there for 14 s
prop  head  at 0 0 0 on line reach 6                    # built round (0, 0, 0), its front to the east; reach: from its middle to its axles
prop  tail  at 0 0 0 on line behind 17 reach 6          # 17 m behind the head
prop  next  at 0 0 0 on line start 0.5 reach 6          # half a round further on
```

It need not go equally fast everywhere. `pace <m/s>` behind a point is the most it may go from there on, until the next one: slowly through a town, fast over the country. It speeds up and slows
down in time by itself, as it does for its stops.

```
  via  .. 400 14 90 pace 26  900 20 300  2100 18 900 pace 13  ..
```

It can have doors, a platform doors of its own, and lamps that go with it. Say on which side of its way the platform lies, and each leaf is a part that slides while the train stands there:

```
  via  60 14 -120 stop left  ..                         # the platform is to the left of the way it drives (or `right`)
prop  leaf  at 0 0 0 on line reach 6 door left 0.6      # a leaf on its left side: 0.6 m to the front when the doors open there (-0.6: to the back)
prop  gate  at 0 0 0 by line stop 0 slide 0.9 0 0       # a door of the platform: moves so far (x y z) while a train stands at the track's first stop
```

`box .. prop gate` in the `.col` is solid while that door is shut; `lightin .. prop head` is a lamp that rides along.

People take it when a platform's `nav` says `station <stop>` (0 the track's first) and `riders <n>`: they come from its `porch`, wait at the spots named `trainside` beside the doorways, ride and get
off somewhere else. Their seats and doorways are those of the one car there is so far, `tools/planet/neo_train.py` (11.6 m from car to car): use it, or keep to its measures. Whoever plays can walk in as well.

## Its people

A place with a `nav <file>` line in its `place.pkg` has people. You write no routines: you say where the ways are and where there is
something to do, and the same people as in the city - they talk, take fright, look at you, go home at night - make their days of it.

```
node gate   0  0    14          # a point somebody can walk to: name, then metres from your place's middle (east, up, south)
node yard   0  0    8.5
node step   0  0.12 5.2
link gate yard                  # ... and between which of them there is a way
link yard step
villagers 5                     # so many live here
nightlife 0.4                   # so many of them (here 4 in 10) are out by night and sleep by day; leave it out for a village
spot porch0 0 0.24 4.8  0       # their door (porch0, porch1, .. for more houses): here they come out in the morning. The last number: where one looks, 0 = north, 1.57 = east
spot tech  -6.1 0 4.9 -0.8  -7.3 0.9 3.4      # work at something (where he stands, how he looks, and what his hands are at)
spot sweep -1.9 0 6.4 0
spot group  2.9 0 15.6 0        # here they stand and talk, two to four together
seat bench  4.0 0.45 9.0 3.14   # a bench: where one sits, at the height of the seat
```

| Spot | What one does there |
|---|---|
| `porch0`, `porch1`, .. | lives behind that door: out by day, in at night |
| `tech`, `weld`, `fit`, `paint`, `sweep` | work; the first of the `villagers` have it, one place each |
| `group` | stands talking with others (two places or more, about a metre apart) |
| `terrace` | stands a while and looks at what the last three numbers say |
| `dogwalk` | passes on a walk |

Three rules keep it looking right. A **node within about a metre and a half of every seat and spot**: nobody walks where there is no
way. A link goes **straight**, so it goes round a wall by a node at the corner. And heights are what the feet stand on: the
floor of a house is higher than its yard. `vibe_sectors check` says it when nobody can live or walk there. A village from
`vibe_sectors new` has its people already: its `village.nav` is a good one to begin from.

They come when a player is within 420 m of the place's edge and cost nothing before; they are in the middle of their day then: half where it has taken
them, a third on the way, the rest on their doorsteps. One place's people are about at a time, the
nearest's; round the city itself (9 km) there are the city's and no others.

**Cars that stand there.** `bay x y z yaw toward` in the place's sidecar, or `park x y z` in a design's (its nose to the building), and in `place.pkg`
`parked take 0.75 0.75 with <stream> [within <in> <out>] [seed <n>]` and the word `cars` on the nearest `level`: three of four bays then have one of the game's own cars, to be
driven off by whoever comes. They are read with that stream: give it a small one of its own, read a little farther than the nearest level's `in`. `seed`: another choice of cars. A car that is part of a model
is only a picture of one.

**Parts nobody walks between.** The platforms of a line, two islands: a `nav` line in `place.pkg` for each, with its own nodes, door and `villagers`. Everybody keeps to the part he lives in.

**A town of several places.** A place lies on one level, so a town on terraces is several. The line `city <word>`, the same in each one's `place.pkg`, makes them one
to its people: all who live in the ones that are there are about together, and each may have its own ring road with cars.

## Its roads

```
roads  my.roads                 # in place.pkg

road lane                       # in my.roads: a road, by the points it runs through (metres from your place's middle: east, south)
  via 0 44   10 84   46 128   104 160
  via 176 172   246 156
  cars 3 limit 45               # three cars are about on it, at 45 km/h at most
  marks edges
road track
  via 0 45   0 36   0 25
  width 3.4
  surface dirt
```

Then, once and again after every change of that file or of your ground:

```
vibe_sectors roads my-world/brook-farm
```

`vibe_sectors land my-world/brook-farm 800 40` prints how high the land lies round your place, to choose a line that does not climb.
`vibe_sectors heights <x0> <z0> <x1> <z1> <step>` prints the land's own height over the sea on any grid (home coordinates): to look for a site.

The tool makes the road's model in two versions, levels the land under it and lets its banks run out into the slopes, keeps trees, rocks and
grass off it, and writes all that into your place as ordinary files. Nothing of it is worked out while somebody plays.

| Line | What it says |
|---|---|
| `via <x> <z> ..` | points it runs through; the road bends smoothly from one to the next |
| `loop` | it closes on itself |
| `width <m>` | 2.5 to 12 (6). With cars at least 6 |
| `surface asphalt\|dirt` | |
| `marks none\|middle\|edges\|both` | the paint |
| `wear used\|none` | `used` without a word: patches, cracks, potholes, a little settled and dented, as a road that has been driven on for years. `none`: new and flat |
| `turn` | a turning place at each end, 9.5 m round its last point |
| `cars <n> [limit <km/h>]` | traffic, 12 cars at most, on one road of a place (the places of one `city`: on one road of each, if they are rings). A road with two ends gets its turning places by itself: they drive there, round, and back |

`meets <folder>`, before the first `road`, names another place (seen from this one's folder: `meets ../city-old-mill/26`) whose roads lie there already.
Your roads join them at their height, and your ground leaves them as they are, also where your own `ground flat` would raise or lower it; without that line the two places both raise the land where the roads
meet, and earth lies on the asphalt.

A road follows the land, climbs 12 in 100 at most (a track no cars drive on: 15) and cuts through what is steeper; where it meets a road written before it, it
lies at that road's height. The tool says it when a stretch needs a deep cutting, a bend is too tight, or the land is under water.
All roads of a place together are 4 km at most and lie on its own ground: within 1,000 m of its middle.

Its cars are cars like all others: they brake for you, can be stopped, struck and taken. They drive as far as the player's own do,
100 km round the city; a place further out has its roads without traffic.

## A road to another place

Two places of one register, each with a road (above), and one command:

```
vibe_sectors link my-world brook-farm old-harbour            # the two road ends that lie nearest each other
vibe_sectors link my-world brook-farm:lane:last old-harbour  # ... or the end you name: the last point of the road `lane`
vibe_sectors link my-world brook-farm old-harbour free -2400 810 300  # ... round land that is to stay free: x and z (home coordinates), metres round it
vibe_sectors overview my-world                               # so that it is seen from far away too
```

The tool looks for a way over the land between the two: level ground, no water, round villages and other places. It lays one road along it that
leaves the one road and runs into the other at their own heights, and cuts it into pieces of 1.3 km. A piece is a package like a place, with
nothing in it but a road; a line `road <sector> <id> <version> <address>` of the register names it. So a road of any length costs a player
the few pieces near him. Neither place is changed by it, and nothing else that stands in those sectors is.

The two may lie 60 km apart at most. A place kept on somebody else's server: put a copy of its folder in the register while the road is made
(the road needs its ground and where its road ends), and its address again afterwards. Make the road anew when one of the two ends moves;
remove its lines and its folder, and it is gone.

It has traffic of itself, a car now and then either way, as far as cars are about at all (100 km round the city). You write nothing for that.

### A road over the mountains

When the land between the two rises more than 150 m, the same command lays a mountain road:

- It chooses a saddle, climbs at 9 in 100 on average and nowhere over 10.5, follows the slopes round the side valleys, and turns back on itself in
  hairpins (15 m at the tightest) where it has to. It is wider in its sharp bends.
- Where it would have to be cut in deeper than 9.5 m and a tunnel saves enough, it goes **through the rock**: a granite portal with its name at either end, a tube cast in rings of
  12 m with light panels, a walkway either side, two rows of lamps (closer together behind a portal), kerb lights, green signs with the metres to the way out,
  lit niches with a telephone, doors out, fans and lane signals. Nothing of it is a file: the one `bore` line in `roads.ways` makes it all. A tunnel is 1,500 m long at most. The mountain over it stays as it is, and can be walked over.
- Round each portal it puts rock into the slope, boulders at its foot and along the road, juniper, dwarf pine, gorse, rowan and small trees between them:
  `rock` and `plant` lines in the piece's `roads.col`, to be changed by hand like any other.
- Guard rails stand where the land falls away beside it, boards with arrows on the outside of its sharpest bends, white posts every 50 m.

A hill of your own may stand high: `climate <m> <y>` in `place.pkg` keeps it green. Within <m> metres of your place's middle (1500 at most) the land has the climate of <y> m however high it
stands - without it the turf dries from some 60 m on and old snow lies from 122 m on, as it does on every mountain round the city.

### Purple heath and coloured leaves

`heath <x0> <z0> <x1> <z1> <half> <soft> <share> <fray>` in `place.pkg` lays a ribbon of purple heath along a line in your place's frame: `half` m to either side (400 at most), its rim
`soft` m wide (no more than `half`), `share` 0..1 of the land in it, the rim wandering by `fray` m. Twenty at most; lines that share an end make a curve. Only the place nearest to the player
(within 9 km) has its heath drawn. It grows on ground the place has `mown` too, and the wild heath (wine red) keeps 40 m away from it. It keeps off paving by itself only where that is `nograss`: lead it round. `src/engine/heath.h` and `shaders/heath_region.glsl` are the same sums twice.

`plant <kind> <x> <y> <z> <height> <in|out|land> [violet|plum|lilac]` in a `.col` puts up one plant. `land` counts y from the ground as it lies there, wherever that is. The last word colours
its leaves, for any outdoor kind (`src/engine/garden.h` `Tone`); such a plant keeps its colour in every season. `lavender` is a kind of its own and always violet.
A planted tree is seen to some 850 m, every other plant to 260 m (`veg_stream.cpp` `ExtraPlant`); beyond that the bed's own colour has to do.

### A road from the city

The city can be one of the two. Its side of the road is a road of the city itself, in one of its own packages (`levels/city/places/<package>/`, a road that
ends where the city's land ends); from there on the pieces in the register go on:

```
vibe_roadbake                                                      # after a change of the city's part
vibe_sectors link assets/sectors home:mountain_road/west old-mill city-old-mill via neo-lookout -21580 -4162 225.1 via neo-lookout -22230 -3727 216.1 via neo-lookout -22350 -3387 197.1 via - -22651 -2907 205   # (over the hill before Neo City)
vibe_sectors overview assets/sectors
```

`home:<package>/<road>` names the road; the last word is the name the link gets. The two meet at the same height, the same width and the same camber: the
link begins with the city road's own cross-section and goes over into its own within some metres.

Four words at the end of the command lead the road:

- `via <place> <x> <z> <deg>`: it goes through that point (home coordinates), heading that way (0 north, 90 east), and the land there is the place's: its own ground, its own levelled
  squares. So a place of your own can be a hill with a view that the road goes over. More than one in a row are gone through in that order. `-` for the place: just the point.
- `straight <place> <x> <z>`: dead straight to there from the point before it, up and down as the land lies, 12 in 100 at most. Both points should lie where the land is level along the road (a dip, a crest).
- `keep <x> <z>` (the first of them): the link as it lies there now stays, metre for metre, up to where it comes nearest to that point; only what follows is planned. So the end of a long
  road can be laid another way without its mountain being searched again (a new end moves every bend of it).
- `free <x> <z> <r>`: it stays out of that circle. Where other places of the register stand it stays out by itself.

`vibe_sectors way <x> <z> <deg> <x> <z> <deg> <picture.ppm>` only plans: from and to (home coordinates), the way each road leaves (0 north, 90 east), and a map
of what it found.

## What a place cannot do

It cannot slow the game down, and it can touch nothing but itself. That is held by the game, not asked of you:

- Rules get a fixed number of steps a frame, all places together; what does not fit goes on in the next. A rule that runs
  round without waiting is stopped, and a place that does so three times is put to sleep (the log says why).
- Rules read no files, open no connection, and see only what is in your own place.
- Fetching goes on beside the game, two connections a server and six in all. A slow server holds up its own place and no other.
  A server that does not answer is asked again later, ever less often; the copy the player already has is used meanwhile.
- A text file is at most 4 MB, a model 256 MB, a place 1 GB; a place reshapes the land no further than 1,500 m from its middle
  (what its ground files hold beyond that counts as nothing).
  Something over that stays out.
- Every file is checked against the size and the fingerprint in the manifest, if it gives them (`vibe_placepack` writes them).

## Not yet

- In multiplayer each player's own machine runs the rules: a door one player opens stands open for that player.
- In multiplayer each machine also has its own people and cars at your place: two players there see the same mill and lane, but not
  the same miller in the same spot.
- Roads of places join each other and the city's, but have no crossings with right of way. The cars of a place stay on its own road;
  the ones on a road between two places are others, who come from further off.
- Only `http://`, `https://` and folders; no passwords.
