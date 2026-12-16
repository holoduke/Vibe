# Port Shoreside

From the hotel drive south along the coast highway. Take the eastbound side road at the first port junction. The car park and promenade are to the right, with freight handling to the left. The light towers mark the entrance to the basin.

The Blender model uses east, north and height in metres from the top of the quay. The package uses east, height and south. Its origin and the access road endpoint must agree in height. The solid driving pad doubles as the walking surface. Keep the land stamp inside the breakwater so boats have water under them.

Regenerate from the repository root with a built checkout.

```powershell
blender -b -t 4 --python-exit-code 1 --python tools/harbor/make_harbor.py
build/vibe_placepack.exe assets/places/harbor --far 1200
build/vibe_navbake.exe assets/places/harbor
build/vibe_roadbake.exe
build/vibe_roadbake.exe --check
```

The gantry shuttles one red container between the ship and the quay on a 60-second loop. The main mesh groups trolley, hoist and freight are animated in package_stream.cpp. Keep their anchor heights and stack positions in sync with src/engine/harbor_crane.h. Only the stationary stacks have collision. The ship, trailer and sailboats are moored or parked. Parking uses the game's parked car system. The counter fronts face the pedestrian plaza. The buildings have no enterable rooms.
