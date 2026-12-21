# Port Shoreside

From the hotel drive south along the coast highway. Take the eastbound side road at the first port junction. The staff parking and southern container stacks are on the right, with freight handling on the left. The four outdoor counters and dining terraces are at the south edge of the hotel car park. The light towers mark the entrance to the basin.

The Blender model uses east, north and height in metres from the top of the quay. The package uses east, height and south. Its origin and the access road endpoint must agree in height. The solid driving pad doubles as the walking surface. Keep the land stamp inside the breakwater so boats have water under them.

Regenerate from the repository root with a built checkout.

```powershell
blender -b -t 4 --python-exit-code 1 --python tools/harbor/make_harbor.py
build/vibe_placepack.exe assets/places/harbor --far 1200
build/vibe_navbake.exe assets/places/harbor
blender -b -t 4 --python-exit-code 1 --python tools/harbor/make_quayside.py
build/vibe_placepack.exe assets/places/quayside --far 1200
build/vibe_navbake.exe assets/places/quayside
build/vibe_roadbake.exe
build/vibe_roadbake.exe --check
```

The gantry shuttles one red container between the ship and the quay on a 60-second loop. The main mesh groups trolley, hoist and freight are animated in package_stream.cpp. Keep their anchor heights and stack positions in sync with src/engine/harbor_crane.h. Only the stationary stacks have collision. Marea, the trailer and sailboats stay in place. The smaller feeder approaches through the entrance and backs out on a five-minute cycle. Two electric forklifts carry pallets in fenced lanes. These moving models are visual scenery without dynamic collisions. Parking uses the game's parked car system. The quayside counters face north towards the hotel. Walk around either side of a counter to enter the dining room. Waiters visit occupied tables. Changes to the generated seats and checkout anchors require a fresh navigation bake.

The four paint schemes are horizontal strips in harbor/cargo.png. The two Higgsfield sheets in quayside/art.png and quayside/shelves.png are indexed in reading order, with the upper 30 percent of each art quadrant used above the counter. Material slots 60 to 62 use the UVs exported by the Blender scripts.

## Quayside markets

The four shopfronts face the hotel car park. From west to east, Cafe Mare sells bread and coffee, Tide Bar serves drinks, Chandlery displays the catch on ice and Port Market has produce carts outside and two stepped displays inside. The prices and merchandise are scenery. Shoppers use the existing browsing and checkout behaviour.

`make_quayside.py` writes the building, parasols and solid stands to `quayside.mesh`. It loads `quayside_goods.py` for the fixtures and chalk lettering. Stock and price cards go into `stock.mesh`, which streams in at 135 m and draws within 68 m of the terrace. Keep those details out of collision and preserve the clear centre of each counter for the handover.

The same table positions drive the model, seats and serving points. Keep the two side aisles clear of chairs and route them between the columns. The centre of Port Market stays open from the car park to the till. After changing the layout, run the three Quayside generation commands above and `bash tools/dev/bld.sh --tests=quayside`. This checks the authored paths and standing positions against the baked walking surface.
