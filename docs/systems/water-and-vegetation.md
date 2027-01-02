# Water and vegetation

[Architecture overview](../ARCHITECTURE.md)

## Distant sea waves

Fine ripples disappear into the filtered wave textures with distance. This used to reveal rows of identical 41 m crests, then a single enlarged wave field repeating every 139.4 m. [Sea shading](../../shaders/water_waves.glsl) now varies the phase, heading and wavelength of the 41 m and 13.7 m bands and of the enlarged swell. Each band has its own [triangular grid](../../shaders/sea_patches.glsl) anchored in world space. Adjacent triangles sample the same two wave fields along their common edge. The weights have unit squared length to preserve slope energy. Each sample rotates the pixel footprint into texture space and the slope back into world space.

The first 60 m retain the physical wave normals. [The water pass](../../shaders/terrain_rm_main_water.glsl) blends in the new shading through 220 m, fading the parcel offset and residual foam as the patched crests take over. Beyond that point it skips both iterations of the parcel lookup. The broad swell still fades in between 150 m and 450 m. Displacement, buoyancy and the CPU wave query are unchanged. `VIBE_OLD_SEA_TILES=1` bypasses both the patches and the enlarged swell.

The `[water]` tests check shared edges, negative coordinates, slope weights and repetition along both axes. On 2026-12-20 a separate GPU check compared the previous and current shading with the same simulated waves and an 8 m/s wind. Across a 2.8 km field, the correlation of slope vectors shifted by the old swell period fell from 0.93 and 0.92 on its two axes to 0.03 and 0.002. This measures the filtered wave fields in isolation. It excludes the sky, post-processing and frame time.

## Woodland debris

**Small debris on the ground** controls the [woodland meshes](../../src/engine/forest_floor.h) in both forest renderers. They are visual detail, without collision or gameplay state. Fallen logs, stumps, forked boughs, drifts of curled leaves and mushroom colonies use species 49–53. Each has three hand-built detail levels. The meshes share the existing bark texture. Their parts 41–47 distinguish bark, cut wood, shelf fungi, stems and gills, caps, leaves and moss in [the material shader](../../shaders/scatter.frag).

[Placement](../../shaders/tuft_place.comp) uses the existing debris candidates. The island supplies crown cover, conifer cover and the trunk footprint. Outside it, the wild flora grid supplies forest density when available. The [selection rule](../../shaders/forest_floor.glsl) gives one candidate in each group of five a chance to become heavy wood. It tests canopy density, distance from roots, grade and changes in slope. The surrounding hard-ground test includes the size of the object. Smaller pieces gather in irregular pockets. Broadleaf litter and mushrooms become more common in autumn. Under island crowns the grass thins in these same pockets while the ground debris setting is on.

All five use the existing packed ground normal for the mesh and its shadow. The nearby clutter shadow map draws all five and the wider map draws logs and stumps. Projected size selects the mesh, with the finest detail above a 47 pixel radius. Leaf drifts and mushrooms fade by 28 m. Larger objects follow the debris range of 55 m. The existing `VIBE_LOG_GRASS=1` report includes counts by type and detail level. The [plant list tests](../../tests/test_plant_lists.cpp) check the index ranges, nondegenerate triangles, materials, normals, culling bounds and placement decisions.

On 21 December 2026 a matched 1280 × 720 view at (139.4, 39.55, −3.2), yaw −1.13, pitch −0.65 and 14:00 used the alternate forest renderer with all four advanced bits. The initial packed plant list grew from 12.1 to 13.0 MB. The median of the four reports after the first frame was 9.49 ms before and 9.565 ms after for the sum of GPU passes. Plant culling stayed at 0.58 ms. These are local samples from one camera.

## The floor of a wood

Since 2026-12-30 the ground under trees is a floor of fallen leaves or needles with moss in it, and the grass grows in the gaps. It was lawn with a bare ring round each trunk.

**One rule**, [wood_floor.glsl](../../shaders/wood_floor.glsl): from the crowns' cover over a place, the tree's foot there and a slow noise. The ground's material, the turf, the tufts and the loose pieces all ask it, so grass never stands on the litter and the litter never lies under a meadow.

**Where the trees are.** On the home tile, the cover picture (`world_textures.cpp bake_veg_shade_pixels`). Beyond it the near ground's cut mask carries them: 1 to 62 a tree's foot, 241 to 254 how much of the sky the crowns take, each for conifers and broadleaf trees apart ([near_ground.h](../../src/engine/near_ground.h) `foot`, `wood`; `near_trees` in the shader; test `[kept]`). `veg_stream.cpp wv_nf_poll` writes them on its worker from the trees of the cells made so far. A `break` where a `continue` belonged ended that list at the first cell still on its way: after most jumps no tree had its ring.

