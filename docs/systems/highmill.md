# Highmill, the city of towers beside the old mill (2026-12-29)

The owner asked for a small city of skyscrapers where the mill stands, about 1 x 1 km, of high quality and quick to draw, and agreed to begin
with **one finished block**: four towers round a square. The mill stays, as part of the city's park. Nothing else of the city is built before
the block is approved.

It is a place of files only (`assets/sectors/highmill/`, hosted as `hosting-a-sector.md` tells), 550 m east of the mill, on the valley floor
where the road from home comes down: home coordinates (-22700, 49.6, -2257). Everything in it is made by
`tools/planet/make_highmill.py [twist|lattice|lantern|waves|block|nav ..]` (about 2 s; no Blender), the roads by
`vibe_sectors roads assets/sectors/highmill`.

## What stands there

| Design | What it is | Triangles near / to 1.2 km / beyond |
|---|---|---|
| `twist` | 268 m, a rounded square of silver glass that turns 80 degrees on its way up; fins on every bay, a line of light up each corner | 60,000 / 1,800 / 700 |
| `lattice` | 172 m, bronze glass in a cage of steel diagonals that come down to the paving as its columns | 9,900 / 4,400 |
| `lantern` | 204 m, limestone in steps, piers between dark windows, planted terraces, a lantern that glows at night | 19,000 / 2,800 |
| `waves` | 112 m, flats behind white balconies whose edge runs in waves | 55,800 / 6,600 / 280 |
| `block` | the square: paving between dark bands (`PITCH`), a pool with two bridges, 60 trees, planted beds, benches, lamps, a sculpture | 16,500 |

The towers are **designs on plots** (`plots`, `plot` in `place.pkg`): however many of one design stand in the city, it is in memory once.
The rest of the city is meant to be made of these and a few more. The ground floors are real rooms behind real glass and open to walk into;
above them every window is drawn by the wall itself.

The people (34 who live there: `highmill.nav`, made by `nav`) walk the bands of the paving, sit on the benches, cross the bridges. The ring
street has eight cars. The north avenue ends on the road from home, the south one is where the road to Brook Farm begins
(`vibe_sectors link assets/sectors highmill:south:last brook-farm`; before the city it began at the mill's lane).

## The curtain wall: a facade without geometry

Texture index **-92 .. -95** in `place.pkg` is a wall of glass (`engine/facade_glass.h`, `shaders/facade_glass.glsl`): -92 silver blue, -93
bronze, -94 dark (between stone piers), -95 clear (flats). One quad may be a whole side of a tower. Its texture coordinates count the bays
(u) and the storeys (v, whole at the floor line); every pixel finds out whether it is frame, spandrel or pane.

- **Behind the pane** is a room (`interior_window.glsl interior_room`, the shader the home tower's windows have), other rooms on every storey;
  a storey in seven works late.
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
| the air, all four towers | 19.7 ms | 18.8 ms |
| the square, by the pool | 18.5 | 19.7 |
| the street under the glass | 17.5 | 18.1 |
| the square's corner | 18.5 | 19.7 |
| the forest roads to it (trees, not towers) | 25 - 26 | 22.5 |

At home nothing changed: the same six places before and after, day and night, within 0.25 ms either way. Until somebody comes near only its card is there (`root.cards`).

## From far away

The far model is drawn from 1.7 to 6.2 km, its card's blocks beyond that ([places.md](places.md), "Places seen from far away"). **After a change of a
tower: `vibe_sectors overview assets/sectors`.** At night the lit rooms are drawn at every distance, taken together in clusters of about two pixels:
`fg_clusters` in the real glass, `fs_rooms` in the blocks. So a building with a curtain wall gets no baked far card (`part_imp_rules.h imp_keeps_group`): that has one
light for all its panes, and the towers stood as grey blocks from 1.5 km on.

## What it changed elsewhere

- **Blotches on walls beyond 24 m** (`dl_vis.glsl`, the far occlusion rays): their turn stood still on the surface, and Ray Reconstruction could
  not average it away. What is built gets another turn each frame when Ray Reconstruction is on.
- A lamp's line in a `.col` file may end in `warm` after `reach`: a floodlight that washes a facade in warm light instead of a sports field's cold one
  (`place_package.h RoomLamp::warm`, `package_stream.cpp`).
- `vibe_sectors link` keeps clear of another place by that place's own size, not by 400 m (`sector_link.cpp`).

