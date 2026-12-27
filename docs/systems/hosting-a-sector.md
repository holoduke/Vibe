# Hosting a sector of your own

The planet is divided into sectors. Whatever stands in one of them can be yours: a folder of files on a server of your own. No
code, nothing to compile, no new version of the game. The game reads which sectors are taken and where they are kept from a
small text file, a **register**; when a player comes near, it fetches your place from your address, first a small far version,
then the rest, and runs what you wrote should happen there.

`assets/sectors/old-mill/` is a complete example: a windmill with turning sails, a door that opens for whoever comes, and a
shooting game that remembers your best time. Every file of it can be read in an editor.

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
```

| Line | What it says |
|---|---|
| `place <sector> <id> <version> <address> [reach <m>] [name ".."]` | A place stands there. The address is a folder: beside this file, or a full address on any server. |
| `village <sector> [kind oasis\|coast\|farm\|mountain] [houses n] [name ".."]` | The planet's own village, to your wishes. |
| `empty <sector>` | Leave this land alone. |
| `branch <sector> [<address>]` | The register for that part of the planet goes on in another file (`<sector>.sectors`), here or at an address - somebody else's. |

A branch is only read when a player is near it, so a register may hold as many places as you like. A file speaks for its own
sector and nothing outside it: whoever you give a branch can fill that ground, and nothing else.

## The place: a folder

| File | What is in it |
|---|---|
| `place.pkg` | What is drawn from how far, and out of which materials. All its lines: `src/engine/place_package.h` |
| `<name>.places` | Its ground: the outline, where its middle is, how the land is levelled, where trees and grass stay away: `src/engine/world_places.h` |
| `*.mesh` | Its models (text: `mesh <set>.<material> <triangles>`, then three corners a triangle: position, normal, texture). |
| `*.col` | What is solid, its lamps, its rooms. |
| `*.logic` | What happens there. |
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

**Out of the kit.** The planet's own villages are made of pieces every player already has: `pkg:village_kit/farm_a.mesh` and the
others in `assets/kits/village/`. A place that uses them has almost nothing to download.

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
- People and traffic (`nav`, `traffic`) and roads (`roads`) of a place that comes while the game runs are not built.
- Only `http://`, `https://` and folders; no passwords.
