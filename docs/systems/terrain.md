# Terrain

[Architecture overview](../ARCHITECTURE.md)

## Road and paving debris

The ground debris setting controls these visual meshes. The [GPU placement pass](../../shaders/tuft_place.comp) reuses the nearby debris candidates and the sorted road strips used to exclude rocks. The [strip builder](../../src/engine/vk_engine/nature/plant_gpu.cpp) stores signed road width and midpoint elevation in the two spare components. Negative means dirt and zero protects a deck or race circuit. The [placement rules](../../shaders/road_debris.glsl) measure distance in road width units, so a narrow lane and a divided stretch both collect fragments near their own outer edge. At junctions the innermost lane takes priority. Winding stretches use the same persistent cell seeds and a patch of noise can cover multiple candidates.

The station and castle car park use their own slab heights and a higher density near the perimeter. The [mesh builders](../../src/engine/road_debris.h) make curled leaves, crushed cans, fractured gravel, creased paper and strips of tread. Each has three levels. The last two use species 56 and 57. Ground normals travel in the existing instance tint to the colour and contact shadow passes. Only grass reads the sports pitch flag, since packed normals also use the integer part of blue. The road scatter shrinks from 22 to 38 m. Trees and autumn increase the share of leaves. Snow, water, craters and the ground debris switch still apply.

[Plant tests](../../tests/test_plant_lists.cpp) exercise the shared selection rules and validate mesh bounds, detail levels and materials. Use the existing `VIBE_TEST_DEBRIS=1` for a placement view.

- *2026-12-23, grass under snow*: `g_snow_lie` (terrain_rm_heightfield.glsl) is how much of a pixel lies under snow; the grass blades' shade (sun, lamps, torch) fades with it. It drew
  worms on snowed-over banks.
- *2026-12-29, winter's plants*: the hand-placed flowers and the water lilies die back as winter comes (`scatter.vert`; they bloomed on the ice), the reeds stand as straw (`scatter.frag`).
- *2026-12-23, snow and lava on Mount Bruna*: snow cover rises with height towards the summit and stays off warm ground near lava (`bruna_snow.glsl`). By day the lava's glow falls off from 50 m and is all but gone by 600 m (`lavaSeen`, `fx.cpp`; `sun_direction.w` says whether the sun is up, since by night the direction is the moon's); close up and at night it is as it was. Lava and its burnt banks are laid on BEFORE the haze of distance (`terrain_rm_main_gi.glsl`), so they go blue with the slope beside them; by night `lavaSeen` gives the glow back what that haze takes.

## The ash column of Mount Bruna

`bruna_activity.h puff()` says where the seventeen volumes of the column are; `fx.cpp` draws them (`fx_volume.frag`, kind 4). Since 2026-12-30 the column begins at the lava
instead of 45 m over it: thin fumes there, lit from below, with a volume between every two of the lowest. From near by (within some six of a volume's radii) it has two octaves
more and firm edges. `ash()` stops as soon as the octaves left cannot change the answer; the whole of it costs 0.1 ms more than before on the rim, 0.7 ms on the crater's floor (2560 x 1440).

## Lake Bruna

The [survey loader](../../src/engine/volcano.cpp) shapes a basin around (−2560, 4860) after the old flows have cooled. The nominal axes are 560 by 440 m. Two spurs divide the shallow shelves into coves. The [shared footprint](../../shaders/bruna_lake.glsl) ends on dry land. Its elevation is 278.1 m above the water datum, or 299 m at the default setting. The actual waterline follows the terrain, including the fine relief. The map uses the same elevation to colour the lake. The Location menu leads to a clearing on the southern shore.

[Water intersection](../../shaders/water_level.glsl) tests the high surface separately so a lake hit cannot redirect the river and ocean level search. The hit record preserves that height for the [water pass](../../shaders/terrain_rm_main_water.glsl). The lake uses short wind ripples, depth-dependent mineral colour, underwater light attenuation, reflections, wakes and winter ice. The [reflection search](../../shaders/bruna_lake_water.glsl) follows the volcano survey beyond the castle height map and stops at the outer edge of the survey. Sea swell, wave cascades, surf and tides have zero weight here. [Swimming and the solver](../../src/engine/vk_engine/water/water_fx.cpp) use the same local water level.

The lake lies in a bowl, so in its mirror every ray, however flat, is marched to the shore, and the boulders round it are darkened as the rivers' are (2026-12-27; `terrain_rm_main_water.glsl`). Rays under 1 degree used to show the bright horizon: a white strip along the far bank for anybody in the water.

[Wetland planting](../../src/engine/bruna_lake_plants.h) samples the actual bed along twelve arcs and uses the existing river plant slots. Shallow shelves favour lilies and reeds, while steep banks and the landing stay open. The volcano tests check shoreline dimensions, rim clearance, depth, plant spacing at the landing and the instance budget per arc.

## Mountain rock transitions

[Streamed outcrops, basalt columns and jointed shelves](../../src/engine/vk_engine/places/objects.cpp) request cells 56 m ahead of their maximum visible distances of 300, 500 and 205 m. Once the ring is full the camera can move 6 m before the next search. Small rocks fade earlier according to their radius and projected size. A late cell fades in over 460 ms, with full coverage inside 22 m for immediate contact.

[Rock mesh selection](../../src/engine/rock_lod.h) uses the regular screen error and triangle budget at the current distance and 84% of it. When these disagree, each threshold contributes a smooth step to the fractional level. Only the two neighbouring meshes are drawn. Depth and colour use [the same pixel mask](../../shaders/part_coverage.glsl) to divide the visible portion between them. The fixed formations keep their existing three authored levels and now share the outer fade used on cliff faces. Collision and ray tracing keep their own selection rules.

[Ground blending](../../shaders/ground_paste.glsl) carries some of the slope's colour and normal onto rocks between 30 and 155 m, especially at the base. The material lookup uses the available terrain cache levels and rejects unbaked texels and pavement.

## Snow pockets and rock rendering

The [summer snow line](../../shaders/snow_line.glsl) still sets the start and depth of seasonal cover. On Bruna, [snow retention](../../shaders/bruna_snow.glsl) scales that amount by the local slope, aspect and runoff. The blue channel of the existing crust texture distinguishes gullies from old flows. The pass and parking apron stay clear out to 7 m of survey distance. The vent and active channel stay clear within 119 m of the vent. The weather layer can still lay fresh snow over these surfaces in winter. This is a material change. Heights, traction and contact surfaces are unchanged.

[Rock formation updates](../../src/engine/vk_engine/nature/rock_formations_gpu.cpp) rebuild a list of candidates when the camera travels 64 m or the placement list changes. The test uses distance to the nearest point of each bounding box and allows 64 m of approach beyond both the authored draw range and the exit distance for ray tracing. Every active or fading formation stays on the list. Zoom, draw settings and mesh residency are checked every frame for these candidates. Physics keeps the full placement list.

[Scan cells](../../shaders/scan_cell.glsl) can skip both noise evaluations where the largest possible warp of 0.15 cells still leaves the pixel outside the 0.09 seam blend. The same test applies to the ground, rock colour and rock displacement. A fully rocky surface also skips the soil parallax search. Beyond 40 m on the fully opaque cone, the ground shader skips the base palette and vegetation tint that volcanic stone replaces. It keeps the ground normal, displacement, road overlays and lighting.

## Lying snow: its surface, edge and colour (2026-12-22)

[One file](../../shaders/snow_surface.glsl) describes lying snow for summer's old snow, Bruna's drifts and winter. [The snow line](../../shaders/snow_line.glsl) and the weather still decide how much there is.

- **Surface** (`snow_relief`): drifts of 5 to 9 m along the wind, ridges the wind cuts into the packed crests, ripples in the loose snow, crumbs and grain. Each size fades out before it is smaller than a pixel or a baked texel, so it does not shimmer. A steep slope keeps less than half.
- **Edge** (`snow_edge`): a soft amount becomes a clear, ragged rim. Hollows keep snow, ribs lose it.
- **What it lies on** (`snow_ground`, `terrain_rm_shading_helpers.glsl`): the slope over 1.6 m in winter, over 0.9 m and 6 m for old snow. Do not use the pixel's normal or `g_nb` here: they hold clods of a few centimetres, and each became a cliff of its own (dark dots in winter, fibres in summer).
- **Order**: old snow is laid over the finished ground, after turf, clods and painted pebbles (`old_snow` in `terrain_rm_main_light.glsl`). Real stones are meshes and stand out by themselves.
- **Light** (`terrain_rm_main_gi.glsl`): the shaded side of a bump gets some blue light back, and single crystals flash within 30 m (`snow_glint`). The baked pictures carry no snow share, so `snow_of` reads it from the colour.
- **Round footprints and tracks** the ground is worked out per pixel. It must match the baked picture: `rm_bake_fetch_a` asks for steepness first, then for prints (bare rock stays rock), and the sun's gate uses `meshNormal`, as a baked pixel does (its own fine normal gave dark blots). The close-up soil grain stays off summer's old snow.
- **Colour**: `kSnowOld` also stands as a number in `scatter.frag`, `rock_form.glsl` and `cube_main_surfaces.glsl`, `kSnowFresh` in `deferred_lighting.frag`. Keep them in step.

**The list the owner gave (2026-12-29), and where each of it is:**

| | |
|---|---|
| Skylight | the sky's own light on the snow, blue in the shade: `sky_light.h`, `terrain_rm_main_gi.glsl` |
| Snowdrifts, crystal grains | `snow_relief`; since 2026-12-29 also the snow on roofs, walls and roads that are meshes (`deferred_lighting.frag snow_still`), which showed the tiles under it |
| Accumulation, snowfall | `engine/weather_surface.h`, `engine/rain_params.h` |
| Deformation, refill | prints and tracks (`track_stamp.comp`, `track_rim.comp`: falling snow fills them again); what is thrown out beside a track is loose and brighter, its floor packed and glossier (`g_snow_press`). Deep snow one wades through: the next section |
| Subsurface scattering | `snow_light`: the shaded side of a bump, and the cool glow of light coming through the snow toward you from a low sun. One text for the ground, for snow on meshes, and for summer's old snow on rocks |
| Glints | `snow_glint`, on all of those within 30 m |
| Powder | wheels: `car_smoke.h ground_dust` (snow is ground kind 3; only a thaw makes it too wet to fly: `dust_wet`); boots in thin snow: `game_loop.cpp`, legs in deep snow: `snow_feet.cpp spill` |
| Spindrift | `snow_blown`: from about 8 m/s long streaks run over the snow, the roads and the roofs with the wind. `VIBE_TEST_WATER_WIND=14` holds the wind |
| Ice halo | `compose.frag` "THE ICE HALO", when: `weather_forecast.h ice_halo` (winter, a sun that shines, some hours of the day, or a little snow falling in the sun). `VIBE_TEST_ICE_HALO=1` holds it |

Two faults found while looking at it: along every edge of the snow on bare ground stood a lip of up to 20 cm (the level rose by 12 cm
more "to bury the clods" whether there were any or not), which the displacement smeared into stripes on a beach - it now rises no
higher than what lies under it; and leaves held snow only where they lie flat, so bushes stood bright green in deep snow - they now
hold it at a slant too.

All but the light and the spindrift runs in the baked ground, once per texel. The water and the light builds of the shader keep the old rule (the water build is at the compiler's limit).

## Shadow edges without grain: what the ground tells Ray Reconstruction (2026-12-31)

In winter the soft edge of every shadow on snow was a grey speckle. The sun's rays carry noise that changes every frame, and Ray Reconstruction is there to take it out. It does
so by dividing the picture by the colour it is told the surface has. The ground is lit in its own shader, and `rr_guides.comp` told it the *lit* picture as that colour
(`color_as_albedo`), with a constant normal: so the noise counted as texture, on all ground. Soil and stones hid it, snow did not.

The ground now hands over its own colour and normal: `g_rr_albedo` (`terrain_rm_main_gi.glsl`) is the finished colour divided by the light that carries the noise (`rr_light`), so
glints, foam and wet sheen stay in it as detail. It goes into the G-buffer's colour and normal, which nothing else reads of a lit material, with `.a` = 1/3 as the mark.
What is laid over the ground afterwards must change that colour too, or its edges are taken for light: `paint.frag` (road paint) and `gpu_decal_apply.comp` (marks, blood) do.

Measured on held views: the change from frame to frame is 44 % smaller on half-shaded snow and 14 % smaller on a forest floor, steps one can see 60 % fewer; the detail of eleven
kinds of ground is within 1 to 5 %; no cost. Without Ray Reconstruction nothing changed: there the noise stands still on the ground on purpose (`terrain_rm_sun.glsl`).

## Deep snow, waded through (2026-12-30)

The owner: "absolutely make snow super nice". Until now winter's snow was a few centimetres everywhere and only within 26 m of the eye, and feet left flat prints in it. Now it lies 10 to 60 cm deep, and whoever walks through it makes a furrow.

- **How deep** (`shaders/snow_depth.glsl`, one text for shaders and C++; `engine/snow_depth.h`): drifts several metres across, thinner on road verges and towards water, none on paving. The marched ground, the patch mesh, stones (`ground_paste.glsl`), feet, wheels and bodies all ask this file. The drawn depth reaches 45 m and thins out to 130 m.
- **Legs** (`engine/snow_feet.h`, `vk_engine/terrain/snow_feet.cpp`): knee, ankle and ball of both feet of the 24 nearest people, from the drawn pose (`people_caps.cpp`). Each frame the stretch a leg moved through is pressed out, down to the sole. A foot that stands still or swings over the snow leaves nothing. Walking gets slower with the depth (`snow_depth::pace`, at most half).
- **The picture of the tracks** has two squares, one under the other: 64 m at 6 cm a texel, and in snow 25.6 m at 2.5 cm (`track_near.glsl`; read both through `track_dr`). Edges break off in clods and slump, crumbs lie a hand further out (`track_rim.comp`). A group of 8 x 8 texels first lists the marks that can reach it.
- **The mesh** gets two finer levels in snow (12.5 cm within 18 m, 6 cm within 9 m), so the furrow has a real outline.
- **On people** (`people_caps.glsl people_snow`): crumbs and a dusting on boots and shins, as high as they waded and a hand over it; off again in half a minute. Hair and shoulders turn white only while snow falls and a little after: before, everybody out of doors in winter had white hair. The amounts travel in the unused `.w` of the capsules.
- **Clods and powder**: by how much snow a leg pushes aside, so a slow step spills little and a run throws it up.
- **Cost**: within 0.1 ms on open ground, 0.2 to 0.8 ms on a white hillside, nothing in summer. Beyond 26 m the slope of the snow comes from the noise's own derivative (`snow_layer_hg`), once a pixel. Worked out from three heights it cost 2.8 ms on a hillside.

To look at it: winter, `VIBE_TEST_WALK=walk VIBE_TEST_TPS_ORBIT=150,2.6,1.25,0.9`. The winter shaders are not in `warm.sh`: until they are compiled a flat stand-in ground is drawn, so take the first picture with `VIBE_SHOT_WAIT_FULL=1`. Tests: `[snow_depth]`.

## The border range (2026-12-23)

A wall of mountains runs 130 km parallel to the coast behind Mount Bruna: x from -5600 westward for 16.4 km, z from -65536 to +65536, nearly as tall as the volcano. [make_range.ps1](../../tools/range/make_range.ps1) compiles and runs `Range.cs`, which lays the ridges out and erodes them, and writes `levels/city/world/range.vgeo`. The game adds those heights to the land: `src/engine/range.cpp` on the CPU, `shaders/range.glsl` (binding 83) in `rm_world_h`. The two must give the same height: `tests/test_range.cpp`.

**Foothills** (2026-12-30, the owner: "mountains should not start suddenly. Rolling hills"). The range rose out of a plain that was flat to the metre. The last pass of
`Range.cs` (`Foothills`) lays a belt of round hills along both feet, a kilometre from top to top and 30 to 110 m high, with humps of half that length on them: from
x -5720 westward, full after 1.7 km, and from x -21900 eastward, full after 2.9 km. They fade out where the mountains themselves reach 70 to 400 m, so no ridge moved, and
keep off the volcano's survey (x > -7650, z -250 .. 7300), the rivers (190 to 990 m), the two bays of the sea that come in over the range's east edge (`Sea`) and the
ground of a village the rule had put there (`Villages`: the rule finds villages by the land, and a hill or a filled bay kilometres off moves them; `[settlements]` says so).
The mean height at x -7000 went from 7 to 42 m, at x -18000 from 33 to 88 m.
Nothing of it costs a frame anything: they are samples of the same file. After a change of them the road over the mountains has to be laid again (places.md).

`rangeClimateY` lowers the height that decides woods, turf and snow, so the tree line and the snow line sit at a natural share of these much higher slopes. Change the shape in `Range.cs`, run the script, then the `[range]` tests.

In `compose.frag` ("THE LONG RANGE") the far range fades by the distance its march found. Only what stands out of the plain counts as the range. The plain inside its box fades as all other land does, or the box shows as a pale rectangle from the air.

## Lava streams on the cone (2026-12-23)

**Close up** (2026-12-25; the owner: "has some artifacts closeup"). Two were found in pictures from the bank. *A straight cut across the
stream*: the path is made of straight pieces and the distance along it jumped where the next piece took over. `volcanic_ground.glsl
lavaCurve` holds a place between the lines across the stream at a piece's two ends, which neighbours share. *Combed lines in the
bright patches*: the ray went through the crust in 12 even steps, each drawn as a stair. It takes up to 24 near by, from another depth in each pixel
and frame, and halves in on the crossing. The hottest melt is orange to yellow now; it went to pink on the screen.

[lava_streams.py](../../tools/volcano/lava_streams.py) follows the slope from places below the rim and writes the streams' courses to `shaders/lava_streams.glsl`. Each comes out of the rock and goes back into it before the foot of the cone. `lava_stream_flow.glsl` draws crust plates that ride on the melt, `volcanic_ground.glsl` the burnt ground beside it. The same courses feed the lamps (`render/lights.cpp`), the glow and fumes (`fx.cpp`) and the heat haze (`render/lens_fx.cpp`). Stones and tufts keep off them.
- **The flank streams from afar** (2026-12-26): between 300 and 1100 m a hair-thin red thread takes over from the stream as it is, the burnt bank fades out (250 - 900 m), and full daylight leaves a tenth of it (`shaders/volcanic_ground.glsl` `brunaStreams`, `brunaBurnt`; the haze's glow: `fx.cpp` `thread`).

**Thickness** (2026-12-23, evening). `volcano.cpp stream_beds` gives a stream a bulge, so the land itself stands up between the banks. On it `lavaBody()` (`volcanic_ground.glsl`) follows the eye's ray down through a layer of crust plates to the melt. A place glows by how deep it lies in that layer. The layer flattens out between 45 and 110 m. By day the liquid keeps a red thread out to kilometres (`lavaSeen`), while its haze stays off (`fx.cpp`) and its light on the banks is small.

## Broken rock (2026-12-23)

`shaders/rock_fracture.glsl` fills the size between a rock's sculpt and its scan, from a hand to a few metres: blocks along the region's bedding, each face tilted a little, dark joints, pale edges, streaks of water and rust. It depends on the world position only, so a formation and the cliff behind it break along the same lines. Used by the rock meshes (`cube_main_surfaces.glsl`) and by steep ground (`terrain_rm_main_ground.glsl`). It fades out where a pixel covers more than 45 cm.

## Mount Bruna ground detail

The 3 m survey defines the mountain, crater, old flows and road cuts. The [survey loader](../../src/engine/volcano.cpp) adds the last three octaves of the island's [terrain noise](../../src/engine/terrain_noise.h) at 25 cm spacing. Each octave rotates the sampling plane and adds its gradient to the erosion term. The relief fades out across the edge of the survey, below the foothills, on the highest rim and at the vent. The pass, fuel stop and parking apron keep their surveyed heights, with relief increasing gradually between 7 and 15 m of survey road distance.

The renderer packs a 2048 × 512 repeating relief field below the original height map in binding 81. A duplicate row and column continue the filtered edge. The file format and binding 82 stay unchanged. [The shared coordinates and weights](../../shaders/bruna_relief.glsl) keep the patch mesh, terrain rays and CPU contact queries aligned. The interior of the mountain skips the world map lookup. Only the feathered margin needs both heights.

In the ground material pass, bare summit rock retains the full strength of the island's rock and scree normals above the normal summer snow line. The mineral colour is integrated before the open ground, loose stones and their contact shadows. Winter cover is applied afterwards.

The `[bruna_relief]` tests check the packed field against CPU heights on all four flanks and measure the midpoint's deviation from a straight slope over 0.5, 1 and 2 m. The reference samples use the ordinary island terrain at nine octaves. The `[volcano]` tests also cover the pass, lookout, parking, fuel station and liquid lava channel.

## Loose stone and high plants on Bruna

The [stone carpet](../../shaders/tuft_place.comp) used to stop at the island's summer snow line, about 150 m up, which left the upper mountain with boulders and no small stones. On the cone it now follows [a rule of its own](../../shaders/bruna_stones.glsl). Clinker lies thickest along the levees of the old flows, in the gullies and on the benches below steep ash, with thin gravel between them. Cliffs, snow drifts, woodland, the pass and the liquid lava thin it out or keep it clear. The two rules blend between 92 and 150 m.

The stones use the angular meshes and range from 2 to about 50 cm, closing the gap to the blocks of the outcrop stream. They have no colliders. Moss campion, saxifrage and bent grass hold on in sheltered hollows up to about 880 m.

Stones pile up against the upper side of each boulder and trail away below it. `bruna_foot` in the placement shader finds the first block of a cell from the same hash as `bruna_rocks.h` (keep the two in step). Patches of fine gravel alternate with patches of blocks. Lichen grows on the larger stones up to about 900 m, and a few plants stand in the lee of boulders.

The ray march for painted pebbles in `rm_patch_hit` fades out on the cone, because real stones lie there. `brunaField` blends the survey with four fetches in the bake, ground and hit passes. The sampler's own blend moves in 1/256 of a 3 m texel, and slopes taken over 2 cm of those stairs drew a net over steep ground and cut holes in small stones.

GPU time per frame on an RTX 4080 at 1280 × 720 without an upscaler, means of 8 or 9 profiler reports, one run each. "Before" has the stones switched off and neither fix:

| View (x, z) | Before | After | `terrain_hit` before | after |
| --- | ---: | ---: | ---: | ---: |
| -2290, 3400 | 7.43 | 6.24 | 1.47 | 0.19 |
| -1712, 3300 (road) | 7.02 | 6.93 | 1.65 | 1.49 |
| -2420, 3330 | 8.80 | 7.72 | 2.97 | 1.58 |
| -4300, 3080 (old lava) | 12.39 | 7.22 | 3.37 | 0.24 |

The placement reads the survey and crust textures the terrain already keeps, at bindings 81 and 82. It adds no candidates, buffers or textures. `VIBE_NO_BRUNA_LITTER=1` switches the rule off for comparisons and `VIBE_LOG_GRASS=1` logs the number of stones at each level of detail. The `[litter]` tests run the shared rule over the whole survey.

Away from the volcano `shaders/stony_land.glsl` decides where the ground is stony, for the ground's colour, the loose stones and the blocks alike. Besides its stretches of open country it covers most of every mountain from about 70 m up, the castle's own as well.

## Columnar basalt on Bruna

[Basalt outcrops](../../src/engine/bruna_columns.h) follow the thickness of the old flows and the slope of the surveyed ground. A 96 m cell can expose one band. A site near the pass must slope toward the road, keeping the downhill view open. The tops of the columns step down where the hillside recedes behind them. A breach cuts through the rows and smaller fragments rest on their long sides across the slope.

The [object stream](../../src/engine/vk_engine/places/objects.cpp) uses seven reusable shaft shapes and three broken sections. Each standing column has a box collider. The smaller fallen pieces are visual only. Every piece checks its footprint against the pass, other roads, built ground and active lava. A group with fewer than six standing columns is discarded. The `[volcano][rocks]` tests check the shape bounds, buried bases and clearances across the survey.

## Ground cover and cooled lava on the high pass

The [streamed ground grid](../../src/engine/vk_engine/nature/veg_stream.cpp) follows the camera when it is within 390 m of the surveyed woodland slopes. Away from the cone this retains the previous cutoff of 450 m above water. The old grid clipped elevations at 192 m and disabled planting on higher ground.

The grid still uses one RGBA8 texel per metre. [CPU packing](../../src/engine/near_ground.h) and the [shared shader decoder](../../shaders/near_ground.glsl) store heights from −64 m to just below 4032 m with a step of 1/4096 m. Row zero still holds the origin and marker. Alpha still cuts out paving and structures. The grass, stones, tree roots, contact shading and runoff all read the same heights. Only the coarse ray step keeps the lowland shortcut below 188 m, since steep terrain can rise several metres within a texel.

Low scrub spreads in small groups along sheltered flow margins and road banks. Each shoot checks its own slope, clearance and height. The centre of a cooled bed permits loose stones while excluding grass and scrub. Within the bed, slower reaches develop curved ridges across the local flow direction. Overlapping ridges keep the taller crest. The same 15–31 m road clearance as the levees applies. The ground shader adds split plates, pale edges and lichen to the older stone.

To check the roadside at eye level, run the game test with `VIBE_TEST_VIEWS=300:-2464,-9999,4320,.77,-.08,14.4/-5060,-9999,3092,-1.32,-.4,14.6` and `VIBE_LOG_NF=1`. The first view looks along a switchback and the second down the western flow. The negative height requests ground placement in either survey. Check the log for a new ground grid at both positions. The `[volcano]`, `[forest]` and `[runoff]` tests exercise coverage, road clearances, height packing and interpolation.

## Old lava flows and regrowth on Bruna

[Bruna’s survey loader](../../src/engine/volcano.cpp) traces eight old flows from breaches in the rim and vents on the flanks. The local gradient steers each flow. A broad slope sample lets it cross the more recent road cuts. The flows narrow on steep faces and spread into lobes on gentler ground. Raised levees follow the margins of the lower channels. This relief goes into the same height samples that vehicles, walkers, rolling rocks and the renderer read. It fades out between 31 and 15 m from the pass.

The [ground shader](../../shaders/volcanic_ground.glsl) reads a single filtered channel in the crust texture at binding 82. The neutral value is 128. Lower values mark eroded channels and higher ones mark the old flows. The original runoff data remains available to the CPU. The cooled beds have dark fractured centres, rusty shoulders and patches of lichen. Loose blocks favour the raised margins. The hot crater keeps its own shading.

The [woodland mask](../../src/engine/bruna_trees.h) favours sheltered ground on all four sides. The west stays drier than the eastern pass. Mixed woods give way to shorter pines and thickets uphill, leaving exposed rock above the treeline. The [tree stream](../../src/engine/vk_engine/nature/veg_stream.cpp) uses one candidate per spot for both standing dead and living trees. Both thin out over old lava. Tree centres stay at least 12 m from the pass. The `[old_lava]` tests sample all four sectors, the flow margins and cores, and the material data sent to the renderer.

On Bruna the [ground flora pass](../../shaders/tuft_place.comp) uses woodland density to grow short grass, ferns and herbs above the lowland summer snow line. The near ground mask still excludes paving, and winter snow still covers the smaller plants.

With the 2,000 m survey, forest density 1.8 and bush density 1.6, the western view at (−5394, 595, 2915) streamed 76,435 plants into 180,000 slots. The view along the pass at station 2387 streamed 56,370. The final vegetation scans took 0.33 and 0.31 ms respectively, with no pending cells in either view.

## Mount Bruna rockfalls

The [rockfall selector](../../src/engine/bruna_fall.h) looks for an exposed ledge above 500 m, away from the vent, pavement and parking apron. On foot it samples the slopes ahead of the walker. While driving it follows the car's velocity and favours banks above the road. It first checks after seven seconds at altitude, then leaves 39 to 75 seconds between falls. A failed search retries after three seconds.

Each fall releases three to five stones in succession. A prop already occupying a launch point prevents that stone from spawning. [rock_fall.cpp](../../src/engine/vk_engine/nature/rock_fall.cpp) draws four of the stone carpet's scanned stones, with motion vectors and shadows. The same stones' coarse level forms the Jolt convex hulls. Each body has its own mass, spin and initial speed. A sudden change in velocity triggers spatial sound, dust and grit.

Bruna lies beyond the home heightfield. One 104 by 104 patch samples the surveyed ground at 1.5 m intervals. The debris layer keeps the patch out of the car's wheel queries. Stones retire before reaching its edge. The patch retires with the last stone, after 24 seconds, on leaving the home region or when the observer moves more than 190 m away.

The dust is the cars' smoke (`rock_fall.cpp dust_fall`): one stone at a time leads the smoke volume and the others add to it.
The cloud follows the stones toward the viewer and stays where it was nearest. Outside the volume's reach there are dust particles.

The `[rockfall]` tests exercise source selection along the pass, a rigid body bouncing and sleeping on a patch, and deflection by a walker. `VIBE_LOG_ROCKS=1` logs the source, terrain preparation time and strong contacts. A 423 m drive through stations 3378 to 3432 on the 2,000 m survey took the car past three falling stones. The patch took 0.40 ms to prepare and cleared after 18.94 seconds.

The dust is small on purpose (2026-12-23, evening): a puff where a stone strikes and next to nothing where it rolls (`dust_fall`, the two masses).

## Giant boulders (2026-12-24)

[giant_boulders.h](../../src/engine/giant_boulders.h) lets a block break loose on a steep place and run down the real ground: it gains by the height it loses, loses by its own drag, and lies where nothing is left. A size up to 2.7 is some 20 m across. [bruna_giants.h](../../src/engine/bruna_giants.h) is the volcano's list (about 170, nine of them huge), a pure function of the survey, so trees keep off it as well (`in_giant`). `rock_formations.cpp place_giants` stands them up (why 14) and makes a smaller list below the other steep mountains near home on the drawn ground, 18 ms in all.

The six pieces (whole, tall, slab, split, fallen half, burst) are photographed rock since 2026-12-31: `giant_*` in the boulders' kit ("The boulders are photographed rock too"). `VIBE_NO_GIANT_BOULDERS=1` leaves them out. Tests: `[giants]`.

## Mount Bruna

The home island's southwest volcano is centred at x −3064.635, z 2984.268. Its highest rim is 1,000 m above the 20.9 m water datum. An offset vent, broken inner walls and a collapsed western flank surround the crater floor. Hot seams animate before atmospheric scattering. A wind-blown column and short arcs of incandescent ejecta use the existing effects pass. These are visual effects.

Run `tools/volcano/make_volcano.ps1` to rebuild both files in `levels/city/world`. Keep them together when packaging a release.

- `bruna.vgeo` contains a raw DEFLATE stream of two RGBA8 images. The 2305 × 2305 field has 3 m spacing from (−7140, 108). RG stores height in 1/32 m units, B stores the distance to the pass in eighths of a metre, widened to cover the turnaround and parking apron and A blends into the old island. The 1024 × 1024 material stores clinker relief, oxidation, drainage and joint coverage.
- `bruna.route` is the pass centreline in x, height, z order. The map, radar, streamed guardrails and test driver share this survey. The pass is a dead end for player vehicles. Commuters stay on the ring.

`engine/volcano.cpp` and `shaders/volcano.glsl` apply the field before the existing highway shelf so that the ring owns the join. Scene bindings 81 and 82 hold the grid and the packed rock material. Read the grid at level zero and decode the linearly filtered height bytes together. Both tyre contact and terrain patches follow the same road cut. The rock and plant placement tests reserve the shoulders.

The `[volcano]` tests check the crater, water datum, road continuity, grades and crossfall. With the vehicle test driver, `VIBE_TEST_DRIVE=road:bruna:9:2274:2298` follows a bend starting at survey point 2274. The arguments are target speed in metres per second, first station and exclusive end station.

## Lava on Bruna

The vent is 56 m west and 28 m north of the crater centre. The [terrain generator](../../tools/volcano/Bruna.cs) fills its lake to world height 897.25 m. A channel bends southeast through the lip to a cooling fan at 88 m along the outlet axis, about 3.7 m lower. The banks start outside the molten footprint to leave room for filtering between survey samples. The same ground supports the player and vehicles. Lava is a visual effect.

[Flow coordinates](../../shaders/lava_flow.glsl) define the banks for both the shader and outcrop placement. The [lava material](../../shaders/volcanic_ground.glsl) runs after the static material bake in the full and startup renderers. It advects two scales of fractured clinker over the lake and into the spillway. Two overlapping time intervals limit texture stretching at bends. The core stays bright as the edges cool. A height check keeps the glow off displaced terrain.

[Spatter](../../src/engine/bruna_activity.h) shares the surface animation clock. Each fragment keeps its launch point and follows a ballistic arc. The vent and two stretches of the spill supply local light and heat shimmer inside the crater. Steam picks up warm light from below. The [volcano tests](../../tests/test_volcano.cpp) check the elevation field, both sides of the channel, rock clearance, light placement and the flight of each fragment.

## Bruna eruptions and steam vents

The [eruption clock](../../shaders/bruna_activity.glsl) varies the onset and pressure of each burst.
Both C++ and the terrain shader read the same clock. Fragments follow ballistic arcs and cool as they fall.
The ash column uses the local wind direction and speed. Its base picks up light from the vent.
Cliff meshes and loose rocks check their footprints against the hot area before placement.

The [steam vents](../../src/engine/bruna_activity.h) sit on the sulphur beds and the uphill banks of five bends.
The pass survey fixes each roadside vent 18 m from the centreline. The placement check also accounts
for the other lane of a switchback and the parking apron. The small plumes fade out at 360 m.

The [rumble](../../src/engine/bruna_sound.h) reaches the listener after the sound has travelled from
the vent at 343 m/s. The spatial mixer handles terrain, distance and the vehicle cabin. At 1,400 m
the sound fades out. Use `VIBE_LOG_AMBIENT=1` to check the listener distance, pressure and gain.
The `[volcano]` tests exercise terrain clearance, the animation clock, wind drift and sound timing.

## Erosion on Bruna

The [bake](../../tools/volcano/Bruna.cs) traces runoff on the cone before the road cuts. Each cell passes its accumulated water to lower neighbours in proportion to the fourth power of the downhill grade. Variations in rock hardness interrupt the channels. The bake lowers the exposed ground along them, preserving the shoulders, lookout and summit. The inner crater has a broken rim, two ledges and fans of loose rock above the vent.

The [ground shader](../../shaders/volcanic_ground.glsl) samples the blue channel once across the 6912 m survey. Each texel covers 6.75 m. It uses this map to darken exposed basalt in the gullies. The other three channels repeat at several scales. The fine detail blends three projections using the surface normal so it follows steep rock faces. Rebuild terrain shaders when updating the channel layout. Bump the Bruna key in `ui_map.cpp` after a change to the elevation survey so cached relief is regenerated.

## Bruna pass

The [terrain generator](../../tools/volcano/Bruna.cs) scales the relief above the apron before cutting the road. The 24.63 km pass climbs the eastern, sea-facing slope. The traverses follow the broad spurs between 17 hairpins and reach a maximum grade of 10.9%. The carriageway sits up to 5 m below the contour profile, with 1.8% crossfall towards both shoulders. The upper turnaround is at (−2838, 2836), about 952 m above the sea.

The first 260 m around the west ring junction keep the original approach and crossfall. The new profile blends in over the following 300 m. Even small height changes at the junction can move the route the island road planner finds. After a bake run `vibe_roadbake` from the project root and check `--junctions --strict` and `--check` to verify the whole network.

During the bake, the pavement, rail footings, parking terrace and turnaround fix the height of the ground. Between them a screened Laplace solve balances the surrounding terrain against the four neighbouring heights at each grid point. This gives adjacent switchbacks a continuous slope. The influence fades toward the crater lip and the outer edge of the grading area. Small gullies and rock ridges return beyond the shoulders. The game loads the finished field.

After changing the grade, rerun `tools/volcano/make_lookout.py` in the modelling tool so the rocks and their collision boxes follow the new ground. The `[volcano]` tests sample cross-sections along the climb to catch steep banks and unsupported road edges.

## Lava rock on Bruna

The [outcrop stream](../../src/engine/vk_engine/places/objects.cpp) uses [Bruna’s lava distribution](../../src/engine/bruna_rocks.h) above 110 m on the survey. Noise stretched radially from the vent concentrates blocks in broken bands down the flanks. An existing outcrop can anchor a group. Each 5 m ground cell belongs to the 32 m streaming cell containing its centre, including when a fragment lands across a boundary. The stream shares the ten boulder meshes, their detail levels and the 200 m loading radius with the ordinary outcrops.

Each block checks the ground under its own footprint, the road survey, built surfaces and rock exclusions. The placement samples the full drawn height plus relief at the centre and four points around the foot. The lowest probe limits the base height. Medium and large rocks use the object field’s nearby collision boxes. Small fragments are visual detail. The [rock shader](../../shaders/rock_form.glsl) shades fresh fractures charcoal, varies oxidation across the weathered faces and collects pale ash on top. The `[volcano]` tests check clearance, burial and the distribution of sizes across three elevation bands.

## Bruna windward woods

The eastern switchbacks climb through mixed woodland. The [forest mask](../../src/engine/bruna_trees.h) blends patches 210 m and 53 m across. Canopy cover thins from roughly 350 m and ends by 715 m above sea level. The [map and tree stream](../../src/engine/terrain.cpp) share the same mask on both sides of the mountain.

The [ground shader](../../shaders/volcanic_ground.glsl) matches those patches in home coordinates. Turf reaches above the trees and breaks up around gullies and steep cuts. A 54 m layer of fractured stone fills the gap between the broad weather bands and the chips. With ground layers enabled, the terrain pass adds the fine contrast and normals of the loose stone scan after reading the ground cache. It fades with pixel footprint and distance and leaves the paved road and lookout clear. Patches of green ground use the turf scan to break up the scree. The [atmosphere blend](../../shaders/compose.frag) checks the direction to the cone in the planet frame so that the distant plain cannot fade out the rim at eye level.

## Standing dead trees on Bruna

The [tree stream](../../src/engine/vk_engine/nature/veg_stream.cpp) reuses the leafless spruce and oak models on Mount Bruna. Each spot can hold one tree. [The slope rule](../../src/engine/bruna_trees.h) favours gentler ledges and varies the density in patches roughly 32 and 128 metres across. Trees become smaller and sparser uphill, disappearing by 715 m above sea level. The pass has at least 12 m of clearance from its centreline.

The stream, tree shadows and rendering measure the camera height against the mountain surface, capped at the upper limit of the dead stands. That keeps trunk collision active near a driver on the pass. The `[volcano]` tests sample the survey, compare three elevation bands and check the height used for collision and detail.

## Trunks, feet and dead trees

`eztree.cpp` puts smoothed rings between the grown ones on the nearest mesh, with a slightly
uneven thickness, so a trunk bends instead of folding. A foot on a slope is one piece with its trunk:
`tree_roots.h foot_hold` keeps the part on the trunk's wall with the trunk and gives the
ground only the roots further out (`veg_roots.glsl` is the twin). The foot carries the trunk's
bark. Broken dead trees keep a few long limbs and short splintered stubs; dead bark is grey.

The buttress sections in `tree_roots.cpp` stand upright near the trunk. Square to their own steep centre line they leaned out,
and old trees had an open collar round the foot (test "no buttress stands clear of the trunk"). In the streamed world
`tuft_place.comp` reads the trees' feet from the near-field bake, so no stump or log is laid inside a living trunk.

## Rocky stretches away from the volcano

`shaders/stony_land.glsl` (`stonyLand`) says where the open land is rocky: about a fifth of it, in stretches some hundred
metres wide, never by the castle, the shore, a road or a built place. Everything asks the same rule: the stone carpet
(`stone_carpet.glsl` and its twin `stone_carpet.h`, `scarpet::stony`), the scree layer on the ground, the grass that gives way
and the boulder groups (`places/objects.cpp`: at most 1.15 m in radius and never the two large kinds, whose half-sunk tops are smooth domes). `tests/test_stone_carpet.cpp` prints some of the places.

**The headland behind the sea cliffs** (`stonyHeadland`, 2026-12-28) is high but no mountain: only a seventh of the rule is left
there, the grass (`tuft_place.comp`, which ends it at 52 - 70 m elsewhere) grows 40 m higher, and few stones lie along the cliffs'
edge. Before, Raven Point stood on a heap of rubble: a rich rocky stretch lay by chance just there. The grass costs 0.3 - 0.8 ms
on the clifftop (6.6 - 6.9 ms a frame, was 5.8 - 6.5), what a meadow costs anywhere; the land behind it is 0.2 ms faster.

## Mountain ground: what it costs

On the range most ground close by is too steep for the baked ground texture and is worked out per pixel. The sun shadow of the
land (`calcShadow`) reads the near-field bake there too, between decoded texels (`nf_height_lin`), instead of the whole
landscape formula at every step. `VIBE_PROF_SWEEP=40 VIBE_PROF_SWEEP_ONLY=terrain` measures the parts: compare the steps that
set a skip bit with each other, not with `base`, because a skip bit also bakes the ground again.

## Bruna Lookout

The east shoulder below the rim has a level parking terrace at (−2520, 851.03125, 3195), about 830 m above sea level. The pass continues uphill from the turnout near survey station 2863. The home map has a parking marker and the Location menu puts the visitor on the central crossing. The binocular viewers are scenery.

[Bruna.cs](../../tools/volcano/Bruna.cs) shapes short gullies into the older slopes and blends the terrace into the road crown. The surveyed height, collision surface and pavement mask are baked together. Both tyre grip and tyre effects use the mask. The same guardrail segments are omitted from drawing and collision across the entrance. The [ground shader](../../shaders/volcanic_ground.glsl) exposes layers in steep faces and suppresses lane wear inside the lot.

After a terrain change, run the terrain bake first. Then run Blender in background mode with [make_lookout.py](../../tools/volcano/make_lookout.py) to seat the rocks on the new survey and regenerate the meshes, sidecar and paint. Ship the whole [bruna_lookout](../../levels/city/places/bruna_lookout/) package with the world files. Its 14 ordinary bays can receive parked cars. The two accessible spaces face the step-free crossing.

## Parking on Mount Bruna

The white saloon and black muscle car keep their fleet numbers and start in two ordinary bays at Bruna Lookout. The [parking layout](../../src/engine/bruna_parking.h) reserves both bays when the lookout streams in, keeping scenery cars and their collision boxes out of those spaces. The accessible bays and crossing stay clear.

At the top, the SUV, roadster and pickup face into the turnaround. The last three survey points define the approach. The cars follow the outer arc, leaving the central 7.4 m radius clear for turning and fast travel. The `[volcano]` tests check the marked bays and the pavement under the summit cars.

## Local solar time and planetary night

`planet_sun.h` defines the celestial pole, east and the noon meridian in the planet's frame. The sun direction setting turns all three about home's vertical. `environment.cpp` uses that basis for the sun and moon, then projects each into the player's chart. The HUD, pause screen and time controls display local solar time. It advances four minutes per degree east, wraps at midnight and uses home time at the poles. The slider, weather presets, saves and network still use the home clock. Setting the day length to zero holds that clock while travel still changes local time.

The ground light can become twilight or moonlight while a large part of the visible globe remains sunlit. `render/frame.cpp` sends the original daylight, sky fill and true sun direction in the camera chart to the composition shaders. Between 18 and 80 km, `compose_planet.glsl` blends from local lighting to sunlight calculated separately at each surface point. The same geometry places the atmospheric sunset, the reflection on water and the planet's shadow on the clouds. A faint airglow outlines the dark side. Above the air, the planet occludes the sun at its curved horizon. When the clock is disabled the manual sun direction remains fixed relative to the planet.

To check a full circuit, hold home at noon, set the sun yaw to zero and move east in home coordinates. At 9,990 km the clock reads 18:00 and the day and night boundary crosses the centre of the disc. At 19,981 km the clock reads midnight. The opposite arc returns through dawn. Regional cloud humidity blends into a second chart centred opposite home, where the original chart stretches into radial streaks. `tests/test_renderer_budget.cpp` checks the observer transforms, local minute, rollover and complementary arcs of the weather charts.

## Distant object occlusion

The [terrain hit pass](../../shaders/terrain_rm_main_hit.glsl) checks for land between the end of the near pass at 1,500 m and the nearest object in the depth buffer. A miss in the near pass alone used to let the distant cooling towers show through ridges. The distant search stops at the actual depth of the object or vegetation. Extending the near pass’s tolerance to that range could let a surface behind a visible tower cover it when the terrain depth is capped. The stream check still runs for objects in the water.

The [fixed views](../../tools/perf/views.sh) include `power_ridge` looking north over the hills, `power_bruna` looking through the volcano towards the station and `power_clear` looking across the bay. Run them with `VIBE_NO_HIZ=1` to check the terrain even when the previous frame would have culled the station. The ridge must hide the parts below its skyline, Bruna must hide the entire station and the bay must show both towers.

## Distant land and sea

The sky pass and the terrain fade use the same projected pixel size. `render/frame.cpp` passes the vertical width of a render pixel at one metre in `u_exposure.misc.y`. `planet_detail.glsl` scales it by distance and accounts for the area a grazing ray covers. The final pass can run at a different resolution and still choose the same amount of detail.

`compose_planet.glsl` samples the terrain height and the shared summer snow line while the hills are visible. As they shrink, regional fields take over. Their gradients give the slopes a sunward and a shaded side. Summer snow concentrates on crests. The map controls the shelf around the coast and inland lakes keep their seasonal colour. Only distant colour uses the filtered coastline in `world_map.glsl`. Ground heights still use every bay and cove. The [cloud pass](rendering.md#clouds-from-the-ground-to-orbit) measures the width of its own rays and blends small towers into the coverage of their weather front.

Local exposure measures the scene before the final terrain blend. To avoid a bright arc at the end of the terrain draw distance, `compose.frag` uses global exposure across that join and eases local contrast back in on both sides. At the geometric horizon the surface fades into the sky as seen from an aircraft. In orbit the atmosphere on both sides of the limb shares a tangent colour and optical depth. The star pass skips rays below that horizon before evaluating sky brightness.

For visual checks use a coastal view at 13.5 km, a downward view from 36 to 100 km, an oblique view at 620 km and a full globe at dusk. Keep the camera, clock and wind fixed between captures. The renderer tests in `tests/test_renderer_budget.cpp` cover resolution, grazing rays, the horizon and the cloud transition.

## Landscape colour and plant placement

The ground and grass share the palette in `scene_ubo.glsl`. Two rotated fields carry the dry and wet colours across the meadow and its blades. Above 42 m the upland palette gradually takes over. The two existing noise samples that control bare ground and snow also vary the mix of moss, straw and exposed rock. Their product still sets the snow line. The grass mask, the snow mask and the shape of the land stay unchanged. Outside the central grass map, the same fields that warp the turf patches also vary their green cover and brightness.

The terrain skips meadow tint on bare ground, red earth above its elevation limit, and distant canopy and turf detail where their weights are zero. [Grass dispatch](water-and-vegetation.md#foliage-rendering) checks the 16 placement cells against the distance limit before generating individual points. For ground plants it also tests both side planes. Each square includes the jitter, child disc and rounding allowance. A square touching the view still takes the regular per-clump tests. The sea and wild flora keep their own visibility rules. `tests/test_veg_lod.cpp` uses the shader functions from `grass_lod.glsl` to compare whole cells with individual children.

Median GPU milliseconds over the last 19 frame reports with the full terrain shaders active on 2026-12-19. These were fixed daylight views on an RTX 4080 at 1920 × 1080 with a 1421 × 799 internal resolution and a 400 m grass setting. Each pair shows the earlier and updated builds. The river test used `VIBE_LOG_GRASS=1` in both runs, so its placement time includes the individual passes.

| Eye position (x, y, z) | Ground | Plant selection and placement | Whole frame |
| --- | ---: | ---: | ---: |
| Hills (829, 182, 1247) | 3.61 → 3.52 | 0.60 → 0.53 | 11.88 → 11.76 |
| River (948, 39.6, 492) | 3.00 → 2.97 | 1.08 → 1.06 | 11.91 → 11.87 |
| Quarry (-457.4, 92.9, 396.9) | 2.52 → 2.47 | 0.52 → 0.50 | 9.29 → 9.28 |

These captures exclude driver compilation. Differences in overall frame time were small. Moving cameras, streaming and other GPUs can give different results.

## Kept ground: beside roads and between buildings (2026-12-27)

The owner: "more photorealistic terrain and plants ... specially the places near roads between buildings, where we have grass or no grass". Until then the open country's ground ran up to the walls and kerbs: dried mud with its cracks, broken sward, outcrops, loose stones and heather in front gardens, and beside the asphalt a bare strip of grey-green paste.

**The rule** ([kept_ground.h](../../src/engine/kept_ground.h), tests `[kept]`): a share 0..1 from what the engine knows already - the boxes grass is cut out of (`home_grass_cuts_`) and the distance to a road's verge. The larger the footprint, the wider the ground kept round it: 1.35 x the root of its area, 1.5 to 22 m. A new place has kept ground without a word about it.

**How it travels.** The near ground's bake ([veg_stream.cpp](../../src/engine/vk_engine/nature/veg_stream.cpp)) stamps it into the lowest three bits of the packed height (2 mm at most; `near_ground::tag_kept`); shaders read it with one gather (`near_kept`). Readers: the terrain's features (`g_grc_kept` in `ground_relief_cells.glsl`), its colour and normal (`g_rm_tidy`: no scree, pebbles or stony layer, a turf floor in their place), the plants (`tuft_place.comp`: communities 7 = kept turf, 8 = its unmown edge along walls, kerbs and verges), the blades' hue and deadness (`scatter.vert`; the share rides in thirds, + 200 each, on the green's whole part next to the snow line), the outcrops' meshes (`objects.cpp`), the rocks' foot (`ground_paste.glsl`).

**The verge.** The cut mask's values 64..100 are a road's verge from its gravel to its outer edge (`near_ground::verge`). Its soil is a scan, slot 94 `kTexVerge` (`assets/terrain_pbr/grass_path_2`, 1.9 m a tile), laid over the gravel by height; tufts stand where the ground shader draws them (`verge_tuft` in `tuft_place.comp` is the twin of `hw_tuft`: keep in step). All of it is in the baked ground pictures, so a frame does not pay for it.

**Paving on a verge.** The verge was bare before, so pavements laid on one never had to declare that no grass grows there. They need not now either: a package's low solid boxes, a stride wide, on a verge are footprints (`package_stream.cpp` "PAVING ON A ROAD'S VERGE"); the bus bays' footways are entered by `highway_furniture.cpp` ("bus_bays").

**Cost** (2560 x 1300, four views, medians): the frame 12.50 -> 12.48, 10.85 -> 10.89, 12.39 -> 12.43, 12.12 -> 12.24 ms; the plants' pass 0.10 - 0.16 less, the ground's hit up to 0.25 more, as lower turf hides less of it. Engine memory on the card + 8 MB. Flicker (`tools/perf/flicker.sh`): 7.18 -> 7.28 and 16.3 -> 14.9.

**Slats on steep banks** (2026-12-28). The road's field has a texel every 4 m, and the card's bilinear weights have 8 bits: the distance to the road goes in steps of 1.6 cm. Where a shelf meets land twenty metres higher or lower that made risers of 2 cm along the road, and the bank was drawn in slats, its scanned rock cut to strips. Within 40 m of the eye and between 7.5 and 36 of the road's measure `rm_hw_dh` (`road_field.glsl`) now blends the four texels itself. The same can show wherever a height comes from a coarse picture read by the card: read it by `texelFetch` close by, as `nf_height_lin` does.
- **No ledge between two roads that join (2026-12-28).** The land beside a road lies at the NEAREST road's height, so where a
  side road leaves a highway that climbs, the ground had a ledge of 0.3 - 1 m along the line where the one is as near as the
  other, and the highway's edge stood 10 - 45 cm over the mouth. The road field has a texel every 4 m and drew a slope there:
  wheels, feet and the models' pavements met a ledge nobody saw. `highway.cpp` `joined_height`: round a mouth's record
  (`kSideMouth`, `kDirtMouth`) the height is one smooth function of how far a point lies outside each road's asphalt - none of
  the side road's at the highway's edge, all of it 8 m on, half and half between the two. The highway's own asphalt never
  changes. The field's texels and the ground's answer use the same function, so no shader changed. Test `[joined]`.
  A model that stands on the ground at a mouth takes its heights from `vibe_roadbake --at`: build it again after a change here
  (the shopping centre: `tools/mall/make_mall.py`, then `vibe_navbake`).

`VIBE_NO_KEPT_GROUND=1`: open country everywhere again, for a before / after picture. `VIBE_TEST_FLORA=7` or `8` forces the two communities.

## Eroded banks

The [shoreline survey](../../src/engine/vk_engine/nature/rock_formations.cpp) finds exposed banks on the home height grid, follows the main river beyond that grid and samples the small watercourses. On rivers, curvature signed against the side of the channel picks the outside of a bend. Faster flow, tighter bends and higher ground give a stronger cut. The inside keeps its gravel bar. Open shores need a raised terrace with deeper water out in front. The survey rejects road crossings, occupied sites, sharp steps in the water and banks too narrow to support the lip.

Each accepted site uses 17 cross sections fitted to the waterline and the ground behind it. The [bank profile](../../src/engine/cut_bank.h) recesses the sandy face under the turf, sinks the ends into the bank and closes the mesh below water. The waterline and root depth travel with the mesh for [wet sand, sediment bands and topsoil](../../shaders/cube_main_surfaces.glsl). The tops grid marks raised sod with 2 so [turf](../../shaders/tuft_place.comp) can grow above the wet footprint.

The three mesh levels share rim points. The formation system streams the visible levels and nearby colliders. Both the player and rigid bodies use the middle mesh. The survey runs once during placement. The banks describe accumulated erosion and stay fixed during play.

**The close bank (2026-12-26, the owner: "the overhang meshes at banks near river are flat").** Within 55 m the bank is `cut_bank.h close()`, a mesh of its own on the same outline (`relief()`: the coarse section resampled at about 10 cm):

- Beds of soil stand out or are washed back in steps (`bed_out`). `cb_bed` in `rock_form.glsl` is the same rule and colours the same beds: clay, sand, washed gravel. Keep the two in step.
- Rills and clods in the bare face; a turf mat with a ragged edge that hangs over it, grass drooping from it, roots with side roots under it.
- Sods that slid down and stones washed out at the foot. A stone is marked by `v` -6, a blade -4, a root -2.
- The upper face of the mat stays where the collision mesh (the middle level) has it.
- The face stands 0.85 m out over the water. Before, the slope it was cut from, which is still drawn, hid its lower half and the undercut.
- No bank where the ground climbs on right behind the edge (over 1.5 m between 3.1 and 4.8 m back): there it was a green slab stuck to a hillside.

Run `--tests=river_bank` for placement, mesh closure and player clearance. With `VIBE_LOG_ROCKS=1`, search the game log for `cut_river`, `cut_stream` and `cut_shore` to locate the banks and their water-facing directions.

## The castle's island (2026-12-26)

The owner: "the base of the castle is too square". The height formula lifts a square pad for the castle, and that square was the shore. `engine/castle_island.h` puts an island with an uneven outline round it (test `[castle_island]`).

- It is laid on the stored heights AFTER the baseline is taken (`places/world.cpp`, before the castle road is cut). The shader adds the difference between the two, so the ground, the physics, the grass and the bakes have it and no shader knows of it.
- `rock_formations.cpp place_castle_shore`: boulders in twos and threes along the water, not where the causeway comes ashore.

## Cliff walls and rock detail

2026-12-26, black cliffs (the owner: "let them blend in nicely. and black rocks with lots of small rocks and medium rocks"):
the sea cliffs (`sea_cliffs.glsl` `scl_colour`) and the grey rock elsewhere (`rock_form.glsl` `rf_colour`, the steep face in
`terrain_rm_main_ground.glsl` - one tone, keep the two in step) are dark basalt. The loose rocks at a cliff's foot and rim are
the stone carpet's, small stones and blocks (`tuft_place.comp` `cliff_near`; until 2026-12-28 the blocks were a system of their own, "scree"):
a black one is marked by a colour factor under 0.30, read in `scatter.frag`.


### Grass, flowers, stones and rock walls beyond 16 km (2026-12-30)

All of these stood in home's chart only: from 16 km out (`globe::near_home`; round a place with traffic, such as Neo City, home's chart goes
with the player, so nothing was missing there) a meadow was the old raymarched straw, a forest floor bare and a mountain smooth.

- **Grass, plants, loose stones, the sea's plants**: `plant_gpu.cpp` `grows_here`: at home, or wherever the ground round the camera is baked
  (`wv_nf_ok`). What is home's alone stays there: walking trails (`par[5].w`, `trail_here`), Bruna's litter, the heath, the flower fields.
  The highway's verges come along through the ring (`globe::ring_now`). The caches by coordinates are emptied when `chart_serial()` changes.
- **Rock walls**: `rock_formations_gpu.cpp` `rockf_here`: near the ground in any chart that is not a place's own. A near chart differs from
  the last one by whole tiles of 6400 m, so the walls that stand are moved with it (`rockf::cliff_rechart`), not made again. After a flight in a
  high chart they are dropped. Home's own rocks (their numbers are other places out there), sandstone and falling rocks are home's.
  In the deserts the walls have the sandstone's colours (`climate::here(..).dry`). Roads are asked in home's coordinates (`clear_of_roads`).
- `VIBE_NO_FAR_TURF=1`, `VIBE_NO_FAR_CLIFFS=1`: as before. `VIBE_TEST_VIEWS=..:A<x>,<up>,<z>,<yaw>,<pitch>` stands <up> m over the ground at a
  place in home's coordinates, however far. Steep ground to look at: (-13500, -34400) north, (-14080, 40530) east, (-13100, 24010) east.

### The cliffs are photographed rock (2026-12-28)

Every cliff wall, sea stack, crag and fallen block is photo-scanned rock: 13 walls (four 24 - 36 m wide, five 15 - 22 m, four 8 m), one free-standing stack, two crags that jut out over an edge and four pieces of broken rock, from five Poly Haven scans (`coastal_cliff_01`, `coastal_cliff_02`, `namaqualand_cliff_02`, `mountainside`, `rock_face_01`; the broken rock from `boulder_01` and `namaqualand_boulder_02` .. `05`; CC0 1.0). They replaced the three computer-made kits (cliffs, headlands, cutting) and serve the sea cliffs, the mountains, the road cuttings and the sandstone country alike.

- **Making them**, in two steps. `tools/rocks/scan_cliffs_compose.py <scans> <work>` cuts pieces out of the scans, lays them together round the plane of a 65-degree slope and lets the relief go back into that plane along the outline (`PIECES`: which scan, which part, what size; `CRAGS`: a scan wrapped round a body of beds that stand out over one another, the sea stack and the two crags; `BLOCKS`: boulders capped, turned and laid in heaps). `blender -b --python tools/rocks/make_scan_cliffs.py -- <scans> <work>` closes, levels and unwraps each piece and bakes it; `... --pack <vibe_texpack.exe>` writes the game's three files. The scans themselves (8K glTF, about 1 GB) are not in the repository.
- **The files** (`engine/cliff_assets.h`; `tests/test_sea_cliffs.cpp` checks that they fit each other): `assets/cliffs/scans.rockf` (meshes, 52 000 / 12 000 / 2 200 triangles for a large one, and the collision grid), `scans_bake.bin` (the 512 bake every rock kit has), `scans_photo.bin` (colour and fine normal, 2048 a piece, the small and the broken ones four to a picture; in video memory by need, in LFS). The order is large, medium, stack and crags, small, broken (`l m k s b`): `rk_scan` tells from it how a piece's fine normal is meant.
- **Drawing** (`rock_scans.cpp`, `shaders/rock_breaker.glsl rk_scan`, `gfx.scan`): the photograph's colour is divided by its own mean, so a wall takes the colour of the place it stands in (black basalt at the sea, sand in the sandstone country) and only its light and dark, its stains and its fine normal come from the picture. `VIBE_NO_ROCK_SCANS=1` draws without them.
- **Between the walls** the ground shows the same stone: the landscape's rock layer is a scan too (`assets/terrain_pbr/RockFace03`, made by `tools/textures/make_rock_scan.py`) and the sea cliffs' bare ground takes its full light and dark (`terrain_rm_main_ground.glsl rm_sea_face`). `rock_cliffs.cpp` counts a sample of the slope as covered only where the piece's surface really stands before the ground (`Relief`), so gaps are filled.
- **The layers run together and bend** (the owner: "the direction of sediments must be a bit more the same ... bended slightly over a distance of 100 m"). `engine/rock_folds.h` is one height field of gentle folds for the whole world (under 28 degrees, a bend one way over about 115 m), `shaders/rock_structure.glsl` its twin (the test compares the numbers). A wall knows how its own beds climb (`load_cliff_kit`'s table, measured from its relief); it is chosen among those within 26 degrees of the folds and turned on the face by the difference (`Inst::roll`, also in the physics body). Which kind of rock it is (massive, blocks, thin beds) goes by the bed it lies in, 13 m thick, so a band of one kind runs along the cliff. The bands of colour, the joints and the breaker pattern are drawn in the unfolded space (`rs_unfold`). In the white sandstone country the beds stay level, as its colours are. This replaced the regions of 600 m with a dip each (below, "Cliff walls as geology", points 1 and 3).
- **Rock that stays while its ground gets finer** (2026-12-29; the owner: "some minor popping in of rocks at cliffs"). The sea cliffs stand on
  stored ground whose finest tiles come in 1.8 km before them. Each tile that came threw away all the walls over it, and they were made again a
  cell at a time: at speed one saw the bare slope and the rock coming back in blocks. Now a cell whose ground changed keeps its walls
  (`g_old`) until the new ones are made; a new wall that is the old one but for a hand's width keeps its slot, the others fade in while the
  old ones stand 20 frames longer (`g_leaving`). Never more than `kMaxSlots` stand: with no room for both, the old ones go at once. A
  rock that is fading in casts no shadow yet (it put dark patches on the ground it was about to cover), and the place a film flies to
  next gets every other job. `VIBE_LOG_CLIFFS=1` says per cell how far off it was made and how many of its walls "stood" already.
- **Cost** (2026-12-28, 1280 x 720, four views of the coast and the highway, one run each): GPU 7.1 / 6.3 / 5.7 / 6.9 ms, before 7.4 / 6.3 / 5.7 / 7.2; video memory +73 MB.

#### The mountains (2026-12-31)

The owner: "go for next round of mountain rock improvements". The high ridges looked like a dry stone wall: rows of the same 13 walls, a third of
them 4 to 8 m fillers, all 3400 places used up within some 300 m, grey stone on the palette's plain brown slope.

- **Twelve walls more, by displacement** (`tools/rocks/vary_cliffs.py`, 20 s; `assets/cliffs/vary.rockf`, `vary_bake.bin`; `cliff_assets.h kVary`): the
  large and some medium walls bent sideways, pushed out and in by ribs and gullies of a few metres (ridged noise), half of them turned over, and
  the outline ragged: the low rock at the edge sinks into the slope first, so no rectangle is left. Noise on a plain sheet gives lumps; on photographed
  rock it gives another wall of the same rock. It is done beforehand, so it costs no time in the game. They wear the photographs of the walls they come from
  (`rock_breaker.glsl kRkVary`; the fine normal leans by the bent plane, kept in the bake's normal).
- **Laid from the largest down** (`rock_cliffs.cpp`, rule 3a; inland, above the roads' cuts): up to 75 m wide where the face is large enough for it, then smaller
  ones where a good part of what they cover is still open; the same wall never twice side by side; gentler places are left open here and there. No rows, no fillers.
- **The slope under them is the same rock** (`shaders/mountain_face.glsl`, `mountain_share.glsl`): above 100 to 150 m a face of over some 45 degrees
  wears those walls as they look from straight in front, 48 m of them in one seamless picture (`tools/rocks/mountain_face.py`, `assets/cliffs/face_photo.bin`), over the walls' own tone. (The walls' photographs themselves cannot be laid on a slope: they
  are peeled off a surface with ledges, and flat on the ground every ledge was a smear.) Far ground is read from the baked picture, which is laid out from above and drew this rock out into brush
  strokes: there it is laid over once more per pixel (`terrain_rm_main_ground.glsl` "A MOUNTAIN'S STEEP FACE FROM AFAR").  From 0.9 to 2.4 m a pixel on it is read five times as large and half as strong (`mf_far`), its rows bend over a hundred metres, and the tone's stripes of beds fade: seen from a kilometre the small pieces stood in level rows, a ripple over the whole slope. The palette's rock has that tone too: a far mountain has the same colour. The volcano,
  the sea cliffs, the deserts and the sandstone keep their own.
- `VIBE_NO_MOUNTAIN_WALLS=1`: the rows as before. Test: `[vary]` (files, order and the shader's list fit each other).

#### Rock that was cut for a road (2027-01-01)

The owner, on the castle road: "this rock walls. I don't like them a lot ... photorealistic ones"; "most likely cut when road was made. So it must resemble that. Whereas at
other mountains its maybe more rocks not cut"; "make it part of procedural algorithm. There are more places. Like road near race circuit. Also cuts through mountains."

- **Found, not listed** (`rock_cliffs.cpp`, rule 3b: `cut_blocks`, `CutLine`, `cutting_block`). Every line of the home road network is looked at every 2 m, both sides: a cutting is
  where the ground starts to climb at the verge by more than a third of a metre in half a metre and is over 2.4 m high before it eases. That is the castle road, the coast
  road's two stretches (the intro's bus, the airport), the race circuit's road almost whole, the quarry road, the mountain road, the power station's road and a few more:
  about 1000 faces along 38 km. A new road gets its rock by itself. **The roads between places** (the one over the mountains, `sector_link.h`) come and go with their
  packages: `engine/cut_roads.h` gives them to the rule as one set in the chart's coordinates, with points 2 m apart, half the width at each (a bend is wider), and the stretches
  that stay shut (a tunnel, a bridge, 16 m before either). `package_stream.cpp pkg_lists_sync` hands it over, and the cells beside a road that was not there before are made again. The
  ground beside such a road climbs slowly, so its rock stands further off, behind a strip of grass. What keeps rocks off the road (`clear rocks` of its own place) does not count for the
  rock it was dug through (`Env::beside`). Streets inside a place are not looked at.
- **What stands there**: six faces (`tools/rocks/cut_faces.py`, 1.5 min; `assets/cliffs/cut.rockf`, `cut_bake.bin`, `cut_photo.bin`; `cliff_assets.h kCut`), 7 to 9 m wide, from three photographed
  walls of fractured rock: what stands out is sheared off to one steep plane, the crest is stepped, and behind it lies a ledge. (No drill grooves: a real cutting has them, 80 cm apart, but as pale upright stripes on every wall they "look a bit unnatural", the owner.) One kind of rock for about a hundred
  metres (two blocks): the finely shattered photograph, or the two that broke into blocks turn about - mixed by chance the cutting looked like a row of panels from across the valley. They stand
  edge to edge, each running into the next along a crooked joint (`cut_faces.py WANDER`), along ONE line, a block of 48 m filled exactly (the last of a block, moved back to end with it, lay in one plane with its neighbour: black combs). That line follows the foot of
  the ground's own wall, half a metre before it: behind it nothing of them was to be seen. Half a metre off a lane's asphalt; behind the verge, the lamps and the signs of a highway.
  Beside a highway the faces follow the wall's line and lean AVERAGED over some 23 m: each by its own measure, one stood out before the next and their edges made dark upright steps. For the same
  reason every face has the same ledge behind it (`cut_faces.py BACK`, 6.8 m), and one that is let down to reach the hill is moved forward by what its lean would take it back.
- **A deep cutting goes up in steps**: over 14 m and 70 degrees up to six rows, each on the ledge of the one below and larger than it (nobody stands close to it). Above them, and wherever the
  ground is not a cutting, the rock is the natural one.
- **Close by** (`rock_breaker.glsl rk_scan`): where the photograph runs out of texels the fine normal keeps its broad forms and the rock's own grain takes over (`RkScan.near`); where a picture is
  drawn out along a flank it is read as coarse the short way as the long way. Both are for every scanned rock.
- **The bakes of all kits were 12 pieces off for a day** (from the mountains' walls on, 2026-12-31): `rock_bake.cpp` reads them seconds before the meshes come, and asked whether the mountains' walls were
  loaded. It was told no, left their bake out, and the mountains, the river's, the worn, the sandstone's and the bluff's rocks wore the relief of others. Both readers ask for the files now
  (`cliff_vary_there`, `cliff_cut_there`), the log warns when the numbers differ, and `[cut]` counts the files.
- **Winter at a cutting** (2027-01-01): what the plough throws aside lies against the foot of the rock, half a metre up, however steep the land is there
  (`terrain_rm_main_ground.glsl` "the plough's bank"); on the rock itself the drift is a soft fillet and does not take the rock's facets, and the snow on its top follows its round shape, not the model's flat faces (`g_stone_snow`: the stone says so to the lighting pass by a roughness of 1, `stone_snow`; the displaced cracks fade out under it, `ssdm_height.frag`) (`cube.frag` "the snow runs up the foot",
  `deferred_lighting.frag` `SNOW_NG`).
- **The road's distance near the feet** (`road_field.glsl` `rm_hw_dh`, `rm_hw_s`; 2027-01-01): within 18 m the four texels are blended in the shader. The hardware's weights have 8 bits:
  steps of 2 cm, which made a saw's teeth along every painted line, crack and ploughed edge. No cost to be measured (9.96 / 9.95 ms, 11.73 / 11.35 ms).
- `VIBE_NO_CUT_ROCK=1`: the cuttings as before; `VIBE_NO_ROAD_CUT=1`: natural rock in them; `VIBE_LOG_CUTTINGS=1`: every road with its blocks, and how long the looking took.

#### The boulders are photographed rock too, and the walls grow out of the hill (2026-12-31)

The owner: "continue working on rock formations, photorealistic, blending and performance"; "in intro there is bus scene you see rocks rightside. Are those
nice and blended naturally?"; "make super nice blending techniques as well". They were not: clumps of rock hung out over the grass, on a smooth, smeared slope.

- **One kit of 32 pieces from photo scans** (`assets/rocks/boulders.rockf`, `boulders_bake.bin`, `boulders_photo.bin`; `cliff_assets.h` names and numbers them): the
  formations (arch, cleft, overhang, stack, pillars, pile, buttress, outcrop), twelve boulders in three sizes, six giants, six rocks for the sea. They replaced three
  computer-made kits. `tools/rocks/scan_boulders.py <scans> <work>` turns, sinks and lays the scans together (`KIT`), then
  `blender -b --python tools/rocks/make_scan_cliffs.py -- <scans> <work> [--only <name>]` closes, unwraps and bakes each, and `... --pack <vibe_texpack.exe>` writes the
  files. The scans (Poly Haven, 4K glTF, `assets/rocks/LICENSE.md`) are not in the repository. Lessons: a flat scan wrapped round a column shows its seam, so a tall piece is one tall
  boulder sunk deep, with others at its shoulders; no stone stands on its point; no towers of stones. `breaker_bake.bin`: the crack pattern's two layers, cut
  from the end of the old main kit's bake (`make_formations.py` still makes them).
- **The home land's loose boulders** come out of the same kit (`cliff_assets.h kScattered`, its twin in `rock_breaker.glsl`; `world_props.cpp load_scanned_rocks`, read by
  `rock_kit_file.h`), 4 levels each and as clusters. `rocks.qrock`, `rocks_bake.png` and their script are gone.
- **A wall stands in its hill** (`rock_cliffs.cpp fit`, `brow`): the foremost point of the lower half of each of its columns is measured against the ground; what hangs out is let
  into the slope and the top tilted forward. (The lowest edge says nothing: it lies in the ground anyway.) Where the brow still stands over 2.2 m clear, one to three heaps of
  broken rock lie half in the ground under it (`apron`; under every wall they took all the places there are: 3400).
- **The edge of a crag** (2027-01-01, the owner on the wall beside the coast road: "looks a bit not part of the mountain"; rule 8 of `rock_cliffs.cpp`): its rock stopped in one line against smooth
  grass and hung over it. Under every foot that still hangs more than 0.7 m stands a *toe* of broken rock as high as the gap, and round the whole crag lies a *fringe* of blocks, half in the
  ground, close and up to 6 m wide at the rock, few and small eleven metres off. At most 84 a cell. The sea's cliffs and a river's gorge have their own (rule 7).
  These small rocks are no walls: they are kept with their cell, stand only within 245 m of an eye (or of the next shot's) in a store of their own (`kEdgeSlots`), and are seen to 190 m. In the mountains the
  walls want every slot there is: sharing them, far walls went missing. `views.sh` `crag` and `pass`, with and without (`VIBE_NO_CLIFF_EDGE`): 7.95 / 7.97 ms and 8.93 / 8.94 ms.
- **Old rock on the flats beside a steep face** (2027-01-01, the owner: "the flat parts near steep rock formations, down and up: put pieces of photorealistic rock, blended nicely"; rule 9 of `rock_cliffs.cpp`, `rock_flats.h`):
  the broken rock above lies on slopes; level ground was bare turf right up to the wall. At the foot lie scanned blocks, large at the wall, few and small 16 m off, in fans; over the crest wide low slabs along the rock's strike, half to two thirds
  in the ground. The distance is counted from the steep ground itself and from every wall and formation over 2.5 m, so a big boulder in a meadow has its own pieces round it. Each sinks until the lowest ground under its outline covers its foot and is left
  out where too little would show; none on a road or its verge. They stream with the crags' edges (190 m). Not measurable on either side (11.53 / 11.52 ms at the richest place). `VIBE_NO_ROCK_FLATS=1`: without them; `VIBE_LOG_CLIFFS=1` says per cell why one was left out.
- **The ground laid on the rock is unfolded** (`ground_paste.glsl gp_unfold`): what the soil at a rock's foot shows is read from beside the rock, further away the higher up it is; read straight
  down, a steep side was one smear of vertical streaks. The point moves *into* the rock by tan of half the angle: moved outward the two stretchings cancel on a leaning
  face and the streaks stay. The soil's edge goes up and down by noise, moss follows it, and the turf on top stops where a side gets steep.
- **Stones and long grass round a rock's foot**: the picture of the rocks' tops (`rockf_tops_poll`) has a ring of 2.4 m round each rock; `tuft_place.comp rock_beside` lets loose stones gather
  there and wild grass stand up to 55 % longer.
- **Cost** (3440 x 1400, one run each, two for the view from the air; GPU, before -> now): beside the wall on the highway 14.6 -> 13.25 ms; over the road from the air 13.1 / 13.3 -> 13.7 (half as many
  rock walls again are in view); a meadow with loose boulders 11.1 -> 11.3. The loose boulders have up to seven times the clusters: `cluster_cull.comp` now leaves out what the distance rules out
  (rendering.md "Cluster LOD"). Video memory: the bakes 306 -> 186 MB, the photographs 122 -> 240, the old atlas (32 MB) gone.
- Tests: `[boulders]`, `[rock_rule]`, `[seacliff]`, `[giants]`.

#### The cliff's foot in the sea, and its rim (2026-12-28)

The owner: "can we improve in blending and parts that go into sea? Broken parts in the sea"; "also top part of cliffs. A bit of overhang would be cool at some parts, near the outlook"; "waves also are nice with the stone debris?"

- **The shelf** (`engine/sea_cliffs.h ground`): the sea was 7 m deep 6 m off the beach, so nothing could lie in it. Now rock falls evenly from the waterline (8 m out from the cliff's foot, `kShore`) to 3 m deep 46 m out, and from there down over 34 m along an uneven edge. *Keep it even*: the surf takes the distance to the shore as depth / slope, and a bed with bumps drew a thin white line round each bump. `sea_cliffs::surf_weight` (twin `scl_surf`) ends the fronts before the outer edge, which would read as a second shore. After a change: `vibe_placeauthor sea_cliffs` writes the four height tiles.
- **Broken rock** (`rock_formations.cpp place_coast`): 8 stacks, stumps and arches on the shelf with blocks round their feet, about 37 reefs (cliff walls laid along the bed, their rims under it), and some 380 blocks and heaps in fans below the walls. What lies under 6 m over the sea is washed: no turf on it.
- **The rim**: 77 crags (`scan_k2` broad, `scan_k3` a prow) side by side along the edge, tops level with the turf, a tenth of them large ones that stand out 5 - 7 m; three at Raven Point's terrace are set by hand (`russet_point::on_terrace`). The ground is a height field and rounds off into the drop; the crags are the edge.
- **Foam and spray**: `nature/sea_rocks.cpp` measures once, on a worker, how far every place in that sea is from a rock out of the water (400 x 2080, 0.5 m, 0.8 MB; scene binding 87). The water shader lays a pulsing ring of lace by it; `water_spray.cpp` finds the places where a front has just run into a rock and throws the water up (`VIBE_LOG_SPRAY=1` counts the bursts).
- **No bare ground between the walls** (`rock_cliffs.cpp`, rule 7): where no wall lies on a sea cliff and the slope is over 42 degrees, heaps of broken rock lie, leaning with it (some 500 along the coast).
- **Weather** (`rock_form.glsl rf_scan_colour`, look -10): iron in some beds, dark streaks from the turf, grey-green lichen high up, white on the birds' ledges. Metres to tens of metres large, by noise in the world, so it runs on from piece to piece. The photograph's blue is capped (`rk_scan`): over a warm mean the grey of a lichen came out blue.
- **The stack** is made like a crag, free all round (`scan_cliffs_compose.py STACK`): beds in steps, eaten in at the foot, a level crown for turf. A bed set far back from the one under it stretches the scan over the step: keep the steps to about a tenth.
- **A scan laid small** keeps its fine levels as near as it is small (`add_fixed`, `Inst::reach` x scale).
- **Cost**: without blocks and crags 6.35 / 7.91 / 6.89 ms, with them 6.34 / 7.92 / 6.97 (three views of the coast, 1280 x 720, one run each); video memory +24 MB of photographs. Heaps, weather and the new stack after that: 6.41 / 8.25 / 6.55 / 6.05 ms, before 6.27 / 8.02 / 6.48 / 6.10; no more memory. The meshes and the bake are 4 and 2 MB larger on disk.

`rock_form.glsl` applies less baked occlusion to steep stone where the lighting pass also shades the crevices. The colour of the underlying cliff in `terrain_rm_main_ground.glsl` follows the lighter stone. The coastal palette in `sea_cliffs.glsl` retains a dark wet base at the waterline.

At the cut banks of `northbank/access` the worker lays the walls closer to the slope and checks road clearance after the shift.

The worker in `rock_cliffs.cpp` accepts a wall when it covers at least one new steep sample and a third of its footprint was uncovered. It sets detail range from the fitted span. `rock_formations_gpu.cpp` ranks missing meshes by size over distance, keeps the current mesh while loading, and can borrow a coarser resident mesh for a new instance. The batched camera passes cross-fade the two meshes over 12 frames with complementary coverage. Only the current level is traced, displaced and submitted for shadows. The unbatched fallback keeps a single mesh. Reusing a streaming slot resets its transition. The rules and tests are in `engine/rock_lod.h` and `tests/test_rock_rule.cpp`.

For a repeatable comparison use `VIBE_LOG_ROCKS=1` and `VIBE_TEST_VIEWS=294:1800,40,-1960,-1.5708,-.08,13/1720,60,-1880,-2.3,-.45,13/1675,24,-2050,-2.85,.22,13/1635,73.5,-1975,1.5708,-.55,13/495,220,721,1.17,-.27,14/687,210,804,-.18,-.21,14`. The first view measures streaming on arrival. On 2026-12-18 at 920 × 518 internal resolution, the other five views averaged 1.05 million triangles on the formation list before culling, down from 1.56 million. Total GPU time averaged 8.41 ms, previously 8.71 ms. These are single runs with the nearby test row enabled at `300,100`. The original run overlapped asset generation.

### Distant cliffs

[The cliff streamer](../../src/engine/vk_engine/nature/rock_cliffs.cpp) loads inland cells within 980 m and the narrow headland strip within 1,280 m. It retains them another 160 m on departure. Nearby work goes first. Beyond 240 m, the worker prioritizes the known shoreline over open water. One mesh preparation request at a time takes a nearby geometry slot so it can proceed while unrelated loading jobs run. Farther away, up to four adjacent cells share a worker job and one snapshot of obstacles. The 3,400 active slots still favour nearby walls. Cells denied space are reconsidered when the camera approaches or slots become available. After filling the area, the search sleeps until the camera moves 12 m or the terrain changes.

[Rock detail](../../src/engine/rock_lod.h) uses the fitted size and projected pixels per metre to adjust the two near transitions. Zoom and resolution can extend the authored distances up to twice their original values. The last mesh continues through the normal screen-space simplification path. The largest walls extend to 820 m inland and 1,120 m on the coast. Small stones drop out sooner. The extra range uses raster geometry and keeps the existing collision surfaces.

The batched camera passes fade the silhouette over the last 22% of its range. [The shared coverage test](../../shaders/part_coverage.glsl) splits the remaining pixels between outgoing and incoming levels. Both passes use the same noise and split. Changing detail during the distance fade keeps total coverage steady. The unbatched fallback retains the extended range with a single mesh.

On 21 December 2026 a temporary streaming test used the shipped cliff meshes, the coastal height rule over a flat seabed and a camera at (2390, 64, −1900). It found 274 pieces in range beyond the old 615 m cutoff, including 199 at full coverage. At 1280 × 720, a 60-degree horizontal field of view and one pixel of error, the mesh selector reduced those 274 pieces from 197,420 triangles on the coarsest authored meshes to 43,032 before frustum and occlusion culling. The counts matched after a trip to shore and back and after invalidating the terrain. A synthetic series of steep ridges filled the 3,400 slots. The worker settled at all five stops without exceeding the cap. At that density, nearby walls can use the entire budget before the farthest walls are loaded.

**No rock comes late on a fast flight** (2026-12-31, the owner: "make sure that the rocks are not popping in and are super performant at distances"). Measured with `VIBE_LOG_ROCK_POPS=1`, which names every rock over 4 pixels that comes, goes or changes its mesh. Along the coast road at 40 m/s nothing came late. At 320 m/s, 190 m up over the hills, 473 walls taller than 12 pixels came after they should have been seen, 130 of them over 40, the tallest 119: a cell was asked for 980 m away and drawn from 820 m, which left it half a second. Now:

- A cell's distance counts from the way ahead (`rock_lod.h ahead_distance`, `stream_director.h` lead, 600 m at most) plus three tenths of the way to it. What is needed sooner is made first, and cells up to 1.4 km ahead are fetched. The same measure decides which cells give up their slots.
- Three cells or groups of cells are made at once. A frame starts one and takes one, as before.
- 5,200 slots for walls in place of 3,400: the hills alone filled those.

The same flight then had 6 late walls over 12 pixels in one run and none in the next. The frame's own work for all rock went from 1.6 to 1.8 ms at that speed and is unchanged on foot. Formations now fade in from 0.4 percent of their distance (0.9 before): at the end of their range, 130 times their size, they had never faded. Loose boulders end by size too, thinning out between 5 and 3 pixels (`veg_draw.glsl rock_far_hide`).

**Rock has a shader of its own** (`cube_gbuf_rock_batch.frag`: `cube.frag` with `VIBE_ROCK_ONLY`). Nearly all of its cost was the pixel shader, not its triangles: the shader for every object asks each pixel about paint, glass, cloth and some twenty kits. The rock build needs 80 registers for 128 and is 420 kB for 1.84 MB. `mesh_part_cull.comp` puts rock (flag 64, `PartCullState::rock`) on a list of its own that is drawn right after the others. Pass `w_castle` at 3440 x 1400: hills 1.11 to 0.47 ms, cliff by the coast road 2.00 to 0.90, coast road 1.37 to 0.63. The pictures are the same. Until its pipeline is there, and in the forward pass, rock is drawn by the general shader. `VIBE_ROCK_LEVEL=0/1/2` gives every rock one of its three meshes, to compare them.

**The slope between the walls** (2026-12-31). The ground's picture is laid out from above, so a steep slope showed it in brush strokes, or as a blurred grey cloud with straight edges between two sharp walls. `terrain_rm_main_ground.glsl` lays the mountains' photographed rock (`mountain_face.glsl`) over a baked pixel. Three changes:

- It is read as finely as every other texture under an upscaler (`RM_TEX_BIAS`); it was a step or more too coarse.
- Slopes just under its limit keep their own colour, moss, earth or stone, and take the rock's light, dark and relief (`md`).
- Below 100 m it does the same from 80 to 160 m off and from 53 degrees on, where the palette is rock already (`rock_low_share`). Not closer: on a road's cutting its clefts were dark stripes.

Cost: 0.08 ms in `w_terrain_read` with a mountain in view. Shimmer over seven frames is unchanged (0.70). Views: `300,190,-300,0.9,-0.12,14` and `G687,60,804,-0.18,-0.2,14`; `VIBE_ROCK_FAR=40` takes the walls away to show the slope.

**A steep wall across the height grid** (2026-12-31). The land's own sun shadow (`calcShadow`) walks heights a metre apart. The edge of a road's cutting that runs across that grid is a row of teeth, and with the sun along the wall each tooth drew a black bar down it. `sh_wall_slack` lets steep or kinked ground cast only where it is thicker than the grid is unsure of: two reads 0.7 m to either side of the ray, only on a step that would darken the pixel, within 30 m of it and 400 m of the eye. A ray that goes into a wall is as before. Cost: at most 0.1 ms in `w_terrain_read`. Views: `G706,1.7,556,1.3,-0.25,14` and `660,60,570,1.75,-0.15` at 11, 14 and 16 hours. The formula (`VIBE_RM_SKIP=16384`) has teeth of its own there.

**The foot of a road's cutting** (2027-01-01). Three things went wrong where level verge meets a wall that the height grid cannot follow (views: `G706,1.7,556,1.3,-0.25,14`, `G709,1.4,556,2.0,-0.5,14`):
- *Half a metre of verge hung down the rock in streaks*, with black splinters in it. `rm_patch_hit` keeps a pixel on the mesh (and flags it as wall) only where the mesh is far off the formula. Close by, where the mesh itself is steep (`rm_mesh_face`, from the screen; over 65 degrees, or every river bank paid for it), it now does so from 5 cm on, for points at the foot or the crest: the four heights round such a point lie nearly all to one side of it. In the middle of a wall both agree, as before. The road's verge and fringe (`hw_verge`, `hw_fringe`) end at the wall.
- *Dotted black lines on a slope of snow* (2027-01-02). That rule asks the mesh's own slope from the step between two pixels (`rm_mesh_face`); where a small fold hides the ground behind it the two lie metres apart, the plane through them was a cliff, and a few pixels along every fold were bare rock. A spot that looks like a cliff now takes, each way, the neighbour nearer in depth (`rm_mesh_step`): only those pixels read four more depths.
- *A dark zigzag on the edge line of the road.* It was no shadow. The large-scale slope (`n_macro`: does the land here face the sun?) came from heights 1.5 m to each side, and one of them was up on the wall. `land_slope` takes the more level of the two sides where they differ a lot.
- *The frame waited 4 to 8 ms for the shadow ray there.* See "How far a shadow ray walks".

Left: the shade in hollows (`terrainCavityAO`) has the grid's teeth on the verge.

*A green ribbon between verge and rock* (the same day, the owner: "weird green border between rocks"). The lowest hand's width of the rock was still lawn, drawn out upward: the rule above began 5 cm off the formula. Where the mesh is steep it now holds from the first centimetre (`rm_patch_hit`, `lip`), within 45 m.
- *What lies at the foot*: `terrain_rm_main_bake.glsl` looks for a wall within half a metre of level ground (13 heights instead of 5, only beside a wall; the ground's picture is made once). A wall is a rise of 6 in 10; the strip is half a metre wide whatever the texel, so a coarser texel has only its share of it and the far levels none (2027-01-02: with a fixed 30 cm every swell of far land was a wall - it lay up to 42 % too dark, with a straight edge where the baked ground ends, 14 km out). `g_wall_foot` lays rubble there, a hand wide here and two feet there; `g_wall_near` darkens grass and earth toward the rock.
- *And cost*: that strip counted as a slope, because the slope was taken from both sides and one lay up on the rock. So it was worked out per pixel, 1.2 ms. It takes its own side's slope (`land_slope`) and is read from the picture.
- *Bare rock* (`rm_cliff` = 1) no longer works out what lies under it: the old rock scan, the palette's colour (8 % of it showed), the road's surface. Ground pass beside the wall 5.3 -> 3.5 ms and 6.4 -> 3.5. A program of its own for such pixels would take 0.4 ms more off; not worth 3 MB of it.

## Rock contacts

The formation material sets `g_gp_self_rock` in `cube_main_surfaces.glsl`. Use that flag in `cube.frag` because both ordinary formations and aircraft paint use normal index -9. Loose boulders take the earlier vegetation mesh path. Both paths use `ground_paste.glsl` to sample the ground beneath the rock and reject highway paving. The terrain bake already stores a world-space normal.

Near the camera, the contact follows the rock relief and noise fixed in world space. A small allowance for soil and stones above the height map fades out over 10–26 m with the terrain relief. It approximates the visible surface without repeating the terrain march. The added variation fades out over 18–52 m. Low slabs keep their exposed tops. Small stones in `scatter.frag` use local grain and cavity depth at their own scale. Placement, collision and depth stay unchanged.

For a repeatable hillside check, use `VIBE_TEST_ROCKS=300,100` with `VIBE_TEST_VIEWS=230:333.1,132.7,-111.5,0,-.54,14/250.4,108.65,36.4,0,-.38,14`. Check the diagonal contact on the left of the sunlit boulder and the right edge of the large formation on the bank.

## Stone contact on dry ground

The terrain bake includes the open ground's clay and worn patches. In `terrain_rm_ground_relief.glsl`, only the turf left after those two layers can form an outcrop collar. The collar keeps the plate's shade and leaves its cracks and the worn tracks exposed. The remaining moss follows the same green-to-brown test as the grass blades in `ground_cover.glsl`.

The rocks in `cube.frag` and the scree, carpet stones and gravel in `scatter.frag` sample the bake below each fragment through `ground_sample.glsl`. They use the sampled colour directly. The stain on bare ground takes that colour all the way up the contact band. If the bake is unavailable, the mesh soil uses the terrain's dry and worn fields with their slope, shore and distance fades. Rock grain and contact shade stay on the mesh.

Run `--tests=ground_cells` for the shared colour and coverage rules. For a visual check, look across an outcrop that straddles the boundary of a clay patch. The cracks should reach the rock and moss should taper away on the dry side. `VIBE_TEST_GROUND_RELIEF=1` marks the clay blue and active collars red.

## Terrain compilation and ID limits

terrain_raymarch.frag includes the sun, march, hit and bake modules. The existing passes retain their own defines. The game, [standalone shader builds](../SHADERS.md) and hot reload use tools/cmake/shaders.cmake. Ground, summer, lite and water use terrain_opt.cmake for compaction after inlining and again after optimization. The remaining terrain variants use terrain_shader.cmake to compact and validate the final SPIR-V, with a cache keyed on raw input, optimizer version and passes. The build needs glslc, spirv-opt and spirv-val from the Vulkan SDK.

On the hotel build the ground pass ID bound fell from 4,143,188 to 250,733. The original and new optimized instructions matched after removing debug instructions and compacting IDs. This measures compiler headroom. It does not measure GPU speed.

TerrainPerf and WaterWet both carry integer flags followed by three floats. Keep each structure at 16 bytes in scene_ubo.h and scene_ubo.glsl. A float rounding error in the original water field could switch on stream-edge debug bit 2048.

## Deserts and dry country (2026-12-27)

The owner: "for our procedural world is desert also working nicely and realistically?" - it was a colour seen from space, with home's green meadows under it. Now one rule says how dry the country is, for the view from space, the drawn ground, the ground that is walked and driven on, and what grows: `shaders/climate.glsl`, one text for the shaders and for `src/engine/climate.cpp`. Home and 150 km round it have none of it (`cl_here`: 0 there, all of it from 450 km); so has everything that asks before the climate (`world_natural_height`: Seawatch stays where it was).

- **How dry** (`cl_dry`, 0 rain forest .. 1 desert): belts by the latitude, bent by slow noise of 2600, 850 and 105 km, wetter at the coast, and tongues of 7 km down to a few hundred metres, so that a border is never a line. `cl_sand_at`: sand or rock, whole seas and tablelands of 200 - 400 km.
- **From green to desert in steps that run into each other** (`shaders/dry_ground.glsl`, the same for the ground and for the blades on it): .24 - .46 the grass turns olive, then yellow; .42 - .64 straw, earth between the tufts; .56 - .74 bare earth; .68 - .82 desert (`cl_kinds`). Woods shrink to stands from .24 and are gone at .62 (`wm_forest_globe_at`); lone broad pines, hawthorns and junipers stand further and further apart after them, low bushes hold out longest (`wild_trees.h` `dry_trees`, `dry_bushes`). In the desert only the floors of the dry rivers have any (`cl_wadi`). The tufts thin out in clumps (`climate::cover`, written into the near field's bake in `veg_stream.cpp`). Who colours what grows: the turf's blades `grass_raymarch.frag`, the placed tufts `scatter.vert` / `.frag` (both to straw, blade by blade), leaves `veg.vert` (to olive).
- **The shape** (`cl_ground`): seas of sand with megadunes 900 m apart and up to 38 m high, dunes of 150 m on their backs, small ones of 33 m on those, each with a long back and a slip face at 29 - 31 degrees whichever way the dune bends; one under a man's height has a gentle lee instead, and crests rise and sink every hundred metres or two into crescents (ruled, they were dark stripes across the land from the air) (`cl_train` is given the phase with its slope; slip faces carry no smaller dunes); gravel plains; tablelands of red rock whose beds stand out as steps, cut by dry rivers. The dunes lie on a map of the dry belt that keeps angles (`climate::dune_map`), so they join over every change of chart; the shaders get it as a second-order map round the chart's centre (`scene.dune_map`), right to 5 mm within 2 km. All of it stays under the ray march's ceiling of 200 m.
- **Close up**: loose sand is `dry_sand_here`, which `beach_sand` returns away from home - the beach's ripples, grains and footprints, no pebbles, no rills, no turf, none of a meadow's worn spots; its own ripples (`dune_ripples`, 11 cm, none on slip faces) and grain. In the desert the sky's light counts double in the shade (`terrain_rm_main_gi.glsl`: bare pale ground throws light back). The first-start ground (`terrain_rm_lite.glsl`) has the same colours in short. Cliffs carry the rock's own beds (`red_rock_colour`).
- **What bare sand brought to light**: `rm_chart_local` took `sin()` of the angle from the chart's origin. A GPU's `sin()` is good to 2^-22, which times the planet's radius is 1.5 m: the ground of every far chart was cut into steps that far apart, under the grass. It is a series now. No `sin` / `cos` / `acos` of an angle seen from the planet's centre in a height formula.
- **Photographs of a wood's floor do not belong there**: the soil's scan is twigs and moss, and its colour came through on gravel as olive patches. In dry country the ground takes the silt's scan (slot 44) and of every scan only its light and dark; the loose stones are buff, brown and red, without moss.
- **A slip face and the sun**: sand slides at 30 degrees, so for hours the sun runs along the face, and centimetres of height decide between lit and dark. `calcShadow` reads the decoded heights there and gives the edge 8 degrees; with the packed ones it was a saw's teeth.
- **Cost**: dryness and sand travel with land / sea and the ranges in the two pictures round the camera (`wm_cache`, now four numbers of 32 bits), so the ground asks one read; the dunes are worked out only where there is sand.
- **To see it**: Menu, Game, Travel: *Red Dunes* (dunes, gravel and red canyons within 5 km) and *Desert's Edge*. Both are sites with nothing built (`assets/sites/index.txt`, flat 0, slope 0: the land lies as it is). For pictures `VIBE_TEST_SITE=2` with `VIBE_TEST_VIEWS=..:G<x>,<metres over the ground>,<z>,<yaw>,<pitch>` round (0, 12288).
- **To work on it without the game**: `tools/planet/desert_preview.cpp` (the planet's deserts as a map, a piece of ground from above, what a place is like). Tests: `[climate]`.

## Leaving the planet (state: 2026-11-18)

**Rule: nothing below 1 km altitude may change.** Every piece here is gated by the camera's height.

What exists:
- **Flight**: free-fly (V) speeds up with height above the ground (x altitude / 60 m, up to 2000x), ceiling 1000 km (`vk_engine.cpp`, fly block).
- **The planet as a far field** (`compose.frag` `planet_surface`, used by `atmo_sky` in the sky-fill and compose passes): view rays that leave the local landscape and meet the planet's sphere (radius 6360 km, the atmosphere model's) are shaded as land / sea / snow / weather systems with day and night; fades in between 1 and 6 km. Above the atmosphere (40 - 110 km) the sky-view LUT is replaced by black space, a veil over the day side and a limb glow.
- **Directions at height**: above 2 km the sky passes get the inverse of projection x rotation only (`frame.cpp`), because the full inverse view-projection loses the view directions in float rounding.
- **Local systems step aside**: the terrain march returns at once when the landscape lies beyond its 1500 m range (`terrain_rm_heightfield.glsl`); the water plane is not drawn beyond 2.5 km from above 1 km; the local cloud layer fades out over 3 km above its top.

- **The middle distance** (`planet_surface`, the `w_mid` block): out to 45 - 90 km from home the sphere is shaded from the landscape's own height formula (`pl_terrain` = `terrainM` without plateau and sculpting, with only the octaves the view resolves), with the same height layers (sand / grass / dirt / rock / snow from the terrain settings), water level, ground snow and the aerial-perspective volume's haze. So the country seen from an aircraft is the one walked on. The CPU hands the shader the camera's map position, water level, snow and the height layers through the tail of the exposure buffer (`frame.cpp`, before the culls; the compose push constants are full at 256 B). The planet's map is fixed to the world now (the camera's travel rotates the sphere under it); it used to follow the camera. Fades in between 1 and 1.2 km altitude; from 1 km up the water plane ends where the terrain march ends (1.5 km).
- **The raymarched landscape from the air** (`terrain_rm_heightfield.glsl` `rm_far_limit` / `raymarch_far`, called from `terrain_raymarch.frag` only above 1 km for rays the normal march cannot reach): the march range grows with altitude (1.5 km at 1 km up, 80 km from about 1.5 km up), with all octaves so lakes and the snow line stay put. Depth for those hits is clamped just in front of the sky value, as before. The ground haze grows slowly past 1500 m and counts only the part of the ray in the 2.5 km of air near the ground (`rm_haze_dist`; `planet_surface` applies the same to the far field behind it).
- **Objects from the air** (`world_render.cpp` `view_far_` / `object_far_`): up to 1 km altitude the projection is 0.05 .. 1500 m as always; above it the far plane moves out (to 30 km) and trees, rocks and buildings are drawn to 3.8 km (`veg_cull.comp`, `cluster_cull.comp` take `object_far_`; the upscalers get `view_far_`). The near plane stays (the weapon in the hand), so depth out there is metres coarse - fine for objects a few pixels tall. The 3.8 km follows from where the terrain shader clamps its depth (0.999989); going further needs reversed depth, and camera-relative positions beyond ~1000 km.
- **The hand-overs, castle to space** (state 2026-11-18; all thresholds are camera altitude):
  - The far march runs from the ground (range 1.5 km + 100 m per metre of height, 80 km from 0.8 km up); the far field comes in between 100 and 220 m and the cross-fade into it with it (distance = where the ray first passes below the highest ground, so it starts above 220 m); the water plane ends with the range from 220 m; it draws in again between 25 and 60 km, where the planet surface takes over); the water plane ends with it; the planet's far field fades in (300 - 450 m).
  - The raymarched ground cross-fades into the far field over the outer half of its range, in `compose.frag` (after the aerial perspective; the distance is that of the ground under the pixel's ray). Keep `rm_far_limit` and that block in step.
  - Far hits get their normal from the height formula (`calcNormal`, t > 1500), a fixed share of occlusion and no contrast curve - beyond the range of the AO / shadow terms the ground was a step brighter and sunlit snow went to plain white.
  - 1 km: far plane and object distance grow (above).
  - Above the cloud base the same [cloud layer](rendering.md#clouds-from-the-ground-to-orbit) covers both the near terrain and the distant planet.
  - 20 - 110 km: sunlight on the far field goes from the engine's own term to the orbit value; from 40 km the sky-view LUT gives way to space and the veil.
  - The view-projection inverse is computed in double precision, the terrain rays and the viewmodel are camera-relative (float positions shook with altitude).
  - The far field's home country (same height layers, snow, average look) reaches 350 - 900 km from home.
  - The view and ground shadows sample the moving cloud field in `clouds.comp`. The `CLOUDS_OVER` pass puts it in front of distant geometry before upscaling. During the terrain fade, the planet side receives the same cloud image at the same screen coordinates. `planet_surface` supplies the land and sea underneath.
  - Test hooks: `VIBE_TEST_FLIGHT=<y0>,<y1>,<frames>[,<yaw per frame>]` (with `VIBE_TEST_HOLD`) flies the camera between two altitudes in one motion; with `--frames` a given frame is the same in every run, so a flight can be captured frame by frame.
  - **Lighting during ascent.** The far field first shares the raymarched ground's sunlight and sky fill, including golden hour. In the terrain shader `rm_air_look()` blends ground occlusion and contrast into the airborne view by distance and camera height (250 to 1,200 m). Higher up, [planetary lighting](#local-solar-time-and-planetary-night) accounts for the time of day at each point.
  - **The world as one formula at every zoom level: `shaders/world_map.glsl`.** Included (the same text) by `terrain_rm_noise_road.glsl` for the raymarched landscape and by `compose.frag` for the planet's far field, each with its own `WM_NOISE` (same hash). `wm_continent(km)`: > 0 land, < 0 sea - a domain-warped fractal for continents (2400 .. 150 km), a detail band for coasts (90 .. 5 km) and for the shoreline (3 km .. 700 m); home is placed on a continent's east coast by two broad terms laid out on a bent copy of the map. `wm_ranges`: where the high ranges stand. `wm_height(a, wp, water)`: every height the landscape formula makes passes through it - home (1.5 km) untouched, then low country with ranges, a coastal plain coming down to the beach, shallows, shelf and deep sea bed. The far field takes its land mask, shallows, ranges and snow from the same functions. The CPU has its own copy (`terrain.cpp` namespace `wm`, `world_ground_height`; keep it in step line for line): outside the baked home tile `sample_terrain_height` returns it, so the player can land, walk and swim out there. Physics bodies (Jolt) still exist on the home tile only. `VIBE_TEST_GROUND=1` (with `VIBE_TEST_HOLD`) stands the held camera on that ground - a capture shows whether it is the drawn ground. Cost: it roughly tripled the terrain march from the air (0.6 -> 1.8 ms at 1280x720); the continent value could be evaluated once per pixel instead of per step.

**The globe** (`engine/globe.h/.cpp`; state 2026-11-20). The planet is a real sphere (radius 6360 km); flying on round it comes back home. Three parts:
- *Charts.* The engine still works in flat float coordinates (x east, y up, z south). They are a chart of part of the planet: the sphere unrolled round one point (distance and bearing from it kept), with a frame there (which way its east / up / south point in the planet's frame; home is the planet's top, identity). Home's chart reaches 100 km. Beyond it `globe_update` (rocket.cpp, every frame) gives the player a far chart, re-anchored under them every 16 km, its origin at local (64 km, 0) - so coordinates stay under 100 km (float fine to a centimetre) and nothing of home's content, which sits at its home coordinates near (0, 0), is ever in range. Within 92 km of home the home chart is taken up again. `globe_enter` moves the player between charts (same place and heading on the planet). The shaders get the chart in the scene UBO (`globe_frame`, `globe_info`).
- *The world on the sphere* (`shaders/world_map.glsl` "The globe", mirrored in `terrain.cpp` + `globe.cpp`). Near home the world is the flat formula it always was (home coordinates = the azimuthal map round home). That map cannot go round a sphere, so away from home the world is made from 3D noise at the point: the landscape FBM between 40 and 90 km from home (`wm_shape3` / `rm_shape`), continents and ranges between 1800 and 3200 km (`wm_continent_globe`). A float cannot hold a position on the planet finely enough for the FBM's small octaves: the CPU supplies, per octave, the lattice cell and fraction of a nearby origin in double precision (`globe::lattice`; `globe_cell` / `globe_frac` in the scene UBO for the chart's origin, `gcell` / `gfrac` in the exposure buffer for the camera's ground point) and the shader adds the local offset. In a far chart the terrain shader switches off everything that belongs to home's tile (`kHeightmapSide` is nothing there, no plateau, no road, `rm_home_dist`).
- *The far field* (`compose.frag` `planet_surface`) gets the frame at the camera's ground point (`gf0..2`) instead of the old "how far has the camera travelled over the flat map", and its mid-distance heights (`pl_terrain`) come from the same formula everywhere on the planet.
- The rocket's simulation plane is placed on the planet through the pad; its drawn position is the straight line from the eye in the eye's own frame, in whatever chart. The rocket camera simply sits beside it and the chart follows.
- The [solar frame](#local-solar-time-and-planetary-night) carries the sun and moon across chart changes and gives each longitude its own local time.
- Not done: weather, the shader's fine ground noise and the streamed trees are laid out in chart coordinates, so they change when a far chart is re-anchored; multiplayer positions assume home's chart. Test: set `player_pos_x` (home coordinates, m) beyond 100000 in the cfg copy - the engine re-anchors on the first frame (`[globe]` in the log).

**The launch site** (`levels/city/code/rocket.cpp`): a terrace in the world formula (`wm_pad` in `shaders/world_map.glsl`, `wm::pad` in `terrain.cpp`, `kLaunchSite*` in `terrain.h` - keep in step) at (1500, 830) near the coast (until 2026-12-02 at (1600, 830): see "The launch site moved inland" below), outside the home tile. Apron, mount, tower, tanks, masts and the control house are static level meshes from `assets/rocket/*.mesh` (written by `tools/rocket/make_rocket.py`, run in Blender; it also writes the hull and concrete textures, slots 23 / 24, whose normal maps the engine derives from the `_h` height images). The rocket is drawn with a model matrix (`draw_rocket`, parts in `rocket_parts_`, in the TLAS while near). E at the button in the house starts a 10 s count. The flight is `RocketSim` (`engine/rocket_sim.cpp`): a point mass in the orbit's plane, planet-centred, doubles, fixed 0.05 s step - gravity turn, closed-loop climb to a 180 km circular orbit, one revolution, a retrograde burn timed by running a copy of the flight ahead, drag-only entry, zero-effort-miss landing burn onto the mount (93 minutes of flight). `tick_rocket` runs it faster than the clock while the rocket is out of sight (x5 above the air, x60 in orbit). Its world position is the simulation's on the round planet (it sets below the horizon downrange and returns from the west). Beyond the object range it is drawn as a proxy on the line of sight (`rocket_view`: pulled in to 0.9 x the object far plane and scaled by the same ratio; hidden when the planet or - by a CPU march over the ground - the landscape is in the way); exhaust, entry glow, smoke trail and the pad's clouds are FX ribbons (`rocket_build_fx`, consumed in `fx.cpp`). C toggles the rocket camera (`rocket_toggle_camera`; the cam block in `tick_rocket`): the view rides 190 m beside the rocket, the mouse turns it. The rocket is drawn relative to the eye (`far_eye` in `draw_rocket`) wherever the eye is far from the chart's origin. `compose.frag` leaves an object in the air out of the land's cross-fade into the far field (`in_air`). The control house's lamp and the exhaust are point lights in lamp slots 7 and 6 (`descriptors.cpp`). Profiling the terrain shader: `VIBE_RM_SKIP=<mask>` leaves sections of it out at run time (bits listed at `RMDBG` in `terrain_rm_noise_road.glsl`); the per-pass GPU times are the `gpu-passes` line in the log. Do not time a section by cutting the shader short with an early return: the compiler removes whatever no longer reaches the output and the numbers mean nothing. Test hooks: `VIBE_TEST_NF_REBAKE=1` re-bakes the near-field ground every few seconds (its in-frame upload); `VIBE_TEST_ROCKET_CAM=1` turns the camera on at lift-off; `VIBE_ROCKET_SIMTEST=1` logs the whole mission in numbers at start-up; `VIBE_TEST_ROCKET=<s>` presses the button after s seconds, with `VIBE_TEST_ROCKET_T=<mission s>` jumping the flight ahead at lift-off (5490 = just before the landing burn).

**The river** (`wm_river` in `shaders/world_map.glsl`, `wm::river` in `src/engine/terrain.cpp` - same course, keep in step): a polyline from the castle lake to the sea, cut into every height the formula makes (home tile bake included; a loaded sculpt gets the cut applied in `world.cpp`). To lay out another: `VIBE_DUMP_HEIGHTS=<file>` (with `VIBE_TEST_HOLD`) writes the CPU ground as raw float32 every 8 m over x -1400..3000, z -1400..1400.
  - Verified with a contact sheet per altitude (28 m .. 400 km), frame-to-frame difference of a held camera and GPU frame cost.

- **Number precision (audit 2026-11-18).** Positions are 32-bit floats in world space. Done in double precision or relative to the camera, because they visibly broke with altitude: the view matrix (`player.cpp`), the inverse view-projection (`world_render.cpp`), the sky passes' rotation-only inverse (`frame.cpp`), DLSS / frame generation's clip-to-previous-clip (`dlss.cpp`), the terrain's view rays and the viewmodel. Still plain floats: every other rasterised object's `vp * model` (trees, avatars, projectiles, particles, jets). That is exact to about 2 mm at 20 km and 3 cm at 400 km from the origin - only matters for things drawn close to a camera that is very high up or far out (another player beside you in orbit would shake). The cure is camera-relative rendering for all objects.

What is still missing (in the order to build):
1. **Objects in the middle distance**: trees and buildings end at 3.8 km from the air (1.5 km on the ground). Beyond the raymarched range the far field is shading only. Older note: it is shading on the sphere - no silhouettes, no parallax; the real landscape (drawn to 1.5 km) is a little brighter than the layer around it between 1 and 1.5 km up. Trees and buildings are not in it.
2. **Camera-relative rendering**: positions are plain floats; above ~1000 km (and for anything drawn near the camera at height) precision runs out. Render relative to the camera, keep world positions in doubles on the CPU.
3. **Depth range**: the projection is 0.05 .. 1500 m (also in `fsr3.cpp`, `dlss.cpp`, several shaders). Move to reversed-Z with the far plane at infinity before anything real is drawn far away.
4. Other planets / a moon as bodies, and gravity that points at the planet's centre.

## The terrain shader's main() (2026-11-22)

`terrain_raymarch.frag` holds the set-up and the march; the rest of its `main()` is in five files that are included, in this order, in the middle of it: `terrain_rm_main_water.glsl`, `terrain_rm_main_ground.glsl`, `terrain_rm_main_light.glsl`, `terrain_rm_main_gi.glsl`, `terrain_rm_main_fog.glsl`. They are not functions - they share main()'s local variables - so they cannot be included anywhere else.

## The terrain in passes: hit, ground, water (2026-11-27)

The ray-marched terrain used to be ONE draw whose shader found the surface, shaded the ground and shaded the water: ~10 MB of SPIR-V, 2 minutes and 3-5 GB of the driver's compiler per build, at the SPIR-V optimiser's id limit. It is now three draws, each its own small program built from the same source (`terrain_raymarch.frag` with a define; the shared code stays in the `terrain_rm_*.glsl` / `water_*.glsl` includes, never copied). Code: `src/engine/vk_engine/water/terrain_water_pass.cpp` (header comment), `world_render.cpp` (`terrain_rm_push`: the one place that sets the three draws' push constants, so they cast exactly the same rays), `frame.cpp` (where the hit pass is recorded).

- **Hit** (`terrain_hit.frag.spv`, `VIBE_HIT`): the patch depth / march / far march, what stands in front (depth pre-pass), the water's surface (plane, stream, the sea's swell and grid). Writes each pixel's result into scene binding 64 (RGBA32F, `u_water_hit`): y = 0 no surface, 3 ground (x = t), 1 / 2 water or stream (x = t, z = the swell's scale, w = the distance to the coast). A rendering pass of its own with no attachments, recorded before the pass that draws the terrain (full resolution: before the world pass; low resolution: before its targets are begun). Every pixel of its area is written each frame (`RM_NO_SURFACE`), so the picture is never cleared.
- **Ground** (`terrain_raymarch.frag.spv`, `VIBE_GROUND`; its summer build and its low-resolution pipeline): discards all but y = 3, takes t from the record and runs the material and lighting (`terrain_rm_main_ground/light/gi/fog.glsl`) as before.
- **Water** (`terrain_water_pass.frag.spv`, `VIBE_WATER_PASS`): the water's shading (`terrain_rm_main_water.glsl`) for y = 1 / 2, rebuilding what it needs from the record with the search's own expressions. Drawn right after the ground in the same rendering pass (different pixels), writing its own depth.
  - *Finding the stream* (2026-12-26, terrain_rm_main_hit.glsl): the search for where the ray meets the stream goes by the line between its two ends (halved every third step and wherever an end is off the water), some four looks at the stream in place of fourteen; and the eye's own height over it is the game's (`water_swell.x`), not a look-up per pixel. Hit pass 1.95 -> 1.39 ms over the stream, 1.19 -> 0.89 at the rapid, 1.09 -> 0.94 beside it.
  - *The blocks with water* (2026-12-26, `shaders/water_tiles.glsl`): the hit pass marks the 64 x 64 block of each pixel it finds water at, and the water pass is drawn over the marked blocks alone (an instance a block, `terrain_raymarch.vert` vertices 6 to 11), not over the whole picture: water pass 0.15 -> 0.07 ms (forest from above), 0.28 -> 0.19 (river), 1.58 -> 1.47 (stream filling half the view), the open sea the same. Blocks of 16 made the stream 0.25 ms dearer (pixels on the triangles' seams are shaded twice). `VIBE_NO_WATER_TILES=1`: the whole picture. The same for the full ground build was tried and taken out: no gain, 0.05 ms dearer. Its 0.4 ms was not the search for its pixels but the few dear ones it does have: far steep rock, which worked its slope out from four formula heights after the hit pass had done so. The slope now rides in the hit record (z, w = the normal's x, z where y says a steep face), and a pixel wholly on such a face skips the formula's own normal: the ground pass 0.42 -> 0.37 ms (airbase), 0.66 -> 0.57 (forest from above), 1.20 -> 0.99 (over the cliffs), 0.79 -> 0.58 (coast), the same picture.
  - *2026-12-05, where its time goes* (agent "water"): the sweep (`VIBE_PROF_SWEEP=120 VIBE_PROF_SWEEP_ONLY=water`, `gfx_quality.cpp`) has 15 steps "water: N ...", each leaving out one part of `terrain_rm_main_water.glsl` (`WSKIP(n)`: `RMDBG` 8 + the part's number in bits 4/16/65536/256; never an early return). Cost of the parts (ms of `w_terrain_water`, 1280x720 at scale 1, clock held): coast road at night (3.4 ms) - object detection 0.6, refraction + bed 0.5, shadows 0.45, river near detail 0.5, shore foam 0.4, the flat rest 0.3; the river by the pier by day (8.9 ms) - refraction + bed 5.1 (of it the bed's material and normal 2.7), shadows 1.2, wave normals 1.1, river near detail 0.8, river normal layers 0.6, object detection 0.6; the bay by day (1.3 ms) - refraction + bed 0.4, the flat rest 0.2, surf 0.2. The ray-traced mirror rays, the terrain mirror march, lamp glints, sky taps, froxel and haze were each ~0.
  - *Fixes, the same picture* (`water_wet` bit 2097152 `WOPT`; `VIBE_OLD_WATER_PASS=1` turns them off): off the 2 km home map the refraction ray's bed height and the bed's normal are read from the ground baked round the camera (`nf_height_lin`, `terrain_rm_heightfield.glsl`: bilinear on the decoded texels - the filtered packed bytes are a metre off where a byte carries) instead of evaluating the whole ground twice per step and in `calcNormal`; on the home map the bed's normal is `meshNormal`; "is an object under the surface" reads the patch depth first (the ground formula only where the patch depth has nothing); the whitecaps' noise only where whitecaps can show. Before/after (old -> new ms, RR = Ray Reconstruction, FSR = the FSR path with the AMD machine's settings): coast road night RR 3.48 -> 2.85, FSR 3.47 -> 2.85; bay day RR 1.35 -> 1.08, FSR 1.35 -> 1.07; bay night 1.72 -> 1.50; beach 2.63 -> 1.83; pier day 9.69 -> 5.81, pier night 12.24 -> 8.19; waterfall day 9.46 -> 8.83, night 9.48 -> 8.79. Pictures: mean difference 0.02 - 0.85 of 255; the waterfall's 4.7 is the spray simulation (two runs of the old pass differ by 5.3).
  - *Left*: the sun's shadow under a low sun / the moon (1.2 ms by the pier), the river's near detail and wave normals close up, the hit pass (4.5 ms at the waterfall - not the water pass).
  - *2026-12-08, the ground passes' time* (agent "gperf"; views 300 m up "fly3" 100,300,400 yaw 0.6 pitch -0.35 and 700 m up "fly7" 1600,700,600 yaw -1.2 pitch -0.4, 14:00, held): on the ground the terrain passes are small (RTX 4080, 1920x1080, render scale 0.5, DLSS RR: hit 0.4 - 0.8 ms, ground 0.5 - 0.9, patches 0.3 - 0.5 in the forest, heath, highway, station and close views); FROM THE AIR they are the frame's biggest cost - above 260 m there are no patches and no baked ground, so every pixel runs the far march from the top of the slab and its material per pixel: hit 5.3 / 4.4 ms, ground 2.1 / 2.9 ms. Where the hit's time goes: the 14 halvings after a stride stepped into the ground were a third of it (3 halvings: 5.2 -> 3.4 ms at fly3). **Done**: `raymarch_far_impl` takes 2 halvings, then 4 false-position steps (Illinois) - 6 evaluations of the height formula, the same crossing, the same picture. terrain_hit: RTX 4080 (as above) fly3 5.31 -> 4.93, fly7 4.39 -> 4.60 (within the runs' spread); RX 9070 XT (1920x1080, no upscaler: full size) fly3 7.5 -> 5.3, fly7 5.9 -> 5.2 ms (two runs each). **Tried, not kept**: drawing the patches from the air too and starting the far march short of their depth - hit 5.31 -> 5.02 but the patches cost 0.29: nothing gained (most of the cost is far pixels beyond the patches' 1.5 km). **Done 2026-12-09 (agent "airbake")**: the baked ground texture from the air too (`terrain_bake.cpp` S.air, a negative t0 in grass_params.y; VIBE_AIR_BAKE=0 turns it off): ground 2.8 -> 1.3 ms at fly3 and 3.7 -> 2.2 at fly7 on the RX 9070 XT; RTX 4080 1280x720 fly3 3.58 -> 1.67 ms (frame 15.0 -> 13.0). The first try hung or ended on the AMD PC in two of three cold starts. Root cause: the low-resolution terrain targets (bindings 9..11, the patch terrain's depth picture) were laid out readable at creation only for the temporal strategy; with the patch terrain on and the eye above 260 m nothing draws into them, so the depth target stayed UNDEFINED while every terrain pipeline - now also the bake, every frame - had it bound (validation: VUID-vkCmdDraw-None-09600 on the first frame and after each re-creation). `init_terrain_raymarch_lowres` now lays lr colour, motion and depth out SHADER_READ_ONLY at creation for every strategy: 0 such errors, three cold starts at 300 m clean. **Left as they are** (measured, small): the far march from the ground (0 ms at the heath), the clutter shadow map (already every other frame), the RT shadow rays under RR (1 + 1), tuft placement (~0.2 ms).
- Unchanged: the lite build (first start, does all three in one, simply) is drawn until the hit and water passes are built (`terrain_water_pass_ready`); the ground bake (`VIBE_BAKE`) and the low-resolution march (`VIBE_MARCH_ONLY`) are their own builds as before; `water.frag` (`VIBE_WATER`) is the mesh terrain's water plane.
- **Ground, read only** (2026-12-25, `terrain_ground_read.frag.spv`, `VIBE_GROUND_READ`): the ground shader without the per-pixel material - it draws the pixels whose material the baked ground texture has (out to ~3.5 km) and the full ground shader draws the rest (steep walls, the ground at the feet). Both run the same test right after the baked fetch (`terrain_rm_main_ground.glsl`, `RM_YIELD(rm_baked)` / `RM_YIELD(!rm_baked)`); who yields is told by `grass_params.w` bits 16 (the read build) and 32 (the full one). Until the full one is compiled the read build draws every ground pixel. 217 000 instructions against 723 000, 22 s to compile against 131 in the same cold run. `VIBE_NO_GROUND_READ=1`: as before.
  The baked ground has twelve levels since the same day (was ten): 7.68 and 15.36 m a texel, read out to ~14 km (was 3.5), 25 MB. Before, all the land beyond 3.5 km ran the whole material per pixel. Ground passes together, ms at 1280x720, RTX 4080 (ten levels and one draw -> both changes): airbase 0.69 -> 0.64, forest from above 1.00 -> 0.92, volcano 0.82 -> 0.66, 900 m up 2.20 -> 1.80, river 0.78 -> 0.78. The cached sun visibility stays at level 9 (`kGscTop`).
- **Water, stand-in** (`terrain_water_lite.frag.spv`, `VIBE_LITE_WATER`): flat water in one colour until the water pass is compiled.
- **Built when wanted**: the summer build and the low-resolution pipeline are compiled the first time a frame asks for them (`terrain_rm_request_variant`), the mesh terrain's water plane likewise (`terrain_water_plane_request`) - a first start compiles what the settings use.
- **Plain `glslc -O` again**: each build is far from the id limit (largest id bound ~0.93 M of 4.19 M), so the `VIBE_BIG_SHADER_PASSES` route (glslc -O0 + spirv-opt with `--compact-ids`) was removed. SPIR-V per build 0.8 - 2.1 MB.
- **Measured** (RTX 4080, 1280x720 at render scale 0.5, `VIBE_TEST_COLD_COMPILE=1`): see the "First start" section's numbers.
- **Not done** (the owner's wider list): the ground's material and its lighting are still one pass (the material is not written to a G-buffer that the common deferred lighting then lights - the ground keeps its own lighting: self-shadow march, its GI and fog); no stencil / tile classification (the ground and water passes discard by the record). The ground build is the largest of the three (~12 s to compile cold).

## Small coordinates everywhere (2026-11-22)

A float resolves 4 - 8 mm at 64 km and 1 mm at 12 km. Grass blades need the millimetre: at 64 km they tear into sheared blocks (seen in every wandering chart, whose origin sat at local x = 64,000, and in home's chart out to its 100 km reach). Now the engine's coordinates are small near the ground everywhere on the planet: the same few kilometres of numbers are used again and again, each time for another piece of it. `engine/globe.h` ("Small coordinates", "Home's landscape from another chart") is the reference; in short:

- **Which chart** (`globe_update` in `rocket.cpp`). Home's chart: within 16 km of home along either axis (`kHomeNear`, back at 14 km; until 2026-12-28 12 and 9 km round home), and further out only above 900 m over the water, where precision does not show. Near the ground elsewhere: a **near chart** (`globe::near_chart`) - its origin 12,288 m north of the player, so the player starts at local (0, 12288) and is never further than 4 km from there (`kNearReach`): coordinates stay under 16.4 km. (Not round (0, 0): home's content lives at those numbers in every chart; a site's chart keeps clear the same way.) High up (from 1800 m, back at 900 m) and beyond 92 km from home: the old kind (`high_chart`, origin at local x = 64,000, re-anchored every 16 km), because re-anchoring every 4 km at flying speed would cost more than it gives. `Chart::high` tells the two apart. Home's own mesh parts are drawn in home's chart only (`mesh_parts_now`).
- **The same land from any chart.** Within 90 km of home the land is the flat formula, a function of home coordinates. From a near chart those are never formed in a float: `globe::Ring` gives home = h0 + J (p - anchor); the FBM runs on J (p - anchor) and gets h0's share per octave as a lattice cell and a position in it (`globe::flat_lattice` -> `scene.ring_cell[24]`; shader `rm_noised_i`, `rm_flat_p0`, `rm_ring_hp` in `terrain_rm_noise_road.glsl`; CPU `flat_fbm_d` and `home_coords` in `terrain.cpp`, in doubles). Measured at four places: the ground's height differs by 7 mm or less between the two ways. The slow parts (continents, ranges, woods) take home coordinates from the same mapping.
- **The same trees from any chart** (`veg_stream.cpp`). The streamed woods' 128 m cells are cut out of home coordinates (`globe::home_az`), not the chart's: a cell is a piece of the planet. `generate_cell` lays it into the current chart as a parallelogram; far round the planet, where home coordinates stretch, fewer candidates are kept by the same measure. When the engine changes chart, the loaded cells are carried over (`wv_rechart`) instead of being made again. A cell a generator made across a change of chart is dropped (`globe::chart_serial`).
- **Highways from any chart.** Lines stay in home coordinates; the field and the roadside objects are carried into the chart through the ring's mapping (`highway::bake(..., ring)`, `build_stretch`), CPU queries through `home_coords`. On a change of chart the field is baked again and the stretches are made again.
- **Checks made:** the same road spot and the same woodland spot photographed in home's chart and in a near chart (`VIBE_TEST_NEAR_CHART=1` leaves home's chart 3 km out) - road, rail, grass cut and every tree in the same place; a ride along the coast road across the 12 km hand-over (`VIBE_TEST_HIGHWAY_RIDE=120,9000`) without errors; frame time in the three benchmark views unchanged (24.6 / 20.8 / 27.4 ms).
- **Known limits:** grass blades and small ground detail are laid out in chart coordinates and re-arrange when the chart changes (the land, the trees, the road do not); at the change the woods are put back from the carried cells over a few frames; between 12 and 100 km from home at more than 900 m up the coordinates are still home's large ones (by design); the mapping used by the shader is linear (under 2 cm off within a near chart's reach); woods near the antipode of home are thin (the home map is singular there).

**Tiles, and work from the camera (2026-11-22, later).** What the large engines do about precision is one of two things: shift the world's origin now and then (UE4, Kerbal), or keep positions in 64 bits and hand the GPU small offsets - from the camera, or from a tile (UE5's large-world coordinates, Star Citizen, Flight Simulator). This engine now does the second in the form that fits a ray-marched, formula-made world:
- **A near chart's coordinates are the old chart's less a whole number of tiles** (`kTile` = 6400 m; `globe::near_chart`, `Chart::org`, `Chart::tile`). The land round the player keeps its coordinates exactly, up to that shift - from home's chart into a near chart, and from one near chart to the next (checked: the same spot is at z = -5080 in home's chart and z = 14120 in a near chart, x unchanged). The chart is unrolled round the player (`org` is where its origin lies in its own coordinates); it is re-anchored when the player is 3600 m from (0, 12288) along either axis.
- **So whatever repeats once a tile is the same before and after a re-centre.** `scene_ubo.glsl` has the tools: `TILE_CELL` / `TILE_N` (a cell size snapped to fit a tile a whole number of times), `TILE_FREQ`, `TILE_W` (the same for a frequency), `tile_wrap` (a cell's number wrapped at the tile before it is hashed), `tile_noise2(wp, k, off)` (value noise, the same in every tile). Converted: the grass's blade cells, patches, type field and gusts (`grass_raymarch.frag`, `grass_blades.glsl`); 71 fine-noise calls on a world position in the terrain shader's material, light and pebble code; the highway's textures. NOT converted (these still re-arrange at a re-centre): the close ground relief `rm_ground_detail` and the home road's sand / snow patches (they have twins on the CPU), the scanned ground textures' tile sizes, the water's noise, and noise calls written in other forms than `noise2(pos.xz * k ...)`. Use the tile tools for anything new that is drawn from world coordinates at a scale of metres or less.
- **The grass's blade lattice is worked out from the camera** (`scene.grass_cam`, filled in doubles in `descriptors.cpp`; `g_rel_xz` in `grass_raymarch.frag` `map`): the camera's cell and its place in it come from the CPU, the march's offset from the camera is a small number.
- **Cost:** the three benchmark views 24.8 / 20.9 / 27.5 ms (24.6 / 20.8 / 27.4 before the tile work).
- **The blocky grass, found (2026-11-22).** Far from the origin the grass came out as blocks a few pixels across instead of blades - in home's own chart 10 km out as much as anywhere else. The cause was neither the blade lattice nor the size of the coordinates as such: `grass_raymarch.frag` took its view ray as `inverse(view_proj) x ndc - camera`, with the point on the near plane, 5 cm from the eye. That sum puts the camera's coordinates in and takes them out again; at 10 km (a float resolves 1 mm) the direction was left with two digits, and neighbouring pixels got the same ray. (Found with debug views of the ray direction and the hit distance; ruled out on the way: the blade lattice, the low-resolution pass's start distance, the grass's shadows, the upscaler.) Now `scene_ray(ndc)` in `scene_ubo.glsl`, from `scene.ray_mat` = inverse(projection x the view's rotation), worked out in doubles with no position in it. The terrain pass always had its rays that way (`pc_data.inv_view_proj` in `frame.cpp`).

**Rules, so that this stays fixed** (the tests in `tests/test_globe.cpp` hold the chart side of them):
1. **A view ray comes from `scene_ray()`** (or a matrix without the camera's position in it) - never from a world position less the camera's.
2. **Nothing may assume the engine's coordinates are a place.** They are a place less some tiles, in a chart that changes. Content with a place of its own keeps it in home coordinates or as a planet point (the woods' cells, the highways' lines, a site's `G`) and is carried into the chart: `globe::Ring`, `key_to_chart`, `to_chart(to_planet(...))`.
3. **What is laid out in chart coordinates is made again, or carried over, when `globe::chart_serial()` changes** (the highway's field and stretches, the woods through `wv_rechart`).
4. **Fine patterns worked out from a position repeat once a tile**: the `TILE_*` tools and `tile_noise2` in `scene_ubo.glsl`.
5. **Things thinner than a few millimetres are worked out from the camera outward** (the grass's blade lattice: `scene.grass_cam`), with the camera's part done in doubles on the CPU.
6. **The landscape's own formulas take a lattice cell and a position in it per octave** (`globe::lattice`, `globe::flat_lattice`), never a large coordinate times a frequency.
7. **Check a precision fix at full resolution, in daylight, close to the ground, with the same place photographed in home's chart and in a near chart** (`VIBE_TEST_NEAR_CHART=1`; `PrShot10.cmd` on the test PC). A small dim capture hid this fault once.

**Rule 4, state (2026-11-22, evening).** Converted since: the close ground relief (`rm_ground_detail`, with its twins `grass_ground_relief` in the grass shader and `raymarch_ground_relief` on the CPU), the stones (`peb_layer`, `peb_vnoise`), the turf's green and brown patches and the rock's grain (noise on a turned lattice: `tile_noise2_rot`, which turns by the angle of a whole-sided triangle - the only angles at which a tile's shift lands on whole cells), the red sand's patches, the snow's and the sand's grain. The scanned ground textures needed nothing: their repeats (0.45, 0.30, 0.55, 1.9 per metre) already fit 6400 m a whole number of times, as does any frequency with two decimals. The measure: the same ground photographed in home's chart and in a near chart (`PrShot11.cmd`) - the same blades, stones and patches; mean difference 7 grey levels against 2 between two runs in one chart, the rest being the finest grain, which is a little softer where coordinates are 14 km (rule 5 would cure that for the ground as it did for the grass). Not converted: the home road's cobble warp and its sand / snow patches (home only, twins on the CPU), the water's noise, craters, ice.

Stray trees: the woods keep a few lone trees in open country whatever the forest rule says; nothing is planted on a highway or on a site's own ground any more (`world_highway_distance`, `world_site_clearing`). (2026-12-30: they ask a place's `woods` as well; a pine stood in the hospital's paving.)

Cost of all of it: the three benchmark views 25.1 / 20.9 / 27.6 ms (24.6 / 20.8 / 27.4 before the tile work).

**A re-centre is not an event any more (2026-11-22, night).** When the engine shifts its coordinates by whole tiles (`globe_enter` between home's chart and near charts), nothing is torn down and rebuilt; everything is moved in the same step:
- *The renderer's memory of the last frame* - the last view-projection (motion vectors, every temporal history), the vegetation's Hi-Z view, footprints, ripples: `globe_shift_history` (`rocket.cpp`). Before this the frame of the shift came out dark and smeared: every history was reprojected 6 km off.
- *The streamed woods*: `wv_rechart` rewrites every live tree's GPU slot in place (it used to empty the pool and refill it over the next frames), and forgets the camera's last position (the jump read as a speed of hundreds of km/s, and the woods were given up as "outrun").
- *The near-field ground bake* the grass stands on: its origin texels are rewritten and it stays in use (`wv_rechart`).
- *The highway's field*: its window is moved (`hw_shift`) - what it holds does not depend on coordinates.
- *The roadside stretches*: `hw_objects_shift` adds the shift to each part's transform. A mesh part has a transform now (`CastleMeshGpu::xf`: drawn with it, in the TLAS with it; identity for everything else), and a stretch's vertices are kept relative to a point of its own, placed by `xf` - the same path whether or not the engine has re-centred.
Checked on the test PC by capturing the frames either side of both kinds of shift (`RideTest4.cmd`: home's chart to a near chart at frame 951, near chart to near chart at 1778): road, rail, trees and grass carry through; `VIBE_LOG_HIGHWAY=1` logs each shift with its frame number. A change to or from a site's chart or a high one is still a rebuild (those are not shifts).

**Known, not from this work:** the guard rail's steel flips between bright and dark from place to place. It is seen nearly edge-on along the road, and the lighting pass's ray origins - rebuilt from depth and pushed toward the camera (`wp_safe`) - do not clear a surface seen at that angle, so its own beam shadows it or not by rounding. Needs an offset along the surface normal for thin parts.

Cost after all of it: the three benchmark views 25.1 / 21.0 / 27.8 ms.

**Flicker while walking: rays that start inside their own surface (2026-11-22, night).** Three complaints, one family of causes; all in the lighting pass's rays (`deferred_lighting.frag`) or the glass.
- *Walls, the launch tower, the rocket's concrete flickered light and dark in the pattern of their texture.* A wall with relief is drawn with its depth pushed into the stone (`cube.frag`), up to some 20 cm behind the face the ray tracing knows, by an amount that follows the texture and changes with the view. Rays from there - ambient occlusion first, the sun's shadow and bounce light too - met that face from behind and took it for an occluder. Now a ray from a solid receiver that meets a surface from behind within 30 cm is carried on from it (`g_rq_from_solid`, `any_hit_once`, `closest_hit_once`: `rayQueryGetIntersectionFrontFaceEXT`). Measured on the tower's side while walking past (mean change between two frames, 0 - 255): 10.4 -> 2.3, what it is with ambient occlusion off.
- *The geometric normal* (`Ng`, from the depth buffer's neighbours): those rays leave from it and fan out round it, not round the normal-mapped `N`, whose fan dips under the real surface. The guard rail's steel no longer flips between bright and dark from place to place.
- *Ambient occlusion has fixed directions*, the same for every pixel and frame, like the terrain's sky probe: the answer depends on the place alone. (Under Ray Reconstruction it used to take 2 random taps; it takes the 4 fixed ones now.)
- *Everything behind glass flickered, the monitors first.* Glass is drawn as a part of its pixels; the pattern changed every frame for the temporal pass to blend - neither upscaler did. The pattern is fixed on the screen now and sparser head-on (5 %, was 13 %). A stipple is still seen in panes at a grazing angle: real blending needs a pass of its own for glass.
- The model's screens stand 12 mm proud of their panels (were 1.5 - 5 mm: depth fighting from across the hall).
How it was found, for the next time: `VIBE_TEST_DOLLY=<vx>,<vy>,<vz>` moves the held camera at walking speed; capture two consecutive frames (`--screenshot-after 300` and `301`), difference them (a still camera's pair is the noise floor), then switch the lighting's parts off one at a time in the cfg (`FrShot.cmd`, `FqShot.cmd` on the test PC). On that PC a killed run leaves its batch file running: end the `cmd.exe` too, or two runs overlap and the captures are worthless.
Cost: none measured (benchmark 25.3 / 21.3 / 27.7 ms).

## The ground's shading rate (2026-11-23, night)

`shaders/terrain_vrs.frag`, `frame.cpp` "Pass 0.65", `world_render.cpp tr_vrs_near_m`. The rate image is drawn every frame from the terrain's low-resolution march (binding 34): a tile is shaded once per 2 x 2 pixels where ALL the ground in it is nearer than a distance and of one piece; far ground and every outline keep every pixel. It replaces the fixed pattern (coarse toward the screen's edges, whatever was there: far mountains at the sides came out in steps).

- *Coarse shading on ground that stands still in the picture shows.* Close view, everything within reach at 2 x 2: terrain pass 12.6 -> 5.9 ms, and the paving a mosaic of 4 x 4 screen pixels - the upscaler cannot rebuild what was never sampled, and the blocks sit on the pixel grid, so its jitter does not move them. So the distance comes from the camera's speed: `terrain_vrs` 1 = nothing up to 6 m/s, then 1.2 m per m/s (29 m at 108 km/h); 2 = 8 m at any speed, then 1.6 m per m/s. Standing or walking at level 1: every pixel, and the pass is not run.
- Measured on the course on autopilot at 108 km/h, 3440 x 1400: terrain pass 4.3 -> 2.4 ms, frame 19.4 -> 17.1 ms.
- It needs the march pre-pass (`terrain_rm_prepass`) and the full-resolution terrain (`terrain_raymarch_scale` 1; the march itself also runs ahead of the low-resolution terrain - last section). `VIBE_TEST_VRS_NEAR=<m>` sets the distance (tests).
- Known: the validation layer reports that the other pipelines of the world pass were not created for a shading-rate attachment (they have no shading-rate state and draw at 1 x 1; it was so with the fixed pattern too).

**A mesh for the near ground would not make it faster** (measured the same day, close view at home, terrain pass 12.5 ms): the march alone (`VIBE_RM_SKIP=64`) is 4.7 ms, and starting every pixel's march at the hit of the low-resolution march (`terrain_rm_start_at_hit`, what a mesh under the ray would give) makes that 4.6 ms and costs 1.1 ms in the pre-pass. Without the pre-pass at all the pass is 13.4 ms. The march's time is the last few evaluations of the detailed surface (relief, stones) and the root find, not the way to it; the rest of the pass is shading. A near mesh would pay off only as a second ground renderer whose detail is baked (geometry and textures instead of the formula) - and would then have to match the raymarched ground's look and shape at the hand-over.

**The low-resolution terrain's upscaler, reviewed** (`terrain_raymarch_compose.frag`; same view: 50 % with "temporal" 4.7 ms against 12.5 at full size): smooth, but the paving's joints and the sand's grain are gone, and the two-frame checkerboard leaves a fine stipple on high-contrast ground. The pass is a spatial upscale (Catmull-Rom limited to the 2 x 2 neighbourhood, a sharpen) plus the one frame before; it cannot bring back what its samples never held. What would: a full-resolution picture of the terrain alone that is kept from frame to frame (four sample positions in turn, last frame's picture moved by the motion vectors and limited to the range of this frame's neighbourhood) - the terrain's own temporal upscaler in front of DLSS. It needs its own target, because the world pass draws objects over the terrain. Built since: "The terrain's temporal upscaler" below.

**The step factor goes down to 0.05** (2026-11-24, was 0.15: the menu, the three clamps in `world_render.cpp`, and `rm_step_budget` up to eight times the step count instead of three). Far view, terrain at 75 %: 8.8 ms at 0.15, 9.3 at 0.10, 10.6 at 0.05, the low-resolution march 0.47 -> 1.01; no holes seen.

**The march's reach does not depend on the step factor** (`terrain_rm_heightfield.glsl rm_step_budget`, 2026-11-23). A step is the factor x the clearance, so on a small factor (0.15, set to keep steep rock faces whole) a ray skimming the ground got a fraction as far on the same step count and gave up a few hundred metres out: a strip of sky between the near ground and the far land, from the ground only (from 100 m up every step is large). The step count of the settings now stands for a factor of 0.55, and a smaller factor gets proportionally more (three times at most); the low-resolution march also lengthens its stride with distance, up to what a factor of 0.55 takes and no further (a block's ray that jumps a ridge leaves a block-sized hole). A factor of 0.55 or more marches as before. Cost at 0.15 / 192 steps in the view along the course: the low-resolution march 0.47 -> 0.78 ms, the full pass unchanged.

## The terrain's temporal upscaler (2026-11-24)

`shaders/terrain_rm_resolve.frag`, `terrain_rm_upscale.glsl` (the enlargement, shared with `terrain_raymarch_compose.frag`), `frame.cpp` "Pass 0.55", `src/engine/terrain_keep.h` (the sample places; `tests/test_terrain_keep.cpp`). With the terrain below full size and "temporal reconstruction" on (`terrain_rm_temporal`; the Medium and High levels of "Terrain resolution"):

- A picture of the terrain alone is kept from frame to frame: two RGBA16F images written in turn (rgb colour, a distance; the `lrb_color_*` / `lrb_depth_*` fields, bindings 36 / 37). It is needed because the world pass draws objects over the terrain - the frame's final picture cannot be its history.
- **The kept picture is twice the render size each way** (`tr_->keep_extent`). The main upscaler (DLSS, FSR) moves the camera by part of a pixel every frame and builds the screen's detail from what it finds at those places, so it must be handed, every frame, what the ground looks like at that frame's place inside each pixel. The first version kept a picture of the render size: one fixed place per pixel. Read between its pixels it gave the upscaler the same picture every frame, and paving ten metres off came out in blocks the size of a rendered pixel (its joints are one screen pixel wide). That was the fault that looked like "the low-resolution pass shades the ground more simply" - it does not; the pass is the same shader with the same push constants.
- The low-resolution terrain is moved inside its own pixel to n x n places in turn (`terrain_keep_phase`, `tr_->lr_phase`): n = 4 at half size (each of its pixels covers 4 x 4 kept pixels, a round is 16 frames), 3 at three quarters, never more than 4. In ordered-dither order: any four frames in a row take one place in each quarter of the pixel.
- *The kept picture lives in the STILL picture's pixels.* A history that followed the camera's sub-pixel offset was sampled between its pixels every frame and only blurred. The low-resolution terrain takes that offset out (`lr_jit = lr_phase - jitter / 2`) and the compose pass reads the kept picture where its own moved pixel lies in it.
- The resolve pass, per kept pixel: last frame's picture where the ground has moved from (Catmull-Rom, five taps - with the plain bilinear filter a turning camera had no more detail than the plain enlargement), used where its distance agrees and limited to a range round this frame's own colour there; this frame's sample where one falls on the pixel (60 % of it: the ground's light is traced with a few rays a pixel, and a pixel is the mean of its last few samples); 0.6 % of this frame's plain enlargement, so an error does not stay.
- The compose pass takes its colour from the kept picture; depth, outlines and motion stay this frame's. Pixels that come from the kept picture are marked as the full-resolution terrain marks its own (`gbuffer1.b` 0.7); only pixels enlarged from this frame alone keep the 0.6 that makes `rr_guides.comp` hand Ray Reconstruction a flat guide.

Measured (close view at home, 3440 x 1400 at render scale 50 %, 14 h, still camera; mean difference from the full-resolution picture, of 255 - two runs of the full-resolution picture differ by 1.1 - 1.4):

| | sand near | sand far | paving near | paving 10 m off | terrain pass |
|---|---|---|---|---|---|
| 50 %, plain enlargement | 8.5 | 4.6 | 12.6 | 18.4 | 7.5 ms |
| 50 %, first version (kept picture of the render size) | 7.5 | 4.4 | 10.4 | 13.8 | 7.5 + 0.4 |
| 50 %, kept picture twice the size | 5.7 | 3.6 | 6.5 | 9.3 | 7.5 + 0.44 |
| 75 %, plain enlargement | 7.8 | 4.1 | 9.6 | 14.2 | 14.6 |
| 75 %, kept picture twice the size | 5.6 | 3.4 | 5.9 | 8.6 | 14.6 + 0.46 |
| full size | | | | | 20.2 - 20.6 |

(The times are with the quality rows as in the player's file that day - sun shadows, bounce light and terrain shadows at their highest; they are higher than the 12.5 ms of the sections above.) Change from one frame to the next, still camera: 1.0 - 1.5 of 255 on sand and paving in all three of full / plain / kept - the kept picture does not flicker. With the kept picture, 75 % is hardly nearer the full picture than 50 % and costs twice as much: the High level could go to 50 % (not changed).

In a steady turn (0.1 rad/s, two rendered pixels a frame): no trails or blocks; the paving keeps its stones and joints, the sand's grain is softer than at full size and a little sharper than the plain enlargement.

Known:
- *Light that changes quickly shows the round.* The shadow of grass swaying in the wind on sand: the sixteen kept pixels under a low-resolution pixel hold sixteen different moments, and the shadow comes out in a pattern four screen pixels wide instead of blades (the plain enlargement shows it as blobs; neither is the full picture). Tried without effect: limiting the history round the plain enlargement instead of round the four neighbours' own range, and going over to this frame's enlargement where the history was cut off (both are in). Also tried, and taken out again (2026-11-24): a measure of change in the compose pass - each of this frame's samples against last frame's kept picture at the very place it falls on (the same point of the ground a round ago, so fine detail does not count), only where the ground stands still, the kept picture itself left alone. It cannot tell a moved shadow from noise: on still, evenly lit sand a fresh sample differs from the kept one by 15 - 25 %, because the ground's light is traced with a few random rays a sample. A threshold above that misses most real change; one below it flags a tenth of all ground pixels at random. It would take the ground's light without its noise (the sun's shadow term kept apart from the traced bounce light) to compare. (Whether that difference is the light's noise was then tested from the other side: with a sample counting for 20 % instead of 60 % - each kept pixel the mean of many more - the kept picture was no nearer the full one, sand 6.1 against 5.7. So it is not simply noise frozen into the kept picture, and what the two samples of one point differ by is not explained.)
- An outline of ground against ground (a near bump in front of far ground) is this frame's low-resolution picture, never the kept one.
- The validation layer reports once that binding 36 is in the colour-attachment layout: the resolve pass writes one of the two kept pictures while both are named in the descriptor set. The shader reads only the other one.
- Rain and snow (same close view, kept / plain, of 255): rain - sand 5.0 / 8.1, paving near 3.7 / 8.2, paving 10 m off 7.2 / 14.2; snow - 0.2 - 4.5 / 0.2 - 8.9, to the eye the same picture as full size. Walking: one capture, mostly tall grass, nothing wrong in it - not a real test.

How it was found, for the next time a low-resolution pass "looks different": the three captures (full, 50 % plain, 50 % kept) of the same held view, cropped at the same place and enlarged eight times, showed blocks exactly one RENDERED pixel in size - the low-resolution picture's pixels are twice that. A debug colour in the compose pass (not in the resolve pass: what that writes is its own history next frame, so the colour feeds itself) showed that nearly every ground pixel did come from the kept picture.

Capture recipe: a copy of `vibe_settings.cfg` with `terrain_raymarch_scale = 0.5`, `terrain_rm_temporal = 1`, `time_of_day = 14`, `day_night_enabled = 0` and the close view of `tools/perf/bench.sh`, run with `VIBE_CFG=<copy> VIBE_TEST_HOLD=1 VIBE_TEST_GROUND=1 VIBE_NO_NET=1 VIBE_TEST_SIZE=3440x1400 build/vibe.exe --frames 330 --screenshot x.png --screenshot-after 300` (`VIBE_TEST_PAN=0.1` and a yaw 0.5 rad less for the turn that ends on the same view). The `gfx_*` rows in a cfg copy do NOT set the settings they stand for at load: set the settings themselves.

**Fast ground goes back to the plain enlargement** (`terrain_rm_resolve.frag`, `rush`). Ground that comes toward the camera grows in the picture from frame to frame, and what was kept of it is stretched along. Driving at 72 km/h the road came out in blotches the size of a low-resolution pixel - worse than the plain enlargement. The resolve pass measures how much the picture stretches at a pixel in one frame (the motion's change over one low-resolution pixel): up to about 1 % the kept picture holds, from 4 % on nothing is kept there (alpha 0: the compose pass enlarges this frame's picture itself and marks the pixel as it does without this pass); likewise from 5 - 10 low-resolution pixels of motion a frame. At 72 km/h that is: kept beyond some 30 m, plain inside 8 m. A turning camera stretches nothing, and the still view and the turn measure as before.

More views, same day (difference from full size, of 255; kept / plain): night at 23 h - 0.4 - 0.9 / 0.5 - 1.9; the far view of `bench.sh` - paving 7.1 / 15.0, sand 5.3 / 8.5, the hillside 3.0 / 4.8, the mountains 5.3 / 6.5. Driving the course on autopilot (`VIBE_TEST_JEEP=1,9 VIBE_TEST_JEEP_AT=1689.5,837.2,3.14159`, no `VIBE_TEST_HOLD`): the same picture as the plain enlargement, as intended. Walking was not captured (the rule above covers it: plain inside about 2 m).

## The land from the air: no longer washed out (2026-11-24)

Seen while testing the clouds: from a camera held 600 m up the land was pale blue-white, from 1500 m a white sheet (snow patches only). Not the clouds, the mist, the ground fog or the distance fog (each switched off: the same picture); with the ground's shading flat the land was there. Two causes:

- *`ground_haze.glsl ground_haze_air()`*: the haze laid over far ground took the colour of the sky just over the horizon for EVERY ray - also one that goes down. That band is the brightest part of the sky (a line of sight through hundreds of kilometres of air). Now a ray that goes down at an angle takes the sky's colour from the same angle up (about as much air), and of that only the share that lies below the camera (`1 - exp(-height / 3000)`; blended in over the first 0.25 of downward slope, so a view along the ground is as it was). Shared with the trees and buildings (`deferred_lighting.frag`).
- *`atmosphere.cpp`, the haze's stretch* (`aerial_scale`, 6 in the player's settings: the game's distances are short, so the air acts as six times as much) is for views along the ground. It eases back to 1 between 300 m and 4 km up: through six times the air the land from 1500 m was the sky's blue.

Looked at (1280 x 536, 14 h, clear): 300 / 600 / 1500 / 4000 m up at (-300, -5200) - the land is there at every height, dark green-blue with its snow, bluer with height; from the launch tower at home the far mountain as before (the land below the eye a little less pale: 12 of 255). Not looked at: dusk and night, the way up to orbit (the far field takes over from 25 km), other weather.

## Regions: custom ground and content on the procedural planet (2026-11-26)

The planet is a formula everywhere. Hand-made work used to be possible in two forms only: home's 2 km sculpted tile, and a site's ground "by rule" (a level top). A **region** is the general form: stored data laid over the formula at ANY place on the planet, streamed in near the player and freed out of range. This section is the design; the code is `src/engine/sector.h` (addresses), `src/engine/region_tile.h` (height tiles: format, reading rule, store, the loaded set), `src/engine/vk_engine/terrain/regions.cpp` + `state/regions.h` (streaming, GPU, editing), `shaders/region_tiles.glsl` (the shader's reading). Tests: `tests/test_sector.cpp`, `tests/test_region_tile.cpp`.

### 1. Sectors: one address for a piece of the planet

Engine coordinates are a chart - small numbers that mean another piece of the planet every few kilometres ("Small coordinates everywhere"). Stored data, and later servers, need a name for a place that does not change with the chart. `globe.cpp` had none (charts wander with the player; home coordinates are singular on the far side), so there is one now: **the planet as a cube blown up to a sphere, each face a quadtree** (`engine/sector.h`).

- A sector is (face 0..5, level 0..28, i, j), packed in 64 bits (`sector::Id`), named in files and messages as `face-level-i-j` (`2-14-8191-8192`). Level 0 is a face (9,990 km across); each level halves the cell: level 8 = 39 km, 10 = 9.8 km, 14 = 610 m, 20 = 9.5 m, 28 = 3.7 cm.
- Face coordinates are equal-angle (cells the same width along a face's axes, at most 1.41 times smaller in area at its corners). Cells are not squares of round metres - nothing is on a sphere - so stored data is laid out in the cell's own 0..1 coordinates and mapped into the chart by the engine.
- Home is the middle of face 2 (the planet's top); its a axis is east, b is south. The nearest face edge is 5,000 km away.
- Pure functions, integers and doubles only (as exact 5,000 km out as at home): `cell_at(G, level)` / `point(id, fa, fb)` (planet unit vector <-> sector), `parent` / `child` / `ancestor` / `contains`, `neighbour` / `neighbours` (across face edges; 7 at a cube corner), `cover(G, radius, level)` (the sectors within reach of a point), `to_chart` / `from_chart`, `name` / `parse`.
- **For shaders**: the exact mapping goes through the planet's unit vector, which a float holds to half a metre. `sector::chart_map` gives chart position -> cell coordinates as a second-order series round an anchor, relative to a base cell so the numbers stay small; within 4 km it is the exact mapping to under 2 mm (tested at home, 5,000 km out and by a cube corner). The CPU uses the very same series, so both sides agree.

### 2. Height tiles

A region's ground is stored as **height tiles**: a DELTA over the formula (0 = pure formula), so the formula's own detail carries on under sculpted ground and everything outside blends by itself. Home's sculpt has always worked that way (`sampleHeightDelta`); a tile is the same idea, addressable anywhere.

- **One tile = one level-14 sector** (`kTileLevel`: 610 m at most, 430 m by a cube corner), **513 x 513 samples** (`kTileN`: 512 steps, 1.19 m a step at most - home's sculpt is 1 m), **16-bit**, in units of 1/64 m (1.6 cm steps, +-512 m; the unit is in the file). Why these: 1.2 m is the scale sculpting works at (what is finer comes from the formula and the materials); 513 puts the outer samples ON the sector's edges so neighbours share them; a tile is 526 KB - one disk read and one small upload - and a 3 x 3 block round the player is 4.7 MB.
- **Reading rule** (the same on both sides: `region::sample` on the CPU, `region_delta` in `region_tiles.glsl`): bilinear between the four samples round the point, read with four exact texel fetches (not the sampler's filter, which moves in 1/256 steps of a texel - the normal takes its slope over 2 cm), times the edge mask.
- **Edge mask**: a tile fades to zero over 1/16 of its side (38 m, smoothstep) toward every edge where the ground does not continue into a LOADED neighbour, and toward a corner point unless all four tiles round it are loaded and joined. So there is never a step at a tile's border - whatever was painted there, and also while a neighbour is still on its way from a server. Two tiles continue into each other when both say so (`joined` bits in the file, set by the tools when the shared edge samples agree) and both are loaded. The rule is worked out per loaded set (`ActiveSet::update_fades`), 8 bits a tile.
- **File** `h_<sector>.vht`: 32-byte header (magic `VHT1`, format version, samples a side, sector id, unit, joined bits, compression, payload size, FNV-1a checksum), then the samples raw. The full layout is at the top of `region_tile.h`. Compression 0 is the raw samples (the editor's and the shipped tiles). Compression 1 (2026-12-27, `encode(t, true)`) is what a hosted place sends: each sample against the plane through its three neighbours, as variable-length numbers with runs of zeros in one; a hill of 200 m takes 5 to 50 KB instead of 526. A file with an unknown version or compression is refused, not guessed at.
- **Index** `idx_<level-8 sector>.txt`: text, one line `tile <sector>` per height tile in that 39 km sector. It is what tells the engine that a place has stored ground at all - nothing is probed per cell. Other first words are skipped, so other kinds of region content can be listed in the same file later.
- **Where**: `levels/city/regions/` (shipped), then `cache/regions/` (fetched, or made in the editor; a cache tile stands in for a shipped one of the same sector). **A server client plugs in without the engine changing**: `region::Store::request(file)` is called when an index, or a tile an index lists, is wanted and in neither folder; it has only to put the file into `cache/regions/`. The engine looks again every 3 s; until then the land is the formula's.
- **A place's own ground: guests** (2026-12-27, `region::Guest`, `Store::guests`). A place package may name height tiles (`heights ground/h_<sector>.vht` in its `place.pkg`); they come and go with the place (`PackagesSys::pkg_ground` -> `TerrainDataSys::ground_guest`) and use the same 32 slots, the same upload and the same shaders. A guest's tiles are ADDED to what is stored there (two places near each other both count); a tile in `cache/regions/` stands as it is. Further than `reach` from its place (1,500 m for a place that arrives, no limit for the level's own) a guest's ground fades to nothing over the last tenth, so nobody moves a neighbour's land. The coarse tiles (28 and 7 km) come with the place's stand-in, the fine ones when somebody is within 3.4 km. `region::make_ground` (`region_make.h`) makes all levels from one function of east and south; `vibe_sectors ground` makes them from a picture, or cuts them out of `cache/regions/` (the brush's work).

### 3. Streaming and the GPU

- **Budget: 32 slots** (`kSlots`) - one R16_SNORM array texture of 32 layers of 513 x 513 (17 MB on the GPU, the same again on the CPU when all are in use). **Load within 1,800 m** of the camera (distance to the tile's bounding circle), **free beyond 2,400 m**. More tiles in reach than slots: the nearest win - a farther loaded tile is put out for a nearer one - and it is logged (`[regions] budget`).
- **Off the frame's critical path**: a tile's file is read and checked on a worker thread, one at a time; the upload is one 526 KB copy recorded at the start of a frame; the tile joins the loaded set two frames later (when no frame in flight can read the layer half-written).
- **How a shader finds the tile under a point in constant time** (`shaders/region_tiles.glsl`, scene set bindings 49 = a small uniform block, 50 = the array texture; nothing was added to the scene block): a bounding circle of everything loaded (most ground is outside it: one test); then the series of section 1 turns the chart position into cell coordinates within a **16 x 16 window of sectors round the camera**; one byte per window cell says which slot, if any; the fraction within the cell is the tile coordinate. No loop over tiles. A second window serves another cube face when one is within reach. The window is placed again when the camera has moved a few cells, or the chart changed.
- **Limits**: tiles are streamed at one level (14). The address and the file carry the level, so a coarser level for the distance (a 2.4 km tile at 4.8 m a sample) can be added with the rule "the finest loaded tile at a point wins" - not built. The ground may not rise above the terrain shader's ceiling (`terrainMaxHeight`: 200 m over the datum). Beyond the 1,500 m the ground is drawn to, the far march shows a tile only while it is loaded (2.4 km).

### 4. One ground function, both sides

- **GPU**: `sampleHeightDelta` (`terrain_rm_height_tex.glsl`) returns home's delta plus `region_delta`; every height the terrain shader makes already ends with it (`terrainM*`, `terrainB_slope`, so: the patch vertex shader, the march, the far march, the shadow march, the baked ground texture).
- **CPU**: `world_ground_height` (`terrain.cpp`) adds `region::ground_delta(x, z)`, and `sample_terrain_height` adds it over home's heightmap. It reads the loaded set, published as one unchanging object (`region::set_active`), from any thread; with nothing loaded it costs one load of a number.
- **What is told when a tile arrives, leaves or is edited** (`regions_ground_changed` in `regions.cpp` - a new thing that stands on the ground hooks in there): the patch terrain's kept node bounds under the tile (`tp_->bounds`), the baked ground texture (drawn again over the tile's box: `terrain_bake_redraw`), the near-field ground bake the grass stands on (`wv_nf_invalidate`), the streamed woods' cells under the tile (made again, the old trees staying until the new ones are there: `wv_ground_changed`), and - when the tile overlaps the home tile - home's full-height texture (the grass and the castle road read it), physics heightfield, ray-tracing mesh and its fixed trees (`regions_refresh_home`: each tree is lifted by what the tiles add where it stands). That last part is the end-of-stroke work of home's own brush - a wait for the GPU and a rebuild of the whole 2 km: **0.8 - 1.2 s, once, when a tile over home arrives, leaves or a stroke on it ends**; a tile anywhere else costs nothing of the kind. Not moved under a tile over home: home's small plants and loose stones (`scatter`), its rocks, the castle lane and the road (they keep their own heights), the baked sun shadow and the curvature bake. Away from home there is no physics ground at all yet (cars and people take the ground from the CPU function, which has the tiles).
  *Home is told exactly* (2026-12-30, `home_part`): the box where a tile really has ground over home, not a disc round the whole piece. The coarse copy of a road, 6 km
  long, reached home's corner with nothing in it, and all of home was made again: 1.2 s of standstill two seconds after every start. Now nothing is. Only trees on home's own map are
  lifted with it (`regions_lift_trees`): the eight in planters at (1620, -1970) stand on a place's ground and were lifted 21 m into the air.
- **Home is not a region yet.** Home's sculpt stays as it is: a 2048 m float heightmap at 1 m in home coordinates, baked whole (formula + plateau + river + road cut), from which a dozen systems are built at start-up (the delta and full-height textures, the physics heightfield, the ray-tracing mesh, the CLOD pyramid, the baked sun shadow, the curvature bake, the grass mask, the fixed planting). Turning that into tiles means resampling it onto sector cells (which are not aligned with home's grid: home sits on the corner of four cells) and rebuilding each of those systems from tiles - with the castle's look depending on every centimetre of it. Not safe in one round; a region tile may overlap home (it adds to home's ground).

### 5. Authoring

- Menu > Terrain Edit > "Region tiles": *New tile here* (an empty tile for the sector under the camera, in `cache/regions/`), *Edit region tiles* (the brush - raise, lower, smooth, flatten - then works on region tiles anywhere, found by a march over the CPU's ground; saved at the end of each stroke), *Stamp mesa / crater here*.
- By code: `region::stamp(store, G, shape, radius, height)` adds a mesa or a crater-with-rim to every tile it reaches (made if not there), joins them and saves them - the test generator, and the shape of what an importer would do.
- Hooks: `VIBE_REGION_TEST=<mesa|crater>,<east m>,<south m>[,<radius>,<height>]` stamps one at start-up (home coordinates); `VIBE_REGION_NEW=1` makes an empty tile under the camera at start-up; `VIBE_LOG_REGIONS=1` logs every load, slot, free and the frame's cost; `VIBE_NO_REGIONS=1` turns the system off; `VIBE_REGION_DIR=<folder>` is used instead of `cache/regions/` (test runs: nothing is left in the game's own cache). The test shape is not stamped a second time where stored ground already lies.

### 6. Content in regions, and sites

A site's content still has one slot (`sites.cpp`). Lifting that is deep, not a constant: every site has a chart OF ITS OWN and its content is built at fixed engine coordinates in it ((0, 12288): "Sites"), drawn only while the engine is in that chart (`site_here()`); the scene block carries one road and one site's ground; the shader and the far field know the nearest site only. Two sites' content at once needs content placed by sector in whatever chart the engine is in (as the roadside objects and the woods are), i.e. sites rebuilt on this section's addressing. Left as is. **A site and height tiles coexist**: the tile's delta is added after the site's ground rule on both sides, in any chart.

### 7. How per-sector servers would use this (nothing is built; for the session that does)

- **The unit of ownership is a sector of one fixed level** (say level 8, 39 km, or level 10, 9.8 km - a constant of the protocol). `sector::cell_at(G, level)` of a player's planet point is "which server". A server's world state is keyed by sector id; a coarser sector's owner can be the parent of finer ones (`ancestor`), so a quiet continent is one process and a busy town is split.
- **Interest = the sectors within reach**: `sector::cover(G, radius, level)` is the set a client subscribes to and a server replicates from; it crosses face edges and cube corners by itself.
- **Hand-over at a border**: positions on the wire must be chart-independent - a sector id plus the 0..1 position in it (`cell_at(..., &frac)` / `point(id, fa, fb)`), or the planet unit vector in doubles; never engine coordinates (today's LAN protocol sends home-chart floats: "Multiplayer (LAN)"). A player whose `cell_at` changes owner is handed to the neighbour (`neighbour` / `neighbours` name it); with hysteresis (hand over a few hundred metres past the border) so a walk along it does not ping-pong. During hand-over both servers have the player in their interest set, because `cover` of a point near a border holds both sectors.
- **Data follows the same keys**: a server serves `idx_<its sector>.txt` and the `h_*.vht` files it lists (`region::Store::request` asks for exactly those names), and would list its sites and other content in the same index.
- **What a server session should NOT take from this round**: tiles of several levels, more than one site's content at once, and physics ground away from home are not there; positions in today's network protocol are engine floats.
- **Read first**: `engine/sector.h`, `engine/region_tile.h` (top comments), `engine/globe.h`, this section, "Sites", "Small coordinates everywhere" (rule 2: nothing may assume engine coordinates are a place), `net/net_state.h`.

### 8. Checked, measured, not checked (2026-11-26)

- **Unit tests** (15 cases, run in under 2 s): sector ids and names; point <-> sector round trips at levels 0..28 at home, 5,022 km from home, by a face edge, by a cube corner and on the far side (under 0.01 mm); the hierarchy; neighbours mutual everywhere, across a face edge, 7 at a cube corner; `cover` holds every point within reach; chart <-> sector 5,000 km out; the shader's series against the exact mapping (under 2 mm within 4 km, four places); the bilinear rule; the edge mask (0 on a fading edge, no step); the file (round trip, damage, unknown version or compression refused); the store and its index; a mesa over the corner of four tiles is whole, and with any one of the four not loaded there is still no step anywhere (walked in 5 cm steps along and across every border); the CPU's series, a float copy of the shader's code fed from the very table the shader gets, and the exact mapping agree (5 mm / 2 cm) at the castle, outside the home tile and 5,000 km away; `ground_delta` through the published set, also across a change of chart.
- **In the game** (RTX 4080, the 1280 x 720 test window): a mesa 3.5 km west of home, outside the home tile (two tiles, the shape whole across their border, trees on its flanks, snow on its top where it passes the snow line); a crater with rim 250 m south of the castle, inside the home tile (trees lifted with the rim); the camera stood on a mesa in the home woods by `VIBE_TEST_GROUND` stands on the drawn ground with the trees round it at ground level. A flight past the tiles at 500 m/s logs read (0.9 - 1.9 ms on the worker), slot, joining, and freeing beyond 2.4 km.
- **Frame time**: `regions_update` stayed under 0.5 ms on every frame of that flight, the frames a tile joined included (the 526 KB upload is one copy). Two such flights showed 33 and 4 hitch lines, the same flight with the system off 29: no spike that follows a tile; the differences are other programs on the machine. GPU passes with the tile in view: sum 4.9 ms, `terrain_bake` 1.7 ms while it redraws.
- **The castle**: the same view with a tile loaded 250 m away and with `VIBE_NO_REGIONS=1` differs by 3.07 grey levels of 255 on average; two runs with the system off differ by 2.93. (Both from this build: there was no build from before the change to compare with.)
- **Not checked**: the brush on region tiles and the menu's buttons (written, built, never used by hand - the hook `VIBE_REGION_NEW=1` makes and loads an empty tile); more tiles in reach than slots (the budget rule is code and a log line); a second cube face's window in the game (5,000 km away; the unit tests cover the mapping); a tile at a site; a tile fetched late by a server client; Vulkan validation; the AMD test PC.

## Rock formations: a kit made in Blender, stood by rule, pasted into the ground (2026-11-26)

**What it is.** Large rock pieces with real gaps, as static meshes that carry the landscape's own rock - the reference game's way for arches, overhangs and cliffs (its ground is a height field; what a height field cannot be is a mesh on top, blended into it). Files: `tools/rocks/make_formations.py` (the generator), `assets/rocks/boulders.rockf` + `boulders_bake.bin` + `boulders_photo.bin` (the kit since 2026-12-31, photographed rock made by `tools/rocks/scan_boulders.py`: see "The boulders are photographed rock too"; what follows about the main kit's own making is how it was), `vk_engine/rock_formations.h`, `vk_engine/nature/rock_formations.cpp` (the kit's file, the placement rule, collision boxes - no Vulkan), `vk_engine/nature/rock_formations_gpu.cpp` + `state/rock_formations.h` (levels of detail, drawing, colliders), `shaders/rock_form.glsl` (the material; used by `cube_main_surfaces.glsl` and `ssdm_height.frag`).

- **The kit** (14 pieces, each at 3 levels of detail). Formations: arch (21 x 8 x 12 m, an opening 7 m wide to walk or drive under), cleft wall (split by a crack one can see through), overhang, stack of slabs, leaning pillars (five and a fallen one), boulder pile (holes between the boulders), cliff buttress (22 x 15 x 32 m), low outcrop (5 x 5 x 2.4 m); level 0 is 14 - 44 thousand triangles, level 1 3.5 - 9 thousand, level 2 0.8 - 2 thousand. The cliff-face family: `face_a / face_b / face_c / face_cave` (30 m wide, 45 m high at size 1; buttresses and gullies between upright joints, faint beds with flint lines, scars, a wave notch, a rubble ramp with fallen blocks, the turf's lip; b has a fresh scar, c a ledge and a flake, cave two hollows at its foot), `headland` (matches at its left end, turns the corner at its right), `seastack`; 60 / 12 / 2.5 thousand triangles (stack 30 / 6 / 1.4). **The faces' ends match**: every variant has the same block-out at its ends and its relief goes over, within 4.5 m of an end, into one relief shared by all - pieces of one size at one height, 96 % of a width apart, meet without a step (they are closed solids laid a little into each other, not welded).
- **The generator**: `"C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --python tools/rocks/make_formations.py` (6 minutes; `-- --only a,b`, `--quick`, `--preview DIR` renders each piece). Block-out boxes and chopped lumps -> voxel remesh -> bent by noise -> boolean cuts (the opening, the cleft, hollows) -> voxel remesh at 3 - 6 million triangles -> geology by numpy on the vertices (beds of uneven thickness and hardness, two joint sets, blocks in and out of line and fallen out, weathered tops; then lumps, laminations, hair cracks and pits along the normal) -> edge-collapse to the three levels -> smooth normals split at 42 degrees -> per vertex ambient occlusion (20 rays against the level-0 mesh) and curvature, stored in the vertex uv -> a grid of solid cells (0.5 - 1.4 m) for collision. Deterministic (seeds per piece, no random operators). The vertex occlusion and curvature are the older path: the bake per piece (below, "second round") carries the sculpt's normal, height, occlusion and the tops' weight in one unwrap per piece (conformal since 2026-11-26: minimum-stretch charts folded and the arch lost 13 % of its bake rays to the folds; 0.1 % conformal). The file is the generator's own (`RKF1`: indexed, binary) - the text `.mesh` format has no index and no levels.
- (The cliff kits of the next five points are gone since 2026-12-28: "The cliffs are photographed rock", above. How the walls are placed and streamed still holds.)
- **Cliff walls** (2026-11-27): steep ground (over 55 degrees) round the camera is covered with rock walls, so that it reads as rock and not as stretched terrain. **The kit**: `"C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --python tools/rocks/make_formations.py -- --set cliffs` (10 minutes; `--preview DIR`, `--only`, `--quick` as for the rock kit) -> `assets/cliffs/cliffs.rockf` (28 MB) + `assets/cliffs/cliffs_bake.bin` (26 MB, 512 - doubled to 1024 when merged, so about 100 MB of VRAM): a third kit with its own file so the rock kit (`kit.rockf`, 112 MB bake) and its piece numbers stay as they are. 24 pieces `cliff_<rock>_<l1|l2|m1|m2|s1|s2>`: four kinds of rock by the geology's numbers (`CLIFF_GEO`: `sand` layered sandstone, `gran` blocky granite, `slate` thin beds dipping into the slope, `round` weathered bosses), three sizes (34 x 28 and 40 x 22 m; 16 x 14 and 12 x 18 m; 7 x 6 and 5 x 8 m), each shape with its own ledges (chopped slabs), overhangs (a block hollowed under), a gully, a notch at the foot or a flake; levels 40000/9000/2000, 16000/4000/900, 6000/1600/400 triangles. **Every piece is built round one plane** - a 65-degree slope (leaning back 25 degrees, `CLIFF_TL`): a shallow block behind it (0.16 x its size + 1.4 m, always inside the hill, a sixteenth of the bake's texels) and in front one relief (`cliff_pillow`, up to a tenth of its size + 0.6 m) that goes back into the plane along all four edges (`cliff_window`) - so the ends of every piece are the same and pieces laid over and beside each other, along and up a slope, meet there without a step. Bake, top weight (ground on ledges), material, displacement: as the rock kit. **The engine** (`vk_engine/nature/rock_cliffs.cpp`; loaded by `rockf::load_cliff_kit` after the shore kit, its bake merged after the shore kit's in `rock_bake.cpp`): per 64 m cell, the ground every 2 m; the steep samples in hash order; the first uncovered one gets the largest piece that FITS (aimed widths 31 / 14.5 / 6.4 m, x 0.88 - 1.15), front down the fall line, tilted by up to 15 degrees from 65 to the ground's slope (`Inst::tilt`, also in the physics body: `add_mesh_instance(..., tilt)`), the middle of its plane on the ground; the ground is read at 5 x 5 points of the plane, the piece let down until no edge point stands over 0.3 m out, and it fits if its middle is then neither buried by over half its relief nor standing 0.4 m off the ground, and the block behind its plane (two depths, 3 x 3 points) and its top edge stay in the ground (else a smaller one); the samples under its face are covered. Kind of rock by 384 m region. Off roads / buildings / the castle / the station (`Env::blocked`), the water, fixed formations; at most 48 a cell, 1400 in all. **Streamed**: cells within 420 m of the camera made one a frame (nearest first), given back beyond 560 m; each wall lives in a SLOT (`rockf::cliff_slots()`, piece -1 = empty, a generation per slot); `rockf_poll` keeps `RockfState::all` = fixed formations + slots and draws / traces / collides with them as with the rest (levels of detail, bodies within 70 m, the walker's triangles, the tops picture). Hooks: `VIBE_NO_CLIFF_WALLS=1`, `VIBE_LOG_CLIFFS=1` (per cell: steep samples, walls, ms), `VIBE_CLIFF_SLOPE=<degrees>` (55). Measured (2026-11-27, round the steepest home cliff at (660, 650)): 378 - 425 walls within 420 m, a cell 0.2 - 6 ms on the main thread (one a frame: a hitch of up to 6 ms while the camera moves into new steep ground); mostly medium and small pieces fit there (the large ones need a broad even face). Looked at: from 70 m and from 22 m (sandstone: beds, ledges with ground on them, the bake without seams). Not checked: frame time, collision against a wall, winter / night, the far levels in motion; where the ground bends sharply small walls stand as separate islands on the face.
- **Cliff walls, second pass** (2026-11-27, `rock_cliffs.cpp`): (1) **off the main thread** - a cell is made by `std::async` on a worker, one at a time, nearest first; the main thread only takes its walls into slots (0.003 - 0.006 ms; the worker took 0.2 - 4.6 ms a cell round (618, 594)). The worker gets its own `Env` from `rockf::CliffEnvFor` (`rock_formations_gpu.cpp`): the ground and water callbacks as before, the keep-out (`RockfState::keep_out`) with a COPY of the world's boxes round the cell (`world_.aabbs` changes on the main thread while the vegetation streams). `rockf::cliff_wait()` (from `rockf_destroy`) waits for a cell in flight. (2) **Faces**: the ground is read 16 m round the cell too; steep samples are joined into faces (8-neighbours) and a face of under 16 samples (~64 m2) gets nothing (no lone islands on small steep spots). (3) **Sized to the face**: at each uncovered sample the face is measured up and down its fall line while it stays steep (its drop, the point half way down) and along the contour (its width); the piece is the largest whose height scaled 0.65 - 1.4 spans the drop and whose width the face holds, laid with its middle at the face's middle (a face taller than any piece: at the sample, then a narrower one at 0.85). (4) **Gap pass**: steep samples still bare get small pieces (at the sample, then 1.5 m beside it; 0.9 then 0.7), more lenient. Fit tolerances: the middle may be buried by up to 0.75 x the relief (1.0 in the gap pass) - on a bulging face a flat piece only meets the ground at its middle or its edges, and rock ground showing through a piece's middle reads better than a bare strip beside it; formations keep 0.42 (was 0.55) x their radii apart. At most 100 walls a cell, 2800 in all. `VIBE_LOG_CLIFFS=1` now also logs per cell why pieces did not fit (buried, deep, off, back, top, water, kept out, formation) - on the cone at (660, 650) "buried" is nearly all of it. Looked at once from (618, 110, 594): the lower two thirds of the face covered, the top (beside the ridge's fixed formations) still bare ground. Not checked: frame time with the extra walls, other cliffs, walking among them.
- **Cliff walls, third pass** (2026-11-27, `rock_cliffs.cpp`, one line in `rock_formations_gpu.cpp`): (1) **the fit is measured off the plane, not vertically** - the gap between ground and plane times cos(the plane's slope) (the vertical gap on a 65-degree face is 2.4 x the real one, so wide pieces on a bulging face all failed as "buried"); the piece is let down by that / cos. (2) **The plane under the whole piece**: its fall line and slope from a least-squares plane through the ground at 3 x 3 points of its footprint, not one sample. (3) **No columns**: on a face over 30 m tall a third of the anchors start a size down; a piece on a tall face is scaled 0.9 - 1.4 by hash and shifted along the contour by up to a third of its width (rows straddle the joints below); yaw jitter +-10 degrees; the area a large / medium piece covers shrunk to +-0.36 W, 0.08 - 0.88 H, so neighbours overlap. (Turning a piece about the face's normal was not done: the physics body takes only yaw and tilt - `physics_world` is another session's.) (4) **Gap pass tries a medium piece first** (0.75 / 0.6 / 0.5), then small ones at 1.25 / 0.9. (5) **Cost**: walls draw one part each, so their number is the cost. Cliff walls' levels are no longer held further out (`Inst::reach` 0.5 for them), and a wall is drawn to 40 x its size (`far2`, 7 m wall to ~300 m). At most 140 a cell, 3400 in all. Measured from (618, 110, 594), one run each, the owner's game running on the same GPU (numbers swing): without walls `w_castle` 0.22 ms, frame sum 6.9 ms, 2281 formations / 0.95 M triangles drawn; first full-coverage version 1798 walls (1392 small), 4.5 M triangles, `w_castle` 4.1 ms; final 1533 walls (59 large, 392 medium, 1082 small), 2.44 M triangles, `w_castle` 1.67 ms, sum 7.6 ms. Looked at: `fu5_cliff7.png` - the face covered up to the ridge formations, no columns. Left: the walls are ~1.4 ms in that view; merging a cell's walls into one part needs the per-piece bake (`rock_piece`) handled per vertex - not done.
- **Cliff walls as geology** (2026-11-27, the owner: "horizontal slabs sticking out of the mountain"). (1) **The structure field** (`shaders/rock_structure.glsl rs_field / rs_bed_normal`, CPU twin `rockf::structure_at` in `rock_cliffs.cpp` - keep in step): per region of rock (cells of 600 m whose borders are bent by a 410 m noise; a border is a fault) one bedding - strike, dip (a third 78 - 90 degrees, the rest 22 - 75) - and how massive the rock is. The beds' coordinate is `dot(p, bed normal)`: the breaker pattern is turned so its beds run along the bedding's trace on each wall (`rock_breaker.glsl rk_breaker`, its bump gradient turned with it), and the colour bands of the rock formations (`rock_form.glsl rf_colour`) and of the terrain's own steep rock (`terrain_rm_main_ground.glsl` "A steep face is ROCK") follow it - level, dipping or upright, one grain per massif. (2) **A new cliff kit** (`tools/rocks/make_formations.py --set cliffs`, 6 minutes; 16 pieces, `cliffs.rockf` 22.6 MB + `cliffs_bake.bin` 17.5 MB, bake 512): five kinds by the grain - `vert` (limestone: upright ribs and buttresses of blocky segments, chimneys between, a small roof), `col` (jointed granite: pillars parted by deep upright joints, cross joints, fallen blocks), `dipl` / `dipr` (tilted strata: touching beds whose edges run across the face at 40 degrees down to the left / right, a shadowed groove under each - a stepped bedding surface, not fins), `mass` (massive rounded rock with fracture lines). Sizes 22 - 26 x 26 - 32 m, 11 - 13 x 15 - 18, 6 - 7 x 8 - 10: taller than wide. No level ledges any more. The geology (`geology_coarse` / `geology_fine`: beds, joints, blocks) is worked out turned by each kind's `rake` about the face's normal (`Rk` in `make`) - the "rotation about the face's normal" is baked into the kit, so the physics body (yaw + tilt only) needs nothing new. New helpers: `face_mat`, `lump_m` (`boxy`: a prism of rock, not an egg), `cutter_m`, `f_rib`, `f_columns`, `f_strata`, `f_fracture`. (3) **Placement** (`rock_cliffs.cpp kind_at`): the region's bed normal crossed with the face's normal gives the beds' trace on the face; its angle from the level in the piece's own axes picks the kind: 62 - 90 degrees upright (`col` where the rock is massive, else `vert`), 20 - 62 tilted (`dipr` / `dipl` by its sign; massive: `col`), under 20 (the face runs along the strike) `mass`. Yaw jitter down to +-6 degrees. Scree: below a face over 14 m tall, 30 % of the anchors also drop three of the rock kit's boulders (one `boulder_l*`, two `boulder_m*`, size 0.8 - 1.4) 1.5 - 6.5 m beyond its foot, 7 m across, on ground under ~42 degrees (the kit's `pile` read as stacked level slabs). (4) **No teeth on the crest**: where the cliff kit is loaded, `place_cliffs` (`rock_formations.cpp`) no longer stands its crag band and single pieces (buttress, overhang, cleft, stack, outcrop) on the steep faces - they stood along the ridge as teeth; its piles at the feet too (the walls drop their own scree). (5) Levels: cliff walls `reach` 0.35. Looked at: `fu5_geo1.png` (the cone from (618, 110, 594)): upright grain and jointed pillars up to the summit, tilted strata where the beds cross the face at an angle, no shelves, no teeth.
- **Rounder, bigger rock on the mountains (2026-12-10, agent "world1"; the owner: "the rocks in the sharp ridges of mountains, often where there is snow, are too spiky - bigger and rounder, less spiky, replace all of those")**. What stands there: the CLIFF WALLS (`rock_cliffs.cpp`), and on a tall face (a drop of 24 m or more, `kind_for_face`) the upright kinds - `vert` (ribs and buttresses of chopped blocks with chimneys between), `col` (jointed pillars), and the tilted strata `dipl` / `dipr` with sharp-edged beds - laid side by side up a ridge's flanks, so its skyline was a comb of fins (`world1_r1_s1.png`: the crag south of the airfield). **The tall faces' five kinds are now weathered rock** (`make_formations.py` CLIFF_GEO / CLIFF_SHAPES; the same 19 piece names, size classes and triangle budgets - 40 000 / 9 000 / 2 000, 16 000 / 4 000 / 900, 6 000 / 1 600 / 400 - so nothing that places them changed): `vert` = two to four broad rounded BOSSES up the face (`f_boss`: a lump of few facets half sunk into the plane), `col` = big rounded domes with curved SHEETS over them (`f_sheets`, the skin of weathered granite), `dipl` / `dipr` = four thick tilted beds with rounded broken ends (`f_strata(..., boxy=0.25)`, their length 0.6 of the window so they stay inside the piece), `mass` = swelling bosses; the pillow in front is domes (`pillow="boss"`) for all but the strata; beds and joints a third as deep and twice as far apart, no blocks fallen out. Two ROUNDINGS by Taubin smoothing (`taubin`, no shrinking): `round` on the fused block-out (edges of a metre or two) and `soft` after the beds and joints - both weighted by `cliff_round_w`, nothing within 6 - 7 % of a piece's edges, so they stay in the slope's plane and pieces still meet without a step. **Larger**: 30 - 34 m (was 22 - 26), 15 - 17 x 17 - 20 m (11 - 13 x 15 - 18), 8 - 9 x 9 - 10 m (6 - 7 x 8 - 10): fewer pieces cover a face, at the same triangles a piece. `layer` (banks, road cuts) is as it was. `cliffs.rockf` 21.0 MB (was 25.7: smooth rock welds better), `cliffs_bake.bin` 20.6 MB (unchanged: the same 59 layers). Generator 10 minutes; `--preview` now renders a third view along the face (`_c`: the outline). Judged in Blender's previews (vert, col, strata, mass) and once in the game from the airfield (`world1_r2_s6.png` against `world1_r1_s1.png`).
- **One keep-clear test for every rock placer** (2026-11-27, `rockf::clear_of_roads`, `rock_formations.cpp`/`.h`): the owner found a rock on the coast highway between the station and the airfield. `VIBE_TEST_ROCK_ROADS=1` (checks every formation as it comes - the fixed list once, each cell of cliff walls when made - and logs `[rocks] ON A ROAD: <piece> (why) at ...` and `[rocks] road check: n checked, m on a road`) with the gate off (`VIBE_ROCK_NO_ROAD_GATE=1`) found it: **the cliff walls and their scree** (why 11) on the highway's cut banks at x 1620 - 1635, z 300 - 400 - their keep-out (`RockfState::keep_out`) asked only for the old castle road, not the highway system; the fixed list (2447 formations, the river rocks among them) had none. The test: a grid over the piece's box (through its turn and tilt, 3 m apart, 2 - 3 heights) against every line of the road system by its own width (asphalt + verge + 1 m; the coast highway, side roads, junction mouths, the castle lane), from 0.4 m under the surface to 5 m over it; bridge decks (from 2.5 m under); the airfield's paving. Called last by `try_add`, `add_fixed`, the shore kit's `add`, the cliff walls' `fit` (counted as "kept out") and their scree. Not a unit test: the road system and the rock kit live in the engine library, which the test program does not link - the check is the runtime hook above.
- **Rocks keep off EVERY road, the whole of them** (2026-12-11, `engine/road_clear.h`; the owner, again: "near fuelstation in direction of airport there are rocks on the road"). Same stretch, same system: **the cliff walls** (why 11, `cliff_col_l1` / `cliff_col_m1`) on the coast highway's cut at x 1614 - 1632, z 290 - 390. Why the test above let them stand: it asked each point of the piece's box at THAT POINT's own height against the road's window (0.4 m under the surface .. 5 m over it). A wall piece is let into the ground: its bottom points lay under the window and its next level (2 - 3 levels a box) over it - no point in the window, so the piece "was not on the road" while its body stood across the verge and the asphalt (`VIBE_TEST_ROCK_ROADS` used the same test and said 0). **The fix**: `clear_of_roads` tests a COLUMN of the box at a time - the column's points across the road, the height it SPANS against the window. Run at the station with `VIBE_ROCKS_ON_ROADS=1` (count and log, but leave them standing): 22 pieces in the first 1800 frames' cells round the station (the rest of that run: more at (1345 - 1380, 580) and (1219 - 1241, 490 - 505)), all cliff walls; the fixed list (formations, river and sea rocks) none. **One rule for every placer** (`road_clear::on_road`, `reaches`, `in_height`): any road line by its own width class (verge `kVerge` x k + `kMargin` 1 m + the rock's footprint radius), bridge decks and ramps at their height, the airfield's paving. Asked by `rockf::clear_of_roads` (formations, cliff walls and their scree, sandstone), by the home tile's boulders and limestone pavements (`world_props.cpp add_rock_ex`: every member of a cluster by its whole footprint - the clusters' middles asked only the castle lane's box, and a member stands up to 12 m from its middle) and by the streamed scree (`scatter.cpp scree_place`). A last sweep at the end of `rockf::place` asks every formation again as it finally stands (`place_river_worn` swaps a piece for one up to 2.5 x as wide, untested). **The count, once** at frame 1800: `[rocks] rocks removed from roads: N (...)` by system; the first 24 of each with their places (`[rocks] on a road ...`). `VIBE_ROCKS_ON_ROADS=1`: counted and logged, left standing. **No placement is cached on disk** - every list is made from the road network at start-up or as its cell streams in - so a rebaked `home.roadnet` moves the rocks with it; nothing to invalidate. Test: `tests/test_road_clear.cpp` (`[rocks][roads]`) - the rule's numbers, and every line of the shipped network (roads, ramps, tracks) sampled along and across its verge is "on a road", points far from every road are not.
- **The fixed formations as geology too** (2026-11-27; the pieces themselves are photographed rock since 2026-12-31, the placing is as described). (1) **Pieces** (`make_formations.py`, the main kit, same names and numbers, so nothing that places them changed; `kit.rockf` 37.3 MB (was 36.4), `kit_bake.bin` 111.7 MB - unchanged, the same 80 layers): `stack` was eight flat sawn plates - now a LAYERED OUTCROP: six beds of uneven thickness, each a block with rounded broken edges (`lump_m`, `boxy`), stepping back unevenly and overlapping (one rock, not a pile of plates), joints cut across them, blocks fallen at the foot, its lower beds well into the ground; `outcrop` was four sawn plates - now three or four beds of uneven thickness dipping ~30 degrees with broken rounded up-dip ends, joints, loose blocks; `overhang`'s roof a thick block with broken edges and a joint through it instead of a plank. (2) **Oriented to the structure field** (`rock_formations.cpp try_add`, every formation on land, why 0 - 4): a stack or outcrop is turned so its beds' strike runs along its own x, its front down the dip, and tilted by the dip (`Inst::tilt`, up to 45 degrees; physics and the walker take the tilt) - and sunk by 0.8 x its half-depth x sin(tilt) so the tilt does not lift its back out of the slope; where the region's beds stand over 70 degrees or the rock is massive, a stack becomes `pillars` and an outcrop a large boulder. (3) **Fewer**: with the cliff kit loaded no formation on land stands on ground over 55 degrees (the walls are the rock there). (4) **The vegetation's rocks** (`world_props.cpp`, a different system - the 650 "rock formations" and 1800 boulders of the scatter): the stacked-plate thing at the foot of the cone was one of its SLAB archetypes (`build_slab_rock`, level beds). Clusters and lone rocks no longer use the slab archetypes (they stay for the limestone pavements on level ground), and a cluster on ground over ~55 degrees is not stood - both without changing the random sequence (the trees after the rocks stand where they did). (5) **Snow only on ledges**: `scene_ubo.glsl snow_cover` (every mesh in winter) `smoothstep(0.5, 0.8, n.y)` (was 0.25 - 0.75: snow on facets to 75 degrees) and the rock's snow line in `rock_form.glsl` likewise. Looked at (summer, 1280 x 720): the foot of the cone (`fu5_kfoot2.png`), the castle lane's cut at (1255, 520) (`fu5_klane.png`), a hillside formation at (1325, 570) (`fu5_kout.png`); winter on the cone (`fu5_kwinter.png`): snow on tops and steps, the face dark rock.
- **The scatter's sculpted boulders follow the bedding** (2026-11-27, `world_props.cpp add_rock_ex`, `veg.vert`, `cube.frag` rock branch, `rt.cpp`): their banding is in the sculpt (level beds in the Blender boulders). Each one (not the limestone pavements' slabs) is now turned so its beds dip down the region's dip (`rockf::structure_at`) and TILTED by it, up to 50 degrees: `rot_arch_phase.z` is the tilt for a rock (it was unused, 0) - veg.vert turns the mesh and its normal about its own x after scaling, the ray-tracing instance (`rt.cpp`) the same, `cube.frag` undoes it for the object-space detail and the baked normal; sunk by 0.35 x size x sin(tilt). Where the region's rock is massive the sculpt's banding is mostly taken out of the shading (the baked normal blended 60 % toward the fine-grain normal). Pale worn edges weaker and broken by a noise (worn lines, not ruled white stripes), and their snow by an up-facing surface only (`smoothstep(0.55, 0.85, N.y)`, was 0.35 - 0.75). The colliders stay the round boxes they were. Looked at once: `fu5_kfoot3.png`.
- **Rocks in the sea** (2026-12-01; since 2026-12-31 the six `sea_*` pieces of the boulders' kit, not a kit of their own; the placing is as described): `blender -b --python tools/rocks/make_formations.py -- --set sea` (4 minutes) -> `assets/rocks/sea.rockf` + `sea_bake.bin` (1024), a SEVENTH kit loaded right after the white sandstone (`rock_formations_gpu.cpp`; its bake merged after the sandstone's, `rock_bake.cpp` kk 5). Six pieces, z = 0 the WATER LINE, roots 2.5 m and more under it: `sea_boulder1..3` (3.5 - 6.5 m), `sea_skerry` (a low reef, 13 m), `sea_crag` (6 m over the water), `sea_group` (five stones). Style `sea` (`geology_sea`): rounded block-out, facets and long fractures above the water, a wave notch just over the line, a pitted splash zone (to ~1.6 m), smooth under water, swells and a rock pool on top. Placed once by `rock_formations.cpp place_sea_rocks` along the open shore near home (the sea cliff's shore search): one shore point in five a boulder or a group 3 - 16 m out, one in fourteen a skerry or a crag as far out (to 130 m) as its root still reaches the bed (the piece is enlarged up to 3.6 x for that), a boulder or two beside it; at the sea's level, clear of other formations, roads, bridges, buildings - 23 near the shore and 10 out at sea on 2026-12-01. Look 0 (the dark rock material; moss on the tops comes from it). `VIBE_NO_SEA_ROCKS=1`: none; `VIBE_LOG_SEA_ROCKS=1`: each one's place. Looked at once by day from the shore at (1812, 1792) and (1790, 1700). Not done: no wet / dark band at the water line in the material, no weed; none beyond the home shore (x 900..3700, z -2600..3400); collision and the far levels not checked.
- **Shore kit** (2026-11-26, not placed yet): `"C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --python tools/shore/make_shore_kit.py` (2 minutes; `-- --preview DIR` renders the kit in two rows, `--only a,b`, `--out FILE`) -> `assets/shore/shore.rockf` (3.3 MB) + `assets/shore/shore_bake.bin` (22.7 MB), the same `RKF2` / `RKB1` files as the rock kit (loads with the same loader). 21 pieces: `cobble_s1..5` (8 - 15 cm, 600/200/60 triangles), `cobble_m1..5` (15 - 35 cm, 1500/450/120), `cobble_l1..5` (35 - 70 cm, 3000/900/250) - pillow-shaped flattened ellipsoids, one end fuller, pitted; `drift_log` (3.2 m + root wad, 12000/3500/900), `drift_limb`, `drift_stick1/2` (broken ends) - tubes on a skeleton, grain, drying checks, knots, splinters by each point's nearest bone; `shingle_1/2` (stacked flat stones). It loads `make_formations.py` as a module (its `main()` stripped) and reuses its remesh, decimation, unwrap, Cycles bake and BC5. The bake file has one size: 512 (driftwood baked at 1024 and box-filtered); wood has no ground weight on its tops.
- **The material** (`rock_form.glsl`). The landscape's rock scan (slot 7; colour, normal, height in the normal's alpha - it has a height, none was generated) laid on by world position exactly as `terrain_rm_main_ground.glsl` lays it on a steep face: the same three planes, 0.30 repeats a metre, the tile growing four times per distance band with two bands laid over each other, the same shift per band; within a plane the repeats are broken as the ground's are (`rm_at`: cells of two tiles turned by quarter turns, bent borders, blended) - `rf_plane`. Colour: the cliff's own tone, beds and patches (same formulas), then from the mesh: dark and damp by the baked occlusion, pale worn edges and dirty creases by curvature, dust / lichen / moss on what faces up, the ground's snow line (70 - 90 m, by aspect); winter snow comes from the lighting pass as for every mesh. **Chalk** (normal index -10, set per formation): white to cream, rust and grey streaks, algae from the foot up, turf on the top and on ledges; its beds and joints are worked out in the shader (`rf_chalk_h`: beds 0.55 m, blocks 1.1 m, flint bands) - drawn as lines, as a bent normal and as the displacement's height.
- **The photo-scanned walls and boulders are displaced too** (2027-01-01, the owner: do the rocks close by have real relief on their simple shape? They had not: `ssdm` was 0, their cracks were light and dark only). `rock_formations_gpu.cpp` gives each
  2 to 5 cm by its size; `ssdm_height.frag` makes the height from the photograph (`rock_breaker.glsl rk_scan_tone`: joints and cracks are dark and stay back) and the landscape's scan as grain, full from 1.5 m, gone at 20 m (`part_lod.h kSsdmScanReach`; beyond it they take
  their coarser index lists as before). Their light stays their own: the feed writes the normal twice as long and `ssdm_resolve.frag` then neither turns the shading normal nor averages a steep side (`ssdm_keeps_look`) - done as for masonry, the photographed detail
  came out soft. What shows: outlines and shadow edges break over the bumps instead of running straight along the mesh's triangles, and cracks shift against the faces as one walks by. Cost 0.00 - 0.05 ms of 11. `VIBE_NO_SCAN_RELIEF=1`: without.
- **Displacement**: the pieces go through the screen-space displacement pass as mesh parts (`LevelMesh::ssdm` 7.5 cm, chalk 10 cm). `ssdm_height.frag` takes the height from `rf_material` (what stands above a third of the scan's height; for chalk its blocks) - the same layout as the colour.
- **The blend into the ground** (`cube_main_surfaces.glsl`, the rock-formation branch): the reference game's paste by height. Within a zone above the ground the ground's weight falls from 1 to 0; of rock and ground the one whose weight x height is higher shows (`rf_height_blend` = `rm_height_blend`, band 0.15). The zone is 22 cm close by (the game's 10 cm plus what the ground's height can be off by) growing to 3 m from 500 m on. The ground's height: the home tile's height map; beyond the tile the ground baked round the camera for the world's grass (slot 22), else the piece's own ground line. The ground's material: on steep ground the same rock, elsewhere the soil scan the terrain lays there (slot 9, 0.45 repeats a metre) in an earth tone, greener where the grass mask has grass. Above the zone a stain of earth and the contact's shade. **The baked ground texture (bindings 46 - 48) is not used**: it is addressed by distance levels whose state reaches only the terrain pass, and it is empty on steep faces - where these pieces stand.
- **Placement** (`rock_formations.cpp`, once, from the ground and the roads; hashes of place, the same on every PC): along every narrow road a station every 5 m per side - a *cut* (ground 1.4 m over the road 5 m beyond the verge and 3 m at 12 m) is dressed with a small buttress, cleft wall, overhang, stack or outcrop, front 1.6 m beyond the verge; the *foot of a bank* gets a pile, outcrop or stack (it may stand in the river's edge); elsewhere now and then an outcrop or pile; two *gates* beside the road (arch, its passage along the road; pillars). *Cliffs*: the home tile's slope summed over 96 m cells, the three steepest cells 240 m apart (not the castle's rock): a *crag band* of three face pieces along the contour at the steepest point, buttresses at the foot sunk to over half their depth, overhangs / cleft walls / stacks / outcrops on the slope, piles at its foot. *The sea cliff*: the open shore between x 900 .. 3700 and z -2600 .. 3400 is searched for the stretch where the land stands highest 30 m in from the waterline; the waterline is followed from there, a piece at a time (at most 18), white faces with their feet in the water, a headland at one end, two stacks 45 - 75 m out. Everything keeps off roads (1.3 m beyond a verge; a cliff run 30 m), bridges, the car park, the station, the launch site, buildings, the castle, water. Single pieces are let into the ground under their lowest point; the pieces of a run share one height.
- **Streaming** (`rockf_poll`, once a frame): each formation gets a level by distance - 0 within 55 m, 1 within 170 m, 2 within 900 m (x up to 3 for tall pieces), then level 2 kept as the far form out to 130 x the piece's size, never past the trees' range less 150 m (3.65 km; `VIBE_ROCK_FAR=<m>` caps it), with hysteresis; formations beyond 1.2 km are drawn but not ray-traced (no shadow or bounce from them); a piece's level goes onto the GPU (mesh + BLAS) when first wanted, one a frame, and is given back after 900 frames unused. What is drawn is a list of mesh parts sharing the kit's buffers with the formation's transform (`mesh_parts_now`): the static mesh path draws, shadows and ray-traces them. Collision is the rock's own surface (2026-11-26; the solid-cell boxes before it made a staircase of every slope and walls in every gap): the triangles of level 1 (`rockf::collision_triangles`, `kCollisionLevel`). The physics world builds one `MeshShape` per piece on a worker thread (`PhysicsWorld::mesh_pieces_build_async`) and stands a static body per formation within 70 m of the player (`add_mesh_instance`, scaled and turned; friction 0.8) - the car's body and wheels, crates and debris touch the rock itself. The walker gets the world-space triangles of the formations within 14 m (`rockf::collision_mesh`, a 2 m grid; `rockf_walk_meshes`) and is resolved against them after the terrain clamp in `game_loop.cpp` (`game/tri_collision.h`: a capsule pushed out of the triangles; a face with normal.y >= 0.55 is ground and lifts straight up, a steeper one is a wall slid down, an overhang a ceiling; a sticky floor snap of 0.45 m going down; unit tests `tests/test_tri_collision.cpp`). Home's chart only.
- **Hooks**: `VIBE_LOG_ROCKS=1` (every formation with place and size, the shore's steepness, what is drawn), `VIBE_TEST_ROCKS=x,z` (the kit in a row along the hillside from there), `VIBE_TEST_ROCK_DROP=1` (the player dropped onto the nearest formation once: the per-second position log shows where they come to rest), `VIBE_NO_ROCK_FORMATIONS=1`, `VIBE_NO_LANE_FORMATIONS=1`, `VIBE_NO_CLIFF_FORMATIONS=1`, `VIBE_NO_CRAG_BANDS=1`, `VIBE_NO_SEA_CLIFF=1`.
- **White sandstone** (2026-12-01, the owner: "large areas of white sandstone formations ... really high-res ... near the river"; `vk_engine/rock_sandstone.h`, `vk_engine/nature/rock_sandstone.cpp`, `shaders/sandstone_region.glsl`, `rock_form.glsl rf_sand_colour`). **The kit** (a SIXTH, loaded only right after the water-worn kit; its bake merged after the worn kit's in `rock_bake.cpp`): `"C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --python tools/rocks/make_formations.py -- --set sand` -> `assets/rocks/sand.rockf` + `sand_bake.bin` (bake 1024, not doubled). Ten pieces, style `sand` (`blockout_sand_*`, `geology_sand` / `_fine`, `sand_field`, `worley`): slickrock dome, low slickrock spread, the wave ridge (wind scoops), fins, an arch (9 m window), three hoodoos, a tall hoodoo, a honeycombed (tafoni) block, a butte (tiers, hard cap, alcoves), a mesa (46 x 32 m). Made as the others (block-out -> fused -> cuts -> ROUNDED (`worn_round`) -> voxel remesh at 2.5 - 6 million triangles -> geology -> remesh -> fine relief -> edge-collapse levels -> bake), the geology: sets 0.9 - 2.4 m with wavy bounding surfaces and a hardness each (soft ones eaten back: the butte's steps), TROUGH CROSS-BEDDING inside each set (laminae 12 - 18 cm dipping 17 - 29 degrees, curved into festoons, truncated by the next trough) etched into ribs and grooves on faces and tops, wind scoops, tafoni (Worley cells, F2 - F1 the walls) in patches on lower faces, potholes on tops. Levels 36 - 60 thousand / 8 - 14 thousand / 1.8 - 3 thousand triangles; the engine's own index-list levels (`engine/mesh_lod.h`) go on below those. **Baked albedo**: the bake's third layer's second channel (the tops' weight in the other kits) is the colour KEY from the sculpt's own strata at each texel (`sand_tone`): 0 - 0.55 the beds (cream-white, warm cream, pale pink, ochre - per set, per lamina, iron bands; tops bleached), 0.6 - 1 desert varnish (dark streaks from the rims down steep faces); `rf_sand_colour` (normal index -11, `Inst::look` 2) turns it into colour, the scan adds a third of its grain; no tops' ground weight and no grass on them (`rockf_tops_poll`); `ssdm_height.frag` and `lsd_capture.frag` know -11. **Where** (`sand_ground`, CPU in rock_sandstone.cpp, GLSL twin `sandstone_region.glsl` - keep in step): a lobe round (830, 240), ~230 m radius with a bent edge (the stream's lower valley and the slopes north of the river), and stretches of the river's banks 16 - 70 m from its course line (a slow noise along it; not by the castle's lake, s < 450 m, nor by the mouth, s > 2050 m), broken by a 28 m noise. There the ground turns sandy cream (`getMaterial`, after the grass tint: sand on flat ground in the hollows first, pale rock tone on steep ground), the grass mask is thinned to 15 % (`terrain_textures.cpp`), and no trees, bushes or scattered rocks stand where it is over 0.5 (`world_props.cpp excluded`). `VIBE_NO_SANDSTONE_GROUND=1` keeps the grass and trees (the ground's colour stays). **The rule** (rock_sandstone.cpp, per 96 m cell, hashes of place only - a cell's answer never depends on its neighbours): candidates on a 12 m grid, active with chance 0.45 w^2; piece by hash (core w > 0.7: mesa 10 %, butte 12.5 %; else dome / spread / wave / fins / arch / hoodoos / tall hoodoo / tafoni), size 0.75 - 1.25 (mesa, butte 0.7 - 1.05), any yaw; not where `Env::blocked` (roads' corridors, buildings, castle, station, airfield, launch site), not within 5 m of the river's waterline (`world_river_channel`) or 4 m of the stream, no footprint point in the water, slope under ~37 degrees and the footprint's relief under 0.6 x its height + 3 m, not through a fixed formation; overlapping candidates: the higher priority stands (hash, + 1 big, + 0.5 medium); last `clear_of_roads`. Stood on the lowest ground under the footprint, upright, why 12. **Streamed** like the cliff walls: cells within 1.4 km made on a worker, nearest first (cells with no sandstone passed on the main thread), freed beyond 1.65 km; the formations live in a FIXED block of 1500 slots between the fixed list and the cliff walls' slots in `RockfState::all` (the cliff slots grow; the sandstone's index never moves). Drawn / traced / collided / LODs as every formation. Hooks: `VIBE_NO_SANDSTONE=1`, `VIBE_LOG_SANDSTONE=1` (per cell: candidates, formations, why not, ms, each formation's place). Not done: the far forest colour (`wm_forest`) is not thinned there. **Third pass** (2026-12-01): the palette is `sandstone_region.glsl sand_key_colour` (shared; warmer - the second pass's cream had blue / red 0.80 and read neutral grey on shaded faces under the sky's fill; mean `kSandMeanColour` (0.80, 0.66, 0.50), also in `rt.cpp` and `lsd_capture.frag`); `sand_strata_key(p, n, px)` makes the key from LEVEL strata in the world (beds ~1.35 m, laminae, iron bands, varnish streaks on steep faces; fine lines fade by the pixel's size) for sandstone surfaces with no baked key: the terrain's steep faces (`terrain_rm_main_ground.glsl`, after "A steep face is ROCK": `rm_cliff_alb` -> the palette x 0.66 by `sand_ground`, no moss streaks - `rm_cliff_sand`) and the cliff walls + scree there (`rock_cliffs.cpp in_sandstone`: sand_ground > 0.45 -> the layered kind `kLayer` and `look 3` -> normal index -12, `cube_main_surfaces.glsl rf_sand_lvl`; their bake's weight stays the tops' weight; no grass on their tops). Bounce light: a ground hit (no material) in the country takes a warm sand colour instead of the green / stone guess (`deferred_lighting.frag`, `sand_ground` at the hit). NO SNOW in the country: the formations stand 90 - 130 m up, over the snow line (70 - 90 m), and the snow's grey-blue on every top and ledge (`rf_sand_colour` and the RK_ACCUM block) was the main cause of their "pale grey-cream" look from 100 m on; now none on -11 / -12, other rock there and the ground's `getMaterial` snow x (1 - sand_ground). **Fourth pass** (2026-12-01, the owner: "not by the river, one area further up; no pillars, only big boulders; no grass on the sand"): `sand_ground` (both copies) is now ONE lobe on the high plateau west of the castle, round (-460, 420), radius 200 m +- 60 m (150 m noise), faded over 60 m, 0 outside x -780..-140, z 100..740 - the river's bank stretches and the old lobe by the stream's valley are gone (plain ground again; the river's course arrays left `sandstone_region.glsl`). The kit (`--set sand`) is now dome, low spread, butte, tafoni block and four NEW BOULDERS (`sand_boulder_round` 9 x 7 x 5.5 m with a wind-scooped foot, `sand_boulder_block` 11 x 7 x 6.5 m squared beds with a tier, `sand_boulder_split` 10 x 8 m cracked along a joint, `sand_boulder_pile` three blocks of 4 - 7 m); the hoodoos, tall hoodoo, fins, arch, wave and mesa stay in the script (`SAND_ALL`) but out of the kit; the butte one in twelve in the core. NO GRASS anywhere the sand tints the ground (sw > 0): the grass mask zeroed from sw 0.04 (`terrain_textures.cpp`), `tuft_place.comp` drops tufts / turf / flowering meadow where sand_ground > 0 (the debris stays), `ScatterParams::blocked` (flowers, ferns, ground cover, its boulders) and `world_props.cpp` (trees, bushes) where sand_ground > 0. Slopes there (between the flats and the cliff path) take the layered cream sandstone (`getMaterial`: `sand_key_colour(sand_strata_key(...))` x 0.66 at full weight from sw 0.35 - they were a dull brown mixed by sw, the grey rock showing through), and the cliff path's `rm_cliff_sand` is smoothstep(0, 0.35, sw). SNOW round it: `sandstone_region.glsl sand_snow_keep` - thins out over ~150 m outside the country's edge (bent +-35 m by a 45 m noise) in patches (9 m / 3 m noise against the band's weight), none inside; used by `getMaterial`'s snow and the rock formations' lying snow (`cube_main_surfaces.glsl`). On the sandstone ground (sw over 0.35) the scan gives only its LUMINANCE at 40 % (`terrain_rm_main_ground.glsl rm_det_tint`, and the cliff path's `aK`) - never its grey / green colour; and the raymarched ground's sky fill (`terrain_rm_main_gi.glsl rm_fill`) takes the warm sand's colour, at the sky's brightness, by the share of the hemisphere the ground fills (0.5 x (1 - n.y)).
- **Measured** (1280 x 720 test window, other programs on the GPU): 110 formations placed (40 cuts, 10 feet of banks, 9 roadside, 2 gates, 26 on cliffs, 3 in bands, 20 of the sea cliff). On the lane near the car park 69 formations and 291,600 triangles were in the draw list; `w_castle` 0.09 ms and `w_ssdm` 0.10 ms appeared and `deferred_lighting` went from 0.22 to 0.36 ms; the frame's sum 5.28 against 5.03 - 5.45 without (within the noise). The shore: 182 points, the land 30 m in stands 12 m over the sea on average, 24 m on the steepest stretch (round 1658, -1844) - the sea cliff there is 24 m high and 280 m long.
- **The reference's rock material, second round (2026-11-26, evening)** - how the reference game does it is in the survey (a rock = an instanced mesh with its own bake; a tiling detail on top; a region-wide "breaker" pattern and a colour strip by altitude on steep faces; the ground's own material on everything that faces up; loose rocks placed by rule). Built here, each with a switch:
  - *A bake per piece* (`make_formations.py bake_piece`, `vk_engine/nature/rock_bake.cpp` + `state/rock_bake.h`, `shaders/rock_breaker.glsl rk_bake`; `VIBE_NO_ROCK_BAKE=1`). Level 0 is unwrapped - charts by the SMOOTHED face normal's nearest of six axes (a projection by the face's own normal cut a rock into thousands of crumbs), small patches given to their surroundings, each chart flattened with least stretch, packed at one scale; levels 1 and 2 are decimated from level 0 and keep the unwrap - and the dense mesh (3 - 6 million triangles) is baked onto it with Cycles on the CPU (measured: 12 - 22 s a piece for five passes at 1024; the whole kit in 10 minutes, one command, the same file every time): the normal in the piece's own axes, the height over the level-0 surface, ambient occlusion; from those in numpy the ground's weight on tops. Stored block-compressed (two channels a layer, encoded in the script; five mips) in `assets/rocks/kit_bake.bin`: three layers a piece + two of the breaker pattern = 44 layers of 1024 x 1024, 61.5 MB (the kit itself, `kit.rockf`, 30.7 MB; the vertex's uv is now the unwrap - occlusion and the tops' weight come from the bake, curvature from its height). A texture a piece (scene binding 76; the breaker pattern at 63; loaded by distance since 2027-01-01, loading-and-streaming.md "The rocks' pictures"); a draw says which piece in `pc.color.a` (2 + piece; `CastleMeshGpu::rock_piece`). In the shader the bake is the FORM (it replaces the vertex normal as the base) and the tiling scan the detail on top, its strength x the piece's size (`clamp(1.4 size, 0.3, 1)`); the baked normal fades out where a texel is under 1/5 - 1/14 pixel (the charts run into each other in the small mips). The displacement pass still takes its height from the scan alone.
  - *Tops wear the real ground* (the rock branch of `cube_main_surfaces.glsl`, `ground_paste.glsl gp_top_material`; `VIBE_NO_ROCK_TOPS=1`): `B = saturate(N.y^2 x saturate((0.3 - 1 + N.y) / 0.3) + W)`, N the normal-mapped normal, W the bake's weight (broad up-facing parts open to the sky; only on a piece upright within 10 degrees). The ground's material = the baked ground texture at the pixel's xz (colour, height, normal), else the soil scan in an earth tone; blended BY HEIGHT with band 0.15 on colour, normal, height and (through the paste's share) roughness. **Blades on tops**: `rockf_tops_poll` (rock_formations_gpu.cpp) rasterises level 1 of the formations within a 96 m window (0.25 m texels, moved on by 16 m) into a height + flag picture (`tuft_place.comp` binding 10): where the top faces up (N.y >= 0.82) the blade stands on it, on bare rock none grows; `VIBE_NO_ROCK_TOP_GRASS=1`.
  - *Breaker pattern and colour strip by altitude, shared with the terrain's cliffs* (`rock_breaker.glsl rk_breaker` / `rk_gradient`, called from the rock branch and from `terrain_rm_main_ground.glsl` "A steep face is ROCK"; `VIBE_NO_ROCK_BREAKER=1`): one generated 1024 x 1024 pattern, 24 m a tile (`make_formations.py breaker_pattern`: beds of uneven thickness and hardness, offset at three faults, joints that do not line up, streaks and blotches; channels strata tone, stain tone, relief, cracks), laid on by world position in the wall's plane; colour by `0.75 x (1 - N.y)`, the bump `saturate((0.2 k d2 + T k) x 4)^4`, its slope into the normal from 2 m, full from 7 m; the strip `t = y - 0.035 (x + z) + 6 (noise - 0.5)`, bands 7 m and 2.3 m, a darker foot at the water and a paler top, overlay-blended. The terrain's "global tint" here is the tone noise both already share (`rf_colour` and the cliff use one formula).
  - *Accumulation and near gloss* (`VIBE_NO_ROCK_ACCUM=1`): snow LYING on up faces above the snow line - there or not, the edge broken by the detail normal (`ceil(saturate(rate - 1 + N.y - d^2 (1 - h)))`) - on formations and scattered stones, dust the same way on scree; the scan's grain in the roughness within 13 m.
  - *Scree and boulder fields*: since 2026-12-28 the stone carpet's blocks ("One system for every loose stone", below).
  - *Looked at (2026-11-26, 1280 x 720 test window, summer forced in the test's settings)*: a cut's stack and buttress on the castle lane from the road and from above - the bake and the scan shade it without seams or garbage, the stack's top carries the ground's olive soil with rock through it. 2280 scree stones are placed (253 below cliffs). **Not seen**: the breaker on a cliff face and the scree in a picture (the two views taken missed their subject), the kit side by side, winter's lying snow, levels 1 and 2 with the decimated unwrap close up. `w_castle` (all mesh parts, the formations among them) 0.09 ms at the lane.
  - *Not built: impostors for far rocks.* The tree impostor path is bound to the vegetation system on every side (its instance buffer and quotas, `veg.vert`'s card, `veg_cull.comp`'s pick by pixel size, the pre-pass depth, the leaf shading in `cube.frag`); a formation would have to become a vegetation archetype with streamed instances. Level 2 (0.8 - 2.5 thousand triangles) stands in out to 3.65 km (see Streaming); the far plane is 30 km, so from the air nothing stands in for formations beyond that.
- **Limits / not done**: the terrain is not carved - the coast and the inland "cliffs" are slopes of about 40 degrees, so a sea cliff has lower ground behind its top and a full-size buttress stands out of the slope as a tower (the regions work can carve the ground later; the pieces and the rule are ready for it). Trees and bushes are not cleared where a formation stands (they grow through the faces). The terrain does not know the meshes: no occlusion or blend on the ground's side. Bolts and bullets do not hit them (they are not in the projectiles' ray test). No formations beyond home's chart or the home valley's roads. The face pieces' ends match in shape, not vertex for vertex. Not checked: walking under the arch, driving against a piece, night, winter, the levels changing in motion, the contact blend close up on level ground (seen only on a steep bank), chalk in direct sun (the look was taken with the face in shade).

## The ground and the objects on it: paste, far colour, decals, debris (2026-11-26)

Four techniques of the reference game's ground (read from its compiled terrain-blend, scene-capture, deferred-decal and automatic-placement shaders; notes outside the repo in `dev/cd-shaders/ground`, `roads`). One block on the GPU for the first three: `vk_engine/terrain/ground_fx.cpp`, state `vk_engine/state/ground_fx.h` (`GroundFxGpuHead`), `shaders/ground_fx.glsl` (keep the two layouts the same) - scene set binding 60 (the block) and 61 (the capture), deferred lighting set binding 30. `ground_fx_frame` runs once a frame after the baked ground texture (`frame.cpp`, GPU mark `ground_fx`). `VIBE_LOG_GROUND_FX=1` logs the capture's draws and the placed decals.
- **Paste into the ground** (`shaders/ground_paste.glsl`, called in `cube.frag` after `cube_main_surfaces.glsl`; setting `ground_paste`, `VIBE_NO_GROUND_PASTE=1`). (2026-12-29: a BUILT wall reads the ground in front of it, 0.8 and 1.6 m out: where that lies over 22 cm lower, it counts. One that holds up a bank has the high side's ground right under its face - the map has a height a metre -: its lowest half metre counted as buried and was painted with the grass, black in the shade, on every retaining wall.) The reference's paste pass: within a zone above the ground (`gfx.paste.w` = 0.22 m near, + 2.9 m over 500 - 1000 m: `1 - h / (zone + 2.9 saturate((dist - 500) 0.002))`) the ground's weight falls from 1 to 0, and of mesh and ground the one whose weight x height stands higher shows (band 0.15: `gp_height_blend`, the same as `rm_height_blend` / `rf_height_blend`) - soil in the joints and clefts, the stones standing clear; above the zone an earth stain (to ~0.75 m) and a damp band (to ~0.4 m) creep up the foot, ragged; at the foot the contact's shade. The ground's height: the home tile's height map, beyond it the near-field bake (`u_normal[22]`), else the caller's own ground line (a rock piece's). The ground's material: the **baked ground texture** where it is readable at that distance (`gp_bake`: the same three pictures and the same level choice as `rm_bake_fetch`; `gfx.paste.y/z` = t0 and the first level, 0 when not whole), else the soil scan (slot 9) / grass-mask green / a rock tone on steep ground. The rock formations' own block moved into it (they set `g_gp_h`, `g_gp_self_rock`, `g_gp_rock_above` and are pasted even with the switch off); the vegetation's trunks and boulders use it for their soil (their moss stays). **Left clean** (by material flags, no per-mesh table): the ground itself, leaves and far tree cards, people (normal index -8), army paint (-7), any draw with `tex_params.w = -1` (the cars - `castle_mesh.cpp`, the parts in `jeep_draw_` - and the weapon in the hand, `props.cpp draw_viewmodel`), glass (not drawn by `cube.frag`). Of a building (anything not rock): only faces that are not up-facing (`N.y < 0.7`: floors, steps, forecourts stay clean), and nothing indoors (one ray straight up, 4 m, mask 0x02, only for pixels within reach of the ground; a roof counts as a room only if a second ray straight out from the face also meets a wall within 8 m - so a bridge abutment under its deck, which looks out over open ground, is still pasted). The ground's share also sets the roughness (0.92).
- **Far ground carries the colour of placed objects** ("large scale detail"; `gfx_lsd_capture`, `shaders/lsd_capture.vert/.frag`, `shaders/ground_lsd.glsl` applied in `terrain_rm_main_light.glsl` part 2; setting `ground_lsd`, `VIBE_NO_GROUND_LSD=1`, `VIBE_TEST_LSD=1` paints what the capture covers magenta at every distance). The parts in `mesh_parts_now()` (castle, sites, highway furniture, rock formations - not the cars, glass or what glows) drawn straight down with an orthographic matrix into 1024 x 1024 texels of 4 m round the camera (RGBA8: sqrt of the material's mean colour - its texture's last mip x its tint, the rock's mean tone -, coverage; D32, the highest surface wins). Addressed by world position (repeating sampler: a texel's place is its world index modulo 1024, as the baked ground texture's), the window moves in steps of 32 texels: only the strips that come in are drawn (split at the picture's wrap), the whole window when the set of parts changes (a site or a highway chunk or formations stream in or out, a re-centre - at most once a second) or the camera jumps. Applied **per pixel beyond the bake** (the bake ends at 64 x t0, ~200 m; nothing is put into the bake): the ground's albedo takes it from 350 m (nothing nearer - the meshes are drawn there) to all of it by 900 m, faded at the window's edge. Tree crowns are NOT in it: the ground's own canopy colour beyond 1.2 km (`rm_forest` / the vegetation map) covers the woods.
  - *What lies in the mountain is not in it* (2026-12-31): the picture is drawn from above and the highest thing wins, whatever ground is over it - a road tunnel's tube, 300 m down, lay as a white ribbon over the
    mountain (the owner: "right before tunnel shot you see vertical strip in mountain"). A part with a tunnel's material is `buried` (`sector_roads::tunnel_material`, `LevelMesh::buried`) and left out.
  - *A rock's colour in that picture* (2026-12-28): the sea cliffs take theirs from `scl_colour`, the function that draws them; the ordinary rock's mean is a number in `lsd_capture.frag` that goes with `rock_form.glsl` `rf_colour`. Both had stayed behind when the rock became black basalt: the ground between the cliff walls was painted white chalk from 500 m on, along the whole coast. The cliff walls themselves are no longer in it (`rockf::cliff_wall_piece`): the ground they lie on is as steep as they are and carries their rock's colour and detail itself; their one mean tone made flat grey plates of the crags from the air. **A rock recoloured? Look at it from 800 m too.** To find such a fault: `VIBE_NO_GROUND_LSD=1`; and `VIBE_TEST_LSD=1` shows what the picture covers.
- **The authored decals** (`gfx_decals_frame`; setting `ground_decals`, `VIBE_NO_GROUND_DECALS=1`): a set by rule round the camera, made again per 64 m cell, within 220 m, and handed to the GPU's store below. Moss and damp along the foot of every castle wall brush (masonry slots 1 / 4) where it meets the ground, leaf litter on the ground at the foot, cracks now and then on the keep's walls; moss and damp round both ends of the stone bridge (omni boxes); dirt and oil on the station's forecourt (`kStationRect`) and the castle car park, mud at the car park's entrance (the nearest the land has to a field gateway). The looks are made in the shader (`decal_looks.glsl`, no textures): moss (on a wall: a closed band at the foot - there the height-aware blend covers the stones too - and patches climbing the joints above), damp (a dark zone over the band, streaks running up out of it, soaking the stones as well), dirt, oil, leaf litter, cracks, mud, scorch, bullet hole. The reference's **height-aware blend** `a *= 1 - saturate(30 h'^2 (1 - ratio))`, h' = the surface height above 0.4 (the ground's material height from G-buffer 1 blue, a mesh's from its colour's brightness), lets stones poke through. (Their first route, a list culled and binned on the CPU and applied inside the lighting shader, went on 2026-12-28: it ran only behind a test switch and was a fifth of that shader.)
- **GPU decals** (2026-12-01; `vk_engine/render/gpu_decals.cpp`, state `vk_engine/state/gpu_decals.h`, shaders `gpu_decal.glsl` (layouts - keep `GpuDecalRec` the same), `gpu_decal_cull.comp`, `gpu_decal_bin.comp`, `gpu_decal_apply.comp`, `gpu_decal_write.vert/.frag`, looks `decal_looks.glsl`; frame.cpp "Pass 1c", GPU mark `gpu_decals`). After the reference game's deferred decals (its visibility/compaction, tile list and tiled compute shaders; notes outside the repo in `dev/cd-shaders/decals`). **One store** of 8192 box decals (80 bytes: centre + birth, three half axes - `ay` the projection axis - with life / fade-in / fade-out, look, channel flags - colour, normal, roughness, wetness, any face, on vehicles, on people -, seed, tint, strength, height ratio); slots 0..1023 the authored ground set (ground_fx.cpp's moss, damp, litter, dirt, oil, mud: sent when its 64 m cell changes), 1024..8191 a **ring** of marks (the oldest written over; the ring's oldest 256 fade first). The GPU ages them; the CPU writes a record only when one is made (per frame-in-flight copy: only the changed slots). **Each frame**, after the world pass (final depth, SSDM included) and before the deferred lighting: cull (one thread a slot: alive, within 260 m, >= 0.75 px, box vs the four side planes; subgroup-ballot compaction to <= 1024 visible with their 16 x 16-pixel tile rectangles) -> bin (indirect, a group per visible decal: a bit per decal per tile, 32 words; a tile's first bit lists it) -> apply (indirect, 16 x 16 a listed tile: depth -> world position, G-buffer read once, the tile's decals in order with the height-aware blend, the result kept per tile) -> write (indirect draw, a quad per listed tile into scene colour + G-buffer; changed pixels only). What takes a decal: material 1 / 3 / 6 (not the mesh terrain's roughness: its blue is the relief's light); the raymarched ground 8 gets its LIT colour tinted (not water); skin / hair only with the people flag; metal (car bodies) only with the vehicles flag; leaves, self-lit, water never. **Marks on it**: the gun's scorch + hole on the still world (`combat.cpp spawn_impact_decal`; the FX pass keeps the first second's glow and marks on moving bodies), **dried blood** (`npc_hits.cpp`: three seconds before a stain of >= 12 mm or a pool goes, a decal of its final size fades in for 10 min; a run down a wall as a streak - the blood's own drawing is unchanged), **tyre marks** (`jeep.cpp jeep_marks` -> `gpu_decal_tyre`: skids, spins and locked brakes lay overlapping pieces every >= 0.35 m - rubber on hard ground for 4 min, a fainter rut off it for 2 min; the old ribbon strips are not drawn while the store is on), **crater earth** (`craters.cpp make_crater`, 20 min). Chart shifts move the store (`globe_shift_history`). Not done: footprints (still the ground shader's list), a chart change that is not a tile shift (decals stay in the old coordinates), a stencil-like mask for clothes and car parts that are not metal. Hooks: `VIBE_NO_GPU_DECALS=1` (no store: only the gun's marks, by the FX pass), `VIBE_LOG_DECALS=1` (every 2 s: slots, made, tested, visible, tiles), `VIBE_TEST_DECALS=1` (at frame 30 a row of scorch + hole, dried blood, a two-tyre skid, crater earth and a wet patch 3.5 - 11 m ahead of the player).
- **Small debris placed on the GPU** (species 19..26 = kinds 0..7: twig, leaf, pebbles, needles, cone, litter, gravel, stones - meshes `src/engine/scatter_debris_meshes.inl`; placement: the fourth kind in `plant_gpu.cpp cull_plants` (`lawn` 3), mode `P_CAP.w == 3` of `shaders/tuft_place.comp`; setting `ground_debris`, `VIBE_NO_GROUND_DEBRIS=1`). The grass's machinery: R2 candidates in fixed cells round the camera to 55 m, frustum and depth-pyramid culling, three levels of detail, the same lists and indirect draws, records with a negative size (no fade of their own; the last 40 % of the range shrinks away). One die per candidate picks the kind by rule: litter inside the litter zones - rectangles on the paving itself, the station's forecourt stopping short of the highway's verge and the castle car park (`P_FIELD 0, 1`; `P_FIELD 2` the surface: the car park's slab top from `drive_pads_`, so the litter lies on the slab, not under it); gravel at the edge of what the rules picture clears (roads, paving, buildings); stones at the foot of steep ground (a slope over 0.7 three to six metres uphill); under trees (the home tile's vegetation cover, now plant set binding 9; its G channel is now the conifers' own crowns - `bake_veg_shade_pixels`, the readers of the cover read R) needles (a low heap of 90 needles, 0.7 m across), cones and twigs under conifers, twigs and - by the autumn weight (`P_FADE2.w` = `season_w_[2]`) - leaves under broadleaf trees; a few pebbles and blown autumn leaves in the open. Nothing on cleared ground but litter, nothing in water, none under full snow (5 cm pieces: the grass's snow rule), nothing steeper than 42 degrees. `scatter.vert` lays each piece on the home tile's ground normal (upright beyond it), 12 mm over the ground's close relief, no sway; `scatter.frag` colours it from the record (material 1, solid foliage flag: no leaf transmission, roughness 0.8). Small contact shadows: in the near (16 m) clutter shadow map only (`tuft_shadow.vert` debris path, `clutter_shadow.cpp`); not in the TLAS. `VIBE_TEST_DEBRIS=1` draws every piece magenta (where it lies). The road-edge gravel also works beyond the home tile (the edge of what the near-field bake cuts out, 1.5 m).
- **Checked** (one look each, 1280 x 720 test window): the castle's curtain wall from 10 m - the paste is subtle there (grass covers the contact line), moss patches at the foot after the decal fix; the stone bridge's pier stands in the river (the paste leaves water contact alone); the far capture with `VIBE_TEST_LSD=1` from 350 m up (magenta exactly on the lane's rock formations and round the launch pad: the capture's axes are right); the station's forecourt (litter on the paving, some reaching the highway's verge; an oil stain was a mirror of the sun at gloss 0.28 - now 0.5) and the castle car park (oil and dirt on its slab). GPU: `ground_fx` 0.06 - 0.13 ms a frame (mostly the barrier's wait), the terrain pass unchanged within noise with the capture on (2.25 / 2.25 ms at the high view). **Not checked**: the forest floor under conifers (both tries landed in a dark thicket and on a lake), the debris at road edges outside the station, winter and autumn, the decals' cost alone, a full window redraw's cost, the far capture while moving, the paste on the chapel / sites / office, the indoor ray's misses (a bridge abutment under its deck may count as indoors). The car park's litter lies under its slab (the debris stands on the terrain's height).
- **Second round (same day)**: the debris was only ever placed near the litter zones - the fields gate of `tuft_place.comp` (`P_CAP.w > 1.5`) took the debris' litter rectangles for flower fields; now fields only (`< 2.5`). Seen after the fix: needle mats and twigs under an open conifer stand (VIBE_LOG_GROUND_FX=1 logs such stands: 20 m cells with 3 - 6 conifers, e.g. (-31, -885)); litter on the car park's slab and on the forecourt, none on the highway; a closed moss band at the castle wall's foot with patches above; no oil mirror; the far capture while flying 2 m a frame (`VIBE_TEST_FLIGHT=350,350,200,0,2` - a fifth number, metres a frame forward, added to that hook): strips of 2 pieces drawn, no seam seen (with `VIBE_TEST_LSD=1`). NOT seen: the road-edge gravel (the run was stopped - the machine ran short of memory), the debris' shadows, the abutment under the deck (both views missed it; the second roof ray is in), the chapel's / office's foot only from 15 - 30 m (no hard seam; subtle). While the screen-space displacement was being rewritten by another session it was off in these runs.

## Terrain round of 2026-11-27: bolts on all ground, the far woods, sandy stones, plant roots, the river re-dug

- **Bolts hit the ground everywhere** (`combat.cpp update_projectiles`, after the trees / road furniture test). The physics has a heightfield for the home tile only (`add_static_heightfield`); beyond it - the highway's shelf, the service station's terrace, mountains, region tiles - a bolt flew through the ground (the owner: "I cannot shoot the road outside the fuel station"). Now, wherever either end of a bolt's step lies outside the home heightfield, the step is tested against the ground as drawn: `sample_terrain_height` (the world's formula with the highway's shelf and the regions' tiles), the paved pads (`drive_pads_`) and a bridge's deck from above (`highway::deck`; a bolt may still pass under a bridge), sampled every metre or less and refined by 8 halvings. The impact gets the ground's normal (finite differences, 0.25 m): sparks reflect off it and the burn mark lies on it (`spawn_impact_decal` takes an optional surface normal). Water over that ground takes the shot first (a splash). `VIBE_LOG_BOLT=1` logs "stopped by the ground (no physics there)". Checked: `VIBE_TEST_FIRE=1` on the station's forecourt - 19 bolts stopped on it at y 41.9.
- **The far woods: trees + ground keep the forest's tone** (`terrain_rm_main_light.glsl`, the block before the water's level; `veg_impostor.cpp` logs `[veg] far card mean colour`). Why the forest seemed to end: the streamed cells thin the trees in steps (all to 650 m, half to 1100, a quarter to 1600, then the biggest 14 / 8.5 / 5 %: `veg_stream.cpp kReach / kFarRank`) while the ground under them took the woods' colour only from 1200 - 1700 m on, at full strength, in a colour of its own: between 650 and 1700 m the woods thinned onto bare grassland, and further out ground and cards were two greens. Now the ground's woods share is `woods x (1 - cover(t))`, cover(t) = the share of a wood's cover the drawn trees still give (1 to 550 m, then steps of -0.38, -0.20, -0.17, -0.08, -0.06 at the levels' reaches, and to 0 over the draw distance's last fifth, 3040 - 3800 m): what the trees no longer cover, the ground gives, so the sum stays. The colour `kRmWoodsFar` is the far cards' own mean (the impostor bake, coverage-weighted: conifers 0.036 0.057 0.025, leaf trees 0.064 0.102 0.007 linear - 60 / 40), +-18 % in large patches. The draw distance stays 3.8 km: there a 15 m tree is about 2 px tall at 1080p (sub-pixel beyond), and the terrain clamps its depth at 3.9 km (0.999989; "sky" from 0.99999 in some twenty passes - see "Far trees: to 3.8 km on the ground"); going further means moving that threshold in all of them. Beyond 3.8 km the ground alone carries the woods, in the same colour.
- **Sandy road stones** (the owner: "too white - a bit more like sand colour"): the castle road's cobbles (`terrain_rm_main_light.glsl`, "Limestone" block: buff 0.300 0.235 0.145 / greyer sand 0.280 0.235 0.170 / ochre 0.31 0.22 0.12 - warmer and about a third darker; were cream 0.46 0.43 0.36 and grey 0.42 0.42 0.40) and the lane's dry-stone wall (`lane_edge.cpp` tints 1.30 1.10 0.82 / 1.04 0.92 0.74 / 1.42 1.19 0.86 over the rock scan, were near white).
- **Plants grow out of the ground** (`scatter.frag`, before the lighting): within a band over a plant's foot (9 cm x scale for a grass tuft, 14 cm for the others) the albedo takes the ground's hue from the baked ground texture under it (`sc_ground_colour`; sqrt(ground x albedo) at the albedo's brightness - the rule the tufts already used with one global ground colour), the soil itself at the very foot, and the foot is shaded (x0.72; tufts are shaded toward the root already). Not the lily rafts (parts 1, 2, 9) or the debris (>= 20). The walls and the trees' trunks were already pasted (`ground_paste.glsl`: buildings' non-up faces, the trunks' soil and moss in `cube.frag`) - unchanged.
- **Stones lie in the ground** (2026-12-09, agent "stones"; the owner: "can we blend the stones with the terrain better close up? the little stones?"). Rules for any stone drawn on the ground: let it into the ground by part of its own height, join it to the soil without a crease, give its lower part the colour of the ground under it, and shade the contact. (1) *The loose stones of the ground formula* (`terrain_rm_pebbles.glsl` "A STONE IN THE SOIL"): each faceted stone is let down by `kPebBury` (0.14) of its shape height and joined to the soil by a polynomial smooth max over `kPebFillet` (0.16) - `peb_soil` / `peb_soil_d`, in the marched height, the shadow walk and the formula slope alike; `g_peb_k` is now the stone's height over the soil (0 where it goes in, < 0 on the fillet), so the colour goes by height; `peb_ring` gives each stone a contact shade on the soil round it (to a third of its radius, kept inside the cheap reject's circle - no cell edges), gathered as `g_peb_ao` (pebbles, gravel, cobbles; not grit) and carried to the shading as `g_pebN_ao`. `terrain_rm_main_light.glsl` "IN THE SOIL": the stone's lower part takes the soil's colour (x0.8, fading out over 0.3 of its height), only the last millimetres at the line are darker (x0.72, was a rim at x0.40 - a dark outline round a picture laid on the ground), the cover edge is 0.05 of height wide, and the soil round a stone is darkened by up to 45 % by the ring. The bake runs the same code. (2) *The meshes* (`scatter.frag`): the scattered stones' foot band starts at the ground line (0.15 - 0.55 of the scale over the base; it was 0.02 - 0.30 - all but a sliver under the ground, as the base lies 0.18 of the scale down) and takes the baked ground's colour where it is read (`sc_ground_colour`), with a darker crease at the very foot; the streamed scree's tone 0.95 of the ground (was 1.15); the GPU-placed debris' pebbles, gravel and stones (parts 22, 26, 27) take the tone of the ground under them, its soil on their lower part and the crease, and the pebbles and stones lie two fifths of their height in the ground (`scatter_debris_meshes.inl`, was a quarter). Cost: ground pass within noise (1.11 -> 1.12 ms, 1.83 -> 1.84 ms at two rocky views, 1280 x 720 at the shots' scale). NOT changed: the white angular stones on and round the quarry's floor (they are not drawn by `scatter.frag` nor by the ground formula - the place's own meshes); the beach's pebbles were already the strand line's and debris' own.
- **The quarry's stones (2026-12-10, agent "world1"; the owner: "the quarry's white angular stones look pasted on the ground")**. Two things: (1) *the loose stones on its floor* are the GPU-placed debris (`tuft_place.comp`: high ground - the floor is at 92 m - counts as stony, so pebbles and stones lie thick there). In the white sandstone country they were given sandstone colours half as bright again as the plain grey 0.34 that `scatter.frag` takes as the middle of a piece's own variation (tone of the ground x albedo / 0.34) - so each stone came out 1.5 x the pale floor's tone: chalk white with a hard outline. The colours are now spread round the grey's mean (`tuft_place.comp`), the variation held to 0.6 - 1.25 x the ground's tone (`scatter.frag`), and a stone's soil band reaches 6 cm up (was 4.5) with a deeper crease (x0.55). (2) *The raw blocks on the pit's floor and in the spoil heaps* (`make_quarry.py stone_in_ground`; they were `rock_block`: three boxes through each other, which the ray-traced light shaded as near black where one face lay inside another box) are ONE closed eight-sided solid with broken edges, let into the ground by 22 % of their height (the heaps' by 0.4 of their size), their lower band soil-stained (`q_block_foot`), and on the floor a low fillet of soil heaped against them (`q_soil`) running out into dust (`q_dust`) under the floor's surface - the contact shade and no crease. No random number is drawn for them (the rest of the model is where it was); 496 + 440 + 440 triangles. Not changed: the stockpiles' lumps, the blocks in the hopper and the tipper, the pallets' sawn blocks.
- **The river's channel follows its falling level** (`world_map.glsl wm_river` / `terrain.cpp river`, `wm_riv_drop` / `river_drop`): the bed (and the whole cut) is lowered by the level's fall at that point down the course, so the lower river keeps its depth (it was carved to the datum - up to 1 m shallower toward the mouth). The home tile's saved sculpt gets it too (`world_river_cut`). The profile is kept in four places: `water_level.glsl wl_profile`, `water_fx.cpp river_level_profile`, `wm_riv_drop`, `river_drop`.
- **The rapids read** (`terrain_rm_main_water.glsl`, "THE RIVER'S RAPIDS"): the level now falls 0.23 m over ~8 m at each of the three (700, 1250, 1800 m down the course; was 0.12 m over 20 m) and 0.31 m evenly (was 0.64): still 1 m in all. The face runs white (broken by the streaks), a train of standing waves 5.5 m apart below it (fixed in place, dying out over ~55 m) tilts the surface and breaks white on its crests, the water there is milky; less in the calm margins. Off with `VIBE_NO_SLOPED_RIVER=1`.
- **Placed by the level, re-checked**: the river's plants (lilies, reeds, bank plants) take the level at their station (`scatter.cpp`, `river_stream.cpp` -> `river_rule::plants_at`); the foam / obstacle piers of the bridges are added where the ground is under the level there (`bridges.cpp`). Unchanged and fine with a lower sea: the highway (built 3 m over the datum), the station's terrace and the launch site (fixed heights over the datum). Not changed: `place_river_boulders` (another session's: it finds the water's edge by `env.water`, the datum - on the lower river, where the water now stands up to 1 m lower, it looks for the edge too far up the bank, so the "feet in the water" boulders stand on dry bank; it should use `env.level(x, z)` as `rock_formations.cpp` line ~928 does), the mesh terrain's water plane (`water.vert`: one flat plane at the datum; the mesh-terrain mode only).
- **No snow along the stream's upper reach** (`scene_ubo.glsl stream_snow_clear`, used by every summer snow line: the ground - `getMaterial` -, the stones - `scatter.frag` -, the rock formations - `rock_form.glsl` - and the meshes' accumulation - `cube_main_surfaces.glsl`): the stream now rises at ~106 m, above the summer snow line (80 - 90 m); the snow keeps off 18 m either side of its first 48 points, fading back by 55 m (a melt-water valley). Only the stream's boxes are tested.
- **Hooks / cost**: `VIBE_RM_SKIP=262144` leaves the far woods block out (to measure it). Measured at a far view from 230 m up over the wooded valley west of the river (900, 230, 420), 1280 x 720 test window at render scale 0.5, RTX 4080: `w_terrain_ground` 0.56 ms without the block, 0.57 ms with it (three frames each); the bolt's ground test is CPU, at most 64 + 8 height samples per bolt step beyond the home tile, only for live bolts there. The stream's snow test (at most 48 segment tests, only where a summer snow line has snow and inside the upper reach's boxes) and the plant roots (one baked-ground fetch per plant pixel within ~15 cm of its foot) were not measured alone.
- **Seen (one look each)**: bolts on the station's forecourt (log); the far valley (no edge between the drawn trees and the ground's woods at 720p); the rapid at 1250 m from 25 m upstream (a white band across the river with foam lines; still a flat sheet rather than tumbling water); the spring and upper reach (green valley, no snow on its stones); `VIBE_DEBUG_STREAM_EDGE=1` at the stream's 3 m fall (no yellow / magenta, the water's edge follows the bank, no straight edge); the castle road's cobbles; tufts' roots on the castle road's verge; the lane's wall. NOT seen: the lower river's depth after the re-dig, lilies / reeds at their new level, the woods' hand-over from the highway or at the horizon in 1080p+, autumn / winter colours of the far woods (the colour is a summer constant), impacts on a region tile or a bridge deck.

## The ground as drawn, the race track's pit lane, the spotters' terrace (2026-12-07, agent "ground")

The owner: "around the fuel station's concrete block, grass is in the air. the terrain is much lower. various places
have artifacts. weird." - and "the pit in the dirt track is nice. but make the road inside also dirt. and a bit closer
to the track, with also an entrance and exit to the track from the pit."

- **THE GROUND AS DRAWN - the cause of the floating grass.** The station's terrace is an `unseen` ground shape
  (`home.places`: walked on, not drawn - the plot stands on its own retaining walls over the slope). The CPU's
  `world_ground_height` HAS it (the walker and the cars need it), the shader's list does NOT (`Registry::fill_gpu`
  leaves unseen shapes out). Everything DRAWN on the ground beyond the home tile took the CPU's ground: the near
  ground's bake that the GPU grass and debris stand on (`veg_stream.cpp wv_nf_poll`), the streamed trees, bushes and
  river shrubs, the rock formations, the patch terrain's node bounds. With the terrace's 22 m blend the grass stood up to
  metres over the drawn slope all round the plot (a green curtain beside the wall, a raised carpet hiding the west wall).
  - **The rule**: `world_drawn_ground_height` (`terrain.h`) - the same sum without the `unseen` shapes
    (`Registry::ground(..., drawn = true)`, `wm::t_drawn` in `terrain.cpp`). What is DRAWN standing on the ground takes
    it; what WALKS or DRIVES on the ground keeps `world_ground_height`. The two differ only near an unseen shape (today
    the station's). The callers switched: `veg_stream.cpp` (all five: the grass bake, trees, bushes, river shrubs, the
    cells' bounds), `rock_formations_gpu.cpp` (beyond the home tile), `terrain_patches.cpp` (bounds beyond home).
  - **The walked terrace itself** blended over 22 m too: a walker 10 m outside the west wall stood metres over the drawn
    slope. Its blend is 2 m at the walls now (`ground flat 41.825 blend 2 east 5 unseen`; east, toward the road, 5 as
    before; the woods' clearing unchanged). Test `[places]`: the drawn ground at the plot is the land's.
  - **Swept** (one picture each after the fix, `build/trshot/ground_sw_*.png`): Shoreside, the beach, the power
    station, the plane-spotting spot - no floating grass; none of them has an `unseen` shape (their terraces are drawn,
    so the bake and the shader agree). The airfield, works depot and castle car park pictures were taken from bad spots
    (inside a hill, a tree, the grass) and were not repeated - same reasoning: no unseen shape there.
  - Seen: `ground_st_s_before.png` / `ground_st_s_after.png` (the south wall: the curtain of blades beside it is gone),
    `ground_st_sw_before.png` / `_after.png` (the west wall: the raised carpet that hid it is gone, the grass follows the
    slope).
- **THE RACE TRACK'S PIT LANE** (`home.track` `pit <from> <to> <offset> <in> <out>`; `race_track.h` `pit_offset`,
  `pit_distance`, `pit_entry_s` / `pit_exit_s`, `Track::pit_line` / `pit_s`; tests `[track][pit]`):
  - *Where*: 12.7 m right of the line (east) beside the start straight, level with it from 2 m before the start line to
    33 m past it; it leaves the track over the 45 m before (past the grid's last row) and rejoins over the 28 m after.
    110 m of lane from (1349, 2342) to (1340, 2234). The access road now ends ON the lane's exit (1352, 2258).
  - *As ground*: a line of the road system after the track's two (`highway.cpp build_pit_lane`, `track_pit_line()`;
    no traffic, signs or walls along it), at the track's heights, DRAWN AS THE TRACK IS: width class kTrackK and its
    sign turned (`Line::flip`), its metres the track's beside it. Why: the road field holds one road per 4 m texel, read
    bilinearly - with the dirt road's class 0.47 12.7 m beside the track's 0.92 the texels between blended into a class
    the shader paves (a strip of asphalt with paint was drawn), and two signs meeting read as a road's middle. So the
    track, the strip between and the lane are one dirt surface with the track's ruts and marks; the lane's DRIVING width
    (5.2 m between the pit wall and the garages, `kPitK`) is what the rules use. A car on it is on loose ground (`on_dirt`).
    The map draws it with the track (`ui_map.cpp`).
  - *The pit on it*: `race_game.cpp` puts the piece's lane (`pit.col` `lane`) on the lane's middle beside the line at
    `kPitAt` - the pit moved 5.4 m nearer the track (origin (1355.1, 2279.5)); its wall stands between lane and track.
    `make_pit.py`: the concrete is the garages' floor and a strip before them only (`slab -0.2 7` in `pit.col`; the lane's
    paint, stop band and oil stain are gone; the wall, the timing stand's legs and steps go 0.45 m into the lane's dirt);
    the slab's colliders and `in_pit` (people and the pickup lifted onto the concrete) cover that strip only. The
    recovery pickup parks beside the lane past the garages' far end (it stood in the lane). `track_pit_paving`'s five
    strips re-cut inside the new slab.
  - *Entry and exit marked* (`track_dress.cpp pit_lane`): the gore between lane and track - cones down its middle every
    3 m, three drums (red, yellow, red) at its nose. Nothing else of the dressing stands on the lane or between it and its
    wall (`free_at`; the marker posts in `race_track.cpp`); the test holds every thing off the lane's dirt.
  - *The crew's pickup drives the lane*: out of the pit down the lane to its exit and onto the track, back round to the
    entry and up the lane (`lane_index`, the lane's points in `K.path`); without a pit lane the old spots. Checked with
    `VIBE_TEST_RACE=wreck` (`ground_race.log`): "a mechanic goes for YOU's car, 312 m away - in the pickup", back to the
    grid, all four cars looked over on their slots. The race's AI drive the centre line as before (the lane is not on
    their line; nobody pits during a race - there is no pit stop in the mini game).
  - Hooks: `VIBE_NO_PIT_LANE=1` (the lane not laid in the road system).
  - Seen: `ground_pit_air.png` (from the west, above: lane, wall, garages, entry and exit), `ground_pit_entry.png` (the
    entry from a car), `ground_pit_lane.png` (down the lane past the garages), `ground_pit_top.png`.
  - Open: the lane and the track read as one broad dirt surface (the field's limit above) - the lane is told apart by
    its ruts, the bales and the wall, not by grass between; the gore's cones are small from a driver's seat; the pickup
    is not a physical car (as before).
- **THE SPOTTERS' TERRACE BUILT INTO THE HILLSIDE** (`tools/spotting/make_spotting.py` `edges`, `boulder`; materials
  `rock` (slot 7) and `earth` (slot 9) in `levels/city/places/spotting/place.pkg`): a ragged spill of gravel round all four
  sides, 1.2 - 3.5 m wide (wider at the corners, narrow on the brow): gravel, then trodden earth, from the gravel's top
  down to 5 cm under the ground at its outer edge so the ground's relief breaks through it; worn earth where the track comes in and at the southern
  corners; 10 groups of two to four boulders set a third into the bank on the landward sides. The embankment is
  gentler: `ground flat 98 blend 24 north 12` (was 16 / 9). Seen: `ground_sw_spotting.png` (before) and
  `ground_spot_after.png`, `ground_spot_top.png`.
- **Not done**: the airfield entrance's left-turn pocket (follow-up a). Why: the commuters' follower counts a vehicle
  within `hw + b.hw + 0.3` (2.1 m for two cars) of its path as in its way, and the coast road's lanes are 3.8 m apart -
  a car waiting between them is in the way of one of them. A pocket needs the northbound through lane moved onto the
  shoulder over ~100 m (to +2.6 m, the pocket at +0.35 m) for the commuters' `cnb` AND the highway traffic's lane, then
  `base-mouth-in` begun 70 m earlier in the pocket (its give-way point is 5 m before the conflict - it would wait there).
  (Built and measured the same day - and left out: the gate, not the junction, is the limit. "The airfield's mouth, second
  round" below.)

## Rocks and mountains round (2026-12-08)

- **The airfield's mountain corner, a broken edge** (the owner: "the corner of mountains near the hangar and landing
  strip is very straight ... it looks unrealistic"). The terrace (`home.places airfield_terrace`, a slope stamp with a
  60 m blend) cut the mountain along its rectangle: a ruled foot and a ruled crest over hundreds of metres. New statement
  word `rough <m>` on `ground flat` / `ground slope` (not with per-side blends, not on `woods`): the distance the blend
  starts at is pulled in by up to `rough` metres and the blend's width varies 0.6 - 1.4 x, both from two smooth sine
  noises of the ground position (`places::ground_rough`, shader twin `wm_rough` in world_map.glsl - KEEP IN STEP; the
  value rides in `GpuStamps.round.y`). The outline itself is never inside the blend (the field stays level and
  drivable); the stamp's box grows by `rough + 1.4 blend`. The airfield uses `rough 22` (`airfield.h kRough`). Found on
  the way: `fill_gpu` never handed a flat stamp's PER-SIDE blends to the shader (the spotting place's `north 12` was
  drawn with the plain blend while the CPU walked on the other) - `p1` now holds 1 / side and `wm_stamps` reads it.
  Tests `[places]`: the twin of the airfield's ground, the GPU record, and "a rough edge keeps the outline level and
  breaks the line of the cut". Pictures: `build/trshot/rk_corner.png` (before) / `rk_corner_after.png`.
- **Rocks under the sea flickering through from afar** (the owner: "from a distance rocks under water are flickering
  through. from close up it's ok"). Over an object in the water the water pass keeps `1 - a` of the object
  (`terrain_rm_main_water.glsl`, the cut-out); the bed beside it is dimmed by the Fresnel reflection and the foam
  (x (1 - F) x (1 - foam)), the object was not - at a grazing view (far off, F near 1) the stone showed at full strength
  through water that hid the bed next to it, and with the waves' F changing per pixel and frame it flickered. The object
  now goes through the same factors. Pictures: `rk_sea_before*.png` / `rk_sea_after*.png` (`_s0..3` four frames).
- **Found, not changed: the "artifact" over the spotting place** (the owner: "just near the airstrip where the spotters
  are there is a weird artifact of the mountains"; terrace at `1069 98 -181`, looking ESE). A pale vertical band with a
  ruled edge down the whole slope below the crag at about `1125 120 -160`. It is the crag's cliff walls' ray-traced sun
  shadow at the morning sun (time 8: the sun low behind the mountain, grazing the slope): the shadow's side, a plane
  through a wall's upright edge and the sun, is seen nearly edge-on from the terrace and so draws as a straight line.
  Gone with `VIBE_NO_CLIFF_WALLS=1`, `VIBE_RM_SKIP=32` (no terrain RT shadow) and at noon (`rk_spot_noon.png`);
  contact shadows ruled out. Lifting the soft shadow ray's origin with the distance was tried and changed nothing
  (reverted). What would make it read right is the open question: only the walls cast long shadows here - the mountain
  itself is not in the shadow rays (`any_hit_no_terrain`), so the crag's shadow lies on a slope the ridge does not
  shade. Pictures: `rk_spot_e.png` / `rk_spot_e_cmp.png`.
- **Found, not changed: rocks close up while the camera turns** (the owner: "close up there are quite some artifacts when
  rotating around it"). An orbit 11 m round the pillars at `171.2 33 377.2` (`VIBE_SHOT_CAM=orbit,2000,171.2,33,377.2,11,3,0,60
  VIBE_SHOT_SEQ=3,80`, the owner's settings: DLSS ray reconstruction at render scale 0.5): the stone goes smeared and
  blotchy in motion. With `VIBE_NO_SSDM=1` it is the same (SSDM ruled out); with `dlss_rr = 0` the stone is crisp
  (`rk_ponr_ab44.png`: top RR, bottom no RR; clips `rk_orbit_rr_on.mp4` / `rk_orbit_rr_off.mp4` / `rk_orbit_no_ssdm.mp4`).
  So it is the ray reconstruction's handling of the rock in motion - at 1280 x 720 x 0.5 (640 x 360 in) much worse
  than at the owner's resolution. Not checked: what the rock formations hand it as guides (rr_guides.comp takes
  gbuffer0's albedo, material 1).
- **Found on the way, not changed: contact shadows have been off since reversed depth** (2026-11-30):
  `contact_shadow.glsl` reads the raw depth without `dz_std()` while `lp_params` hold the standard depth's terms, so
  its march never finds an occluder.
- **Fixed (2026-12-08, agent "rocks2"): the band over the spotting place was the SKY FILL, not the sun.** The sun-term
  debug view (`VIBE_RM_SKIP=402653184`: r the ground's own march, g the traced object shadow) at time 8.2 showed the
  whole face below the crag in the mountain's own shade (the face turns from the morning sun), and the cliff walls'
  traced shadow over a large part of it. The sun term was the same on both sides; the difference was the "shadow of a
  canopy" rule in `terrain_rm_main_gi.glsl`: every traced object shadow took 70 % of the sky fill - right for a
  crown a few metres up, wrong for a crag 50 m up a slope that cannot even see the part of the sky the crag stands in.
  Now the sky fill takes `rm_canopy` (`terrain_rm_main_light.glsl`): the traced shadow weighed by the blocker's
  distance (`g_rm_block_t`, set by every path of `rm_rt_sun_shadow`: the blocker search's mean, the quad / lone
  paths, and the far ray, now a closest hit instead of any hit) - full under 3 m and gone past 10 m where the
  ground faces from the sun (macro normal, `dif_macro`), full under 10 m and gone past 40 m where it faces the sun.
  Unknown distance (the low-resolution pass, the cached far ground) keeps the old rule. The sun's own shadow of the
  walls is untouched (on lit ground it is a real shadow; its penumbra is PCSS as before). Pictures
  `rk2_spot_before_after.png` (left before, right after; top time 8.2, bottom 8.6), the debug views `rk2_t82d.png`,
  `rk2_t86d.png`, the time sweep that found the moment `rk2_sweep_sheet.png`. In this round's build the band showed
  at 8.2 and not at 8.0 (the first report's time; why it moved was not looked into - the airfield corner's new blend,
  dbc431a7, changed ground nearby). Cost: see the contact-shadow bullet below (one measurement for both).
- **Fixed (2026-12-08, agent "rocks2"): contact shadows work again.** `contact_shadow.glsl` reads the depth through
  `dz_std()` (it includes `depth_conv.glsl` itself). Since reversed depth every texel had been taken as a surface at a
  nonsense distance and the march found nothing. Checked: the terrace at the spotting place, time 8, contact shadows
  off / on (`rk2_ct0.png` / `rk2_ct1.png`, difference x8 `rk2_ct_diff.png`): a thin darkening along the cars' shadow
  edges and wheels and the paving's edge, nothing else - small, not overdone. On the raymarched ground (debug view
  `VIBE_RM_SKIP=402653184`, blue) it fires on a few hundred pixels at the rock pillars (`rk2_cp1d.png`). Cost (1280 x 720,
  render scale 0.5, RTX 4080, one run each): deferred 0.35 -> 0.37 ms, ground 0.33 -> 0.34 ms. The far shadow ray's
  switch to a closest hit (the item above) was not measured on its own.
- **Looked at, not changed (2026-12-08, agent "rocks2"): rocks under ray reconstruction at a fair resolution.** The same
  pillars (`171.2 33 377.2`) at 1920 x 1080 with the owner's settings (render scale 0.5, so 960 x 540 in - the owner's
  window is 1978 x 1112), orbits of 9 m at 20 and 60 degrees a second, motion blur off to see the surface: RR on and off
  are nearly the same picture, frame for frame (`rk2_orbit_1080_rr_on_vs_off.mp4`, left on; crops `rk2_ob20z.png`,
  `rk2_ob_strips.png`, `rk2_of_cmp.png`). The smear of the first look was RR at 640 x 360 in (a 1280 x 720 test window).
  Guide experiments in `rr_guides.comp` (one orbit each, not kept): the lit colour as the albedo guide, the geometric
  normal from depth instead of the shaded one, no specular albedo and roughness 1 - none changed the rock visibly, so
  the guides were left as they are. NOT checked: frame generation (`dlss_fg = 1` in the owner's settings; the test
  pictures are the rendered frames, never the generated ones in between - artifacts only on screen while turning would
  come from there), a camera that turns in place, the cliff walls close up.

## The ground before the feet (2026-12-25)

The owner: "can we make the floor texture closeby <3m more detailed and less blurry?" The limit was the baked picture (round 2 below): a
texel of 7.5 mm where a pixel of the screen is 2 to 4. Within about three metres `terrain_rm_main_ground.glsl` now works the ground out per
pixel, from the scans themselves, and takes the picture beyond that. The hand-over lies between 2.7 and 3.7 m, each pixel choosing one
or the other by a dither that changes every frame, so none pays for both and no line shows.

**From a picture after all (2026-12-29).** Looking down in first person that was a third to a half of the whole frame. The baked picture
has two finer levels for it now, 3.75 and 1.9 mm a texel in windows of 7.7 and 3.8 m, and within 2.7 m the ground is read finer
than the pixel (the frames' jitter resolves it, as the scans' bias does per pixel); over to the usual level at 3.7 m.
- Levels -1 and -2 in the shader (`terrain_rm_bake.glsl` `bake_layer`), the LAST two layers of the arrays: level l stays layer l for
  every other reader. 12 MB each.
- They follow the eye like the others, but only while they earn it (`engine/foot_ground.h`, tested in `test_bake_levels.cpp`): any
  of the picture's height (an eighth of it until 2026-12-29) shows ground nearer than 3.7 m (eight heights in each of five directions across the picture, a direction every
  other frame), and the eye goes no faster than on foot - at a run the coarser of the two alone, faster none. (Until 2026-12-30 it was 3.2 m straight ahead: the ground
  between that and the hand-over's end, and a bank to one side, went per pixel all the time. Upright on uneven ground: the pass 0.88 -> 0.07, 0.69 -> 0.19, 0.59 -> 0.36 ms.) In third person the camera is too far off: they stay empty.
- Filled a tile a frame (128 frames for both, 0.6 to 1 ms each) where the ground is cheap meanwhile (level ground is read from level 0); where it is not - a
  steep bank is worked out per pixel, 3 to 13 ms of every frame - up to four, by the card's clock (`bake_tiles.h Pace::near_tiles`, 2026-12-30); then faded in over 0.4 s by a share of the
  pixels. Prints, tracks, faces steeper than 60 degrees: per pixel as before.
- The window moves a step late (20 texels, not 8): a breathing head drew the same three centimetres over and over.
- What the terrain pass is told travels over the fog's flag (`pc.grass_params.z`, `rm_bake_near`). Not in `pc.model`: that is the
  picture's inverse matrix, read by the vertex shader - every ray went wrong and the march took 100 ms.
- `VIBE_NO_NEAR_GROUND=1` switches it off. `VIBE_LOG_TERRAIN_BAKE` says how much of the picture is near ground and what is read.
- No grain is laid over these two levels (`g_bake_near`, "THE SCANS' GRAIN"): the layer it takes is a guess, and on gravel it put the earth's twigs over
  the stones. Their own scans keep the upscaler's bias instead, and they are read 1 + a quarter of that bias finer than the pixel.
- *Measured* (RTX 4080, eye at 1.7 m, 1280 x 720 inside, the whole frame, before -> after): meadow 16.0 -> 13.0 ms (looking at the feet 18.5 -> 12.0), asphalt
  9.2 -> 7.9 (9.4 -> 5.9), scree 13.9 -> 10.9 (20.0 -> 9.2), roadside 9.2 -> 8.2 (13.2 -> 6.7), beach 14.2 -> 10.4. Walking along the roadside 16.2 -> 12.7. In third person
  nothing: the camera is too far off. Shimmer over 14 pictures (`tools/perf/flicker.sh`): scree 0.77 -> 0.61, roadside 0.65 -> 0.69.

**The march through the small stones (2026-12-29).** The hit pass follows the ray through the pebbles in front of the ground it found
(`rm_patch_hit`), 12 to 22 steps and four halvings, and this one counts in third person too. Half of it was the question how thick the
stones lie, worked out at every step: the steps cover a metre at most, the shortest wave of that pattern is 2.2 m. `peb_march_dens` now asks it at three
points of the ray, a parabola between. A size of stone is looked up only where the ray is low enough to meet its tallest one
(`peb_march`), the rock's scan likewise; steps and halvings are one loop, one copy of the stones in the code.
- *Measured* (RTX 4080, camera 2.8 m up, 3440 x 1400 at half scale, `terrain_hit` in ms, before -> after): meadow 2.31 -> 1.66, scree 2.16 -> 1.60, by the brook
  4.36 -> 3.53, wood 1.51 -> 1.08, asphalt 0.84 -> 0.73. The same picture: 0.001 % of the pixels differ visibly.
- *Tried, not kept:* reading faces of 60 to 70 degrees from the baked picture, two levels finer. The picture was the same, but the finer level is
  seldom there: 0.1 ms on scree, nothing elsewhere.
- *The full ground build's fixed cost:* 0.8 to 1.4 ms however few pixels it has (half of them: 0.1 to 0.7 ms less). Drawing it before the reading build
  changed nothing. The sweep (`VIBE_PROF_SWEEP_ONLY=terrain`) says it is the height formula: 1.82 -> 1.01 ms with six octaves, 1.49 with the
  normal from the screen, nothing from the shadows.

**No pixel for the full build (2026-12-29).** With NO pixel left to it the full build costs 0.05 ms, with a few hundred 0.8 to 1.5. And a few hundred
there nearly always were: a wheel's track on the asphalt, a cliff on the horizon, a strip before the feet. So each reason to leave the baked picture holds only
where the difference is seen (`VIBE_RM_SKIP=134217728` shows what is left; `terrain_rm_bake.glsl` `g_bake_face`, `rm_takes_prints`):
- **A face far off**, however steep, is read from the picture from 60 to 80 m on (a dither over those 20 m), a level finer where there is one; the bake flags such texels
  5 / 7. Side by side at full size no difference from 60 m; at 10 m the stretched rock is a smear, so close by it stays per pixel. Not under snow, which lies by the slope.
- **Prints and tracks** send a pixel to the full build only on ground that takes them: sand, the shores, the high ground's old snow, winter. Every wheel and foot leaves a
  track in the window round the player, on asphalt too, where nothing is drawn of it. (Ruts in soil are laid on after the material, baked or not: they never needed it.)
- **Before the feet**: the two fine levels are kept as soon as any near ground is in the picture (`foot_ground::worth`).
- *Measured* (RTX 4080, first person, 3440 x 1400 at half scale, the whole frame, before -> after): a street 12.25 -> 10.48 ms, wood 15.63 -> 14.04, a rocky slope 15.42 -> 15.00 (a cliff
  10 m off: that is what the build is for), scree 12.70 -> 12.43, the coast road 12.59 -> 11.90. The pass itself 1.87 -> 0.08 in the street.

**Bands of the dear build on every hill (2026-12-30).** A slope of 44 to 60 degrees is read a level finer than its distance asks for. The windows leave
such a level for two thirds of the distances only: between them every hill had bands worked out per pixel (white in the `VIBE_RM_SKIP=134217728` view),
0.8 ms for a few per cent of the picture. From 10 to 14 m on (a dither over those 4 m, `g_bake_slope`) such a slope is read at the finest level its window leaves: a texel at
most 1.7 pixels long, down the slope only.
- *Measured* (RTX 4080, camera 2.8 m up, 3440 x 1400 at half scale, the whole frame, before -> after): open hills 11.13 -> 10.34 ms, a far view 11.98 -> 11.86, a hill by a
  track 13.67 -> 13.58, wood 13.03 -> 12.71. Side by side as sharp; blotches of old snow that only the per-pixel path drew are gone.

**The volcano's snow goes on last (2026-12-30).** On every other mountain the snow is laid over the finished ground. On the cone it was part of the
rock's colour (`volcanic_ground.glsl brunaGround`), and whatever came after it - clods, stalks, the painted pebbles - lay on top: bright chips with grey rims on the
slope, a black and white speckle on the rim. `brunaGround` now keeps its snow (`g_bruna_drift`, `_snow_c`, `_snow_n`, `_snow_h`) and `terrain_rm_main_light.glsl` lays it
again after all of them, where the drift is more than about a third. Where it lies, the pebbles beneath cast no shade either (`peb0_h = -1`).
The slope that decides whether snow holds comes from central differences of the 3 m survey: read inside one cell it ended in straight steps.
**Shadows with nothing at their start** had two causes. A stone under the snow still cast its own: where the old snow lies a stone is there only if it stands out of the ground by more
than the snow is thick, 11 cm at most (`bruna_stones.glsl` `brunaShows`: the loose stones in `tuft_place.comp`, the boulders in `objects.cpp`). And the evening sun runs along these slopes for an hour,
so steps of a hand's height in the ground threw patches with a cut edge on snow that shows no step: above 380 m the ground's own shadow has the wide edge a dune's has
(`calcShadow`, `dune_sh`), for what stands within 8 m; the crater's wall keeps its line.
**What the ground adds to its normal last** (the open ground's relief, a trail's slope) gives way to the old snow as it does to winter's (`bare_k`, `terrain_rm_main_light.glsl`).

**A pattern with a direction measures from a place of its own, never from the map's middle (2026-12-30; `grc_rut`, `ground_relief_cells.glsl`).** The cart tracks in worn earth
took their direction from an angle that turns slowly over the land and their place from `dot(p, direction)`: 2 to 4 km out the smallest turn of the angle moves that by a dozen
lanes, and all worn earth was scored with a groove every 7 cm (and its grass thinned to match). Now a piece of 36 m has one direction, measured from its own middle, and the tracks
end before its edge.

**What shades the ground is asked for at the ground as it is drawn (2026-12-30).** The displacement pass lifts the ground by up to 20 cm and the loose stones stand on
that height. The sun's rays, the clutter's shadow map and the contact shadow were asked for at the surface beneath, so under a low sun every stone's
shadow lay a hand to half a metre away from it. `pos_drawn` (`terrain_rm_main_light.glsl`) carries the pass's own amplitude (less round the eye:
`ssdm_near.glsl`); a new shadow term starts there. The ground's own relief shades itself over the slope it lies on, not over a level
plane (`rm_bake_relief_shadow`, `rise`): a bank facing a low sun was striped with shadows a metre long.

**The landscape's slope beyond the home tile (2026-12-30; `nf_land_n`, `terrain_rm_main_ground.glsl` part 3).** Under a low sun and past 40 m the ground is lit by the
landscape's normal, not by its fine one (`sl_ground_cos`). At home that is the baked height map; everywhere else it was the fine normal itself: every ripple of a snow bank had a
black lee at sunset, and where baked ground met ground worked out per pixel the light changed along a straight line. Now it comes from the heights baked round the camera
(1 m, 512 m each way; four reads 1.5 m apart), only where the fine normal gives way to it.

**The displaced picture was read a pixel off (2026-12-30; `ssdm_raster.comp write_texel`).** Every pixel the compute rasterizer writes carries
the way to the pixel whose picture is shown there, and that place's fraction was cut off (the reference game does so as well). A corner that has not
moved comes back as 99.9999 as often as 100, so round the eye - where the ground comes forward along the line of sight only - pixels at
random showed the row above or the column to the left: moss, gravel and stones in pairs and little squares, on every ground within the pass's
reach. The nearest pixel is taken now. (The hardware path reads at pixel centres and was right.) *How it was found*: not by painting the offsets through the
upscaler, which averaged them away, but by two pictures without any upscaler, with the pass and without it (`VIBE_NO_SSDM=1`), and looking
up for each pixel of the one where it stands in the other. Ruled out on the way, each with a build: the rock's march, the stones' march, the soil's parallax,
the direction the ground is moved in, the denoiser.

**How far a shadow ray walks (2026-12-30; `calcShadow`).** The ray stopped at the highest land of the region, and near the volcano that is 1100 m: every lit pixel within
5 km of it walked 14 steps to 800 m. Now it stops as soon as it hangs higher over the ground than the steepest land could climb in what is left of the way
(`RM_SH_CLEAR`), and its steps grow with that height. Beyond the baked kilometre it asks the 16 m land map first (`shaders/land_map.glsl`, shared with the water's mirror)
and the formula only where the ray comes within 12 m of it.
- *Measured* (RTX 4080, 3440 x 1400 at half scale, the whole frame, before -> after): a far view over the hills 12.57 -> 11.52 ms, on the volcano 11.84 -> 11.42, wood 13.60 -> 13.34,
  open ground and the headland the same. The pictures side by side: the same shadows (1 % of the pixels differ, leaves in the wind).
- *Near pixels ask the land map too* (2027-01-01). Only pixels from 250 m on did. A ray that leaves home's map (a pixel 300 m from its edge, the sun beyond it) went on by the formula, however high
  over the land. Measured (same card and size, with the wall's foot above) beside the river road's wall 22.1 -> 17.6 and 20.0 -> 16.5 ms, in winter 23.3 -> 20.6,
  far hills 12.4 -> 11.0; mountains and town the same; one steep river bank in the wood +0.2.
- **One broken pixel can cost the frame 8 ms.** A normal that is no number (a slope taken from the screen beside a pixel that is not ground) makes every comparison in the walk false: it never leaves, and
  works the landscape out 96 times in a row. The card waits for it, with everything else done. How it shows: the cost does not follow the number of pixels, and painting the steps shows nothing. Found by leaving
  out pixels by kind: endless or no number in the hit record, home or beyond, near or far.
- *Tried and left out*: the walk in a pass of its own, in one shader or split into stored heights and formula. Both measure the same as in the ground's shader, to 0.05 ms.

**The land's shadow reads no formula any more (2027-01-02).** Beyond the heights baked round the eye (home's map, 512 m elsewhere) the last steps of each ray, those near the
ground, still worked the whole landscape out. The land is now there as three pictures of 1024 x 1024 heights round the eye (`terrain/land_map.cpp`, `shaders/land_map.glsl`, binding 90, 12 MB): every
4 m to 2 km, every 16 m to 8 km, every 64 m to 32 km. `land_cast` takes the one that fits the distance from the eye - 4 m is two pixels at 1.3 km, 16 m two at 6 - and
runs from one into the next, by the distance and not by where a picture ends, so nothing jumps when one moves along. The ray starts as far above the picture as its receiver stands, as it does on the
baked heights. Made on low-priority threads: 0.2 s each at a new place (one after the other; until the first is there the far land has no shadow of its own), a strip of
50 - 80 ms every few hundred metres after that. When the coordinates shift by whole tiles they move along (`land_map_shift`). The numbers: performance.md "The hills' shadow without the formula".

**The ground itself is found in the same pictures (2027-01-02).** Beyond the mesh patches the hit pass walked each ray down to the land with the landscape's formula, 5 to 15 times a pixel. It now
walks by `land_cast` (`raymarch_far_impl`), finds where the ray crosses the stored land (two halvings, three false positions), and asks the formula ONCE, there, for the last metres: the height
it is off by, over the land's own fall between the two heights that held the crossing. Where the formula says something quite else than the picture (more than 2 % of the distance off: the ray grazes an edge) the picture's point stays.
The mesh patches' own points take the same one look. Beyond 32 km and in the first half second at a new place the old walk goes on. The numbers: performance.md "The ground from the air".

## The ground close up: material layers (2026-12-09, agent "ground2")
The owner: "work on terrain ground close-up. We need much better quality. How is the reference game doing this ... the
rocky terrain, grass terrain. So not the foliage but the terrain itself."

**How the reference game builds its ground close up** (read from its compiled terrain, virtual-texture, paste and
displacement shaders; notes outside the repo in `dev/cd-shaders/ground`, `vtex`, `ssdm`; nothing copied):
- *Real material layers.* Four detail layers a region, each a full scanned set - colour, normal, a material map
  (roughness / occlusion) and a height map with its own height scale - all tiled at about 2 m. A mask texture over the
  region plus a sub-layer texture say how much of each layer a place asks for. Rock, scree, soil and turf are the same
  mechanism: different layers, not different shaders.
- *Blend by height.* A layer's score is its mask weight x its height; the top two meet over a narrow band (0.025 in the
  bake, 0.15 where objects are pasted into the ground) and a "top layer contrast" sharpens the winner. So stones stand
  through earth and turf ends raggedly round them - no linear cross-fade anywhere.
- *Colour: the layer's scan, pulled toward a far colour map.* The winning layer's albedo x a per-layer tint, or
  `sqrt(albedo x global colour)` rescaled to the albedo's own luminance: the close-up keeps the scan's light and dark
  while its hue sits half-way to what the land has from afar, which is what hides the hand-over with distance.
- *Baked, not per pixel.* All of it is written into a clipmap of pages round the camera (8 levels, 2 mm to 25 cm a
  texel), block-compressed; the frame's shader reads three textures. Lighting, wetness, snow and pasted objects are not
  in it.
- *Relief.* The winner's height goes into the G-buffer and the screen-space displacement pass moves the pixels
  (outward only); an 8-step parallax only where that pass is off. Shadows in the crevices come from its screen-space
  shadow pass on the displaced depth.
- *Against tiling.* A rotation of the layer's coordinates per region texel with the seams hidden against three
  neighbours, noise-warped region borders; a "tile breaker" texture and hex tiling on rock meshes.
- *Wetness / snow.* A puddle mask (two noises, sharpened, by the climate's humidity) that lowers the displacement; snow
  as a decal by the normal that raises the height in low places first.

**What ours had and lacked.** Had already (earlier rounds): the baked ground texture (`terrain_bake.cpp`), the height
blend (`rm_height_blend`), the displacement of the ground with its own relief shadow, anti-tiling (`rm_at`), tiles that
grow with distance, puddles and snow by height. LACKED: real layers. The ground's colour was a PALETTE colour
(`getMaterial`) with one soil scan and one rock scan laid on as a tint at 55 % (clamped 0.6 .. 1.5), the rock scan a
near-black basalt lifted 13 x and greyed; the floor under the grass was two drawn noise streaks (it read as painted
swirls as soon as the blades thin out); between turf and rock there was nothing but the two palette colours meeting.

**Done: three layers with their own scans within 40 m** (`terrain_rm_main_ground.glsl` "GROUND LAYERS", colours through
`getMaterial`'s `g_gl_*` in `terrain_rm_shading_helpers.glsl`; scene `rm_perf` bit 128 - `GND_LAYERS`; in the bake's key):
- **rock** - slot 45 (the grey weathered rock with moss that was loaded for the water's bed) in place of the basalt on
  slopes and steep faces (the two projections as before), its tone `scan x sqrt(palette rock / scan mean)` - the
  reference's half-way rule; a steep face's own colour (`rm_cliff_alb`) takes the same grain.
- **scree** - slot 43 (loose angular stones) where the slope is between turf and rock (`rockw` 0.06 .. 0.95), in
  patches of a few metres, laid over the earth BY HEIGHT (`rm_height_blend`): single stones first, then a closed sheet.
- **turf** - slot 8 (the matted grass scan, loaded and unused by this renderer) as the floor under the blades, in the
  floor's own colours (`grass_color_bottom / top`), in place of the drawn streaks.
- The rock's and the scree's normal and height go into the block's `nD` (the turf gives its colour only: the normal
  and height under a lawn stay the soil's), so the lighting, the cavity shade (deeper under a layer: the
  dark between stones), the puddles' hollows and the screen-space displacement follow the layer that shows. A layer that
  carries its own colour takes none of the soil scan's tint; bare earth takes more of its scan close by (55 -> 85 %).
- No new texture, no new slot, nothing new to ship: all three sets were already loaded (`load_terrain_pbr_overrides`).
  The sets' height maps (`*_Displacement.jpg`) are git-ignored but present in the owner's tree and the releases; a
  checkout without them gets flat heights (the blend then falls back to the masks) - as before for slots 7 and 9.
- Beyond 40 m (fading from 22 m) the palette as before: the layers' mean tone is tied to the palette's, so the
  hand-over is a loss of grain, not a change of colour.
- **Switch**: `VIBE_NO_GROUND_LAYERS=1` (the ground as before; the baked pictures are made again).
- **Cost** (RTX 4080, 1280 x 720 test window, the owner's settings: ray reconstruction at render scale 0.5, so 640 x 360
  inside; clock held at 16:00; `gpu-passes`, three readings each, layers on / off): rocky slope 1.17 / 1.18 ms
  `w_terrain_ground` (frame sum 5.17 / 5.16), meadow 1.51 / 1.53 (6.19 / 6.18), the slope's foot 1.90 / 1.90
  (6.42 / 6.40), 40 m view 1.61 / 1.62 (6.19 / 6.21); walking at 4 m/s (the bake's strips redrawn) `terrain_bake`
  0.40 / 0.40, frame sum 10.2 - 11.5 both. No difference outside the runs' spread (0.03 ms): most ground pixels read
  the baked pictures, and the layers' taps are paid when a strip is baked. NOT measured at a 2560 x 1440 window
  (the test rule is 1280 x 720; `render_scale = 1` in the cfg did not change the inside size under the automatic
  upscaler) - four times the pixels of a pass that did not move by 0.03 ms.
- **Pictures** (`build/trshot/ground2_*`; `_pair` = left before, right after; `_bare_` = grass, plants and debris off
  to show the ground itself: `grass_enabled 0` etc. + `VIBE_NO_TUFTS=1 VIBE_NO_WORLD_VEG=1 VIBE_NO_GROUND_DEBRIS=1`):
  `ground2_rock_*` (a rocky slope from on it, 36 62 -544), `ground2_grass_*` (meadow floor, 136 -632),
  `ground2_trans_*` (the slope's foot, 20 -544 looking east), `ground2_mid_bare_*` (the same slope from 35 - 60 m).
  "Before" is the same build with `VIBE_NO_GROUND_LAYERS=1`.
- **The turf's tone is the old floor's** (`0.9 x mix(lo, hi, 0.75)` x the scan round its mean): the blades stand on
  the floor and take its hue at the foot (`scatter.frag sc_ground_colour`), so it was set by measurement on the
  pictures - bare floor mean 22 / 35 / 15 before, 23 / 38 / 15 after (of 255); the meadow with its blades: green mean
  72.0 -> 73.8, spread 44.3 -> 44.2, bright share 0.232 -> 0.242 (two runs of the old floor differ by as much).
- **Left / not good yet** (honest): (1) the rocky slope close up is still dominated by the loose stones of
  `terrain_rm_pebbles.glsl` (one rounded shape, many of them) and by the displacement's stipple on steep ground - the
  rock layer under them reads grey and mossy now but soft, with dark specks (the scan's moss clumps + the cavity shade);
  a 2K rock set and angular stone shapes are the next step. (2) No per-layer roughness: the ground has no specular
  term except when wet, though slots 43 / 45 carry roughness in the colour's alpha. (3) The layers' weights are rules
  (slope, the grass mask, noise), not a painted mask: no author can say "scree here". (4) Soil under trees and paths
  still use the one forest-floor scan. (5) Seen at 640 x 360 inside only; not seen in rain, snow, autumn, at night, in
  the white sandstone country, on the heath or at the beach (the layers stand back there by `getMaterial`'s own
  order, unchecked). (6) No textures were generated: the three sets needed were already in the tree.

## The ground close up, round 2: what limited its sharpness, the scans' grain, the stones (2026-12-09, agent "ground3")
The owner after round 1: the grass floor and the slope's foot are better, the ROCKY ground close up is still poor -
"blurry, noisy, stippled; the same rounded pebble repeated; rock reads soft with dark specks".
Everything below was measured at the owner's settings in a 1280 x 720 test window: ray reconstruction at render scale
0.5 = **640 x 360 inside**, the texture sampler's mip bias -2.00 (the log says both). His own window is larger; what is
said about that size is arithmetic, marked so. One hillside (36 .. 40, -544 .. -549 and the view from 0, -520), 14:00,
clear, summer. Numbers "of 255" are the mean absolute difference of two pictures in a rectangle; "fine contrast" is the
mean luminance step between pixels two apart (it cannot tell detail from noise). The comparisons of far ground and of the layers switched
off have the same run made twice beside them (the floor: 0.2 - 0.8 by region); the close-up numbers are single pairs
(two runs of one setting agreed to 0.05 in fine contrast wherever both were made).

**What limited the sharpness: the baked ground texture.** The same view on origin/main with the ground worked out per
pixel (`VIBE_TERRAIN_BAKE=0`) has 1.5 - 1.9 times the baked one's fine contrast (34.9 against 22.8, 31.5 against 16.4
at 1.8 m) and is plainly sharp - at about 1.9 ms in the ground pass against 0.4 (one reading each). So the scans are fine and the bake is
the limit, and per pixel is not to be had. Why (the code): a texel of the bake is a pixel of the frame at best
(`t0 = 0.0075 x height / 1.68`, at most 3.2 m), it is laid out from above (1 / n.y longer down a slope), and two levels
are blended; the frame's own pixels are jittered, gathered over time and read with a bias of two mips.
- NOT the limit: the sets' size (the rock and scree sets are 1K at 2.7 / 1.6 mm a texel, the soil 2K: sharp per pixel);
  the bake's block compression (`VIBE_GROUND_VT_RAW=1`: little to see - one picture, not measured); the terrain's own
  resolution setting (with the patch terrain the pass runs at the frame's size: "low-res targets 640x360 (100%)").
- Arithmetic, not seen: at twice this window `t0` is at its cap, level 0 (7.5 mm) serves to 3.2 m, and a pixel of the
  screen under the feet is 2 - 4 mm.
- **A worktree's build has no upscaler** unless `external/streamline`, `external/FidelityFX-SDK` and
  `external/FidelityFX-FSR2` are copied into it (git-ignored / submodules): it then draws 1280 x 720 inside with no
  bias - not what the owner plays. `[upscaler]` and `render_extent` in the log say which it was.

**Done** (`terrain_rm_main_ground.glsl` "THE SCANS' GRAIN", `terrain_rm_heightfield.glsl` `rm_gl_fix_*`,
`terrain_rm_shading_helpers.glsl` `rm_slope_proj`, `terrain_rm_pebbles.glsl` `peb_shape`; all of it under round 1's
switch `GND_LAYERS` except the stones' shape and number):
- **The scans' grain over the baked ground.** Within 30 m (rock, scree) and 9 m (earth, not under a lawn) a baked pixel
  reads its layer's scan once more and puts back what the baked texel could not hold: colour x (scan at the pixel's mip
  / scan at the baked texel's mip), the normal + the difference. Which layer: by the layers' own rules from the
  baked normal three levels up - the bake does not store its choice (its three pictures are full, and their layout was
  not to be changed). **The scree's rule is one function for the bake, the grain and the march (`rm_scree`, 2026-12-29).** The
  stony stretches (`stony_land.glsl`) had been added to the bake's copy only: there the bias was left out of the scree's taps and
  the grain laid the earth's or the rock's fine part over them - a grey mush where the photograph has stones. A new rule for
  where a layer lies goes into that function, or the ground loses its detail again. Measured against origin/main: fine contrast at 1.8 m 22.8 -> 27.9 and 16.4 -> 20.8, on the slope at 1.5 m
  16.8 -> 22.8; still 20 - 34 % under the per-pixel picture (part of that is the stones, which are fewer now).
- **The bias out of the bake, only where the grain is put back.** With the sampler's bias a baked texel read the scans
  two mips finer than it can hold. Taken out of every tap: 11 - 13 % less fine contrast at 1.8 m and visibly less
  speckle (layers off, same stones) - but all baked ground went softer, visibly when enlarged (13 % at 30 - 50 m, 9 % on
  the far hills). So it is taken out of three taps only (the rock layer, the scree layer, the earth scan's nearest band),
  for texels baked for up to 16 m (stone) / 6.5 m (earth, not under a lawn), with the layers on; the grain counts with
  the two levels a pixel really reads. Checked against origin/main: far hills 0.37 of 255 (floor 0.33), with the layers
  off 0.35; the slope at 30 - 50 m 0.22 with the layers off (floor 0.23) and 2.9 with them on (the layers' own reach:
  the level baked for 25.6 m), fine contrast 5.8 -> 6.0. In the hand-over view of the final build: far hills 0.51 and
  0.53 (floors 0.49, 0.48), the slope behind the 39 m point 3.8 (floor 0.25), fine contrast 7.1 -> 7.3. The bits of the bias are in the bake's key (`rm_perf.x`
  256 .. 2048) - a bake INPUT change, nothing of its structure.
- **Rock and scree on the slope's own plane** (`rm_slope_proj`): between the plane from above and the wall's two more, for
  slopes round 45 and round 60 degrees, turned to the side the slope faces (x or z). Since 2026-12-29 they go by the place on the map
  alone, drawn together 1.41 and 2 times down the slope (a stone comes out a fifth too long or short at most): with the height in the
  projection every bump of a few centimetres pulled the stones about. The slope they are chosen by is the land's over a metre
  (`g_slope_n`), never a pixel's own. The gravel along a brook's bank is laid by it too (it was laid from above: streaks down
  every steep bank).
  On ground of 45 - 55 degrees the stones are no longer drawn out down the slope (fine contrast there 26.1 -> 29.9).
- **The loose stones** (`peb_shape`): a broken piece - a tilted top and five faces of their own distance and pitch, the
  lowest is the surface, its slope constant on a facet - in place of a lens; fewer of the two larger sizes (0.10 + 0.55 d
  -> 0.05 + 0.38 d, 0.15 + 0.60 d -> 0.10 + 0.45 d); with the layers on their colour is the scree scan's grain in the rock
  layer's tone, a little lighter / darker / warmer / cooler by stone, no drawn veins. The water's bed keeps its rounded
  pebbles. The stones only add height (the black-stains rule holds by construction; no black patch in any picture). Their
  shadows were not touched. In every close-up rectangle measured the rocky ground is 2 - 9 % darker than before (which
  part does it was not taken apart).
- **Tried, measured, taken out again:** a rule for a baked texel several pixels wide and a finer repeat of the scan
  (both: no change over the floor - at 1 m and this size the scans are not enlarged at all); earth's grain only on
  gentle ground (little change; its reason did not hold); the bias out of every tap (the softening above); the slope's
  plane for the OLD rock scan, which reaches the horizon (every far slope another pattern, 8.8 of 255, no sharper).

**`VIBE_NO_GROUND_LAYERS=1` is no longer "the ground of before".** It switches off the layers, the grain and the bake's
mip change (checked: beyond the stones' reach it IS origin/main, 0.22 - 0.35 at floors of 0.23 - 0.33) - the stones keep
their new shapes. A "before" picture is made with a build of origin/main, as these were.

**Cost** (RTX 4080; 1280 x 720 window, 640 x 360 inside; `gpu-passes`, the log's last line; origin/main ac4a8146 -> this;
with plants on, as played; after each run no other game copy was found, but for one reading): the slope at 1.5 m `w_terrain_ground` 1.06 / 1.07 / 1.08 ->
1.22 / 1.22 / 1.22 ms, frame sum 4.70 / 4.70 / 4.72 -> 4.87 / 4.86 / 4.86; the rocky slope at 1.8 m 0.40 / 0.41 / 0.41 ->
0.50 / 0.48 / 0.50, sum 4.28 x 3 -> 4.37 / 4.38 / 4.37; the transition at 3.9 m 0.40 / 0.39 -> 0.49 / 0.47, sum 4.37 / 4.35 ->
4.47 / 4.46; the view to 39 m 0.56 / 0.57 -> 0.63 / 0.62, sum 4.38 x 2 -> 4.47 / 4.44. So +0.06 .. +0.15 ms in the ground
pass, +0.07 .. +0.16 in the frame in these four; the costliest view found, the same slope from 2.0 m (one reading):
0.99 -> 1.28 ms, sum 4.51 -> 4.81. **So +0.06 .. +0.29 ms in the ground pass, +0.07 .. +0.30 in the frame.** With grass and plants off (one reading each) the frame's sum rose by 0.07 .. 0.35 ms. **NOT measured at the owner's window**
(four times the pixels; a small test window is the rule): if the cost went with the pixels it would be 0.25 - 1.2 ms in
the ground pass there - over the 0.5 ms asked for on a steep slope close by. To be measured where he plays. (Where the
time goes was not taken apart: up to three layers a pixel, each two mips of colour and normal in up to three
anti-tiling cells.)

**Pictures** (`build/trshot/ground3_*`; every pair: left origin/main ac4a8146, right this round; made with a BUILD of
origin/main, not with the switch; `_bare_` = grass, plants and debris off; each run's log was checked for the full terrain
shader being in use before the picture; the distance is where the view ray meets the ground, from the log):
`ground3_rock_*` (the rocky slope from on it, looking down 30 degrees, 1.8 m: 36 62 -544), `ground3_face_*` (the 45 - 55
degree slope with a cliff's foot, 1.5 m: 39 67 -549 looking east), `ground3_face3_*` (the same slope from 2.0 m: 37.4 66 -549; the eye
stands on the slope, so it is not the 3 m asked for), `ground3_trans_*` (scree to turf, 3.9 m: 29 60
-545), `ground3_far_*` (from 0 55 -520 over a gully to the far hills, 39 m at the centre), `ground3_perpixel_ref_pair`
(left: origin/main with the ground worked out per pixel - the sharpness the bake costs; right: this round),
`ground3_release_pair` / `ground3_release_maps_pair` (item 7 below: without the ignored maps, origin/main against this
round; and this round with the maps against without).

**Not good yet / not done** (honest):
1. Still softer than the per-pixel ground (20 - 34 % less fine contrast at 1.8 m), and where the grain's guess of the
   layer is not the material's own choice the grain is another layer's: pale twig litter (the earth scan is a forest
   floor) where the per-pixel picture has dark moss. On a sunlit slope from 1 - 2 m it reads glassy in patches; earth's
   grain at the bake's 85 % took a little of it away, not all. A dry-soil scan for rocky slopes, or the layer stored in
   the bake, might cure it - neither was tried.
2. Steep ground: the rock's and scree's stones are no longer drawn out, the EARTH between them is still laid from above (in the bake and the grain)
   and streaks down the slope; the lawn's floor on a slope the same (left to round 1: a lawn rectangle differs by 3.3 of 255, from the
   stones and scree patches on it).
3. The hatched stipple: with the layers OFF a regular checkerboard of dark pixels shows in patches beside stones, on
   origin/main and here. Not found in two patches with the layers on, displacement on or off; its source was NOT found.
4. No per-layer roughness (point 5 of the list): not started.
5. No textures generated: the sets are sharp per pixel, the bake was the limit. No spend.
6. Cost not measured at the owner's window; nothing seen in rain, snow, at night, in the sandstone country, on the heath.
7. **A RELEASE DOES NOT LOOK LIKE THESE PICTURES - and did not before this round.** The ground sets' height,
   occlusion and roughness maps are git-ignored (`assets/**/*_Displacement*`, `*_AmbientOcclusion*`, `*_Roughness*`; the
   comment there, "engine only samples Color + NormalGL", is out of date: `load_terrain_pbr_overrides` reads all three),
   and `tools/release/stage.sh` ships `git ls-files assets` plus what the last release shipped. The staged v0.14.0 and
   v0.15.0 hold colour + normal only for all 14 sets (and the paving's tracked `_SSDM.png`): **31 maps, 47 MB, are in the
   owner's play tree and in neither of the two** (round 1's note that the releases carry the height maps does not hold for them). Without a
   height map the normal's alpha stays 255: every texel at full height - no height blend, no dark between stones, one
   even lift for the displacement - and the colour is not multiplied by the occlusion. Tried here with the 31 maps moved
   aside (`ground3_release_*`): in the rocky slope's view the near ground is 22 - 24 % brighter and flat, the scree
   closed, pale rock over more of the steep part - on origin/main and with this round alike; this round's gain holds there (fine contrast
   22.6 -> 26.6, 16.3 -> 20.3). To ship what the owner sees: `git add -f` the 31 files (the list was handed over with the
   patch). No asset was added by this round.


## The open ground close up: hummocks, cracks, holes, outcrops (2026-12-12, agent "ground")
The owner: "The ground terrain can we make it more detailed. Specially the green where there is no grass. More variation in
height on a small level. Cracks, holes, rocks etc." - "something the same" as the reference game.

**What the reference game does** (its compiled terrain shaders, notes outside the repo in `dev/cd-shaders/ground/REPORT.md`;
round 1 of "The ground close up" above has the long version): a region's ground is four scanned material layers (colour,
normal, material, HEIGHT map, all tiled at ~2 m) blended by weight x height (the higher wins over a narrow band), baked into a
clipmap round the camera; the winning layer's height goes into the G-buffer and the screen-space displacement pass moves the
pixels outward (no dense near mesh); placed stones and debris on top; decals for marks; a top-down capture of placed objects
for the far colour. Its fields are not one sheet: bare patches, ruts, stones and clods come from the layers and the placement
masks an artist paints.

**What ours lacked, found by looking first.** The owner plays beyond the home tile (1502, 1988). There the grass is the GPU
turf (`tuft_place.comp`: everywhere from 1.2 - 2.6 m over the water to 52 - 70 m) and the ground between its clumps had (1)
the wider world's turf colour (`terrain_rm_main_light.glsl` "Turf where the home tile's grass thins out and beyond"): an even,
saturated green at 85 % over everything - the bright smooth patches between the clumps in his pictures; (2) no relief of its
own - the displacement's height is the scans' stones (7 - 9 cm, forest floor) and nothing for the green; on the home tile the
height under a lawn is 0. Inside the home tile the lawn mask's presence (a 50 m noise gated at 0.40 - 0.55) leaves the same
green where no lawn grows. Nothing in the world was ever bare: no patch of earth, no hole, no rock in a field.

**Done** (`shaders/terrain_rm_ground_relief.glsl`, `shaders/ground_relief_cells.glsl`; called from
`terrain_rm_main_ground.glsl` "THE OPEN GROUND CLOSE UP" and `terrain_rm_main_light.glsl` after the wider world's turf colour
and at the end of the colour part; `tuft_place.comp` "THE OPEN GROUND'S BARE FEATURES"):
- **One height function by formula** (`gr_height`, no texture added, nothing new to ship): **hummocks** everywhere (three
  sizes, 2.2 m / 0.77 m / 0.27 m, up to ~5 cm - held low because the grass stands on the marched surface and is depth-tested
  against the raised one; their slope counts 2.6 times in the light, `kGrHumLight`, so a sward's rises and dips read under the
  sun), and **bare features**: worn earth (lying low, the silt scan's height and clods, the sod's edge 2 cm proud round it),
  dried mud (plates of a warped Voronoi 15 - 35 cm, cracks between, curled edges), mole hills (45 - 75 cm, 8 - 14 cm high, fresh
  dark earth), burrows (12 - 24 cm holes with the spoil banked round), outcrops (rock breaking the surface, 0.9 - 2.7 m, 4 - 13 cm
  proud, faceted with the loose stones' `peb_shape` at a larger size, more on slopes). Every feature fades out once it is
  under a few pixels / baked texels (`S.fpx`).
- **Where it goes**: into the displacement's height (`gnd_h`, so `ssdm_ground.frag` raises the pixels and the baked relief
  shadow `rm_bake_relief_shadow` shades them) - ONLY UPWARD, the RT shadow's rule (the base BLAS under the drawn surface: a
  burrow is the marched surface and the ground round it stands higher); into the lighting normal (three taps of the
  function, applied at the end of the colour part so `getMaterial`'s slope rules see the landscape, not the bumps); into the
  colour after the wider world's turf colour. All of it is worked out where the material is: in the baked ground texture
  (once per texel as the camera moves) and for the pixels worked out per frame. Height and normal to 40 m (`kGrReach`), the
  colour to 80 m (`kGrColReach`). Not on roads, highways and their verges, paving, sand, beaches, the heath, the quarry,
  cleared ground, steep faces (normal y < 0.5 - 0.65), the shore (1.2 - 2.6 m over the water, as the turf), not in the water
  build (`VIBE_WATER`: its SPIR-V is at the id limit).
- **The grass gives way on the bare features** (`grc_bare`, the same cells for terrain and placement): the placement drops
  that share of its tufts / turf / meadow candidates (a hashed share, so the edges fray) on mud, mole hills, round burrows and
  outcrops, two thirds of them on worn earth; out to 80 m, the cut fading from 55 m. So they are real bare spots, and the hue
  changes only where no clump stands: `grass_ground.glsl` (the blades' colour at their foot) needs nothing new.
- **Colour**: earth = the silt scan (slot 44, Ground083 - loaded already for the water's bed, all its maps tracked) as grain
  round its own mean in a brown loam tone a third of the way to the palette's dry earth (the reference's "scan under the
  land's colour"); mud pale grey-brown with the same grain, cracks dark; mole hills darker; outcrops the rock scan's light and
  dark (slot 45; not its moss's green) in the palette's rock tone, lichen in patches. On the green between the clumps:
  the hummocks' light and dark and the matted-grass scan's (slot 8, the lawn floor's) light and dark - brightness only.
- **Stones round the outcrops**: the debris' open-ground rule (`tuft_place.comp`) adds stones and pebbles in a ring round each
  outcrop's foot (to 2.4 radii) and none on the rock; streamed and culled with the grass's machinery as before.
- **Switches**: `VIBE_NO_GROUND_RELIEF=1` (scene `rm_perf.x` bit 4096, and placement `pc.misc.y` bit 2: the ground and the
  grass as before - "before" pictures were made with it); `VIBE_TEST_GROUND_RELIEF=1` (bit 8192) paints the features in false
  colours (worn earth yellow, mud blue, cracks dark blue, mole hills / burrows magenta, outcrops red). Both in the bake's key.
- **Test hooks added on the way**: `VIBE_TEST_VIEWS` takes a y under -9000 as "on the ground the CPU knows there, the eye 1.7 m
  up"; with `VIBE_SHOT_WAIT_FULL=1` the views' clock stands still while the full terrain shader compiles (the first run after
  a terrain shader change drew every view with the simple shader before).

**Cost** (RTX 4080, the owner's settings in a 1280 x 720 test window: DLSS at render scale 0.5, so 640 x 360 inside; 14:30,
clear; `gpu-passes` at the end of each held view, one reading each; "before" = the same build with `VIBE_NO_GROUND_RELIEF=1`,
no other game copy running): eight held views (standing, looking down, a slope, four close-ups, a rocky slope at home) -
frame sum 10.21 / 6.82 / 8.57 / 7.98 / 8.44 / 6.91 / 7.43 / 7.37 ms before, 10.10 / 6.75 / 8.32 / 7.77 / 8.21 / 6.88 / 7.26 /
7.08 after: no dearer anywhere, because the grass draws fewer blades on the bare spots (`w_scatter` -0.1 .. -0.3 ms). The
ground pass `w_terrain_ground`: the same within 0.04 ms in six views, -0.09 in one, **+0.17 looking straight down at the feet**
(0.75 -> 0.92: the ground there is worked out per pixel - footprints keep the bake away - and pays the three taps of the
height function). Placement `cull_plants`: within the runs' spread (0.22 - 0.37 both). **Walking** at 4 m/s (`VIBE_TEST_DOLLY`,
two readings each): `terrain_bake` 0.43 / 0.43 -> 0.45 / 0.42 (the bake's strips pay the features, unmeasurably),
`w_terrain_ground` 7.80 / 7.90 -> 8.00 / 8.00, sum 15.05 / 15.21 -> 15.24 / 15.30 (that walk ends on the highway, whose ground is
per pixel - the 8 ms is the highway's, before and after). **So: +0.0 .. +0.2 ms in the frame, nothing beyond 80 m.** NOT
measured at the owner's own window (four times these pixels inside): if the per-pixel part grew with the pixels it would be up
to +0.7 ms looking down at the feet, within the 1 ms asked for.

**Pictures** (`build/trshot/ground_*`; `_pair` = left before, right after, the same build with and without the switch; the
`_before` / `_after` stills beside them): `ground_stand_*` (the owner's spot 1502 1988 as he looks), `ground_down_*` (looking
down there), `ground_slope_*` (the slope with the pylon), `ground_molehill_*`, `ground_outcrop_*`, `ground_burrow_*`,
`ground_mud_*` (each from 2 - 3 m, placed with a perl copy of the cells), `ground_rockyslope_*` (home 36 -544: heath - the relief
keeps off it, the change there is the runs' noise), `ground_road_*` (the walk's end on the highway: the verges).

**Not good yet** (honest):
1. Mole hills read as flat brown patches from standing height: the displacement is turned down round the eye
   (`gnd_near_share`) and only the normal shades them there; a parallax march of the heap would give it its shape.
2. Dried mud is clean and regular - plates like paving stones, no fine second-order cracks, no curling shadows.
3. Outcrops are flat slabs with the rock scan's speckle; a little moss and soil round their foot would seat them better.
   Their number by eye only (6 % of 5 m cells on flat ground, more on slopes and in stony patches).
4. Hummocks under the turf stay low (~5 cm: the blades are depth-tested against the raised ground and would lose their
   roots); their relief is mostly light and dark (`kGrHumLight`), little real displacement.
5. Not seen: inside the home tile's lawn (the same code; one home view was heath), rain, snow, autumn, night, the sandstone
   country (excluded by rule), from the air beyond 80 m (no change by design), on the AMD PC.
6. Tests: no unit test of the cells (`ground_relief_cells.glsl` is GLSL only; a perl copy found the features for the pictures).


**Rules for who comes next**: anything that paints the ground's colour AFTER `terrain_rm_main_light.glsl`'s turf block must
also come after `gr_colour` or keep off its features; a new ground feature that clears grass goes into `grc_bare` (both sides
read it); the relief only raises the ground.

### The open ground close up, round 2: rocks as meshes, the turf on the hummocks, shapes round the eye (2026-12-12, agent "ground")
The owner said go on round 1's weak points (outcrops flat slabs, worn earth pale and flat, mole hills brown patches, mud
like paving, hummocks low). What changed:
- **Outcrops are rocks of the kit** (`vk_engine/places/objects.cpp` "THE OPEN GROUND'S OUTCROPS", `engine/ground_cells.h`,
  `tests/test_ground_cells.cpp` [ground_cells]). An object field (the engine's streamed instancing: 32 m cells within 200 m,
  filled on a worker, kinds with their levels of detail and ONE ray-tracing structure each, culled against the depth
  pyramid) of the main kit's boulders (`boulder_s1..4` for outcrops under 0.75 m radius, `_m1..4` to 1.15 m, `_l1 / _l3`
  beyond; LevelMesh level 0 and the piece's own bake via `rock_piece`), turned and scaled to the cell's outcrop, stood on the
  lowest ground under 0.8 of its radius and sunk a quarter to a half of its height. The C++ twin of the GLSL cells
  (`grc_outcrop`, KEEP IN STEP) finds the same rocks; the share is now asked at the 5 m cell's middle on both sides, so a
  threshold never cuts a rock. Kept off every road (`road_clear::on_road`), the places with a "rocks" layer, the shore's
  band (1.2 - 2.6 m over the water) and steep ground. The terrain draws only the COLLAR now (earth and moss, 2 cm proud,
  to 1.35 radii; the grass gap to 1.3), the paste (`ground_paste.glsl`, by the rock material) blends the mesh's foot into it,
  the debris' stone ring stays. The mid-size and large ones are solid for the walker. `VIBE_NO_OUTCROP_ROCKS=1`: collars
  without rocks.
- **The plants stand on the hummocks** (`ground_relief_cells.glsl grc_hummock / grc_ground_h`, `tuft_place.comp` lift):
  the clump's lift (whole turns of its yaw, 4 mm steps, `scatter.vert` - the raymarched ground's close relief) now adds the
  open ground's coarse height - hummocks, worn earth's level, mud's plates - with the relief's exclusions (steep, the shore,
  the heath); its finer hummocks fade at 6 mm a metre of distance, never later than the terrain's (sunk a little is unseen,
  floating is not). So the hummocks are taller (to ~7 cm: 3.4 + 2.4 + 1.2 cm at 2.2 m / 0.77 m / 0.27 m) without burying the
  turf's roots; their slope counts 2 times in the light (was 2.6). Debris lies on them too.
- **Shapes round the eye**: within 20 m `rm_patch_hit` (terrain_rm_heightfield.glsl) marches the view ray against the loose
  stones in the share the screen-space displacement leaves there (it moves pixels only along the view ray close by - its
  6-pixel smear limit, unchanged); the mole hills and burrows' rims (with the hummocks under them; no scan, no cracks, no outcrop) now join that
  march within 12 m (fading from 9 m), so a mole hill has an outline and hides what is behind it. COST RULE: `gr_march_begin`
  decides ONCE a pixel (at the hit and at the march's start) whether a mole hill or burrow can be met at all and does the
  exclusions there; `gr_march_step` is the slim height per step. Measured at 640 x 360 (`terrain_hit`): asked fully at every
  step (first try) up to +0.6 ms (0.38 -> 1.01 looking down at a burrow); gated but with worn earth marched too, still +0.30
  across a worn patch (0.31 -> 0.61) - so worn earth's clods and ruts are NOT marched (displacement and normal only).
  The displacement's near fade itself was NOT changed: it is shared with the cobbles' and stones' marches
  (`gnd_near_share`), whose shares must stay in step with it.
  **Dried mud's plates are marched from their formula only where the baked height is not** (2027-01-02, `mud`): that height holds them with
  every other layer. Marched twice - two crack patterns at each of 22 steps - they were 1.2 of the 3.5 ms `terrain_hit` took looking down on
  a stony ridge, and 0.14 looking ahead there; the picture is the same.
- **Worn earth**: darker loam; the silt scan's height, clods (2.4 + 1.2 cm, 15 cm and 6 cm), in about half the patches two
  ruts 1.5 m apart along a slow direction (`grc_rut`, shared: 3 cm deep, darker, damp, and the grass gives way in
  them, so the tracks read); the sod's edge 3 cm proud; the debris lays pebbles and
  grit on worn earth and mud (`tuft_place.comp` p_peb / p_grit).
- **Mole hills**: domes 52 - 80 cm across and 14 - 20 cm high (the turf here is ~25 cm; the displacement's cap is 20 cm),
  u^1.5, with clods and crumbs on them and spilt round the foot; dark crumbly earth in crumbs a centimetre or two, their tops
  lit (not the silt scan, which read as straw on them); the grass cleared to 1.6 - 2.1 radii.
- **Dried mud**: a coarse crack pattern (0.42 m) whose plates are split again by a fine one (0.17 m) where their number says
  so - plates of every size; cracks 1 - 2.6 cm wide on the coarse pattern, hairlines on the fine one; each plate tilted its
  own way (±1 cm) and its edge curled up 2 cm.

**Cost** (RTX 4080, the owner's settings in a 1280 x 720 window: 640 x 360 inside; two runs back to back, the same build,
`VIBE_NO_GROUND_RELIEF=1` against on = BOTH rounds together; ten held views, one reading each, `gpu-passes`): frame sums
5.19 / 3.45 / 4.54 / 3.98 / 4.26 / 3.28 / 4.18 / 3.89 / 5.11 / 5.33 ms off, 5.19 / 3.90 / 5.01 / 4.58 / 4.76 / 4.08 / 4.26 /
4.39 / 5.09 / 5.31 on (standing, down, slope, mole hill 2.5 m, outcrop 3 m, burrow looking down, mud, ruts, mole hill 6 m,
the home lawn). Standing and far views: no change (fewer blades pay for it). Close views: +0.45 .. +0.80 ms in the sum, of
which the passes that are the relief's: `terrain_hit` +0.0 .. +0.2 (the near march: 0.38 -> 0.58 looking down at a burrow),
`w_ssdm` up to +0.07, the rocks in the mesh passes 0.05 - 0.19, `w_scatter` +-0.1; the rest is the runs' own spread
(`fsr_taau` 0.59 - 0.76 and `w_begin` 0 / 0.17 between runs of the same build). So about +0.1 .. +0.3 ms a close view at
640 x 360 for both rounds. NOT measured at the owner's own window (4 x the pixels inside): the per-pixel parts would be up to
~+0.8 ms there in the closest views. The rocks' kinds are made once when the kit loads (10 kinds, 5 - 18 thousand triangles,
their levels of detail on the game thread: ~0.1 s that first frame; cached after).

**Pictures** (`build/trshot/ground2_*`, made by THIS round - the `ground2_grass/rock/trans/mid_bare` files are an older
agent's): `_pair` = left round 1's final picture of the same view (the new spots: everything off), right round 2:
`ground2_stand_*`, `_down_*`, `_slope_*`, `_molehill_*` (2.5 m), `_molehill6m_*`, `_outcrop_*`, `_burrow_*`, `_mud_*`,
`_ruts_*`, `_lawn_*` (home 136 -632: the lawn under a pine - nothing broken), `ground2_nightrain_0..3` (22:30, rain: the
standing view, the outcrop, the mole hill, the lawn - dark as it should be, the lamp-lit patch as by day, no artefact).


**Not good yet** (honest): (1) From 6 m a mole hill is still mostly hidden by this field's 25 cm turf (the displacement's cap is 20 cm). (2) The ruts
read as bands of earth through a worn patch, not yet as two wheel tracks one follows. (3) The rocks are the kit's water-worn
boulders - round; angular field stones would suit a meadow better (a Blender set of its own: not made). (4) Worn earth's
clods and ruts are not marched round the eye (cost), only displaced and lit. (5) The terrain draws an outcrop's collar from
the GLSL cells even where the CPU kept the rock off (a place with a "rocks" layer): a ring of earth with no rock. (6) Night /
rain only looked at, not measured; nothing seen in snow, autumn, the sandstone country. (7) The test runs showed that the
hit pass's pipeline can still be compiling when `VIBE_SHOT_WAIT_FULL` let the views start (one run's pictures had the plain
march): the views' clock now also waits for `terrain_water_pass_ready` (at most 30 000 frames).


### The open ground close up, round 3: the rock's relief, marched round the eye (2026-12-12, agent "ground")
The owner: "make the terrain details, like rocky places where there is no grass much more high detailed. maybe some
displacement techniques. just like the cobblestone. so we see relief".

**How the cobbles get theirs** (and the loose stones, and since round 2 the mole hills): within 20 m `rm_patch_hit`
(`terrain_rm_heightfield.glsl`) follows the view ray down into the height field in the share the screen-space displacement
leaves there (`gnd_near_share` - close by it moves pixels only along the view ray, else they smear): the stones hide what lies
behind them and get outlines. Further off the displacement raises the pixels by the material's height (`gnd_h`), the baked
relief shadow (`rm_bake_relief_shadow`) shades it.

**Done**:
- (Since 2026-12-30 replaced by one march for all ground, "The ground's relief round the eye" at the end of this file.)
  **The rock's and scree's scans in that march** (`terrain_rm_ground_relief.glsl rk_march_begin / rk_march_step`, called from
  `rm_patch_hit`): where the ground layers show rock (by the slope) or scree (patches in the band between turf and rock) - the
  same rules as `terrain_rm_main_ground.glsl` "GROUND LAYERS" - the march reads that layer's own height map (slots 45 / 43,
  through the anti-tiling `rm_at`, laid on the slope's plane as the layer is: `rm_slope_proj`), within 9 m (fading from 6.5 m),
  6 cm deep from 0.3 of the scan's height, one mip coarser than the pixel. `rk_march_begin` decides once a pixel (layer,
  share, mip, plane); each step is one anti-tiled read. Where it is marched, the stones' march uses a window of 9 cm of height
  (not 17) and 14 steps (a stone taller than 9 cm there is cut flat). On faces steeper than ~50 degrees it is not marched.
  The heath's rocky slope is included (round 1's exclusion of the heath was the open ground's features only).
  Tried on 2026-12-30 and dropped: working the scan's place out at the march's two ends only and going straight between them, the bend of
  the anti-tiling cells' borders with it. The same picture, but the hit pass was 0.05 - 0.17 ms SLOWER (three places, two pairs of runs): a step
  works that bend out only near a border (`scanNeedsWarp`) and seldom pays it, while the two ends always did, and kept eight more numbers alive through the loop.
- **A little more displacement on rock and scree** (`gnd_scan_relief`, one formula for the displacement's height): up to
  11 cm from 0.3 of the scan (was 7 - 9 cm from 0.4) on moderate rocky ground; steep faces (rock share over 0.7) as before.
- `VIBE_NO_ROCK_RELIEF=1` (scene `rm_perf.x` bit 16384, in the bake's key): round 2's rock.
- `VIBE_SHOT_WAIT_FULL` now also holds the run's frame count while the hit pass's pipeline compiles (a run ended before its
  views began; `vk_engine.cpp`, capped at 30 000 frames like the views' wait).

**What was tried and taken out** (all at the heath's rocky face, home 39 -549, 45 - 55 degrees, from 1.5 m):
- 15 cm of displacement from 0.22 of the scan, deepest on the steepest rock: the face smeared into blocks (the displacement
  moves pixels, most where the ground stands up).
- 12 cm marched at the pixel's own mip: blocks and steps from pixel to pixel - the scan's grain under the march's ~10 cm
  steps; then the scan was read at the march's point instead of on the surface under it, which on a face's own plane slides
  the scan along the ray (fixed: the step is put on the plane through the hit).
- Marched on faces steeper than ~50 degrees at all: the relief's risers stretch one column of the scan over many pixels -
  streaks. So the march stops there (ny 0.58 - 0.70) and steep faces keep the displacement alone.

**Cost** (RTX 4080, the owner's settings in a 1280 x 720 window: 640 x 360 inside; the same build with
`VIBE_NO_ROCK_RELIEF=1` and without, one reading a view): `terrain_hit` rocky slope 0.35 -> 0.58 / 0.33 -> 0.53 ms
(standing / looking down), scree 0.36 -> 0.55 / 0.34 -> 0.52, heath stone 0.37 -> 0.61 / 0.37 -> 0.65, quarry edge and
stony verge unchanged (0.38 / 0.33, 0.26 / 0.40 both); the ground pass and the displacement unchanged within their spread. So
+0.18 .. +0.28 ms at 640 x 360 in close rocky views. NOT measured at the owner's own window: with four times the pixels
inside that would be about +0.7 .. +1.1 ms - at or over the 0.7 ms asked for. If it is too much: the march's reach (9 m,
`rk_march_begin`) and its 14 steps are the knobs; `VIBE_NO_ROCK_RELIEF=1` is the round without it.

**Pictures** (`build/trshot/ground3_<spot>_<stand|down>_*`; `_pair` = left `VIBE_NO_ROCK_RELIEF=1`, right this round; the
`ground3_rock/face/trans/far/...` files are an older agent's): `rockyslope` (home 36 -544, in shade at 14:30), `scree` (home 29
-545 - grass and a round-2 boulder: no scree there after all), `quarryedge` (-597 435, into the pit), `stonyverge` (the coast
highway's verge at 1499 2122), `heathstone` (the heath's rocky face, home 39 -549 - the clearest: the stones and ledges
looking down from 1.5 m stand out with outlines).


**Not good yet** (honest): (1) The gain is modest and only on moderate rocky ground (about 30 - 50 degrees) within 9 m: steep faces keep round 2's look
(marched they streaked). (2) The quarry's walls and benches are meshes of the quarry package and its rim's drop a steep face:
unchanged. The highway's stony verge is its own material (`hw_stone`): unchanged - neither is a rock layer. (3) The sandstone
country was not looked at. (4) A stone taller than 9 cm on marched rock is cut flat at that height. (5) Cost at the owner's
own window may be over the 0.7 ms (see above). (6) Two of the five spots were poor choices (the rocky slope in shade, the
"scree" spot grass) and eight runs did not leave room to find better ones.

### The open ground close up, round 4: the rocky ground's relief as geometry, loose kit stones (2026-12-12, agent "ground")
The owner: rocky ground needs real relief like the cobblestones, as geometry near the player rather than marching.

**What the reference game does** (as far as its shipped shaders show): a finely tessellated ground near the camera,
displaced by the layer's height map, with scattered rock meshes on top; the light and shadows then follow real geometry.

**Done**:
- **Finer patches where the ground is rocky** (`state/terrain_patches.h`, `terrain/terrain_patches.cpp`): the patch quadtree
  has three levels below the old finest (vertex spacing 3.1, 6.25 and 12.5 cm; `kSpacing0` 0.03125, `kLevels` 11, the old
  finest is `kOldFinest` 3). A node splits into them only where its own height range (less the bounds' margin) is over half
  its size - steep ground - so flat grass and fields keep the old mesh. The same split rule by distance (`kSplit`), so
  the finest ring is a few metres round the eye; the levels are snapped to the world grid (no swimming).
- **The displacement in the height** (`shaders/terrain_geo_disp.glsl`, `rm_patch_height` in `terrain_rm_heightfield.glsl`):
  within 16 m (fading from 10 m) on rocky ground (the rock weight from the bake's coarse normal, the same rule as the ground
  layers) the patch height is raised by the BAKED displacement height (`u_bake_a.a` - the rock / scree scans laid on the
  slope's plane, already matching the baked colour and normal) x `kGeoAmp` 1.4: up to ~15 cm. Up only (RT shadow rule). The
  patch vertex shader reads the bake (bindings 46 - 48 now visible to the vertex stage; the bake's barriers include the vertex
  stage; the bake runs before the patch depth pass in `frame.cpp`), at no finer level than its vertex spacing
  (`g_geo_lmin`). The hit pass snaps to the same height, so the mesh, the hit and the pixel agree; no seam: it is one
  height function, faded to 0 before the mesh's coarser levels.
- Where the relief is geometry, the screen-space displacement steps back (`terrain_rm_main_ground.glsl`) and round 3's rock
  march too (`rm_patch_hit`); the baked relief shadow is scaled by `kGeoAmp` (`terrain_rm_main_light.glsl`).
- **Loose kit stones on rocky ground** (`objects.cpp`, in the outcrops' layer): on slopes of ~30 - 65 degrees, 2 - 8 a
  5 m cell (more on steeper ground and in patches), 8 - 40 cm across, 40 - 55 % sunk, the rock kit's small pieces; off roads,
  the "rocks" places and the shore band; streamed with the outcrops (32 m cells, LODs, in the TLAS: they cast RT shadows).
- **OFF by default since round 5** (the coordinator: spiky melted streaks, worse than round 3): `VIBE_GROUND_GEO=1` turns it on (scene `rm_perf.x` bit 32768; `VIBE_NO_GROUND_RELIEF=1` keeps it off). Off = round 3 (no finer patches,
  no displacement). The stones are not behind it.

**Cost** (RTX 4080, the owner's settings in a 1280 x 720 window - his own latest play log shows that window too, so this is
his size: 640 x 360 inside; on/off runs back to back, one average a view): `terrain_patches` +0.3 .. +0.6 ms (0.4 -> 0.8 .. 1.1),
the ground and hit passes within their spread; frame sum +0.2 .. +0.85 ms in close rocky views. Flat ground unchanged.

**Pictures** (`build/trshot/ground4_<spot>_pair.png`, left without the geometry, right with it): `rockyslope` (home 269
328, sunlit, ~50 degrees, standing / `_down` looking down / `_downhill`), `heathstone` (home 39 -549, standing / `_down`).

**Not good yet** (honest): (1) It does NOT look like the cobblestones. There is more shape (ledges and stones stand out, the
outline at grazing angles is bumpy) but the colour is the bake's top-down texture, so on the relief's risers it stretches into
streaks - the "melted" look; the cobbles are separate rounded shapes with their own outlines and do not have this. A real fix
needs the colour from the slope's plane at the undisplaced point, or stones as separate meshes (as the loose stones are).
(2) No relief on faces over ~53 degrees: the bake has no texels there (its use flag), so no height to displace by. (3) The
TLAS still has the base BLAS: the bumps cast no RT shadows of their own (the baked relief shadow covers part). (4) The CPU
height (people, cars, placement) does not know the bumps (at most ~15 cm). (5) The sandstone country and the quarry's floor are
flat stony ground, not rock by slope: no geometry there; the quarry's walls are the quarry package's meshes; the highway's
stony verge is its own material - all unchanged. (6) Several spots picked from the height dump were in shade at 14:30.

### The open ground close up, round 5: the geometry's shape, sides and steep faces - still opt-in (2026-12-12, agent "ground")
The coordinator, on `ground4_rockyslope_pair.png`: the right side is worse than the left - spiky melted streaks. Round 4's
geometry went OFF by default at once (`557ed9f3`; `VIBE_GROUND_GEO=1` turns it on). Then (`shaders/terrain_geo_disp.glsl`):
- **Shape**: the bake's height is read no finer than 3 cm texels (or two vertex spacings / the pixel), amplitude 1.0 x (was
  1.4), and a soft minimum with the same height 4x coarser + 0.3 (`rm_geo_smin`, `kGeoSlack`): narrow peaks are rounded off,
  wider stones and ledges keep their height. Round 4 read single 7.5 - 15 mm texels under 3 cm vertices: needles.
- **Sides of the bumps** (`terrain_rm_main_ground.glsl`, after `rm_bake_fetch`): where the displaced surface turns away from
  the slope (the displacement's slope from two more height reads, against `rm_bake_macro_n`) the rock layer (slot 45) is laid
  on the plane of the SIDE (`rm_slope_proj` by that normal) in the baked tone (`rm_geo_bake_tone`), with that normal.
- **Faces over ~53 degrees** (where the bake has no texels): the rock layer's own height map, laid on the slope's plane as the
  ground pass lays its colour (`rm_geo_rock_at`, same scale and shift as "GROUND LAYERS"), read at the displaced point (one
  fixed-point step), shaped the same way, raised by 1 / ny so it stands up to 10 cm out of the face (`kGeoFaceAmp`); the
  landscape's normal from `meshNormal`. The ground pass's screen-space displacement steps back there too.
- `rm_slope_proj` / `rm_slope_turn` moved unchanged from `terrain_rm_shading_helpers.glsl` to `road_at.glsl` (the patch
  vertex shader needs them).
- **Compiler limit**: with the relief in `rm_patch_height` in every variant the ground pass's big variants ran glslc's
  optimiser out of SPIR-V ids ("ID overflow"; the height function is inlined at each of its many calls). So `rm_patch_height`
  adds the relief only where the geometry is placed - `RM_GEO_HEIGHT`: the patch vertex shader and the hit pass; the ground pass
  reads the point the hit pass found and uses `rm_geo_disp_bake` for the sides alone.
- `VIBE_TEST_GROUND_RELIEF=1` (debug colours) now also shows the geometry's share (green) and the re-laid sides (red).
- **RT shadows of the bumps: not done.** The near patch is not in the TLAS. A per-frame BLAS for the finest ring (some 10^5
  triangles, rebuilt as the eye moves) plus its instance would cost more than the whole budget here; the baked relief shadow
  and the hit pass's own shadow march remain what shades the relief.

**Cost** (RTX 4080, the owner's size - 1280 x 720 window, 640 x 360 inside; on / off back to back): `terrain_patches` +0.4 ..
+0.6 ms, `terrain_hit` +0.0 .. +0.4 (the faces' path), the ground pass +0.0 .. +0.37; frame +0.2 .. +1.2 ms in close rocky views
- over the 1 ms asked for at the heath and on a steep face. The cobbles' view: +0.4 (the finer patches split on any steep
node, the castle's bank included).

**Judged against the cobblestones** (`build/trshot/ground5_cobbles_vs_rock_pair.png`: the castle lake's cobbles, left, and
the rocky slope with this round on, right): NOT like them. The cobbles are separate rounded stones with clean outlines and
their own shading; the rocky slope is still a smeared, streaky surface with or without the geometry. The pairs
(`ground5_rockyslope_pair`, `_down_pair`, `ground5_heathstone_pair`; left round 3, right this round) show fewer needles than
round 4 but nothing clearly better than round 3: the debug picture (`ground5_rockyslope_debug.png`) shows why - on this ~50
degree slope the bake's geometry covers only thin bands (green; the bake stops at ~53 degrees) and few sides needed re-laying
(red); the streaks on both sides come from the steep-slope handling round 3 already had (the hit pass's mesh / formula snap on
faces, `g_patch_steep`, and the old basalt scan's two projections), which this geometry does not touch. **So it stays OFF by
default** (`VIBE_GROUND_GEO=1` to try it). The faces' path could not be judged: the sun-facing faces picked from the height
dump were in shade at 14:30 as well.

**What would get the cobblestone look** (not started): the streaks are the first thing - the steep faces' colour laid along
the face instead of snapped from above, in the steep-slope path itself; then the relief as separate stones (meshes like the
loose kit stones, which do read as stones) rather than a displaced scan.

### The open ground close up, round 6: the streaks' source, stones as meshes (2026-12-13, agent "ground")
`VIBE_GROUND_GEO` stays off. **Where the streaks came from** (found, not guessed): the same views with `VIBE_NO_SSDM=1` kept
them (not the displacement); the path debug view (`VIBE_RM_SKIP=134217728`: red = shaded per pixel, plain = read from the baked
ground texture; `build/trshot/ground6_heathbank_pathdebug.png`) showed them exactly where the BAKE was used on steep ground.
The bake is a picture from above: down a slope it has 1 / ny too few texels, and on 40 - 53 degree rocky ground its rock and
scree came out smeared and streaked down the fall line; the per-pixel path next to it, which lays the layers on the slope's own
planes (`rm_slope_proj`), was clean.

**Done** (all behind one switch, `VIBE_OLD_STEEP_DETAIL=1` = as before; scene `rm_perf.x` bit 65536, in the bake's key):
- **The near bake leaves steep rocky ground to the per-pixel path** (`terrain_raymarch.frag`, VIBE_BAKE: `use_ny`): the levels
  with texels under 10 cm use a texel only where the landscape is flatter than ~44 degrees (ny 0.72; was 53 degrees, ny 0.6);
  further levels as before (their texels are small on the screen).
- **In the per-pixel path, nothing laid from above on steep ground** (`terrain_rm_shading_helpers.glsl calcNormal`): the close
  relief (`rm_ground_detail`), the pebbles' slope and the micro-bump are 2D patterns read from above; they fade out with the
  landscape's steepness (`kf`, full to ~41 degrees, none from ~63) and the rock / scree layers' normal maps carry the detail
  there. `terrain_rm_main_ground.glsl`: the old rock scan (`kRock`) within 40 m on the slope's planes (the same two samples,
  their planes from `rm_slope_proj` - a third call site made glslc's optimiser crash in the water variant); the "fine layer
  under the camera" (soil from above) fades out on slopes.
- **Stones on rocky ground as meshes** (`objects.cpp` "STONES ON ROCKY GROUND", a layer of its own: 16 m cells within 70 m):
  clusters of the rock kit's small boulders plus `river_slab1` / `river_block1` (flat and angular), 8 - 60 cm across (bigger in
  the middle), a third to a half sunk, with soil between; a cluster per 2 m cell by chance - on rock and scree by the slope
  (from ~30 degrees), on the open ground's stony patches, more in 9 m patches. They stand on the ground AS DRAWN (the close
  relief's CPU twin `raymarch_ground_relief` + 2 cm; round 4's stood on the base height and sank out of sight).
  Replaces round 4's sparse stones. `VIBE_NO_ROCK_STONES=1`: none.

**Cost** (RTX 4080, the owner's size: 1280 x 720 window, 640 x 360 inside; this round against `VIBE_OLD_STEEP_DETAIL=1
VIBE_NO_ROCK_STONES=1` at the same views): the ground pass +0.4 .. +0.9 ms where steep rocky ground fills the view (more pixels
per pixel instead of baked), the stones +0.03 ms (object pass); frame +0.43 .. +0.86 ms in close rocky views, 0 on the cobbles.

**Pictures** (`build/trshot/ground6_<spot>_pair.png`, left before, right this round; a fixed test sun: `day_night_enabled = 0`,
`sun_yaw_deg = -67`, `sun_pitch_deg = 50` - the sun's direction is (sin yaw, ., cos yaw), so it faces west-facing slopes):
`heathbank` (home 39 -549, the heath's rocky bank, standing / `_down`), `rockyslope` (home 269 328, standing / `_down`),
`cobbles_vs_heathbank` (the castle lake's cobbles, left, and the heath bank this round, right).

**Honest judgement**: the heath bank is clearly better - the streaks are gone, the rock and moss lie along the face. The rocky
slope at 269 328 is sharper but not prettier: the smears are gone, and with them the baked scree's rounded stones that showed
between the smears; per pixel it is brown earth with many small sharp flecks. The new stones are too few and too small to change
the look from standing height; up close some read as pale angular shards rather than stones. It does NOT look like the
cobblestones yet: the cobbles are a continuous pavement of clean rounded shapes; rocky ground here is a texture with a few
meshes on it.

**Next, if wanted**: (1) why the per-pixel scree looks noisier than the baked one at the same place (mip / sharpening of the
scree layer per pixel vs the bake's `RM_BAKE_FIX_S`) - a like-for-like check with `VIBE_RM_SKIP` 262400 (albedo) on both
paths; (2) the stones' own material at small scale (the kit's bake scaled down 10 x reads glassy); (3) denser clusters where the
scree layer shows, matched to its colour.


### The open ground close up, round 7: the stone carpet (2026-12-13, agent "stones2")
The owner, again: "rocky places where there is no grass much more high detailed ... so we see relief" - like the cobbles.
Rounds 1 - 6 put the relief into the ground's own surface (marching, displacement, a fine mesh, a few CPU kit stones) and
none read as stones. The cobbles do because they are a continuous carpet of distinct shapes with clean outlines, lighter
than their joints, with contact shade. So rocky ground now gets a carpet of real stones, placed on the GPU like the grass.

**Done** (`engine/stone_carpet.h` - rules and meshes, C++ twin, tests `[stone_carpet]`; `shaders/stone_carpet.glsl` - the
same rules for the GPU; `tuft_place.comp carpet_place`; `plant_gpu.cpp` kind 13, species 37..44; `scatter.vert/.frag` part
40; `tuft_shadow.vert`; `clutter_shadow.cpp`):
- **Placement** (kind 13 of the GPU grass pass, `P_CAP.w` 9): the grass's world-fixed candidates (R2 points in 20 m cells,
  every choice a PCG hash of the candidate: the same stones every frame, nothing swims), 300 a square metre within 30 m.
  Each draws its size from a power law (2 - 30 cm, p ~ s^-2.2: many pebbles, few big stones) and is dropped BEFORE it
  reads the ground when it would be narrower than 6 output pixels - so pebbles lie round the feet only and the big stones
  reach 30 m; a stone near that limit (and over the last 20 % of the range) sinks into the ground instead of popping.
  Then the ground's material rule keeps a share (`weight`: rock by the slope and the scree's patches - the terrain's own
  "GROUND LAYERS" rule, same noise -, the stony high ground over ~62 m, the sandstone country, a ring round each outcrop of
  the open ground), times clumps 1 - 2 m across. Faces steeper than ~70 degrees hold none; 55 - 70 degrees the stones are
  knobs let deep into the face. None where the near-field bake's alpha is 0 (roads, verges, paving, buildings, decks),
  none on the home tile's hard ground (the rules picture's third byte, new: buildings and the road - `scatter.cpp`), none
  within 25 cm of the water, fewer within 1.2 m of a cut-out edge (the verge gravel is the debris'), none under a car or
  the summer snow; winter's cover takes the small ones. Each stone: one of eight meshes, turned, tilted onto the slope
  (+-10 degrees its own way), 13 - 52 % of its height in the ground (small ones less), lifted by the close relief as the
  debris is. LOD by width on the screen: over 40 px level 0, over 12 px level 1.
- **The meshes**: eight field stones made by rule (`make_stone`): a cube-sphere pushed out to an ellipsoid (flattened,
  a little long) broken by 9 - 12 planes (six angular ones, sharp corners) or 6 - 8 (two weathered, rounded), roughened by
  3D noise; 768 / 192 / 48 triangles, one outline at every level; 1 m across, `uv.y` = half the height.
- **Material** (`scatter.frag` "THE STONE CARPET"): the rock scan (slot 45) laid three ways in the world at 4.5 a metre, its
  grain at half strength and its normal map (a stone's worth of grain, not a boulder texture shrunk - the kit stones read
  glassy that way); the tone of the baked ground under the stone, greyer and x1.3 lighter (lighter than its joints, as the
  cobbles - the baked floor itself made brown blobs on the quarry's pale floor: tried, taken out), the sandstone country's
  cream there; moss on the tops where the place is damp and low; the foot in the soil with a crease and the lower part
  shaded toward the ground (both fade out once a stone is a few pixels - far off they made dark dots); wet and glossy in
  rain (`ripple_info.z`). Shadows: in the near clutter map (levels 0 - 1).
- **The grass gives way** where the stones lie thick (the same rule x clumps, a hashed share, fading 30 - 45 m), only while
  the carpet is drawn (`pc.misc.w` 3).
- **Switches / hooks**: `VIBE_NO_STONE_CARPET=1` (none - the "before" pictures); it also follows the `ground_debris` setting.
  `VIBE_TEST_STONE_CARPET=1` stones on all ground (the placement without the material rule), `=2` the same in the baked
  ground's colour (red = not read); `VIBE_TEST_DEBRIS=1` paints them magenta; `VIBE_PLANT_SKIP` bit 512 leaves them out;
  `VIBE_FIND_STONY=<x>,<z>,<r>` logs the stoniest scree / rock / level spots by the same rule.

**Cost** (RTX 4080, the owner's settings in a 1280 x 720 window, render scale 0.5 = 640 x 360 inside, DLSS; the fixed test
sun of round 6; carpet off / on in two runs of the same build, the mean of the last four `gpu-passes` readings of each held
view): frame sum heath bank 6.77 / 6.86, looking down 6.22 / 6.61, rocky slope 6.11 / 5.74 (noise), looking down 5.20 /
5.24, cobbles 5.87 / 5.92, quarry floor 5.22 / 5.61, sandstone plateau 5.04 / 5.30, scree 5.99 / 5.94, looking down 5.49 /
5.43, stony level 4.80 / 5.00 ms. The passes that are the carpet's: the placement in `cull_plants` +0.06 .. +0.08 ms, the
stones in `w_scatter` +0.08 .. +0.28 ms. So at most ~0.4 ms in a close rocky view.

**Pictures** (`build/trshot/stones_<spot>_pair.png`, left off, right on; `stones_cobbles_vs_scree_pair.png` the castle lake's
cobbles beside the scree): `heathbank` / `_down` (home 39 -549), `rockyslope` / `_down` (269 328), `scree` / `_down` (401
539, a sunlit 48 degree scree slope found with `VIBE_FIND_STONY`), `stonylevel` (-484 344), `quarry` (-560 430, the floor),
`sandstone` (-400 520), `cobbles` (unchanged, as it should be).

**Honest judgement**: the scree, the rocky slope and the stony ground by the quarry are clearly better: separate angular
stones with outlines, contact shadows and soil between - from standing height the ground reads as stones, which no round
before managed. Against the cobbles it is the same kind of picture now (distinct shapes on a darker ground), but looser and
more irregular, as scree should be. Not good yet: (1) the heath bank's face (60 - 70 degrees) is unchanged - too steep for
loose stones, the carpet adds only a few knobs; (2) the big stones' grain still shows the rock scan's lichen blotches a
little (camouflage-like); (3) the quarry's floor is perhaps too strewn for a working pit; (4) no contact darkening baked
into the ground pass round each stone (only the stone's own crease and its sun shadow); (5) the stones stand on the 9-octave
height (as the debris), so on rough ground a small one can sink into or sit a centimetre over the drawn relief; (6) not
seen: night, rain, snow, beyond the home tile, the AMD PC; not in the TLAS (no RT shadows/AO of their own); no collisions.


### The stone carpet, round 2: never over the drawn ground, shadows, the ground round a stone (2026-12-13, agent "stones2")
The owner, playing 75150c7b by the coast highway's bridge east of the mall (1494.6, 1674.2): "some stone pebbles are
floating in the air" - and "make sure pebbles are casting and receiving shadows. make them blend better with nature".

**Why they floated** (round 1's own pictures, `VIBE_STONE_CARPET_R1=1` against round 2 at his spot): the hard pieces on
the ground - the carpet's stones and the GPU debris' pebbles, grit and stones (which share the rule) - were LIFTED by
things the drawn ground near the eye does not have: (1) the open ground's hummocks (`grc_ground_h`, up to ~7 cm): the
terrain raises those by screen-space displacement only, and that steps back round the eye; (2) the whole close relief
(0.045 - 0.2 m) beside a highway, where `rm_ground_detail` keeps none on the asphalt and verge and half on the graded shelf
to ~15 m out; (3) the height samples 1 m apart: their straight line runs over the toe of a cut, a fill, a ditch or a
bank by up to a third of a metre; (4) round 1's extra 3 cm on rocky ground. And (5) round 1's "stony high ground" from
62 m put the carpet on the green meadows round the mall (68 - 74 m), where a stone on turf with nothing round it reads
as laid on top.
**Fix** (`tuft_place.comp`): `carpet_ground` - per axis the lower of the samples' line and the two slopes carried in from
either side (exact in a hollow's kink, the line on a crest, never over the drawn ground: `scarpet::kink`, tested);
`carpet_relief_keep` - the relief's lift only where the drawn ground has it (the near-field bake's cut-outs scanned to
16 m: none at a cut's edge, half to ~12 m; the station's and the castle car park's boxes as `rm_ground_detail`); a
centimetre of margin; no hummock lift. The 3 cm stay on rock and scree only (the scans' relief IS marched there within
9 m - without them the pebbles went under). The same for the debris' pebbles, grit and stones (twigs, leaves, needles,
cones and litter lie as before). The stony high ground starts at 75 m (over the grass's line), the outcrops' ring is
weaker (0.45). `VIBE_STONE_CARPET_R1=1`: round 1's heights, to compare.
**Checked at the places** (no stones on paving, floors, footways, in buildings - the near-field bake's alpha and the rules
picture's hard byte keep them off): the tow yard, the service station, the castle lane's car park, the works depot, the
airfield's apron, the tower / hospital - none on any of them (`stones2_places_*`).

**Shadows**: the stones cast into BOTH small-caster maps now, every level of detail (round 1: the near map only, not the
smallest on the screen) - each map only the stones over 2.5 of its texels (2 cm in the 16 m map, 8 cm in the 64 m map:
`tuft_shadow.vert`); the screen-space contact shadow toward the sun already caught the pebbles. Receiving: material 1 in
the deferred pass - the ray-traced sun shadow (trees, buildings, the player), the small casters' maps, the sky.
**The ground round a stone** (`shaders/ground_contact_ao.glsl`, called in `deferred_lighting.frag`): a ground pixel within
30 m looks at 8 taps of the depth picture in a 16 cm disc and takes the share of its hemisphere that solid meshes'
pixels hold (material 1, not foliage - the grass and the ground's own relief do not count): that darkens the occlusion
and, half of it, the soil's colour - a soft shade round every stone's foot, pebbles too. `VIBE_NO_GROUND_CONTACT_AO=1`
(rm_perf bit 131072): off.
**The ground under a car** (2026-12-14, agent "carao"; the owner: "in shade a parked car's road is as light as next to
it"). Cause: in shade the ground's light is the sky's and the bounce's, and none of the rays that make it met a car - the
objects' occlusion rays within 18 m reach only `ao_radius` (0.1 m; a car's floor is 0.2 - 0.4 m up), the bounce rays
(deferred 0x04, the raymarched ground's 0x10) leave a standing car out (its body is 0x03, `rt.cpp` "PARKED NPC CARS"),
and the bounce cache's cells (0.5 m and up, coarser with distance) are larger than the shade. Fix, ray traced: (1)
`deferred_lighting.frag` `near_occ`: up-facing surfaces (Ng.y 0.55 - 0.8 ramp) within 45 m, not the ground (material 3),
leaves or people, send four 1.5 m rays, mask 0x02 (cars standing and moving, crates, bags, walls - not the ground's BLAS),
the far occlusion rays' directions, fading out 18 - 45 m where those (`dl_vis.glsl`) take over. It multiplies the
ambient term, the sky's reflection (spec_ambient: on dull asphalt in shade as large a share as the ambient term - measured
with the debug view) and 0.85 of the bounce light (a mesh road's bounce estimate in full) - never the sun: it is kept out of `ao`,
which a mesh road applies to its whole pixel (a first try put it into `ao` and darkened sunlit asphalt beside cars).
Traced in the lighting pass, not the visibility pass: `light_vis`' pictures have no free channel. (2) The raymarched
ground (`terrain_rm_main_light.glsl` `ao_rt`, `terrain_rm_main_gi.glsl`): its own 2 m AO rays (0x02) already saw the car
but only darkened the sky fill, which in an object's shade is already cut to 30 %; the bounce light now takes 0.85 of
that occlusion too. `VIBE_NO_NEAR_OCC=1` (rm_perf bit 524288): both off. `VIBE_TEST_VIEWS` views may carry
`,<near occ off 0/1>,<weather preset>` after the hour (one run, before and after). Cost (AMD RX 9070 XT, 1280 x 720, no Ray Reconstruction, car park views): with the rays in the visibility pass
(the first try) light_vis +0.05 - 0.07 ms, the rest within noise; in the lighting pass as shipped:
deferred_lighting_main +0.15 - 0.35 ms (about +0.3). Rays with `g_rq_leaf_solid` (a card is solid), as the far occlusion.
Debug: `VIBE_DEBUG_NEAR_OCC=2` (r 1 - near_occ, g / b the same rays with default flags / mask 0x01; dark blue: no rays),
`=3` (r sun, g ambient term, b bounce; luminance x 8), `=4` (r sky reflection, g the whole pixel, b sky fill); rm_perf
bits 1048576 / 2097152. Measured darkening right in front of the cars (dusk -20 %, rain -27 %, the open paving the same);
the four rays' turn is interleaved gradient noise over the pixel and the frame (`pao_ign`), so the temporal filter
averages it: the grain of a fixed turn per pixel is gone in the AMD pictures (no Ray Reconstruction). `=5`: the `=3` picture
with near_occ off - the noon check: the sun channel the same to the grey level (frozen clouds). Ray Reconstruction path:
not verified.
**Blending with nature** (`scatter.frag`): the grain from the rock scan's HEIGHT (pits darker, rims lighter) and only a
fifth from its colour - the lichen blotches read as camouflage; the tone nearer the ground's own (60 % of its hue, x1.18);
a stronger soil foot (to 55 % of half the height) with dirt thinning upward and moss creeping up on damp ground, the moss
on the tops darker; matt like the ground, wet with it in rain (the fraction of `ripple_info.z` - round 1 read the snow's
whole part as wetness). Bare stretches between stony ones (`scp_bare`, a 7 m patch noise, 0.35 .. 1), a third as many on
the quarry's working floor (`quarry.h kPit`), and the grass gives way less (0.45 of the stones' share, was 0.8): blades
stand among and over them. Round 6's kit stones on rocky ground (`objects.cpp` "STONES ON ROCKY GROUND" - the kit's
big-boulder bake shrunk: the camouflage-blotched shards) are OFF while the carpet is on (`VIBE_ROCK_STONES=1` brings them
back).

**Not done / open**: the drawn ground's finest octaves (beyond the 9 of the samples) are not known on the GPU - the margin
covers a centimetre, not more; a pebble can still sit under a hump of them. The contact shade counts any solid mesh's
pixels (a wall's foot gets it too, over 16 cm). Night, rain and snow only reasoned, not seen.

**Cost**: measured only where the run was clean (the rest of that run's views ran while the GPU was shared - 60 - 130 ms
frames, the window behind another): scree looking down 5.43 -> 5.34 ms, stony level 5.00 -> 4.71 ms (frame sum, round 1 ->
round 2, the same views and settings) - fewer stones pay for the contact shade and the second shadow map. Not measured
cleanly: the contact shade's own cost (8 depth + 16 G-buffer taps a ground pixel within 30 m).
**Pictures** (`build/trshot/stones2_*_pair.png`, left round 1 = 75150c7b, right round 2): at the owner's spot in his own
settings (third person) `ownerspot`, `ownerspot_down`, `ownerspot_turned`, `ownerspot_crop` (round 1's dark stones on the
turf, lifted; round 2: none on the meadow); the places `places_towyard`, `_station`, `_castlecarpark`, `_depot`,
`_airfield`, `_tower` (nothing on any); the look, first person with the fixed test sun: `heathbank`, `rockyslope`,
`rockyslope_down`, `scree`, `scree_down`, `quarry`, `sandstone`, `stonylevel`.
**Honest judgement**: no stone stands over the ground any more in the pictures, the meadows are clear, the camouflage
blotches are gone (round 6's kit stones off, the carpet's grain from the scan's height) and the stones take the ground's
colour and its soil at the foot. The price: there are clearly FEWER stones (the bare stretches, the stony high ground
from 75 m, the quarry's floor) and the small ones sit deeper - on the scree and the rocky slope the carpet reads less as
a carpet than round 1's. The knobs: `scp_bare`'s floor (0.35) and `kCandidates`, if the owner wants more.


### The stone carpet, round 3: the density back, and no stone on anything paved or built (2026-12-13, agent "stones2")
The coordinator on round 2's pictures: on the scree the stones were almost gone - round 1's density was what made it work.
The owner (playing round 1): "stones and pebbles are also in carparks. that's not good. they come through the terrain."
- **Density** (round 2's fixes all kept): the bare stretches are occasional gaps now (`scp_bare` 0.15 .. 1 over the lowest
  ~15 % of its 7 m noise, was 0.35 .. 1 over two thirds of the area), the clumps denser (`scp_keep_share` w x (0.45 + 0.85
  c), was 0.30 + 0.70 c - round 6's kit stones, off since round 2, had filled them out), and round 1's 3 cm over the scree
  too (from ny 0.85, was 0.8 - the scree's relief is marched round the eye, its pebbles went under it). Meadows stay clear
  (the stony high ground from 75 m), the quarry's working floor thinned.
- **Hard ground, a rule for the carpet AND the debris' pebbles, grit and stones** (`plant_gpu.cpp` kHardRows, `tuft_place.comp`
  `on_hard`, C++ twin `scarpet::touches_rect / touches_road`, tested): the nearest 48 rectangles within 70 m of every place's
  grass cuts (`nograss` in the packages' sidecars and the code-made places' cuts), drive pads (`pad`: car parks, forecourts,
  plazas - the slabs over the terrain, +30 cm so no stone's edge comes up through a slab's) and roofs (`shelter`), and the
  nearest 48 road and track segments as capsules to the verge's edge (`highway.h` lines x `road_surface::verge_edge`): a
  piece touching one is not placed. From the data that paves those surfaces - a new place's pads and cuts are covered
  without a word here. Why it was needed: the near-field bake's cut-outs (round 1's guard) are only made where the eye is
  within ~500 m of the home tile's edge, and the rules picture covers +-280 m; between them - the castle lane's car park,
  for one - nothing kept stones off, and a car park's slab hid the ground they were placed on.
- **Built ground for the CPU-placed rocks too** (`objects.cpp` BUILT GROUND): what the owner saw coming up through a car park
  were mostly the open ground's OUTCROP rocks (round 2 of "the open ground close up": kit boulders, mossy, 40 - 80 cm) - the
  tower's car park claims no `rocks` margin. Now no outcrop and no round-6 stone inside any place's `ground flat / slope /
  sink` shape (the terrace, the paving, the car park - from the shapes the ground is levelled by; its blend bank stays open).
- `VIBE_STONE_CARPET_R1=1` also leaves this hard-ground test out (round 1, for the pictures).
**Pictures**: `build/trshot/stones3_scree_down_pair.png`, `stones3_rockyslope_pair.png` (left round 1, right round 3; first
person, the fixed test sun), `stones3_ownerspot_pair.png` (the owner's settings), `stones3_carpark_mall_pair.png`,
`stones3_carpark_tower_pair.png` (left: round 1's heights without the hard-ground test - the outcrop rocks through the tower's
car park; right: round 3, first person - the last of the four runs).
**Seen**: the scree back to about round 1's carpet (less round 6's kit stones, off since round 2), the rocky slope's boulder
field back, the tower's car park clear (its two mossy outcrop rocks gone), the mall's car park clear, the owner's meadow
clear. Not measured: cost (no timing run left; the hard-ground list is 97 more rows a frame and at most 96 tests a placed
candidate). Not seen: the airfield's staff park, the beach bar, the hospital's park in this round (round 2's pictures of the
places showed none; the rule covers them by their pads and cuts).

### Loose stone draw distance

The placement shader divides each fixed 6 m cell into six size bands. Every rank keeps the same position,
size and orientation when the camera crosses a cell boundary. `scarpet::Schedule` sends each band only to the
cells its largest stone could reach. The size distribution still runs from 2 to 30 cm. Maximum reach is
about 4 m for a 2 cm chip, 29 m for a 10 cm stone, 88 m for a 20 cm stone and 132 m for a 30 cm stone.
Individual stones start sinking at 58% of their own range. A stable random variation and a 1.15 output
pixel minimum spread out the last visible stones. The road and paving checks extend to 134 m.

The four meshes have 768, 192, 48 and 18 triangles. The last two share buffers. The eight distant draw
commands follow the normal three commands per plant species and have their own instance space. Small
stones take on the local slope normal and soil colour as they recede. The shader skips the rock texture
samples once that fine detail has faded away.

Use `VIBE_LOG_GRASS=1` for per-level counts, full lists and the `c_place_stones` GPU time. For a quarry
check use `VIBE_TEST_VIEWS=145:-463,95.3,427,-1.57,-.19/-466,104,424,-1.57,-.25/-475,112,426,-1.57,-.32`.
For a cell boundary, compare x = -468.01 and -467.99 at y = 96.6, z = 424, yaw = -1.57 and pitch = -0.195.

### One system for every loose stone (2026-12-28)

The owner: "Fix the small stones. Make really nice." / "Also really make sure we have no floating stones. See a few" / "And make sure we
have enough variation and its part of the procedural world".

- **What was wrong**: loose stones came from three places. The stone carpet (2 - 30 cm, on the GPU, round the eye anywhere); the home tile's
  31 000 stones, scattered once at start-up, lying dead level at a height that was not the drawn ground's; and the cliffs' "scree", on the
  CPU in chunks, level as well. The last two had made-up shapes and a material of their own. They were the ones that floated.
- **Now all are the carpet's.** The first 12 ranks of a 6 m cell are BLOCKS, 30 cm - 1.15 m, by a size law of their own
  (`stone_carpet.h` `kBlocks`, `rank_size`; twin `stone_carpet.glsl`), seen to 230 m. They lie where rock breaks off: at the foot of faces and
  on their rims, on steep stony slopes, a few in the stony country and craters. And ONE HERE AND THERE ANYWHERE (`lone`): a cobble or a
  block on open ground of any kind, in loose groups, in every part of the world - not on kept ground, trails, used beach, anything paved.
- **None floats**: every stone of 5 cm and more leans by the four sides of its own foot on the ground as drawn, and is let down by what is
  still under its edge; blocks do so to 90 m (small ones to 30) and sink a few centimetres more far off, where the ground is drawn coarser.
- **No two alike** (`strand_place.glsl` `stone_build`): eight scanned shapes, each narrowed, flattened or raised by where it lies, in two
  photographs each, eight kinds of tone (`fam`), and more askew where it fell. Picture and shadow share the function.
- **The surface** (`scatter.frag`): the stone's own photograph; from where a pixel is finer than that, the rock scan's crystals and hairline
  cracks from three sides in the stone's own space (`dk`), so a block is as sharp as a pebble; river stones smoother; relief smaller than a
  pixel widens the gloss instead of glittering; one soft shade at the foot instead of three dark rings.
- **Boulders lie up to their belly** (`rock_rule.h` `belly`, `belly_seat`): the larger ones - the rock kit's on open ground (`objects.cpp`), on
  the river's banks and the home tile's (`world_props.cpp`) - were let in by a share of their height, and a round one still showed its
  underside: an egg on its end. The height at which a shape has come out to its widest is measured once per shape; it goes
  down to the lowest ground under its rim, as long as some of it still shows uphill.
- **A knee-high rock's top is bare** (`cube_main_surfaces.glsl`, "tops wear the real ground"): the soil that lies on a formation's ledges made
  a bowl of mud of a small boulder. Pebbles close by throw their own shadow (`contact_shadow.glsl` `stone_sun`: ten still steps, no grain).
- **A shadow comes in slowly, never at once** (2026-12-28; found by film: tools/video/capture.sh, then each frame laid on the next with the camera's
  move taken out - a change of the whole picture is blind to one stone). Two causes:
  - A boulder came into the ray scene whole when it looked big enough. Its shape there now grows from its foot, inside the drawn rock
    (`rock_lod.h` `traced_share`, `objects.cpp` `near_rt`), in steps of 2 m of way, and the scene is built again when that list changes
    (`objects_rt_revision`; it used to wait for something else to move).
  - The two shadow pictures of the small things (`clutter_shadow.cpp`) are squares seen from the sun: on the ground they reach further along
    the sun's way than across it. What stands in them was cut at a circle round the eye. Now nothing is cut inside the picture
    (`tuft_shadow.vert` `outside`), and the ground fades the shadow over the last 9 m before its edge, in depth too (`plant_map_edge`).
- **The boulders in the water** (the home river's and stream's, which are solid and part the current) are records of the same kind laid
  by the CPU (`scatter.cpp`, `scatter_draw_boulders`), drawn with the same meshes and shaders.
- **Finer meshes**: 3072 / 768 / 192 / 18 triangles by size on screen (64, 20, 5.8 px: the outline moves by less than a pixel at a change, tests `[stone_carpet]`; every level the same volume).
- **Gone**: `scree_place`, `scree_stream.cpp` (its rockfalls are `rock_fall.cpp`), the shapes made by rule (`stone_radius`), a pipeline, the start-up
  scatter, 9 MB of buffers.

### Small stones on every bare patch, on the ground as drawn (2026-12-28)

The owner: "Put more smaller stones in the areas with no grass."

- **Where** (`tuft_place.comp` `carpet_place`): stones under some 7 cm are 1.6 times as many wherever the carpet lies, half of
  that also in its bare stretches; and the open ground's own bare spots - dried mud (`grc_dry`) and worn earth (`grc_worn_at`) -
  are stony now at full weight for the small, a quarter for the large. Not on trails, heath, shore, or anything paved or built
  (the hard-ground rules above).
- **Why most of them could not be seen**: the placement knew the ground at points 1 m apart, without the land formula's fine
  octaves. The ground is drawn with them: on rough hills 13 cm higher on average, 0 - 30 cm at one place, so nine pebbles in ten
  lay under it, and no fixed lift could help (half would have hung in the air).
- **The fine heights** (`vk_engine/terrain/fine_ground.cpp`, binding 85 of the plants' set): within 32 m the ground is a mesh with a
  vertex every 25 cm. At those same vertices, 80 x 80 m round the eye, a background thread works out how much the drawn ground lies
  over the line between the 1 m points (`world_drawn_ground_height`, all octaves; 0.2 - 1.1 us a point). After 7 m of
  walking only the strip that came in is new. 0.4 MB. More than 32 m over the ground nothing is worked out.
  `carpet_fine_ground` adds it, and goes over into the old guess (`carpet_ground`) 24 - 31 m from the eye, where only stones of a
  hand's size are left. `VIBE_NO_FINE_GROUND=1`: without it, to compare.
- **On the raised relief** (`carpet_raised`): what the ground's photograph raises (up to 20 cm, by screen-space displacement) stands in
  the baked ground's alpha. The placement reads it under the stone (five points over its width, halfway from the mean to the lowest), at the
  level and with the fades `ssdm_displace.glsl` has. Round the eye the ground comes forward along the LINE OF SIGHT only: seen flat that
  covers little of a stone, so there the lift is the rise times the cosine between the ground and the view.
  Its numbers travel in the grass's row 15 (`P_PICK`): row 12 is the sea's (`sea_at`).
- **It lies on its own foot**: the lean is taken from the four sides of the stone's foot, not from the slope a metre round, and it is let
  down by what would still be under its edge.
- **"Did I see stones hovering?"** `VIBE_TEST_STONE_CARPET=3` paints how far below its ground line a stone is seen: green, orange, red (down to
  its underside). On the worst slope, (-705, -500), red went from 0.58 % of the stones' pixels to 0.02 %. The black blocks that looked like
  bowls hanging on the quarry's hill were the lava boulders of the stony stretches (`places/objects.cpp`): none in the sandstone country now.
- **Real stones** ("make it photorealistic"; `tools/rocks/make_stones.py`): the eight shapes are photo-scanned stones. `engine/stone_shapes.inl`
  holds how far each reaches in the directions of the meshes' points (all four levels from the same table);
  `assets/rocks/stones_photo.bin` their colour and fine normal, seen from above all round (Lambert's equal-area projection, no seam), and a second
  stone's skin for each shape: 16 looks. It is one more layer of the cliffs' photo arrays (8 MB). `shaders/stone_scan.glsl` reads it: two reads
  where the old three-way rock texture took seven. The packer brings a normal to length 1: give it all three parts.
- **Blending**: drawn AFTER the ground's relief is raised (`world_render.cpp draw_stone_carpet`; the other small plants stay before the
  ground). Before that the raised soil met only the outline of a stone cut by the flat ground, and a dashed line of soil ran across every
  larger stone. The soil on a stone's foot follows the drawn clods (`gp_height`), moss lies in soft patches.
- **Cost** (GPU, whole frame, 1920 x 1080, old / new): 14.88 / 14.85, 7.71 / 7.77, 7.63 / 7.59, 9.33 / 9.26 ms at four stony places.
- **Snow on the sculpted boulders** (`cube.frag`, rock branch): laid on wherever the carving faced up, also down an upright side, and whiter than
  on any other rock: a boulder on bare ground at 95 m looked like chrome. Now the stone itself has to face up, and the start and the tone are the scree's.
- **"Snake trail like spots on those rocks"** (2026-12-28, `rock_sdf.glsl`, `cube.frag` rock branch, `scatter.frag`): cracks were drawn where a
  smooth noise passes its middle value. Those are the contour lines of a map: they wind and close into loops, a hand wide on a boulder of
  metres. Gone from the boulders, the limestone slabs and the scree. Their relief and colour are the cliffs' rock scan (`rf_material_b`); a
  boulder over 1.6 m is broken along the cliffs' joints too (`rk_fracture`); a slab has long joints one way and short ones across
  (`rk_joints`). Never draw a crack as `abs(noise - 0.5)`. GPU, whole frame, old / new: 7.22 / 7.27, 5.49 / 5.49, 7.96 / 7.99, 5.99 / 6.03 ms.
- **No stripes down a stone** (`ground_sample.glsl gp_stone_dist`): its tone is the ground's below it, and read straight below, one patch of soil
  was drawn out all down a steep side. The ground's own detail is read at the foot only; higher up its mean over the stone's size.


## Terrain leftovers: the flyover's foot, the deck's ends, a sign's far card (2026-12-12, agent "terr3", second round)

What the two tour rounds above left open, taken in order.

**1. The rock step under the flyover's deck** (R3's foot beside the south highway, z 1689 - 1696; `terr3_1_step_before` /
`_after`). Cause, measured with `vibe_roadbake --at` (the ground on a 2 m grid): NOT the ramp's fill. A flyover's own
segments are not in the ground (`Line::fly`), so the ramp's LAST segment before it answered for everything round its end
point - a round end 64 m wide - and all of it was "no road" (the end point is the span's first metre:
`bridge_deck::field_far`). A ramp holds a texel of the field where no road is within `kMainFirst`, so round the foot of
the flyover the ramp held a half circle of land with nothing in it: inside it the natural hill (74.5 - 76.5 m), outside
it the south highway's cut (72 - 73 m, 71.7 m at its verge) - a step of 2.3 m across and 4.2 m along the highway's side,
one texel wide, drawn as rock.
- **Rule** (`highway.cpp past_flyover_end`, used by `test_segment` and by the field's bake; `bridge_deck.h square_end`):
  where a road goes up onto its FLYOVER (span kind 1) its last segment does not answer beyond its end. The land there is
  the next road's (here the highway's cut bank, which now runs smooth under the deck) or nobody's; the ramp's shelf ends
  square ACROSS the road at the span's end. The CPU's ground and the field are the same rule (`test_segment` is both),
  so the ground as drawn and as walked agree. `VIBE_OLD_BRIDGE_ENDS=1`: the round end as before. The baked network is
  not touched (`vibe_roadbake --check`: the same network bit for bit) - the rule is a query's, not the builder's.
- **The abutment** (`bridges.cpp`, "A FLYOVER'S ABUTMENT"; `bridge_deck.h kAbutBack / kAbutIn / kAbutSide`): the shelf's
  square end is a face one texel (4 m) long under the deck's first metres. A block of concrete stands in it: from 1 m
  before the span's end to 5 m under the deck, 0.6 m wider than the ramp's level shelf on either side (10.2 m), its top
  under the deck's slab, its foot a metre in the lowest ground round it. Only where the ground falls 0.8 m or more
  under the deck's first metres (a flyover that leaves a hillside at grade gets none). Solid as the deck is (triangles
  of `g_hw_deck_tris`). The log says where: `[bridge] <n>: a flyover's abutment at ..`. `VIBE_NO_FLYOVER_ABUTMENTS=1`: none.
- Left: the trench one sample wide along R3's WEST side (x 1472, z 1698 - 1704: 2.3 m deep between two texels' owners).

**2. A deck's end was cut off square** (R4's flyover at (1447, 1560); every bridge's and flyover's end;
`terr3_2_deckend_before` / `_after`). The deck is drawn `kOn` (6 m) onto the land at each end with its whole section:
walkways, kerbs, fascias and railings ended in mid-air across the road in the ground, a box on the road.
- **Rule** (`bridge_deck.h end_taper`, `section_at`, `Station::w`; `bridges.cpp` `prof_at`): over the overrun the
  section runs out - from the span's end (whole) to the deck's last station the walkway narrows to nothing, the kerb
  sinks into the asphalt, the fascia comes in to the asphalt's edge and the railing comes down to the deck (its posts
  and three rails by the same weight: a sloped terminal). The asphalt is whole to the last metre. The colliders are the
  drawn deck (`collider_tris` takes each station's own section). Sheets (slip lanes, covers) have no section to taper.
  `VIBE_SQUARE_DECK_ENDS=1`: as before. Tests `[roads][deck]` "a flyover's foot is square, a deck's section runs out ..".

**6. A self-lit sign goes dark on its far card** (the shopping centre's 17 m pylon; `part_imp.frag`,
`part_imp_bake.frag`, `part_impostor.cpp`). By day the mesh shows a part that is lit at night with its LIGHT at 0.12 and
its own COLOUR at 0.45 (`castle_mesh.cpp`); a sign whose picture is its light (material `brand`: `glow 0 0 0`, tint
2.4) is all colour. The far card had one kind for both and showed everything at 0.12: where the card took the sign over
it fell to about a quarter of its brightness. The card's kind is now one of five (0 plain, 1 window pane, 2 a light
lit at night, 3 a PICTURE lit at night - no light of its own beside its colour -, 4 lit always; stored / 4): kind 3
keeps 0.45 by day. A part with both a colour and a light (a bulb: tint 1, glow 2.2) stays kind 2, a little under the
mesh by day as before.

**4. The circle of noisy texture on the airfield's apron** (`tour_a_112`; `deferred_lighting.frag`, "Lawn blades shade
whatever stands in them"). Cause: within 18 m of the eye every surface that lies within a blade's height of the LAWN's
ground is shaded by the lawn's blades. The lawn's ground is `u_lawn_height` - the home tile, 2048 m - and beyond the tile
the read was clamped to its edge: on the airfield (x 1070 - 1300) it read the tile's edge at x 1024, which is the same
terrace (66.02 m at z -480; the apron's slab is at 66.0). So the whole apron counted as "standing in the lawn" and got
blade shadows - dark streaks in a circle 18 m round the eye, on paving, with no grass anywhere. Not the slab's material,
not the ground under it (the first round's two tries), not a temporal pass. Fix: the blades shade only inside the home
tile (the guard `refl_caustic` has for the same texture). The stipple by the launch office is NOT this (the tile's edge
is at 89 m there, the apron at 36 m): see below.

**3, and the office's stipple: looked at, not changed.** The quarry's "seam" up the benches is the sun's terminator: the
benches' corners are concentric arcs (`quarry::rect_out`), and the line where a bench's face turns away from the sun
is at the same bearing on every bench - one straight line up the pit, dark sandstone on one side, lit on the other. It
moves with the hour. The ground's two rules (`quarry.h`, `quarry_region.glsl`) are the same text. The stipple on the
launch apron, the office's east block and the gun in the hand lies in one band across all three: a cast shadow of
fine members (the launch tower's lattice stands 55 m south), one shadow ray a pixel - a matter of the shadow's filter,
not of the ground.

**5. The beach's "bulbs".** No lumps were found in the sand itself. What hangs over the deck by day: the party rig's
twinkle bulbs (`party_dyn.mesh` `tw0..3`) are drawn in the rig's near-black `glow` paint while they are out - rows of
black lumps on the strings. An unlit twinkle bulb is frosted glass now (`beach.cpp`, the part's tint; lit, its glow is
what is seen).

**Checked how.** Items 1 and 4 by numbers (`vibe_roadbake --at` / `--picture`: the ground on a grid before and after; the
tile's edge height against the apron's), the rules by unit tests, the bake by `--check` and `--junctions --strict`.
NOT SEEN IN THE GAME when this was written (the owner was playing on the only machine): the abutment and the tapered
deck ends as drawn, the pylon's card, the apron, the bulbs; and that the quarry's line and the office's stipple move with
the hour (read from the earlier pictures and the code). The pictures' list: `terr3_batch1.sh` of that round.

## Pebbles off the wheels (2026-12-13, agent "pebbles")

The owner: "when driving offroad make realistic pebbles that move around. Make them move in the wheel arch and get thrown
away. Must be realistic, and a lot of those smaller objects flying around." A car on loose ground now throws real small
stones: instanced meshes, simulated on the CPU, lit and shadowed by the deferred pass like the rest of the world.

**Files.** `engine/pebbles.h` (the maths, no Vulkan; tests `[pebbles]` in `tests/test_pebbles.cpp`), `vk_engine/vehicles/pebbles.cpp`
(the engine's side; state `vk_engine/state/pebbles.h`, private to that file), `shaders/pebbles.vert` / `pebbles.frag`,
`engine/pebble_synth.h` (the sounds). The stones' shapes are the stone carpet's (`engine/stone_carpet.h make_stone`, shapes
0, 2, 3, 5, 7 at levels 1 and 2: 192 triangles within 6 m of the eye, 48 beyond) - no mesh of its own.

**Who throws** (`pebbles_wheel`, told once a frame per wheel by whoever knows the wheel - `car_smoke.cpp`): the driven car and
remote players' cars (`car_tyre_smoke`, so from `jeep_marks`: a remote car's stones come of its replicated motion on every
machine - nothing is sent, no protocol change), NPC traffic on a dirt road (`car_smoke_tick`, the rear wheels, 60 % of the
rate). A new kind of vehicle that wants stones calls `pebbles_wheel` with a `pebbles::Wheel` (centre, forward, up, the axle
outwards, the velocity over the ground, the tread's speed signed, the ground's looseness).

**How many and where from** (`pebbles::loose_of`, `emission`): a dirt road / the race track / the hill track / the haul road
1, rock and scree 0.9, sand 0.25, grass 0.22, asphalt, paving, snow and a wheel in water none. The rate is 14 a second for a
wheel rolling fast (2 - 22 m/s) plus 240 a second per 10 m/s that the TYRE'S SURFACE SLIDES OVER THE GROUND at the patch
(`slip_velocity` = the wheel's velocity less forward x the tread's speed: nothing for a wheel that rolls, the spin backwards
under a driven wheel that spins, the car's own velocity under a locked one, the sideways part in a slide; a gripping tyre's
creep of 0.6 / 0.9 m/s taken off), times the looseness, the load (0.3 - 1.8) and (1 - 0.6 wet). Sizes: 0.6 - 2.6 cm by a power
law (p ~ s^-2: most are small), 2 % clods of 3 - 5 cm on earth (2026-12-29, the owner: "a bit too big"; it was 0.8 - 5 cm and
6 - 10 cm). Colour: the ground's dust colour
(`car_smoke::ground_dust`) with grey rock mixed in, each its own shade, darker when wet.

**How a stone leaves** (`launch`): caught by the tread it leaves TANGENT to the tyre at the tread's speed
(`tread_point`, `tread_velocity`) times how well the tread held it (0.5 - 0.95; never much over 16 m/s, `kThrowMax` - a
burnout's tread goes 30 m/s and stones are not glued on), at an angle past the patch on the side
where the tread rises: 2 - 14 degrees under a rolling wheel (there the tyre hardly moves over the ground: few and low), 6 - 42
under a spinning one (the rooster tail, backwards and up); the part of the slide that is not the wheel's own spin
(`spin_slip`) - a locked wheel, a sideways slide - shoves the stones the way the tyre slides and kicks them up by 5 - 19 %
of that speed (10 - 38 % threw a handbrake slide's stones metres into the sky); scatter to the sides, a little more outward.

**In the arch** (`emission().carry`, `arch_of`, `arch_step`): a share (a third of a rolling wheel's stones, a sixth of a
sliding one's, none of a locked one's) stays in the tread to 55 - 150 degrees and is simulated in the WHEEL'S OWN FRAME
(x forward, y up, z out along the axle; so it rides with the car): two circles - the tyre, whose surface moves and drags a
stone on (friction by the blow, mu 0.9), and the liner over the upper half (radius + 22 %, restitution 0.35) - and the
body's side inboard; open below the liner's rim and outboard. Gravity less the car's own acceleration. Steps of 3 ms at
most. It rattles and drops out behind or ahead of the wheel - or is let go after 1.5 s - and goes on as a free stone.
(Friction per step instead of per blow glued stones to the liner: the first version of the test found a quarter of them
stuck there.)

**Free** (`fly`, `bounce`, `roll_step`, `box_bounce`): gravity, quadratic air drag by its size (a rock sphere: k = 0.75 x
1.2 / 2600 x 0.5 / d per metre - a 5 mm stone loses speed several times as fast as a 2 cm one), a spin. The ground is a
plane per stone: the wheel's own until the stone first comes down, then the real ground there (`car_ground`, three heights,
at most 48 stones a frame). A bounce gives back the ground's restitution (dirt 0.38, scree 0.48, grass 0.15, sand 0.08;
+-25 % a stone) and loses mu x the normal impulse along the ground (`ground_of`); under 0.45 m/s of rebound, or after four
bounces, it rolls (the slope pulls, rolling resistance 0.4 - 1.5 g) and stops. A clod breaks into three or four crumbs and a
puff of its dust where it lands. Other cars within 35 m of the eye are boxes (sills to roof): a stone bounces off them
(its own car is the arch's). At rest a stone lies 3 - 6.5 s, then sinks into the ground and is gone (three times as fast
while the room is over 85 % full).

**The finest fraction**: grit as GPU particles (`gpup::Debris`, 1.5 x the stones' rate, within 30 m) from the same launch;
the dust itself stays the smoke volume's ("Dust from every car on loose ground" above).

**Budget and distance.** `pebble_quality` (settings menu "Stones off the wheels"; default 2): 0 off, 1 = 512 stones at
once, 2 = 1536, 3 = 3072 (`pebbles::budget`). The rate falls away over the last quarter of the room. A car's share by its
distance from the eye: all within 40 m, none from 90 m (`distance_share`) - a far car keeps only its dust. A stone is drawn no
smaller than 0.28 % of its distance from the eye (`kDrawMin`: about a pixel of the half-scale picture - smaller it is there one
frame and gone the next); beyond 60 m only stones over 2 cm are drawn.

**Drawing** (`pebbles_draw`, called by `render_world` after the small plants; the simulation runs there, once a frame):
one instanced draw per shape and level (at most 10) with the scene's pipeline layout into the G-buffer - material 0, the
stone's own grain by a noise in its own frame, darker and glossier when the ground is wet (the colour times 0.62: at full albedo they lay nearly white on the track); motion vectors from last frame's
place. An instance is 64 B (place from an origin near the eye, width, quaternion, last place, colour). GPU mark `pebbles`,
CPU section `+pebbles`. Not in the ray-tracing structure: stones receive shadows, they cast none of their own.

**Sound** (`pebbles_sound`): a spray loop (`ClipID::PebbleSpray`, `assets/sounds/pebble_spray.wav`) at the wheel that
throws most, its level by the stones thrown a second, and pings (`PebblePing1..3`, `pebble_ping_<n>.wav`: a knock on the
liner, a tick, a brighter ring) by the hits in the arch and on bodies - at most one a frame at the hardest blow's place,
the next sooner the more hits. Sources of the spatialiser of their own (`world_sound`); engine and tyre sounds untouched.
The four files are written by the game the first time they are needed and missing (as the tyre sounds are); a release
ships them in `assets/sounds/`.

**Hooks**: `VIBE_NO_PEBBLES=1`, `VIBE_PEBBLE_QUALITY=<0..3>`, `VIBE_LOG_PEBBLES=1` (a line a second: live by state, drawn,
thrown, hits, ground lookups, CPU ms a frame), `VIBE_TEST_PEBBLES=<stones a second>` (the rear wheels of every car told
throw that many as if spinning at 12 m/s, on any ground, standing too), `VIBE_NO_PEBBLE_SOUND=1`.

**Measured** (the AMD test PC, 1280 x 720, the muscle car on the race track's start straight, quality 2, `VIBE_LOG_PEBBLES=1`;
`VIBE_TEST_KEYS=1:WH;8:W;11.5:WD;12.7:WAH;13.9:W;15.5:S;17.5:-` - a burnout, a launch, a slide, braking):
- *Counts*: a burnout fills the room in a second and a half - up to 1177 stones thrown a second by the two rear wheels, 1517
  live at the peak (the budget is 1536), 400 - 1350 ground hits and 150 - 430 arch and body hits a second, 1 - 15 stones in an
  arch at any moment (they are through it in a few hundredths of a second). The slide: 500 - 630 thrown a second. Rolling at
  speed with grip: 10 - 40 a second, a few dozen live.
- *GPU*: the `pebbles` mark stayed under 0.05 ms in every line (the profiler does not print a pass under that), with up to
  1517 stones drawn.
- *CPU* (`+pebbles`: simulation, sound, instances): 0.05 - 0.21 ms a frame with 1300 - 1500 live, and one second at 0.39 ms
  (565 flying, 1350 ground hits a second). After that run every flying stone's test against the cars' boxes got a distance
  check before the matrix work (up to eight cars near the eye are boxes) - NOT measured again. Nothing live: 0.001 ms.
- *A hitch, once*: the first stone of the first run wrote the four sound files (77 ms). With the files there (a release
  ships them) the first stone costs 3 ms (the clips' load).
- *Pictures* (`build/trshot/`): `pebbles_c_t0.png` .. `pebbles_c_t29.png` (the burnout, 15 a second; as a clip
  `pebbles_burnout.mp4` / `.gif`), `pebbles_c_t20_crop.png` (enlarged: stones dropped beside the rear wheel), `pebbles_c_t33.png`
  (the launch), `pebbles_c_t38.png` (the slide), `pebbles_c_t41.png` (braking: stones left on the track), `pebbles_a_*`,
  `pebbles_b_*` (the first two runs, with the small sizes: almost nothing to see).

**Honest judgement and what is open.** The stones are real meshes and lie, bounce and roll as stones; but from the chase view
the effect is SMALL: the dust off the same wheel (the smoke volume, drawn after) covers the densest part of the spray, and
beyond it a stone is a speck of one to three pixels. What would make it read: stones drawn after or lit through the dust
near the wheel, or the dust thinner in its first metre. Not seen in a picture: the stones inside the arch (dark, behind the
tyre, hidden by dust), a clod breaking, a bounce off another car, NPC traffic's stones, a remote player's. Not heard by
anybody: the sounds (their levels are set by numbers only). The last changes - the box check and the darker colour - were
built and unit-tested but not run in the game. Stones cast no shadow (not in the ray-tracing structure) and do not strike
people or break glass.

### Round 2: stones that are SEEN in flight (2026-12-13, agent "pebbles")

The first round's pictures showed dust and a few stones lying by the wheel. What changed - where a number below differs
from the text above, THIS is what the code has:

- **Over the dust** (`pebbles_draw_fx`, called by `render_fx` right after `gpu_particles_draw`; `shaders/pebbles_fx.frag`;
  `VIBE_NO_PEBBLE_OVER=1`: off). The smoke volume and the particles are drawn after the lit picture, over everything, so the
  wheel's own dust hid the spray. The stones IN THE AIR are now drawn a second time after the dust: the same instances and
  vertex shader, 0.4 % nearer the eye (they must pass the depth they wrote themselves), depth-tested against the scene but
  not against the dust, lit there (the sun through the froxel fog's visibility, the sky, the lamps; x 1.5), coverage 0.94.
  NOTHING in the smoke volume, the dust or the particles was changed. What it costs in truth: a stone deep inside a cloud
  shows as if it were in front of it.
- **A streak** (`pebbles.vert`, `kStreak` 1.5): a stone in the air is stretched back along the way it came this frame, by
  1.5 frames of travel (at most 30 cm or 14 widths). In the air it is drawn no smaller than 0.38 % of its distance
  (`kDrawMinAir`, about two pixels of the finished picture; the distance counted to 12 m at most), on the ground 0.28 %.
- **The fan** (`launch`): a stone gets at most `kThrowMax` 8 m/s of a tread's speed (was 16), at 10 - 44 degrees behind a
  spinning wheel - most land 1 - 7 m behind it, the crowns between 1 and 2 m (test "a burnout's fan"); the sideways
  scatter is up to +-45 % of the speed and 22 % outward. What a locked or sliding tyre shoves along keeps 90 % of the
  tyre's own speed over the ground (it was capped with the rest: the stones fell behind the sliding car) and is kicked up
  by 15 - 45 % of it (of 8 m/s at most): a sheet that travels beside the car.
- **Rolling** (`kRollRate` 45 a wheel, was 14; all four wheels): 42 % are carried through the arch and drop out at the
  car's speed; of the rest a third is PINCHED OUT (`kPinchShare`) - shot sideways from under the tread's edge with 55 - 90 %
  of the car's speed, so it skips along beside the car instead of being left where it lay.
- **Landing**: restitution on dirt 0.45 (was 0.38), up to six bounces before a stone rolls, a tick of dust (one
  `gpup::Dust` puff, at most 12 a frame, within 25 m) where a stone over 1.2 cm strikes at more than 2.5 m/s.
- **The budget is for stones that move**: at rest 0.9 - 1.9 s, then half a second of sinking (was 3 - 6.5 s + 1 s); when the
  room is full a new stone takes the place of one at rest, and the rate only falls away when over 80 % of the room is
  moving. `pebble_quality` 1 / 2 / 3 = 768 / 1792 / 4096 stones.
- **CPU**: the real-ground lookup is one height (the slope stays the wheel's), at most 24 a frame; the spin is a first-order
  quaternion step (no sine or cosine).
- **Sound**: the spray's gain x 0.30 (was 0.55), pings 0.06 - 0.30; the spray's source is let go 3 s after the last stone
  and started again with the next; `VIBE_LOG_PEBBLES=1` says when, and what is given and heard.

**Measured** (the AMD test PC, 1280 x 720, the muscle car at the race track's start, quality 2; three runs):
- *CPU* (`+pebbles`), the burnout with 1500 - 1750 live, 580 - 915 of them in the air: **0.12 - 0.19 ms** a frame (run 2,
  this code). Run 1, before the one-height lookup and with a budget of 2048, was 0.27 - 0.35 ms - why the budget is 1792.
- *GPU*: `pebbles` under 0.05 ms in every line; the `fx` pass, which now holds the second draw, 0.07 ms as before in 16
  of 17 lines and 0.16 once.
- *Sound, from the log*: the source starts with the first stones and stops 3 s after the last (`starts 1 stops 1`); the
  spray is given at most 0.27 and heard at 0.14 - 0.18, the driven car's road sound is heard at 0.45 and its engine at
  0.41 - 0.79 in the same seconds.
- *Pictures* (`build/trshot/`): `pebbles2_burnout_low.mp4` / `.gif` and `pebbles2_b_t33.png` .. `_t62.png` (the burnout
  from low behind the rear wheel: streaks out of the dust, stones on the track and in the sky - this reads);
  `pebbles2_burnout_chase.mp4` / `.gif`, `pebbles2_b_t1.png` .. `_t30.png` (the same from the chase view: a light scatter of
  streaks beside the car - the fan itself goes back, under and past the eye); `pebbles2_slide_low.mp4` / `.gif`,
  `pebbles2_b_t67.png` .. `_t96.png` (the slide: the car had left the track for the grass verge by then - few stones, not a
  fair picture of a slide on gravel); `pebbles2_a_*` (run 1, the chase view, an earlier tuning).

**Not validated**: a steady 60 km/h on gravel. The third run's car never moved: `VIBE_TEST_DRIVE=track` needs the NPC
world for its route and the run had `VIBE_NO_NPC=1`. The recipe that would show it: `VIBE_TEST_JEEP=0.6,9
VIBE_TEST_DRIVE=track:3:16.7` WITHOUT `VIBE_NO_NPC`. So the rolling sprinkle, the pinched stones and the sheet beside a car
sliding ON gravel are tested as maths only (tests "rolling on gravel at 60 km/h", "the throw's direction from the slip").

### Round 3: stones that look like stones, the shade under them, the steady drive seen (2026-12-13, agent "pebbles")

In round 2's close picture the flying stones were long pale blue-grey shards. Where a number differs from the text above,
this is what the code has.

- **The streak** (`pebbles.vert`, `kStreak` 0.7, was 1.5): 0.7 frames of travel, 10 cm at most (was 30), never over three
  drawn widths, and less for a big stone - x 2.5 cm / its real width, down to 0.3 (the real width rides in `Inst::prev.w`):
  a clod stays a clod.
- **Why they were blue, and the light now** (`pebbles_fx.frag`): the over-dust pass took the sun's visibility from the
  froxel fog - the visibility of the AIR at the stone. Inside the wheel's dust that says "shadow": the sun's term went to
  nothing and the sky's blue was all that lit the stone. Now the sun is never under 45 % there, wrapped a little round the
  stone; the ambient is the sky with 70 % of its colour taken out plus the sun's light thrown back by the ground; the
  underside is darker (the same in `pebbles.frag`). The x 1.5 is gone.
- **The colour is the ground's** (`pebbles_wheel`): `car_smoke::ground_dust`'s colour under that wheel - dirt brown, scree
  grey - 15 - 55 % toward its own grey and at 42 - 72 % of its brightness, each stone its own; a clod the earth at 42 %. No
  fixed rock grey any more.
- **The shade under a stone** (`pebbles_draw_fx`, first draw; `VIBE_NO_PEBBLE_SHADE=1`: none): a stone that lies or rolls
  gets a dark soft patch on the ground - its mesh pressed flat, 1.9 widths across, half a centimetre over the ground,
  black at 45 % in the middle fading to nothing at the rim, drawn into the lit picture in the FX pass (depth-tested, 0.2 %
  nearer the eye). Not under a stone in the air or in an arch. Stones are still not in the ray-tracing structure.
- **Rolling**: `kRollRate` 80 a wheel (was 45), `kPinchShare` 0.5 (was 0.35) - raised after the steady drive's pictures,
  where the scatter was there but faint.

**Seen and measured** (the AMD test PC, 1280 x 720, the muscle car, quality 2; three runs):
- *A steady 60 km/h round the dirt track, the game's own chase view* (run 1; `VIBE_TEST_JEEP=0.6,9
  VIBE_TEST_DRIVE=track:5:16.7`, the NPC world on; with `kRollRate` 45 and the pinch at 0.35): about 100 stones thrown a
  second on a straight, 100 in the air, 400 live; up to 613 a second and 1521 live where the car slid through a bend;
  `+pebbles` 0.05 ms on the straights, 0.115 ms at the most; `fx` 0.06 - 0.13 ms. `build/trshot/pebbles3_a_t4.png` ..
  `_t33.png` and `_t36.png` .. `_t65.png` (clips `pebbles3_steady_1.mp4` / `.gif`, `pebbles3_steady_2.mp4` / `.gif`),
  enlarged `pebbles3_a_t15_crop.png`, `pebbles3_a_t50_crop.png`: brown stones the colour of the track with a dark patch
  under them beside and behind the wheels, a few in the air - a light scatter, there but faint; hence the raise.
- **Not seen**: (1) the scatter at the raised rate; (2) A SLIDE ON GRAVEL - two tries with the player's keys failed: the
  handbrake turn at 3.3 s was too slow to slide (run 2, `pebbles3_b_*`: 150 stones a second, next to nothing in the
  picture), and full lock with full throttle from rest took the car off the track and through the fence (run 3,
  `pebbles3_c_*`); the bends of run 1 are the only slides on gravel in a picture; (3) the new streak, colour and shade
  from close by - only from the chase view's distance (the two enlarged pictures).
- A recipe for the slide that was not tried: the track route faster than the car can hold it,
  `VIBE_TEST_JEEP=0.9,9 VIBE_TEST_DRIVE=track:2:24` (the NPC world on) with `VIBE_TEST_JEEP_DRONE=0:0.55,-0.10,3.6,0.45`.

## The sea cliffs: the land itself is the cliff (2026-12-13, agent "cliffs")

The owner: "greatly improve the cliffs. make them higher. variations. also fill the gap behind. there is nothing behind
it. make it realistic and nice. maybe the water below more blueish because of sandstone?"

- **What they were**: `rock_formations.cpp place_coast` searched the shore near home for its steepest stretch (round
  (1658, -1844)) and stood 18 white chalk face meshes (`face_a/b/c/cave`, `headland`, one scale for the whole run) in a
  row with their feet in the water. The coast there is a ~40-degree slope, so the meshes' tops (a 65-degree plane)
  stood metres over the land behind them: from the sea a flat white wall, from above a thin wall with nothing behind.
- **Now the ground is the cliff** (`engine/sea_cliffs.h`, the rule; no engine types). The open coast from z -2400 to
  -1400 (no road, no place near): the face's foot follows the natural waterline (a fifth-degree fit, `kLineC`, of the
  formula's waterline at sea level 20.9 m), pushed out into buttresses and back into three coves (`off`); its height
  20 - 56 m over the sea by two slow waves along the coast, halved in each cove, faded out over the last 100 m at each
  end (`height`); the face rises from a wave-cut platform 0.9 m under the water in six sandstone beds (steep risers,
  narrow ledges, `beds`), about 75 degrees overall (`face_run` = 0.27 H + 2 m); behind the top a gently rolling
  clifftop at the top's height that comes down to the natural ground over 90 - 300 m inland. It only FILLS
  (max with the natural ground) - never digs.
- **It ships as height tiles** (`levels/city/regions`: `h_2-14-8194-8188/8189.vht` and their coarser copies,
  `idx_2-8-128-127.txt`; written by `vibe_placeauthor sea_cliffs` - `tools/place_pkg/author_main.cpp
  sea_cliffs_tiles`; run it again when the rule or the land there changes). First tried as a `ground feature` in
  `world_map.glsl wm_stamps`: the terrain shader then no longer compiled with the optimiser (glslc crashed / "ID
  overflow" - `wm_stamps` is inlined at every height evaluation). As tiles the height costs the terrain shader
  nothing new; the patch terrain, the RT mesh, physics, grass, woods and the bake take them as every region tile.
  The RT-shadow rule holds: the tiles are part of the base ground.
  (2026-12-25: the tiles hold `world_sea_cliffs_delta` (`engine/terrain.h`), the rule as it is UNDER roads and places: nothing on a road.
  Raven Point's levels are part of the rule: `engine/russet_point.h`. Run `vibe_roadbake` first, then `vibe_placeauthor sea_cliffs`, after a change there.)
- **Colour** (`shaders/sea_cliffs.glsl`, its twin of the line, height and zone; `scl_zone`, `scl_colour`): red,
  ochre, buff and pale pink level beds 1 - 2 m, broad 8 m bands, laminae, iron bands, dark streaks from the rim,
  the foot dark and wet, an algae band at the tide line. Used by the terrain's steep face near
  (`terrain_rm_main_ground.glsl`, after the white sandstone) and far (`getMaterial`, which also lays pale sand on the
  platform under the water), and by the sea cliff's mesh look (look 1, normal index -10: `rock_form.glsl
  rf_chalk_colour` is that sandstone now, beds 1.2 m and joints 2.6 m; it was white chalk). The cliff walls
  (`rock_cliffs.cpp`) on the face take the layered kind and look 1 inside the zone (`in_sea_cliffs`).
- **The water** (`terrain_rm_main_water.glsl`, by `scl_zone`): deep (0.035, 0.105, 0.165), shallow turquoise
  (0.13, 0.40, 0.39), the shallow band 6 m (the platform is 1 - 2 m under) - only along the cliffs; the beach, the bay,
  the river keep theirs.
- **Meshes left** (`place_coast`, rewritten): sea stacks, one arch and one headland piece on the platform 14 - 24 m
  off the face, as tall as 0.55 - 0.9 of the cliff there, one every 140 - 220 m; fallen blocks (pile, outcrop, sea
  boulders) 2 - 9 m off the foot every 18 - 40 m - all by hashes of z, look 1. The ground at start-up is taken through
  the rule again (`sea_cliffs::ground` is idempotent once its tiles are in). `VIBE_NO_SEA_CLIFF=1` leaves those out.
- **Tests** `[seacliff]` (`tests/test_sea_cliffs.cpp`): fills only, nothing outside the box, faded at its edges;
  the foot at the water, the top within the face's run, NO VOID: 90 m behind the top never 2.5 m under it, then
  down at most 1 in 2.5; height range; the shader's numbers are the header's; the shipped tiles hold the rule's delta.
  (`test_package_levels.cpp`'s race-track tile test now skips tiles away from the track.)
- **Limits**: the line was read at water level 20.9 (a different `water_level` setting leaves the platform dry or
  deep). A heightfield has no overhangs or caves; the beds are 1.2 m tile steps, softened by bilinear reading. The
  cliff-wall cells made before the tiles have streamed in (1.8 km reach) keep the old ground until made again. In a
  chart other than home's the tiles still apply (regions work anywhere); the colour zone is by home coordinates.
## The sea cliffs, round 2: the weak points (2026-12-14, agent "cliffs"; see "The sea cliffs: the land itself is the cliff")

- *beds* (`scl_colour`): uneven thickness (0.6 - 2.5 m), a gentle dip
  along the coast, beds that swell and pinch out (each base line wanders by its own noise), a colour that drifts along
  each bed between two tones, cross-bedding inside each bed (laminae leaning 15 - 25 degrees, each bed its own way, cut
  at its top); the pale tone is warm buff, and the walls' grey streaks and green-grey clefts (`rf_chalk_colour`) are
  warm. *The strip at the foot*: warm pale sand, darker and wet at the waterline - laid in `getMaterial` AFTER the shore
  tints (they had turned it grey). *Water in the cliff's shade*: over 0.05 - 7 m of water in the zone the water
  scatters the sky's light back turquoise (`terrain_rm_main_water.glsl`, lit by the sky only). *One call of
  scl_colour*: the near face (`terrain_rm_main_ground.glsl`) gives its colour share up to `getMaterial` in the zone
  (a second inlined call ran the terrain shader out of the compiler's ids again); the water pass takes a flat
  sandstone tone there. *Cliff walls on new ground*: `rockf::cliff_ground_changed` (called from
  `regions_ground_changed`) marks the cells over a tile that came, went or changed - the streamer makes them again,
  nearest first; a cell in the making there is thrown away. Their walls stand until the new ones are there (see "Rock that stays
  while its ground gets finer").
### The wild flora, round 2 (2026-12-14, agent "flora")
- **Coast**: a wider band - the sea's weight and up to 30 - 55 m over the water (grassy slopes, the sandstone clifftops at
  z -2400 .. -1400); more thrift (weight 3) and sea campion (1.5), density 0.70; marram only on the dunes (< 8 - 16 m up),
  the coast's gorse (wind-bent, low) only from 4 - 10 m up.
- **Gorse** (`build_gorse`): a dense rounded dome ~0.75 m x 1.1 m - 90 spiny sprays over its surface, three quarters
  with a yellow flower, a few woody stems inside, the leeward side lower.
  (2026-12-25: replaced by the **alpine rose**, `build_alpine_rose`, on the hills only. The gorse was loose leaves and flowers round five bare
  stems. The new bush is 54 leafy twigs on nine stems, two in five with pink bells; each of its three levels is built from the same twigs.)
- **Far woods**: the flora grid is now 40 x 40 nodes 16 m apart (±312 m; cache 64 x 64); the far turf takes a flower's
  colour only where the forest is known (the home tile's cover picture or the grid) and under 0.15 forest.
- **Paved shoulders**: on the home tile over 52 m (where the turf's height cut hides the lawn mask letting grass onto a
  highway's wide paved shoulder) the flora keeps 9 m off the hard ground's capsules, 2.5 m elsewhere.

## Thicker slab rocks by the streams (2026-12-14, agent "slabs")

- **The wish** (the owner: "the horizontal slabs of rock near river are too thin. make thicker variants. or less deep and same thickness. but more as one piece"). The dark, flat, faceted plates in and beside the streams were the home tile's LIMESTONE PAVEMENTS (`world_props.cpp`, the slab archetypes 1/4/7, mesh `world_props_meshes.inl build_slab_rock`): they stand on any level ground, and a stream's bed and banks are level. Up to four beds 0.2 - 0.29 thick (unit scale) on a ~2.2 wide five-sided footprint, each shifted up to 0.45 off the one under it, laid 3.5 - 8 m and squashed to 0.26 - 0.42: plates a few cm to 0.2 m thick, 10 m wide, fanned out like a dropped stack.
- **The rule** (`engine/slab_beds.h`, tests `[rock_rule]` "a slab rock is a few thick beds fused into one piece"): two or three beds 0.38 - 0.46 thick, each overlapping the one under it by at least 0.3 of its thickness (one body, no seam), its outline inside the lower one (no overhanging lip), the bottom under the piece's origin (sunk: no underside), a chamfer twice as wide (rounded lips). Pavements are laid 2.6 - 5.2 m and squashed 0.5 - 0.7 (`pavement_size` / `pavement_squash`, the same random calls: nothing else moves): a bed is 0.5 - 1.7 m thick in the world. The colliders follow the beds as before.
- **The worn kit's bank shelf** (`worn_shelf1/2`: three level slabs 0.55 thick at scale 1, stepping down): `place_river_worn` turned the piles below the stream's steps into shelves at about half size - 0.15 - 0.3 m plates stacked like dropped tiles - and the river's boulder band laid them at 0.45 - 0.75. Now a shelf whose slabs would come out under 0.45 m is a whaleback (one rounded piece) in the swap, and the boulder band lays a shelf at 0.82 at least (`slabrock::shelf_ok` / `shelf_min_scale`, test "a bank shelf is laid only where its slabs come out thick").

## The drawn ground and the ground under the feet (2026-12-24)

`hash21` (`shaders/road_field.glsl` and its copies in `terrain.vert`, `tuft_place.comp`, `grass_raymarch.frag`) is `precise`. The driver used to fuse its sums, so about one lattice point in 3000 wrapped from 0.999 to 0. The ground drawn there lay up to a metre under the one of `terrain_noise.h`: stones, plants and people hovered over a patch some ten metres wide, with black shadows beneath. A new copy of this noise needs `precise` too. No cost measured (ground pass 1.40 before, 1.33 ms after).

## Where the turf ends toward the sea (2026-12-29)

Off the home tile the grass began 1.2 - 2.6 m over the sea and the ground under it was green down to the sand at 1.2 m: along every shore a bald belt
of green moss, with the turf standing on its upper side like a kerb. One rule for both now, `shaders/shore_turf.glsl`: `shore_turf(xz, above)` = 1 turf,
0 bare, by the height over the sea with an edge that wanders by half a metre of height.

- **The ground** (`getMaterial`) goes over to `shore_ground` - sand with the slope's earth washed into it - in the scan's hollows first.
- **The turf** (`tuft_place.comp` `shore_k`) thins out by a hashed share and stands half as high at its end; its blades go straw-coloured
  (`grass_ground.glsl`).
- Nothing changes above 3.2 m over the sea, on the home tile, or on water at another level (rivers, the lake). A place that lies lower keeps its own ground
  (paving, lawns, the beach bar's raked sand are laid over this).

## Walking trails (2026-12-24)

Ten footpaths, 10.2 km: from the coast road to the old cabin, up the cone beside it, from the cabin to a spur on the volcano's flank and on to the crater's rim (3.3 km, 863 m up), round Lake Bruna, up to its west rim and along the terrace over its north shore, and from the castle's car park up the ridge, over to the Saddle, with a way down to the hill track. [home.trails](../../levels/city/world/home.trails) names each trail's points and how much it is walked. [make_trails.py](../../tools/trails/make_trails.py) does the rest and writes `home.trailnet` (4.3 MB, 15 s):

1. **The way** is the cheapest walk over the land's own heights. It keeps off lava, water, roads and the giant boulders (`vibe_roadbake --at <file> --avoid`), and the script prints a line that starts with `!!` where it could not. Steep metres cost more, so a face is taken in bends.
2. **Feet** wear a tread, wider where it is steep, with a second line beside it in stretches.
3. **Rain** runs over a strip 8 m wide, in the land's real slope with the tread in it. A drop cuts where it runs fast, bare earth far sooner than sod, and lets go of its load where the slope eases: gullies down the steep treads, fans of silt below them. Banks steeper than earth holds slump.

**What stands on them.** Where a stretch is steeper than 19 %, the script lays logs across the tread before the rain runs, so earth collects above each and the drop below it is scoured. `post`, `arm` and `cairn` lines (and a trail's `cairns <m>`) in `home.trails` put signposts at the heads and meetings (and `bench` a bench that looks at a point), with distances measured along the trails, and cairns on open slopes. The script writes all of it to `home.trailthings`; [make_things.py](../../tools/trails/make_things.py) (Blender) makes the models, one set of boards for each post, into `levels/city/trails/things.mesh`; `places/trail_things.cpp` gives them to an object field. With `stone 1` a trail's steps are slabs, for land above the trees. Poles, benches and cairns are solid, steps are walked over. Trees keep 3 m off (`trails::kTree`), so that low boughs leave the way free. After a change to a post, run both scripts.

The game computes none of this. [trails.glsl](../../shaders/trails.glsl) looks a point up in the file's own words (scene and plant binding 84): bare earth, height, washed stones, silt. The ground reads it while it is baked, so a frame hardly pays for it: 0.2 ms of 11.5 on the cone, where the face is too steep to be baked (3440x1369, with and without `VIBE_NO_TRAILS=1`). A cell with no trail costs one read. `tuft_place.comp` keeps blades off the tread and lays stones in the gullies. Trees, rocks and props keep clear through `world_track_works` (`trails::Net::within`).

**Footpaths the world finds by itself (2026-12-26).** [find_trails.py](../../tools/trails/find_trails.py) (about a minute) reads the `find` block of `home.trails` - how many, how far apart, how long, from which car parks (`from <place>`) and along which roads (`road <name>`) - and writes [home.trails.found](../../levels/city/world/home.trails.found) in the same words; `make_trails.py` wears both files' trails. A walk starts beside a car park's paving or on a level verge; it goes to a top that stands over its surroundings or to a bank with a view over water (a look round over 24 directions says what a place is worth); it never crosses a road, water, lava, a boulder or a place's outline, and keeps `clear` metres from every other trail. Where the land has a second way back it is a round (`_b`). Views and water take turns. Nothing is random: the same land gives the same paths. Now seven walks, twelve ways, 11.6 km: from the Poppy cafe, Afterglow, the sports centre, the sea lookout, Raven Point and twice from the coast road. The ten trails above are unchanged to the byte. More or fewer: `paths <n>`, then `find_trails.py`, `make_trails.py`, `make_things.py` (the boards), all with a fresh `vibe_roadbake`. Hikers walk these too. Cost of all trails standing on them: 0.3 ms of 22 (3440x1369, full quality, mean of ten views). `home.trailnet` is 23 MB; the strips are given to the graphics card and not kept in main memory (`trails::take_words`).

**Along rivers, through woods, up slopes (2026-12-26).** `river 4` in the `find` block asks for walks that follow the water: along the banks of the streams ([home.streams.laid](../../levels/city/world/home.streams.laid), the game's own courses, written by a run with `VIBE_DUMP_STREAMS=<file>`; write it again after a change to `home.streams`) and of the big river, 5 to 20 m from the edge. Where such a walk changes sides there is an `over` line: a plank bridge (`deck_`, `rail_`, half a metre a piece), or stepping stones (`ford_`) where the brook is shallow and narrow. Pieces stand at a height of their own; `trails::overs` gives walkers the floor (`car_ground.cpp people_ground`), the rail stops nobody. `VIBE_TRAILS_CACHE=<folder>` keeps the answers about the ground between runs of the finder.
Each segment's 8th word says how much wood stands round it and how wet it is (`g_trail_lie`): needles, leaves and moss at the sides with a paler trodden middle, dark mud by the water, roots over the tread (`root_`), and in a wood no ferns and fewer blades within about a metre of the middle (`tuft_place.comp`), or the plants would close over the path. On slopes the turns stay sharp, and worn short cuts (`<trail>_cN`) run from leg to leg; hikers are not sent along them. A model's name has to fit 31 letters in `things.mesh`, so found names are cut to 11: a longer one ends the reading of the file, and everything after it is missing. Walking test: `tools/dev/courses/trail_crossings.course`.

**Hikers' camps (2026-12-26).** `camps <n>` in `home.trails`: `make_trails.py camps()` looks beside every trail for level, dry ground 11 to 19 m off it, rather in the edge of a wood and by water, away from the places and the trail's ends, no two within 1.1 km. Each camp gets a short trodden way and a trodden round (a short trail of its own, `camp_N`; hikers are not sent along it), a fire, three hewn logs, two or three tents, firewood and what lies about; `camp` and `seat` lines go with them into `home.trailthings` ([camps.h](../../src/engine/camps.h) reads them). No tree, bush or boulder stands within 6.9 m of a fire. The models are kinds of the trails' object field, so they stream like the logs.
The fire is [camp_fire.cpp](../../src/engine/vk_engine/places/camp_fire.cpp): flames, thin smoke, sparks, one light with a shadow and the crackle ([make_campfire.py](../../tools/sound/make_campfire.py)) of camps within 260 m; high at night, lower by day and in rain. It is not one of `gpup::add_fire`'s, which the fire brigade puts out. The last four of the 14 hikers are campers (`npc_people.cpp step_camper`): they sit at the camp nearest to a player, so the number of camps costs nobody. Two are out in the middle of the day, all sleep from two till six. `VIBE_LOG_CAMP=1` names the nearest camp. Tests: `[camps]`.

The relief is drawn, not walked: feet, wheels and physics use the land without it (it is at most a hand deep on screen). Trails are not roads; no traffic knows them. After a change to the land, the roads or `home.trails`, build `vibe_roadbake` and run the script. `VIBE_NO_TRAILS=1`: none. Tests: `[trails]`.

## Fireflies (2026-12-27)

On warm, dry evenings fireflies glow in the woods and along the river: most from dusk to one o'clock, a few until the morning, none in winter, rain or a strong wind, or high up. The rules are [fireflies.h](../../src/engine/fireflies.h): the land in squares of 4 m, one or none in each by its own number, thick in drifts of some 40 m and thin between them. One is only seen while it glows, so nothing is stored: when a square's clock (the shared one) comes to a flash, [fireflies.cpp](../../src/engine/vk_engine/places/fireflies.cpp) asks what the land is there (`world_forest`, `world_river_distance`, `wc::stream_distance`) and sends off one GPU particle (`gpup::Firefly`) that dips and swings up over 1.6 s. Seen to 70 m. They light themselves only, not the grass. `VIBE_NO_FIREFLIES=1`: none, `VIBE_LOG_FIREFLIES=1`: once a second how many. Tests: `[fireflies]`.

## Ducks (2026-12-27)

Mallards live on Lake Bruna and the calm reaches of the rivers: pairs, small groups of drakes and hens, and hens with a line of ducklings. The rules are [ducks.h](../../src/engine/ducks.h). A square of 95 m has a family or none by its own number; near the eye a few places a frame are tried for a round of water of 4 to 9 m that is deep and slow enough. Every bird's way in that round is a sum of the shared clock (they up-end, preen, look about), so only a fright is state: from 15 m they swim off, along the bank and never onto it; from 6.5 m, or at a shot (`wildlife_noise`), they fly up and stay away for two and a half minutes. Only players and shots frighten them; townspeople on the bank do not. Beyond 45 m a family rides one water level, asked for four times a second. In winter the lake and the old river freeze, and they live on the running rivers alone. A mother stays with her young and hurries off over the water. [ducks.cpp](../../src/engine/vk_engine/places/ducks.cpp) draws them the way of the butterflies: one model ([make_ducks.py](../../tools/outdoor/make_ducks.py)), read when a family is near and given back after the last has left. The quack is `assets/sounds/duck_quack.wav`, generated for the game. `VIBE_NO_DUCKS=1`: none, `VIBE_TEST_DUCKS=<m>[,<deg>[,1]]`: beside the nearest, `VIBE_TEST_DUCKS_SCARE=<frame>`: a shot. Tests: `[ducks]`.

## Snow: prints all year, burnt banks, stones that stand in it (2026-12-24)
- **Prints in the old snow.** The high ground's snow lies all year; prints were only made and drawn in winter's sheet. `render/environment.cpp` `old_snow_at` lets a foot leave one there, and `terrain_rm_main_light.glsl` "PRINTS IN THE OLD SNOW" presses it: after the old snow is laid, or the snow paints over it. Winter's prints take their slope over 18 mm instead of 50 mm (a sole is narrower than a wheel's rut).
- **No white caps by the lava.** `volcanic_ground.glsl` `brunaBurnt`: where the lava has burnt the ground there is no snow in the ground's own colour either, so nothing that is drawn from it (stones, rock tops) wears it.
- **A stone's foot in winter.** The snow is up to 0.4 m deep. `cube.frag` "WINTER: THE SNOW RUNS UP THE FOOT OF A STONE" turns the surface just over the snow up, so the lighting pass lays its snow there (`ground_paste.glsl` `gp_snow_depth` - keep in step with `snow_layer_h`). The stone carpet (`scatter.vert`) leaves out every stone that would stand less than 0.42 m out of the ground at full snow.
- **Boulders below the mountains** (`engine/giant_boulders.h`): blocks that came down, whole, split in two with fresh faces, slabs and tall ones, at the foot of the volcano and of the other mountains. `VIBE_LOG_ROCKS=1` lists them.

## The quarry's walls close up (2026-12-29)

Six faults at one wall, each with its own cause:

- **Stones in the air above a rim** (`terrain/fine_ground.cpp`). The stones' fine heights are an offset from the height map, and the offset
  was taken from the line between samples a metre apart, while the card's home tile has one every half metre: at a bend the difference was
  counted twice. `make` now lays the line between the same samples the card reads (`tile_per_m`).
- **Loose stones on a wall** (`tuft_place.comp`): none over 67 degrees, all of them under 53.
- **Square patches with hard borders** (`rock_fracture.glsl`, `terrain_rm_main_ground.glsl`): the blocks between a rock's joints each tilt a
  little and have their own tone. Two things went wrong. Where a joint lay in the face itself there was no crack to hide the change: tone and
  tilt now meet at nothing there. And in the sandstone and the red rock the tilt was kept while the colour, with the cracks' dark in it, was
  replaced. Those rocks have no blocks now, as their meshes have none (tried: the dark laid over their colour too - in the shade the walls
  looked like masonry), and the wall is spared the sum.
- **Dotted dark specks** (`terrain_rm_main_light.glsl`): the raised stones' shadow on each other marches over the baked heights, a picture
  from above. A wall has no place in it. Not asked for over about 55 degrees now, which also spares those pixels eight reads.
- **Orange stripes every 75 cm** (`quarry_region.glsl qr_face_key`): drill marks are now one hole in three, each with its own length and
  height, wandering and weaker.
- **The lip wore the flat ground's picture, drawn out down the wall** (`terrain_rm_heightfield.glsl rm_patch_hit`): in the quarry the patch
  mesh gives way to the formula from 5 cm off instead of 30, within 12 m, back to 30 by 28 m. (Kept at 5 cm further out the coarser mesh and
  the formula's own shade ate the sunlit lips away in patches.)

## Grass between the meadow and the snow (2026-12-30)

A survey of places nobody had looked at closely found the same thing on every hill: the meadow ends at 52 to 75 m, the green of the ground
at the snow line, and between the two lay a smooth green carpet without a blade.
- **`tuft_place.comp` `hill_turf`**: a thinner (0.42), shorter (0.58) turf up to 100 to 112 m, where the slopes turn brown. Rocks, heath, bare
  earth and the long range keep their own rules. *Measured* (RTX 4080, 3440 x 1400 at half scale): +0.6 to 0.7 ms on a green hill, +0.0 to 0.2 elsewhere.
- **Beside a cut track** (`cut_track.h regrown`): the whole earthwork was kept bald, though the ground shader paints most of it green. Only the
  bed and the cut bank's raw face are now; the shoulder's edge, the ditch and the fill have a thinner cover (`veg_stream.cpp`, and the home tile's
  picture in `terrain_textures.cpp`).
- **Laid turf on a slope** (`terrain_rm_main_ground.glsl`, `kGlTurf`): it was laid from above, so a bank by a yard was a smear, and its contrast was meant for
  the grey of a wild meadow: on a lawn's own green it made emerald flecks. On the slope's own plane now, its colour mostly the lawn's.

## The ground's relief round the eye, and how its layers meet (2026-12-30)

Plain earth and moss at the feet had no relief at all, rock and scree a speckled one, and on slopes the ground looked dragged past.

- **One march for all ground** (`terrain_rm_bake.glsl bk_march_begin / bk_march_step`, called from `rm_near_march` in `terrain_rm_heightfield.glsl`):
  the view ray is followed, within 9 m, into the height the baked picture holds beside the colour. In that picture all layers are already laid over
  each other by their heights, so in every border what stands higher in the colour is what stands higher in shape too. It took the place of the
  march of rock's and scree's own scans; leaves and needles keep theirs (`rk_march_*`), mixed over it. Kept ground (lawns, paving) stays flat.
- **Read from the third level, 3 cm a texel, at every distance.** From the finest one every grain of the scan stood up to its full height: needles,
  each with one texel's colour drawn out along its side. The grain is the normal's business. Height at most 6 cm, 0.4 of what the displacement uses.
- **Along the ray as it left the eye, over the mesh.** The hit is put on the formula straight above or below the mesh, which bends its ray; the ground pass
  has the ray as it was. What was marched along the bent one was drawn out down every bank. The mesh's slope is taken from the way from the EYE to the
  pixel and its neighbours: from places on the map it was a tenth off (1.5 km out a number holds a tenth of a millimetre, a pixel at the feet is one), and
  every pixel marched over a slope of its own - the speckle there had always been on rock and scree.
- **It stands out square to the land, not straight up.** The hit record (z, w, and y from 4 up) carries the way back from the hit to the land under it
  (`g_relief_off`): there material and light are asked for (`pos`), at the hit it is drawn (`pos_drawn`).
- **None on steep faces**: fades from 28 to 45 degrees, by the picture's slope and by the mesh's. Lumps on a steep face show their sides, and those have no
  colour of their own. Nor nearly along the ground: over a crest the march's window ends under its tallest lump - a black hole.
- **The displacement round the eye** (`ssdm_near.glsl`, one rule for `ssdm_ground.frag`, the shadows' `pos_drawn` and the stones' height): it used to turn
  its push toward the eye. A push along the line of sight moves nothing on the screen, but it hides: small stones went under, and grass had teeth along its
  edge. Now the height itself is turned down.
- **Scans on slopes** (`road_at.glsl rm_slope_proj`): four directions, the diagonals too, not two. And the scan's own grain lies over the two finest baked
  levels on a slope as well: seen from above their texels are too long there. The brown rock got yellow stripes from it: since 2026-12-28 the bake laid
  the new rock scan and the frame the grain of the OLD one, a mossy rock. Both take them from one place now (`kGlRock`, `kGlScree`).
- **The bumps' own shade without noise** (`rm_bake_relief_shadow`): eight equal steps toward the sun, under a low one 11 cm each, over a picture of 7.5 mm,
  the gaps hidden by a shift per pixel - always the same one, so nothing evened it out: black chessboards beside every clod. Now the steps grow (x 1.66)
  and each reads the level whose texels are as wide as the way to the next. The first is over two texels: pits a finger wide were ink spots.
- **A small stone's edge comes from its formula** (`bake_edge`): with a bank half a metre from the eye a texel of the finest level (1.9 mm) covers four
  pixels, toward the corner of a wide view nine, and grit two or three texels wide lay there as blurred squares. The picture still gives the colour, read
  from inside the outline (or outside it), the formula the outline and the facets. No read of the picture more. Only where a texel is over 1.3 pixels
  of the finished picture, measured by DEPTH and not by distance: standing on level ground nothing changes.

  Not under snow: the formula does not know what lies on a stone and drew its outline on the white. Winter's ground is drawn by the full shader
  (`terrain_raymarch.frag`), not by `terrain_ground_read`, and that one is ready only from the second start with a new shader: take winter pictures twice.
- **What falls from the trees lies between the stones** (`terrain_rm_main_ground.glsl`, after the scree): the wood's floor was weighed against the earth
  only; rock and scree came over it later, and the leaves ended across them in one line. Now the leaves' height meets theirs, and under the outer
  crown lies a loose fringe (`wf_site` w), in the low places first.
- **Each scan is weighed by its own lows and highs** (`rm_h01`, `kSpan*`: the 5th and 95th hundredth of its height picture). The scree's runs from 0.40 to
  0.62, the leaves' from 0.17 to 0.76, rock's from 0.24 to 0.89. Compared as they are, all stones won or lost at one place: "the higher one shows"
  drew a line. A new scan needs its span measured before it is laid by height.
- **The scree's palest stones are held down** (0.42 of what they stand over the mean): they burnt out white under loose stones half as bright.
- **A tree by itself has no round mat any more** (`near_ground.h under, with_foot`; `near_ground.glsl near_trees1`): beyond the home tile a byte of the cut
  mask says a tree's foot or the crowns' cover, not both, and every foot stood for a whole crown to its last metre. A foot's share runs out now, its
  border wanders (`wood_floor.glsl`), and where the crowns take more than that theirs is kept. Test `[kept]`: from the stem out the cover never jumps.

*Measured* (RTX 4080, 3440 x 1400 at half scale, old and new): a mossy bank with a brown face at the feet `terrain_hit` 3.06 -> 1.92 ms; meadow, castle car park,
scree by the road +-0.03; `w_ssdm` 0.02 to 0.06 less. The baked height is one picture where the march of the scans read two or three. The shade without
noise and the stones' edges: `w_terrain_read` +0.09 to +0.17 on banks at the feet, `terrain_hit` 0.06 to 0.29 less, the whole frame the same.

How to look at it: `VIBE_NO_ROCK_RELIEF=1` is the ground without the march. Compare on level stony ground, on a bank of 40 degrees and over a crest: each showed
a fault the others did not.
