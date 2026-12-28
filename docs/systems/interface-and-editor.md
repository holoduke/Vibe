# Interface and editor

[Architecture overview](../ARCHITECTURE.md)

## Save retries and editor settings

The [autosave timer](../../src/engine/autosave.h) waits half a second
after a settings edit and requests a checkpoint every minute even if the
sun is moving. A failed settings replacement or background world write
gets a retry after five seconds of play. A successful manual save clears
that retry. The window placement is marked saved after the file closes
and its replacement succeeds. An unreadable world stays protected.

[Settings I/O](../../src/engine/settings_io.h) writes the shortest decimal
that preserves each float, including distant player coordinates. Boot and
reload use the same bounds for vegetation density, camera shake and render
scales. The editor remembers the Zones tool and supports a 60 metre radius.
Use the `[settings]` and `[live]` tests for these paths.

## The pause menu: Resume, Restart, Location, Settings, Quit (2026-12-06)

The owner: "Make a proper menu. The menu should have restart, location (we can select location), and settings. Put our current settings under that menu. Make it graphically nice." Until now Esc opened the settings window itself (a draggable ImGui window with Resume / Restart / Quit buttons on top).

- **Where what is**: the LOGIC is `game/menu_nav.h` (no engine types, tests `[menu]` in `tests/test_menu_nav.cpp`): the pages (`Page`: Main, Confirm, Location, Settings), the chosen entry, what an `Input` does (`step` -> `Cmd`: Resume, Restart, Travel, Quit), a held direction's repeat (`Repeat`), the fade (`fade_step`) and the journey to a spot (`Travel`: Out - Hold - In). The PICTURE and what the commands do is `vk_engine/ui/ui_pause.cpp` (`build_menu_ui`, `menu_keys`, `game_restart`, `menu_travel_*`); its state is the file's own (`g_pm`), nothing of it is in `vk_engine.h` but the functions. The SETTINGS window is what it was (`ui_menu.cpp`, now `settings_window_ui(rect, font_scale)`): its banner and its Resume / Restart / Quit row are gone (the menu has them), it has a Back button, a fixed place in the page's layout and no saved position.
- **The keys**: `InputFrame::nav` (`window.cpp`, beside `menu_key`) - up / down / left / right / accept / back as levels, read straight from the keyboard (arrows or W S, Enter or Space, Backspace) and the pad (D-pad or left stick, A, B) in every pad mode, not bindable; Esc and Start stay `menu_key`. `menu_keys` (from `loop_handle_keys`) hands them to the menu; the menu makes presses of them at draw time, where the entries' rectangles are known for the mouse (the entry under a MOVING pointer is chosen - a pointer lying still does not take the choice from the keys; a click presses). Esc / Start / B lead one page up and out of Main back into the game. The button that closed the menu is not the game's while it is still down (A is not a jump, B not a crouch).
- **Restart** asks first (Cancel is the default). `game_restart`: PUT BACK - the player on foot at the level's first spot (out of any car), full health, no flying, the first weapon in the hand, no reload or crouch half done; alone, every players' car as new (`car_damage_reset`) and back in its bay (the driven car leaves the physics and is un-posed, so `jeep_tick`'s first placement runs again for all of them), crashed aircraft made again at once. NOT PUT BACK - the world's own state (craters, broken walls and glass, wrecks of the traffic, the people, the clock, the weather) and the settings: there is no saved "start of the world" to go back to. In a session with other players only the own player starts again (the cars and the world are everybody's). At an aircraft's controls Restart and Location refuse with a line on screen (there is no way out of a flying aircraft but landing).
- **Location: a level's spots are a file** - `levels/city/world/home.travel` (`game/travel_spots.h`, tests `[menu]`): `spot <id> "<Name>" at <x> <z>` or `place <a place of home.places> [offset dx dz]`, `yaw`, `note "..."`; a line that is not understood refuses the file with its number, a place the level does not have leaves that spot out with a warning. No heights in it. 14 spots today (the chapel = the start, the castle car park, the hill track's pull-out and saddle, the airfield, the quarry, the service station, the launch site, the works depot, the race track's paddock and grid, Shoreside, the hospital, the tower). The page: the list with each spot's distance, and a MAP of the level made once from the ground formula (96 x 96 cells: land by height with a little relief shading, water, the coast road's course, every spot a dot, the chosen one ringed and named, the player an arrow).
- **The journey** (`menu::Travel`, `menu_travel_tick`): the picture fades to black (0.22 s); behind black the player is put at the spot on `people_ground` and HELD there (no falling through ground that is not there yet) for at least 0.45 s and 24 frames and until no place of the places stream is being read or built (at most 4 s); then he is SET DOWN at the nearest of 81 points round the spot (`travel::ring_offset`, rings 3 m apart to 30 m) that is dry, level (`level_enough`), under the open sky (five rays down from 30 m: no roof, canopy, car or prop over it) and free of vehicles and people (`vspace_free`); the picture fades in. The upscalers see a camera cut by themselves (`upscale_inputs::camera_cut`) and the network a teleport (multiplayer.cpp `teleport_hold`). Travelling from a car's seat gets out first; from another part of the planet it goes home first (`globe_go_home`).
- **The look** is the HUD's (`ui_gamehud.cpp`): Bahnschrift, capitals, a dark ground, amber for what is chosen (the in-game HUD itself left amber on 2026-12-07 - "The HUD's look (2026-12-07)"; the menu keeps it for now) (a slanted amber bar with dark text that grows in; the entries come in one after the other), every size a share of the picture's height (1280 x 720 and 4K are the same layout), the whole menu fading in over 0.16 s and out over 0.12 s. The game behind it is DIMMED (darker to the left where the text stands), not blurred: a blur needs the finished picture as a texture for the UI pass, which this renderer does not keep - not built. The settings window wears the same colours (pushed round `settings_window_ui` only; the terrain editor's panel keeps the old ones) and its text is scaled with the picture's height. Main says the time and the nearest spot. The line along the bottom shows the keys of the device last touched (A / B glyphs on a pad).
- **The world** stands still behind the menu alone and goes on in a session with others (`world_runs`, as before).
- **Hook**: `VIBE_TEST_MENU=<page>[:<entry>]` - `main`, `restart` (the question), `location[:<n>]`, `settings`; `controls` / `cpad` / `weather` as before (the settings on that tab); `go:<spot id>` travels there at frame 60 and `dorestart` restarts at frame 60 (no menu). `[menu]` lines in the log say where the player was set down and after how long.
- **Not done / not verified**: no picture per place in the list (the map stands for it); the spots' `offset`s were typed from the level's file, not walked - the safe-ground rule is what keeps a spot out of a wall; a real controller was not used (the synthetic one and the keyboard); 4K was not looked at (the layout is in shares of the height by construction).


## The HUD's look (2026-12-07)

The owner: "make the HUD nicer. don't like that orange colour. score can be removed. don't show the word cash. also that
weapon info on the right - not sure why you want to show that."

- **One look, one file**: `src/engine/vk_engine/ui/hud_style.h` (namespace `vibe::hud`) holds the colours and the shapes
  every HUD drawer uses: `text` (a soft two-step shadow that reads on sky and snow), `text_c`, `spaced` (letter-spaced
  labels), `panel` (translucent dark, 6 px corners, a hairline edge), `key_prompt` ("[E] OPEN": a light key cap with the
  key in dark, the action in white), `message` (a line on a panel: "YOU BOUGHT A TEA - $2"), `fade`, `mix`, `scale`
  (H / 1080, clamped 0.6 .. 2.5 - 1280 x 720 and 4K are the same layout). A new HUD element takes these, not its own.
- **Colours**: white `kText`, soft grey `kSoft`, grey `kMute`, panel `kPanel`, hairline `kLine`; colour only where it
  means something - `kBad` red (low health, a blow, failure, "not enough cash", the last three seconds of a countdown,
  WRONG WAY), `kGood` green (money in, GO, a prize), `kMission` yellow (the mission: its icon on both maps - it was amber -
  the dot on the label over its circle, the winner in the results), the waypoint's pink. No amber chrome anywhere in the
  HUD. The full map keeps its own colours (roads, icons, the race track's brown); its chrome (title, scale, compass,
  legend, keys) wears the HUD's panels; north is white. The pause menu still has its amber (not part of this round).
- **Health** (bottom left, `ui_gamehud.cpp`): a small panel (54 px at 1080) with a heart, the number and a thin bar; a
  blow outlines the panel red for 0.6 s and the part just lost stays red on the bar, then runs out; at 30 or less the
  heart, number and bar pulse red. Its place is `hud::kHealthLeft / kHealthBottom / kHealthH`; the minimap (radius 104 s)
  stands on it.
- **Cash** (top right): the amount alone ("$20", the one wallet `player_cash()`), shown in every playing view
  (`HudSet::cash`; not over the full map or in the rocket's camera; tests `[hud]`). A change tints it green / red for 0.7 s
  with a small lift and shows the change under it ("+$150", "-$3"; changes within 2.2 s add up) fading out. The race HUD
  and the caravan's prompt no longer draw cash of their own.
- **SCORE** is not shown anywhere (the counter `score_` still counts).
- **The weapon panel bottom right is gone** (name, ENERGY, the infinity sign, SCORE). Every weapon has unlimited charge, so
  no count is shown; a weapon with limited ammunition would show its count on its tile. The light's level ("2/4") stands
  on the LIGHT tile; the air strike's state (CLICK TO MARK / AIM AT THE GROUND / STRIKE INBOUND / BOMB AWAY in red) is a
  small spaced line under the crosshair.
- **The weapon bar** (bottom centre): five tiles of 56 px (the one in the hand 64, outlined white, its name over it in
  spaced capitals, the key small in each corner); it shows for 3 s after a change of weapon (or the start) and fades out in
  0.6 s; any switch brings it back. `VIBE_TEST_HUD_BAR=1` keeps it shown (pictures).
- **Prompts** (doors, bed, jukebox, rocket launch, "DRIVE" at a car, the caravan's "BUY ..."): all `hud::key_prompt`, at 62 %
  of the height. Messages: `hud::message`.
- **The race HUD** (`race_game.cpp minigame_hud`): the label over the circle, the armed prompt, the crew line, the start
  lights (smaller; unlit lamps are hollow), the lap / places panel (the player's row lit white), WRONG WAY etc. in red, the
  results (the winner's place in the mission yellow, prizes green) - all on `hud::panel`, white and grey.
- **The speedometer** (`jeep.cpp jeep_hud`): bottom right (the weapon panel it stood over is gone), in the HUD font; the
  revs' arc and the turbo's arc white / grey (the turbo bright while it boosts), red only for the needle and the revs'
  limit.
- **Not changed**: the frame-rate block top left (a developer's), the aircraft cockpit's green HUD (`pilot.cpp`,
  `air_combat.cpp`), the edit-mode tools, debug overlays, the pause menu.
- **Pictures**: `build/trshot/hud_b_*.png` (before) and `hud_a_*.png` (after): on foot at the dirt track, a purchase at
  the caravan (`VIBE_TEST_SPOT_BUY`), the race (`VIBE_TEST_RACE=run`), the full map (`VIBE_TEST_MAP=4`).

## Island destinations and road signs

The [map and radar](../../src/engine/vk_engine/ui/ui_map.cpp) use the [place list](../../src/game/world_map.h)
for Northbank Circuit, West Court Sports, the fire station, Port Shoreside, Gannet Rock, Gull's Eye Range,
Kestrel Court, Westvale Recycling and the tow yard. The race loop and pit lane come from
`northbank.track`. Mount Bruna marks the crater. The upper turnaround is the travel destination
at the end of the road. Bruna Pass and the lookout car park remain visible on the island overview.
Labels try either side of a pin and small shifts around neighbouring icons before being hidden.

[Road furniture](../../src/engine/vk_engine/places/highway_furniture.cpp) passes Bruna's surveyed
centreline to the [sign generator](../../src/engine/road_signs.h). Traffic routes stay unchanged.
The west ring turn shows 23 km to the lookout and 25 km to Mount Bruna. The last stretch to the
turnaround is about 1.7 km. [Home's sign rules](../../levels/city/world/home.signs) set a 40 km/h limit,
bend advisories, parking notices on each approach and a warning before the road ends.
On the descent, the boards give the distance to the Coast Road junction.
`repeat 5000` puts distance boards along the pass in both directions. The first is the usual
confirmation distance from each end. Boards must have ground under both posts, so their final
positions and the distances printed on them can shift. Repeated boards can shift by up to
one fifth of their interval, capped at 1 km. A fingerpost lists at most four nearby
destinations. Advance boards can carry more.

Use `VIBE_TEST_MAP=14.5,0,180` for the island and `VIBE_TEST_MAP=4.8,1460,3100` for the
southern junctions. `VIBE_LOG_SIGNS=1` lists the final positions and board text.

## The map: a minimap and the full map on M (2026-12-07)

The owner: "add a minimap. also an interactive map with M. make that really nice. with panning, zooming and POIs."

- **Where what is**: the RULES are `game/world_map.h` (no engine types, tests `[map]` in `tests/test_world_map.cpp`): the full map's `View` (middle + metres a pixel; `zoom_about` keeps the point under the cursor, `clamp_view`, `ease_mpp` the smooth zoom), the minimap's reach by speed (`minimap_reach`: 110 m on foot, 180 - 520 m in a car by speed, 900 - 2400 m flying), what a point of interest is (`Poi`, `poi_for_place`: the level's place ids that are one, with a name and a rank), a road's class by its width class (`road_class`), a cell's colour (`land_colour`: height tint, soft relief lit from the north-west, sand by the water, woods, water by depth) and labels that are kept apart (`declutter`). The ENGINE's side is `vk_engine/ui/ui_map.cpp` (its state is the file's own, `g_map`).
- **The picture is made from the world's data, never by hand**: the ground formula (`world_ground_height_natural`), the woods' rule (`world_forest` x the places' `woods`), the sea level, the river (`world_river_distance`), the level's paved places (ids with `paving`, `car_park`, the paddock, the grid, the station) and the beach's sand, the airfield's aprons and runway (`engine/airfield.h`). Baked on LONG jobs (`jobs::run_long`, bands of rows), two layers: BASE over the whole map (the box round every road, place and spot, 700 m more round it; at most 2048 px a side, ~2-3 m a pixel), and DETAIL - 1024 px at 0.9 m round where one looks (the player for the minimap while its reach is under 260 m, the view's middle on the full map closer than 2 m a pixel), made again when that point has moved 230 m. The world's SIGNATURE (the roads' lines, every place's outline, the spots) is looked at every two seconds: when it changes everything is gathered and baked again - a road or a place added or moved shows without a restart. The finished picture is uploaded on the main thread (`upload_texture_from_pixels`, mips; PQ-coded on an HDR10 screen, uploaded again when that changes).
- **On top, as vectors** (crisp at every zoom, `draw_lines`: thinned to a point every 2 px, clipped to the minimap's circle): every line of `engine/highway.h` by class - highway / ramp (yellow, dark casing), lane (white), dirt road and cut track (tan), the race track (brown) - their real width but never thinner than a readable line; the stream (`wc::stream`); the points of interest (a round badge per kind with a glyph drawn by `draw_icon` - castle, fuel, beach bar, dirt track, power station, launch site, airfield, hospital, quarry, town, works depot, tower, car park; travel spots as small diamonds; the mini game's circle as a star while a race can be started; the waypoint as a pin); other players (green dots); the player's arrow.
- **The minimap**: round, bottom left over the health panel (`hud::kHealthBottom + kHealthH` in `ui/hud_style.h`; radius 104 s), turning with the view (up = where one looks; a white-ringed N on the rim), a textured 64-sided disc (`PrimReserve`, uv from the world) - the detail layer when it covers the disc. The mission and the waypoint are pinned to the rim when beyond; the waypoint's distance over it; a waypoint is cleared within 14 m. Hidden in the menus, on the full map, in the rocket's view (`HudSet::minimap`), away from home's country, with the setting off (Game tab, "Minimap", saved as `minimap`).
- **The full map**: `M` (action `map`, rebindable; the controller: the pause menu's new MAP entry - `game/menu_nav.h` `Item::Map` / `Cmd::Map`) or the menu. While it is open the state is `Paused` (alone the world stands still; with others it goes on, `world_runs`), the HUD's mode is `FullScreen`, the pause menu does not draw (`build_menu_ui`) and does not take the keys (`menu_keys`). Mouse: drag pans, the wheel zooms to the cursor (smooth), right click sets the waypoint (on it: clears it), hover shows a card (name, distance, note), a click on a travel spot travels there (`menu_travel_to` in `ui_pause.cpp`: the Location page's journey; refused at an aircraft's controls). Keys: W A S D / arrows, Q E / - + / Page Up Down, Space = to the player, Delete = no waypoint, M / Esc close. Controller: left stick pans, right stick or the triggers zoom, A travels to the spot under the cross, X the waypoint, Y to the player, B / View close. Labels by zoom (rank 0 always, all of them closer than 2.5 m a pixel), with a white halo; a kilometre grid, a scale bar, a north mark, a legend, the keys of the device last touched along the bottom.
- **The mission label** (`levels/city/code/race_game.cpp`, the label over the dirt track race's circle) shows CLOSE UP only since the same day: whole within 40 m, fading out to nothing at 55 m (`game/minigame.h` `label_alpha`, tests `[minigame]`); it was seen from 600 m. From afar the map shows where the race is.
- **Cost**: the minimap's drawing ~0.1 ms of the frame's CPU, the full map's ~0.3 ms (not measured with the profiler: the counts are a disc, a few thousand road points thinned, a few dozen icons). The bakes run on the long jobs and are logged (`[map] map/base: N x N px baked in ... ms`).
- **Hooks**: `VIBE_TEST_MAP=<metres a pixel>[,x,z]` opens the full map at frame 5; `VIBE_LOG_MAP=1` logs what was gathered.
- **Not done**: no picture per place in the cards; the minimap does not show the NPC traffic; the map is home's country only (away on the planet the minimap hides and the full map says so).
- **The whole world, not a square (2026-12-08; the owner: "in map view show much more of the world. now its just a square. don't allow of course to pan further")**. *Cause*: the only picture was the BASE layer over the content's box (roads, places, spots) + 700 m, ~10.8 km square, and the farthest zoom put that square at 80 % of the screen's height on a flat sea-blue - beyond it the land just stopped; the pan only kept the view's MIDDLE inside the box. *Now* (`game/world_map.h` `world_bounds`, `max_mpp`, `clamp_view(view, bounds, half_px)`; tests `[map]`): the map's WORLD is the content's box and `kWorldReach` = 12 km of country and sea round it (~35 km a side; `MapState::world`), drawn from a third layer, the OVERVIEW (1536 px a side, ~22.6 m a pixel, five octaves; baked on the long jobs with the base, ~3.9 s in the background, 9 MB here and ~12 MB on the card with mips), under the base and the detail. The farthest zoom is the one where the world still fills the screen (`max_mpp`: 27 m a pixel at 1280 x 720; `kMaxMpp` 24 -> 64 as the outer limit), and the SCREEN's edges stop at the world's edges (`clamp_view` with half the screen), so no edge of the world and no empty blue is ever in sight. The minimap draws the overview under everything too, and the base and the detail only where they cover its whole disc (the base's clamped edge texels were smeared over the disc when flying out of its box). Pictures: `build/trshot/air_map_far.png` (farthest zoom), `air_map_edge.png` (panned past the south-west corner: held there).

## The world editor hidden from players (2026-12-07)

The owner: "hide the edit mode for now." The editor's code stays; it is a developer's switch: `dev_editor = 1` in the settings file (not in the menu) or `VIBE_EDITOR=1` in the environment (`settings_types.h` `editor_allowed`; `VIBE_TEST_EDIT` implies it). Without it E only uses things (doors, cars, the launch button ...), the settings' "Terrain Edit" tab is gone and the brush keys are not in the Controls table; the action labels read "Use" and "Reload".

## The defaults of a new installation = the owner's settings (2026-12-07)

The owner: "default settings of the game: without aircraft flying (AI planes), without anti-aircraft. also make all the settings we use the default settings for entirely new installations." From his `vibe_settings.cfg` of that day (`settings_types.h`; `VIBE_DUMP_DEFAULTS=<file>` writes what a new installation starts with, to compare): `aircraft_enabled` 1 -> 0 (the patrol jets; the airfield's aircraft no longer take off either - `taxi_world.cpp` asks it), `aa_enabled` 1 -> 0, `day_length_minutes` 60.4 -> 107, `weather_transition_s` 10 -> 1, `star_brightness` 0.72 -> 1.06, `lake_mist` 0.05 -> 1.42, `fog_volumetric` 1 -> 0, `fog_density` 0.0007 -> 0.0017, `fog_max_dist` 600 -> 497, `gi_cache_leaf_coarse` 0 -> 1, the upscaler DLSS with Ray Reconstruction and DLSS frame generation (`fsr2_enabled` 0 -> 1, `fsr_backend` 0 -> 2, `dlss_rr` 0 -> 1, `dlss_fg` 0 -> 1, `fg_enabled` 0 -> 1 - on a GPU without DLSS `upscaler_auto`, on by default, makes that FSR 3.1 with its frame generation at start-up: `setup.cpp apply_vendor_upscaler_defaults`), the graphics rows "Terrain resolution" and "Terrain precision" high -> medium (`gfx_terrain_resolution`, `gfx_terrain_steps` 2 -> 1, and what they set: `terrain_raymarch_scale` 0.75 -> 0.5, `terrain_raymarch_max_steps` 200 -> 150, `terrain_raymarch_step_factor` 0.55 -> 0.65). NOT taken: the machine's (window, `render_scale`, the render resolution row) and the session's (player pose, time of day, sun angle, weather preset, the terrain brush), and `bind_pad_weapon3` (his file has D-pad right on it AND on "next weapon": a clash the defaults may not have). No `settings_migrate.h` row: an existing settings file keeps what it says.

## Polish round: summer snow beyond home, the ground's leftovers, the castle car park's hump, the mall's slats and night floor (2026-12-10, agent "polish")

**1. White patches on the hills by the shopping centre and the race track - the SUMMER SNOW LINE, not the rock layer
or the stones.** The summer snow line (`scene_ubo.glsl snow_line_start`: 60 - 96 m by a slow noise and the aspect; the
mesh rules `smoothstep(70, 90)`) was set for home's ring of white mountains. Beyond home the world map lowers the land
(`world_map.glsl wm_height_land`: "the land is low, under the snow line"), but its rises still reach 80 - 110 m - where
the mall's plateau (68 - 74 m, its hills to ~95) and the race track (77 m) stand. The pictures were taken at 85 and 78 m:
the hills round them were above the line, white where the grass tint is thin, the scatter's stones snow-capped too. The
ground close-up layers (rock / scree within 40 m) were not it: the far hills at 300 m+ were white as well.
- **Rule** (`shaders/snow_line.glsl snow_lift_beyond_home`, C++ twin `engine/grass_colour.h`, tests `[grasscolour]`):
  beyond home every summer snow line stands **60 m higher**, by the world map's own home weight (`smoothstep(1450, 1900,
  |xz|)`): nothing changes on the home tile and round the castle, the low country's hills are under the line (its
  lowest there: 104 m, on a north face at the noise's top), the high ranges keep their snow higher up.
  (REPLACED the same day by one real snow line everywhere - `snow_line.glsl`, "Visual tour fixes, terr2".)
- Added by EVERY summer snow rule: the ground (`getMaterial`, with the grass-by-altitude yellowing that follows the
  line), the grass placement (`tuft_place.comp` step 4; the line it sends the blades is packed up to 190 m now, was 100),
  the heath's ground (`terrain_rm_main_light.glsl`), the stones (`scatter.frag`), the rock formations (`rock_form.glsl`)
  and the meshes' accumulation (`cube_main_surfaces.glsl`). Winter's snow is not touched.

**2. The ground close up, round 2's leftovers** (`terrain_rm_main_ground.glsl`, `terrain_rm_main_light.glsl`):
- *Earth streaking down steep slopes*: the soil scan was the one layer still laid from above (in the bake / per pixel
  and in the grain put back over the bake). It is laid on the slope's own plane now (`rm_det_sample_slope` /
  `rm_slope_proj`, as rock and scree; the parallax shift only on the ground plane). Level ground: the same taps as before.
- *The near rocky ground 2 - 9 % darker*: the loose stones' colour (round 2) was tied to the rock palette alone; before,
  a stone was 1.25 x the ground it lies on (the old rule's mean over its greys, darks, quartz, red and slate). Their
  brightness is that again (`1.27 x gl / lum(rock tone)`), the hue and grain stay round 2's (scree scan, rock tone).
  Fewer large stones (round 2) still leave a little more earth showing: not compensated.
- *The soft glassy patch on a sunlit steep slope at 1 - 2 m*: the steep read of the bake two levels up (no streaks)
  took the slope's colour and normal smooth whether or not the grain gave the detail back; where the grain's share was
  small (a lawn's edge, earth beyond 9 m) the slope stayed smooth and shiny. That read is now scaled by the grain's
  share. And the earth's grain brightens at most 1.3 x (it was 2.2): its pale twigs (the scan is a forest floor) read
  as glass in the sun.

**3. The castle car park's grassy hump - the ROAD FIELD's "two roads" rule at the lane's END.** The hump was ground: the
natural knoll, 1 - 1.5 m over the slab in a strip 6 - 11 m west of the lane's end, with walls. Past a line's end the
field's signed distance flips across the line's extension; `road_field.glsl rm_hw_dh` read four texels of both signs,
all over 16.5 (the road's measure: 6 m on the lane), as two roads and said "no road" - the natural ground - while the
CPU's ground (`highway.cpp ground_but`, the exact distance) and so the baseline under the terrace counted the shelf.
The terrace's delta could not cancel a step it does not have. Now that read is taken WITHOUT SIGNS (the texels' own
distances, bilinear): no asphalt or paint can come of it (all are 16.5 off), only the shelf's outer part, as on the
CPU. Every road end and every place two roads' fields meet level is the same now. Kept to two lines: the water
variant of `terrain_raymarch.frag` is at SPIR-V's ID limit - a version with a height check (texelFetch of the four
texels) overflowed it ("ID overflow", or glslc crashed with no message in `bld.sh`). **Rule: anything added to
`rm_hw_dh` (inlined at every height) must be compiled in all nine variants first** (the `DARGS` lines of
`terrain_raymarch.frag` in `build_<name>/build.ninja`).
- Also, as asked, the home tile's boulders and pavements (`world_props.cpp add_rock_ex`) now keep their WHOLE footprint
  off the keep-out discs (the car park's among them) and the places' `props` claims - they asked about their centre only,
  and a cluster's member stands up to ~12 m from the centre that was asked (`rock_rule.h footprint / reaches_into`,
  test `[rock_rule]`; after the random draws, so every tree stands where it did). 7 rocks went (none at the car park:
  the log `[rock] left out at ...`). It was not the hump's cause.

**4. Kestrel Court** (`tools/mall/mall_inside.py`, `place.pkg`; `vk_engine/part_lod.h`):
- *Moire on the oak slat walls*: 12 cm slats over a dark gap are a square wave finer than two pixels from ~13 m at
  640 x 360 inside - they beat with the pixel grid. Their `@40` did nothing: a part's distance is to its box and one part
  spanned the 88 m galleria. Now the slats are parts of 11 m of wall (`ics<k>` / `ias<k>`; both walls in one part) drawn
  within 14 m (`SLAT_NEAR`), and each has a flat panel in the slats' mean tone (`oak_far`: lit slats + shaded walnut) 3 mm
  behind their fronts drawn only BEYOND 14 m. That is a new group spelling: **`@-<m>` = a part's far shape, culled within
  <m>** (`part_far_cut`; the camera's passes - the ray-traced copy holds both, so reflections and shadows see the panel).
  +18 mesh parts (235 -> 253).
- *The black granite very dark at night* - **NOT fixed; tried, measured, taken out again.** Its base tone is sRGB
  0.085 (linear 0.008): it takes almost no diffuse light, so no lamp can pool on it - what shows on it is its mirror.
  Tried in run 2: the base at 0.125 (linear 0.015) and the galleria's twelve room lamps brought down from 6.6 m on the
  walk's middle to 4.8 m, zig-zag under the downlights' rows: at 22:00 the floor was still pure black (`polish_r2_19`,
  `_20`), so both went out again. Why, and what it needs (for the lighting owner and the owner's design call):
  (1) a pool is diffuse light: lamp irradiance (room lamp 1.0 x kRoom 2.1 at 4.6 m: ~0.1) x albedo 0.008 - 0.015 is far
  under the night exposure set by the lit shop windows; a visible pool needs a charcoal stone (linear ~0.04 - 0.06,
  sRGB ~0.22 - 0.27) - a design change from "black". (2) The room lamps (`lightin`) are OMNI points: they light the floor
  evenly; a pool under each downlight needs a spot (a cone) per downlight - there is no such lamp kind in the package
  format or the lamp list. (3) By day the floor mirrors the fronts and the vault (`polish_r2_17`); at night it mirrored
  almost nothing - not the lit shop windows, not the downlights' lenses: the reflection of the lit interiors at night was
  NOT looked into (the lighting pass's reflection ray and what it sees of `own` / `night room` light and of `lamp_in`
  glow - deferred_lighting.frag).
- *Stippled noise from lamp shadows on some walls*: **the engine's lamp shadow sampling, not the centre - for the
  lighting owner, nothing changed here.** In `deferred_lighting.frag` every lamp of the lamp list with `VL_FLAG_SHADOW`
  gets ONE binary shadow ray a pixel (`any_hit_m`), to a point on the lamp's disc jittered per pixel and frame
  (`light_list.glsl vl_shadow_ray`, `vl_ign`), and which lamps a pixel takes is itself a random pick among the cell's
  candidates (`vl_select`). Lit / unlit per pixel is a 1-bit answer that only the temporal accumulation and the upscaler
  (render scale 0.5) turn into a penumbra; where a wall is half-shadowed (behind a pier, in the slats' gaps, near a
  fixture the ray must clear: `tmax = dist - 2.6 x radius`) and the accumulation is short (a moving camera, disocclusion),
  the 1-bit pattern stays as stipple. Candidates: a few shadow rays a lamp a pixel in penumbra only, a denoise of the
  lamp visibility (as the sun's), or the visibility kept per lamp over frames.

**Seen in the game** (two runs of one build, RTX 4080, 1280 x 720 window; this worktree's build had no upscaler, so 1280 x
720 inside, not the owner's 640 x 360; run 1 shared the GPU with the owner's game and was stopped after its car park views;
pictures `build/trshot/polish_r1_*` / `polish_r2_*`, the view list in the run's log):
- the castle car park: `polish_r1_9` (this round's build without the road-field fix: the hump) -> `polish_r2_9`, `_10`
  (gone; the slab is clean from on it and from 20 m above).
- the summer snow: `polish_r2_11`, `_12` (the race track, as `grip4_after_fp_rifle_hero`), `_13` (the mall's hill, as
  `grip3_after_fp_mg_hero`): the hills green, no white patches near or far; the far ranges keep their snow.
- the mall: `polish_r2_17` (galleria, day: the far slat walls are the flat panel, no moire beyond 14 m), `_18` (atrium:
  **the slats within 14 m, seen at a grazing angle, still show a wavy moire** - the cut is by distance, the moire there
  is by angle; a mip-mapped picture of the slats on the backing, or the slats as a texture with parallax, would be the
  cure), `_19` - `_21` (22:00: the floor black - above).
- **NOT seen: the ground close-up changes (item 2).** Run 2's ground views (`polish_r2_14` - `_16`, the slope of
  `ground3_*`) came out with the ground scans missing - plain grey and green, the texture streamer had read nothing
  yet ("[tex-stream] first view: ... 0 MB read in 102.9 s") - and run 1 did not reach them. The roads in the teleported
  views read as grass (the race track, the castle lane: as in `world1_r2_s5`) - not looked into.
- Cost: not measured (no view was held long enough beside the shader compile; the changes are a few ALU in the ground
  pass, one bilinear abs in the road field's rare branch, two more shadow-free flat quads a slat stretch).

## Defects of the picture tour, second half (2026-12-10, agent "tourB")

Found in the tour's pictures (`build/trshot/tour_*`), each from its cause; pictures `build/trshot/tourfixB_r1_*.png` (first fixes, and the tree with the settings changed), `tourfixB_r2_*.png`, `tourfixB_r3_*.png` (the third run was closed from outside at its 15th view).

- **Glass: a picture enlarged is no mirror image** (`shaders/glass_common.glsl glass_reflection`). The mall's vault showed blocky patches in every pane: a pane overhead mirrors the floor far down the hall, which the screen holds at a grazing angle - a row or two of pixels for metres of floor - and the mirrored ray finds those pixels or gives up behind a planter from one of them to the next; enlarged eight times that was blocks of hall and blocks of the fallback. `glass_ssr` now hands back WHERE on the screen it hit; where a pane's pixel takes under about half a pixel's step there (the smaller of the two screen derivatives of the hit, 0.2 .. 0.6 px), the fallback (the room, the sky) takes over evenly. Panes that mirror at about their own scale (shop windows, cars) are as they were.
- **A lamp out of doors is not a room's lamp** (`levels/city/places/service_station/place.pkg`, `tools/gasstation/make_gasstation.py`). The canopy's 25 recessed panels were the rooms' `g_light` (`day`: full strength at noon, blown out over a forecourt their six lights only reach at night). Their own material now, `g_lamp_can` with `night lamp 2.0 1.0`: on by day at a quarter of the glow, full at night with the lights. THE SAME FOR ANY PLACE: a lamp head out of doors gets a material with `night lamp <off> <on>`, never the `day` one of the rooms. DONE FOR EVERY PACKAGE (the same day, agent "tourC"): the hospital (masts, the helipad's floods: `g_lamp`, `night lamp 0.5 4.0`; the panels under both canopies: `g_lamp_can`), the tower (masts, the walk's bollards), the service station (its three masts, the back doors' lamps, the awning's panels), the villas (door lamps, car ports, the lane's street lamps: `o_lamp`), the office (the terrace's bollards), the airfield (the downlights under the wing's soffit and the entrance canopy: `a_lamp_can`). Each script was run again; the meshes hold the same triangles under the new group names (checked: the sorted vertex lines are identical), so colliders and navmeshes are as they were. The far stand-ins were left alone: no mast, bollard or wall lamp is in one (too small), the canopies' panels are - `far.g_light`, specks from 600 m and more; `vibe_placepack` today makes other stand-ins from the same models than the files in the tree (the hospital 63 114 triangles against 76 715), which is a matter of its own. Signal lamps that burn by day on purpose (red and amber beacons, the helipad's green edge lights, neon signs) keep `day`.
- **Under a crown: the light that comes through the leaves** (`shaders/deferred_lighting.frag`, "UNDER A CROWN, AND INSIDE ONE", in the leaves' sun term; agent "tree", the same day). Shoreside's park trees (garden plants of kind `tree`, `plant tree` lines of `levels/city/places/shoreside/*.col`, drawn by the vegetation system as leaf cards) stood pure black seen from underneath in full sun. FIRST THOUGHT, WRONG, TAKEN OUT AGAIN (a952ada4, reverted): "the bounce rays end on leaves, the traced light is nothing, the closed-room rule switches the ambient off". MEASURED on the tree's own pixels - the lighting pass's values written out in stripes over the view by hot reload (`VIBE_HOT=1`, a debug line swapped in per view of `VIBE_TEST_VIEWS`; pictures `build/trshot/tree_d1_1.png` .. `_3.png`): no NaN and nothing negative, a sound normal, material 2 with the leaf flag, shadow 1 with the blocker a hand's width away, the sun's term 0, the light of the place and the bounce light as anywhere in shade (so `open_k` is 1 there with or without a952ada4: the bounce light is a hundred times over the room rule's limit), and an ALBEDO several times darker than the same trees' seen from outside. From underneath one looks at the crown's inside, where the leaves' colour is darkened for their depth in the crown (`veg.vert inner_k`, `cube.frag` `crown` and the leaf photo's gaps - which of them takes most was not measured); the ambient light on such an albedo is under one step of 8 bits, and the light the leaves let through was given only to who looks toward the sun. THE RULE NOW: a leaf seen from its far side - from inside the crown (its outward normal turned from the eye) or from underneath (it faces down, the eye looks up at it more than 15 degrees) - in the shade of something within metres (its own crown: `canopy`) gets half the sun's light let through, in the leaf's colour; not under a roof (`scene_sheltered`). Seen, one run, the same minute: `tree_d2_3.png` before, `tree_d2_4.png` after - the crown's mean green 6 -> 13 of 255, its pixels of exactly 0 from 27 % to 13 % (what is left is the gaps deep in the crown), dark green leaves instead of a silhouette; the hedge beside it unchanged (92.0 -> 92.6). NOT SEPARATED from the moving clouds of that run: the trees further off read 3 - 8 % brighter in the second picture (a crown's cards whose bent normal is turned from the eye get a share too). OPEN: the trunk under the crown is as dark as before (4 - 12 of 255: bark, its occlusion at the floor); a brighter underside would have to come from the albedo's side (a floor under the stacked darkening), which changes every tree from outside - not done.
- **A test run does not wait for the screen** (2026-12-28; `core/setup.cpp`, every run with `--frames`): with the owner's screen asleep the system
  took 262 ms for each picture, 20 without the wait. And the run lock counts as left over only when no game runs
  (`tools/dev/run_lock_stale.sh`): by its age alone a long run lost it halfway and a second game started beside it.
- **A test run that ends early with a clean shutdown was CLOSED, not killed** (`src/engine/window.cpp should_close`, `tools/dev/run.sh`; agent "tree"). Two runs of that afternoon (`tourfixB_r3.log` 15:21:41, `tourfixC.log` 15:40:11) ended at "VulkanEngine::shutdown()" with no "max_frames reached" before it. Looked for and NOT found: a script that ends `vibe.exe` (in `tools/` only `bld.sh`, by the exe's own path, and `lan_pair.sh`, its own pids - both right; `tools/deploy/second_pc.sh` on the other PC; two old work scripts `build/trshot/npc_net.sh` / `npc_mp.sh` that end every copy, not run since November), a scheduled task, `VIBE_HANG_DUMP`, the lock's stale rule (it starts a second copy, it ends none), `run.sh` (no time limit; it only starts a run again when its picture is missing), any tool call of any session in those seconds, a build at those times, a PowerShell command but another agent's watchdog for its own folder. What the two logs show: the event queue held for 0.11 - 0.15 s twice, a second apart, the first time with the swapchain out of date and built anew, then the close request - a mouse on the window's title bar and then on its X. Test windows are shown since ee361c10 (13:13 that day; seen: style WS_VISIBLE, at 52,52 on the desktop), so whoever sits at the PC can close them; who did was not seen. NOW: the game's log names such a close (`[window] CLOSED FROM OUTSIDE ...; in the foreground: <program>`), `run.sh` does not start a run again that was closed so (it did, up to three more times), and the agents' rules say it. A run that must not be closed: `VIBE_TEST_HIDE=1` or `VIBE_TEST_NO_CLOSE=1`. The talk test's own close goes through `Window::request_close` (it set the flag itself, which would now read as a close from outside).

- **Motion blur: in front means in front THERE** (`shaders/mblur.comp`, `PostFxData.mb_foe`, `render/post_fx.cpp`). A car the eye travels with was doubled and stair-stepped in whole 16-pixel tiles: the road under and beside it is nearer the eye and fast, so the gather laid its streaks over the still car. A still point of the world runs along the line through the image of the eye's own way, its depth going as its distance from that point (`mb_foe`: the eye's step this frame through the unjittered projection; off for a standing eye and across a jump): a sample's depth is scaled by that before it is called "in front". The traffic cars' motion vectors were right (`body_prev`, jeep.cpp).
- **Board-marked concrete has boards** (`shaders/cube_main_surfaces.glsl`, the far "plain surfaces" patches). Slot 28's two enlarged, turned copies - meant as slow patches against tiling - were read sharp: its boards 7 and 34 times their size lay aslant over the station's 45 m retaining wall as planks and streaks. For slot 28 the copies are read from levels where a board is under a texel (7 and 6).
- **The march from the air: far from every road is plain land** (`shaders/terrain_rm_noise_road.glsl rm_highway`, `highway::far_is_plain`, scene `hw_info.z` = 2). MEASURED first, one run (`VIBE_PROF_SWEEP=400 VIBE_PROF_SWEEP_ONLY=height VIBE_PROF_WARM=<frame>` after the views; new sweep steps "height: ..." - `HSKIP(n)`, the hit pass's build only, bit 8388608 + the part in bits 4 / 16 / 256): RTX 4080, a 1280 x 720 window, the owner's settings (render scale 0.5: 640 x 360 drawn, the upscaler he plays with), 13:00, clear, 300 m up (100, 300, 400 yaw 0.6 pitch -0.25), `terrain_hit` 3.78 ms - without the ground shapes 3.48, the river 3.41, the streams 2.58, the roads 2.13, none of the four 0.77. So the height formula's four additions were 3.0 of 3.8 ms, the roads most: `rm_highway` walked the junctions' 32 records twice (bays, lanes) and read the width for every step of every ray, also kilometres from a road. Where the field reads "far" it now hands the land back at once - right when no lane's junction lays ground where the field does not hold the road it leaves (a lane off a narrow road, or under a bridge's "far"): `far_is_plain` looks every lane's junction up once after the roads are made (test `[roadbake]`); otherwise the old way, as right as before. After: 2.56 ms (the same run's step 6, the old way: 3.91; the frame's passes 7.67 -> 6.64); the roads' share 1.65 -> 0.35. What is left: streams 0.9, river 0.3, shapes 0.25, the formula 0.87. TRIED, NOT KEPT: leaving the streams out of a step whose ray is well over the land and the water (3.91 with and without: the time is the pixels whose ground lies within the streams' 40 m reach, every step of theirs near the ground). The docs' 1.98 ms for this view was another machine at 986 x 554 - no regression against it was found, the cost had grown with the roads' records (16 -> 32, 2026-12-07) and the three new streams (2026-12-10).
- **The baked ground from the air: only the levels somebody reads** (2026-12-11, agent "highfps"; `engine/bake_levels.h`, `terrain/terrain_bake.cpp`, test `[bakelevels]`). The owner: "still fps drops a lot when viewing from a high altitude". MEASURED with a real flight - the flown aircraft carried round a circuit over the shopping centre, the race track, Shoreside, the tower, the launch site, the airfield, the castle and the woods, once at each height (`VIBE_TEST_PILOT=6000,3 VIBE_TEST_PILOT_PATH="<m/s>;<heights>;x,z;.." VIBE_TEST_REALTIME=1 VIBE_LOG_FRAME_MS=<file>`, the owner's settings, RTX 4080, a 1280 x 720 window, 400 m/s; a held camera or 90 m/s never showed it). Nothing of what was suspected: from the air the mesh parts are 25 - 90 k triangles, the trees 0 - 200 k, the TLAS 10 - 16 k instances of 32 768, 24 - 66 people at full detail. ONE pass was the drop: `terrain_bake`, 15 - 25 ms of every frame at every height, frames of 50 - 150 ms. The baked ground texture's ten levels follow the camera and draw the strips that come into their windows; the speed rule stopped at level 2 (3 cm a texel, a window of 61 m), so at 400 m/s levels 2 .. 9 asked for over 100 million texels a second of the whole ground material (5 - 7 ns each) - more than the GPU has, and half of that at 200 m/s. From 500 m up no pixel reads a level under 7. Two rules for flying (the eye over 30 m above the ground under it), `bake_levels::first_level`: a level made for less than half the eye's height over the ground is left out (never read), and the finest level kept is the one whose strips, with all coarser ones, stay under 8 million texels a second at the speed flown (about 5 % of the GPU; 200 m/s: level 5, 24 cm - the level read from 50 - 100 m anyway). A quarter of slack before a finer level comes back. A level left out is not drawn and the terrain pass reads the next (`g_bake_lmin`, as the ground speed's rule always did); `ready` no longer wants level 2 when the rule left it out. Fills go in 64 tiles (16 a frame on the ground - the quarter it was - 4 in the air). Same build, the rule off (`VIBE_BAKE_FLY_RATE=0`) and on, frame time mean / 1 % worst / frames over 33 ms: 130 m 29.0 / 87.6 / 234 -> 7.0 / 11.8 / 0; 580 m 19.9 / 79.4 / 133 -> 5.7 / 14.3 / 0; 2 080 m 15.5 / 73.4 / 104 -> 5.6 / 14.5 / 0 (standing on the ground by the shopping centre: 5.6 - 7.8); the pass 17.9 - 25.2 ms -> 0 - 0.22. At 150 m/s and 110 m: 7.2 ms, the pass 0.14. Also: the HUD's bomb mark asked the ground at every step of the fall (`air_weapons.cpp bomb_impact`: 400 looks from 2 km, `+ui-pilot` 0.3 ms at 130 m -> 1.5 at 2 km) - now only when the bomb can have reached it (test `[air]`): `imgui` 1.8 -> 0.3 ms at 2 km. LEFT, each measured and small: the traced trees are picked again every 12 m flown (`+tlas-vegpick`, a full TLAS build nearly every frame of a flight: `tlas` 0.8 -> 1.2 ms of CPU); the shopping centre's inside is read when the eye is within 180 m of its box, also straight over the roof (a 20 - 25 ms frame as it lands: the glass sheets' 7 - 9 ms on the frame thread, `[glass] ... ms here`); single frames of 10 ms in `+npc-sim`; the near ground's window for the grass (`wv_nf_poll`, 1 024 m since today) is a worker's: two frames of 3.2 ms in a flight (its upload). Hooks: `VIBE_TEST_PILOT_PATH`, `VIBE_BAKE_FLY_RATE=<texels a second>` (0: every level kept, as before), `VIBE_LOG_TERRAIN_BAKE=1` now also the texels by level each 60 drawing frames.
- Not found: the conifers that turned blue-white in one picture (`tour_c_015`; the same view 13 s before and after is right) - not reproduced. The hospital's car park that "reads dusk" is the tower's own shadow at that hour (from above the paving beside it is sunlit); its lamps burning at noon are the `day` material above.

## Visual tour fixes: one real summer snow line, embankments, gores, far stand-ins' lamps, the power station's road (2026-12-10, agent "terr2")

**1. Summer snow on low hills by the airfield** (tour pictures `tour_a_108`, `a_109`, `a_110`, `tour_c_024`, `c_034..037`).
The cause: the summer snow line (`snow_line_start`: 60 - 80 m by a slow noise, +-16 m by the aspect, all of it by 90 m)
was set for "home's ring of white mountains" when home was lower; the airfield's terrace is at 67 - 76 m and its hills
(the heath's, to 122 m) and most of the home tile (40 % of it lies between 100 and 140 m) were above it. The polish
round lifted it 60 m only beyond 1.9 km, the heath's regions 22 m: patches of rules, the rest still white, with a hard
edge where the band from start to top was 10 m (low noise).
- **Rule** (`shaders/snow_line.glsl`, C++ twin `engine/grass_colour.h`, tests `[grasscolour]`): ONE line for every
  consumer - `start = 158 - 20 nz + clamp(30 nor.z, -16, 16)`, `snow = smoothstep(start, start + 20, y)` - 138 - 158 m on
  level ground, never under 122 m (`kSnowLowest`): the airfield, its hills, the coast and the low country are green in
  summer; only home's high ridges (to ~185 m) and the far ranges are white. Soft by height over 20 m everywhere (was
  10 - 30 m), moved by the slow noise; the ground's mask also by its slope (none on a face, as before). `snow_lift_beyond_home`
  and `heath_snow_lift` / `heath.h snow_lift` are gone.
- **Consumers**, all through `snow_line_start` / `snow_summer`: the ground (`getMaterial`; its baked copy), the grass
  placement (`tuft_place.comp` step 4 - the line it sends the blades: 0 where it was not worked out, no dryness then;
  it was 41 m there, a hidden dry band under 37 m), the heath's ground (`terrain_rm_main_light.glsl`), the grass by
  altitude (`scene_ubo.glsl grass_alt_dry`, which follows the line), the stones (`scatter.frag`), the rock formations
  (`rock_form.glsl`), the meshes' accumulation (`cube_main_surfaces.glsl`) and the GPU-placed rocks (`cube.frag`, which
  read the settings' `terrain_h_rock_snow_*` instead). Not changed: the legacy mesh terrain (`cube_main_terrain.glsl`,
  only when the raymarch is off) and the planet view's snow share (`compose.frag`) still read the settings' bands.
- **The streaks and the blotches**: under summer snow the ground's scan tint (`rm_det_tint`: the rock scan laid from
  above and along the wall, which a diagonal slope stretches, and its dark spots) gives way - `getMaterial` leaves the
  snow's share in `g_mat_snow`, the light part keeps a third of the tint's luminance there - and the scans' relief in
  the normal is taken down by 3/4 where the snow lies (`terrain_rm_main_ground.glsl`, `dsn`).
- **Stones and meshes after the ground** (`scatter.frag`, `cube_main_surfaces.glsl`): their accumulation is binary (white
  as soon as the rate is over a hair), so at the band's foot every stone was white on green ground - white flecks all
  over a hillside. Their rate is `smoothstep(0.5, 1.0, snow_summer)`: a stone takes snow where the ground round it is
  half white and more.
- **Known flaw, cause not found**: on gentle ground inside the 20 m band the snow shows as white flecks on the crests of
  the close relief over green (`terr2_r2_05_snow_peak_east`, `_06`): not the stones (their accumulation was remapped and
  the flecks stayed), and at 167 m the mask should be ~0.8 white - something lays the green back over `getMaterial`'s
  snow there (suspects: the ground layers' turf colour `g_gl_turf_k` and the grass ground tint `grassEligibility`,
  neither of which asks for the snow).

**2. The interchange** (`tour_a_050`, `c_029`, `c_028`, `a_049`) - NOT fixed; what was found:
- *The garbled grid on the bank under the flyover* (NOT fixed - the cause, for whoever takes it): it is the GROUND, not a
  mesh. Where a ramp climbs beside the south highway the road field holds ONE road per 4 m texel, and within 8.5 m of a
  road that is not a ramp that road owns the texel (highway.cpp kMainFirst, Line::ramp). The highway's shelf (low) and
  the ramp's (up to 6.8 m higher) meet at that texel border: a face of 50 - 60 degrees one texel wide, which the ground
  draws as rock (`rm_cliff`: the beds and the breaker pattern - the "grid"). Tried and dropped (no change there): a fill
  that runs out 2.4 m a metre of height - the face is the seam between two roads' texels, not a fill's slope. A real
  interchange has a retaining wall there: a concrete wall mesh along the seam, or the steep ground inside a ramp's field
  drawn as concrete without the breaker relief (`terrain_rm_main_ground.glsl`, the steep block - mind the water
  variant's SPIR-V id limit).
- *Gore paint* (NOT done): a first try - white bars across the gravel wedge where a ramp parts from a road, made from
  the lines (the gap between the two asphalts 1.2 - 5 m, 45 degrees toward the nose) and drawn with the decks' paint -
  was dropped: the wedge it found is partly NOT gravel. Where a ramp comes onto the course west of the south highway
  (about 1470, 1600), its sheet of asphalt ENDS SQUARE some 10 m before it meets the course, with grass in the gap (the
  tour's "a carriageway ends in a square cut"; seen from 180 m up in `terr2_r2_10_ix_gore_low`), and the bars lay across
  that grass. The ramps' sheet spans (`highway.cpp build_interchange`: Span kind 3, the `j - i >= 2` and "too short"
  rules; `bridges.cpp` draws a slab from s0 - 0.5 to s1 + 0.5) are where to look first; gore paint belongs after that.

**3. Far stand-ins.** Every package's `*_far.mesh` made again with today's `vibe_placepack --far <the near level's out>`:
beach 640 (59 950 -> 68 431 triangles), hospital 700 (76 715 -> 76 907), houses 420 (7 908 -> 7 954), office 420
(12 541 -> 12 544), quarry 1700 (25 268 -> 25 784), service station 600 (40 019 -> 40 023), tower 1100 (137 194 ->
137 670); chapel, launch site, spotting and works depot came out the same. NOT made again: the airfield's (made for
3300 m while its near level ends at 2900 - to be made with `--far 2900` when the terminal model is final), the mall's
(a hand-made `l2` model of make_mall.py - its owner's), the power station's (its author's 2 000-triangle model).
- **A far stand-in's lights are lamps** (`package_stream.cpp p_dress`): a material lit by day (`glow .. day`: a canopy's
  light panel, lit in the canopy's shade) is a lamp in the `far` set - dark by day, lit at night (`night lamp 0 1`):
  from a kilometre the service station's canopy panels read as lamps left on in the sun.

**4. The power station** (`tour_a_119`, `a_120`, `tour_b_057`).
- *The sign's lines 2 and 3 garbled*: the stroke letters (`tools/power/power_lib.py text`) are thin quads; the mesh
  levels (`mesh_lod.h`) took the smaller lines' strokes out from some tens of metres. `p_paint_w/y/k` are `nolod` now
  (the place.pkg), as the mall's paint.
- *The access road* (`levels/city/places/power_station/station.roads`): it ran along the shore and turned north 35 m before
  the plot's edge - a pinched right angle (the last 40 m kept straight left no room) - was 6 m wide against the plot's
  7 m road and ended round, a hump short of the paving. Now 7 m wide, a 50 m curve into the edge through three new way
  points (`power_station.h kRoadVia` in step), `end 40` (a kEnd record: the road's ground stops square at the edge),
  straight 6 / 20. Steepest 14.2 % -> 11.8 %. `levels/city/world/home.roadnet` baked again (`vibe_roadbake`).

## Visual tour fixes, third look: retaining walls at the interchange, the snow's flecks (2026-12-11, agent "terr3")

**1a. The "garbled grid" bank under the flyover** (`tour_a_050`; after: `terr3_ix_bank_low_after`, `terr3_ix_wall_from_highway`,
`terr3_ix_wall_from_above`). Cause (terr2's finding, confirmed with the CPU's ground): where R3 climbs beside the south
highway the field holds one road per texel, and between R3's shelf (76 - 77 m) and the highway's (71.6 m) the ground
falls 5.3 m within one 2 m sample (z 1688 - 1764, x 1484 - 1488) - a face the ground draws as rock with the breaker
pattern. Fix: a RETAINING WALL, a mesh - `engine/ramp_wall.h` (the rule, pure, tests `[rampwall]`) and
`vk_engine/places/bridges.cpp place_ramp_walls` (made once with the bridges). Along every ramp, each side every 2 m, the
ground as drawn across it (`world_drawn_ground_height`, 0.5 m samples to 16 m out): a wall only BETWEEN TWO ROADS - where
another road that is not a ramp comes within `kRoadClear` (6.2 m) of its centre line, i.e. on its verge, 0.7 m off its
asphalt - and only where the ground falls from the ramp's level (a fill, not a hillside) by more than `kFall` (1.2 m over
2 m) and the wall would stand over `kMinHigh` (1 m). The wall is a concrete block from the ramp's asphalt edge out to that
face, level with the ramp (never under the ground inside it), a parapet 0.85 m x 0.35 m on its outer edge, its face down
0.5 m into the other road's shelf: the whole bank - the shader's texel of blend either side of the seam - lies inside it.
A ramp's own fill over open land keeps its grass slope (no wall). Under a flyover's first metres (the field keeps the
ramp's shelf under the deck, `bridge_deck.h kShelfIn`) a wall begun on the ground goes on with its top at that ground's
level. Solid: a box per 2 m for walkers and bolts (block and parapet apart), its top and faces as triangles for the cars
(`g_hw_deck_tris`). Today one wall: R3's east side, z 1692 - 1767, 75 m, ~400 triangles. `VIBE_NO_RAMP_WALLS=1`: none.
NOT done: the step at the end of R3's shelf under its deck (z 1688 - 1692: the shelf ends ACROSS the ramp there - an
abutment's job, the deck's abutment box stands 6 m further in); the cut on R3's west side (the hillside rising 4 m from
its shelf, x 1470 - 1472) keeps its rock face.

**1b - 1d. Not done** (found, for whoever takes them). The "square end" near (1470, 1600) (`terr2_r2_10`): the probe of
the lines found every ramp's sheet continuous to its end (R1 and R4 reach 14 m onto the south highway's start at
(1462.6, 1591.7) as designed). The square end seen from the air is R4's FLYOVER DECK ending on its own sheet at
(1447, 1560) (`terr3_ix_r4_deck_end`): the deck runs to s 76395.8 + its 6 m overrun, the sheet from 76399.3, and the
deck's kerbs, walkways and fascia stop square on the sheet - a lip of a box across the ramp. Wanted: a deck whose
walkway and kerb end in a taper on the overrun (bridges.cpp: the profile of the last stations), or no walkway on a
ramp's deck at all. Gore markings: a ramp's paint is its sheet's mesh paint (bridges.cpp) and the field draws no paint
for ramps - gores need the other session's paint decals (ask the coordinator). Shoulders: the field's ramp shelf is
gravel; the sheets end in a plain 0.5 m skirt.

**2. White flecks inside the snow band** (`terr2_r2_05`, `_06`; after: `terr3_snow_peak_east_after`,
`terr3_snow_ridge_far_north_after`). Cause: the summer snow line's ASPECT term (+-16 m by `nor.z`) and the slope gate
(`smoothstep(0.3, 0.7, nor.y)`) read the PIXEL's normal - the landscape's octaves down to centimetres plus the close
relief. On every clod the face turned north had the line up to 30 m lower than the face turned south, inside a band of
20 m: snow on one side of each bump, green on the other - flecks from any distance (it was not the grass, the turf or
the flowers: all of them end at 52 - 75 m). Fix (`terrain_rm_shading_helpers.glsl getMaterial`, `terrain_rm_main_light.glsl`):
both ask the LANDSCAPE's normal at about 6 m - three taps of the coarse formula (`rm_m3_corner(pos.xz, 6, 3000)`), only
above `kSnowLowest - 1`, handed to getMaterial in `g_mat_nm`. ONLY IN THE BAKED GROUND (VIBE_BAKE: once per texel as the
camera moves - near and far, what is seen of the ground); a pixel worked out per frame (a steep face, beyond the bake's
reach, footprints) keeps its own normal. Why not everywhere: the extra copy of the height is 220 000 SPIR-V ids in the
per-pixel builds, and the water build (`water.frag`, VIBE_WATER) is at the limit - getMaterial's change there alone
overflowed it (glslc crashed, no message): in that build `nor_snow = nor`, as before (4 182 577 ids, +17). Ids now:
main 3 564 743 (+15 k), bake 3 036 683 (+190 k). Result: the band is soft by height and aspect as the rule says - a white
cap on the north-facing ridge with a clean edge, green on the south-facing slopes at 160 - 170 m (the line there is
16 m higher: so less snow shows from the south than before, by design of the rule). The stones' and meshes' accumulation
were not changed. GPU cost: in the bake only (3 coarse taps a texel over 121 m when a strip is baked); per frame nothing.

**3 - 6. Not done.** (4) The ring of noisy texture on the airfield's apron and the dark stipple on the launch apron by
the office: NOT the ground coming up through the slabs - tried and dropped: the airfield's paving sink 0.40 -> 0.60 m
and a new 0.40 m sink under the launch apron, car park and pavilion (`terr3_airfield_apron_unchanged`,
`terr3_office_unchanged`: no change). The office's stipple covers the first-person gun in the same region of the
screen (also in `tour_b_048`), so it is a screen-space or temporal pass (shadow denoise / the upscaler's history / the
SSDM resolve), not the slab's material; the airfield's ring is a world-space ellipse of ~8 m round the eye on mesh
paving (`a_conc`, slot 24, no `ssdm`). Next: the same view with `VIBE_SSDM_DEBUG=1`, then with RR / DLSS off.
(3) Quarry (`terr3_quarry_floor`): the vertical "seam" on the benches is, by its shape, a cast shadow edge (the pit's
south benches shading the west wall's south part at noon) - the shaded sandstone reads blue-grey for want of the warm
bounce a sunlit pit gives; not changed. (5) Beach: the string bulbs are `ball(.., 0.021, 6, 4)` with material `bulb`
(full glow, not `day`): a flat unlit beige 6-sided disc by day; the black ones are the party mesh's twinkle bulbs
(off by day). (6) The airfield's far stand-in: not made (waits for the terminal model).

## Review of three days' work, 2026-12-11 .. 13 (2026-12-13, agent "review")
The owner: "do a big massive review on our work. improve where needed." Six read-only reviews by area (story / bus
interior / paint / walker turns; crashes / tow truck / car sound; traffic / police; ground relief / stone carpet / grass;
tree roots; LAN replication), each finding checked against the code before it was touched. What was wrong and is fixed:

- **Story.** Closing the window during the intro wrote the scene's stopped clock, hour, season, lens and camera place into
  `vibe_settings.cfg` (`shutdown` saved without ending the scene; the autosave had the guard, the last save did not): the
  scene is ended first. Started in a LAN session the scene's hour, season and still weather became every player's
  (`mp_sync_world` sends them; a client's are a request the host takes): **a scene starts only for a player on foot, alone,
  on home's chart** - `game/story_seq.h refusal` (a car, an aircraft, a talk, a seat, a bed, a LAN session, a far chart),
  each refusal a toast in the menu; a scene that is playing ends when a session forms. The typed title was silent the second
  time (`typed_heard` kept). Tests `[story]`.
- **Cars.** `npc::World::view_now` (crash round 3: "where the car IS") gave a LAN client its NEWEST state - ahead of the
  blended picture by up to the gap between two states - so a client's car struck air before the car it saw: a replica
  has no "now", its outline is the drawn one (as before the crash rounds). A car kind with loops but no engine script
  (ambulance, police car, crash tender, refueller, roller, tug) waited 3 s for a live engine at every start and its
  script was looked for every frame: `WorldSound::no_script_`.
- **Police.** A voice line's numbers travelled in the event's place `a`; protocol 57 sends an `NpcFire` only to clients
  within 1.5 km of `a`, so clients heard no officer anywhere but near the world's origin. `a` is the officer's place now,
  the numbers ride in the event's float (`npc/police_voice.h pack_said / unpack_said`). **A rule for the wire: an event
  the host filters by place must carry a real place there.** Also: the pistol stayed in the hands of an officer who went
  back to a scene's task; the duty's distance was 3D against flat limits (no "under arrest" before the bust); a killed
  officer could report "lost him"; recordings were decoded without `jobs::Background`; the audio thread could play a new
  recording from the old one's position for a block.
- **Tree roots.** The ground's difference was clamped to 3 m in the shader only (C++ twin: not at all): far roots on steep
  ground hung in the air. One limit, `roots::kMaxDy` 8 m, in both; test. A planter tree's roots swayed in the wind.
  The round-3 soil berms are gone (code, shader branch, `VIBE_ROOT_BERMS`).
- **Ground.** Round 6's kit-stone clusters are gone (`VIBE_ROCK_STONES`, `VIBE_NO_ROCK_STONES`; their two kit models were
  still built and given a ray-tracing shape at every start). `gr_colour` reads the earth scan only where a bare feature
  shows. The stone carpet asks the hard-ground list last. The ground's contact shade is off while the loose stones are
  (the "ground debris" setting). The comments of five ground hooks stood on each other's lines (wrong or empty rows in
  `docs/HOOKS.md`).

**Found, not changed** (reported to the owner; the reasons):
- *Grass colour beyond the home tile*: `grass_ground.glsl` copies `getMaterial` only; beyond the home tile the terrain lays
  its own brown and green turf patches over that at 85 % (`terrain_rm_main_light.glsl`, "Turf where the home tile's grass
  thins out"), so out there the blades do not follow the ground they stand on - the 2026-12-11 wish holds on the home
  tile only. Tried: the turf block added to `grass_ground_colour` - at the road works depot about half the grass turns
  to straw. It does what was asked, but it changes the look of all the outer land and costs five more noises a clump
  vertex: the owner's call, not a review's. Not committed.
- *LAN (another agent's code, `src/server`, `engine/net`)*: a client that rejoins on a new connection keeps its old
  `ClientRep` on the host - what stands still is never told again; a driven car further than 1.2 km moves stop-go
  (states 480 ms apart against 250 ms of extrapolation); a lost packet loses the "cut" flag; `CarInterest` does not hash
  lights / siren / tipper body; a packet with no records reads as damaged.
- *Crash round 3's kinematic bodies*: the host moves a traffic car's physics body to the agent's own place, which changes
  ten times a second - the body jumps a step's way in one frame. Extrapolating would push it past where the guard stops
  it, interpolating brings back the lag round 3 removed: a design question, to be judged in a run with a car leaned on.
- *The near geometry* (`VIBE_GROUND_GEO`, rounds 4 - 5; `terrain_geo_disp.glsl`, three always-empty patch levels, the
  vertex stage on bindings 46 - 48): judged twice as worse than without, costs shader compile time in three shaders; its
  removal touches the terrain's hit pass and the patch quadtree and needs pictures - not done blind.
- *Outcrops*: the shader asks a rock's place with the pixel's slope, the placement with the cell's - on rolling ground a
  collar without its rock or a rock without its collar; the collar is cut at its 5 m cell's edge. *The shore band*
  (0.6 - 2.6 m over the water) has the relief's height without its colour. *The hard-ground list* is rebuilt every frame.
- *Story*: a seat's keys are read before the scene's (covered by the refusal); the return to the game has no black.
- *Police voices*: a delayed line ("in custody", +4 s) books the channel from now, so no officer speaks for ~4.7 s.
- *No test*: a home car park's "only a bay with room" rule (`commute.cpp pick_bay` is not reachable from a test).

## The signature tune: start, busted, back again (2026-12-13, agent "jingle")

The owner: "a characteristic short tune of music which we hear when we start the game. and when we are busted. and when
starting again." - and: "pick one song randomly".

- **A set** is one theme in three versions: `assets/sounds/jingle/set_<n>/start.ogg` (6 - 10 s), `busted.ogg` (about 4 s),
  `again.ogg` (about 3.5 s); n from 1 without gaps, at most 8 (`jingle::kMaxSets`). 48 kHz stereo Ogg Vorbis, -16.5 dBFS RMS
  with the peak under -1 dBFS (the music's level here). One set is drawn from the clock when the game starts and kept
  for the session, so busted and back again are the theme the start played.
- **Made by** `bash tools/sound/make_jingle.sh <start tune> <n> [<hook seconds>]`: the start tune as it is (silence cut
  from the front, at most 10 s, faded out), and busted / again CUT FROM THE SAME AUDIO - busted is the hook 16 % slower
  and three semitones down in one resampling, through a low-pass, with an echo and a synthesised low thud at its end;
  again is the hook's first 0.9 s reversed as a swell, then its first notes two semitones up and 12 % quicker. A new
  tune is that one command; nothing in the code names a file.
  **The four sets in the tree are produced tunes** (2026-12-13: four 10 s instrumental candidates from a music
  generation service, each run through `make_jingle.sh <file> <n>`; the raw files are outside the repo,
  `dev/voice_raw/jingle/cand_<n>.mp3`; start 10.0 s, busted 4.2 s, again 3.6 s each). They replaced the three
  synthesised placeholder sets (`make_jingle.sh --placeholders`, `tools/sound/jingle_placeholder.pl`: a six-note motif,
  0 4 7 9 7 12 semitones over the root at 100 bpm, stated twice, a closing chord, a sub hit; three keys and timbres -
  still there to fill a gap). Nobody has listened to them in the game: the owner picks, and a set he does not want is
  deleted and the last one renumbered into its place (no gap in the numbers).
- **When** (`engine/jingle.h` has the rules, no sound engine in them; `jingle.cpp` plays through `AudioEngine::music_*`,
  a stream read and decoded on the sound engine's threads - the loading's hitches on the main thread do not cut it):
  - *start*: `jingle::begin` right after the sound engine exists (`vk_engine.cpp`, the loading screen is up); once a
    process - a restart from the menu or a level read again does not play it again.
  - *busted*: `jingle::busted()` when this machine's arrest sequence begins (`people/custody_world.cpp
    custody_begin_local`: the caption; in a world without the police station the fine on the spot, `busted(3.2)`). The rest of the mix sinks 6 dB for its 4.2 s (`duck_at`: down in 0.15 s, back over
    0.6 s) - `jingle::tick` returns that gain and `pilot_audio_tick` multiplies it into `AudioEngine::set_duck` with the
    jets' and the talk's; the jingle's own level is divided by the duck so it alone stays where it was.
  - *back again*: `jingle::again(after_s)`. After an arrest: at the release (`custody_world.cpp`, `Step::to_release`,
    one second later - as the picture comes back outside the station or the prison); after a fine on the spot it
    follows by itself (`busted(3.2)`: when the caption is gone, never on top of busted). After a death or a restart from the menu: `wanted_died` for this machine's player, a second
    later. Two within 6 s are one.
- **Not in a test**: nothing plays unless the start is a player's - no `--frames` / `--screenshot` / `--autodemo`
  (`Window::player_launch`), no `VIBE_TEST_*` variable in the environment (`jingle::test_env`), and not with
  `VIBE_NO_JINGLE=1` (`VIBE_JINGLE_FORCE=1` plays it in a test run all the same, to check the log). The log says which: `[jingle] off (...)`, or `[jingle] set 2 of 3 for this session` and a line for
  each jingle played. There is no volume or music setting in the game yet, so the level is a constant (`kLevel` 0.80; the
  story's score plays at 0.75); a menu switch would be a field in `settings_types.h` read where `VIBE_NO_JINGLE` is.
- Tests `[jingle]` (tests/test_jingle.cpp, 5): start once a session; nothing in a scripted / test / switched-off run;
  every set can be drawn and stays; busted ducks 6 dB and again follows it once; every set folder in the tree has its
  three files and the game finds them all.
- Open: the start can still ring when the story's intro begins on a fast machine (the intro's own score only enters at
  15.8 s); the start is not faded out for it.