**The ground** (`terrain_rm_main_ground.glsl`, "THE FLOOR OF A WOOD"): the leaf or needle scan (texture slots 96, 97) is read in the place of the soil's, not over it, so it costs no extra reads. A leaf has one size near and far: instead of larger tiles with distance, the two samples are the same scan shifted by the steps of a slow noise, which also hides the repeat. Moss fills the low places first. Fallen leaves cover the formula's pebbles and gravel (`g_peb_keep`, one value a pixel for the march, the light and the stones' shadows).

**Its borders are drawn by height** (within 40 m; `by_h` in `terrain_rm_main_ground.glsl`). The floor's border is a band; in it the second of the two samples is the earth's scan, and the higher of the two shows (`rm_height_blend`), so whole leaves lie over the earth. Leaves meet needles the same way, and so do the two copies of one scan, which a cross-fade showed through each other. No sample more than before.

**Relief.** Three things agree on it. The drifts (`litter_drift` in `wood_floor.glsl`: 3 cm high, half a metre to a metre across) are in the ground's displaced height, in its normal and under the loose pieces. Within 9 m the view ray is marched into the scan of the leaves or needles, as it is into rock (`rk_march_begin`, site 3 and 4). And the grain laid over the baked ground close by is the floor's own scan; it was taken for a lawn and had none.

**No marched shape where the colour shows none**: `gr_march_begin` (mud plates, mole hills, burrows) keeps off a wood's floor and kept ground (`g_mr_site`, `g_rm_tidy`), and the loose stones off kept ground (`g_peb_keep`). They did not: the plates' edges stood as smeared steps in the needles, and a stone painted with grass as a striped bar in a lawn.

**Loose leaves** (`strand_place.glsl leaf_shape`) are one mesh, bent in the vertex shader: curled along the rib, cupped and twisted by where each lies. One in three rocks in a gust within 14 m. The shadow pass bends them the same way. Their surface (`scatter.frag leaf_worn`, for the leaf heaps too) has blotches, specks and a browned, bitten edge within 9 m; twigs have bark, and each needle its own age.

**The open grass** (`tuft_place.comp`, wild turf only: none of it on mown or planted ground): long and short patches some ten metres across, dead straw-coloured clumps gathered in others, and clover in the short grass - the sorrel mesh of the wood, placed by the debris.

**What lies on it** (`tuft_place.comp`): around trunks nothing but grit lay before, because a foot counted as cleared ground. The debris now takes the trees from the same mask, and a second pass of the same rule (`plant_gpu.cpp` kind 18, THE LITTER CLOSE BY) lays leaves, twigs and cones four times as thick within 17 m.

They lie on the ground **as drawn** (`carpet_fine_ground`), not on the height map: between its 1 m samples a knoll bulges a few centimetres over the line, and the leaves on it were buried. The ground's own small stones fade out under the litter (`peb_wood`), and where none is left their march is skipped.

**Cost**, whole frame, before and after, the owner's settings, 2026-12-30: two woods and the home wood 0.6 ms less each (the turf that no longer grows there: `w_scatter` 0.95 to 0.24 ms on the knoll), a coast slope under trees 0.4 ms more, a lawn 0.3 ms more. One run each after the caches were full.

## Woodland light and detail

[Vegetation culling](../../shaders/veg_cull.comp) samples the two scales of woodland colour once per visible plant. Its mesh and baked image share the same [32-bit word](../../shaders/veg_draw.glsl). From low to high, it holds 10 bits of mesh detail, 9 bits of blend, 5 bits of thinning and 8 bits of colour variation. A fully hidden plant exits before packing. The [rock cluster path](../../shaders/cluster_cull.comp) writes full detail and leaves the other fields clear.

[Forest detail](../../shaders/forest_depth.glsl) uses the distance to the bounding sphere. In sheltered directions, the extra reduction in branches and leaf sprays starts at 32 m. On small projected trees it starts at 48 m and fades out as their screen radius grows to 85 detail pixels. The stronger reduction wins. Neither rule removes a tree or shortens its draw distance. The [CPU diagnostics](../../src/engine/vk_engine/nature/vegetation.cpp) use the same functions. The [vegetation tests](../../tests/test_veg_lod.cpp) cover the packed fields, distance ramps and mesh overlap.

The [vertex shader](../../shaders/veg.vert) curves each spray's normals around its attachment after wind deformation. [Surface shading](../../shaders/cube.frag) preserves bark grain and softens the green cast on individual leaves. [Deferred lighting](../../shaders/deferred_lighting.frag) lets the sky illuminate nearby shaded foliage as the sun drops.

## Beach sand and strand line

The [sand profile](../../shaders/beach_profile.glsl) combines two sets of wind ripples. Each returns a height and two slopes. The [ground material](../../shaders/terrain_rm_main_ground.glsl) uses those values for displacement and lighting, fading the ridges on packed sand. The [colour pass](../../shaders/terrain_rm_main_light.glsl) gives the upper beach pale drifts, collects darker minerals in hollows and resolves the finest grains after the terrain cache lookup. Their contrast fades as the area covered by a pixel grows.

The [wet band](../../shaders/shore_wet.glsl) follows the local sea level and the furthest reach of the swash. The sand darkens gradually above that line. The thin sheet of water left by a breaker drains separately, so a reflection can disappear while the sand stays damp. The [inland grit layer](../../shaders/terrain_rm_main_gi.glsl) fades out at sea to preserve the sand, footprints and stones underneath.

At Shoreside the [pebble distribution](../../shaders/terrain_rm_pebbles.glsl) leaves scattered patches of shingle. The surface intersection, shadows and shading use the same densities. The [strand line](../../shaders/tuft_place.comp) uses the mean high-water mark to scatter clumps of wrack and occasional driftwood. Shells extend down the exposed beach.

The [meshes](../../src/engine/scatter_debris_meshes.inl) use parts 28 through 30. The whole parts of the instance's green and blue channels [carry the ground normal](../../shaders/strand_place.glsl) to both the colour and shadow passes beyond the home height map. The fractional parts retain the tint. Inland deadwood now has its own meshes and shares the normal encoding. The [beach tests](../../tests/test_beach.cpp) check the ripple slopes against the height and the moisture gradient through the swash.

## Breaking waves and foam drift

The [wind wave simulation](../../shaders/water_sim.comp) uses a positive spatial phase in its inverse transform. A negative time phase makes the dominant waves run with the wind, and a quarter-cycle offset moves neighbouring parcels towards each crest. Wave frequencies use whole cycles per hour to match the animation clock. The same transform supplies the smaller ripples on other bodies of water.

The 41 m and 13.7 m bands keep foam coverage in the fourth channel of the displacement texture. Once the row transform is complete, the column transform reuses the spectrum image to hold the new positions and the previous foam. The gradient pass can then read those neighbours and write the new coverage without sampling its own output. The [dispatch order](../../src/engine/vk_engine/water/water_sim.cpp) and texture sizes stay the same.

[Breaking and drift](../../shaders/sea_breakers.glsl) use the local compression of the water surface. Wind transports the bubbles across the moving wave particles. Their concentration rises during a break and decays exponentially after it. The [water shader](../../shaders/terrain_rm_main_water.glsl) reads this history while locating each parcel, blends the residue into fresh whitecaps and fades it before the patch is smaller than a pixel. Fine crossing ripples come from a filtered, rotated copy of the short wave band.

The `[water]` tests exercise downwind propagation, compression at a crest, the hourly clock wrap, transport in both directions and decay at 30, 60 and 120 frames per second.

On 2026-12-19 the median of the final four `w_terrain_water` reports at 1280 × 720 increased by about 0.02 ms in daylight at 14 m/s, 0.05 ms in rain at 16 m/s and 0.01 ms in moonlight at 5.5 m/s. The separate `water_sim` medians changed by at most 0.02 ms. Each pair used the same camera and capture schedule. The four-second motion capture was excluded from the timings.

## Breaking waves at the beach

On 23 December 2026 the waves became higher (1.5 m in a sea breeze, was 1.15 m), the rolling white water a third deeper and the foam behind a breaker longer and whiter.

The surf is one function, `su_at` in [water_surf.glsl](../../shaders/water_surf.glsl), with a CPU twin in [surf_wave.h](../../src/engine/surf_wave.h). Keep the two in step. Since 22 December 2026:

- A bank steeper than sand can lie is no beach: from a slope of 0.35 to 0.85 the run-up falls to a fifth (`su_run_up`, CPU twin
  `surf_wave.h run_up`; 2027-01-01). Before, the sheet climbed a harbour's bank two metres up and stood there as a white wall.
- The swash runs up the sand in lobes a few metres wide (`SuPl.lobe`, 0.70 to 1.30 of the even run-up) with a finer scallop on them, and the front is ragged by a few tenths of a metre.
- The splash off a crest is a ragged row of spouts (`fx_ribbon.frag`, curtain with tint.z 2.3). A bullet or a body in the water keeps the single crown (tint.z 2.0): one arch on a wave looked like a white tent.
- The sheet lies on the sand as drawn. Its height comes from the smoothed bed, so sand a few centimetres higher used to cut it off. The hit lifts it by that difference (up to 25 cm, measured from the still sea's level) and it ends only where its own thickness does. Near the waterline the shading takes the depth from the sheet's function, not from the hit, so both sides of the still sea's level look alike. A breaker's foam and roll fade over the last 13 cm of depth, like its height; they used to stop at depth 0 and drew a straight seam there.
- White water has a shape. The tumbling masses of the roll are lit by their own slope, with cool shade in the hollows, where a pixel is finer than 24 cm.
- Looking toward the sun, the thin top of a rising wave glows green before it breaks.
- Spray belongs to the waves. [water_spray.cpp](../../src/engine/vk_engine/water/water_spray.cpp) keeps up to 72 breakers within 62 m of the eye. A breaker rides in with its front at `surf::front_speed`, is put back on the crest every third tick and ends when the front stops breaking. It throws droplets and heavier gobbets forward off the lip, crowns of torn water and, in a wind over 5 m/s, mist. On a steep shore the water goes up instead of forward. All droplets drift with the wind.

The foam texture keeps one direction for the whole sea (`wt_foam_tex_dir`). It used to turn with the local current, and because the pattern is laid out in world metres, a thousandth of a radian between two pixels became noise. The lace also thins out over the last 10 cm of depth, so it no longer stops in a straight line at sea level.

`VIBE_LOG_SPRAY=1` logs breakers, droplets, mist and crowns once a second. `VIBE_NO_SPRAY=1` turns the spray off, `VIBE_NO_SURF=1` the surf.

## Sea light and foam

[Sea optics](../../shaders/sea_optics.glsl) uses the depth below the local still water level to blend between shallow coastal water and open sea. A passing wave changes the path length through the water while the seabed determines the sediment colour. Red light fades fastest. The [water pass](../../shaders/terrain_rm_main_water.glsl) filters the sunlight reaching the bed and the light returning along the refracted view ray. The same coefficients apply to light scattered inside the water. The river mouth blends back into the existing current and sediment model.

The shader measures crest height from the local level and combines the height spreads of the wind waves and swell. Sunlit crests transmit more blue-green light while troughs stay darker. Compressed faces retain more ripple detail. White water softens the sun reflection. The coarser foam pattern follows accumulated wind drift and the short displacement of a breaking wave. This keeps local changes in flow from stretching the texture during long sessions.

The `[water]` tests compile the same optical functions as the shader and check the response to depth, attenuation and changes in sea level.

On 2026-12-19 the median of the final four `w_terrain_water` GPU reports in 480-frame captures at 1280 × 720 went from 1.71 to 2.12 ms by the beach and 1.06 to 1.10 ms offshore. The beach camera was at (2063, 26.8, 2693) at 11:00 with 7.5 m/s wind. The offshore camera was at (2230, 24, 2728) at 08:00 with 11 m/s wind. These short captures include changing wave coverage and overlap with other GPU work.

## More kinds of trees and bushes (2026-12-24)

[wild_trees.h](../../src/engine/wild_trees.h) adds 16 northern trees (fir, spire spruce, wind-bent pine, juniper, holly, beech, rowan, aspen, alder, hawthorn, mountain birch, young ones) and 7 bushes, 0.5 to 30 m high. `in_wood` swaps about half of the closed woods' trees for them. A second planting grid of its own (`tree_at`, `bush_at`) puts copses, lone trees, understorey and dwarf trees up to 92 - 122 m over the water on the open land. The home tile (`world_props.cpp place_vegetation`) and the streamed cells (`veg_stream.cpp`) ask the same functions. The volcano keeps its own succession.

Their leaves are cells 8 - 15 of the leaf atlas (now 4 x 4, `assets/foliage/leaf_atlas3.png`, made by `tools/foliage/make_leaf_atlas3.py`); an odd cell is evergreen (but for 7, the shrubs'). Cost over six views at 3440 x 1369: 0.1 ms on average. `VIBE_NO_WILD_TREES=1` leaves them out. Tests: `[wildtrees]`.

## The lie of the land: hollows and crests (2027-01-02)

What grew where went by height, slope and noise. So a gully and the crest beside it, equally high and equally steep, carried the same wood and the same turf, and from
the air the hills were one even brown-green. Now every place has one number more: **+1 in a hollow .. -1 on a crest** (`engine/land_lie.h`), how far the ground
lies under or over the mean of its surroundings, near by (~30 m: a gully, a knoll) and wider (~90 m: a valley's floor, a ridge), from the land's heights every 16 m.
On an even slope and on a plain it is 0 and nothing changes. What goes by it:

| what | in a hollow | on a crest | where |
|---|---|---|---|
| the ground's colour | deeper green, cooler | dry, straw | `getMaterial` (`gmix`, `exposure`), `lie_tone` in `scene_ubo.glsl` |
| how high up woods reach | as if up to 18 m lower down | as if 16 m higher | `land_lie::lift` = `lie_lift`: cells, home tile, flora grid, the far woods' colour (`rm_forest`) |
| closed woods | as they were | up to 38 % thinner | `land_lie::woods` = `lie_woods` |
| single trees, bushes | more of them, larger, alder and birch and spruce | fewer, lower: juniper, hawthorn, bent pine | `wild_trees.h` (`Site::lie`) |
| flowers, ferns | the wet community on low land, the plants of damp ground | the hill plants sooner, those of dry ground | `flora_community` (`lie`) |
| wild grass, flowers | up to 28 % / 16 % taller | as much shorter | `tuft_place.comp` |
| old snow in summer | the line 12 m lower | 22 m higher: the wind sweeps it | `snow_line_lie` (ground, grass, stones) |

The number of trees stayed the same (three places from the air: 55.5 -> 55.2, 70.0 -> 70.5, 44.5 -> 45.5 thousand); they stand elsewhere. Roads, places, the trail and
everything else that keeps trees away come first, as before.

### Loose rock and bare crests (2027-01-02)

Stones too went by height and noise alone: over 79 m a whole hill was stony, its gullies and its knolls the same, and below that none lay where they fall. A second number, **loose, 0 .. 1**
(`land_lie::loose`), says where rock gathers: at the foot of land steeper than about 27 - 39 degrees, thinning out over some 40 m, and on a sharp crest, where wind and rain
took the soil. What goes by it, always together with the lie of the land:

| what | at a slope's foot | on a crest | in a hollow | where |
|---|---|---|---|---|
| how stony the land is | as stony as `loose` | from 16 m lower down | from up to 18 m higher, and half of it under the soil | `stony_land.glsl stonyPlace` (C++ and shader): `rm_rocky`, `scp_stony`, `scarpet::stony` |
| the ground | rubble, in patches (`rm_scree`) | **bare rock** in patches of some 10 m, rubble round them: the ground counts as steeper there (`stonyBare`, `rm_bare`) | as it was | `terrain_rm_main_ground.glsl`, `getMaterial` |
| loose stones, blocks of 0.3 - 3 m | more, and larger | more | fewer | `stone_carpet.glsl`, `places/objects.cpp` |
| blocks and slabs from the scans | in a fan, half sunk, where it is gentler than 26 degrees | low slabs | none | `nature/rock_flats.cpp flats_by_land` |
| the turf | gives way to the stones | none on bare rock | climbs up to 18 m higher | `tuft_place.comp` |

None round the castle and on the volcano (both have their own), little on the green headland (`land_lie::loose_room`), none near ground that is dead level: no land is, so it was levelled for
building and its edge is no crest. 16 % of home's land has some. In the map it is the third channel of picture 0; the flora grid packs it with the lie (`fl_grid`). `VIBE_NO_LOOSE_ROCK=1`: without it.

### How it is kept

- **One lattice for everybody.** The card reads a picture of 1024 x 1024 points round the eye (`terrain/land_map.cpp`, binding 90, `land_map.glsl land_lie`; two more with heights alone: terrain.md "The land's shadow reads no formula any more"); a streamed cell
  reads its copy in memory, or works the same numbers out from heights of its own (25 x 25) where the map is not there yet or on another chart; the home tile has a lattice of
  its own at start-up. The numbers are the same bit for bit (test `[landlie]`), so a tree does not depend on who asked first.
- **Cost**: the whole map 0.19 s on six low-priority threads at the start, after that only the strips that came into reach. A cell takes as long as before (2.0 - 3.3 ms). The ground's colour is in the
  baked pictures, which wait for the map (at most 240 frames). Frames over the hills, in a wood and in the second city: 11.6, 11.2, 11.1 and 9.9 ms against 11.6, 11.2, 11.5 and 9.7 before.
- **The litter under trees** (`wood_floor.glsl`): only where crowns close is the ground all leaves. A tree by itself in a meadow has grass coming through: from the air each had a red-brown
  disc.
- `VIBE_NO_LAND_LIE=1`: without it (the map's second number is 0). `VIBE_LOG_NF=1` logs the map's making.

## Leaves instead of blobs (2026-12-30)

The owner: "groups of leaves are solid blobs with hard edges". Five causes, each with its own answer:

1. *The sprays had eleven leaves of 30 cm.* `tools/foliage/make_leaf_sprays.py` paints a branched twig with 100 - 280 leaves of 5 - 11 cm into the cells of oak, spruce, birch, pine, maple, willow, beech and aspen, and one with larger leaves for shrubs (cell 7, `wild::ShrubLeaf`: the one odd cell that is not a needle tree's - `veg_needle_cell`). Each cell keeps its mean colour. A spray covers 32 - 45 % of its card.
2. *The smaller levels of the sheets closed up.* `tex_format.h` `Cover`: every level of the leaf sheets is scaled so that as large a share of each cell passes the cut as in the full picture.
3. *The air between the boughs was cut per pixel*, with a hard edge through the leaves. `veg_void.glsl` decides it per whole spray, by the point it grows from; the vertex shader leaves the card out. The baked far trees use the same rule.
4. *A thinned tree's leaves grew.* Further off a tree is drawn with fewer sprays, each up to four times as large. Such a card now shows 2 x 2, 3 x 3 or 4 x 4 small sprays (`veg.vert` `sprays`, `veg_leaf.glsl` `veg_card_tile`), so a leaf keeps its size at every distance. Each card changes over at its own moment.
5. *The shaded half of a crown was forty times darker than the lit half*: several darkening factors multiplied. They are milder now (`cube.frag` `crown`, `deferred_lighting.frag` canopy, `veg_impostor.cpp`).

Twigs just under a pixel wide are drawn a pixel wide, so the outer sprays do not hang in the air.

**Cost** (GPU, 2560 x 1440, the owner's settings, against the version before it, same views): depth and colour of the trees together 1.01 -> 0.84 ms inside a wood, 0.80 -> 0.71 at its edge, 1.04 -> 0.95 over a wood from 45 m up; whole frame 10.29 -> 10.24, 9.80 -> 9.77, 9.50 -> 9.50. Two things pay for it: what is the same all over a spray (air, hue) comes from the vertex shader (`vShellBase`), and since enlarged sprays keep their leaves, every level of detail starts a fifth nearer (`PlantsSys::veg_lod_res_scale`, 0.8; the ray scene and the shadows ask the same function).

## What a far tree spends its triangles on (2027-01-02)

At a wood's edge the trees took 1.0 of 11.3 ms at 50 %. Measured by leaving things out of `veg.vert`: the leaves 0.1, the wood half, the rest is
the submission itself - 4 million triangles, twice a frame. Counted per draw bucket: a tree 400 - 530 m off sent 850 - 1050 triangles, 80 - 90 % of them
wood, and **more than half of it was its ROOTS** (240 - 600), which every level had kept nearly whole. So:

- *The foot follows the level* (`engine/veg_root_lod.h` `far_foot`, called where the lists are made, `vegetation.cpp`). The lists that are only drawn
  (the odd buckets and the last, `bucket_filtered`) get a simplified foot over the same vertices: it may move `kFootPx` of a pixel at the list's NEAREST distance
  (`bucket_px`: the inverse of the cull's detail curve and triangle budget). The last bucket has no roots at all: the trunk stands on the ground by itself.
  The built meshes (even buckets), which the rays use, are as they were. `VIBE_VEG_WHOLE_FEET=1`: as before, to compare.
- *Limbs that went at a stroke.* `veg_stem_lod.glsl` lets a list skip limbs that `veg.vert` has closed anyway; since the thicker limbs (2026-12-31) the shader closes
  them at 0.24 px (0.06 in winter), the lists still at 0.45. Now one line, `stem_closed_px`, with the winter in it (it rides on the fraction of `params.w`:
  the push range is full). The tests hold it against the shader's own numbers.

## Sharp leaves at half the resolution (2027-01-02)

The owner asked whether trees could have a higher render resolution of their own. They share one picture, depth and light with everything else, so no; and the whole picture at 58 or 67 % instead of 50 % costs 1.6 and 3.6 ms of 11.2 in a wood. It was not the resolution either: at 50 % with the trees' full detail (`veg_lod_res_scale` 0.8 instead of 0.5) a wood looked as it does at 100 %. What made the pale haze, and what was done:

1. *Leaves smaller than a pixel.* Point 4 of "Leaves instead of blobs" (above) cut an enlarged card into up to 4 x 4 sprays, from 40 m on nearly every one. `veg.vert` `sprays` now also asks how many pixels a metre is there: under 10 a card gets fewer and larger sprays (down to 0.45 of the number). It counts pixels of the RENDERED picture, so it holds at every scale.
2. *One shade and one tilt for a whole card.* `veg_leaf.glsl` `veg_spray_own` gives each spray its own numbers; `cube.frag` lets it lie deeper or further out and lean its own way.
3. *Green frames between the trees.* The outermost pixels of a card of many sprays all come from one line of the picture. `veg_card_sample` `rim` cuts them, in the depth pass and the colour pass alike; a card seen from its side no longer is a bright stroke.

Measured at 3440 x 1400 (50 %), old and new by turns: the edge of a wood 11.06 -> 11.10 ms, inside one 11.27 -> 11.05; the trees' own passes +0.01 to +0.05. Shimmer of a held view without wind 21 % less, with wind the same. On top of that every tree has a fifth more detail at half the resolution (`veg_lod_res_scale` 0.6 instead of 0.5; the owner: worth it): +0.2 ms at the edge of a wood and inside it, nothing measurable over open land. Full detail (0.8) would cost 0.8 ms.

## No nets and grids on trees (2026-12-31)

Seen from a boat moving along the river, every tree between 60 and 150 m wore a woven net of dots, and many crowns ended in straight rows of tufts. Four causes:

1. *Mesh and far card were blended per pixel* with a moving noise that the picture's filter was meant to smooth. It does not: the depth itself flickers, and the noise stays
   as a pattern. Leaves now go a whole spray at a time (`veg.vert`: a spray shrinks at a moment of its own) and the card comes in by twigs that stand still on the tree
   (`veg_leaf.glsl` `veg_imp_cut`). Each has its share (`veg_draw.glsl` `veg_share`), together over 1 all the way. Only wood, rocks and a plant fading in or out at
   the end of its range still go by pixels.
2. *A far card's sprays stood in rows* (point 4 above): `veg_card_tile` lets the rows wave and slide against each other - by nothing at the card's edge, so no spray is cut -
   and turns each spray by quarters.
3. *Far firs were solid, round-edged blobs*, which the net had hidden: a texel of the bake is half a metre of twigs and the sky between them. `veg_imp_sample` tears the
   edges with a grain that stands still in the baked view (`grain`), flat pieces for conifers, and fades it out where a twig is under a pixel.
4. *A tree went dark when its card took over*: 0.65 of the mesh's brightness for firs, 0.8 for leaf trees, measured on the same trees drawn both ways (setting `tree_impostor_px` 10
   and 64). `cube.frag` lifts the card there and lets go with the distance; whole woods are now within 5 % (they were up to 20 % darker).

Cost: none measurable (three views, 3440 x 1400: +0.0 to +0.17 ms of 15). Shimmer of a held view, relative to brightness: +1 to +3 %.
To see such faults, film a ride (`VIBE_FILM_PATH`, `VIBE_TEST_HOLD=1`, `VIBE_SHOT_SEQ`): most of them do not show in a still picture.

## Bare trees have twigs (2026-12-31)

The owner: "... and so the same with trees" (photorealistic, blending, performance). In winter the limbs of a broadleaf tree or a bush stopped where its leaves began: a wood was a stand of spikes.

- **A leaf card turns into a twig** (`veg.vert`, the winter block): as its leaf goes, 62 in 100 of the cards come back as one bare twig (`kVegTwig` on the card's number, `kTwigShare`). No new geometry and
  no picture: `veg_leaf.glsl veg_twig` draws a bent stem, side twigs left and right by turns and twiglets on those, each found by folding the card onto the nearest one. A line under a pixel wide is
  drawn a pixel wide and shrinks back at a distance of its own, so a crown thins out and does not turn into dots; a card seen from its side keeps only its stem.
- **It is wood** (`cube.frag`, `twig`): bark's light, no leaf's; its normal is turned to the eye, and snow lies on some of them.
- **Real limbs stay longer in winter**: thin ones were dropped early because leaves hid their ends.
- **What decides about a whole card must be the same at its four corners to the bit.** `tone` is not (it is made of a difference of two positions): corners that disagreed on "a twig or nothing" left a card
  with a corner without data - blue sparks and long pale stripes against the sky. The card's own whole number `q` is. How it was found: the lighting pass marked every pixel far too blue
  by the path it came through, and `VIBE_VEG_NO_EQ=1` made them many times more, so the plant shader itself wrote them.
- **Cost** (3440 x 1400): winter +0.45 ms under a big oak (0.13 drawing, the rest is lighting tree where there was sky), +0.25 by a brook in a wood; summer nothing. Not in the ray scene: a twig throws no shadow of its own.

## Limbs that bend, thicker and taller trees (2026-12-31)

From close by the branches were straight poles with five to seven sides, and all trees had much the same build. `engine/eztree.cpp` grows them differently now:

- **A limb turns where it forks.** Its side branches are chosen first (`Fork`), and it leans away from each of them and loses part of its thickness there. On top of that it
  strays from its heading and comes back (`Axis::crook`). A limb is now 3 to 5 times as far from a straight line as before.
- **A stem that divides flows into its limbs** (`Axis::neck`): each leaves with the stem's thickness and direction and turns into its own within a few radii. A branch on a stem
  has a hollow fillet at its foot instead of a ring.
- **Round close by**: 14 to 9 sides for what is thicker than 7 cm, shallow lobes on trunks and heavy limbs. Straight stretches pay for it: `thin_rings` leaves out every ring that the
  line does not need (within 4.5 mm in the closest mesh, more in the coarser ones), so the triangles go to the bends.
- **More variation** (`TreeHabit`): `girth` (thickness of the stem), `crook`, and `fork` (two or three stems from near the ground: a quarter of the ordinary leaf trees, the coppice,
  the alder, the mountain birch). In half of the trees that divide one limb takes the lead. Dead stubs stand on stems under the crown.
- **Sizes**: conifers 10-27 m (they were 8-18), old pines 25-37, leaf trees 6.5-18.5, old oaks to 22; the wild kinds are in `wild_trees.h` `spec()`. Tall crowns have more leaf cards.
- **One bumps into the stem that is drawn**: `VegArchetype::trunk_r` with `trunk_half` (`world_props.h`) instead of a box of one width for all.

Every mesh of a tree still has each limb in the same place (test `[treelimbs]`), so nothing jumps when the distance changes it.

**Cost**: triangles of all types together 1,341,000 -> 1,796,000 in the closest mesh, 477,000 -> 510,000, 179,000 -> 184,000 and 83,000 -> 78,000 in the further ones; by these counts about 12 MB more vertices and indices.
Whole frame, five views in and near woods, 3440 x 1400: between -0.3 and +0.3 ms of 11 to 17 (drawing the near trees +0.1 to +0.3, their light +0.1 to +0.2).
The roots alone are 9,000 to 15,000 triangles of a near tree (test `[roots]` prints them): the first place to look if this has to be cheaper.

## Plants that hang over the rock (2027-01-01)

The owner: "overhanging grass / foliage on rocks, basically falling down the rock - grass on top of rocks, but also falling off". Before, grass stood on
flat tops alone (`rockf_tops_poll`); nothing knew where a rock ends.

**Where.** One picture of the land from above, an eighth of a metre a texel: the ground as drawn, over it every rock's triangles. A plant may root where
it is level behind and drops in front (`rock_plants::edge_at`): soil that ends above a cutting, a ledge half-way up a cliff, a block's flat top are the
same case. The drop in front gives the way it hangs, how far the edge is, how the face leans and how long it may be (never longer than the drop). Not on: a bank of
earth, a round boulder's shoulder, rock the water or the sea washes, white sandstone, desert, above the snow line as the climate counts it (the long range is green far higher).
Patches of 5 m and of 1.6 m make a wall lush here and bare there; creepers ask for 1.6 m of upright wall, ferns for a small ledge.

**How it is drawn.** Three species at the end of the plants' list (`ScatterSet::kRockPlants`), so `plant_cull.comp` decides range, sight and level of detail per plant on the card. The
meshes lie flat; `rp_bend` lays one over its edge and down the face, and lets what hangs free swing in the wind. Shadows in the two near maps. Winter: frost on the grass, the creepers stay green.

**Streaming.** 16 m tiles out to 176 m, on one background worker, the nearest first, 24 a round (1 - 180 ms on the worker). A tile is made again when a rock on it changed; the list goes
to the card only when it differs. The same place gives the same plants in every chart (the pattern repeats once a chart tile).

**Cost** (main PC, the owner's settings): not measurable on the card - 10.90 ms with, 10.87 without at the greenest cutting; 11.52 / 11.55 at the castle road. About 1 MB of video memory.
`VIBE_NO_ROCK_PLANTS=1` turns them off, `VIBE_LOG_ROCK_PLANTS=1` says what each round made.

## Forest stands

Until 2026-12-19 a tree was a conifer by one die against its height, so every wood was the same even mix of conifers and broadleaves at a given altitude. `engine/forest_stand.h` now gives the share of conifers at a spot. The streamed woods in `nature/veg_stream.cpp` and the home tile's planting in `world_props.cpp` both ask it.

The share comes from:

- the height, which is the earlier rule kept as the trend;
- the aspect, taken from the ground normal's z as in the flora rule: shaded faces lean to conifers and sunny ones to broadleaves;
- damp ground within 3 to 9 m of the local water level, which leans to broadleaves;
- a 300 m stand noise in home coordinates.

The sum is sharpened so that most ground belongs to one kind of tree. Two stands meet in a mixed belt.

Rules:

- It changes which tree stands on a spot and never where a tree stands. Both planters draw the same dice in the same order as before.
- The noise hashes integer lattice points of home coordinates, so a wood is the same from every chart and on every machine.
- Painted ground on the home tile keeps the preset's own share.
- Over a wide area the mix at each height stays within 0.12 of the earlier rule. `tests/test_forest_stand.cpp` (`[forest]`) checks this, the aspect and water leanings, and that spots 15 m apart agree far more often than spots 2 km apart.

Cost: two noise lookups for each kept tree on the worker that builds a cell. GPU pass totals on the RX 9070 XT at 1280 × 720 were unchanged within run-to-run spread at four fixed views. Before and after pictures: `build/trshot/procgen_wb_*.png` and `procgen_wp1_*.png`.

Open: the far canopy colour on the ground beyond 980 m does not know the stands.

## Foliage rendering

[`grass_dispatch.h`](../../src/engine/grass_dispatch.h) sends one dispatch row per visible
cell. Its centre and two random offsets travel in the existing plant parameter buffer.
[`grass_lod.glsl`](../../shaders/grass_lod.glsl) groups nearby points of the R2 sequence by
transposing a complete rectangle of point IDs. The remaining points keep their original
order. Placement, thinning, mesh choice and wind still use the original IDs.
`tuft_place.comp` can reject a whole disc outside a side plane and uses the clump's own
maximum height for the distant pixel test. The stone carpet keeps its separate schedule.

`tuft_place.comp` is one source for nineteen kinds (grass, heath, litter, sea floor, flowers, stones), 1.4 MB as a
program. The two kinds with the most candidates have small programs of their own since 2027-01-01, the same source built
with `VIBE_PLACE_ONLY`: `tuft_place_turf.comp` (the short grass, near and far) and `tuft_place_stones.comp`. What they place is
the same; the pass went from 1.04 to 0.89 ms in the wood by the river and from 0.99 to 0.79 ms in open land (RTX 4080,
3440 x 1440 output at half scale; `VIBE_PLACE_ONE=1` uses the large program for all). The gain is the smaller program: the
quick rejection of a candidate costs nothing that can be measured. Tried and left out: a work group that first gathers
what its quick rejection leaves and then goes through that list side by side. The far grass took as long as before, and the
stones and the near grass 0.3 ms longer, since they lie in heaps and the groups waited for the fullest. (Tried once more on
2027-01-02, with groups of 128, 512 and 1024: never faster.)

**The land in tiles** (2027-01-02). Counted on a ridge: 172 000 clumps of far grass came through the quick rejection, 152 000 stood where
grass grows, 7 800 were drawn. The others lay behind the hill, under the trees or under the picture's edge and found that out one by one, at the end.
Now a small program, `tuft_place_tiles.comp` (the same source, `VIBE_PLACE_TILES`), goes first through the 64 x 64 tiles of 8 m round the eye.
Each tile is a box round its ground, the rock tops in it and what grows on them (3.5 m); if the box lies outside the view or the occlusion test hides it, its bit
is set (`plant_lists.glsl` `PL_TILE0`, at the end of the command buffer). Grass, heath, flowers and stones look at that bit (`tile_unseen`)
before they ask for their ground. The debris does not: it may lie on a slab above the land. `VIBE_NO_PLANT_TILES=1`: without, to compare.
Anything new that stands higher than 3.5 m over the ground or its rock must raise that number or not ask.

Two things nobody saw are no longer worked out: the ground's close relief under clumps past 27 m (`scatter.vert` has faded it out by 26), and a flower's
ground where its die says that nothing grows in any community (`fl_bare`, a third of the candidates).

The two coarsest shrub index lists skip stem triangles with all three radii at or below
13 and 27 mm respectively. [The cull shader](../../shaders/veg_stem_lod.glsl) falls back
to a fuller list unless every omitted stem is already closed by the vertex shader.
The test uses the plant base, scale and internal render height. Leaf geometry and ray
tracing keep their existing rules. The colour pass reads local wind and trail fields once
per vertex for both motion samples. Gusts and leaf rotation still use each sample's time.

GPU timings on 2026-12-19, in milliseconds before → after. Each value is the median of
the last 12 reports from 1,330 frames in a stationary daylight view at 1920 × 1080
output, 960 × 540 internal, with grass distance set to 400 m. Both runs enabled
`VIBE_LOG_GRASS`, `VIBE_LOG_VEGLOD` and `VIBE_LOG_PRIMS`.

| Eye position (x, y, z) | Distant grass placement | Vegetation depth + colour | Whole GPU frame |
|---|---:|---:|---:|
| Forest (139.4, 38, −3.2) | 0.43 → 0.11 | 1.22 → 1.20 | 10.00 → 9.67 |
| River (948, 39.6, 492) | 0.51 → 0.15 | 0.46 → 0.44 | 9.145 → 8.835 |

Overlapping GPU work can shift time between passes. In the forest, the shrub estimate
before occlusion fell from 1.86 to 1.32 million triangles. Actual vegetation submissions
after occlusion stayed near 3.52 million. Most of the measured gain came from grass.
The `[veglod]` tests exercise cell selection, point order and the stem cutoff.

## Skidding through grass

The local and remote cars use the same slip calculation in `jeep_marks`. It combines
sideways motion at each steered wheel with the difference between rolling speed and
forward speed. `grass_trail.cpp` uses that value and the wheel contacts when it stamps
the path. A landing starts a new path. A stationary wheel adds no wear.

`soil_tracks.h` limits ordinary field ruts to 3.5 cm on dry ground. A fully sliding tyre
can shear the turf up to 9 cm beyond each edge and press down 6.5 cm in dry ground
or 8 cm in mud. The extra wear falls off on rocky slopes and wheels raised above the
soil. Paving, road decks and asphalt reject soil wear. Dirt roads keep their own caps.

The fine and distant tracks store the same wear. Above the wet field's normal rolling
limit, `track_soil_crush` exposes earth and drives the blue channel of the existing
vegetation trail. Grass, flowers and low shrubs fold around their roots. Grass shadows
use the same deformation. Returning to a rut restores the flattened strip from the
soil field even after the vehicle has left the local window. The stems recover as
the wear fades. The `[ruts]` tests exercise the limits and window changes.

## Grass detail at distance

The GPU places one mesh per clump. In `tuft_place.comp` each clump has a stable world-space
pick for changing meshes over 15–29 m and 36–60 m. Grass, wildflowers and heath share the
rule in [grass_lod.glsl](../../shaders/grass_lod.glsl). With the usual 75 m near range,
the far turf fades in from 58.5 m using the same smooth curve as the near turf fades out.

The turf makes its first change earlier, by what a blade measures on the screen (`turf_mesh_level`): at 1440 lines
over 7.5–14.5 m, where the fold of a blade is under a pixel, and up to the 15–29 m above on a finer screen or down a
sight (2027-01-02: 3.4 to 1.6 million triangles on a lawn, 0.93 to 0.71 ms, no difference in the picture).

- `scatter_plant_meshes.inl` keeps the rooted blades and wind pivots. Turf uses 32 folded
  blades, 32 curved ribbons and 16 tapered triangles, respectively. Long tufts have their
  own curved ribbons at both lower levels.
- `tuft_cd.glsl` preserves the footprint that compensates for thinning while limiting excess
  height in both geometry and shadow passes. `scatter.frag` softens the contrast between
  grass and soil beyond 10 m. Individual blade shadows fade over 10–18 m for sun and lamps.
- The `[veglod][grassfar]` tests exercise the mesh transitions, height and shared fade.
  At six fixed daytime views (1920×1080 output, 960×540 internal), the mean of the per-view
  medians of the final five GPU timing samples was 8.40 ms before and 8.42 ms after.
  The turf draw averaged 1.17 and 1.22 ms. These measurements cover the tested views only.

## Forest micromaps and motion

The default [Enhanced renderer](forest-micromaps.md#selecting-a-forest-renderer) shares this placement, culling and streaming path. It adds hardware leaf cutouts, distant ray silhouettes and motion detail selection.

## Forest mesh culling

The sphere test still handles most plants. When the sphere crosses a view plane,
[the culler](../../shaders/veg_cull.comp) can test [tighter bounds](../../shaders/veg_bounds.glsl)
around the wood, leaf pivots and roots. These bounds cover all four source meshes, both ends
of tube contraction, the wind displacement and the ground offset of the roots. Blade expansion
uses the same packed detail as the vertex shader. Planters, small plants within trampling
range, baked trees and transitions to a baked tree keep their existing tests.

A nearby tree can have its trunk in view with the entire upper crown above the screen.
[Vegetation setup](../../src/engine/vk_engine/nature/vegetation.cpp) builds an extra index list
over the original vertices. It keeps roots and every triangle that can cross 60% of tree height.
Only the most detailed draw can switch to this list, and only when a single view plane
excludes every omitted triangle, including moving leaves. Depth and colour share the decision.
The original ray geometry and shadow paths stay intact. The extra list costs four bytes per
retained index and eight bytes per eligible instance slot for visibility and fade. The draw
ranges are assigned again after zone edits, before the clustered rocks.

On 2026-12-21, four ground-level forest views at 1280 × 720 used 488 frames each. The figures
are medians of the last five samples per view from `VIBE_LOG_PRIMS=1` and the GPU timings.
The draw column sums `d_veg` and `w_veg`. The timing differences are small.

| Camera X, Z | Yaw, pitch | Vegetation triangles before → after | Draw time before → after | Culling time before → after |
|---|---|---|---|---|
| −120, −95 | 0, −0.05 | 3.647 M → 3.492 M | 1.20 → 1.18 ms | 0.28 → 0.27 ms |
| 139.4, −3.2 | 0, −0.05 | 3.196 M → 3.011 M | 1.35 → 1.31 ms | 0.30 → 0.30 ms |
| 139.4, −3.2 | 2.1, −0.04 | 2.970 M → 2.813 M | 1.33 → 1.29 ms | 0.27 → 0.25 ms |
| −120, −95 | −1.7, −0.015 | 3.345 M → 3.073 M | 1.11 → 1.05 ms | 0.26 → 0.25 ms |

## Detail inside forests

The [vegetation groups](../../src/engine/veg_groups.h) keep one CPU bit per outdoor tree slot.
[Forest cover](../../src/engine/forest_depth.h) collects tree IDs within 79 metres, reusing the list for
up to 24 metres of camera motion. Group edits invalidate it at both the old and new bounds.
For each frame, trees within 54 metres contribute to 16 world directions. The weights fall off above
the crowns, at the edge of the search and close to the camera. Open ground and zoomed views retain
the usual detail.

The [shared calculation](../../shaders/forest_depth.glsl) interpolates adjacent directions. Starting
56 metres beyond the tree's bounding radius, the projected radius used to choose mesh detail and the
transition to the baked tree shrinks by up to 39% at 142 metres. Actual dimensions, presence, distance
limits, occlusion tests and ray geometry are unchanged. Only trees with a baked image qualify.

Use `VIBE_VEG_NO_FOREST_LOD=1` for the reference run. `VIBE_LOG_VEGLOD=1` reports local density,
mean directional cover and CPU sampling time. Compare `c_veg` with `VIBE_LOG_PRIMS=1` and sum the
`d_veg` and `w_veg` GPU timestamps. The fallback without group data uses the original projection.

On 2026-12-18, two runs of the same executable on an RTX 4080 at 1280 × 720 used 470 frames per
view, ground height, yaw 0 and pitch −0.05. Medians of the last four samples in each view were as follows.

| Camera X, Z | Vegetation triangles before → after | Vegetation GPU time before → after |
|---|---|---|
| −120, −95 | 4.882 M → 4.513 M | 1.595 ms → 1.515 ms |
| 139.4, −3.2 | 3.971 M → 3.441 M | 1.510 ms → 1.385 ms |

The two control views at the forest edge and in open country reported zero cover. Their median
vegetation triangle counts stayed unchanged.

## Tree transitions and distant forests

[veg_cull.comp](../../shaders/veg_cull.comp) starts the mesh at the same projected size as before. If the triangle budget leaves very few branches, it keeps the baked tree underneath for up to another 52% of the crossover radius. The shader uses only current terrain for occlusion near the transition and closer. [veg_leaf.glsl](../../shaders/veg_leaf.glsl) compensates for the coverage lost when neighbouring baked views disagree. Both passes use the same cut.

The outer two streaming levels retain the first 11.5% and 9.5% of the ranked trees. The lightweight cells already carry the first 14%. Individual cards end at the configured distance, up to 3.8 km. A late lightweight cell cannot replace a complete cell during a terrain refresh. The unchanged leading trees retain their instance slots and the cell retains its distance hysteresis.

[forest_canopy.h](../../src/engine/forest_canopy.h) builds a repeating 352 m stand of mixed groves from overhead views of the local tree models, stored at the bottom right of the two existing atlases. The 32 texel border wraps through mip 5. [terrain_canopy.glsl](../../shaders/terrain_canopy.glsl) uses that stand for the missing cover in the terrain forest mask. On high settings the groups fade in from 980 m to 2.65 km and fade back to the average forest colour between 11 and 17.86 km. They follow the surface and have no separate geometry, collision or ray tracing instances. The range scales with the tree setting. The lowest setting retains the average colour alone.

To check the transition, use `VIBE_LOG_VEGLOD=1 VIBE_LOG_WVEG=1` with a held camera. Start at (1845,115,1150), yaw -1.57 and pitch -0.135, with `VIBE_TEST_FLIGHT=115,92,490,0,0.82,460`. Ignore the initial cell load when counting changes. For the distant forest use (2700,2300,1600), yaw -1.69 and pitch -0.74, with `VIBE_TEST_FLIGHT=2300,2300,450`. Run the `veglod` tests after changing the thresholds or atlas layout.

- 2026-12-16 — Spruce and pine shoots inherit the earliest detail threshold
  needed by their needles in `eztree.cpp`. The current and previous wind poses
  share the spray pivot. The motion blur pass reads material 2 from G-buffer 0
  to limit foliage streaks to three pixels. Check `test_tree_roots.cpp` for
  crown coverage at each mesh level.
- 2026-12-16 — Castle paving uses a shorter polyline than the carved road.
  `Road::touches_paving` checks the rendered chords as well as the existing
  terrain checks for rock placement. The near terrain pass classifies paving
  out to the full 20 m loose-stone limit.

- 2026-12-16 — Yellow meadow patches follow the ridge from (1646, 1742) toward Shoreside.
  `shaders/shoreside_meadow.glsl` shares a rotated footprint with the CPU dispatch in
  `plant_gpu.cpp`. The placement pass and distant ground sample the same three scales
  of noise. Existing grass eligibility and hard-ground cuts still apply. The
  `[veglod]` tests sample five sections for both dense stands and green breaks.
  Since 2026-12-30 the flowers keep off kept (mown) ground as the tall grass does (`tuft_place.comp`, the field's
  share times 1 - `kept`; the far ground's yellow in `terrain_rm_main_light.glsl` by `g_rm_tidy`): they stood
  against the kerb and the fence of the police station.
- 2026-12-30 — **The bare ring round a tree's foot comes with the tree.** Beyond the home tile the rings are cut into the
  near ground's bake (`veg_stream.cpp wv_nf_poll`), from the trees made so far. After a jump, and at the start of a game out
  there, the bake was asked for before the trees were in: they stood in tall grass until the window moved, 64 m on, and then
  the rings came in view. `feet_came` marks a cell of trees that lands within 300 m of the eye with other trees than before;
  0.4 s after the last of them the ground is baked once more. Nothing of it is worked out anew (6 - 11 ms on a background
  thread); `VIBE_LOG_NF=1` shows both (52 000 square metres without grass, then 216 000).

## Water after the reference game: wind, swell, surf, caustics, the river's current (2026-11-26)

Written from the survey of the reference game's water shaders (notes outside the repo, `dev/cd-shaders/survey/WATER_SKY.md`); its formulas and constants, our code.

- **Wind on the water** (`environment.cpp` `water_wind_now`, `EnvState::water_wind` / `water_drift`; scene block `water_wind`, `water_swell` - appended at the end): speed from the weather's wind amount (clear 2.8 m/s, cloudy 6, rain 11, storm 28; 7 without the weather), direction the clouds' drift (1, 0.35) veering slowly. `water_swell.yz` is the direction summed over time: every drifting water pattern moves by it (direction x clock swung the patterns round when the wind veered). It scales the lakes' ripples (`wt_lake`, little fetch: calm in still air), the sea's wind waves (`wt_chop`, 1 at 8 m/s), whitecaps (sea from ~3 m/s, lakes from ~7), the reflection's blur, the caustics' contrast. `VIBE_TEST_WATER_WIND=<m/s>[,<deg>]` (not `VIBE_TEST_WIND`: that is the wind field's vortex).
- **Swell with real height** (`terrain_rm_water.glsl` `wt_swell`; the hit: `terrain_raymarch.frag` just before the water part of main()): the reference's five analytic waves (400 / 180 / 150 / 130 / 120 m, 13 / 8 / 7 / 2.5 / 2 m, crest `1.3 exp(sin p - 1) - 0.3`, phase pushed by a slow noise) x `pow(saturate(wind / 30), 2.2)`; their mean is taken off so the sea's mean level stays the water level. The ray is followed from the crests' tops to the troughs' bottom: 6 steps (denser near the eye) for the first crossing - a near crest hides what is behind it - and 4 of regula falsi. Only on the open sea (`wt_sea_k`: beyond home's lakes, not land-locked); toward the coast it fades by the depth under the level (`wt_swell_shore`), always faster than the water gets shallow - a trough never reaches the bed, a crest never floods the beach. The mesh terrain's water plane (`VIBE_WATER`) stays flat: there the swell is in the normal only. Horizontal (choppy) displacement is not done.
- **CPU twin** (`water_fx.cpp` `water_swell_height`, `water_surface_y`; same constants and clock - keep in step): swimming / wading (`game_loop.cpp`), the underwater view's depth (`frame.cpp`, compose), rain sound under water (`environment.cpp`), a splash's height and droplets meeting the water (`water_fx.cpp`), and the water shader's "camera under water" (`water_swell.x`). Not connected: bullets hitting the water (`combat.cpp`), anything floating (there is nothing floating yet).
- **Surf** (`terrain_rm_main_water.glsl`): four fronts on the reference's 20 s cycle, ridge `exp(-40 d)(1 - exp(-80 d))` 0.4 m in the normal (slope along the depth's gradient, from screen derivatives), a noise mask along the coast, foam left behind, laced like the shore foam. The reference reads a distance-to-coast field; here the depth stands in (`s = depth / 2 m`: waves break by depth). Further out in a stronger wind. On a steep coast the band is narrow.
- **Surf with real height, breaking, swash and backwash (2026-11-27, the owner's "waves hitting the shore - not the same")** - `shaders/water_surf.glsl su_at` (one function for every user; CPU twin `water_fx.cpp surf_eta`, height only, for the swimmer / wader via `water_surface_y`). Kept from the reference (survey `dev/cd-shaders/survey/SURF.md`): the 20 s cycle, four fronts staggered by 5 s and chosen per place by a 44 m noise drifting with the wind (now tapering over ~10 m into the next, not cut), the coast distance as the fronts' road (`D = -z0 / slope`). Since the second round (the coordinator's "a player sees almost nothing") all four fronts run at every place, 5 s apart, the noise only choosing which is the big one (the others at 0.6): two or three crests in the surf zone at once. Ours, because the reference does these with its shallow-water solver (which Vibe does not run on the sea): a front runs in from the surf zone's edge (`20 + 2 W` m) in 11 s along `D_f = R (1 - u)^2` (slowing as `sqrt(g h)`), rises by Green's law and its face steepens, breaks where the depth is under 1.28 x its height (H0 = 0.013 W^2, 0.35 - 1.8 m: 0.8 m in clear weather's sea breeze; each wave of a set 0.75 - 1.25 x) and runs on as a bore (a step of white water, `h (0.55 + 0.23 h / hb)` high, foam left behind over ~6 m); then 8 s of swash: a sheet up the sand to 1.1 x the wave's height (~3 - 5 m on the test beach) (no further than `6 + 10 H` m on a flat beach), up fast and slowing, back down faster (30 / 70 %), a few cm thick, thinning as it drains, foamy at its edge. **The surface moves**: the sea's grid adds the height (`water_grid.vert`), the hit's search adds it with the bed along the ray from its slope (`terrain_raymarch.frag`, `WT_SU_H`), and the sheet over sand above the sea's level is found by walking back from the ground's hit to where the ray crosses the sheet (`wt_swash_hit`; the record's w carries the coast distance, the water pass then takes the hit's y as the surface: the depth is the sheet's thickness). Shading (`terrain_rm_main_water.glsl`): the slope from three evaluations into the normal, the white water solid (broken into clots by two coarse noises, 0.4 - 1.2 m, so it stays white at 50 m; the fine lace only for the thin trailing foam), not scaled down by `water_foam_strength` and not faded by the 8 cm soft edge (1.5 cm for surf foam: the swash's roll rides a sheet of a few cm); a rising crest's back and top lighter and greener, its steep face before the break darker; at the sea it replaces the analytic lapping lines. Wet sand (`shore_wet.glsl sw_terrain_band`): soaked up to this swash's high-water mark (dark and glossy behind the backwash, drying as the next front comes in), never below a dry line at 0.4 H0; the foam line rides the sheet's edge, a little foam left at the mark. Spray off the breakers (`water_spray.cpp`, sea wind over 6 m/s, full at 10): 96 places a tick within 60 m tried with the CPU twin's breaking value, droplets up and toward the beach, a mist blown down the wind. Switches: `VIBE_NO_SURF=1` (water_wet bit 16384: the previous surf and swash), `VIBE_DEBUG_SURF=1` (bit 32768: the surf painted - red height, 1 = 0.5 m; green white water; blue the sheet over sand). Test beach: the north bank of the river's mouth, `1722 22.8 552` (slope ~0.2 - 0.25 at the waterline; most of the coast east of the highway is 0.35 - 0.5), `VIBE_TEST_ANIM_TIME=<s>` holds the clock for motion pairs. Cost (one run, not compared with the surf off): `terrain_hit` 0.17 ms, `w_terrain_raymarch` (the water pass) 0.21 ms on that beach. Not done: overturning lips (a height field), spray off the break, the swash's own refraction of the sand, troughs below the level, meshes and rocks at the sea (they keep the plain band), the patch terrain's mesh water (`VIBE_WATER`), any sea coast outside the home chart not checked.
- **Caustics on the bed** (`wt_caustic`, the pattern of `compose.frag` `uw_caustic`): on the bed seen through clear water, offset along the sun, strongest just under the surface, gone by ~15 m, weaker in a wind, off where the lines would be under a pixel, and in shade (sun shadow and cloud shadow).
- **The river's current** (`wt_river`: `wm_river`'s polyline, the nearest reaches weighted, taken back through the river's bend - the wander turns the channel up to 45 degrees off its polyline): the ripple pattern is carried along the channel in two phases on a 4 s cycle, faster where it is deep, slow in the pool under the stone bridge, pushed a little by the wind; foam streaks drawn out along the flow. No foam behind bridge piers.
- **Soft edge**: over the last 4 cm (lakes, river) / 8 cm (sea) of depth the water's normal goes flat, its reflection and glints fade and the bed's own colour takes over; on the land's side a wet, darker band a few centimetres up (30 cm by the sea; `terrain_rm_main_light.glsl`).
- **Cloud shadow on the water**: `cloud_shadow(wpos)` in the water's sun term (glints, the bed's light, the shade tint).
- **The sun's glint** (`terrain_rm_main_water.glsl` `spec`): a normalised microfacet lobe with Fresnel at the half vector, its width from the wind (Cox-Munk slope variance 0.003 + 0.00512 W). It was pow(N.H, 64) x 0.8 of the sun with no Fresnel: on calm water every sunlit pixel near the sun's mirror direction went white - the white wedge under the stone bridge (afternoon, looking toward the sun) was sunlight through an arch painted as one flat glare.
- **Measured** (1280 x 720 test window, render scale 0.5, the sea view `1700 40 616`): `w_terrain_raymarch` 0.57 ms at 22 m/s, 0.55 at 1 m/s (the search runs in both; no figure from before the change).
- **Not checked**: the mesh-terrain water plane (`VIBE_WATER`) and the lite build in a picture; swimming on the swell; the twin against the shader side by side; caustics clearly in a picture (the views tried had dark beds); a coast outside the home chart (the twin's sea gate is the home chart's).

## The stream, running water, rocks in the water (2026-11-26, later)

- **Water above the sea** (`engine/water_course.h/.cpp`, GPU twin `shaders/water_course.glsl`): a COURSE is a polyline with a water-surface height per point; along a segment the surface is level and steps down at its lower end when it drops more than 0.35 m (a small fall with a pool above it), else it runs evenly. Its channel (bed `depth` under the surface, banks 0.9 then 1.5 a metre, a 3 m smooth minimum with the land) is carved into the ground formula on both sides: `terrain.cpp` (`world_ground_height_impl`, `rm_terrain`) and `terrain_rm_noise_road.glsl` `rm_world_h` (`wc_stream_carve`), and into a loaded sculpt (`world.cpp`, as the river is). The points go to the shaders through the scene block (`stream_info`, `stream_box[8]`, `stream_pts[64]`) and into the baked ground texture's signature (`terrain_bake.cpp`).
- **The stream**: from where the owner stood on the hillside east of the castle (540, 148; 93 m) down a side valley, through a saddle (cut a few metres into it) and the steep last slope into the river at (846, 454) - 60 points, 467 m, 25 steps (up to 6.4 m). Laid along the lowest ground of a height plan (`VIBE_DUMP_MAP`), with a slow 5 m wander for its bends; the surface is the lowest ground across its banks less 0.75 m, falling, ending at the river's level (no step at the confluence). No road crosses it (the castle lane runs on the river's far bank there). `VIBE_LOG_STREAM=1` prints its points against the ground. (2026-11-27: it now rises at (676, 86), ~106 m, and comes down the valley south through (581, 153) to the old course - see "No wall where the stream's carve ends" below.)
- **The water hit** (`terrain_raymarch.frag`): the march finds the stream's bed; when the bed lies under the stream's surface, the ray is followed back to where it crossed the surface (bisection) and the water is drawn there (`wt_stream_y`; `terrain_rm_main_water.glsl` takes its surface as `water_y`). The mesh terrain's water plane (`VIBE_WATER`) does not draw the stream.
- **CPU**: `water_surface_y` (the sea's level and swell, or the stream's surface where higher), `water_at` (ground under either), `water_river_flow` (the stream's current: the reference game's `S = 0.75 + 3 |tangent . down|` m/s, up to 4.5; else the river's), all in `water_fx.cpp`. Nothing grows in it: `ScatterParams::blocked` (plants, rocks, tufts' rules), the lawn's mask (`terrain_textures.cpp`), trees (`world_props.cpp` `excluded`).
- **Running water in the shader** (`terrain_rm_main_water.glsl` river block): two phases on a 4 s cycle (sampled where the water came from: here minus flow x time - it was plus, the pattern ran upstream); near layers within 20 m at 1.4 and 1.05 /m, carried at 0.89 and 1.19 of the current; the reference's B term (fast and narrow water: whiter foam, milky albedo `x (1 + 4.5 B)`, thicker murk); murk and tint along the course (`wt_river_murk`: clear at the spring, green in the stone-bridge pool, silty at the mouth; `wt_river` now gives the metres down the course); the stream's steps as white strands running down their face; opaque white water (`froth`) for steps, fast reaches and obstacles.
- **Rocks in the water** (`rock_formations.cpp` `place_water_rocks`, why 8; pieces `pile` / `outcrop` scaled to stand 0.2 - 1.2 m out of the water): below every step of the stream and in some runs, and every ~50 m a chance of one or two near a bank of the river (not in the middle, not within 45 m of the stone bridge or 35 m of a highway bridge, not on home's lake). Wet and dark under the waterline, moss on top just above it (`cube_main_surfaces.glsl`, all rock formations; the stream's surface from `water_course.glsl`). `VIBE_NO_WATER_ROCKS=1`.
- **Obstacles** (`water_fx.cpp` `river_pier_add` / `river_piers_fill`: the piers of the bridges standing in the river - `bridges.cpp`, the stone bridge's two - `world.cpp` - and the rocks; the 24 nearest the eye go to `scene.river_piers`, `water_swell.w` = how many). Shader `wt_obstacles`: potential flow round a cylinder (the pattern is carried round it), a white pillow on the upstream face, a V wake, a foam trail, and a vortex street (eddies shed left and right every `D / (0.21 U)` s, carried at 0.8 U, growing and fading; they turn the normal and draw foam spirals). CPU `obstacle_bend`: the same potential flow for whatever the current carries.
- **The current carries things** (`game_loop.cpp`): a swimmer at 0.9 x the current, a wader by how deep he stands; splash rings and splashes drift with it (`tick_water_fx`; the reference's ripples do not).
- **Sound** (`water_fx.cpp` `tick_river_sound`; `engine/river_synth.h` makes `assets/sounds/river_loop.wav`, 16 s, the first time; `ClipID::River`): one spatialiser source on whichever course is the louder - at its point nearest the listener - louder where fast and much louder within 25 m of the stream's steps. `VIBE_LOG_RIVER=1`.
  - *2026-12-22, the owner: "weird bleeps"*: the babble was 42 bubbles a second, each a rising tone up to 0.12 s long. Now some 700 a second that ring for one to two periods, over three bands of noise that swell on their own; the loop is 16 s. `tests/test_river_sound.cpp` counts notes that stand out.
- **Water lilies part** round a player wading or swimming through them (`scatter.vert`: the reference game's swamp rule, radius by the body's depth, cubic fall-off).
- **The sun's glint**: see the water section above.
- **Not done**: the castle's lake raised and the river falling to the sea (measured: the castle's island and courtyard stand 0 - 1.8 m over today's water, the meadows west and south of the lake, the castle road's start and the chapel's pad 21 - 25 m, i.e. 0 - 4 m above it - the lake cannot rise without flooding them; raising the castle and all that stands round it was left for a round of its own; the river stays level); river plants along the stream's banks; spray at the foot of a step; a ripple field that drifts (the drifting rings cover it); the stream from the mesh terrain's water plane; a wet band above the stream's line.
- **A mountain stream, not a spillway** (2026-11-26, second round): the profile is runs falling up to 6 % plus STEPS where the ground needs them - mostly 0.3 - 1.5 m, one in eight 2 - 3 m, never more than 3 m at once (a steeper slope gets more of them), a step taken bigger than needed leaving a pool behind it; a point ending a step has a negative half width (`water_course.h`). The width wanders 0.75 - 1.25 x, wider in the pool above a step, narrower in the chute below; the banks wander in and out (each side its own way, `n1`), rise gently (0.55 then 1.0 a metre, a 4 m rounding) and the bed shallows toward them. A step's lip is not straight: it lies up to 0.9 m further up or down from place to place across the stream (CPU and GPU, the same integer-hash noise `n1` / `wc_n1`). The water pours over in tongues (white where a tongue falls, clear water between), and the pool at a step's foot boils white with foam drifting out (`WcAt.foot`).
- **Boulders in the water** (`scatter.cpp`, after the scattered stones: the same rounded stone, 0.5 - 2.5 m, part under water): 3 - 5 across each step's lip with gaps for the tongues, 2 - 3 larger round each foot, some down the runs, and lines of 3 - 6 in the river's bank shallows every ~45 m (0.2 - 1.6 m of water; not in the stone bridge's pool). Each is an obstacle for the current (`river_pier_add`). Colliders for those of r >= 0.4 since the water review below. (The kit's flat pieces, `rock_formations.cpp` why 8, mostly fail the out-of-the-water rule and add a few.)
- **The water's light after the reference game's full specification** (survey WATER_FULL.md; `terrain_rm_main_water.glsl`, the raymarched water - the mesh terrain's water plane `VIBE_WATER` keeps the old model): the colour is in-scatter with GREY extinction - `S = sigma a [phase Lsun (1 - e^{-k d})/k + 0.2572 Ein (1 - e^{-2 sigma d})/(2 sigma)]`, two-sided Cornette-Shanks g = 0.25, `k = sigma (1.5 + 0.5 c)`, d = the path to the bed along the refracted ray; albedo = the water colour setting x 2.5 (or the river's murk, milkier where fast), sigma 0.5 /m (or the murk); the bed fades with grey `exp(-sigma d)` and is ADDED, as are the reflection x F and the glint - no `(1 - F)`. Fresnel Schlick F0 0.04 with no cap; the reflection a mirror (no widening with distance or wind); the glint a GGX with alpha^2 = 1.6e-7 widened only by the normal's spread between pixels (+ a little of the wind's unresolved slope); foam is an albedo lit by sun and sky. At night the scene's light IS the moon (environment.cpp), so the glint and the in-scatter take it, by its phase. Kept as ours where the reference has nothing or less: the Snell window and total reflection from below, caustics on the bed, the wet band above the waterline, the cloud shadow (it has it too), rain rings.
- **Not done in this round**: raising the castle's lake (see the report: the lake is the sea's global water plane; a raised lake needs a water body of its own, and the castle, its plateau, the saved sculpt, the lane's baked field and everything placed at the water level would have to follow one offset); the GI cache as the water's near ambient (the sky colour stands in); the froxel segment inside the water; the refraction as a screen offset (ours shades the bed itself); colliders for the boulders; spray at the falls.
- **Steep water is a sheet, not a staircase** (third round): where the ground falls more than ~8 % the stream's surface FOLLOWS ITS BED (the lowest ground across its banks less 0.12 m) as one sloped sheet 0.22 m deep (`depth_pt` / `wc_depth_pt`, from the points' own slopes, the same on both sides), running at the reference's `0.75 + 3 |slope|` m/s, white in proportion to slope and speed, with standing waves (short crests across the flow, fixed in the ground) and more boulders. Level pools and small steps (0.3 - 1 m) only on gentle ground; at most two real falls (to 3 m) at a natural ledge. The course follows the hollow of the ground (the lowest place within 14 m either side of the guide line, held to the last choice and pulled toward a gentle S that grows on steep ground). The water's footprint is the channel plus 1.2 x its half width + 1.5 m; the lowest ground is sought 9 m out to either side, so a pool does not stand above a hollow beside it. Running water ripples from its own flow (not damped by a calm wind); the stream's water is a little milky (0.8 /m) so it reads as water over a mossy bed; the lake's lapping shore lace is not used on it.

## The water reviewed (2026-11-26, late)

What was wrong and what it is now (files: `engine/water_course.*`, `shaders/water_course.glsl`, `terrain_raymarch.frag` (the stream's hit), `terrain_rm_main_water.glsl`, `terrain_rm_water.glsl` (`wt_obstacles`, `wt_river`), `vk_engine/water/water_fx.cpp`, `combat.cpp`, `game_loop.cpp`, `scatter.cpp`, `props.cpp`, `terrain.cpp` (`world_continent_at`, `world_home_distance`)).

- **The stream's banks hold its water** (`wc::carve` / `wc_stream_carve`). The bank met the land in a smooth minimum 4 m wide, which digs up to 1 m below BOTH the bank and the land - under the stream's surface (a sheet is 0.22 m deep). The water then reached out to its fixed footprint and stopped there in a straight cut: a slab floating over its banks (the rapid's near view, the boulders from the bank). Now the rounding is never deeper than half the height of the meeting point above the water (`kr = clamp(2 (min(cap, h) - surf), 0, 4)`): where bank and land stand above the surface, so does the ground. The water's reach is `wc::wet_reach` / `wc_wet_reach` (the bank's foot + the bank up to the surface + 0.35 m) on both sides; within it the ground decides. `VIBE_LOG_STREAM=1` also counts the places at the reach where the ground is under the surface (14 of 538 after the change, all at the confluence's last metres, where the river's water goes on). Unit test: `tests/test_water_course.cpp`.
- **No wall where the stream's carve ends** (2026-11-27, the owner's "clear cut in the mountain" at (517, 135)): the carve's valley side rose ~1 m a metre to ~37 m over the water at its 40 m reach (`kBoxPad`) and stopped there - higher land was cut down and stood up again sheer along a curve 40 m from the course (a 20 m step logged by `VIBE_LOG_CUT`: 141.0 -> 116.1 m between (516, 112) and (516, 116)). It was that high because the course's extension went WEST from (590, 134) up over a spur to the old spring (540, 148): the water only falls, so it ran level at the hollow's 79.6 m through ground up to 98 m. Now (a) the course follows the hollow's own valley south ((594, 136) .. (588, 214) into the old course at (586, 238); its water is within 0.6 m of the lowest ground all the way down to there), and (b) the carve (`wc::carve` / `wc_stream_carve`, CPU and shader the same) climbs ever faster from 24 m out (`rim_rise`) and fades to the land over its last 6 m (`reach_fade`): continuous at the reach whatever the land is (unit test "the carve runs out into the land"). Hooks: `VIBE_LOG_CUT=x0,z0,x1,z1[,grid step]` (with `VIBE_TEST_HOLD`: the ground along a line every 2 m before and after the stream's carve, the stream's distance and surface; with a step, the pre-stream grid too), `VIBE_SCAN_CUTS=1` (steps over 5 m between 2 m samples on the home tile / 8 m between 4 m samples out to 3 km, per 50 m square, with the stream / river distance; ~9 s). Left as they are: the river valley's shoulder 77 - 87 m from its channel where the land behind is high (`wm_river`'s rim climbs to ~80 degrees there - continuous, a gorge side - e.g. (648, 664), (680, 644), (500, 538)), and 8 - 15 m steps per 4 m in the far formula (ranges: (1612, 364), (-1108, -188), (-1272, 316)).
- **The stream at the confluence**: its last metres run above the river's level over a bed already under it; the ray met the river's plane first and the stream ended in a cut. The stream's hit is now also tried from the plane's hit (`terrain_raymarch.frag`, `t_wend`); and from below a fall's face (the eye need not be above the surface at the bed's point). The CPU's current there is the river's wherever the stream's surface is not above the river's level (`water_river_flow`), as drawn.
- **Why the stream read pale**: (1) the white water round the boulders - each stone's trail ran 6 - 30 m and its V arms as far, so the 24 nearest covered the whole stream in opaque froth (seen with `VIBE_RM_SKIP=8388608`: g = white water ~1 everywhere); now a trail lasts a few of the stone's widths and the V arms are white only in fast water (> 1.2 m/s; they were also the thin white arcs on the river); (2) the sky reflection had two added sun lobes (0.6 sun at cos^64, 0.3 sun at cos^4 - a 60-degree sheet of sunlight) that lit every facet facing the sun's side - gone from the raymarched water (the physical sky has the aureole, the glint is the sun); (3) a facet tilted away from the eye mirrored a ray that goes down, lifted to the horizon's haze - now it shows the water further on (`wt_rdown`); (4) the bed was dry: a submerged bed is now wet (0.55 x, a little more saturated) and the sun reaches it through the water (grey extinction along the refracted sun path). The stream also has wavelets of 15 - 35 cm on their own 1.2 s cycle (their unresolved part widens the glint), and its reflection rays look for the banks down to the horizon.
- **The stream's fast-water foam** (the B term) comes in patches where the streaks gather (`smoothstep(0.58, 0.85, T)`), not as the thin even veil `T^3 B` laid over every sheet (`VIBE_RM_SKIP=25165824` shows the white by its source: r that foam, g a sheet's rough water, b the streaks).
- **The river's foam streaks** are broken into patches along their length and softer (unbroken, a 2 m wide streak seen at a grazing angle was a white line a pixel tall and tens of metres long).
- **The river has no lapping lines**: a lake's lapping lines follow the depth contours, and on the river's gently shelving banks they ran far out as long thin white arcs; the river keeps the edge line only.
- **`VIBE_TEST_ANIM_TIME` also holds the water's wind drift** (`environment.cpp`), so two test frames differ only by the clock.
- **The mirror** (what water reflects, raymarched water): a ray march over the home tile's heights (`raymarchReflectHM`; the ground there is shaded with the woods' canopy colour where the tree rule puts woods - the far trees are not in the ray-tracing scene, and a wooded far shore mirrored as bright bare meadow), then a ray query against the TLAS (castle, near trees, bridges, cars; mask 0x02) when `water_tlas_reflections` is on, else the sky. Over the stream the march looks for the banks down to the horizon. The water's own light (in-scatter + bed) now passes the surface with (1 - F): looking along the castle lake F is 0.5 - 0.8, and the lake's bright green lay over the mirror at full strength - no mirror at all. `VIBE_RM_SKIP=33554432` shows what the water mirrors (before the Fresnel). Not done: a screen-space march (it needs last frame's lit picture in the scene set).
- **Lilies part round the player's body** (`scene.water_body`, filled in `descriptors.cpp`), not round the camera (third person, a car).
- **Under the stream's surface** the surface is drawn from below (`terrain_raymarch.frag`: the ray's crossing found back from its end before the sky's pixels are let go; the shading's Snell window via `cam_under`).
- **Closing the game** is watched (`vk_engine.cpp` run(): `g_exit_stage`, a watchdog thread): more than 45 s in one step (other than waiting for the terrain's background shader compiles, which is the warm-up after a shader change, followed by saving the pipeline cache) is logged with the step and the process ends. The "hang after a screenshot" of test copies was that compile wait (log: `[exit] waiting for the terrain shader's compile...`).
- **The running water's patterns are laid in the course's own frame** (`wt_river`'s `frame`: metres down the river and across it, blended from the nearest reaches; the stream: segment x 8 m and its `lat`), plus the drift along and across the flow. They were laid by projecting the absolute position on the flow's direction (`dot(wpos, dir)`): with a lever of a kilometre, the direction's slow turn (the channel's bend, about 0.06 rad a metre at the confluence) moved the pattern by tens of metres a metre - the streaks fell apart into thin white lines a few pixels apart across the river by the confluence, and on the stream the pattern jumped at every point of the course.
- **Rain rings** on the water: two to three crests, slope up to 0.8 (one crest at 0.3 did not read against the mirror in heavy rain).
- **The moon** at night: shown, and lighting and glinting on the sea, only with the setting `moon_brightness` above 0 (the local `vibe_settings.cfg` had 0 - the moon then is "not in the sky" by rule, not by a fault).
- **The stream's sound by its falls**: a step counts by its height (half the drop), and the course is searched 40 m up and down (`tick_river_sound`): a step's face is a metre or two long and the old samples, 10 m apart within 20 m, stepped over it (by the highest fall the level was the quiet run's 0.45; now 0.83, measured at (777, 365)).
- **Eddies** no longer swirl the carried pattern (their spin over the 4 s cycle wound rings of fine stripes round every stone); they show through the slope and the foam spiral.
- **Winter**: the stream does not freeze (shader: no ice on it; `game_loop.cpp`: one wades in it).
- **Boulders are solid**: `water_boulder_add` (from `scatter.cpp`), boxes 0.7 r either way up to 0.6 r above the ground for r >= 0.4, taken in by `props.cpp` within 6 m of the player. The current moves a swimmer or wader through `collision::slide_move` (it pushed him into rocks before).
- **Bullets meet the drawn surface** (`combat.cpp`): the stream's and the swell's (`water_surface_y` at both ends of a step), not the flat sea level.
- **Any chart**: the swell's open-sea weight is chart-aware (`world_home_distance`, `world_continent_at` - the shader's `rm_home_dist` / `rm_continent`); it was 1 everywhere off home's chart. `wt_river` / `river_at`: no NaN where the bend's Jacobian is singular.
- **The CPU's current for the stream** takes the shader's slope (a step's own on its face, the runs' smoothed across the points: `wc::flow_speed`).
- **What the water asks of the land** (2027-01-01; why: performance.md "The river for half"): the ground that is mirrored and the bed under the water take their colour and their normal from the baked ground (`terrain_rm_bake.glsl rm_bake_plain`: two levels by the light's way, no wear, no blades: it is seen through or in moving water), not from the land's own formula. The bed's height is the stored land height put right by the drawn ground's depth along the ray (`terrain_rm_water.glsl wt_bed_stored`), so the water's edge is the edge one sees; only in the surf the formula is still asked, where the waves are shaped by it. All the water's own patterns read their noise from a picture of 512 x 512 cells (`engine/noise_table.h`, `shaders/noise_table.glsl`, scene binding 93: the same numbers as the formula; not for anything the processor works out too). **The views of the water's terms** need `#define VIBE_WATER_VIEWS` at the top of `terrain_rm_main_water.glsl` (with `VIBE_HOT=1`: uncomment it, save, look).
- **The open sea past the stored heights** (2027-01-02; `terrain_rm_water.glsl wt_bed_open`): the stored heights end 8 km from the eye. From 9 km up the sea beyond them was taken for 20 m deep, or for the patches' coarse outer tiles, and its bed lay bare in a grey square with straight edges. Past 7.5 km the sea's bed is now the height formula's own line (shallows, a shelf, the deep) by how far out to sea a place is, a picture that reaches 82 km. Rivers and lakes out there are as they were.
- **Hooks**: `VIBE_LOG_WATER=1` (`water_fx.cpp`): once a second the CPU's water where the player stands, and the CPU's depth of the four centre taps the autofocus reads; compare with `focus` of `VIBE_LOG_EXPOSURE=1` (now printed to the millimetre). `VIBE_RM_SKIP=8388608`: the running water's white (r rocks, g all white, b the fast-water term); `16777216`: the carried ripple pattern alone.
- **Measured**: CPU vs drawn surface, stream seen from above (782, 395): CPU depth 6.509 m, GPU 6.509 m. The sea at (2200, 616) looking 29 degrees down, clock held: with a 20 m/s swell CPU 18.25 / GPU 18.33 m, flat calm CPU 19.15 / GPU 19.21 - 23 m: the same 7 - 8 cm along the view (4 cm in height) with and without the swell, so the swell's twins agree to about 1 cm; the common offset on flat water is the probe's resolution: the autofocus reads the depth at render scale 0.5 (360 rows over 80 degrees), and at 18 m looking 29 degrees down one row is 0.13 m along the view - the 0.08 m is part of a row (seen from straight above, where a row changes the depth by nothing, the two agreed to the millimetre). River pattern at (646, 557), two frames 0.5 s apart (clock held, `VIBE_TEST_ANIM_TIME`): moved 32 / -9 px = 0.66 / -0.18 m against the CPU's current x 0.5 s = 0.67 / -0.25 m. Terrain pass at the stream's rapid view 1.96 ms, lake view 1.53 ms, open sea 0.57 ms (1280 x 720, render scale 0.5; the stream's carve is a box test per height evaluation away from it - not measured on its own).

## The water after the reference game, second round: one set of wave functions (2026-11-26, evening)

Every body of water - the open sea, the lakes, the river, the stream - takes its fine waves, its ripples and its distance to the shore from ONE set of functions, `shaders/water_waves.glsl` (`ww_*`), scaled by fetch, depth and flow. Their data come from `vk_engine/water/water_sim.cpp` (state private to that file; compute passes in `shaders/water_sim.comp`, run in `frame.cpp` after the wind field, gpu mark `water_sim`); scene bindings 51 - 53; scene block `water_fft`, `water_fft_L`, `water_rip`, `water_flags` (filled by `water_sim_fill`).

- **FFT cascades** (`VIBE_NO_FFT=1`: the old analytic sea): four 64 x 64 cascades of 41, 13.7, 4.4 and 1.37 m, each holding its own band of wave numbers (one spectrum from 41 m to 4 cm). A Phillips spectrum (wind length U^2 / g - the reference's ln(wind + 10)^2 / 9.8 put all the wind sea under 10 m; against-the-wind waves x 0.25, deep-water dispersion, choppy x 2), built every frame: spectrum -> inverse FFT along x -> along z (radix 2 Stockham in shared memory) -> displacement (52) -> slope, fold and height with 7 mips (51; anisotropic, repeat). The reference's per-cascade amplitudes are runtime values: here the long cascades (41, 13.7 m) and the short ones (4.4, 1.37 m) get one gain each, solved so that the wind sea carries what the swell leaves of a fully developed sea's height (Pierson-Moskowitz Hs = 0.21 U^2 / g; the swell 90 % of it, the cascades sqrt(1 - 0.81) = 44 %) and its slope variance is 80 % of Cox-Munk's (0.003 + 0.00512 W; the rest is the glint's width). Sampled with the pixel's footprint (`wt_gx`, `wt_gy` in `terrain_rm_main_water.glsl`): the mips are the distance filter. The sea takes all four (they replace `sea_map` and the seven trains; the far gusts and slicks still scale them); a lake the short ones its fetch allows (`ww_fetch_w(300)`), only with wind (the castle lake stays a mirror in still air); running water the short ones (fetch 25 m) laid in the course's frame and carried in its two phases, so they run down the current (`ww_fft_slope_flow`). On the open sea the displacement's height also moves the surface (`terrain_raymarch.frag` sea hit, `WT_SEA_H`).
- **Sea from the air.** The 2026-12-07 blend of two rotated copies still showed repetition as fine ripples faded. See [Distant sea waves](#distant-sea-waves) for the current method and checks.
- **CPU twin**: the displacement is copied back every frame (three host slots; the one two frames old is read) and `water_fft_height()` samples it as the shader does; `water_swell_height` (water_fx.cpp) adds it with the same shore factors. So the twin is the GPU's own data, 2 frames old. Bound for the hit search: 4 standard deviations (`water_fft.z`).
- **Whitecaps from folding**: `saturate(fold)^4 x foam texture` (the reference's two taps at 0.06 / 0.102 /m drifting with the wind + a finer lace) on the sea; far out, where the mips average the fold away, Monahan's whitecap coverage (3.84e-6 U^3.41) laid in as patches of the same texture. Foam is lit by sun and sky (`wt_white`), no longer multiplied by the shadow a second time. Ripple foam where the ripple field is steep. Not done: the foam lift of 0.24 m.
- **Refraction** (`VIBE_NO_WATER_REFRACT=1`: the earlier offset): only the detail slopes bend the view into the water - the tilt against the swell's macro normal, clamped +-0.2 each way, faded over the last 20 cm - with Snell (1.33) at that normal; where the bent ray ends on ground above the water, the unbent bed (the reference's depth test). The bed is shaded where that ray meets it, and the in-scatter / bed fade use that path. Replaces the "bed wavers" offset (straight below, 0.6 x the whole normal's tilt x depth, swell included, no clamp).
- **Sky ambient near to far** (`VIBE_NO_WATER_SKY_AMB=1`): the reference blends its GI cache (< 64 m) into its sky SH (> 192 m). No sky probe / SH exists in Vibe (the deferred pass's sky ambient is `scene.sky_color`, already greyed by overcast in `environment.cpp`); near = that, far = the sky's irradiance at the water's normal from five taps of the physical sky-view table, greyed by the cloud cover as the mirror is.
- **Ripple field** (`VIBE_NO_RIPPLE_FIELD=1`): the wave equation on 512 x 512 cells of 12.5 cm (64 m) round the camera, two steps a frame (1.6 m/s, damping 0.6 /s, heights clamped to +-8 cm, the reference's 9-point stencil and smoothing), scrolling in whole cells; banks are walls (the home tile's baked ground above the sea level or the stream's surface); carried by the current (a 16 x 16 grid of the CPU's `water_river_flow` every 10th frame - the reference's ripples do not drift); fed by the player wading or swimming, cars fording, the world's people and cars, and every new splash ring (bullets, bodies, droplets). Its slope is added on every body (`ww_ripple`, scene binding 53). Decided: inside the field's window it carries the splash rings (`water_ripples` keeps only their churned foam there); outside it and for rain the analytic rings stay (rain rings are finer than its cells). `VIBE_TEST_RIPPLE=<k>`: a made-up wader circling 6 m in front of the camera and a stone every 1.5 s.
- **Reflected caustics** (`VIBE_NO_REFL_CAUSTICS=1`; `deferred_lighting.frag refl_caustic`, its binding 29 = the cascades): GATHERED, not splatted - a surface above the water facing the sun's mirror direction takes the sun reflected at the point W where that ray leaves the water, focused by the waves' curvature (1 / |det(I - 2 t Hessian)| from the 13.7 and 4.4 m cascades, t = way up from the water), x Fresnel of the sun's incidence (F0 0.02) x the receiver's cosine x (1 - (t/8)^4) x the sun at W (one ray) x cloud shadow. No loss where the water is off the screen, no atomics. Home tile's lakes and river only (it reads the home tile's ground for the depth); not the stream's raised surface, not the sea.
- **Shore distance** (`VIBE_NO_SHORE_SDF=1`): not a jump-flooded field - the analytic ground answers depth anywhere, so the distance is depth / |bed slope| (`ww_shore_dist`; two more ground taps where the sea is under 60 m deep). The swell and the cascades' displacement fade over the last 150 m from the coast (and still by depth: a trough never reaches the bed); the surf runs by distance (s = distance / 25 m) instead of depth / 2 m. CPU twin the same.
- **The upscalers**: a water pixel writes material 8 with gbuffer1.b = 0.66 (below the ground's 0.7 + relief that `ssdm_ground.frag` reads), its rgb the refracted bed's albedo and xy its normal: `rr_guides.comp` hands Ray Reconstruction those guides (the reference's); `taa.frag` gives water the reference's fresh-sample term 1 / (1 + 0.001 d^2) on its history weight (x 0.85), `taau.frag` x 0.45 on water (both read the G-buffer, new bindings 5 / 6). Motion vectors stay the surface's. `VIBE_NO_WATER_TAA=1`: all three off. Not done: a bias / reactive mask for plain DLSS.
- **Checked** (one look each, 1280 x 720 test window, DLSS RR, render scale 0.5, RTX 4080): the sea toward the sun at 6 and 18 m/s (`VIBE_TEST_WATER_WIND`; glitter path from the cascades, whitecap patches near at 18 m/s, few at 6); the castle lake from the usual bank view (`-10 24 -112`: the mirror as before); the stream's rapid (`800 46 406`: as before, finer glints); a wader on the lake (`VIBE_TEST_RIPPLE=1.5` at `-10 22 -85`: rings run out from it; at the made-up wader itself, which has no body, a dark steep trough); a pan by the stone bridge (`VIBE_TEST_PAN=0.25`: no trails on the water seen); the overcast sea (weather type 3: grey water). Measured (`gpu-passes`, other sessions idle): `water_sim` 0.06 - 0.07 ms; terrain pass sea 0.54 ms (0.57 before at 22 m/s, earlier figure), castle lake 1.42 (1.33), rapid 2.08 (1.95); deferred unchanged within noise. Not checked: reflected caustics are not visible in the two bridge views tried (pier bases at 15 - 40 m) - untested in effect; the TAA / TAAU paths (the test config uses DLSS RR); the CPU twin against the drawn surface on the FFT sea; the surf by distance on a coast; the far whitecap coverage; the mesh terrain's water plane (`VIBE_WATER`) and the lite build in a picture.
- **Loose ends, same day** (one look each):
  - *Sea state*: the 18 m/s sea read as a breeze. The chain against Pierson-Moskowitz (Hs = 0.21 U^2 / g: 0.8 m at 6 m/s, 7 m at 18): the swell's five waves have Hs = 26.9 S, and the reference's S = pow(U/30, 2.2) gave 8.7 m at 18 - about right in height but all of it in 120 - 400 m waves, gentle to the eye; the cascades held only waves under ~10 m (the reference's wind length ln(U + 10)^2 / 9.8) at a 0.1 m height sd. Now: S = 0.9 x 0.21 U^2 / g / 26.9 (`environment.cpp water_wind_now`; the swell carries 90 % of Hs), the cascades use the standard Phillips length U^2 / g and two gains solved for the rest of the height (0.76 m sd at 18 m/s: 10 - 40 m waves 1 - 2 m high) and 80 % of Cox-Munk's slope (`water_sim.cpp`). Foam streaks along the wind from 11 m/s (noise stretched along the wind, wandering, broken into lace); whitecaps on folds broken into lace (a fold of a 30 m wave is metres wide: it was one pale smear). Not done: spray.
  - *Black trough at a ripple source*: the impulse is limited (1 cm a step, field +-4 cm, its slope capped at 0.35 in the shading), and it was mostly the shading: from a swimmer's eye the view is grazing and a small tilt turns the reflected ray down (`wt_rdown`), which showed the in-scatter - dark in a deep lake. On still water such a facet now shows the mirror at 0.8 (the ray meets the next wave's face at a grazing Fresnel near 1); running water keeps the water's colour (the stream's pale-haze fix).
  - *Reflected caustics*: `VIBE_DEBUG_REFL_CAUSTICS=1` paints their contribution magenta x 20. Under the stone bridge they did run, on the sun-facing pier faces only: the arch crowns stand ~10 m up (15 - 20 m along the reflected ray; the range was 8 m, now 24 - light reflected off level water does not fade with distance), and at the afternoon sun the bridge's axis lies along the sun, so the water an arch's underside sees lies in the deck's shadow (no caustics there is right). The weight is now the larger of the Fresnel and 0.25 x the reference's splat energy (0.96 - 0.96 (1 - N.L)^2): with the bare Fresnel (3 - 4 %) nothing showed even in the debug-free picture. At normal strength still faint on a sunlit face.
  - *The stream's sparkle*: the finest cascade on running water fades where a pixel covers more than three of its texels (its slope goes into the glint's width instead), the 4.4 m one halves beyond six.
  - *Glints under overcast*: `water_sun.x` = (1 - overcast)^2 (`water_sim_fill`) scales the glint, the bed's caustics and the reflected caustics - they are images of the sun's disc; the diffuse light under the deck stays.

## The local shallow-water solver, its foam particles, spray (2026-11-26, evening)

After the reference game's local shallow-water solver (survey notes outside the repo, `dev/cd-shaders/survey/SOLVER.md`: its numerics and constants; the code is ours). Files: `vk_engine/water/water_solver.cpp` (state private to it), `shaders/water_solver.comp` (the passes), `shaders/water_solver.glsl` (what the water's shading takes), `shaders/water_particles.vert/.frag`, `vk_engine/water/water_spray.cpp`, `engine/water_solver_cpu.h` (the CPU side that needs no GPU; `tests/test_water_solver.cpp`). Scene binding 54, scene block `water_sw`, `water_sw2`; gpu mark `water_solver` (frame.cpp, after `water_sim`).

- **Grid**: 512 x 512 cells of 0.2 m (102.4 m) centred on the eye, scrolling in WHOLE cells (the resampling of the scroll is then an exact copy; cells that come in, and the border, are reset to the authored top with the course's current). State: `h, u, v, h at the frame's start` (rgba32f, two for ping-pong), `foam, body foam, -, the solver's cell` (rgba16f, two), the inputs (rgba32ui: bed, authored top, the course's current as 2 x f16, the unstamped ground) worked out afresh every frame (mode 0), and a render picture (rgba16f: surface over the authored top, velocity, foam; -1 = not the solver's). Why 0.2 m: the reference's numerics need dx >= ~0.15 m (depth counted to 5 m, 7 m/s waves, 0.01 s steps); 0.2 m resolves a 0.5 m boulder with a few cells.
- **Steps**: fixed 0.01 s, as many as the frame's real time needs, at most 4 (`sw::take_steps`; below 25 fps the water runs slow and the rest is dropped). A step = height pass + pressure pass (+ the particles). After a reset (first frame, a jump of more than a quarter window) 150 steps run at once (1.5 s of water before the first picture).
- **Numerics, as the reference** (`water_solver.comp` modes 1 and 2): continuity in flux form with the velocities taken at the backtraced point and |div| clamped to 10; the shore rule (a dry higher neighbour: the surface is the neighbours' mean, the authored top at the authored water's edge); the slow pull toward the authored top (a fixed per-cell rate, ~2 s); the spill; the drained lip of a drop steeper than 1.5; the edge blend over the outer 10 % (e^3); semi-Lagrangian velocity capped at half a cell a step; -g grad h; zero face velocity against a dry higher neighbour (banks and stones are reflective walls); the push over a steep drop `9.8 (d/dx + 1.5)`; the damping of converging flow and of thin water. Departures: in the shore mean a wall neighbour counts with our own surface (its "height" is its bed; with it in the mean the water beside every boulder rose by a quarter of the stone); the velocity clamp is +-max(2, 1.2 x the course's speed) (the reference's +-2 m/s; the stream's sheets run to 4.5); no sea surge (the open sea is not the solver's); no separate blur pass (the render gradient is taken over two cells and its length capped at 0.6).
- **Bed** = the home tile's ground (`u_height_full`, 0.5 m texels; the stream's carve is in it) with the obstacles stamped in (`water_fx.cpp water_bed_obstacles`, the 128 nearest in the window, culled per 16 x 16 tile in shared memory): the boulders as the round stones they are (centre 0.35 r under the ground, as scatter.cpp draws them - under-water ones are humps the water runs over), the rocks of the rock formations and the bridge piers as walls. **Authored top** = max(the water level, the stream's surface `wc_stream_surface`). **The solver's cells**: the home tile, not the open sea (`water_sea_weight` > 0.5 - its swell and FFT are not in the solver), the water switched on.
- **The level river's current**: the reference's rivers slope and the current is gravity alone; Vibe's river is level, so the velocity is pulled toward the course's current (`water_course_flow` = `water_river_flow` without the analytic obstacle bend; a 32 x 32 grid of 3.2 m, world-aligned, a part refreshed each frame) with a 2 s time constant. The solver then bends it round the stones by itself, piles the water up in front of them (the velocity into a wall is zero, continuity raises the surface) and leaves a slack lee behind. The sloped stream works as the reference's (gravity on its sloped top) and is pulled toward the same course current.
- **Bodies and splashes** (mode 2, the reference's `ApplySolid` with a rounded body for its top-down capture): the player, the cars, the world's people (32 at most) push a bow wave up and a trough down by `dot(normal, relative velocity)` and drag the water with them; a new splash ring (bullets, bodies, droplets) pushes a crater out once. The ripple field (`water_sim.cpp`, 12.5 cm) is KEPT alongside for the fine rings: they are finer than the solver's cells and the solver has no capillary waves; the solver carries the bulk flow, bow waves and wakes - two grids, each at the scale it is built for.
- **Foam** (mode 2, the reference's rule and constants): advected with the velocity, -2 % a step; made where fast (> 0.65 m/s) shallow (< 0.8 m) water over a rough bed runs into higher bed downstream (in front of and round stones), on crests that do not follow the bed, and where the surface rises suddenly (> 4 cm a frame); bodies add body foam.
- **Rendering** (`terrain_rm_main_water.glsl`, `water_solver.glsl ws_at`): the drawn water is not moved. Inside the window (faded from 0.4 to 0.5 of it from the eye, and next to cells that are not the solver's) the analytic obstacle effects (`wt_obstacles`: pillow, wake, hole, eddies) give way to the solver - its surface's slope over the authored top in the normal (so the stream's own slope is not counted twice), half its departure from the course's current added to the flow that carries the patterns (the whole eddying flow carried over the 4 s cycle winds the pattern into rings), its foam as white water through a texture carried by its own current (`1.5 soft saturate(T F - 0.015 (1 - F) + 0.1 F^3)`). Outside the window everything is as before. The wet band on the banks uses the higher of the level and the solver's surface (`terrain_rm_main_light.glsl`, `ws_dh`).
- **Read-back** (mode 4): f32 height + 2 x f16 velocity per cell, every other frame into three host slots, read two frames later (`sw::Readback`). `water_flow_at(x, z, ring)`: the solver's current inside the window (faded at its edge), else `water_river_flow`; the swimmer and the wader take the mean round a 1.2 m ring (the water their own body drags along carried them forward); splash rings and splashes drift with it (`water_fx.cpp`).
- **Foam particles** (modes 2, 3, 5; up to 262 144, two lists): spawned by the foam rule's tests in the inner half of the window on frames a global random lets through (the reference's), riding the surface on the solver's velocity within 10.7 cm of it, ballistic beyond (they pour over a fall), dying after ~2 s, off the window or the solver's cells. Drawn at the end of `render_fx` (indirect, six vertices an instance) as lit points at least ~0.7 px wide with their coverage as alpha - not into a G-buffer as the reference (the water has none of its own); kept with a chance falling from L/4 to L/2.
- **Spray and mist** (`water_spray.cpp`, CPU particles within 90 m): at the foot of the stream's falls (by the fall's height and width), at stones, rocks and piers the current hits faster than 1 m/s (above the water only), off the open sea's whitecaps from 12 m/s blown down the wind. Droplets drawn as the splashes' streaks (kind 4); the mist as soft sheets that scatter the sun forward and glow against it (`fx_ribbon.frag` kind 8, Henyey-Greenstein g 0.6).
- **Switches**: `VIBE_NO_SOLVER=1` (the analytic water alone), `VIBE_NO_FOAM_PARTICLES=1`, `VIBE_NO_SPRAY=1`. **Hooks**: `VIBE_SW_STEPS=<n>` (exactly n steps a frame: two pictures 0.5 s of water apart at any frame rate), `VIBE_LOG_SOLVER=1` (once a second of water: steps, obstacles, bodies, the read-back at the player against the analytic current), `VIBE_LOG_SPRAY=1`, `VIBE_TEST_SW_WADER=1` (a made-up wader walking a 2 m circle 6 m in front of the camera at 1.2 m/s - the test copies hold the player still), `VIBE_DEBUG_SOLVER=1` (the water painted by the solver: red = surface above the authored top x 10, blue = below, green = foam, faint stripes every 0.5 m/s).
- **Foam, what the first looks changed** (`VIBE_DEBUG_SOLVER` + `VIBE_LOG_SOLVER`'s foam-rule figures): the water piled up 5 - 10 cm against every stone at the rapid, but there was no foam - the reference's obstacle test as written never fires in front of a stone that stands out of the water (the cell before it has already been stopped by the wall; the faster water a cell further up has no higher bed in front of it), and what did fire was on the stone's DRY upstream slope. Now: the approach (fast, and "downstream" 1 - 3 cells ahead) is judged along the course's current, only on water (d > 2 cm); two more sources - the pillow (fast water piled over the authored top) and the wake's shear (|curl v| over 1.5 /s) - so white water builds in front and is carried off behind; the drawn white takes the field's foam x 1.8 (it saturates near half where the reference's would be near 1 - its many particles carry the rest of its white water).
- **Checked** (one look each, full terrain shader, 1280 x 720 test window): the rapid (`800 46 406`) - pillows of water round the stones, soft white patches at them and trailing; in the debug view a pile-up of up to 10 cm (red) in front of every stone, the drawdown (blue) of the fast reaches, foam at the stones; foam rule: 538 cells with obstacle foam, foam up to 0.9; motion pair 0.5 s of water apart (`VIBE_SW_STEPS=2`, clock held, frames 260 / 285): the white patches moved and changed downstream of the stones, the drawn pattern itself held; the castle lake (`-10 24 -112`): its mirror as `ww_lake2.png`; wading by the stone bridge (`33 22 312`, `VIBE_TEST_SW_WADER=1`): the made-up wader's churn and foam bits, the player's push from the ring mean (0.07, 0.48) against the analytic (0.14, 0.57) m/s, the solver surface 6 cm under the level at a body standing in the current; the 3 m fall at the confluence (`838 27 452`, the stream's only step over 0.25 m): a sheet of mist over its foot, 163 droplets; the stone bridge's piers (`20 26 330`): in the slow pool (1.7 m/s at most) little foam (20 cells) - nothing to see, as it should be. Cost: `water_solver` 0.11 - 0.16 ms (1 - 4 steps a frame, particles included) in the one run with an idle GPU; the later runs shared the GPU with other sessions' games (the frame's TAAU 3 - 4 ms instead of 0.6), where it read 0.9 - 1.9 ms - not a measure. NOT checked: the foam particles on their own (they show as specks on the rapid's pools), the wet band, a car fording, spray off the sea's whitecaps in a gale, the solver on the river's fast lower reaches.
- **Foam that flows (2026-11-27, the owner's "more foam flowing with the river, bending round rocks")**. Gaps found against the reference (survey RIVER.md / SOLVER.md / WATER_FULL.md): its field foam lives ~1 s (2 % a step) - its long white trails are its 250k particles, ours were few and lived 2 s; our foam's bilinear backtrace at 0.05 - 0.2 cells a step smeared any line into fog; the lace laid over the solver's white was carried by the COURSE's current (half the solver's departure), the river streaks' lace drifted with the wind - a still lace over moving foam; no foam lines below the rapids or behind stones outside the window (trails were cut short on purpose). Now: (1) `water_solver.comp` - the foam backtrace is Catmull-Rom clamped to the 2 x 2 cells (`f_cr`, monotone); a third, **drift foam** channel (`u_f*.z`): advected with the solver's velocity, half-life 5.8 s, fed by the white water (`0.004 f` a step), by the flanks of stamped stones / piers (a dry neighbour whose bed stands over the unstamped ground; any depth, from 0.12 m/s) and by shear (`|curl| > 0.5 /s`); drawn as `max(foam, body foam, 0.45 drift)` in the render picture - so the white water at a stone is drawn out into lines that bend round the next stone, gather in eddies and thin out downstream. Flecks off the drift foam: every frame, chance `0.02 z` a cell, living 4 - 7 s on the flow (drawn full size at once, 1.6 cm; the rule's own particles 1.2 cm). (2) `terrain_rm_main_water.glsl` - the white-water lace takes the solver's velocity inside the window (`lfl` mixed by `wt_sw.k`); the river's streaks go through `wt_foam_lace` carried by the current instead of the shore lace; the course-frame streaks give way where the solver's current departs from the course's (`wt_sw_dev`: behind and beside stones); foam LINES below the three rapids (course frame, the streaks' two phases: drifting at the surface speed, 0.2 - 0.6 m wide, broken, fading over ~150 m). (3) `terrain_rm_water.glsl wt_obstacles` - outside the window two foam lines off each obstacle's flanks, closing slowly, wandering, broken, drifting at 0.9 U, `L = a (6 + 4U) + 4` (the obstacle's reach now covers 2 L); faded inside the window like the rest of the analytic set. Switch `VIBE_NO_FOAM_DRIFT=1` (no drift channel, no flecks). Hook: `[bridge] pier in the river at (x, z)` in the log (`bridges.cpp`): the stone bridge's piers stand at the banks (no foam there by design); the highway bridge's pier in the river is at (1665.6, 632.0) - off the home tile, analytic only; the river bridge at (478.6, 655.5) / (457.7, 640.1) - solver. Seen (one look each, `VIBE_SW_STEPS=2` pairs 0.5 s of water apart): the stream's rapid (`795 48.5 398`, yaw 2.475, pitch -0.5) - streaks of white bending round the boulders and the log-like rock, changed downstream between the pair; the river below the 1250 m rapid (`VIBE_TEST_AT_RIVER=1262,14,9,1300,0`) - long foam lines along the current; the river bridge's piers (`485 30 668`, yaw -0.716) - a little white at the far pier's foot that moves in the pair, the lines in that slow water (<= 1.7 m/s) faint. Cost: `water_solver` 0.12 - 0.14 ms at the river (as before), 0.26 ms at the stream's rapid (one run; not compared against a run without). NOT checked: the flecks on their own, the window's hand-over seen at 40 - 50 m, the highway pier's analytic lines, the far rapids at 700 / 1800 m.
- **Test hook**: `VIBE_SHOT_WAIT_FULL=1` (`vk_engine.cpp`): a test copy's frame count and screenshot - and the solver's steps - wait while the full terrain shader is still compiling (after a shader change it can take minutes when other sessions load the machine; 280 frames of the lite build were the picture).
- **Foam as part of the water (2026-11-27, the owner's "dots flowing correctly, but foam should be part of the waves' movement, not white dots")**. The reference (survey outside the repo, `dev/cd-shaders/survey/FOAM.md`): its river foam is ONE surface term, `1.5 soft saturate(T F - 0.015 (1 - F) + 0.1 F^3)` - F the solver's foam, T a bubble-and-streak foam texture carried by the current in two phases - written as albedo into the water's own G-buffer layer, so it takes the water's normal (detail maps + the solver's slope) and its light (diffuse GI + the light in the air); its 250 000 particles are 7 mm spheres also written into the G-buffer, sub-pixel beyond a few metres - a froth resolved over frames, never a dot. Ours: (1) `water_solver.comp` modes 6, 7 + `water_solver.cpp` (binding 12, an r32ui `u_splat` 512^2): after the steps every live particle is splatted bilinearly (weighted by its life's swell / a fleck's fade) into a per-cell count; the count, tent-blurred over 3 x 3 cells, becomes cover `1 - e^(-k N)` merged into the render picture's foam (`1 - (1 - F)(1 - cover)`) - the particles are now foam the water shades, carried with the current (only on frames that stepped). (2) `terrain_rm_water.glsl wt_foam_tex`: T = cell froth (45 and 15 cm) whose distance metric is stretched along the solver's current (up to 2 x at 1.5 m/s; the lattice stays world-aligned so it does not swirl where the current turns) over a coarse clumping, two phases of 1.5 s, contrast kept through the phase blend, the mean far off; it replaces the noise T of `wt_sw_white`, which is no longer laced a second time (the river's other white water still goes through `wt_foam_lace`). (3) `terrain_rm_main_water.glsl`, the white-water shading: N.L of the WATER's normal with the solver's slope taken once more (foam catches the sun on the faces of the bulges, greys on the far side and in the troughs, plus the sun shadow), a little non-directional sun (in the froth), the sky by the normal's up; thin foam greyer and more see-through than thick; the bubble walls of T lighter than its gaps, so a thick sheet keeps its texture. (4) `water_particles.vert`: no coverage floor (they used to stay ~1 px white dots far off), faded out from 6 to 14 m (the cover carries them there), each drawn out along its own motion over 1/20 s. Hook: `VIBE_FOAM_SPLAT=<k>` (default 0.15; 0 = no splat). Seen (one look each, `VIBE_SW_STEPS=2`): the stream's rapid from the bank (`795 48.5 398`, yaw 2.475, pitch -0.5) and close at ~1 m (`795 43.75 398`, pitch -0.3, pair 0.5 s apart: the sheets and streaks moved downstream) - continuous streaky white water along the current; the river at `VIBE_TEST_AT_RIVER=1262,14,9,1300,0` - little foam there, nothing broken. Cost: `water_solver` 0.39 ms at the close rapid, 0.30 at the river (it read 0.26 / 0.12 - 0.14 before, other runs; not compared in one session). NOT checked: a lighter amount at the rapid (the sheets near the stones are close to solid white - turn `VIBE_FOAM_SPLAT` down or the field's x 1.8 if the owner finds it too much), the foam under a sun low behind the eye, the lift (the reference lifts only its sea's foam).
- **Foam at obstacles after the reference (2026-11-27, the owner's "way too much foam, static white spots in front of boulders")**. Survey outside the repo: `dev/cd-shaders/survey/FOAM_OBSTACLES.md` (read from the reference's solver and river shaders). The reference makes field foam only where fast (0.65 - 1 m/s) shallow (< 0.8 m) water over a stepped bed runs into a bed one cell higher on its OWN velocity's axis (capped 0.008 a step - it settles at F = 0.4), on crests and on sudden rises; it decays 2 % a step (linear 0.4 /s under 0.2: lives ~0.85 s); the pile-up in front of a rock is only a slope in the normal (glassy); white = `1.5 soft sat(T F - 0.015 (1 - F) + 0.1 F^3)`, no gain; its long trails are 7 mm particles living 2 s. Found with `VIBE_RM_SKIP=201326592` (r all white, g the solver's), `VIBE_NO_SOLVER=1`, `VIBE_FOAM_SPLAT=0`, `VIBE_NO_FOAM_DRIFT=1`, `VIBE_NO_TUMBLE=1` and `VIBE_LOG_SOLVER`: the static white was the solver's field foam - our own PILLOW source (2300 - 7200 cells a view, F pushed to its cap with O) drawn x 1.8, plus the drift channel's FLANK source (every cell beside a stone). Now (`water_solver.comp` mode 2): no pillow source (its count is still logged); O as the reference's (own velocity, the major-axis neighbour); ours: a SHEAR source (|curl| over 2.5 /s, fast) and a POUR-OVER source (fast shallow water running off a submerged stone into a bed that falls away ahead), both downstream; drift foam fed only by the white water and strong shear, half-life ~3 s, drawn x 0.35. `terrain_rm_main_water.glsl`: F without the x 1.8; the stream relief's crest white only on the falling side of a hump (pillows glassy). `terrain_rm_water.glsl wt_obstacles` (outside the window): no pillow white, the lee trail 0.25 and only from 1 m/s, eddy spirals 0.3. Seen (one look each): the riffle cluster at (354, 540) from `360 22.3 548` yaw -0.644 pitch -0.245 and the stream from `795 48.5 398` yaw 2.475 pitch -0.5 before / after (white sheets over the stream gone; a few streaks below stones and at the step), a pair 1 s of water apart (`VIBE_SW_STEPS=2`, frames 260 / 310) close at `795 43.75 398` (the streaks and flecks moved). Cost: `water_solver` 0.77 - 0.87 -> 0.20 - 0.25 ms at the stream view, 0.21 - 0.28 -> 0.22 - 0.24 at the river; `w_terrain_raymarch` unchanged (0.71 - 0.77, 1.16 - 1.23). NOT checked: the river's rapids and the bridges' piers, the far (analytic) obstacles, the particles drawn on their own.
- **The line on the lens is asked once a frame** (2026-12-26, `water_lens_y_`): `descriptors.cpp` reads `water_surface_drawn` at the eye, compose (`frame.cpp`) uses the same
  number. Asked twice, the solver's read-back moved it on in between; a swimmer's ripples put the two lines centimetres apart, with the dry bed showing between them.
- **What is in the water (2026-11-29, after the reference's solver read-back)**. `water_surface_live(x, z)` (water_solver.cpp) = `water_surface_y` + the solver's wave (h - top, faded, clamped -0.15..0.3 as the drawn water): the eye's waterline, the car, the boat and bodies use it. **A swimmer uses `water_surface_drawn`** (2026-12-26): the picture is NOT `water_surface_live`: a stream is drawn only where it stands over the sea's flat level, the sea is lifted by the solver only while a boat's wake runs in it (-0.32 .. 0.55 m), a lake never is. In the station river's mouth the two were up to 0.35 m apart, and the swimmer lay over or under the sea one saw. The car (jeep.cpp THE CAR IN WATER): per corner, drag 0.5 rho Cd (width x depth) |w| w against the current, lift x 0.35 at the car's own gravity, damped bobbing; `VIBE_LOG_CAR_WATER=1`. A body (ragdoll.cpp A BODY IN THE WATER): per part, its share under the surface lifts it by 1.06 x its weight at the physics' gravity (`PhysicsWorld::gravity()`, 25), drag toward the current, a splash on a fast fall in, a wake in the solver; `VIBE_LOG_CORPSE_WATER=1`, test with `VIBE_TEST_RAGDOLL=<frame>` standing in water. The solver's slope in the shading (water_solver.glsl ws_at) is taken over ~4 cells (the reference blurs its height first).

## White water as lace, the stream's banks, the bed from scanned sets (2026-11-26, late)

- **The owner's "huge white spots" / "big white fog" by the rapid** (`778 54 390`): seen with `VIBE_DEBUG_SOLVER=1`, `VIBE_RM_SKIP=8388608` (white amount), `33554432` (the mirror) and `VIBE_NO_SOLVER=1`: the stream's white water - the solver's foam, the fast-water term B, the sheets' rough water, the stones' trails - was drawn as its AMOUNT, i.e. smooth noises 0.4 - 12 m across, mixed in at 85 % opacity: smooth opaque blobs (with the solver off the analytic white was a milky veil instead). Plus clouds mirrored in the calm pools. Now every white amount goes through `wt_foam_lace` (`terrain_rm_water.glsl`): bubble-wall cells of 38 and 14 cm, thick foam with narrow holes, thin foam mostly holes and broken into patches, carried with the current in two phases (2 s), the mean coverage where a pixel is larger than the cells; the solver's white lost its extra x1.6.
- **Mist** (`water_spray.cpp`): only falls of 0.5 m and more and stones hit faster than 2 m/s; puffs 0.3 - 0.6 m (were up to 2 m), 4 - 8 % opaque (10 - 20), live 1 - 1.8 s (3.5), grow 0.8x (2.4x).
- **The bank that holds the water** (`water_course.cpp bank_lift` / `water_course.glsl wc_stream_carve`, keep in step): the carve only lowered the ground, so where the land beside the channel lay UNDER the stream's surface (across a slope, the downhill side) the water reached out to its footprint's end (`wet_reach`) and ended in a straight line parallel to the course. The bank's own profile is now built up there to 0.15 m over the surface at the reach, falling 0.5 m a metre into the land; not within 0.2 - 0.6 m of the mouth's level (no dam at the confluence). Test: `tests/test_water_course.cpp` "land lower than the stream gets a bank".
- **The bed from scanned sets** (`shaders/water_bed.glsl`, slots 43..46 = `kTexBed`, `kTextureCount` 47; CC0 ambientCG 1K sets in `assets/terrain_pbr/`, licences in its `LICENSE.md`; the colour's alpha carries the scan's roughness): river stones `Rocks024S` where the water runs fast (the current `wt_riv_flow`, with a 5 m patch noise), silt `Ground083` in slow and deep water, rock with moss `Rock046S` where the bed is steeper than ~35 degrees, and the growth `Moss001` (the reference's growth set, at its 3.15 m and 8 m) where `sw_growth`'s mask holds - in the scans' hollows, less in fast water. Anti-tiled by `rm_at`, laid in `TILE_CELL` cells (chart-independent), the sets meet by height. Used by the bed seen through the water (`terrain_rm_main_water.glsl`: the stones' relief marched along the refracted ray from the blended height - 5 steps -, the scan's normal and roughness for the wet highlight, the last 1 - 15 cm at the edge keep the bank's own material) and the bed seen from under water (`terrain_rm_main_light.glsl bed_sub`: also its height into the displacement's height byte). Then the depth tint as before. (The code-made pebbles and weed it replaced left the program on 2027-01-01.)
- **The terrain shader's build** (2026-11-27: REMOVED again - since the terrain was split into hit / ground / water passes each build fits plain `glslc -O`; see "The terrain in passes"). Was (`CMakeLists.txt`, `VIBE_BIG_SHADER_PASSES`): `terrain_raymarch.frag` and all its variants had grown past what `glslc -O` can optimise - its inlining ran over SPIR-V's id limit (0x3FFFFF, "ID overflow"). They are now compiled with `-O0` to `<name>.spv.unopt` and run through `spirv-opt` with -O's passes spelled out and `--compact-ids` between them: as optimised as before (summer variant 7.97 MB vs 7.85 MB under -O), id bound 450910 (full) / 358576 (summer) / 195973 (water) of 4194303.
- **Hooks for the stream's edges and the light on the ground**: `VIBE_LOG_STREAM_BANKS=1` (`world.cpp`, after the carve: the course walked every 2 m at both footprint edges, and a scan of the ground grid for footprint-edge cells under the surface and for seams between non-neighbouring segments); `VIBE_RM_SKIP=134217728` (the stream's water coloured by its course segment, white = not the stream) and `VIBE_RM_SKIP=268435456` (the ground's sun: r visibility, g the far-horizon map `sun_horizon_lit` alone, b the cosine).
- **The stream's edge, the solver's foam, the sun-map check (2026-11-26)**: past its wet reach the stream's surface now sinks 1 m per metre for 1.5 m (`water_course.glsl wc_stream_surface` and its CPU twin `water_course.cpp stream_surface`, kept in step) instead of ending at -1e9: over land at about the surface height the water ends where it meets the ground, through the 8 cm depth fade, not in a straight cut along the reach. The white sheet on the river at the confluence (seen from `830 45 452`, yaw 1.706, pitch -0.25) was the solver's foam (`water_solver.comp`): its "pillow" source (water over the authored top, fast) fired in ~9000 cells where the stream's end stands over the river - the water there is above a FALLING authored top, not piled against a stone. The pillow now also needs a higher bed ahead (`rise`, as the obstacle rule): 249 - 391 cells. `VIBE_LOG_SOLVER` also counts the sudden-rise and pillow cells. `VIBE_LOG_SUN_HZ=1` (`sun_horizon.cpp`, each finished bake): marches 4 km from the player's feet toward the sun over the CPU ground and logs the highest elevation angle next to the far-horizon map's value there. It also marches from the ground 0 - 12 m toward the sun. At the owner's dark spot by the rapid (778.4 54.4 389.8, sun 36.9 deg) the map is right: at the player 35.6 deg, from 6 m toward the sun 39.9 - 45.6 deg - the west bank really lies in the hill's shadow. Test runs: with `VIBE_SHOT_WAIT_FULL` the day clock now stands while the copy waits for the full terrain shader (`environment.cpp`; the wait moved the sun by up to an hour, and runs with the same settings came out lit differently); `VIBE_LOG_ENV=1` logs the light's makings every 60 frames. Debug views of the sun's terms (`terrain_rm_main_gi.glsl`, 1 = shadows): `268435456+134217728` r the ground's own march, g the traced object shadow, b the contact shadow; `268435456+67108864` r grass / clutter / stones (meaningless where the march is already 1), g cloud shadow, b road / relief; `268435456+33554432` the shade's light: r AO, g sky fill x 4, b GI x 4. The white-term views of the water (`terrain_rm_main_water.glsl`): `134217728+33554432` r shore band / lace, g foam cover, b whitecap; `134217728+67108864` r white water, g solver foam, b ripple churn.

## Shores: bank strip, shore kit, calm margins; shaded grass; the stream's seam (2026-11-26, night 2)

- **Grass and leaves in open-sky shade** (`deferred_lighting.frag`, the leafy block): a leaf / grass blade in ANY sun shadow lost 55 % of its sky light ("under a canopy"), so the grass of a bank in a hill's shadow read as dusk (16 - 27 of 255) next to bare ground at 37 - 62. Now only when the sun's blocker is near: the blocker search's mean distance (`g_sun_blocker_t`) - full canopy darkening within 4 m, none beyond 12 m (a hill, a building: the ground's sky light). `VIBE_LEAF_SHADE_OLD=1` (`lp_flags` bit 1024, `light_port.cpp`): the old rule.
- **The stream's straight water edge at a seam** (`water_course.glsl wc_others` / `water_course.cpp others`, keep in step): the stream's surface and its bank came from the NEAREST segment only; where two segments' nearest regions meet (a bend, the course doubling back) the one whose reach ended there cut the other's water along the straight line between the regions (the owner's edge by the rapid, `shA.png`: the border of the next segment, then ground). Now the segment that holds a point is the one it lies deepest inside the reach of (distance less an estimate of the reach: half width + 1.18 x the course's depth + 0.35), in `wc_stream_at` and the CPU's `at` alike - so the carve, the bank and the surface all follow the covering segment. (A first try that also took the max over every other segment's surface ran the terrain shader past SPIR-V's id limit: every extra lookup is inlined at all ~10 call sites.) `VIBE_NO_STREAM_SEAM_FIX=1` (`water_wet` bit 256, and the CPU twin). **NOT FIXED YET**: built, but the straight edge by the rapid is still visible (`edge2.png`, the same view as `edge1.png`); the rule that ends the water there has not been identified (no per-pixel debug colour of the rules was made).
- **The bank strip** (`terrain_rm_main_light.glsl`, after the sea's beach; baked with the ground): shingle / gravel / mud from the waterline (the level or the stream's surface) up 0.2 - 0.7 m (ragged by two noises, wider on gentle banks, none steeper than ~55 degrees, on roads or cliffs), from the SAME scanned sets as the bed (`water_bed.glsl wb_weights` by the current: stones where fast, silt where slow), so the material runs through the waterline; the stream's speed by the reference's rule from its slope (+1 at a step), the river 1 m/s, home's lake 0.45 (a mix: gravel and sand). Height-blended against the ground's scan; its height into the displacement's height byte. The dominant set only (`wb_dominant`). (Was in the ground bake only, the full shader being at SPIR-V's id limit; since 2026-11-27, with the terrain split into passes, the ground pass runs it too - stream included - so the unbaked ground has it as well. `RM_NO_BANK_STRIP` compiles it out.) `VIBE_NO_BANK_STRIP=1` (`water_wet` bit 512). No new scans were downloaded (the bed's stones and silt serve as shingle and mud).
- **The shore kit placed** (`rock_formations.cpp place_shore`, `why` 10): `assets/shore/shore.rockf` loaded as a second kit (`load_kit(path, true)`, `shore_base()`), its bake `assets/shore/shore_bake.bin` merged into the rock bake's array between the rock pieces and the breaker (`rock_bake.cpp`; its 512 layers taken a mip down, the top level doubled block by block). The rule (comment above `place_shore`): waterline cells on a 1.5 m grid of the home tile; the current from the stream's speed, the river's bend (inside slow, outside fast) or a lake; cobble clumps by current and slope, large ones by fast water at the line; driftwood (the weathered timber texture, pale) on slow banks and lake shores 0.5 - 2.5 m up and dry; shingle slabs at fast reaches. Drawn only to 130 x their size (`level_for`: a cobble to ~40 m), no colliders under 0.6 m (`no_collider`), tinted per piece like the rocks. Reeds: the river plants as before. `VIBE_NO_SHORE_KIT=1`.
- **Calm margins** (`terrain_rm_main_water.glsl`, the running-water block): from half the channel's half width out, and in the last ~0.5 m of depth, the normal falls to 30 %, the current to 40 % and the slow water's streak foam goes (the reference paints this across its river strips). `VIBE_NO_CALM_MARGIN=1` (`water_wet` bit 1024).
- **Soft edge**: the shore band / flow foam now fades as the reference's `1 - e^(-4 gap)` over the last 8 cm; the normal (flattened by `wt_edge`), extinction (by the depth) and refraction (through the flattened normal, and the bed mixed in at the end) already faded there.

## Water round of 2026-11-27: the stream's edge, a longer stream, relief, the sea's waves, a falling river, waterfalls

- **The stream's straight edge, found by a debug view** (`VIBE_DEBUG_STREAM_EDGE=1`, `water_wet` bit 2048): the hit pass writes, for every ground pixel near the stream, the rule that left it dry into the record's z (`terrain_raymarch.frag`, before the hit's `imageStore`), and the ground pass paints it: blue beyond the reach, green ground above the surface, cyan the same in the sinking margin, yellow the walk back began under water, magenta the search ended on a jump in the surface; darker on odd segments (the seams between the segments' regions show as edges between two blues). What it showed by the rapid: (1) where the segment holding a point changes, the two segments' surfaces differ - now blended within 1.2 m of the seam (`water_course.glsl wc_stream_at` / `wc_seg_surf`, `water_course.cpp at`: half and half on the seam itself); (2) the surface's new relief (below) had hard switches (a stone's ring, its reach, the gap rule, submerged / standing out) and dips that bared the bed - all made continuous, a dip at most a third of the depth; (3) a search that still ends on a jump no longer drops the water: it is drawn where the ray crosses the bed's own surface height (`tp`). The record's z now carries the stream's surface for stream pixels (the water pass reads it instead of working it out again).
- **A longer stream with tighter bends** (`water_course.cpp build_stream`): it now rises ~150 m further up, in the valley from (676, 86) (106 m), and swings in a 66 m wave with a 29 m one on it, 6.5 - 10 m either way, sought within 20 m (it was a 163 m wave within 14 m): 121 points, 699 m (was 60, 467 m). The scene block holds 128 points and 16 boxes (`scene_ubo.glsl` `stream_pts[128]`, `stream_box[16]`; `SceneUBO` 13072 bytes); the points are laid as close as that allows (`spacing`). A real fall (over 1.2 m) is near sheer (its face 0.3 x its height, at most 1 m; both twins). `[stream] a fall of ...` logs where each one is. Hooks: `VIBE_TEST_AT_STREAM=<along>,<side>,<up>,<look along>,<look side>` and `VIBE_TEST_AT_RIVER=...` (`game_loop.cpp`): the held camera placed by the course wherever it runs now.
- **Boulders in the stream** (`rock_formations.cpp place_stream_boulders`, why 8; `VIBE_NO_STREAM_BOULDERS=1`): a station every 1.6 m of the course, a chance of a stone (and now and then a second) by the current; small 0.3 - 0.8 m and medium 0.8 - 1.5 m from the river boulders (`boulder_s*`, `_m*`) and the shore kit's large cobbles; a quarter with their top 5 - 25 cm under the surface, the rest standing 5 - 35 cm out (made as large as the depth needs, else under). ~190 placed. Each is an obstacle with its TOP (`river_pier_add(p, r, top)`, `river_piers` w; `water_boulder_add` fills it for scatter's stones): a stone under the water is a round stone in the solver's bed and a hump in the surface. (`place_river_boulders` is another session's and unchanged.)
- **Big rocks in the river** (2026-11-27, the owner's "big rocks in the bigger river", then "properly big", then "many many more"; `rock_formations.cpp place_river_big_rocks`, why 8; `VIBE_NO_RIVER_BIG_ROCKS=1`): a FOURTH rock kit, `assets/rocks/river.rockf` + `river_bake.bin` (`tools/rocks/make_formations.py --set river`, 40 s in Blender, 5.5 + 8.0 MB, bake 512): `river_tall1..3` (upright, water-worn), `river_round1/2`, `river_block1`, `river_slab1`; loaded after the cliff kit (`rock_formations_gpu.cpp`, only after a cliff kit that loaded), its bake merged after the cliffs' (`rock_bake.cpp`, the same order). Placed by formula along the channel's world centre line (`river_channel.h world_river_centre`) from the castle to the mouth: a station every 6 m; how stony it is from riffle / pool (`P`), the bend, the rapids (within ~45 m) and a slow swell along the course (pools a third); a BOULDER GARDEN of 5 - 12 in an oval 5 - 11 m (chance 0.16 x) or a single / pair (0.39 x); 1.5 - 7 m across, half the big ones standing well out the tall shapes; WELL OUT (0.6 - 2.5 m), AWASH (-0.15 .. +0.2 m) or HALF ON THE BANK / bar; a tenth under the bed (a small stone in deep water lies under). SPACING: two big stones either touch as one mass (centres under 0.75 x the two radii) or leave 2 m (a player was wedged in a 1.2 m slot). Not within 40 m of a bridge deck or 60 m of the stone bridge's pool, not on a road. Obstacles for the current and the solver (`river_pier_add`; under the river's level now a round stone, not a wall), collide as every formation, drawn by the formations' LODs; their tops are washed bare (`rockf_tops_poll`: no grass on why 8). Log: `[rocks] big river rocks: 188 rocks (103 well out of the water, 46 awash, 37 half on the bank), 24 gardens, the first at ...`. Cost at a garden (`351 22.5 531`, yaw -0.666): `w_castle` (the mesh pass with the rocks) 0.22 - 0.28 ms against 0.19 - 0.22 without (`VIBE_NO_RIVER_BIG_ROCKS=1`), `water_solver` 0.17 - 0.21 both. Seen: that garden from the bank and from above (`336 42 538`, pitch -1.05); the walk test of the second round (stopped against a rock). NOT checked: the wet band on them, a car against them, the gardens far down the river.
- **The rapids' ledges** (`rock_formations.cpp place_rapid_ledges`, why 8; `VIBE_NO_RAPID_LEDGES=1`): at each rapid, where the LEVEL drops (the world point's metres down the polyline - not the channel's station), a line of the kit's large / medium boulders on their flat side across the brink, every ~3 m, a third of the places left open (tongues), tops from 0.1 m under the water above the brink to 0.25 m over it (11 in all). `rock_formations_gpu.cpp` now takes the river's level as a why-8 rock's water too: one under it is a round stone the water runs over, not a wall.
- **The stream's surface in relief** (`shaders/water_relief.glsl wr_relief / wr_stream_surface`, CPU twin `water_fx.cpp stream_relief` in `water_surface_y`; `VIBE_NO_STREAM_RELIEF=1`, `water_wet` bit 4096): real height that the hit searches on: over a stone under the surface a smooth hump (crest 0.9 hv a / (a + s), hv = U^2 / 2g, at most 0.45 m), a dip behind it and standing waves of the stationary length 2 pi U^2 / g; against a stone standing out a pillow (0.8 hv) and the drawdown in its lee; a rounded pillow where stones squeeze the flow into a gap narrower than 3/4 of the channel (0.6 hv); and the solver's own surface (`ws_dh`, GPU only). The water pass tilts the normal by its slope (two taps) and whitens the highest crests. Only the 24 obstacles nearest the eye (`river_piers`).
- **The sea's waves** (`environment.cpp water_wind_now`, `EnvState::sea_wind`, `water_sim.cpp`, scene `water_sun.z`; `VIBE_NO_SEA_BREEZE=1`): why the owner saw a flat sea - clear weather's wind is 2.8 m/s, a fully developed sea of Hs 0.17 m, and 90 % of that height was in the swell's 120 - 400 m waves. Now the open sea's waves are made by a sea wind with a breeze as its floor (6.5 + 14 x the weather's wind: clear 7.9 m/s, Hs 1.3 m; a storm 28), the swell carries 60 % of the height and the FFT cascades 80 % (they were 90 % / 44 %): waves of 10 - 40 m that are seen to move, scaled by the weather. Lakes, the river and the stream keep the local wind for their own ripples, but the cascades' spectrum is one field (lakes use its short cascades, so they are a little rougher than before in still air - not checked). The sea's whitecaps, glint width and swash take the sea wind.
- **The water's level is a field** (`shaders/water_level.glsl wl_at / wl_off`, CPU `water_fx.cpp water_level_off`; `VIBE_NO_SLOPED_RIVER=1`, `water_wet` bit 8192): the setting `water_level` (20.9) stays the DATUM - home's castle lake and the river down to below the stone bridge's pool stand at it; the OPEN SEA stands 1 m under it, and the river falls from the datum to the sea's level down its course (0.64 m evenly from 350 m to 2400 m down it, plus three short rapids of 0.12 m over 20 m at 700, 1250 and 1800 m, where its current is faster). The hit finds the level by a three-step fixed point along the ray; the water pass, the bank strip, the beach, the bed seen from below, the wet band, the sea's grid (`water_grid.vert`), the solver's authored top (its current grid's w), the swimmer / wader / splashes, the ice floor, the shore kit's waterline and the stream's mouth (it ends at the river's level where it meets it) all take it. Not changed: the settings value (no change to `vibe_settings.cfg` is needed), the ground formula (the river's channel is still carved to the datum - its water is shallower toward the mouth), the ripple field's walls, `place_river_boulders`, the river plants, bridges' piers, the mesh terrain's water plane.
- **The estuary** (2026-11-27, the owner's "the river at the bridge has some hard border with seawater"): the sea's weight (`terrain_rm_water.glsl wt_sea_k`, CPU twin `water_fx.cpp sea_weight` - keep in step) was the continent field's coast (`1 - smoothstep(0, 0.02, continent)`), which crosses the river's mouth within a few metres by the coast highway's bridge: the level (-1 m), the murk, the river's carried pattern against the sea's swell / cascades / surf, the solver and the foam all switched in a line. Now, in a corridor along the river's last reaches (`wt_mouth_y`: wm_riv's last points; 50 - 130 m to either side faded into the plain coast), the weight is a ramp along the river over ~120 m round where the coast crosses its centre line (`wt_coast_x`: a 9-step bisection on the continent field, the same for every pixel; static on the CPU). Everything that reads the weight blends with it; the hard switches on it were softened: the surf's normal / white (`terrain_rm_main_water.glsl`, was `> 0.5`) and its height in the hit (`terrain_raymarch.frag wt_su_k`) and in the sea's grid (`water_grid.vert`) are x the weight; the solver's part fades out as the weight goes 0.2 -> 0.5 (its cells end at 0.5). Seen once: from the bridge (`1672 40.5 615` yaw 1.571 pitch -0.42) and from above (`1620 110 615`, pitch -0.75): the green river water runs into the sea without a line. NOT checked: other view heights, a before shot from the same spot on the bridge (only the view from above has one), the swash (`> 0.5` gate kept: it is on the sand).
- **Rapids that drop (2026-11-27, the owner's "rapids still read flat")**: the river's level (`water_level.glsl wl_drop / wl_jump / wl_profile`, CPU twin `water_fx.cpp river_level_drop / _jump / _profile`, keep in step) now falls 0.07 m evenly and 0.31 m over a 4 m face at each rapid (was 0.31 + 3 x 0.23 over 8 m), and stands up below each in a HYDRAULIC JUMP of the surface itself: the toe 0.18 m under the tailwater 3.5 m below the brink's middle, the jump's hump 0.30 m 3 m further, standing waves 4.2 m apart, 0.12 m, dying over ~10 m. The bed steps down with it (`world_map.glsl wm_riv_drop`, `terrain.cpp river_drop`: 0.31 m over 3 m at each rapid) and ledge rocks lie across the brink (above). The hit draws it (`terrain_raymarch.frag`: the level's fixed point now 5 steps); the shading takes the level's real slope (two taps of `wl_off`, near the rapids: `terrain_rm_main_water.glsl` THE RIVER'S RAPIDS, which now places itself by the level's own metres down the course, `wl_river_along`), the old normal-only standing waves removed; white only where it breaks (the jump's roller 2 - 9 m below in patches over the fast line, a little on the first two crests; the tongue over the brink glassy); the current's speed is taken from `wl_drop` (the monotone fall) alone. The stream's step feet: a 0.22 m jump hump in its relief (`water_relief.glsl` / `water_fx.cpp stream_relief`, by `A.foot`). Mist off the jump (`water_spray.cpp`): ~3 x the puffs, a little denser and higher. Seen once: the 1250 m rapid from the bank looking upstream (`VIBE_TEST_AT_RIVER=1264,-15,1.8,1247,-3,1`): a step in the surface with the roller's white over it, the big rocks above it. Cost there: `w_terrain_raymarch` 1.57 ms, `water_solver` 0.37 - 0.58 ms (no run without). NOT checked: a true side-on view of the drop's height (the height is 0.3 - 0.5 m - modest from a bank), the 700 / 1800 m rapids, the stream's step humps on screen, the mist on screen, the solver's hold on the hump (its course grid is 3.2 m: it sees the jump smoothed).
- **Hard lines at the edge of foam, the rapids' fog (2026-11-27, the owner's "a hard line border between quiet water and that foam" and "still white fog in the river")**: (1) `water_level.glsl wl_river_along` (and its CPU twin in `water_fx.cpp water_level_off`) took the metres down the course from the NEAREST reach alone - across the bisector on the inside of every bend it jumped by up to tens of metres, and the level and everything keyed to it (the rapids' white, churn, jump) had a line there; now the reaches about as near are blended, `exp(-e / 4 m)`. (2) The solver's foam, slope and current ended within one cell (0.2 m) where its cells end (`water_solver.glsl ws_at`); now faded over ~1.6 m (four taps 4 cells out). (3) A big foam area was one uniform sheet: `terrain_rm_water.glsl wt_foam_lace` keeps holes in thick foam too (`brk`: open water where its 1.8 m noise is low), and the solver's thick white opens where T's clumps do (`terrain_rm_main_water.glsl`, x `smoothstep(0.18, 0.40, T)` faded in from F 0.4 - 0.9). (4) The rapids' mist (`water_spray.cpp`, tripled the round before) is a light spray at the jump's foot: a quarter of the puffs, within a third of the width round the fast middle, 0.25 - 0.5 m, 1.5 - 3 % opaque, under 1.2 s. Seen once: the foot of the 700 m rapid before / after (`VIBE_TEST_AT_RIVER=716,-12,4,705,0,1`; the white there is the analytic rapid white - `VIBE_RM_SKIP=201326592` red - not the solver's): less white, no hard rim. NOT checked: which of (1) - (3) the owner saw (no line was on screen in the one view), the stream's hand-over to the river at the confluence (`wt_in_stream` is a switch).
- **The bank strip, looked at** (`terrain_rm_main_light.glsl`): clear on the stream's banks; at the river and the lake it was a thread under the reeds - now 0.3 - 1.3 m up (was 0.2 - 0.9) and on banks up to ~60 degrees (was ~55).
- **The bank's stones at one height through the waterline** (2026-11-27, the owner: "the sides of the river have the stone bed, very artifacty, as if a lot of displacement goes wrong, especially crouched"). Cause: the bank strip wrote the scan's RAW height x `kGndSsdmMax` (0.20 m) into the displacement's height byte. The scans sit round mid grey (measured over the 1K `Displacement.jpg`: river stones p5 0.40 / median 0.49 / top 0.80, silt median 0.59), so the strip stood as an 8 - 12 cm slab over the ground beside it with only +-2 cm of stone on it, and the screen-space displacement drew its front at the waterline as a torn wall of vertical streaks (seen at the stream and the river from ~1 m eye height); silt's grain at 0.2 m made it spiky. The bed under the water was marched at 0 - 9 cm and the bed seen from under water wrote 0.5 - 1 x 0.2 m - three different heights for the same stones. Now ONE rule, `water_bed.glsl wb_relief(set, h01)`: the scan stretched from its joints (`kWbLo`, the measured 5th percentile) to its tops (`kWbHi`) times `kWbAmp` (stones 5 cm, silt 1.2 cm, rock 6 cm, moss 2 cm) - 0 in the joints, so no pedestal. The bank strip's height byte (`wb_dominant`'s new `hm`), the bed seen from below (`M.h`) and the bed's march through the water (`wb_height`, starting at `kWbHmax` 6 cm) all use it. Filtering at distance is the scans' mip by the pixel's footprint (`wb_weights` `lod`), as before. Seen once each, before / after, eye 1 m over the bank: the stream (`VIBE_TEST_AT_STREAM=262,6.0,1.0,263.5,3.5`) - the far bank's wall of streaks is gone, pebbles lie flat, the near bank's edge has no streaks; the river (`VIBE_TEST_AT_RIVER=900,22,1.0,902,19`) - the blocky band along the far waterline is gone. Not checked: the debug view, the camera under water, the lake, a moving camera.
- **Waterfalls** (`terrain_rm_main_water.glsl`, the stream's step block; `water_spray.cpp`): a fall over 1.2 m is drawn as a falling sheet - vertical strands across the width in three scales running down at ~5 m/s, white where torn, glassier between - and aerated white over the pool where it lands; a veil of mist puffs rises along its foot.
- **Grass rooted under the stream's banks** (`world.cpp`, the stream's carve of the height grid; `terrain_textures.cpp`, the grass mask in the water; hook `VIBE_LOG_GRASS_ROOT=1` in `game_loop.cpp`): `wc::carve` is not idempotent (the rounding where the bank meets the land takes a little off every time), and the grid was carved once per padded box of the course - the boxes overlap, most where the course bends back, so cells were carved two or three times. The grid (the GPU grass's roots, physics) lay up to 0.9 m under the drawn ground, which the shader carves once; the grass by the stream showed only its tips. Now every cell is carved once (the boxes' union, each cell checked against the boxes); the same for the grass mask's thinning at the water's edge. Measured at (585, 215): drawn - root was up to +91 cm on the banks, now within +-13 cm (most 0 - 5 cm: the grid's 0.5 m bilinear and the octaves past 9). The hook logs drawn - root on a 7 x 7 grid 2 m apart ahead of the player.
- **The grey plate over the slope at (517, 135) was a scree stone**: its flat bed lay level on ground up to 38 degrees. (That system is gone since 2026-12-28: `terrain.md`, "One system for every loose stone".)

## The river reviewed: a natural channel - pools and riffles, point bars, cut banks, boulders by the bends (2026-11-27)

The owner's "review once more the river system: mesh details, flow, proper stones and the shape of the river". What it was: ONE trapezoid all the way (`wm_river`): a flat bed 2.4 m under the water, 14 m wide, banks at 0.45, the same in a bend as on a straight; the water's speed by its depth only; boulders in a line by a random bank every ~45 m; one pea-green murk.

- **The channel's cross-section follows the bends and a pool-riffle sequence** (`world_map.glsl wm_riv_sec / wm_riv_flow / wm_riv_profile`, the CPU twin `terrain.cpp river_section / river_profile` - keep in step; used inside `wm_river` / `wm::river`): `wm_riv_kappa` / `kRivKappa` is the curvature of the channel's WORLD centre line (1/km, every 8 m of the course, smoothed over ~14 m), traced off line by solving `c + wander(c) = polyline(s)` (the wander makes most of the bends: radii of 25 - 100 m). From it and a slow along-course noise: P (pool 1 / riffle 0) - pools in the bends and every ~110 m of the straights, riffles where the bend changes hand and at the three rapids; a pool deep (3.1 m) and narrower, a riffle shallow (1.35 m) and wider; the deepest line pushed to the OUTSIDE of a bend (0.42 of the half width), the bed there a steep U (power 4.5) under a cut bank up to 1.5 m (at most ~60 degrees: steeper faces are drawn as rock cliffs), on the INSIDE a gentle slope (power 1.25) rising 0.4 m x the bend into a dry point bar, then a low bar before the valley's side. Lateral distances are in the bent coordinate the channel was always cut along; the course position is the reaches' weighted `along` (as `wt_river`'s frame - smooth across a corner). Not in the stone bridge's pool (its old channel stands) nor on home's lake (faded in over 40 - 90 m of the course); the valley beyond (from the waterline + 5 m) is as before. The land meets the channel in a 1.5 m rounding by the water (the 12 m one dug up to 3 m under both and drowned the bank's shape), widening to 12 m 25 m out.
- **The current by continuity** (`water_fx.cpp water_course_flow`, the water pass `terrain_rm_main_water.glsl` - the same): one discharge through every section, U = 40 / (2 W Dm) (riffles ~1.5 m/s, pools ~0.85), across it `U (d / Dm)^(2/3)` (Manning's distribution: slow over the bar and at the banks, fastest over the deepest line). The solver's pull and everything carried by the current follow (they read `water_river_flow`).
- **The surface by its Froude number** (`terrain_rm_main_water.glsl`, `wt_rfl` / `wt_glass`): `Fr = U / sqrt(g d)`; under ~0.15 (a pool) the river's normal strength is 0.45 x and its foam streaks 0.3 x - glassy; from ~0.25 to 0.55 (a riffle) 1.8 x, plus the stream's 15 - 35 cm wavelets (`wt_in_stream || wt_rfl`) - broken water.
- **Boulders where a river leaves them** (`scatter.cpp`, the river's part of "Boulders in the water"; the old line-by-a-bank rule and its switch `VIBE_RIVER_BOULDERS_OLD` were taken out on 2026-12-04): along the channel's world centre line every 6 m, CLUSTERS on the riffles (a key stone 0.45 - 0.9 m with one or two smaller ones lodged against its upstream face and one to three sheltered in its lee; 0.25 - 1.4 m of water) and a line along the TOE of the cut bank on the outside of a bend (0.15 - 1.5 m of water), none in the pools. Log: `[scatter] river boulders by the channel: 13 riffle clusters, 45 cut-bank toes` (home tile). `place_river_boulders` (another session's) is unchanged.
- **The point bars' cobbles** (`rock_formations.cpp place_shore`): the river's current at a waterline cell is the section's (`world_river_channel`: inside of a bend slow, outside fast); on a bar (the inside of a bend) more cobble clumps, more stones per clump, lying further up it.
- **Cut banks are soil** (`terrain_rm_main_light.glsl`, after the bank strip): a steep fresh-water bank up to ~2.4 m over the water is dark moist loam in thin layers, paler toward the turf, with root threads - not the rock scan. **The stream's gravel strip is broken into patches** (~13 m; more on gentle banks; applied after the height blend). **The river's water is clearer**: `wt_river_murk` kValley 0.055 0.105 0.085 at 0.40 /m (was a pea green 0.08 0.11 0.06 at 0.60).
- **API**: `engine/river_channel.h` (no Vulkan): `world_river_channel(x, z, RiverChannel&)` (s, y, W, Dt, P, b, Dm, U, the bridge pool's weight, the level's drop) and `world_river_centre(s, &dir)`. Hooks: `VIBE_TEST_AT_RIVER=<along>,<side>,<up>,<look along>,<look side>,1` (a sixth value 1: along / across the world centre line), `VIBE_LOG_RIVER_SECTION=<s0>,<s1>,<step>` (once: each section's bend, P, W, Dt, Dm, U and the CPU ground across it every 2 m from 26 m right to 26 m left of the flow, against the water - e.g. s 760: the outer bank +0.9, the deepest line -3.1 m 10 m off the centre to the outside, the bar rising out at +22 m).
- **Seen (one look each, 1280 x 720)**: the bend at 696 - 775 m from 25 m up (before / after: a point bar and the water narrowing in the bend; clearer, blue-green water), a riffle at ~1222 m from 1.3 m over the water (rippled water, a sandy bar on the inside), the stream from its bank with the strip forced off (the rule runs). **Cost**: terrain passes in the same views before / after: `terrain_hit` 0.07 / 0.09 ms, `w_terrain_ground` 0.93 / 0.94, `w_terrain_raymarch` 0.31 / 0.32 (bend, 25 m up); 1.13 / 0.97 ms ground at the 40 m view - within noise (other sessions shared the GPU). **NOT seen / not done**: the boulder clusters and toe lines in a close picture (both bank views landed in bank scrub); the cut-bank soil in a picture; the stream's patchy strip from close up (from 30 m up a pale line still runs along both banks - not identified); the stream's own cross-section (it is `water_course`'s and unchanged); undercut banks (a height field cannot overhang: needs meshes); imbricated (tilted) stones (scatter's stones only turn about the vertical); white stroke-like reflections on the pools seen from above (not the foam: `VIBE_RM_SKIP=25165824` shows little white there - the carried normal pattern against the sky); CPU vs GPU water depth not compared after the change (the two are the same formulas).

## Small steps in the stream, chutes and wet banks (2026-12-22)

- **Every step from 0.28 m has a falling sheet** (`fall_sheet.h` `min_drop`, `water_spray.cpp`, `fx_ribbon.frag` kind 14); it was
  only the falls over 1.2 m, the low steps were a bend in the painted surface. A low step's sheet leaves the lip slower and
  breaks up later; it is drawn within 60 m.
- **The water draws out smooth at a lip** (`water_course.glsl` `wc_lip_calm`, CPU `water_course.cpp`): no relief in the last
  metre before a step nor on its face; it comes back over 0.9 m past the foot. In the boil under a fall the local solver's
  height counts for 15 % (`water_relief.glsl`): its cells stood up there as a row of dark spikes.
- **One surface where three reaches meet** (`wc_stream_at` / `wc::at`): beside the joints of a winding stair the blend took two
  segments, and where the second changed the surface jumped by up to 32 cm. The hit's search ended on the jump: holes to the bed,
  torn banks, a green wedge beside a fall. Three segments are blended now, over a width that ends where a fourth begins. The bed is
  carved from the same surface, so its cache has a version (`channel-v3-`, `world.cpp`). Test: "The surface is one piece where three reaches ... meet".
- **A brook's valley side is of one piece** (2026-12-29, `water_course.cpp` `blend_side`, `water_course.glsl` `wc_blend_side`: keep them in step). A black
  crack ran down the hillside inside a bend. Past the water's reach the side was shaped by the one segment holding the point; up the
  slope inside a bend that one changes to another place of the course, with another bank's width: a step of up to 0.9 m. Now every
  segment about as near counts there, by how much further it is; the span grows with the distance from the water, and the level goes over
  to the points' own, so a fall makes no step in the side either. Within the water's reach the bank's width comes blended from the search
  itself (`At::bank`, by how far the point is past the bank seen from each of the three segments; the depth too): the water's edge had hard steps, and
  the bank a tear at the waterline. The drawn ground is the shader's carve plus the difference of two
  grids, so a change on the CPU alone does not show. Test: "the side of a stream's valley has no crack ...".
- **No strip of sky along a steep bank** (2026-12-29, `terrain_rm_main_water.glsl`, the mirror's march): the mirrored ray's search starts half a
  metre up the ray. At a steep bank that point lies in the ground already; the march found the land at distance 0, and 0 was read as "nothing".
  A distance of 0 is a hit, -1 a miss. And the boulders along a brook have a rock's colour in the mirror (their own is in their picture, white
  there), as along the big river and round the lake.
- **Steep chutes** carry more air between their white strands and mirror less (`terrain_rm_main_water.glsl`): the mirror broke
  up into shards on them.
- **A chute's mirror leans with it** (2026-12-22, `terrain_rm_main_water.glsl wt_mean_n`): the Fresnel's masking took the level for the
  mean surface, so on a steep run seen from below facets faced away from the eye: dark patches with a pale rim that looked like dry
  bed (`VIBE_DEBUG_STREAM_EDGE=1` showed water there). Left: a wobbly band where the eye is level with a pool above a low step.
- **The bed seen through the stream at a grazing angle** is bent less where a pixel is longer than the ripples, as at the sea.
- **A steep wet bank, or one seen from below its waterline, does not mirror the sky** (`terrain_rm_main_gi.glsl` `sh_mir`):
  beside a step the film's Fresnel term went to 1 and the bank turned into pale plates.

## The sea's shore and life: seaweed, the tidal zone, the strand line, gulls, fish (2026-12-01)

The owner's "seaweed and more realistic elements of the sea". The reference game paints its coast (a brief read,
notes outside the repo: `dev/cd-shaders/seashore/REPORT.md`): its plants move by the wind only, it has growth on the
submerged bed and no algae above the line, no beach debris rule. The rules here are ours.

- **Placed on the GPU like the grass** (`tuft_place.comp` "THE SEA", `plant_gpu.cpp` kinds 4..8, species 30..34; meshes
  `engine/scatter_sea_meshes.inl`, parts 31..35, each with its own lighter builds for the two far levels): SEA GRASS
  (clumps of strap blades, 0.5 - 6 m down, gentle sand/silt bed, in meadow patches), KELP (stands of 3 curved stems, each with narrow twisted ruffled blades every ~13 cm up its upper part and a gas
  bladder at each blade's base; 1.5 - 16 m down, taller in deeper water - 0.45 x the depth, at most to 0.3 m under the
  surface; on rock: the rock formations' tops or round their foot, steep bed, stony patches; olive-brown, darker toward
  the base, green-gold only seen against the light, rippled edges by a normal pattern - scatter.frag), FISH SHOALS (16 fish
  a mesh, at half the depth of water over 1.4 m - the sea, the river, the lakes), GULLS (circling 7 - 21 m over the beach
  and the shallows, out to 240 m), KELP RAFTS (afloat over 7 m of water, out to 120 m). The SEA GRID: the CPU's sea weight
  and water level (`water_sea_weight`, `water_level_off`, the tide put back each frame) at 20 x 20 nodes 24 m apart round
  the camera, two a vec4 after the kinds' numbers in the parameter buffer; nodes are kept in a toroidal cache and only
  new ones are worked out (`PlantGpuState::sea_cache`). The sea's kinds are not dispatched away from the sea (`sea_near`),
  the fish anywhere. Under water they are not tested against the depth pyramid (it holds the water's surface).
- **Motion** (`shaders/sea_life.glsl`, from `scatter.vert`): the weed sways with the waves' ORBITAL motion, not the
  wind - linear wave theory at the bed, `xi = H/2 cosh(k zb) / sinh(k d) sin(k x - w t)`, the surf's height for the wind
  (0.013 W^2, 0.35 - 1.8 m, never over 0.78 d), period 5 - 11 s, plus a wind sea of a third of it; the plant faces the
  shore (placement turns it up the bed's slope) and its stem bends as a circular arc (length kept), tips fluttering with
  the flow. Fish mill round a wandering centre, tails beating; gulls bank round their circle, gliding with bursts of wing
  beats; rafts ride the sea's level + the wind sea's FFT cascades at the vertex (`u_ww_disp`, binding 52) + the swell at
  the eye (`water_swell.x`). The clock is `anim_time_` (`VIBE_TEST_ANIM_TIME` holds it).
- **Seen through the water**: the water draws an object in it by its stochastic cut-out, finding it in the pre-pass depth
  (`terrain_rm_main_water.glsl wt_ob_t`). So sea grass, kelp, fish and rafts are also drawn into the DEPTH PRE-PASS
  (`plant_gpu.cpp draw_sea_life_depth`, from `render_world_depth_pass`): scatter.vert with the colour pass's push
  constants, `shaders/sea_life_depth.frag`, no colour. Shading (`scatter.frag`, parts 31..35): weed lit as leaves
  (material 2), the bed's tint by depth and a little light lost on the way down; fish countershaded, gulls white / grey /
  black tips.
- **The tidal zone on rock** (`shaders/shore_tidal.glsl sw_tidal`, from `cube.frag` - every mesh but people and cars - and
  `scatter.frag`'s stones; kept out of `shore_wet.glsl` so the terrain's shaders do not change): by the height over the
  sea's MEAN level - wrack (-0.6..0.45 m, olive-brown lumps, glossy), green weed patches (0.1..0.7, upward faces),
  barnacles and limpets (0.3..1.3, a speckle of dots on the dominant axis plane, tile-periodic, faded to its mean where a
  dot is under ~2 px), black lichen (1.1..2.2), orange lichen blots (2..4); wet and dark under the high-water line; ROCK
  POOLS on up-facing rock in the splash zone where the material is low and a noise high (dark water, a mirror, a green
  rim). The open sea's weight there is the cheap one (1350 - 1750 m from home; any coast of a far chart). It is laid on
  BEFORE the water's own rules (wet band, growth, tint by depth), so its bands under the surface are tinted like the rest;
  and with the shore's detail on, those rules take the SEA's level at the sea (the datum - 1 m + the tide; they took the
  datum, so sea rocks were wet, mossy and tinted a metre above the water). The black lichen is a patchy, ragged zone of
  very dark grey-brown, the green weed dark olive-emerald tufts (second look, 2026-12-01).
- **The strand line** (`tuft_place.comp` THE STRAND LINE, in the small debris; debris kinds 8..10 = species 27..29 =
  parts 28..30 in `scatter_debris_meshes.inl`): along the high-water mark (1.15 m +- 0.3 over the sea's mean level, a
  wandering line), heaps of washed-up wrack in clumps with driftwood among them; shells (and a mussel) on the beach below
  it. The debris' "under water" test now takes the water's own level there (the sea stands 1 m under the datum).
- **Under water** (`compose.frag`, the underwater block): suspended sediment - world-fixed motes in slabs 0.45 m apart
  across the view's main axis, 1 - 3 mm, drifting and sinking slowly, lit by the water's forward-scattered light, the
  first ~5 m. The light shafts and caustics were there before.
- **Already there, not changed**: wet dark sand behind the swash and its glossy retreating sheet, the foam line riding
  the swash and the foam left at its mark (`shore_wet.glsl` / `terrain_rm_main_water.glsl`), growth on the submerged bed.
- **Switches**: `VIBE_NO_SEAWEED=1` (sea grass, kelp, rafts), `VIBE_NO_SHORE_DETAIL=1` (tidal zone, rock pools: water_wet
  bit 131072; the strand line), `VIBE_NO_SEA_LIFE=1` (fish, gulls, the sediment motes). `VIBE_LOG_SEA_LIFE=1`: the sea
  grid every 120 frames. `VIBE_SKIP_SP` now takes a 64-bit mask (species 30..34 are bits 30..34). `VIBE_TEST_FISH=<share>`
  (keep that share of the shoals' candidates, default 0.008: shoals all round a test camera), `VIBE_TEST_KELP=1` (kelp on
  any bed of its depth). Test views: under water `1750 16.5 552` yaw 1.571; the skerry's tidal bands from `1757 21.5 586`
  yaw 1.97 pitch -0.08 (sea rocks' places: `VIBE_LOG_SEA_ROCKS=1`).

## The heath: red and purple grassland by the dirt tracks (2026-12-06)

- **What it is.** Three plant kinds on the GPU grass path (`tuft_place.comp` kinds 10..12 in `nature/plant_gpu.cpp`):
  **plume grass** (species 35, `build_plume_grass`: green leaves and thin stalks ending in an airy seed head, drawn as
  filaments by `scatter.frag` part 11, lit from behind in low sun), **heather** (species 36, `build_heather`: low
  cushions of sprigs with bells, part 12; they cast into the near grass shadow map) and **rusty tussocks** (the long
  tuft's mesh, species 15, in rust and straw). No new assets: the meshes are built in `scatter_plant_meshes.inl`.
- **Where: one rule, twice.** `shaders/heath_region.glsl` = `src/engine/heath.h` (KEEP IN STEP; tests `[heath]`,
  `tests/test_heath.cpp`). `heath_open` first checks the authored regions along the
  hill track to 60 m from its line, the showpiece hillside inside and round the track's loop (centre 1052, 126),
  a sweep east of the pull-out, the pull-out; the race track's infield and surroundings. `heath_cover` cuts DRIFTS AND
  BANDS out of that with a warped noise (not a carpet), more on slopes and sunny faces, none near water, on steep
  ground or above 76 - 86 m. The track's own bed and cut banks stay bare (the grass masks exclude the works).
- **Colour.** `heath_clump_colour`: per clump wine red -> magenta -> violet (a slow noise gives a drift zones of one
  shade), a tenth bleached straw / spent brown. A heath clump carries its own colour: the placement adds 2 to the
  record's blue, `scatter.vert` moves that flag into the dissolve value (> 1.5), and `scatter.frag` then skips the
  green ground-hue step.
- **The grass in it, and from afar.** With the heath in reach (`P_PICK.z`) the turf drops 72 % of its candidates
  inside a drift and turns russet; the far turf drops all. `terrain_rm_main_light.glsl` gives the ground under a
  drift the heath's colour (dark soil close by, from 75 m the colour the planted heath has - "The heath from afar" below), so a purple hillside reads from
  any distance and nothing appears as the clumps (range 110 - 150 m, thinned as the meadow is) come in.
- **Cost.** Density follows the grass quality setting. `dispatch_distance` limits placement to nearby authored
  regions and wild stands. The GPU markers are `c_place_heath` and `w_g_heath`. `VIBE_LOG_GRASS` counts plumes and heather.
- **Hooks.** `VIBE_NO_HEATH=1` (none of it; rides to the terrain shader as `flower_field[3].w = -1`),
  `VIBE_PLANT_SKIP` bit 256 (do not draw species 35 / 36).

### A hosted place's own heath

`heath` lines in a `place.pkg` ([hosting-a-sector.md](hosting-a-sector.md)) add ribbons of it round that place: `PackagesSys::pkg_heath()` puts the nearest place's into `heath::place_rows()`,
`scene.heath_place` and the plant table (`tuft_place.comp` reads them there, `HEATH_PLACE`). They close further than the wild heath (`kPlaceFull`) and lie at the violet end of its
colours (`place_hue`, `place_colour`). A place without them costs one comparison.

### Wild heath

Outside the tracks and the airfield, [wild_heath.glsl](../../shaders/wild_heath.glsl) selects about one in
six 384 m cells by hashing signed world coordinates. Each selected cell contains one offset, rotated oval.
The offset plus the longest radius stays below half the cell width, so the shaders only evaluate the current
cell. The CPU checks its eight neighbours too, once per placement pass, to include plants visible across edges.

The centre uses the race infield's 0.78 weight. The existing drifts, slope, water, snow and grass masks
determine which parts actually bloom. The `[heath][wild]` test checks the seed against the existing tracks,
airfield, flower fields and coastal grass. Recheck those clearances if a field moves or the seed changes.

### The heath, second pass (2026-12-06): cards, a fringe, the race track kept clear

The owner's look at the first pass: close up the heather was a fan of blades, the drifts ended in a line, and the
race track's dressing stood in it.
- **Cards.** `assets/foliage/heath_cards.png` (1024 x 512, four 256 x 512 cards: two heather sprays, two plume heads;
  R = flower, G = leaf, B = brightness, A = cover) is painted by `tools/foliage/make_heath_cards.py` (numpy, run in
  Blender: `blender -b --python tools/foliage/make_heath_cards.py [-- <preview folder>]`). It also writes
  `shaders/heath_cards_cut.glsl`: for every mip the cut that leaves as much of the card standing as the full picture
  cut at one half, so a far spray neither thins away nor closes into a slab; past mip 5 the pixel is kept by the
  card's mean cover and the per-frame dissolve noise. The plume's edge is always thinned by that noise (hairs).
  A release must ship the png. No texture slot was free: `world_textures.cpp` makes slot 18 (`kTexPlant`, read only by
  `scatter.frag`) a 1024 x 1024 atlas - the leaf | petal atlas in the upper half (its reads are scaled by 0.498),
  the cards in the lower half.
- **Meshes** (`scatter_plant_meshes.inl`). Heather: 16 sprays as cards whose outline is the spray's (narrow foot), the
  inner 8 crossed, the middle upright and tallest, the rim shorter and leaning out - a cushion; flowers are on the
  card's upper half, scale leaves and wood below. Plume grass: 13 stalks 0.9 - 1.25 m with a spindle-shaped head card
  from `ScatterSet::kPlumeHead` (0.58) up, every other one crossed, 13 leaves; more of them and in tighter groups
  (`plant_gpu.cpp`). Seen toward a low sun the heads go pale pink-gold (an albedo boost in `scatter.frag`: the
  G-buffer has no lobe for light coming through).
- **The fringe** (`heath_thin` / `heath_want` / `heath_size` / `heath_turf_drop` / `heath_ground`, both twins). The
  drift's band is wider, the cover is thinned by the grass mask averaged over 9 taps within 4 m (no line at a verge),
  and in the fringe the clumps are fewer and smaller, a tenth of the heather strays out as outliers, the turf stays
  and the ground keeps its grass colour until the cover is real. `tuft_place.comp` and `terrain_rm_main_light.glsl`
  use the same functions, so clumps and ground colour end together.
- **The race track.** `heath_race_clear`: nothing within 21 m of the lap's line (`kHeathRace` = the points of
  `levels/city/world/home.track`; all of it from 32 m), nor on the access road, the paddock and the hairpin's infield.
  Tests `[heath][track]` hold the table against the file and the cover at 0 on every dressed object.
- **Cost** at (1012, 58.8, 158) yaw 0.72, 1280 x 720 at half render scale: `w_g_heath` 0.40 -> 0.30 ms,
  `c_place_heath` 0.05 -> 0.08 ms.

### The heath from afar (2026-12-07): the ground has the colour of the planted heath

The owner: "the purple grass - make sure the colour of the ground is the same as where the grass fades with
distance". The far ground was painted in the clumps' own ALBEDO (`heath_clump_colour` x 0.70). A cushion shades
itself (its inside, its far side, the gaps between sprays) and flat ground does not, so the ground alone came out a
quarter brighter and pinker than the heath that stands on it: a pale magenta wash from where the heather thins and
ends (range 110 m), seen best from a height.
- **Measured, not guessed.** One view (1012, 99, 158, yaw 0.72, pitch -0.38, noon) drawn twice - with the plants and
  with species 35 / 36 left out (`VIBE_SKIP_SP=103079215104`) - and the mean colour (gamma removed) of the same heath
  pixels compared: plants / ground = 0.79, 0.88, 0.75; after a first correction 0.88, 0.97, 0.84. Their product is
  `kHeathFarLit` (`heath_region.glsl`) = 0.63, 0.82, 0.57, which `terrain_rm_main_light.glsl` THE HEATH multiplies
  the far colour by. Further out only the plume grass stands (to 150 m) and its pale heads lift the mean over the
  bare ground by 1.17, 1.40, 1.10: the ground takes that over (`kHeathPlumeLift`) from 118 to 150 m, as the last of
  them dissolve.
- **Not a flat sheet.** While a pixel resolves them (to 70 m, gone by 260 m) the ground has a metre's grain of light
  and dark, mean 1 - the cushions' own contrast - so it does not lie smooth beside the last plants.
- **What it holds for.** The factor is on the albedo, so the time of day and the weather light both alike; the heath
  has no seasonal colour of its own (snow ends it, the same rule for plants and ground). Not matched: the plume
  heads' glow toward a low sun (`scatter.frag`, plants only) - against the evening light the planted heath is
  paler than the ground beyond it.
- **RULE**: change a clump's colours, cards, density or shading -> measure again (the two runs above) and set
  `kHeathFarLit` / `kHeathPlumeLift`. Cost: one more noise read per heath pixel, nothing elsewhere.

### The heath on the airfield's hills (2026-12-07)

The owner: "around the airfield also make purple grass like at the dirt road. it's nice. the grass goes higher altitude
than the green one." Drawn BY HAND as the hill track's regions are (the owner's choice: no placement rule) - a third
box in `heath_open` (`kHeathAirBox` = `heath.h kBoxAir`, x -80 .. 1530, z -800 .. -20), `heath_air_region` /
`heath_air_open` = `air_region` / `air_open` (KEEP IN STEP; tests `[heath][airfield]`):
- **Where.** A band along the foot of the northern hills (`kHeathAirN`: behind the runway, round the base's north
  side), a band on the southern slope under the saddle (`kHeathAirS`), blobs on the big hill's lower flank north of the
  hangar, on the saddle either side of the plane spotters' viewpoint, on the far side of the valley east of it, on
  the hill at the runway's west end and on the knoll east of the base. Frayed by noise as the hill track's verges are.
  The hills' lower slopes are banks of 30 - 40 degrees (the terrace's cut slopes, the saddle's face): here heath stands
  on ground to ~40 degrees (`steep` 0.18 - 0.26 instead of 0.13 - 0.20), or there was hardly any.
- **Kept clear** (`heath_air_clear`): the airfield's terrace (`engine/airfield.h kTerrace` - every runway, taxiway,
  apron, road, car park and floor lies on it) with a frayed margin of 5 - 36 m (11 - 30 m, +- 6 m of noise), the viewpoint's gravel
  (`levels/city/places/spotting/spotting.places`) by 8 - 18 m, and a fade toward the box's sides. On top of that the masks
  every grass reads (the home tile's lawn, the near ground's bake beyond it: `airfield::grass_free`, place
  footprints, roads) cut the plants beyond the home tile. ON the home tile (the runway's western two thirds) the
  lawn's mask is a patchy noise (half its texels 0 there) that the other regions follow; these do not - the plants
  (`tuft_place.comp`: `grows`, the fringe's mask average) and the ground (`terrain_rm_main_light.glsl`) skip it in
  the box, so a drawn drift is not cut into holes; nothing built on the home tile lies in the box off the terrace.
  Tests hold the rectangles against `airfield.h` and the package, and the cover at 0 on and 5 m round the terrace
  and the viewpoint.
- **Higher than the green; the snow gives way.** The other regions stop at 76 - 86 m; these go on to 112 - 122 m,
  so the snow ends them, not a cap. But round the airfield the snow line (`snow_line_start`, 60 - 96 m by noise and
  aspect) lay at 65 - 75 m, right at the terrace's edge: the hills were white from the cut slopes' foot (picture
  `heathaf_air_before`) and the first try left only a few purple specks. So where these regions are drawn the snow
  starts up to 22 m higher (`heath_snow_lift` = `heath.h snow_lift`, smooth in x, z - the regions' outline, not
  the drifts - 0 outside the box and at its sides): added to the ground material's snow line and its mask's top
  (`terrain_rm_shading_helpers.glsl getMaterial`, which also moves its grass-by-altitude yellowing), the placement's
  (`tuft_place.comp` step 4) and the heath ground's (`terrain_rm_main_light.glsl` THE HEATH). The green grass still
  ends at 52 - 70 m (beyond the home tile) / 55 - 75 m (in it), so the slopes go green -> heath -> snow.
  (2026-12-10: the lift is gone - the summer snow line is a real one now, far over the heath: `shaders/snow_line.glsl`,
  "Visual tour fixes, terr2".)
  Nothing else reads the lifted line (rock formations' and trees' snow, winter's snow sheet: unchanged).
- **Cost** (RTX 4080, 1280 x 720, render scale 0.5, `VIBE_PROF_ALWAYS=1`, the last four gpu-passes lines of a run,
  other sessions on the machine): standing on the runway's north edge looking at the drifts (`500 76.5 -395`, yaw 0):
  `c_place_heath` 0.06 - 0.09 ms, `w_g_heath` 0.10 - 0.14 ms (none with `VIBE_NO_HEATH=1`), `w_terrain_ground` the
  same (1.05 against 1.15). The ground pays for the regions where it sees them: from 300 m over the field (`780 370
  -40`, pitch -0.75) `w_terrain_ground` 4.08 - 4.13 -> 4.50 - 4.58 ms (the snow line's lift and the heath's colour
  are worked out for every ground pixel in the box: 13 segments and a few noises); the viewpoint 1.53 -> 1.62 ms,
  the apron 0.92 -> 0.98 ms. Pictures `build/trshot/heathaf_{apron,spot,air}_{before,after}.png`, `heathaf_nslope_after`.

### More of the plume grass, and small stones on bare ground (2026-12-24)

The owner: the long light purple grass by the dirt tracks "is not part of procedural terrain ... i want to see more of
it"; "the parts of terrain with no green, so rocky sand, need to have much more smaller rocks, blended in the terrain".
- **Stands by rule** (`shaders/wild_heath.glsl`): over half of the 384 m cells have one (one in six before), broader.
  `kWildHeathMay` says which cells near home may: clear of every place, meadow, track and the coast's grass. A new
  place in a stand fails `[heath][wild]`; `vibe_tests "[.heathmask]"` prints the new list. None in woods or on lawns.
- **Height**: `heath_alt`, 108 - 134 m (76 - 86 m before); the volcano's land 52 - 70 m. Near half of a heath is plume grass.
- **Stony from where the green ends** (`shaders/stony_land.glsl`, 55 - 79 m of height; 87 - 129 m before): the scree on
  the ground, the stone carpet and the turf that gives way follow it. The carpet is denser there and on the home tile's bare patches.
- **Stones on soil** are lifted by up to 5.5 cm (a share of their size): the drawn soil is raised by the screen-space
  displacement and nine in ten lay under it. A cut track's banks are read from the road field's texels as the shader does (`highway.cpp`
  `ground_but`), and its raw earth lets the scree show through in patches.
- **Cost** (3440 x 1369, six views): the frame's GPU sum 14.9 -> 15.5 ms.

## Grass by altitude: yellower toward the snow, fresh by the stream (2026-12-06)

The owner: "a bit more variation in grass colour depending how high we are. Near the snow border grass should be a
bit more yellow. But not near rivers."
- **The rule** (`shaders/scene_ubo.glsl` `snow_line_start` / `grass_alt_dry` / `grass_alt_tint` = `src/engine/grass_colour.h`,
  KEEP IN STEP; tests `[grasscolour]`, `tests/test_grass_colour.cpp`). Dryness rises over the 32 m of height below a
  point 4 m under where the snow starts HERE - the ground's own snow line (60 - 80 m by the snow's slow noise, up to
  16 m lower on a north face and higher on a south face) -, the height shifted +- 7 m by a slow noise so there is no
  contour line. Within 10 m of the stream's line it is 0 (all of it again from 42 m), and within 1.5 m over the
  water's level. The tint goes half way at most toward an olive straw of about the same brightness.
- **Where it is applied.** The ground near, far and baked: `getMaterial` (`terrain_rm_shading_helpers.glsl`; the snow
  mask now starts at the same `snow_line_start`). Every GPU-placed grass clump: `tuft_place.comp` packs the clump's
  snow line (metres over 40) into the whole part of the instance's green, `scatter.vert` unpacks it and works out one
  dryness per clump (`vDry`, location 12), `scatter.frag` tints the blade and the ground colour it blends to at its
  foot. Debris and the sea's life carry no line (their green is plain). Below `line - 43.5` m the function returns
  before any noise or stream read.
- **Cost** at (1012, 58.8, 158) yaw 0.72: the grass passes moved within the run-to-run noise (`w_g_turf` 0.34 before,
  0.40 - 0.48 after over three samples; the same view read 0.45 earlier the same day). Not separated further.

## Water round (2026-12-08, agent "water"): the river's racing waves, the beach's breakers, tyre-mark relief

- **The river's waves raced sideways (2026-12-08; the owner: "a wave effect that is moving super quickly ... sideways ... not
  always like that. it changes over time. the direction too")**. THE CAUSE: a KILOMETRE LEVER. The river's and the stream's
  wind-sea cascades (`water_waves.glsl ww_fft_slope_flow`) are laid in the course's frame - metres down the WHOLE course, 1 - 2 km
  on the lower river - and that frame was turned onto the LIVE wind's axis (`scene.water_wind.xy`), which veers all the time
  (`environment.cpp water_wind_now`: up to 0.01 rad/s, the rate itself swinging and changing sign over minutes). Turning a point
  1.5 km from the frame's origin by 0.01 rad/s moves it 15 m/s: the ripples slid sideways across the water, faster, slower, one
  way then the other. Not the clock (`anim_time_` wraps at 3600 s; every phase that uses it has a period that divides 3600, and
  its float spacing there is 0.2 ms). THE SAME BUG elsewhere, fixed with it: the sea's swell (`terrain_rm_water.glsl wt_swell` +
  its CPU twin `water_fx.cpp water_swell_height` - 3 km out at the beach: up to 30 m/s sideways, its crests reversing), the
  lakes' wave trains (`waterNormal`), the sea's slicks and wind rows (`terrain_rm_main_water.glsl`). THE FIX: those patterns are
  laid along `kWaterAxis` (`scene_ubo.glsl`; CPU twin in `water_fx.cpp`), FIXED - the wind's mean way, 0.337 rad. The FFT
  spectrum still follows the live wind (it rotates amplitudes of fixed wave vectors: no lever), so the river's waves run within the
  veer (~+-25 degrees) of the current. Pure translations (`water_drift`, the wind summed over time) were never a problem.
  RULE: never turn a world-anchored pattern by a time-varying angle - a slow veer about a far origin is fast motion.
  Hook: `VIBE_TEST_ANIM_FROM=<s>` - the animation clock reads that at the first frame and runs on (a long play without playing;
  1900 lands on the veer's fastest minute). Pictures: `build/trshot/water_river_before/after.png` + `.mp4` (t = 1900 - 1940 s).
- **The beach's breakers: sets, crests that end, a break that peels (2026-12-08; the owner at the beach bar: "sometimes waves
  connect suddenly over a wide area. also the sides have a hard border. make it really like the reference game")**. THE CAUSE:
  `water_surf.glsl su_at` ran every front as ONE crest along the whole coast at the same height (only the four fronts' 0.6 - 1
  pick varied it), and a front's place, shoaling and break go by the depth - on the bay's even 1 in 20 slope the depth is the
  same all along the beach, so a front rose out of the sea and broke along its whole length in the same instant, and ended
  where the shelf sank away (`beach_shore.glsl`'s end blend), along a line. THE FIX (`su_wave`, `su_deep_k`, `SuPl`):
  waves arrive every 5 s in sets of seven. The wave index is `4 * n - j` for cycle `n` and slot `j`. The set scales
  the wave height by 0.55 to 1.15. Each wave samples a different offset of the same 90 m noise field along the coast.
  Long crests give way to short segments during a lull. Each crest tapers to 30% over 20 to 40 m. Its outer edge
  ranges from 0.8 to 1.2 times the zone's width. The height along a crest varies, so it breaks first where it is
  highest (deeper water) and the break runs along the crest toward its ends - it PEELS (no code for the peel: it is the
  breaking rule on an uneven crest). Small waves (crest ends, lulls) break with little white (`ws`); the deep water's limit
  for fronts wanders 0.7 - 1.3 along the coast (no straight end). All per-wave numbers are made ONCE a pixel in `su_place`
  (a struct `SuPl` now; every caller passes the same clock, `scene.water_params.w`) - the hit's search calls `su_at` many
  times a pixel. CPU twin moved to `engine/surf_wave.h` (`surf::eta`; `water_fx.cpp surf_eta` calls it), tests
  `tests/test_surf.cpp` `[water]` (crests end, sets, the break's place differs by > 8 m along a crest, the deep limit wanders,
  finite / none off the zone). COST (1280 x 720, RTX 4080, the bay view): the whole surf 0.15 ms of the water pass + 0.03 of
  the hit + 0.02 of the sea's grid (against `VIBE_NO_SURF=1`); the old surf was not measured in the same view.
  Pictures: `build/trshot/water_beach_before_*.png` / `water_beach_after_*.png`, clips `water_beach_before.mp4` /
  `water_beach_after.mp4` (15 s, real time). NOT DONE: the crests are still straight where the bed is (an even slope gives
  straight depth lines - no bar or rip channel in the bay's bed); the dark strip of wet sand under the swash at the waterline
  is as before; foam does not drift along the beach (no longshore current); the reference game's look was not compared side
  by side.
- **Breaking waves and draining sand (2026-12-17)**. The [coastal demo](https://github.com/wlejon/broworkshop/tree/5c7b04aefbfa30a3ce3a7cb999fab0ae5156c3e6/demos/shore)
  moves foam through a [shallow-water grid](https://github.com/wlejon/broworkshop/blob/5c7b04aefbfa30a3ce3a7cb999fab0ae5156c3e6/lib/nature/shaders/surf.bk)
  and distinguishes a recently exposed [film of water](https://github.com/wlejon/broworkshop/blob/5c7b04aefbfa30a3ce3a7cb999fab0ae5156c3e6/demos/shore/shaders/ground.bk)
  from damp sand. Vibe keeps the offshore FFT, analytic surf and local wake solver. We use the distance behind
  the strongest front and its height to approximate its [rolling whitewater](https://github.com/wlejon/broworkshop/blob/5c7b04aefbfa30a3ce3a7cb999fab0ae5156c3e6/lib/nature/shaders/sea.bk#L102-L129)
  without a persistent grid over every beach. This does not simulate longshore transport.
  The four slots use positive phase offsets, so the arrival index is `4 * n - j`. Both `su_at` and `surf::eta`
  fade the last shoulder of the broken wave over 1.6 s as its wash runs inland. The wave pushes up to 16 cm of
  water ahead of the advancing sheet. Foam on the thin edge has its own depth fade. Applying the normal 8 cm
  fade to it again in the final bed blend would hide it. The wet sand uses the retreat time of this wave and
  the preceding cycle. Its sky reflection fades over four seconds.
  The grid, intersection search, water normals and wet sand sample the beach slope over two metres using
  `terrain_bed_lod`. The real terrain still clips the sheet. Camera-dependent rills and 3 cm sand ripples
  affect this contact, but the wave direction and speed depend on the underlying bed. To check the wash
  in motion, use `VIBE_SHOT_CLOCK=1 VIBE_TEST_ANIM_FROM=0` and the view `2071.4,21.5,2694,0.87,-0.16`
  with `VIBE_TEST_WATER_WIND=10.7,180`. The surf tests use the `[water]` tag.
- **Tyre marks: no displacement popping in (2026-12-08; the owner: "the tire marks in dirt have displacement with a too-close
  distance cut-off. you see it popping in")**. THE CAUSE (`terrain_rm_pebbles.glsl track_soil`): the ruts' RELIEF (the berms
  the screen-space displacement draws; it can only raise ground) exists only in the fine window round the eye (64 m, so
  32 m ahead along an axis); beyond it the world's tiles gave the rut as a DEPTH (negative), which the displacement cannot draw,
  and the handover was 2 m wide - the berms stood up out of flat ground as the window came near. THE FIX: the tiles give the
  same shape as the fine window (`track_rim.comp`'s gain x max(blur(depth) - depth, 0); the blur from a ring of four taps 30 cm
  round the place, the tiles' 25 cm texels bilinear), only in a marked tile within 96 m of the eye; the handover is 8 m wide.
  The ruts now fade with the displacement itself (full to 36 m, none at 48 m: `kSsdmReach`, ssdm.cpp). Hook
  `VIBE_TEST_TRACKS_AHEAD=<m>` puts `VIBE_TEST_TRACKS`'s made-up car further ahead (34: its ring crosses the window's edge).
  Pictures: `water_marks_before/after.png`, `water_marks_compare.png` (top before, bottom after: the far arc of the ring
  now has its berms). Cost: the ground pass 0.28 ms in that view, the extra taps only on marked tiles beyond the window (not
  isolated). Not checked: a real drive with the chase camera; the displacement's own 36 - 48 m fade is unchanged.

## Streams as data: small rivers into the big river (2026-12-10)

The owner: "a few more small rivers flowing into the big river". The one stream (`water_course.cpp build_stream`, its guide line in code) became **courses read from the level's data**: `levels/city/world/home.streams` (format at its top; `wc::parse_courses`, laid out by `wc::build_streams` in `world.cpp`). Four courses now: `castle_brook` (the old stream, same numbers), `south_glen`, `west_brook`, `east_beck`.

- **How they are packed.** All courses' points lie one after the other in the one `wc::Course` (`stream()`), each with a `wc::Run` (first / last point, first box / boxes, depth at spring and mouth, the union of its boxes). A box of 8 segments never holds two courses. Scene block (`scene_ubo.glsl`): `stream_info.w` = courses, `stream_course[8]` (each course's box), `stream_crange[8]` (first, last point, first box, boxes), `stream_cdepth[8]`, `stream_box[64]`, `stream_pts[512]` (+7296 bytes). Every rule that looked at a neighbour point (`k - 1`, `k + 2`), the spring (`k <= 0`), the mouth (`pts[n - 1]`) or `k / (n - 1)` now takes the course's own range: `wc_range` / `WcAt.rng` in the shaders, `wc::run_of` / `At.first, last` on the CPU. A loop over points skips the step from one course's mouth to the next one's spring: `wc::joined(c, k)` (scatter, rock formations, boulders, the falls' mist and spray, the map, the logs). The look-up (`wc_stream_at`, `stream_line_d2` for snow and dry grass) tests each course's box first: away from all of them a height costs one box test per course (it was 16 box tests).
- **Where they run** (laid out from a height dump, `VIBE_DUMP_HEIGHTS`, and the ground's own drainage: every 8 m cell to its lowest neighbour after filling the hollows, the main stem of each large catchment that reaches the river): `south_glen` (-100, 864) -> (422, 636), 749 m, 45 -> 20.6 m, into the river from the south just west of the castle lane's bridge; `west_brook` (-220, 632) -> (27, 331), 466 m, from 66 m, into the river from the west 40 m below the stone bridge; `east_beck` (404, 32) -> (102, 87), 335 m, from 110 m, a steep sheet into the river's first reach below the castle. 4 - 10 m wide (`width`), 0.35 - 0.9 m deep (`depth`). No road crosses any (the lane is on the other bank at each mouth): `world.cpp` logs per course whether a road comes within its banks (`[stream] course N ...`).
- **What follows by itself**: the channel cut into the formula (CPU grid in the home tile, `rm_world_h` on the GPU), its water found by the hit pass (also from the air and with the air bake: the bake hashes the points), the surface falling to the river's level at the mouth and the confluence's blend (`wt_stream_share`, now at the nearest mouth), the current's direction and speed, stones, wet shores, no trees (`world_props.cpp`), no grass (lawn mask, `ScatterParams::blocked`), no snow along its line.
- **Test hooks**: `VIBE_TEST_VIEWS` takes `S<course>,<along>,<side>,<up>,<look along>,<look side>` (negative along: from the mouth) and `VIBE_TEST_VIEWS_SHOT=<path.png>` takes a picture per view; `VIBE_TEST_AT_STREAM` a sixth value (the course). Tests `[water]`: the file is read, two courses laid over a test valley (a stream point: on its line, its own depth, flowing downhill, carved under the surface; nothing between the valleys).
- **Measured** (RTX 4080, 1280 x 720, `gperf_ab2_shot_fly3.cfg`; ONE run): 300 m over `south_glen`: terrain_hit 8.48, ground 1.73, water 0.70 ms; an earlier run at the fly3 view (2026-12-09, same settings): 7.61 / 1.70 / 0.92. My own fly3 numbers came while the split terrain shaders still compiled (one-draw fallback, 11.2 ms) and do not count. Not checked: the far view beyond the march (the stream is not in `compose.frag`'s far field - nor was the old one), night, winter, a stream seen from a car, the minimap.

## The station river (2026-12-24)

**2026-12-25, a new round (the owner: "it should not have waterfalls at the end. it should be deeper carved and gradually get higher till where it
starts").** What the text below says of falls in the main run and in the gorge is how it was. Now:
- **The main run has no fall.** It climbs evenly from the bay to where the arms join (y 19.6 to 71 over 9.4 km), so the lower half lies up to 60 m deep
  in the hills and some 30 m under Northbank's circuit. The falls are the two arms', in the mountains. `tools/dev/river_grade.pl` laid the heights (its
  KEY table) and moved the course up to 54 m off the circuit's start straight, so that the deeper valley takes nothing off the track. After a change:
  `vibe_roadbake`; `vibe_roadbake --baked --rivers --at <points>` prints the ground with the valleys cut. Tests: `[station_river]`.
- **Falling water has one pattern**, `shaders/falling_water.glsl` (the curtain in `fx_ribbon.frag` kind 14, the chutes in `terrain_rm_main_water.glsl`):
  water torn at every size from 0.9 m down to 3 cm (2026-12-31; a size finer than a pixel is left out), changed over by the falling speed so that nothing is
  drawn out into a stripe, sides that thin and come apart over a metre and more. White water scatters the light in itself: its normal follows the pattern
  only a quarter as much as clear water's, or the whole fall is satin. The hash is on whole numbers: a `fract` one gave two neighbouring cells different
  corners on the card, and the fall had level cuts through it. `tools/water/fall_preview.cpp` draws it without the game.
- **A fall's edge is not a ruler** (2026-12-31). Over 1.2 m of drop the lip sags into notches, up to 0.45 m in a brook and 0.6 m in a river: `lip_dip` in
  `water_course.cpp`, `wc_fall_lip` in `water_course.glsl` (keep in step), and the thrown sheet starts from the same number (`wc::lip_sag`). In a brook one
  or two broad boulders stand in the edge (`rock_formations.cpp place_stream_boulders`; a wider one goes under a boulder that does not reach the bed). The
  sheet has a gap behind them that closes toward the foot, and a rock in a fall has no wake (`pier_current`). `clear_fall_beds` cuts the bed 0.32 m clear
  of the face, 1.25 m at most. A river's chute is white by how far down it the water is, not by the slope alone: on the level treads of its ledges the
  white stopped, pale lines right across the fall (`wt_chute`). `VIBE_LOG_SPRAY=1` names every sheet and its width.
- **The water's own face behind a sheet is lit as the sheet** (2026-12-31). What a sheet leaves bare of it used to be a tilted mirror or a flat pale
  piece. A brook's low steps have the falling look from 0.2 - 0.34 m of drop up, as their sheets do (`wfall`), and mirror nothing over the whole face; the
  pattern lies along the lip for every kind of fall (one block, `fall_water`). A brook's face is lit by the way the water goes (`wt_rope_n`), not by the way
  each bend of the lip faces, and with half the sheet's contrast (`wt_rope_sh`): the picture's smoothing draws this layer out, not the sheet before it. A
  low step is clear green over its lip and white at its foot, and its sheet is whole (it falls too short to tear; its thin places are clear water, no
  holes on to the pool behind). The boil at the foot has bright heads and grey hollows (`wt_boil`, `wt_boil_n`).
  `fx_ribbon.frag` kind 14: the sheet's light goes over from its outer to its inner side instead of turning over along a line, and the foam cushion is
  thicker where it is looked through at a flat angle. Cost: nothing on running water, 0.2 ms of the frame with falls across the picture.
  `VIBE_NO_CURTAIN=1` shows the face without its sheets.
- **The grooves of fast water have round crests** (2026-12-31, "FLOW LINES" in `terrain_rm_main_water.glsl`). Their slope went by a sign alone: the surface
  tipped over within a pixel, and every groove was a hard line through the sun's glitter on the pools below the falls.
- **Bushes with ordinary leaves are bare in winter** (2026-12-31), as the leaf trees are: `engine/veg_rt_slots.h` `sheds()`, the same rule in `veg.vert`.
  Holly, gorse, juniper, dwarf pine and a garden's bushes stay green. The traced shapes follow (`winter_shape`), so shadows and mirrors match.
- **Two ends of a segment that must hold.** At the foot the slope fades out with the face, and the falling look ends by the height over the pool, or both run on
  over the level water as a band with ruled edges. The place along a segment stays under 1: at 1 its number was the next segment's.
- **A small step in the water's surface is a wall of water** (`terrain_rm_main_hit.glsl`). Beside a rock in a fall the surface jumps by a few centimetres. The
  search ends on such a jump, and used to go on to the level over the bed: the upper pool drawn through the fall as thin dark lines. Under 0.6 m the ray
  now stops there.
- **The water is looked for along the eye's own ray** (2026-12-31, `terrain_rm_main_hit.glsl` `rd_eye`, `wt_ground`). `rm_patch_hit` bends the ray on to the
  ground it draws, up to 30 cm off the mesh. The water before that ground was searched along the bent ray and shaded along the straight one: every rock of
  the bed stood in the water's shape - glass spikes at a fall's foot, false ripples in a still pool. What is searched after the ground takes `rd_eye`; the
  straight ray runs to the ground's height or to the mesh, whichever is farther.
- **Foam lace** (`terrain_rm_water.glsl` `wt_foam_lace_at`, the shores' too): bubbles of very different size (a radius each, so a wall is an arc), bent by two
  noises, walls that swell, thin out and break, small bubbles by the walls only. Cells of one size with straight walls were a net laid on the pool.
- **Nothing goes by the clock times the pixel's own current.** Two pixels whose currents differ by a hundredth are metres apart in the pattern after some
  minutes: the foam round the stones became a comb of fine lines the longer one played. Either two short phases (`wt_foam_lace`), or one number for the whole
  pattern: round a stone the stone's own current, `river_piers_u`.
- **The river jetty** (`levels/city/places/river_jetty/`, model `tools/river_jetty/make_river_jetty.py`): a small timber jetty with an open shelter on the south bank
  of the mouth, the sixth speedboat beside it (`src/engine/speedboat.h` kRiver). At most `kHulls` = 5 boats are kept dry and stir the water at a time.

- **Its mouth (2026-12-29).** The river's water stands a hair over the sea's and dives under it across a line some 90 m inside its last point (where
  exactly goes by the tide). Its surface is level; the sea's swell, chop and whitecaps stopped on that line, a ruled edge across the bay. The bay now lies
  calm there, as Port Shoreside does behind its breakwaters: `shaders/harbor_waves.glsl` `riverMouthWaveScale` (one file for the shaders and C++, so
  boats ride what is drawn), 0.04 of the waves over the mouth, all of them again 160 m out, with a wandering edge. The sea's white goes by the same
  number (`wt_lee`): where no wave stands, none breaks. A river's mouth that is given new points needs new numbers there (test: `[harbor]`).
- **The grid stood at the sea's level without the tide.** `water_grid_layout.glsl` `wg_sea_level()` is the one place for it now. Beyond 150 m the grid's hit is
  taken as it is: the sea lay up to 0.3 m beside its level there and its colour, which goes by the height over that level, was a shade darker or
  lighter through the day. Found by the edge it drew round the first version of the calm.


The owner: "a wide river going in front of the power station all the way to the large ridge; split it; at the end 50 m
apart; the current racetrack must be on the border of the river; realistically with banks". Two arms rise at the foot of
the western range (x -7560, 50 m of land between them), fall in chains of 7 - 10 m falls, join at (-6640, -3400), and run
9.2 km east as one river some 50 m wide: round Northbank's west corners, along the first part of its start straight, down
seven falls in a gorge, under the station's road and into the bay.

- **Data**: three `river` blocks in `levels/city/world/home.streams`: `reach` (how far its valley is shaped), `depth`, and
  every point given (`at <x> <z> <level> <half width> [fall]`); no search, unlike a `stream`. An arm ends on the main
  river's first point. `wc::rivers()` reads them without a world: `highway.cpp` asks it, so a road over a river becomes a
  bridge. After any change of a `river` run `vibe_roadbake`.
- **The cross-section** (`water_course.cpp river_carve`, twin `wc_river_carve`): deepest toward the outside of a bend, a
  1.8 m cut bank there, a gravel bar on the inside; a levee where the land is lower than the water; a gorge where a hill
  stands in the way.
- **Its valley goes by `At.ramp`**, not by the water's surface: the surface drops at every fall, and the valley's side had
  a seam up it at each. `sseg`, `ramp` and `bend` are blended over the segments that meet on the inside of a bend;
  `open` fades the shape out where the two arms' valleys meet.
- **Where water may be**: the 64 m hydro mask covers home; a second one of 256 m cells (`FarWaterGrid`) covers +-8 km.
- **What grows**: no tree, bush, grass or flower in the water (`veg_stream.cpp`); reeds, lilies and bank plants by the
  old river's rule, a 70 m stretch at a time (`river_stream.cpp`); bare gravel by height over the water
  (`river_bank.glsl`, `rbank::river_stony`).
- **Second round** (the owner: "further improvements: the banks, the water, the shader, the looks, the vegetation"). Before:
  even weirs across the whole width, a lake's surface between them, straight banks.
  - *Falls* (`fall_lip`, twin `wc_fall_lip`; `lip_at` for others): a course over 7 m half width gets a lip that runs slantwise
    and wanders anywhere along its segment, part plunge, part chute. Bedrock stands in it (`river_rock`). The levels in
    `home.streams` are uneven on purpose. The boil is measured from where the face lands (`river_foot`). The curtain mesh
    (`water_spray.cpp`) is cut into the stretches that plunge. The noises go by the segment's place in its own course: the
    road baker and the game number the points differently.
  - *Banks*: coves and points of 12 m and 4 m (`bank_hw`); gravel islands in the wide reaches (`river_bar`), never nearer a
    fall than two segments; `river_island` tells the plants and the driftwood.
  - *Water* (`terrain_rm_main_water.glsl`, all under `wt_st.big`): 1.15 m/s (`kRiverPace`), slicks between ruffled patches,
    rafts of froth for ~100 m below a fall, white licks over shoals, bottle green in the deep. Land met by the mirror's ray
    beyond the home tile is an object without a colour and was drawn as pale stone: now turf or dark rock by its slope.
  - *The falls' "ugly lines"* (the owner): rings like wood grain over every sheer face. The search for the stream's surface
    (`terrain_rm_main_hit.glsl`) halved its interval 10 times; a flat ray's interval is 50 m and more, so on a sheer face the
    hit was over the 8 cm allowed and every other band was thrown away. Now down to 3 mm (18 at most).
  - *White water* (`wrope`, from a slope of 1 in 12): ropes in four sizes carried by the parcel's own fall, each lit on its
    crest and dark beside it (`wt_rope_sh`); it alone says how white the face is. The curtain (`fx_ribbon.frag` kind 14) is
    shaded the same way, frays at its sides and comes apart in rags below.
  - *The falls' rock*: the carved ground is only a core, 0.62 of a crag; `wc::river_crags` gives the crags' full size and
    `place_river_falls` stands ONE formation of the kit over each (the one whose shape comes nearest), and more along the ledge
    into both banks. Cliff walls (`rock_cliffs.cpp`) keep out of a river's water.
  - *Cut banks*: `cut_bank.h`'s eroded banks with their roots stand on the outside of its bends (`BankKind::big`, a try every
    7 m, 56 at most), whole fallen trunks lie in the water below them.
  - *Growth*: willow scrub in thickets at the edge (`veg_stream.cpp`), alders and aspens within 14 m of the water, reeds and
    ferns on the islands (`river_stream.cpp`). *Stones and wood*: `rock_formations.cpp place_river_falls`.
- **Third round**:
  - *The mouth*: the surf took the river's dug bed for a shore, and its fronts stood along it as panes of turquoise glass. No
    surf there now: `wt_surf_mouth2` (`terrain_rm_water.glsl`), twin `mouth2` (`water_fx.cpp`), and the older
    fronts that stood in where the surf had no weight are off there too. Its look gives way to the sea's over the last 130 m
    (`wt_river_out`); the levee does not run on over the sea's floor.
  - *Curtain folds* on a face whose lip runs slantwise: the strands go by the place down the river there, not across it.
  - *Far falls* (`riv_simple`): as white and shaded as the near ones; twice as bright, the dither between them was a chessboard.
- **Fourth round** ("waterfalls better looking"): a chute drops over ledges (`cascade`, twin `wc_cascade`), each 2 - 4 m wide at
  its own height - in step from bank to bank they were ruled lines; the water goes over in tongues with thin veils between them,
  the wet ledge behind (`wt_veil`), in clumps, with a grain close by; bursts of spray and a low smoke at falls over 2 m
  (`water_spray.cpp`).
  - *The falls' sound* (`tick_falls`, `water_fx.cpp`): until now a fall was only the brook's loop, louder. Every fall of a
    `river` over 1.2 m has a place at its foot and a level by its height and width; the two loudest at the listener play
    `ClipID::Waterfall` (`river_synth.h make_fall`, `assets/sounds/waterfall_loop.wav`, made the first time), out to 650 m.
  - *Rock beside the falls*: `place_river_falls` looks for the steepest place along the flow, row by row out into the bank, and
    clothes that wall; where no piece is tall enough at its width, another stands under it.
- **Limits**: 1024 points, 128 boxes of 8 segments in the scene block. The surface's current is 1.15 m/s but for the
  falls. Tests: `[station_river]`. Views: `VIBE_TEST_VIEWS` with `S4` (the river), `S5`, `S6` (the arms).

### A river's edge from afar (2026-12-25)

The owner: "the river edge to terrain is nice closeup but in further distance its a very hard border". Near by a bank is gravel, mud, reeds and scrub.
All of that ended early: the scrub at 200 - 260 m, reeds and bank plants at 260 - 340 m, the ground's gravel strip at 400 m, the water's own
shallows at 260 - 520 m. Beyond, turf met dark water in one line.

- **Scrub that lasts**: Up to three quarters of a river's larger bushes stand in the trees' ranked list (`veg_stream.cpp` `river_scrub`), each with a reach of its own of
  700 - 2300 m, also in the lightweight far cells. `VIBE_NO_RIVER_FAR_SCRUB=1`: as before.
- **The bank's mean colour** (`shore_wet.glsl` `sw_far_bank`, from 110 m, whole at 300): mud at the line, gravel over it, thickets, by the height over
  the river. **The shallow margin** (`sw_far_shallows`): paler and sandy over the last 3 m of depth. Both take only values the caller already has:
  no search of the course and no height is asked again.
- **Reeds and gravel in the margin** (2026-12-26, `sw_far_fringe`, from 110 m, whole at 280): the tint above lies under the sky's mirror at a flat angle and
  the edge stayed one clean line. Patches of reeds 3 - 13 m out from the bank and gravel between them are now laid over the water's final colour, before the haze,
  and into the reconstruction's guide. By the way in from the bank, not by depth: a metre deep is 3 - 6 m out, a pixel from afar.
- Only the level file's rivers (`wc::Run::big`) have the tint; the old river's gravel bars are in the ground itself.

### The river's bluff below the race circuit (2026-12-25)

The owner: "the river banks near circuit are super ugly. make it nice. with actual sediments visible. create blender objects for that. horizontal.
and wide enough". What was ugly is not the bank at the water but the wall over it: since the river's valley is deeper, the circuit's levelled plain
(y 60) falls 23 m in 14 m along the river, some 57 degrees for 850 m, and wore the ground's flat texture stretched over it.

- **The pieces**: `tools/rocks/make_formations.py --set banks` (Blender, 12 minutes; three at once and joined with `merge_formations.py` a third of that, 3 GB of
  memory each) into `assets/river/banks.rockf` and `banks_bake.bin`: nine, each
  30 m wide and 25 m high, 78,000 / 17,000 / 3,200 triangles. One column of beds for all (`BANK_COLUMN`: clay, silt, sand, gravel, iron pan, 9 cm to
  2.6 m thick), LEVEL, soft sand eaten back and clay and gravel standing out; three risers with benches between, rills, gullies, cones of what
  ran out, slumped blocks with their turf on, stones, a turf lip with roots. Both ends of every piece are the same section (`BANK_SEC`), so any
  piece joins any other.
- **The rule**: `engine/river_bluff.h` (no engine types). `trace` follows the plain's edge, `lay` sets nodes along it, some 27 m apart and nearer
  on a nose, so far out that the mean section covers the ground; neighbours share a node; no variant twice within five pieces; both ends of the
  line are drawn back into the hill. All hang from `kPlain`, so the beds run on over the whole length. `rock_formations.cpp` `lay_bluff` finds the
  start from the river, `place_bluff` stands them (`why` 15). Levels of detail, streaming, colliders and ray tracing are the formations' own.
- **The look** (`look` 6): the white sandstone's branch (the colour's key is in the bake), told apart by the soil's texture index; colours in
  `rock_form.glsl` `rf_bank_colour`. Turf on the lip, the benches and the apron takes the ground's own colour (on the last two by noise in the world, not by the
  key: scaled over the key's range its border had a dark line), and grass grows on it (`rockf_tops_poll`).
- **More variation** (2026-12-29, the owner: "make it nicer even. a bit more variation"). From across the river the wall was even stripes: beds of about one thickness, pale
  and near-black by turns, three equal steps all along. Now (1) uneven beds: a few two metres thick, bundles of six to nine thin ones (`_thin`), sand laid in slanting
  sets (`bank_sets`); a bed swells and thins along the bank by up to half a metre, and stands out here and is broken off there; (2) old channels cut into the beds and
  filled with gravel, sand or clay (`lens`); (3) sections of their own between the ends (`SEC_WALL` one face from the turf to the foot, `SEC_HIGH`, `SEC_SHELF`,
  `SEC_NOSE`; never further in than `BANK_SEC`, the land is behind it - asserted), benches that climb and sink, rain's upright ribs (`flute`); (4) in the shader, in the
  world and so never the same twice: cooler and warmer stretches, rust, close by the floods' layers of a few centimetres and the river's stones in the gravel; the
  steep cones bare (they stood as smooth green humps), turf in some stretches only.
- **Domain warping** (2026-12-29, the owner's idea): a slow noise moves the beds up and down, and moves the place at which a finer noise is read. In the
  model (`bank_bed`) the borders of the beds wave, pinch and swell over two metres; in the shader (`rf_bank_colour`, `w1` / `w2`) the floods' layers of a few
  centimetres do. Both are small beside the length they work over, so everything still lies level. What the scans put on the face is laid along the
  piece's own front (`pc.model[0]`): laid by the pixel's normal, its coordinate jumped by kilometres and only the scan's last mip was read.
- **The low cut banks have beds of their own** (`cut_bank.h` `order_of`, `bed_place`, 2026-12-29): twelve orders - where in the row of beds a bank starts, how
  thick they are, how they wave. All of them showed the same twelve beds. The shader reads the order from the bank's shade (`shade_of`: `vColor` in
  `cube_main_surfaces.glsl`, `cb_bed` in `rock_form.glsl`; `tests/test_river_bank.cpp` holds the two together), gives each bed a tone, now and then a
  dark one of buried soil, and a rusty line where water stood.
- **The foot goes into the ground** (2026-12-29). The pieces had an apron of their own, 30 m out: close by it stood full of splinters (head-sized stones in the
  relief are two triangles each after the decimation, and only their steep sides kept the bed's colour), it hung a metre over the bank, and on every nose two aprons
  gaped like a fan. Now the wall goes down steeply (`BANK_SEC`, `kFoot` 17.6 m out) and the land itself lies against it with its grass and stones; a few cones of what ran out
  stand at its foot, none at a piece's ends. Seven beds more under the 20th metre, where the apron used to hide one of plain clay.
- **No gap between two pieces** (`bluff::opens`): at a node that stands out of its neighbours' line each piece has to reach `kFoot * tan(half the turn)` past it. Where
  they do not, the neighbours come out too (up to 7 m: the deck reaches back 13 m). The line used to zigzag by up to 25 degrees. At both ends the last piece swings
  into the hill round its inner node (it was drawn straight back, and stood across the line with seven metres of its cut end in the open).
- Turf only where the key says bench or cone: ledges a hand wide within a bed had green strips. The hill's own cliff walls come up to the ends (0.35 of their radius).
- After a change of `BANK_SEC` or `BANK_H` change `river_bluff.h` too (a test compares them). `VIBE_NO_RIVER_BLUFF=1`: without it. Tests: `[river_bluff]`.

## Tree roots: grown with the tree, laid on the ground (2026-12-12, agent "roots")

The owner: "the roots of trees are very low polygon. and we need more and more realistic. twisting, splitting, multiple.
not ending up in the air. blending with the ground. variations. make it really high quality procedural. part of seed
belonging to a tree." Before: a 16-sided sleeve of six rings round an 8-10 sided trunk and three to eight 6-sided
tubes of seven rings (about 900 triangles a tree), built for flat ground - on a slope they stood in the air on the
low side.

- **Where** (`engine/tree_roots.h/.cpp`, called from `eztree.cpp build_ez_tree` in place of the old block; tests
  `tests/test_tree_roots.cpp`, tag `[roots]`). A pure function of the tree's own seed, kind (`TreeHabit::kind`), age
  and `EzTreeOptions::roots`: every machine and every player grows the same roots. `grow()` makes the skeleton once
  (centre lines sampled every 2.5 cm with an elliptic cross-section, a turn and arc length); `emit()` samples it for
  one detail level - more or fewer rings and sides, never another shape, so a tree changes no form between levels.
- **What it grows**: per kind (oak: 6-9 spreading, gnarled buttresses; birch: 4-6 on a modest foot; spruce: a
  shallow plate of long, flat roots; pine: 4-6 that go down sooner; others: a small foot), more with age and
  `roots`. A main root is a round tube lying at the surface (its centre a share of its half height over the ground),
  thick for long and then thin; it runs straight out of the flare, then meanders (a mean-reverting turn rate, held
  within 55 degrees of its heading); its cross-section (wider than high out there, flattest on spruce) twists along
  it; bark lumps change round and along it; some roots ARCH a little over the ground (the gap under one at most
  25 cm - tested); each DIVES at the end (the tip's top at least 15 cm under flat ground - a unit test over 540
  systems). Roots SPLIT: a main root forks 0-3 times (it goes on thinner past each fork), a side root forks again
  (finer levels only - priority).
- **The flare and the buttresses** are built ON the trunk: the trunk is 16-sided when the new roots are on, the
  flare has 3 / 2 / 1 / 1 times as many sides as the trunk, and its rings are on the trunk's own facets (chord
  points of the trunk's rings), pushed out by a ridge (lobe) over every main root and a general swell. A lobe's
  ridge comes down from the buttress's height at the trunk (`Root::hs`, up to 1.8 m on old giants) to the root's
  own top, concave (e-folding over `Root::lam`), so a buttress runs smoothly into its root; its width is about the
  root's, wider toward the ground; the lobes join by a soft maximum (cube-root of the sum of cubes), so there are
  concave fillets between buttresses. The top ring lies 2 mm inside the trunk; its normals are the trunk's (no
  seam in the light). A buried ring 0.5 m down closes it on any slope. (First try: the buttress was the root tube
  itself, a tall flat plank - it read as fins with flat faces, and the root vanished where the plank ended.)
- **On the ground** (`shaders/veg_roots.glsl`, called by `veg.vert`). Every flare / root vertex carries a WEIGHT w
  in its material slot (v = 8 + 0.45 (0.02 + 0.98 w): still material 8, bark tube, for every reader that rounds;
  `tree_roots.h is_root`) - 0 within 1.1 trunk radii, 1 from 2.8 trunk radii + 30 cm out. With dy = the ground under
  the vertex - the ground under the trunk (the ground the paste reads: the home tile's height map; else the
  near-field bake round the camera; elsewhere nothing changes): where the ground FALLS, the vertex goes down by dy
  - nothing stands in the air on the low side; where it RISES, by w x dy - the slope buries the flare on the high
  side (as on a real tree) and the roots come up to the surface further out. Then down by (1 - exposure) x 4 cm x
  the tree's scale. EXPOSURE is per tree: its slope (2 m round the foot), the sea within 4 m below it, the lawn's
  mask, its own number (`root_exposure`; the shader has the same lines). Roots have no wind. The normals are
  sheared with the ground. The paste and the moss of `cube.frag` (`g_veg_solid`) then lie along the roots where
  they meet the ground - nothing new was needed there. (Two first tries, on a 45-degree slope: w growing from the
  trunk both ways - the roots stood half a metre in the air on the low side; w = 1 everywhere - the flare's high
  side was lifted up the trunk into a block.)
- **Ray tracing**: a tree's traced shape is its archetype's, which cannot follow each tree's ground. The root
  triangles further than 1.7 trunk radii + 10 cm from the axis (`traced_reach`) are put FIRST in the mesh's opaque part and left out of the BLAS
  (`LevelMesh::rt_index_start`, `VegLodRange::rt_start`, `build_veg_blas` geometry 0 starts after them; the filtered
  draw buckets keep the split): the flare and the buttresses cast shadows, the far thin roots do not (else a root
  on a slope cast the shadow of where it would lie on flat ground, and shadowed itself).
- **Hook**: `VIBE_OLD_ROOTS=1` - the old sleeve and tubes and the 8-10 sided trunk (before pictures, comparisons).
- **Measured** (unit test `[roots]`, an old tree of each kind, all four built levels; the game's log, RTX 4080,
  1280 x 720 at render scale 0.5, the same nine views before (`VIBE_OLD_ROOTS=1`) and after): root triangles by
  level - oak 11 652 / 3 904 / 1 760 / 684, birch 6 134 / 2 148 / 1 054 / 524, spruce 11 060 / 3 634 / 1 752 / 750,
  pine 7 012 / 2 492 / 1 286 / 626 (before: about 900 at the finest); 5 - 10 thousand vertices a tree type over its
  four levels (170 - 300 KB, with the indices about 0.4 MB; some 10 - 13 MB for the tree types together). Building
  every vegetation archetype at start-up: 80 ms -> 109-116 ms (the roots are part of a tree TYPE, not of each tree:
  nothing is built per tree as the woods stream in). GPU: every view's frame sum and the vegetation passes the same
  within the runs' noise (a natural wood: w_veg 0.46 -> 0.29 / 0.42 ms, sum 6.10 -> 5.93 / 6.12 ms).
- **Pictures**: `build/trshot/roots_{2m,2m_above,5m,5m_b,slope,forest,forest_wood}_{before,after}.png` (made with
  `VIBE_TEST_TREES=150,-300` and `VIBE_TEST_VIEWS`; the slope one is a tree on a 45-degree hillside at (150, -200):
  before, its roots stood in the air on the low side).
- **Not done / weak**: the buttress lobes run straight out from the trunk while the root under them starts to
  meander after 1.1 trunk radii - from above the old trees' feet read a little like a star of straight wedges; the
  far roots are thin and the drawn ground's own relief (turf, hummocks) hides much of them on a lawn; grass is not
  kept off the foot (the blades are only depth-tested against the roots); impostors are baked from the flat-ground
  archetype (a few pixels, not looked at); the ray-traced shape keeps the flare's flat-ground position, so on a
  steep slope the flare's shadow is a little off; garden trees (phase < -0.5) are not laid on the ground (their pots).

### Tree roots, round 2 (2026-12-12, agent "roots")

The coordinator on the first round's picture: straight sharp wedges radiating like a star, flat facets, blunt ends
standing over a dark hollow, the thin roots reading as lines painted on the ground. What changed:
- **The buttress is the root's own section** (`tree_roots.cpp march`): toward the trunk the root's section grows tall
  - its top comes down from the buttress height `hs` (varied per buttress, x 0.7 - 1.2) e-folding over `lam`, its
  underside stays sunk 12 cm in the soil (no hollow; tested: under -3 cm within half a `lam` of the trunk), and it
  is 0.55 as wide as high there (an ellipse - a rounded ridge, no knife edge; 14 sides at full detail, rings closer
  where the section changes fast). So the buttress WINDS with its root from the very start (the turn rate is only
  gentler in the first metre) and tapers smoothly into it - there is no separate toe to end bluntly. The flare
  only fills the corners: short fillets (at most 0.6 `lam`) following each buttress's own angle half way out, 96
  sides on a 16-sided trunk at full detail.
- **Roots with volume that come and go**: where a root lies at the surface it is 4 - 22 cm thick (radius
  0.02 - 0.11 m by the trunk's size and the root's weight); its centre is `expose` x its radius over the ground and
  it RISES out of the soil and DIVES back 2 - 5.5 times along its length (up by 0.55 of its radius, so no hollow
  shows under a crest; down by 2.4, so it is gone between crests) before the final dive. Tested: 90 % of the main
  roots over 1.5 m come out of the soil more than once. Side roots are shorter (35 - 75 % of what is left of their
  parent), so the thin ones stay near the trunk.
- **The painted lines are gone**: `terrain_rm_main_ground.glsl` drew noise lines of bark colour ("roots across the
  forest floor") wherever the baked tree cover was - nowhere near a tree. Removed; `gnd_root` stays 0.
- **A tree's foot is forest floor**: `VegArchetype::foot` (world_props.cpp: 0.75 x how far its roots stand out of
  the ground, 0.6 - 3.5 m) x the tree's scale is a ring round every tree. The home tile: the B channel of the
  vegetation cover picture (`world_textures.cpp bake_veg_shade_pixels`, 1 m texels; 1 within 0.45 of the ring, 0 at
  1.2 m beyond it) - the terrain has no turf or hummocks there (`gr_wc`, `gnd_lawn`), its colour turns to soil,
  brown litter and moss (`terrain_rm_main_light.glsl`), the GPU tufts and turf do not grow there (`tuft_place.comp`,
  both the lawn kinds and the rules-picture kinds); the lawn's mask and the tufts' rules picture are cut too
  (`vegetation.cpp veg_cut_grass_rings`; the rules picture keeps 6/255 there so litter still lies). The streamed
  woods: the near-field bake's alpha is cut round the trees of the cells made so far (`veg_stream.cpp wv_nf_poll`).
  `VIBE_NO_ROOT_RINGS=1` switches the rings off.
- **On the ground as drawn**: the shader lays roots on the height map, but the ground drawn close by stands higher
  by the raymarcher's close relief (`raymarch_ground_relief`, >= 0, up to ~0.25 m) - the second picture of this
  round had every root buried. The placement (`world_props.cpp place_vegetation`, `veg_stream.cpp` for the streamed
  woods) measures its mean over the tree's bare ring and stores it in the instance's spare slot,
  `rot_arch_phase.w = -(1 + cm)` (every reader of that vertical-squash slot takes <= 0 as 1; `tree_roots.h
  encode_lift`, tested); veg.vert raises the roots by it.
- **Uphill** the roots now follow the rising ground only from 1.5 trunk radii and fully from 4 + 0.6 m (was 1.1 and
  2.8 + 0.3): with the faster ramp the high-side buttresses rose out of a steep slope as blocks.
- **Measured** (unit test, an old tree of each kind; game log, RTX 4080, 1280 x 720 at render scale 0.5): root
  triangles by level - oak 21 082 / 6 220 / 2 752 / 756, birch 13 796 / 4 016 / 1 812 / 584, spruce 20 276 / 6 084 /
  2 760 / 824, pine 13 414 / 3 968 / 1 912 / 696 (11 - 16 thousand vertices a type over its four levels, 330 - 505
  KB); all vegetation archetypes at start-up 127 ms (round 1: 109 - 116, before the roots: 80). A natural wood:
  w_veg 0.43 ms, frame sum 6.69 ms (round 1, same view: 0.29 - 0.46 / 5.93 - 6.12 - other copies of the game ran on
  the machine during this round's runs; not a clean A / B).
- **Pictures**: `build/trshot/roots2_{2m,2m_young,5m_lawn,above,slope,lawn,forest,forest_wood,forest_far}.png`
  (`VIBE_TEST_TREES=150,-300`, `VIBE_TEST_VIEWS`, `VIBE_SHOT_WAIT_FULL=1`).
- **Not done / weak**: the crests of a surfacing root meet the ground with a crisp line (no soil heaped on them);
  young trees (thin trunk) show little more than the collar; on a 45-degree slope the high-side buttresses still
  stand a little out of the slope as blocks; the ray-traced shape keeps the flat-ground flare (on steep slopes its
  shadow is a little off - not changed this round); far cards are baked from the flat-ground archetype (the roots
  are a few texels at the foot; the far picture of this round shows a natural wood, not the cards up close); the
  streamed woods get the grass ring (near-field bake) but not the litter colour or the no-hummock rule (those read
  the home tile's cover picture only).

### Tree roots, round 3 (2026-12-12, agent "roots")

- **Soil heaped against the roots** (`tree_roots.cpp emit`, "THE SOIL BERM"): along every main and side root, at full
  and half detail, a low skirt on both sides - from inside the root (under half its height, at most 6 cm up) out
  and down to 3 cm under the ground, 4 cm + 1.5 x its height wide (drawn as untextured dark soil, lit as the ground,
  `tree_roots.h kBermU` marks its vertices); nothing where the root is buried at both ends of
  a stretch. It carries the root's ground weight (follows the ground with it), and `cube.frag`'s paste turns it into
  the ground's own soil (it lies inside the paste's zone): a surfacing root sits in a lip of soil, no crisp line.
- **Bolder roots that read from 5 m**: old trees (age > 0.7) have two main roots fewer (4 - 9) and thicker ones
  (radius up to 14 cm); a root's surfacing stretches are longer than its dips (the wave is biased up, 1.6 - 3.5
  waves); the roots' bark is a little lighter and warmer than the trunk's (`veg.vert`, x (1.16, 1.10, 1.02)).
  Young trees (trunk radius under 18 cm) get 3 - 5 roots of at least 3.5 cm radius, 55 cm long, a buttress of at
  least 18 cm, lying 0.15 of their radius higher.
- **Slopes**: on the high side the roots near the trunk now go DOWN into the slope by 0.6 of its rise (`ground_offset`
  / `vr_follow_ground`: k = w - 0.6 (1 - w)); the slope buries the buttresses there instead of their tops standing
  out of it as blocks; further out (w -> 1) they rise with the ground and surface.
- **Streamed woods**: the litter colour and the no-hummock rule read `rm_trees` (`terrain_rm_heightfield.glsl`; until 2026-12-30 `rm_tree_foot`):
  the home tile's cover picture, beyond it the near-field bake's alpha, where a tree's foot is now 1 .. 63 (1 = its
  middle; 0 stays a road or a building, 64 and over grass) - `veg_stream.cpp wv_nf_poll`.
- **The drawn ground's difference** (round 2's lift) is now signed and also counts the raymarcher's finer octaves over
  the height map on the home tile (`raymarch_fine_correction`; `WorldPropParams::rm_params`): -0.4 .. +0.4 m,
  `rot_arch_phase.w = -(1 + cm + 40)`.
- **A bug in vegetation.cpp found on the way**: the vertex remap after meshopt wrote an UNUSED vertex at its own index -
  where meshopt had put a used one. The berms leave the vertices of buried stretches unindexed, and every tree grew
  poles to the sky. Unused vertices are no longer written.
- **Not done**: the traced shape on slopes and the far cards (as round 2); AO under a root - its far part is not in the
  ray-tracing shape (kept: on a slope it would shadow where it is not); the berm is pasted soil only within the
  paste's reach (1.6 km - fine).
- **Pictures**: `build/trshot/roots3_{2m,5m_lawn,young,young_5m,above,slope,forest,forest_wood,forest_streamed}.png`.
  Seen: the old trees' roots read from 2 m and from above (bold, winding, surfacing in stretches, lighter bark);
  the young tree has a small flare and short roots. Weak: under a high crest the berm reads as a pale flap rather
  than heaped soil (the paste's moss and soil over an untextured skirt); at 5 m on a lawn only a few short stretches
  show; on the 45-degree slope a high-side buttress still shows a little.

### Tree roots, round 4 (2026-12-13, agent "roots")

- **The soil skirts are off** (`VIBE_ROOT_BERMS=1` brings them back): drawn with the bark pipeline they took the paste's
  moss and soil over an untextured skirt and read as pale grey-green flaps under the roots - worse than nothing.
- **A root lies IN the soil**: its underside is always at least 6 cm + half its radius under the ground
  (`march`: bot = min(bot, -0.06 - 0.5 r)); the part above is unchanged. No hollow shows under a crest whatever the
  drawn ground does there (tested: every sample's underside under -5 cm). Arches are gone with it.
- **The roots' bark** only a little lighter than the trunk's (x (1.06, 1.04, 1.01); round 3: 1.16, 1.10, 1.02).
- Pictures: `build/trshot/roots4_{2m,5m_lawn,young,above}.png`. Not done: soil really heaped along a root (a terrain
  displacement from a per-tree root mask was the other way - not tried); the young tree's roots are still thin fins.

## The wild flora: plant communities over the procedural world (2026-12-13, agent "flora")

The owner: "we have much more foliage at the castle with flowers and other stuff ... in our procedural world we have those
as well ... near coast different ones than more land inwards, same for height differences, and random areas that have more
or less of something ... make it part of the algorithm."

- **What there was.** The castle's richness is `scatter.cpp`: CPU-placed species 0..14 (fern, daisy, poppy, bluebell,
  cornflower, buttercup, lupin, reed, clover, plantain, dandelion, nettle, foxglove, thistle, mushrooms) in a square of
  280 m round the origin only, plus water lilies and the river's own plants (`river_plants.h`). Beyond it the world had only
  the GPU kinds of `tuft_place.comp`: long tufts, turf (+ far turf), the meadow in the four hand-set flower fields, the heath
  in its two boxes, debris, the stone carpet, the sea's life.
- **The rule** (`shaders/flora_community.glsl` = `engine/flora_community.h`, KEEP IN STEP; tests `[flora]` check the tables
  match): per candidate, the ground's facts (height, height over the LOCAL water - the sea grid's level -, the sea's weight,
  slope, how much the face turns to the sun (+z), the forest's density, the distance to a river) give six community weights
  that sum to one, smooth everywhere: **coast** (sea weight, < 8 - 20 m over it), **alpine** (over 105 - 130 m, sunny faces
  higher, or a rocky slope over 30 - 40 degrees), **wet** (within 0.4 - 2.6 m of the water, or 6 - 22 m of a river),
  **woodland floor** (forest 0.22 - 0.55), **hill heath** (46 - 66 m, or 14 - 26 degree slopes), **meadow** (the rest), and
  inside the meadow and the heath the **rare patch** (a peak of a 75 m noise: a lupin stand, a poppy field, a foxglove glade or
  a bramble thicket by its 150 m cell). One die picks the community (the border between two is a dither), one whether
  anything grows (the community's density x a 38 m "more or less" patch noise x 61 m clearings), one the species: each
  community's eight slots weighted by their own 24 m drift noise (drifts of one flower) and by the season (spring flowers -
  bluebell, anemone - in spring, fungi in autumn, flowers few in winter; petals brown in autumn).
- **The slots** (32): coast - marram (the tuft mesh, grey-green, own colour), sea thrift*, sea campion, sea holly, horned
  poppy, plantain, clover; meadow - poppy, buttercup, daisy, cornflower, clover, dandelion, plantain, lupin; wet -
  reed (at the edge only), yellow flag, meadowsweet, purple loosestrife, fern, buttercup, nettle, clover; woodland - fern,
  bluebell, wood anemone, foxglove, fungi, nettle, bramble*, daisy; hill - heather (the heath's mesh, own colour), alpine rose*,
  bilberry*, bent grass (tuft, straw), harebell, thrift*, buttercup, clover; alpine - moss campion*, gentian, saxifrage, bent
  grass, thrift*, harebell, bilberry*. (*: new meshes, `scatter_flora_meshes.inl`, species 45..48: sea thrift (cushion +
  pompoms), alpine rose (leafy bush, pink bells; its own far levels; in place of the gorse since 2026-12-25), cushion (low dome, tiny flowers), bramble (arching canes, white flowers); a few
  hundred triangles each, far levels by the simplifier.) Other "new" plants are the castle's meshes in new colours: the
  instance colour is the petals' (`scatter.frag` part 4).
- **Placement**: one more kind of `tuft_place.comp` (plant_gpu.cpp kind 14, `P_CAP.w` 10, `flora_place`): range 80 m,
  1.8 candidates a m2, thinned with distance like the meadow (share 0.25 keeps its size), the projected-size cut, culled by
  frustum and Hi-Z, records into the lists of the slot's mesh (`flora::kRoom` = 5000 a list and level for species 0..14,
  45..48; marram / bent grass into the tufts' list, heather into the heath's - none when the heath is off). Exclusions as the
  turf's: the lawn mask (home tile) / the near ground's grass alpha (beyond: roads, paths, paving, a place's `nograss`, a
  tree's foot are 0), the hard ground's rects and capsules with 2.5 m margin, the water (0.15 m over the local level), the
  heath's own drifts, the stone carpet's thick patches, the open ground's bare features, cars, craters, the snow line and
  winter's cover. On the home chart the castle's square (250 - 290 m) is left to scatter.cpp.
- **The flora grid** (plant_gpu.cpp, after the hard ground's rows; its start in `spec[0].w`): 28 x 28 nodes 8 m apart round
  the camera, `world_forest` (the streamed trees' rule) and `world_river_distance`, the lie of the land, kept in a toroidal cache, at most 40
  new nodes a frame. On the home tile the forest is also the tree cover picture (`u_shade.r`).
- **From afar**: the far turf (kind 9) takes half the colour of the flower its ground's community picks there (the same rule
  and dice; not in woods) - a poppy field reads red, a lupin stand pink from 300 m. `spec[1].w`, `spec[2].w`: autumn and
  winter shares for it.
- **Drawing**: `scatter.vert` reads a negative size on parts 0..7 as GPU-placed (dissolve in the red, as the tufts);
  `tuft_shadow.vert` casts them into the near clutter map (rigid, no sway); `world_render.cpp` draws species 0..14 also when
  they have no CPU plants.
- **Measured** (1280 x 720, render scale 0.5, the views of `VIBE_FIND_FLORA`, the same views with `VIBE_NO_FLORA=1`): the
  placement 0.02 - 0.04 ms, the colour pass +0.0 - 0.15 ms, the near shadow map +0.0 - 0.1 ms; the GPU sum +0.0 - 0.24 ms a
  view (worst the lupin patch). CPU: the flora grid up to 0.5 ms on the frame after a teleport, ~0 when walking. Memory: the
  lists 19 x 3 x 5000 x 32 B = 9 MB, the four meshes < 0.2 MB.
- **Hooks**: `VIBE_NO_FLORA=1` (none of it), `VIBE_TEST_FLORA=<0..6>` (one community everywhere),
  `VIBE_FIND_FLORA=<x>,<z>,<r>` (logs the purest open spots of each community).
- **Open**: the far turf beyond the flora grid (108 m) does not know the forest (meadow colours could show in a wood's far
  turf; the trees hide most of it); the terrain's own colour beyond the far turf (up to 700 m) has no community tint; the home
  tile's lawn mask lets grass grow on some paved shoulders (seen where the turf's altitude cut hid it) - the flora keeps
  2.5 m off the hard ground's capsules, not a full fix; no seasonal colour change of ferns / bracken.

### Plants from photographs, and kept turf (2026-12-27)

- **The cards.** Leaves and flowers photographed from real plants, cut out and packed by [make_plant_cards.py](../../tools/foliage/make_plant_cards.py) into `assets/foliage/plant_cards.png` (1024 x 1024, the right half of texture slot 18), with each card's outline in `plant_cards.h` and, per mip, the cut that keeps its cover in `plant_cards_cut.glsl` - made files, do not edit. The meshes that use them: [scatter_photo_meshes.inl](../../src/engine/scatter_photo_meshes.inl), parts 76 (leaf) and 77 (flower) of `scatter.frag`. The outline is a polygon round the leaf, so little of a card is empty.
- **Lighter as well**: near / mid / far triangles - fern 544/174/30 -> 312/80/28, daisy 884/278/95 -> 160/44/22, buttercup 772/247/75 -> 270/56/26, nettle 1728/552/189 -> 840/156/64.
- **Communities 7 and 8** (`flora_community.h`, in step with the shader): kept turf - clover, daisies, dandelions, plantain, low - and its unmown edge - docks, nettles, taller grass. Chosen by the kept share, not by the ground's facts (terrain.md "Kept ground").
- **Heather** (slot 24) had three times the albedo of the heath's own (`heath_clump_colour`) and stood in the meadows as pink sponges; now the same range. The purple grass (slot 32) has green leaves and dusty purple heads, not a purple blade.

## Stony stream banks (2026-12-14, agent "riverbank")

- **The wish** (the owner: "the sides of the small rivers must have more grassless stone like you see in reality"): a band of bare washed stone and gravel along both sides of every stream, wider on the inside of a bend (the gravel bar), a seam on a steep outer cut bank, the grass starting above it.
- **The rule**: `engine/river_bank.h` (`rbank::stony`, tests `[river_bank]`) = `shaders/river_bank.glsl` (`rb_stony`, KEEP IN STEP). From the nearest stream segment: `e` metres out from the water's edge (half width + depth / 0.55), `hab` the ground over the surface, the half width (size), `inner` (-1 outer .. +1 inner: the course's turn x 12 m, signed by the side), the current (`speed_of`, the water's rule), the slope, a two-scale ragged noise. Width `(0.8 + 0.6 hw)` m (x1.8 inner, x0.4 outer, x0.4 on steep ground), flood line `0.5 + 0.35 hw` m; a few stones out to 0.4 - 1 m into the water; slow water (< ~0.85 m/s) on the outside or level reaches stays mud (reeds and turf come down to it).
- **THE BANK ROWS** (`plant_gpu.cpp`, after the flora grid; start in `par[3].w`): the 48 stream segments nearest the eye within 140 m, 3 rows each (ends; surfaces, half width, depth; turn, current). `rb_at` loops over them (one distance a segment) only for candidates that already passed the cheap cuts.
- **Where it acts** (`tuft_place.comp`): the long tufts, the turf and the meadow give way by a hashed share of the band's weight (x1.15); the wild flora by x1.3 (the wet plants stand at the band's top, not on the gravel); THE STONE CARPET takes `max(w, 0.95 band)` with its clumps at least 0.6, 80 % of its stones there from the two rounded meshes (3, 7), paler above the wet margin and without moss, and stones over 12 cm up to 2.2x larger within 0.8 m of the waterline (boulders ~0.6 m).
- **The ground's material** (`terrain_rm_main_light.glsl`, the bank strip; constants only): on a stream the strip reaches 3.5 m past the wet reach (was 1.5), up to 1.7x higher (the hab gate 2.4 m, was 1.4), its patches cover more (0.36 - 0.44, was 0.50 - 0.58), and the stones are darker at the water, paler up the bank. The big river, the lake and the sea's beaches are unchanged.
- **Switch**: `VIBE_NO_STONY_BANKS=1` (no bank rows: the grass and the carpet as before; the material change stays).

## The wash on the beach, slower (2026-12-24)

The owner: "the water is travelling too quickly over the beach". A wave's front ran up the sand at 6 to 16 m/s; real wash does 2 to 4.
`shaders/water_surf.glsl` and its twin `src/engine/surf_wave.h`: `su_run` is 2.5 to 6 m/s, the wash takes 9 s, 42 % of it going up and
the rest sliding back. Test: `[water]` in `tests/test_surf.cpp`.

## The underwater world (2026-12-25)

- **The water line** (`shaders/underwater.glsl` "THE LENS"): under or over the surface is asked per pixel - each looks from its own
  place on a dome of 24 cm round the eye - so the surface crosses the picture as a line that rides the waves. The slope of the surface
  at the eye: `water_lens_slope` (`water/water_fx.cpp`), packed into `scene.water_body.w` and compose's `lfx.sh_info.w`. The film of
  water along the line (refraction, a dark body, a bright rim): `compose.frag` `uw_line` / `uw_edge`.
- **The surface from below**: `terrain_rm_main_hit.glsl` "THE WAVES SEEN FROM BELOW" searches the waves' height along the ray;
  `terrain_rm_main_water.glsl` `cam_under` shades it (Snell's window, small ripples, the mirror with the bed in it).
  In the tenth of a second in which the lens goes under, the surface is nearer than the nearest thing that is drawn: `compose.frag` fills in
  what it is from below (the mirror of the depths, the sky straight overhead); it was black there (2026-12-31).
  A ray that has no still water ahead of it (the eye between the still level and a crest, looking up) gets the datum from `wl_plane`, not the
  sea's level a metre under it: `terrain_raymarch.frag` puts the level at the eye (`eye_water.x`) in its place. Without that the surface stood
  0.75 m too high until the eye sank under the still level, and then jumped. A pixel whose place on the lens is still in the air while the
  eye is under looks for the water from the lens on, not from the eye: a crossing before the lens is behind the glass, and the water right
  behind it takes its place (`terrain_rm_main_hit.glsl`; the bare sea bed showed there). Both passes measure the line from the same point,
  the eye itself.
- **The water's light**: `uw_sigma` (extinction), `uw_veil` (scattered light of a sight line, in closed form), `uw_lines` (caustics).
  compose adds the caustics on what faces up, the shafts and the flakes. The scene is drawn smaller than the window: the depths round
  a pixel are mixed by what the water lets through, else every near thing has a pale outline.
- **Life** (species 58..71, `ScatterSet::kReef`; meshes `engine/scatter_reef_meshes.inl`, motion `shaders/sea_life.glsl` "THE REEF",
  shading `scatter.frag` parts 61..74, placement `tuft_place.comp` `reef_place`, kinds 15..17 in `nature/plant_gpu.cpp`): giant kelp in
  groves 4 - 20 m down; sea fans, soft corals, anemones, sponges, coral heads, starfish and urchins in reefs (on rock and in patches a
  slow noise picks); schools, reef fish, a large fish, jellyfish and rays that turn away from the diver. `VIBE_NO_SEAWEED` /
  `VIBE_NO_SEA_LIFE` leave out what grows / what swims; `VIBE_TEST_KELP=1` puts kelp everywhere it can stand. What swims writes its
  true motion (`scene.water_sun.w` = the clock's step).
- **The diver** (`water_fx.cpp` `tick_under_water`): bubbles with every breath (`PlantGpuState::puffs`), and the ears under water
  (`AudioEngine::set_under_water`: the whole mix through a 520 Hz low-pass, the sea's murmur under it).

## The lava streams' tables, and a lost device (2026-12-26)

- `tools/volcano/lava_streams.py` writes `shaders/lava_streams.glsl`: 19 thin streams that keep off the pass. The shaders do NOT have the long
  tables as constants: `volcano.cpp field_for_upload` puts them in free columns of the volcano's picture (binding 81) and
  `lava_stream_flow.glsl streamNode / streamBlock` read them there. A test compares the two.
- **Why:** a constant array that is indexed by a variable is copied into every pixel's own memory at each use. With 19 streams that was up to
  511 KB a pixel in one shader, and the device was lost 2 - 3 s after the first picture (an invalid write, the validation layer silent).
  **Rule: no table of more than some hundred bytes as a `const` array in a shader.** `spirv-dis` shows them as `OpVariable ... Function` with a value.

## Rivers: mirror, boat waves, islands, mouth (2026-12-26)

- **Mirror**: `terrain_rm_shading_helpers.glsl raymarchReflectHM` goes on beyond the home tile (`mirrorLand`: height map, volcano, far range), up to 14 km.
- **The cargo ship's wake (2026-12-26)**: `shaders/ship_wake.glsl`, one file for the shaders and C++ (`engine/cargo_ship_wake.h`), so boats ride the waves that are drawn (`water_swell_height`). The two wave trains of a ship in deep water in closed form along her track of the last 750 m, the bow's roll, the screws' white road, smooth water under it. In the scene block (`ship_wake[20]`), empty when she has no way on her; outside its box the sea asks one comparison. 0.2 ms with the ship beside the camera, nothing measurable elsewhere. `VIBE_NO_SHIP_WAKE=1`: off. The solver's `ship_forcing` stays for the small things within 50 m.
- **Boat waves**: a boat's trail is followed longer (`speedboat_wake.h`); the foam is the mean of the solver's neighbouring cells (`water_solver.glsl`),
  not one cell - those showed as blocks.
- **Islands** are gravel all over (`river_bank.glsl`, `shore_wet.glsl` `island`).
- **Mouth**: the station river's colour goes over into the sea's while its surface comes down the last 0.75 m; before, a straight line lay in the water.
- **Volcano smoke and the horizon**: the far haze is laid over the finished picture, so `compose.frag plume_open` works out what the smoke hides of it.

## The water mirrors the picture itself (2026-12-29)

The owner: "I don't see reflection of the terrain far away in the river". Two causes.

**Every facet of a river seen low was turned up to the sky** (`terrain_rm_main_water.glsl` `nv_min`). A rule made for steep runs (2026-12-22) tilted a facet
toward the eye until it faced it by 0.15, on level water too: seen lower than 9 degrees - all of a river from some 60 m on - the water mirrored the
sky 15 degrees up, over the hills behind it. No further than the stretch of water itself faces the eye, now; the steep runs keep the rule. The debug
picture that showed it: the depth read at each point's plain mirror image had the hill, the ray itself never pointed at it.

**A mirrored ray knew too little.** It had the stored heights of the land, which end some 500 m from the eye (`nf_height_lin`), and the ray-tracing
scene, where every object has one colour: a layered rock wall was a brown sheet.

- **The picture first** (`shaders/water_mirror.glsl wm_march`): where the mirrored ray stays inside the picture, it is followed across it - equal
  steps in pixels, the first ones short, then the crossing is halved down to a pixel - against the depth of everything drawn (the stop depth: objects,
  trees, small plants; the hit record: the bare ground, near and far). What it meets has its own colour in the last frame's finished picture (scene
  binding 89: the upscaler's output, read a frame later - no copy, no memory). No random start: the same ray gives the same answer every frame.
- **The rays for the rest**: outside the picture, and more and more over its outermost strip, the land's heights and the ray-tracing scene
  answer as before. An object that a ray finds and the picture shows takes its colour from there too.
- **Open sky, seen all the way** (`wm_march` -2): no land to look for, the march over the heights is left out.
- **The land round about** (`terrain/land_map.cpp`, binding 90; 2026-12-29: 4 km each way, since 2027-01-02 8 km, and the lie of the land with it - the section of
  that name): a height every 16 m, worked out on low-priority threads when the eye has gone some way, only the strips that are new; read by `mirrorLand` past the near ground. For the hill that stands above the frame when one looks down at the river.
- After a camera jump the last picture is of another place: that frame has the rays alone. `VIBE_NO_WATER_MIRROR=1`: always so. `VIBE_LOG_NF=1` logs the
  land's making (0.2 - 0.4 s of one low-priority thread).

The whole frame, 3440 x 1400, before -> after (ms): river low toward the hill 18.31 -> 18.43, from the bank down the river 15.00 -> 15.11 and
14.83 -> 15.02, by night 16.16 -> 16.21, up the river 18.63 -> 18.52, under a cut bank 14.71 -> 14.63 and 17.46 -> 17.08: the march across the picture costs about what the
left-out rays save. On the open sea, where there is little to mirror, some 0.2 - 0.3 ms more (17.01 -> 17.23, 13.05 -> 13.38), with the long steps there (`wt_seak`).

## Rivers and brooks that change along their way (2026-12-31)

The owner: "big sharp boulders at both sides ... flat parts with lots of stones ... narrow passages with cliff-like sides", "also do this at the
smaller rivers". A course now has **quiet** water, **narrow passages**, **gravel flats** and **stretches of blocks**.

- **One rule: the width.** `water_course.cpp shape_of` compares the half width at a point with the course's quiet one (`Run::shape`, the scene's
  `stream_shape`, twin in `shaders/water_course.glsl`): much narrower = `At::tight` (walls of 60 degrees out of the water, faster water), much wider =
  `At::broad` (`river_flat` / `brook_flat`: bars that stand out of the water, side channels, islands; bare washed stones all over).
- **Pools and ledges** (after the owner's picture of a river under a mountain): the line `pools <from> <to>` of a river (`Run::pools`, `At::pool`, the scene's
  `stream_pools`). `river_reaches.pl` gathers the even fall between those two points into ledges of 0.5 - 0.8 m (a `fall` each; both ends keep their level) and the
  water stands level between them. `river_pool`: low tables of land as islands and points of the banks, grass to the water, one deep way through; `river_sill`: the
  rock bar a ledge is, open in one gap (twins in `water_course.glsl`). `rock_formations.cpp place_river_pools`: smooth rock along the sills (`wc::lip_point`: in a
  bend a lip runs along the joint's bisector) and the shores. The wood stands back by the place `river_pools` in `home.places`. `green_valley`
  (`scene_ubo.glsl`; for the plants' placement `river_bank.glsl`, rows of `plant_gpu.cpp`): its banks are as green as a lowland's although they lie
  above the meadows' line (52 - 70 m), without bare clay or heather.
- **Where.** The big river and its two mountain arms: `tools/dev/river_reaches.pl` writes the widths and the `boulders` words into `home.streams` from the
  land beside the water and a hash (same file every time; bridges, the falls and the bluff at the circuit keep theirs). The brooks: chosen while they are
  laid (`lay_course`: steep = narrow or blocks, level = flat or blocks), never within 26 m of a road or 14 m of a trail; the log's `its reaches by points`.
- **The rock.** `rock_cliffs.cpp`: the photographed cliff pieces dress a narrow passage's walls (`narrow_near`), a brook's at 0.55 of the size.
  `rock_formations.cpp place_river_blocks`: great blocks at the water's edge, others against them, rubble heaps. Each block's underside is measured against
  what lies under it (`Pile`) and it is let down until it rests; one that would go under for the most part is left out. All cores, 110 ms at the start.
- **Kept off**: trees (`stream_room`), reeds and scrub on flats, in passages and among the blocks; no turf, heather or wood's floor on washed stones.
- **A trap that was in it**: `terrain_rm_main_light.glsl` faded the whole gravel strip out more than 1.35 km from home (a rule for the sea's shore): far
  rivers had green banks to the water. A stream's strip no longer asks for it.
- **Cost** (3440 x 1400, one held view, before -> after): at the brook's step 24.45 -> 24.61 ms, on the big river 17.44 -> 17.62; the blocks not measurable.
- **Seen from a moving boat**: a film path along the river (`VIBE_FILM_PATH`) needs `VIBE_TEST_HOLD=1`, or the player stays at home and no rock is drawn.
- `VIBE_NO_RIVER_BLOCKS=1`: without the blocks and the pools' rock. `VIBE_DUMP_STREAMS=<file>`: the courses as laid. Tests: `[station_river]`, `[water]`.
