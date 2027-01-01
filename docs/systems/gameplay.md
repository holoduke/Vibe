# Gameplay

[Architecture overview](../ARCHITECTURE.md)

## Walking over steps

The [box movement solver](../../src/game/collision.cpp) sweeps the player up by the height of the blocking riser plus a small clearance, forward, then down to a static landing. A sill and its foundation can share a face. Take the higher top when the contact time and normal match. A movable object at that same face prevents a step. Keep the 45 cm climb limit across the entire movement tick.

Walking into a second wall after stepping up leaves enough horizontal motion to slide along it. A rising jump cannot trigger a step, even at a high tick rate. The step down uses the highest top below the feet with strict horizontal overlap. Check the [movement tests](../../tests/test_collision.cpp) and the [house walking routes](../../tests/test_residential.cpp) together when changing this logic.

### Stones

Rock formations and round stones are surfaces ([rock_walk.h](../../src/game/rock_walk.h), 2026-12-24). A stone up to 48 cm is stepped over. Uphill the ground's own rise over the next 55 cm is added to the step, because the step is measured from the feet: on a slope of 30 degrees a 30 cm stone stands 55 cm over them and used to stop the player. [The test](../../tests/test_rock_walk.cpp) marches a walker over stones of many sizes on slopes up to 42 degrees.

## Multiplayer map and radar

The map uses its centre for the coordinates while the pointer is unavailable. Each legend section starts on its own row. Player labels try both sides before moving vertically to avoid the local arrow, other names and the map panels.

The full map and the rotating radar use fresh interpolated remote positions. A filled mint marker shows heading. A hollow marker points to someone beyond the edge. The full map includes player names or fallback numbers and horizontal distances on the home island. [Contact projection](../../src/game/world_map.h) is shared by the two views. The radar leaves space around the local arrow for people standing nearby.

## Player parachute

The prompt needs height to use the canopy: 12 m under the feet, or 8 m when already falling faster than 9 m/s (2026-12-24). A double jump and a jump down a hillside stay below that.

Press Use again while gliding to release the canopy. Each new press alternates release and deployment while airborne, including during a slow flare. Releasing preserves velocity and the next deployment restarts inflation. Holding the key only counts once. Touchdown and water entry end the sequence.

The close mesh subdivides each simulated panel in both directions. It preserves the pressure-cell seams, matches the two skins at the trailing edge and adds line tabs and curved rib tapes. The cloth shader filters the ripstop pattern and stitches with viewing distance. Remote canopies retain their existing mesh budgets.

Press Use (E by default) during a fall. The on-foot prompt appears above a drop of more than 4.5 m once descent exceeds 2 m/s, or during a faster fall over 9 m/s. A normal jump on flat ground leaves Use free. The pilot can jump out at any altitude once airborne. The aircraft HUD shows the exit binding throughout the flight. Release Use and press again to deploy. Opening takes time and a late deployment can still end in a hard landing.

The movement stick or A and D pull individual brakes. W lowers the nose. S pulls both brakes. A brief pull converts airspeed into lift for a flare. Holding the brakes settles into a slower glide. The mouse looks around independently. The flight panel displays surface clearance, airspeed and vertical speed. Touchdown or water contact releases the wing and returns to the selected camera.

- `game/parachute.h` integrates relative wind, opening drag, lift, slip, bank and the swinging harness at 120 Hz. The on-foot controller still owns collision and contact.
- `game/parachute_cloth.h` simulates two fabric skins over nine cells. The front fills before the wing takes the full load. Pressure, tension, shear, ribs and a stitched trailing edge constrain 666 moving points. The flight model drives the fabric.
- `game/parachute_collision.h` sweeps fabric points against nearby boxes and round trunks each physics tick. Two cylinders approximate the crown above a tree's walking collider. A brush deflects a tip and bleeds speed. A trapped inner line or heavy hit releases the wing. The player can pull again while falling if there is enough room.
- `engine/vk_engine/player/parachute_mesh.h` builds the panels, rigging and harness in the existing cloth pass. The hands and the brake lines use the same targets. The same pose drives a remote pilot.
- `engine/net/parachute.h` sends line extension, inflation, brake and riser inputs, bank, pitch and harness attitude in the nine bytes otherwise used by a seated or aiming player. Bit 5 of the seat byte marks flight while the seat bit is clear. The snapshot remains 48 bytes. The pilot resolves contacts. Other players see the resulting movement and release. Up to four nearby wings simulate their own fabric. More distant wings draw a coarse surface and lines.
- `tests/test_parachute.cpp` exercises opening, trim, wind, controls, flare, fabric constraints and another jump. For a live drop use `VIBE_TEST_DROP=155` with `tools/dev/run.sh`. The hook raises the player at frame 40 and presses Use at 12 m/s descent. Add `VIBE_TEST_PLAY=289:A` for a left turn.

## Voiced encounters

The 50 recordings in `assets/voice/island` use mono Vorbis at 22050 Hz. Each row in
`src/game/island_dialogue.h` maps a recording number to the spoken text, duration,
voice group and situation. Keep the numbers stable when replacing audio.

`src/engine/vk_engine/ui/encounters.h` selects one nearby speaker and preserves the
partner for a scripted reply. The HUD checks line of sight, the rendered character,
the nearest bus stop and exposure to rain. Personal greetings, objections and
apologies use the resident's social cues. New passing lines wait 7 to 11 seconds
between speakers and 65 seconds before the same resident can start again.

`src/engine/town_voice.cpp` decodes each recording once on demand. The spatial
source follows the speaker and the mouth follows the playback cursor. With
`VIBE_LOG_NPC=1` the voice log includes the view, caption, distance and gain
after the audio mixer has started reading the clip.

## Weapons, deaths, aircraft, the rocket on the network (2026-11-27)

- **The rocket is multiplayer** (protocol 11, `net::Event::Rocket`; `rocket.cpp` `rocket_net_send` / `rocket_net_event`). The flight is a fixed-step simulation (`engine/rocket_sim.h`) that gives the same flight on every machine from the same lift-off, so only its clock is sent: the machine whose button was pressed (`Rocket::net_owner`) sends the stage, the seconds left of the count or the seconds of flight, and the time warp - at once and every 2 s while it counts or flies. Another machine starts its count there, or (joined late, or off by more than the link explains: 0.5 s + 0.6 s per unit of warp) steps its own simulation to that moment, from lift-off again if it was ahead. The others see "<name> started the rocket's count". Both pressing: each keeps its own. `VIBE_LOG_ROCKET_NET=1` logs every word sent and received.
- **The rifle sounds like a machine gun** (REPLACED 2026-12-11 by "Weapon sounds: gunshots by distance and surroundings" at the end of this file; `engine/gun_synth.h`, `combat.cpp` `play_rifle_shot`): each round is one report made in code - the muzzle blast (a 2 ms burst of noise over a falling 150 -> 55 Hz thump), the bullet's crack, the bolt's clack and its return 2 cl later, the close reflections - three variants in turn; so a held trigger is heard at exactly `kRifleRps` and stops with the finger. Every round also starts its TAIL (a 1.6 s roll with three slap-back echoes) as a source of the spatialiser at the gun, so distance, direction, the air's low-pass and the reverb are the spatialiser's. Another player's rounds are spatialiser sources too (`multiplayer.cpp`). The files `assets/sounds/mg_shot_v1_*.wav`, `mg_tail_v1.wav` are written the first time they are needed (count the v1 up when the sound changes). `ClipID::MgShot1..3`, `MgTail`.
- **View recoil** (`game/aim_spread.h` `RecoilDef` / `ViewRecoil`, `kRifleRecoil`, `kLaserRecoil`; `combat.cpp` `spread_tick`): every shot kicks the view up (the first shots of a burst less) and a little to a side that wanders (leaning right on the whole for the rifle), given over ~35 ms. What the player pulls against the climb is taken off what is owed; 0.1 s after the last shot the view goes back by 85 % of what is still owed (time constant 0.16 s). Aimed 65 %, crouched 80 %. The spread cone (where the round goes round the crosshair) is unchanged: recoil moves the crosshair itself. `VIBE_NO_RECOIL=1` off, `VIBE_LOG_RECOIL=1` logs it.
- **The anti-aircraft rounds** (`aa.cpp`): they vanished, still bright, at 2.6 s. Now the air slows them (quadratic drag, 720 m/s at the muzzle, about 560 m/s at 1 km), the tracer burns 2.4 s and goes out over its last half second (`fx.cpp`; its light too, `descriptors.cpp`), and the round flies on unseen to 4.5 s. The guns lead with the time of flight that drag gives and a little more drop; they fire only when laid within 12 mrad (35 mrad let a gun still slewing fire 30 m wide at 800 m); the dispersion is a round cone of about 5 mrad, denser in the middle (was a square of +-10). `VIBE_LOG_AA=1`: every burst (distance, time of flight) and every hit.
- **The air defence looks before it shoots** (2026-12-05; the owner: "anti aircraft is trying to shoot through a mountain"). `engine/aa_sight.h` (pure; tests `tests/test_aa_sight.cpp`, tag `[aa_sight]`) and `aa.cpp` "LINE OF SIGHT". Every gun and launcher LOOKS about 3 times a second (`kPeriod` 0.3 s), the vehicles' first looks spread over one period by their number (golden-ratio steps), so 12 guns never look more than 3 in one frame. A look tests at most 3 sight lines: the aircraft it holds first (no flip-flop between two at nearly one distance), then the others in range and above its horizon, nearest first; a launcher's candidates leave out an aircraft a missile already flies at or another launcher locks. A sight line goes from the gun's pivot to the aircraft (1) over the land - stepped by half its height over the ground (6 .. 60 m), from 6 m out (its own hull and bank); the home tile's height field, the world's formula beyond at 6 octaves (car_ground's 9 octaves and its pads cost three times as much a sample and change nothing a sight line meets) - and (2) through the physics' static ray (`raycast_static`: buildings, rocks, bridges, trees) from 6 m out to 12 m short of the aircraft. **Behind cover**: a gun holds fire at once (a burst under way stops), a launcher's lock is lost; the turret / frame keeps following where the aircraft went for 2.5 s (`kMemory`, a crew waiting for it to come out on the other side), then stands still; seen again on a later look, it engages again at once. Per machine, as the AA's whole simulation is (no network change). **Cost**, measured (`VIBE_LOG_AA=1` prints it every 10 s): 11 vehicles, 366 looks and 525 sight lines in 10 s, 17 - 20 us a frame in all (it was 55 us with car_ground as the land). **Seen**: `VIBE_TEST_AA_RIDGE=1` finds a gun with high ground before it and flies one aircraft straight and level across behind it and back: gun 2 by the castle (-77, 23, 48) fires at it from 917 m, "lost sight of jet 11 behind cover (743 m; the ground at -62, 36, 92): holds fire" behind the bank before it, "sees jet 11 (819 m): may fire" on the far side; where the line sweeps through the trees on that bank, the gun stops and starts with each look (a tree blocks as a hill does). The log line names what blocked (the ground or a solid, and where).
- **The aircraft patrol a wider area** (`spacejets.cpp` `tick_spacejet`, state `state/spacejets.h` `zones`): three patrol areas - the castle (520 m), the airbase - since 2026-11-27 the airfield north of the river, its runway's middle (780, -390), 650 m ("The airfield"); until then the launch site at (1600, 830) stood for it -, and the open sea beyond the coast east of it, found from the ground at start (first 400 m in a row under the water line on a walk out from the pad, then 900 m on: (3100, 830) today; 650 m). Waves come in from round the middle of the three (3.2 km out), fly to one of them (the castle 40 % of the time), orbit any of them (300 - 750 m), turn back over any of them, and leave beyond 3.6 km. Bomb runs still aim only round the castle. The log says where the areas are (`[jets] patrol areas`).
- **The rifle carried low** (`anim/character_animator.h` `CharacterAnimationInput::carry`, `WeaponDef::carry_*`): the NPC soldiers' rifles were drawn at the VIEW frame (`npc_world.cpp` never took the animator's `weapon_offset()` - the players' avatars did): level at the eye, away from the hands. Now they take it, and seen from outside, somebody running with a rifle he is not using holds it across the body at the low ready - about the butt, the muzzle 35 degrees to the left and 33 down, canted 20, the butt off the shoulder to the right of the belly - whatever the head does. A shot brings it level for `hip_fire_hold`, aiming overrides it, eased in 0.22 s. The NPC soldiers on the run carry it so (`npc_world.cpp`); another player sprinting on the ground and not aiming too (`net_anim.h`, nothing new on the wire). Hook: `VIBE_BODY_CARRY=1` with `VIBE_BODY_FRONT`.
- **What a body that fell lies on** (`ragdoll.cpp` `corpse_obstacles`; `PhysicsWorld::corpse_props_add`, `corpse_cars_set`; `jeep.cpp` `corpse_car_bodies`). The physics had the level's boxes (castle, the station's and the pavilion's `.col` boxes - tables, counters, booths, stools, benches, desks), trees, rocks, bridges, the home terrain and each body's floor slab; the driven car is a vehicle. It had NO chairs (the station's diner chairs, the pavilion's desk and meeting chairs and sofas have no collider: they are sat on, not walked into) and no other car (parked and NPC cars have no physics): a body shot beside them fell through. Now, in the physics' CORPSE layer (only fallen bodies meet them - not walkers, bolts or the driven car): a seat and a backrest box for each such seat of the sites' `.nav` files, made once, and every car within 9 m of a body as a body moved with the car (kinematic) while a body lies there. `VIBE_LOG_CORPSE_OBST=1`.
- **Falling the way the shot drove** (`npc_world.cpp` `pick_shot_clip`, `npc_dying_pose`): the reaction is chosen by where on the body the shot struck, not only how high - the head, a shoulder (high on one side: `shot_spin`), a leg, the chest or the gut from the front, the back - and then FITTED: played left for right when the shot came from the other side than the take's (a leg gives way on its own side; a shoulder is driven back, the body spins that way), and turned over the first third of a second, by up to 35 degrees, so that the body goes down the way the shot pushed it (the take's own travel to the hand-over, or its prompt's when it hardly travels). At the hand-over the ragdoll gets the shot's push on the part that was struck, where that part is now (it was nothing). The log says which clip, mirrored or not, where it struck and the turn.
- **Two more death takes** (HY-Motion, `vibe_prompts/shot2.txt` in the hy-motion folder, cooked into `soldier.qanim`; `docs/animation/actions.md` "Death"): `shot_knees` (s37, frames 28 - 96: the knees buckle, a moment on the knees, then forward on the face; the physics at 1.8 s) for some shots in the gut from the front, and `shot_side` (s11, frames 36 - 88: struck on the right of the chest, staggers right and back and goes down on that side; 1.07 s) for some shots a hand or more off the middle of the chest - played left for right when the left side was struck. `shot_blown` and `shot_thigh` were asked for too and not made (the generation was stopped: the video memory was needed by the test games).

## Walking, glass, debris, the control house's path (2026-11-27)

- **Swimming** (2026-12-26, the owner: "add swimming to the game"; `game/swim.h`, `game/player.cpp`, `anim/swim_pose.h`, `anim/swim_layer.cpp`, `vk_engine/player/swimming.cpp`; tests `[swim]` in both test programs).
  *What was wrong*: in deep water he played the ground's walking clips laid on their side, rifle in hand, and could only leave the water where it got shallow.
  *In and out*: wading slows from full pace to a quarter as the water comes up; at 1.30 - 1.52 m over the feet they let go (`Depth`, with a hold so that a wave does not flip it), at 1.12 m he stands again. Weapon and torch are put away and come back by themselves. An edge up to 1.10 m over the water is climbed by swimming against it for a quarter of a second, up to 1.75 m with Space (`find_edge`: boxes - a jetty, a boat - and ground), hands on the edge, then one foot after the other (`Out`).
  *Moving*: still = treading water, 1.55 m/s = breast stroke, sprint 2.75 m/s = front crawl. The river carries him at 0.9 x its current (0.87 m/s measured under the road bridge below the castle).
  *Diving*, the simple version: the crouch key goes down, Space comes up, under water he swims where he looks, and he floats up by himself unless he looks more than some 20 degrees down. There is NO breath limit.
  *Which water*: `water_surface_drawn`, see water-and-vegetation.md "What is in the water".
  *Each stroke* (`swim_stroke`) makes its own drops, ring and wet sound where the hand goes in; other players' too, from the flag, place and speed that were already sent - no change of the protocol.
  *Test courses*: `tools/dev/courses/swim_*.course` (the lake, the jetty with boat, sea and beach, the river, the first person with `VIBE_TEST_TPS=0`). *Not there*: wet clothes, a breath limit, people of the town swimming.
- **Over things: when he vaults, and when he does not** (2026-12-26, the owner: "many annoying situations that our character jumps over objects weirdly. in the fuelstation shop it happens"; `game/vault.h`, `game/player.cpp`, tests `[vault]` `[over]`).
  *What was wrong*: the sprint key alone sent him over ANY box 0.5 - 1.2 m high, decided up to 6 m ahead (the in-between model needed 0.85 s of lead), the stick out of the player's hands for about 2 s, and running at it on his knees. In the diner he sprinted up onto a table.
  *The rule* is one plain function, `over_choice(Ahead) -> Step | Vault | Block`: up to 0.45 m is a step; a vault needs the stick held straight on (within 30 degrees), a sprint of 4.6 m/s or the jump key pressed on a run, open sky, a fixed level thing on the ground, 0.50 - 1.15 m high, 0.7 - 1.3 m deep at most (the lower the deeper), reaching 0.4 m past him on both sides, room over it and beyond, nobody there, a floor beyond at about his height - and he must be one leap away (0.3 - 0.5 s). Everything else stops him. `look_ahead` makes the numbers from the boxes (boxes that stand together are one thing); what the boxes do not know (`VaultWorld`: the roof, the ground, the people) comes from `game_loop.cpp`.
  *The motion* is the clip `vault` itself (`mbricks_targets.qanim`, now in the game's set), its crossing at the path's crossing, its root on the floor under the path, raised or lowered to this top, the right hand held on the real near edge while he passes it (`player_body.cpp` `leaping`). Until his feet leave the ground, letting go of the stick calls it off; anything that comes into the way stops him at any time; none begins within 0.45 s of the last. The eye goes up half as far as the body.
  *Off an edge onto the ground* (a terrace, a kerb's back): the drop to the terrain was eased only when a rock was near; elsewhere eye and body fell 0.43 m in one frame. Eased everywhere now (`game_loop.cpp`, after the terrain clamp).
  *Furniture*: indoors a thing with a small top over 0.32 m is no step (`collision::kFurnitureStep`), and the foot fit no longer stands his foot on a seat or crate that his body cannot step onto (`anim_ground_height` `box_top`).
  *The test course*: `VIBE_TEST_COURSE=<frame>,<file>` (`player/walk_course.h`) puts him at a list of places with keys, writes every frame's numbers and pictures of each case. `tools/dev/courses/`: the station, the cafe, the plaza and the beach stairs, the castle's car park, the recycling yard's blocks, the race circuit's wall (the one that shows a whole vault), coming to a stand out of every pace (`stops.course`).
  *Before and after* (the same keys in the game; "hip" = the most the hips moved up or down in one frame):

  | case | before | after |
  |---|---|---|
  | diner table, sprint | 2.15 s of vault from 5.6 m away, left standing on the table, hip 0.30 m | stops at it, 0.02 |
  | diner bench, sprint | vault 1.75 s, hip 0.38 | stops, 0.03 |
  | counter, goods, stools, crate (walk, run, sprint) | stopped | stopped, 0.04 at most |
  | wall with a 5.8 m drop behind, sprint | vault 2.20 s, over the edge | stops ("a drop") |
  | the same wall at 50 degrees | vault 1.83 s | slides along |
  | station planter 0.6 m, sprint | 2.15 s, left standing on it | one leap of 0.73 s, on at full pace, 0.05 |
  | circuit wall 0.93 m, sprint / run + jump | (not run) | one vault 0.93 s / 1.20 s, 0.07 / 0.06 |
  | parked cars, sprint | (not run) | stops at the car |
  | off the cafe terrace, 0.43 m, run | 0.44 in one frame | 0.05 |
  | beach stairs up, down, sprint down | (not run) | 0.07, 0.06, 0.08 |
- **Walking past small things and rocks** (`game_loop.cpp` after the terrain clamp; `game/tri_collision.h` `Round`, `round_in_box`, `resolve_capsule_rounds`, `floor_below_rounds`; `tests/test_tri_collision.cpp`). (1) Against the rock formations' triangles the walker's capsule now starts at the STEP height (`VIBE_WALK_STEP`, 0.40 m over the feet): an edge, knob or lip below that is a step, not a wall - a floor probe (the middle and four points 20 cm out) finds the highest walkable face within the step and lifts the walker onto it (`step_smooth_offset` eases the eye). Before, any edge over 13 cm stopped the walk. (2) Boulders and tree trunks had square boxes - walking round one caught on a corner and stopped. Their boxes now carry `AABB::round = 1` (`world_props.cpp` boulders and trunks, `veg_stream.cpp` trunks): `rebuild_tick_aabbs` (props.cpp) leaves them out of the walker's boxes (`near_round_` / `tick_rounds_`) and the walker meets the upright capsule inside each (radius half the box's width, top the box's top) - it glides round and can stand on a stone's top. Cars, NPCs and the physics still see the boxes. The boulders in the water (`water_fx.cpp` boxes) are turned into their round stones the same way. (3) The castle lane's stones were added AFTER the static prefix of `tick_aabbs_` - counted as moving boxes, which get no step-up: a knee-high stone stopped the walk dead. Now in the static prefix. Foot placement (`anim_ground_height`) stands on a boulder's round top. Switches: `VIBE_WALK_OLD=1` (all as before), `VIBE_LOG_WALK=1` (a line per 30 ticks of rock / round contact).
- **Glass mirrors the scene** (`shaders/glass_common.glsl` `glass_ssr`, `glass_room`, `glass_reflection`; `glass.frag`, `glass_pane.frag`). Fresnel from 7.5 % head-on (double glazing) to a mirror at a grazing angle (was 4 %). What the pane mirrors: the mirrored line of sight marched through the depth buffer (30 growing steps to ~70 m, refined by halving; `scene.lp_params` turns depth into view depth) and the frame copy read where it hits; where nothing is found, outdoors the sky / ground / sun as before, and with the eye INDOORS (under a shelter's roof: `fx.cpp` sets `GlassState::indoor`, pushed as `grass_params.x` / pane `misc.w`) the room itself - the frame copy turned about the middle of the screen, softened (what is behind the eye is not on the screen; a room is much the same all round). Dark outside, that is what a window shows from inside; by day the view through it outshines it. Outside by day the trees and buildings beside a window are in it where they are on the screen. `VIBE_GLASS_INDOOR=0/1` forces the indoor test.
  *No streaks* (2026-12-14, the tower apartment's windows on the FSR path, black vertical streaks worst at night; Ray
  Reconstruction had smoothed them): the march judged "hit or hidden" by how far the COARSE step had gone behind the
  depth, and every pixel used the same run of step lengths - so neighbouring pixels flipped between the scene and the
  fallback along the contours of that run (a jittered start turned the bands into grain and was reverted). Now the test
  is made at the crossing refined by halving (6 halvings), against a surface thickness of 0.30 m + 2 % of the depth;
  a ray that passed BEHIND something goes on marching (it is tested again at its next front-to-behind crossing); a
  step covers at most ~16 px on the screen (40 steps); the hit's weight eases out between half and the whole thickness.
  No temporal filter, no noise.
- **Glass pieces land on what is under them** (`glass.cpp` `glass_tick`; `Shard::fy`, `fy_at`): the floor was measured once at burst, half a metre either side of the pane's middle, and every piece came to rest at that height wherever it flew - over a lower lawn, beyond a sill or a step: in the air. Now the floor under the piece itself (terrain, or the physics world's first hit straight down from just above it) is measured again every 25 cm it travels. `VIBE_GLASS_FLOOR_OLD=1` (taken out on 2026-12-04): the old way.
- **Debris at the service station** (`tuft_place.comp` debris branch; `plant_gpu.cpp`: the station's flat pads from `drive_pads_` passed in `P_COL1` / `P_COL2`, unused by the debris' colours). The forecourt and the walk along the shops are mesh slabs at their own heights; the debris stood on the ground's height under them - centimetres over the asphalt or hidden under it. On them now only litter, on the slab's top. And anywhere: no debris but litter where the ground kinks within 2 m (over 0.35 m off straight: a terrace's rim, the foot of a retaining wall) - the 1 m height bake cannot say where the drawn ground is there. `VIBE_DEBRIS_OLD=1`: as before. (Also `VIBE_LOG_NF=1`: a line when a near-field ground bake lands beyond the home tile - how many texels are cut free of grass, how many cut boxes are known; `veg_stream.cpp`.)
- **The control house's slab and path** (`rocket.cpp` `place_house_path`, from `place_launch_site`; the "little house in the grass" - the launch site's stone control house at (1512, 36, 816); the chapel already has its paved side road to the door): a concrete slab 2.8 x 1.9 m before the door's steps, 3 cm over the highest of the ground under it; a worn gravel path (`kTexGravel`, ragged edges, ~1.1 m wide, a low bed: crown 7 cm over the ground, edges sloping under it) curving from it out to the pad's apron 18 m east, ending in a concrete step onto the apron's edge (with a walker's box). Grass cut under all of it (`home_grass_cuts_`). Heights: the ground as DRAWN - all the octaves and the close relief (`raymarch_ground_relief`: stones and rills a hand high); on the bare 9-octave height it was buried. Logged: `[house] path from the door ...`. `VIBE_NO_HOUSE_PATH=1`: none. `VIBE_HOUSE_PATH_LIFT=<m>`: all of it higher (a test aid).
- **A plain jump, seen from outside** (2027-01-01; `anim/jump_pose.h`, tests `[jump]`, `tools/dev/courses/jumps.course`, tuning `jump_pose`). The controller leaves the ground in the frame of the key, at 8.5 m/s, and keeps doing so: the jump answers at once. From a stand that was a doll lifted by the head, 1.1 m up on straight legs. The drawn body now bends for the first tenth of a second with its feet where they stood, springs after the capsule and has caught it up before the top; both feet are drawn up under him, one a little more and a little sooner, and are down again for the ground; the hips give up to 27 cm on landing (14 before), the trunk forward over the knees. At a walk in part, at a run only the knees: a runner's push-off is the take's. His own view from the eyes is unchanged.
- **Over a rail, a low wall or a fence from a stand or a walk** (2027-01-01, the owner: "jump over low obstacle animations, like barrier of road", "pressing space to jump over a fence should have its own animation", "holding with both hands and then hop over it ... too much clipping"; `find_climb`, `climb_choice`, `ClimbTake` in `game/vault.h`, the takes' numbers in `game/climb.cpp`, tests `[climb]` `[rail]` `[vaultclip]`).
  *What he does*: the jump key at a rail, a low wall or a fence 0.50 - 1.32 m high, at most 1.15 m ahead of him and within 55 degrees of straight on (or walking against a road's rail for 0.45 s): he turns square to it, puts both hands on top, bends his knees, pushes off, draws both legs up past it on his right and lands on both feet beyond. Four takes: from a stand, from a walk, in a hurry, and a higher one for 0.87 - 1.32 m. Running straight at it is still the leap above; everywhere else the jump key is the jump it was. Never indoors, over furniture, over a drop, or where somebody or something stands beyond.
  *The roads' rails* were no obstacle to a walker (only to cars): he went through them. They are lines with a thickness now (`Bar`, `RoadFurnitureSys::bars_near`), at whatever angle they lie: he stops at them and slides along, with no corner to catch on (`bars_push`).
  *The takes* are generated from a table of where hands, feet and hips are (`tools/anim/acts_over.py` `hop`, `kimodo_act.py --set over`), cooked to `assets/character/over_motion.qanim` and played along their own way over the ground, the barrier of the take on the real one; a lower or higher barrier moves the body while it is in the air, a deeper one lengthens the flight.
  *Clipping*, measured in the game on the drawn body, legs as thick as legs are, every frame (`gap` in the test course's table): the first version (one leg after the other) went through the rail; now the nearest any part comes is 2 cm at the road's rail and 7 cm at a 1.02 m fence, from a stand, a walk, in a hurry and back again (`tools/dev/courses/rails.course`, `fence.course`).
  *Other people do it too* (`npc/npc_hop.cpp`, `Act::Hop`, tests `[hop]`): police and soldiers after somebody or on their way in a fight, an officer walking to a place or back to his car, whoever runs away. Asked eight times a second, and only when where he goes lies beyond it: what is before him (`World::set_barrier`; `security_world.cpp` `low_barrier`: the roads' rails and walls, and what stands there as boxes), is there room where he comes down, is nobody on it just there (he waits 2.5 s at the most). Then he goes the take's own way, as the player does: place and height come from the same `VaultPlan`. An officer's pistol is in its holster meanwhile (he needs both hands; `officer_gun` keeps what he is told for when he is down), a soldier keeps his rifle in his hands; neither aims nor fires until he is down, and neither forgets whom he is after. Before, a rail stopped an officer for good, and who ran away went through it.

## Hit physics: bullets, cars, blasts (2026-12-03)

Owner: "shooting people sometimes result in people flying 5 meters. unrealistic. really make it more realistic with proper hit physics. right direction etc." and "make it possible to hit people with a car. use proper physics".

**The rule.** Whatever strikes a body gives it a MOMENTUM worked out from what struck it - never a speed picked by hand. The maths is `src/npc/hit_physics.h` (namespace `vibe::hit`, header only, no engine; `tests/test_hit_physics.cpp`, tag `[hit]`, 8 cases); who struck whom is `vk_engine/car_hits.cpp`; the body is `ragdoll.cpp` `corpse_spawn` (its new last argument, `CorpseBlow`: kind 0 a shot, 1 a car, 2 a blast).

- **A bullet** is 4 g at 900 m/s: 3.6 kg m/s (`bullet_impulse`), at the point it went in, on the part it went into, along the shot. That is 0.045 m/s for the whole body, 0.13 m/s for the trunk, 1.8 m/s for a forearm: nobody is moved by a shot - the body falls under its own weight (or plays its reaction, docs/animation/actions.md "Death") and the limb that was hit jerks.
- **What it was** (the root causes; each is gone): (1) speeds picked by hand - a shove of 0.9 m/s for all of the body plus 60 kg m/s on the trunk for a chest shot (seventeen bullets' worth), the legs kicked out at 1.6 m/s for a leg shot, the trunk pushed back at the shooter; (2) every FURTHER bolt through a body that fell or was falling (`corpse_bolt_hits`) gave the part it crossed its mass x 2.5, up to 22 kg m/s - six bullets' worth a bolt, thirty bolts a second from the laser; (3) the reactions' clips hand every part over to the physics at the speed the clip moved it, up to 7 m/s a part with no limit for the body as a whole; (4) an NPC car's drawn body is a kinematic body of the physics for any fallen body within 9 m, moved to where the car is drawn each frame: a drawn car that jumped (its view corrected) by 2 m in one frame struck at 120 m/s, and the traffic drove through a body on the road at full speed.
- **A shot body falls** (`shot_part_speed_limit`, `shot_ground_speed_limit`): at the hand-over from a reaction's clip no part is faster than a fall from head height and a limb's jerk (12.5 m/s at the world's gravity of 25), and the body's middle no faster along the ground than it walked plus a toppling body's own 2.5 m/s (logged when it had to be held: `[ragdoll] the reaction handed the body over at ...`). For its first second the same limit holds whatever pushes it (`PhysicsWorld::ragdoll_limit_speed`; a WARN `a shot body was pushed to ...` names what had to be held) - unless a car that moves is at it. `[ragdoll] a body flew` is now a WARN from 3 m (was 8).
- **A car's drawn body that jumps** more than 45 m/s worth in a frame is put there, not driven there (`PhysicsWorld::corpse_cars_set`).
- **The fallen are in the one space** (`car_hits_tick`: `VSys::People`, keys from 300000, from 1.5 s after the fall, not a body held in a car's seat): drivers see somebody lying on the road and stop, the guard moves no car into him. `VIBE_NO_BODY_STOP=1`: as before.
- **A blast is the only thing that throws** (`npc_blast`, `blast_velocity`): away from it and a third up, 11 m/s right at it falling with the square of the distance to nothing at its reach (7 m for a car that blows up, `car_shot.cpp`); within 6/7 of the reach it kills, and bodies that lie there are thrown too. It was a shot's reaction: people sank where they stood.

**Cars strike people.**
- *The blow* (`car_blow`): car (its mass) and person (80 kg) closing at v, restitution 0.1: the person's middle leaves with (1 + e) M / (M + m) v, the car loses (1 + e) m / (M + m) v - momentum kept, no energy made (tested). The bumper strikes LOW (`part_share`): every part of the body below the front's edge (0.65 m a sports car, 0.8 m a car, 1.0 m a pick-up or the jeep, 1.15 m a van; `front_of_kind`) gets all of it, what is above less (a quarter at the head) - the legs go with the car and the trunk turns onto the bonnet, where the car's own body in the physics meets it; from a throw's speed on the bonnet's slope lifts it (`scoop_up`, at most 3.5 m/s). A lorry's or a bus's flat front (2.2 m) takes all of him at once, no lift.
- *By the speed they close at* (`blow_of`): under 0.5 m/s a touch; under 2.5 m/s (9 km/h) a BUMP - he staggers (the animator's flinch and impact layer, `npc_bumped`) and stops the car; from 2.5 m/s he is knocked down; from 5.5 m/s (20 km/h) thrown. Hurt or dead by the speed (`car_kills`, the same on every machine from the person's number: never under 20 km/h, one in ten at 30 km/h, half at 55, nine in ten at 80); the ambulance's case is somebody hurt or a body (`Corpse::fate`, `medic_corpse_fell`). A player's health: `car_damage` (a third at 30 km/h, dead from 60).
- *The NPC cars* (traffic, commuters, ambulances, lorries). Their drivers still brake for people and the guard still never moves a car into somebody. New in the guard (`VehicleSpace::may_move`, "STRUCK" in `npc/vehicle_space.h`; on with `set_strikes(true)`, which the game does - the guard's own tests keep the old rule): a car that could not have stopped - with its driver on the brake at 8 m/s2 over the gap that was left (`speed_at_contact`) it is still faster than a knock when it reaches him - strikes him: the strike is noted (who, by what, its velocity, the closing speed) and the car is let on, because he is a body now and no longer in the space. `car_hits_tick` takes the strikes after the systems stepped: `npc_struck` makes the body (the person leaves the NPC world as somebody shot does), the driver is braked hard and stays a few seconds (`npc::World::push_car`), the crowd hears a crash (`ThreatKind::Crash`). A car that creeps (or had the room to stop) is stopped by the guard as before and he is asked aside. The paramedics (keys from 200000) are never struck.
- *A player on foot* struck by an NPC car (`player_struck`): the same blow - knocked along with the car's speed, hurt by `car_damage`; with no health left he is back where the session began, as when shot. He still stops the car (he is no body of the physics). Another player on foot is told as a `Hit` event with that damage.
- *The car a player drives* (on the driver's machine): its outline on the ground against everybody of the NPC world on foot, swept one frame ahead. A touch or a bump takes the car's closing speed away (`vehicle_impulse`: it never passes through anybody); a knock or a throw makes the body, takes his share of the momentum from the car, a thud, and from 30 km/h a dent (`cdmg_->hit` at a third of the speed). From there the car is a body of the physics that meets the ragdoll (layers CAR and CORPSE).
- *The network*: the machine that saw it tells the others with `Event::NpcHit` - `v >= 1`: a car (`b` its velocity, `a[0]` the closing speed, `a[1]` its mass, `v - 1` its front edge); `v <= -1`: a blast (`b` the throw); `v = 0`: a shot, as before. No change of the wire format.

**Measured** (the service station, 1280 x 720 test runs; `[ragdoll]` and `[hit]` log lines):
- Shots: 18 people shot once before the change and the same 6 after: every body came to lie within 0.8 m of where it stood, before and after (the flights were NOT reproduced by single shots at people standing and sitting there - the causes above were found by reading the code and the numbers in it, and each is closed; see "not checked"). After: `shot in the Spine: 3.6 kg m/s ... that part +0.13 m/s, the whole body +0.045 m/s`. A burst of 30 bolts into six bodies that lay: none moved, with the old 22 kg m/s as with the new 3.6 (at the world's gravity of 25 the ground's friction holds a lying body; the old push acted on bodies still on their way down).
- A car (1450 kg, no car drawn: `VIBE_TEST_CAR_HIT=1700,0`): 10 km/h - knocked down, leaves at 2.9 m/s, lay 1.3 m on; 30 km/h - thrown, 8.7 m/s, 2.2 m; 50 km/h - 14.5 m/s, 3.4 m; 80 km/h - 23.2 m/s, 6.8 m (the car loses 0.16 / 0.48 / 0.80 / 1.28 m/s).
- A blast (`VIBE_TEST_BLAST`, 2.5 m from somebody): thrown at 4.3 m/s, came to lie 1.3 m on.

**Hooks**: `VIBE_LOG_HITS=1`; `VIBE_NO_CAR_HITS=1` (no strikes: the guard stops every car dead, a player's car passes through people, as before); `VIBE_TEST_CAR_HIT=<frame>[,<km/h>[,<flat>[,<skip>]]]` (the nearest person on foot struck as by a car from the eye's side; 0 km/h: the four nearest at 10, 30, 50, 80); `VIBE_TEST_CAR_RUN=<frame>[,<km/h>]` (the simulated car put 12 m from the nearest person with a clear run and driven at him); `VIBE_TEST_STEP_OUT=<frame>` (the player put 2 m in front of the nearest NPC car faster than 8 m/s); `VIBE_TEST_BLAST=<frame>[,<m>]`; `VIBE_TEST_HIT_BURST=<frame>[,<bolts>]` with `VIBE_TEST_OLD_KNOCK=1` for the old push; `VIBE_NO_BODY_STOP=1`.

**Not checked / open** (the test machine ran six games at once that night; say so rather than guess):
- The car a player DRIVES into somebody (`VIBE_TEST_CAR_RUN`): the code is in, the hook's runs never got to the strike (first the hook's own faults, then runs killed or starved). Not seen: the body over the bonnet, the bump that staggers at walking pace.
- An NPC car that strikes somebody in the game: the guard's rule is unit-tested only; none happened by itself in about three minutes of traffic (drivers brake in time, as meant). A player struck by an NPC car (`VIBE_TEST_STEP_OUT`): not run.
- Two machines: the `NpcHit` car and blast forms were not run over a network.
- The fallen being in the space could hold traffic behind a body until the ambulance has been: not watched for jams.
- The 5 m flight itself was never caught in a run, so no before/after number for it.

## Sparks of a shot, a bomb on a roof, a crater in paving (2026-12-04)

The owner: "sparks of shooting are sometimes too big. make it more realistic" and "a missile can go through the roof in the hangar. also the crater has road texture instead of mud".
- **Sparks by what was struck** (`engine/impact_sparks.h`, tests `[sparks]`; `combat.cpp` the impact, `car_shot.cpp`, `shaders/gpu_particles.vert`). The causes: (1) every strike threw the same 45 flecks (2 x 14 x the setting `spark_scale` 1.63) at 15 m/s plus two of 38 m/s living a second, whatever was hit; (2) a spark was drawn as a 1/30 s exposure - streaks of 0.5 m and 1.3 m; (3) a fleck thinner than a pixel was drawn a pixel wide at no less than 15 % of its glow: the further away, the more light: from 100 m a 2 cm fleck drawn 0.7 pixel wide (some 10 - 25 cm, by render scale) kept 15 % where its share was 3 - 8 % - a far strike was a fan of bright bands. Now: earth, wood and glass give none (the earth's chips and dust are their own burst, as before); stone and concrete 1 - 6 flecks of 1.2 mm at 5 m/s that live 0.18 s; steel 3 - 14 of 1.6 mm at 7 m/s, 0.3 s, one at twice the speed; fewer and further along at a grazing strike; the setting scales how many, not how fast or big. Drawn as a 1/60 s exposure (a streak of 8 - 13 cm) and a sub-pixel fleck keeps its true share of the pixel (floor 3 %). What was struck: `hit_mat` in `update_projectiles` (stone unless a steel thing stopped the shot). Explosions' own spark bursts (`spawn_hit_particles`) keep their numbers; they share the shorter exposure and the pixel rule. `VIBE_LOG_SPARKS=1`: each strike's numbers.
- **A bomb stops on a roof** (`engine/blast_solids.h`, tests `[blast]`; `fx.cpp` the bombs' loop; `airfield.cpp af_blast_shell`). The cause: a bomb (the air strike's - the "missile" - and the patrol aircraft's) goes off where the physics' ray meets something or at the ground; the streamed places are no bodies of the physics (their colliders are boxes for a walker and a car) and the hangar's arched roof (8 m at the eaves, 19 m at the crown) had no box at all: the ray went through and the bomb burst on the hangar's floor. Now a place hands its buildings' shells over as triangles while its model is in (the airfield: `a_roof`, `a_roofdeck`, `a_clad`, `a_render`, `a_wall`, `a_door_h`), given back with the model; a bomb's step is tested against them (16 m columns). A burst on a roof is an air burst (no crater). `VIBE_LOG_BOMB=1` logs where a shell stopped one (seen 2026-12-04: the air strike on the hangar stopped at (1149.6, 79.7, -584.7), 13.7 m up the arch, an air burst). Not done: the quarry's, Shoreside's and the depot's shells (one call each, `blast_solids::add` with an owner of their own); the roof shows no hole; bolts still pass through the airfield's buildings (they are Jolt bodies and the airfield is not in Jolt).
- **A crater through paving that is a mesh** (`shaders/crater_cut.glsl`, used by `cube_depth.frag` and `cube.frag` - THE SAME TEST in both, or the pre-pass keeps a depth the colour pass has no surface for). The ground's own road already gave way to the crater's earth (2026-12-03). But much paving is a mesh 4 - 15 cm over the ground - the airfield's runway, taxiways, apron and the hangar's floor slab, car parks, forecourts, a road's apron and mouth - and the hole was dug in the ground under it while the flat slab stayed whole over it: a crater of road. Now a mesh face within 15 degrees of level, from 0.7 m under to 0.62 m over the crater's ground, is cut away in the bowl, and out to 1.22 radii the paving is broken into the ground road's 1.3 m slabs. Not the mesh terrain (`vTexParams.w` 2), not the GPU vegetation. Seen 2026-12-04 on the airfield's apron: the paving gone over the hole, the bowl's dark mud and the light thrown earth round it. Not done: the cut slab still casts its ray-traced and shadow-map shadow into the hole (the hole is darker than one in open ground); the cut edge has no thickness.

## Aim assist for the controller (2026-12-06)

The owner: "Enable auto aim for controller users." On a stick the view turns at a speed, not by a distance: staying on a moving target is hard. Four small helps, as console shooters have them, none of which takes the aim away:

- **The rules** are `game/aim_assist.h` (no engine types; tests `[aimassist]`): `Target` (what to aim at, its speed, its size, `hostile`), `tuning(strength, weapon)` (every number of the three strengths, per weapon the range), `pick` (the hostile target in range whose edge is nearest to the reticle within a margin - and IN SIGHT: a predicate is asked for the three best candidates only, the best first, so somebody behind a wall is never chosen and never hides the one beside him), and
  - FRICTION `friction`: the look stick's speed x 0.75 / 0.55 / 0.40 (light / normal / strong) with the reticle on the target, fading out over 2 / 3 / 4 degrees beyond its edge;
  - PULL `Tracker::pull`: the view follows 25 / 45 / 65 % of the target's motion across the view (the player's own strafing included), only while the player gives input, never faster than 40 / 60 / 90 deg/s, nothing for a target that stands still on the screen (no centring) and nothing on the first frame of a target (no jump from one to the next);
  - SNAP `Snap`: when the sights go up, 70 / 85 / 100 % of the way onto the nearest target within 5 / 8 / 11 degrees, over 0.14 s, stopping on the body rather than at its exact middle;
  - BEND `bend`: a shot whose line passes within 0.5 / 1.0 / 1.6 degrees of the target's edge is turned to strike it half-way out from its middle, led by the bolt's flight time (at most 0.6 s); a shot already on it or wide of it is left alone.
  Margins are angles on SCREEN: with the sights up they shrink with the zoom.
- **The engine's side** is `vk_engine/player/aim_assist.cpp`: `aim_assist_look_scale` (multiplies the stick's turn in `loop_handle_keys`), `aim_assist_tick` (after the stick: targets, snap, pull, the next frame's friction), `aim_assist_bend` (the two `fire_projectile` calls of `loop_weapons_and_edit`, before the weapon's spread), `aim_assist_sight` (a ray through the physics world and along the ground, stopping short of the target). ACTIVE only on foot or as a passenger, with a gun in the hand, in play, and while the controller was the last thing touched (`in_using_pad_`): a mouse is never helped.
- **Who is a target**: only what is hostile to the player - the other players of a session, the enemy aircraft (not his own airstrike, not one shot down). The NPC world's people are never targets: none of them is the player's enemy today (when one becomes one, he is one more block in the tick's "who is a target"). Ranges: people 110 m with the laser, 160 m with the rifle; aircraft 700 / 900 m.
- **Setting**: Controls > Controller > "Aim assist": Off / Light / Normal / Strong, saved as `pad_aim_assist` (0..3), default Normal.
- **Hooks**: `VIBE_TEST_AIMASSIST=walk[,<metres>]` - a target of the test's own walks to and fro across the view (1.4 m/s, 5 m each way) that far ahead, drawn as a frame (white while it is the assist's target); `wall` - it stands 4 m behind the first solid thing along the view; `people` - the NPC people count as hostile. `[pad] aim assist: ...` lines with `VIBE_LOG_PAD=1`, a synthetic controller (`VIBE_TEST_PAD`) or this hook: the target, how far the reticle is off it, the stick's factor, the pull; "none in sight ... the line to it is blocked at N m - no help" for a target behind something.
- **Not done**: vehicle and aircraft weapons (the flown aircraft's gun is aimed with the whole aircraft: turning it for the pilot is not a small help - a lead mark in its HUD would be the right one, not built; a car has no weapon of the driver's); sharks; in third person the angles are taken from the eye, not the camera over the shoulder (a degree or so of difference at close range). Not verified with a real controller in the hands.

## Stairs: the eye over steps, the ground under the way down (2026-12-08)

The owner: "walking the stairs at the beachfront results in very jerky movement because of the stairs. this must be more fluent" and "at the top of the stairs, terrain is coming through the stairs". Agent "stairs".

- **Measured first** (`VIBE_LOG_EYE=1`: every frame the eye as drawn, the body, the ease, the feet's camera bob; `VIBE_TEST_WALK=1 | run | walk` holds forward at the run, the sprint, a walk; the stairs from x 1973 to 2016 at 60 fps). DOWN: 332 of 631 frames in the air - the walker FELL off every tread (box treads have no step down; the terrain's sticky snap is the terrain's only) and landed 1.6 treads on, the eye's change per frame from 0 to -9 cm and back to 0 at each landing; the largest change in one frame 45 cm. UP: every step a one-frame DIP of up to 15 cm: the body is drawn between two physics ticks (`compute_frame_view`), the step ease was not, so the ease took the whole riser off while the drawn body had only part of it; then the exponential decay (10/s) moved the eye at 1.7 - 3.6 m/s by turns. The feet's camera bob (`body_cam_bob_`, src/anim) is about 1 cm and not the cause. Nothing was wrong with the stairs' colliders (one box a tread, 0.30 m deep, 0.19 m risers).
- **The fix, three parts, for every flight of box treads** (the beach's, the station's, the office's, the castle's, the airfield's, the houses'): (1) **step down** (`collision::step_down`, called in `game/player.cpp update_player`): grounded the tick before, not jumping, nothing under the box - he is put on the floor within 0.45 m below (the step-up's height) instead of falling to it; a ledge higher than that is still a fall. (2) **The ease is a critically damped spring** (`game/step_ease.h`, pure; `Player::step_smooth_vel`): a step up AND a step down (over 2 cm) go into the offset, which goes back to zero with continuous position and speed (`kOmega` 14/s: the lag on a flight is 2 v / kOmega - 0.36 m at the run, 0.6 m at a sprint; `kMax` 0.8 m). Only discrete steps go in - a jump, a fall, a terrain slope move the eye with the body. (3) **The ease is drawn between the ticks** with the position's weight (`Player::step_smooth_prev`, set where `prev_player_position_` is at the tick's start; `compute_frame_view`). The rock walker's ledge lift (game_loop.cpp) uses the same offset.
- **After** (the same runs): down 0 frames in the air, largest change in a frame 4.8 cm (the even descent itself is 3.8 cm a frame), the frame-to-frame change of that 0.8 cm (65 cm before); up 4.5 cm and 0.7 cm (24 and 39 cm before); a sprint down 0 in the air, 8.0 / 1.1 cm. Chart `build/trshot/stairs_eye_chart.png` (red before, blue after), clip `build/trshot/stairs_down_after.mp4` (3 s down the stairs, after). Tests `tests/test_step_ease.cpp`, tag `[stairs]`: the filter (no overshoot, no jump in speed, stable for any tick), a 40-tread flight of boxes walked down and up at a walk, the run and a sprint (never in the air going down, the eye's speed changes under 0.5 m/s in a tick, the feet end on the landing), a 1 m ledge is still a fall.
- **Not done**: the stairs are not a ramp for the collision (the body still steps; only the eye is eased - the third-person camera too, it starts from `eye_position()`; the drawn body goes tread by tread, its feet on the treads); NPCs are not changed (they walk the nav's straight lines between `st<n>` nodes). Not watched on the other flights in the game (the unit test's flight and the houses' tour, `[resi][walk]`, pass).
- **The ground under the way down** (place `beach_stairway` in `home.places`, after `beach_shore`): the quarter's terrace (`shoreside`, flat 48.5, blend 28 m) holds the bench at 48.5 m over the stair head; the plank path's last 5 m lay 2 cm over it and the top treads 10 - 15 cm (`VIBE_LOG_FEET` + `VIBE_FEET_AT` along z 2667: terrain 48.50 at x 1966 - 1970, 48.28 at 1973, 44.52 at 1982 where the tread is 44.52) - the ground as drawn, with its relief and grit, came up through both. Now a `ground sink 0.35 feather -1.6 -0.3` over x 1951.2 - 1990, z 2664.45 - 2669.55: the ground as drawn lies under the boards (CPU and shader read the same stamp, so the walker's terrain clamp is under the treads too), back to the natural ground 1.4 m beside the stairs; the lantern and lamp posts' feet (0.5 m in the ground) stay in it. Pictures `build/trshot/stairs_top_before.png` / `stairs_top_after.png`, `stairs_side_after.png`. Tests `[places]` (`in_shoreside` has its box).

Hooks: `VIBE_LOG_EYE`, `VIBE_TEST_WALK=run|walk` (new values; `1` and `sprint` as before).

## Talking to people (2026-12-07)

- (2026-12-07) **Dialogue with film cuts** (the owner: walk up to the beach-bar keeper, E, "Hello stranger, how can I help you?",
  three choices, the camera cutting film-style on each line). *Words*: `levels/city/world/tideline.dialog` - a plain text format
  (`dialog / who / name / role / start`, then `node` blocks of `say / mood / gesture / shot / sound / hold`,
  `choice <text> [| <note>] -> <node>`, `next`, `pay <n> [else <node>]`, `cash`, `serve`, `end`); parsed and checked by
  `game/dialog.h` (every reference exists, an end is reachable; tests `[dialog]`). The drinks are the menu boards' own
  (`tools/beach/make_beach.py`), paid from the one wallet `player_cash()`. *Camera* (`game/film_shot.h`): over the player's
  shoulder, close-up, reverse, two-shot, wide - all on one side of the 180-degree line chosen at the start by ray room,
  the face framed on the upper third, pulled in front of walls by a ray, 0.8 s eased blend in and out, a slight handheld
  drift, a cut resets the upscaler's history. Letterbox to 2.39:1, depth of field focused on the face (`g.dof.z` given
  to `exposure.comp`'s autofocus), the world's sound ducked to 0.62 (`pilot.cpp` duck), a soft key + fill sprite light on
  her face (`lights.cpp`). *Her*: held by `npc::World::hold` (stops, turns to the player, her day waits); eyes on the
  player, the line's gesture (`anim::Gesture` Talk / Point / Wave / Shift, a nod or laugh through the look target), the
  line's mood as the face's emotion, jaw and lip width from the text's letters (`dialog.h mouth_at`); the serve: back bar
  mixing (`wk_mix`), back with a cup, the right hand out to the counter, a glass prop stays there until the player walks
  off. *UI*: subtitles with the speaker's name, typed out on the mouth's clock; choices in the pause menu's look (mouse,
  1-4, up/down + A / Enter); Esc / pad B leave. *Multiplayer*: local only; on a client the host is NOT told she is busy
  (no message for it) - she may walk off and the talk ends. Hooks: `VIBE_TEST_TALK`, `VIBE_TEST_TALK_PICK`,
  `VIBE_TEST_TALK_SHOTS`, `VIBE_LOG_TALK`.
- (2026-12-07, agent "voice") **Voices and lip sync.** *Files*: `assets/voice/<who>/<node>.ogg` (mono, 48 kHz, Vorbis
  q5, -18 LUFS, silence trimmed) and next to each a `.face` curve; the node names it with `sound voice/<who>/<node>.ogg`.
  Made by `bash tools/voice/make_voice.sh <who> <raw dir> [<emotions.txt>]`: ffmpeg trims, normalises and encodes,
  then `tools/voice/bake_face.py` runs the NVIDIA Audio2Face-3D v3.0 network (`network.onnx`, the "Claire" identity,
  offline on the CPU with onnxruntime, ~5 s a line; model and venv under `dev/a2f`, not in the repo) and solves its
  vertex output to the 52 face units + 16 tongue weights the way the SDK's blendshape solver does (bounded least
  squares on the front of the face, L1/L2/temporal/symmetry terms); the rest pose of the same emotion (2 s of
  silence) is taken off. The emotion per line is set by hand (`tools/voice/<who>_emotions.txt`: the emotion network is
  gated). *.face format* (`engine/face_curve.h`, tests `[voice]`): `face 1`, `fps <n>`, `keys <names>`, one line of
  weights a frame; unknown names are read and ignored. *Playing* (`people/talk.cpp` "VOICES"): the talk's clips load on
  a worker when the prompt shows (`voice_prefetch`); ONE world-sound stream at her mouth runs for the whole talk (the
  spatialiser's gain rises over 0.1 s - a stream a line clipped every first syllable), the first line waits 0.3 s for
  it; her level is 1/duck, so the duck lowers the world and not her. A recorded line lasts its recording
  (`dialog.h line_hold`: + `hold`, else 0.7 s), the subtitle types over 90 % of it (`text_clock`), the skip key
  silences it. A line without a sound keeps the letters' rhythm. *Face*: the curve, faded in 50 ms and out 150 ms, is
  ADDED to the mood's weights (`face_morph.cpp` calls `talk_face_add`); an unshaped (LOD 1) face gets the jaw and lip
  width from the same curve. *Mouth fixes with it* (`make_people.py`): faces whose corners lie on both rows of the
  gums piece are dropped (they made the white streak down the open mouth's middle), the lower lip's inside turns with
  the jaw on jawOpen (it stretched into a sheet), front teeth start at mouth depth 0 (were 0.12 - grey), the tongue at
  0.30, smile gain 1.45 with a stronger cheek lift and nasolabial bulge, f/v a little more. Hooks: `VIBE_NO_VOICE=1`
  (no voice, the old rhythm), `VIBE_TEST_TALK_CLOSE=1` (every line in close-up). Pictures: `voice_strip.png`, video
  `voice_talk.mp4` (shared `build/trshot`).
- (2026-12-08, agent "talkcam") **A clear view of her face** (the owner: "the camera in the bar scene is in front of some
  kind of object ... we don't see the face while she speaks" - the blender). *Cause*: the shots were placed from the
  two heads alone and only kept clear of walls by a ray from the framed head to the lens - nothing tested the line
  from the lens to her face. The bar's deck is 0.4 m up, so the counter top is 1.08 m over her feet and the blender's
  lid (`make_beach.py`, Blender (8.9, -21.38), beside her spot (8.25, -21.6)) reaches 1.49 m - her chin and mouth
  height. A player standing straight in front of her has it on the close-up's line (the lid across her face) and
  next to her chin in the over-the-shoulder. Swept from other stands along the counter (`VIBE_TALK_SIGHT_SWEEP`): the
  hut's middle front post (10.6, -22.0) behind the player in some over-the-shoulders and two-shots, the hanging-glass
  rail and roof beams in some wides. *Fix* (`game/film_shot.h` "A CLEAR VIEW OF THE FACE", `people/talk.cpp`): at
  the talk's start the place's triangles round the two are taken from `world_.meshes` (~21k at the bar, 2 ms); at
  each cut / new line six rays (brow, eyes, mouth, chin, either cheek; for the over-the-shoulder also the player's
  shoulder) go from the lens to the face, tested against those triangles and the player's own head and shoulders
  (spheres - a lens swung round her face put his head in front of it), and if one is blocked the nearest
  candidate pose that sees clear is taken - swung round the subject up to 36 degrees, raised / lowered, brought
  closer, cheapest first (`fix_cost`), never across the 180-degree line (`fix_keeps_side`), the wall pull as before.
  None clear: the shot as it was (logged). Hiding props was not needed. Hooks: `VIBE_TALK_NO_UNBLOCK=1` (the old
  placement, for before / after pictures), `VIBE_TALK_SIGHT_SWEEP=1`, `VIBE_LOG_TALK` (each shot's rays). Test
  `[dialog]` "a close-up blocked by a thing on the counter".

- (2026-12-10, agent "talk2") **A new talk, and the player speaks** (the owner: "The dialog with the bar woman must be
  completely different. First she says 'How can I help?' ... This time I also want that our player speaks. Male voice,
  tough guy, slow voice"; then "we need voice and also lip sync", "a bit more with closed lips, it's overly open now",
  "really make sure the lip sync is super realistic").
  - *The tree* (`levels/city/world/tideline.dialog`): "How can I help?" -> **Drinks** (the three drinks as before, paid and
    served) | **Tell me more about this place** -> "What about the beachfront?" (the bar, the sea, the lounge music,
    the boardwalk) / "What can we do here in the neighbourhood?" (dirt racing at the track, the rocket from the launch
    site; then the shopping centre and the castle by the river) / back | **Can you give me your number?** (a smiling
    "buy a drink first - then we'll see", which leads to the drinks or back) | leave. 15 lines of hers, 14 of the
    player's.
  - *Format* (`game/dialog.h`): under a `choice`, `line <text>` is what the player SAYS when he takes it (else the
    entry's text) and `voice <file>` its recording for the man's body; the woman's body plays the same file name from
    the folder beside it (`player_voice_file`: `voice/hero/x.ogg` -> `voice/heroine/x.ogg`). `answer_hold`: his line
    lasts its recording + 0.35 s; unvoiced, a reading time.
  - *Voices* (made as hers were: the text-to-speech service's "v4" speech model through its MCP tools, a preset voice
    per speaker, a short direction in square brackets before the text, provider defaults otherwise; raw files in
    `dev/voice_raw/<who>`, outside the repo). Hers: the preset "Helena" as before. The man: preset "Gideon", direction
    `[low, gravelly, slow, dry and calm]` - picked by measuring every male preset's preview: the lowest median pitch
    (84 Hz) and the roughest voice (least periodic); his 14 lines measure 78 - 106 Hz. The woman: preset "Onyx",
    `[calm, low, confident, unhurried]` (144 Hz, the lowest of the women). About 20 credits for the 34 new lines.
    `bash tools/voice/make_voice.sh hero|heroine|nadia <raw dir> [emotions]` makes the `.ogg` and `.face` files.
  - *The engine* (`people/talk.cpp` "THE PLAYER SPEAKS"): `Phase::Answer` plays his recording through the talk's ONE
    stream, moved to his mouth for it; the camera cuts to `Shot::Reverse` with a longer lens (`film::kSpeakerFov` 25 degrees; over her shoulder onto his face - the same
    placing, wall pull and six unblocking rays as her shots, `film_shot.h`); the key and fill light go to his face;
    the subtitle "YOU" is typed to the recording; she listens and nods once when he has said it
    (`talk_calm.h listen_nod`). While the choices are shown the camera now stays on HER (over his shoulder; it was the
    reverse), so the cut to him is his line. A key during his line stops it and goes on.
  - *His face*: the local player's own head was never shaped (the face pass only took the NPC world's avatars, the draw
    only asked for `person` heads). In a talk his third-person body is drawn whole (`tps.cpp`); on a MetaHuman build
    its head now takes a face-shape slot first (`face_morph.cpp`, slot id `kOwnFaceId`: its avatar has no id;
    `player_body.cpp` draws head and facial hair with it). `talk_face_own` gives its weights: his line's curve and a
    live face. The hero's `.qfm` files have every unit (measured against the bartender's: jawOpen 35 / 33 mm,
    mouthClose 17 / 17, press 8.5 / 7.8, pucker 15 / 13, funnel 12 / 12, rollLower 9.5 / 9.9, all 16 tongue units, the
    four pair correctives) - nothing was needed from the cook. The soldier in kit (player_mh 0) has no shaped head:
    he is heard, his face is still.
  - *Lip sync, what changed for both speakers and for her old lines.* (1) **Timing**: the curves come from the
    recording itself (the audio-to-face network), so they follow the sound's own phones; measured at every word that
    begins after a pause (the frame the lips have opened to 30 % of that word's opening against the frame the sound
    begins, 60 fps): hers 42 onsets, the lips 4 frames EARLY at the median (-12 .. +5); the man's 18 onsets, 1.5
    early (-4 .. +5); the woman's 15, 1 early (-2 .. +2) - the lips part before a word is heard, as they do. In the
    game the recording starts in the frame the line's clock reaches 0 and the curve is sampled `kFaceLead` (0.02 s)
    ahead of that clock (a drawn frame is on screen a frame later; the sound leaves the mixer a block later);
    `VIBE_LOG_TALK` prints the sound's read position against the clock. (2) **Less open** (`face_curve.h talk_gain_mh`, rewritten): the jaw a third under
    the lift of 2026-12-08 (0.1 -> 0.12, 0.3 -> 0.30, 0.6 -> 0.52; was 0.19 / 0.46 / 0.80), the lips' own opening x
    0.85 (was x 1.25 / 1.15), and nothing at all under a small opening (`kShutUnder` 0.06). (3) **Closures**: where
    the curve closes the lips over the jaw or presses them (`talk_seal`: p / b / m) the jaw goes nearly shut,
    mouthClose covers all that is left, the lips' opening and the funnel go to nothing and the lips are pressed - the
    network's own m left the lower lip 0.3 down over a shut jaw, which read as an open mouth; f / v: the lower lip
    rolled in further and not pulled down, the upper lip a touch up. A rounded, nearly shut w / oo is not sealed.
    (4) **Pauses** (`tools/voice/bake_face.py` "SHUT IN THE PAUSES", offline, with the audio): where the sound is silent
    for 0.15 s or more, jaw, lips and tongue go to rest - shut over 5 frames after the last sound, opening 6 frames
    before the next; a plosive's own short silence is left alone. Before, the mouth hung a little open and funnelled
    through every pause and after the last word. (5) **No jitter**: a zero-phase (1 2 1)/4 filter over neighbouring
    frames in the bake (no lag; the lip-closing units are not softened so a 2 - 3 frame closure stands); the game
    interpolates the 60 fps curve every frame. (6) **Tongue**: the curves carry the 16 tongue weights and the
    MetaHuman heads have those shapes - driven as baked. (7) **A live face** (`engine/talk_calm.h` "A LIVE FACE",
    tests `[talkcalm]`): on a stressed syllable (the jaw well open) the brows rise a little and the cheeks lift, eased
    over 0.16 s, and her head dips a few centimetres with it; the player's face blinks (every 2.4 - 5.2 s, 0.13 s)
    and his eyes dart a few degrees aside now and then. All of her 15 lines were baked again with this
    (`A2F_REUSE=1` runs only the steps after the network).
  - *Tests*: `[dialog]` (the new tree's words and ways, `line` / `voice`, `answer_hold`, every line of hers and every
    line of the player's for both bodies has its recording and curve), `[voice]` (the new mouth: less open, shut
    under the threshold, monotone; p / b / m sealed, f / v; the player's curves read and end shut), `[talkcalm]`
    (the listening nod, blinks, eye darts, stress).
  - *The sight rays at a streamed place* (the same day): since the beach became a streamed package its triangles are
    not in `world_.meshes` (the loader keeps them on the GPU only), so the clear-view rays tested against nothing
    ("0 triangles near the two"). `pkg_triangles_near(lo, hi)` (`places/package_stream.cpp`) reads the model files of
    the streams that are in again on a worker and keeps the triangles that touch the box; the talk adds them when the
    future is ready (logged, with the seconds into the talk) and fits the shot again. The colliders were not enough:
    the blender on the counter has none.
  - *For the player's body language* (`src/anim`'s side): `VulkanEngine::talk_player_speaking(float* energy)` - true
    while he says his line; energy 0 .. 1 is his eased stress (the jaw opening of the line's face curve through
    `talkcalm::stress_of`, eased over 0.16 s; 0 on an unvoiced line).
  - *Seen and small fixes after a visual tour* (the same day): her line is no longer kept (dimmed) over the choices -
    it read as clutter over the list; the list stands 10 px higher so the keys' hint is clear of the lower bar; at a
    talk's start the player steps aside (along the counter, if a ray says the way is free) from another person within
    0.75 m. Close-up clip of both speakers with sound: `build/trshot/talk2_closeup.mp4` (frames of a fixed-step run,
    the recordings laid in at the frames the log gives). Seen in it: her mouth closes between words and on m / b / p,
    his lips move with his line and he blinks. NOT good yet, and not the talk light (it is on him: the highlights on
    brow and nose): the player's face in the bar's shade is dark with a hard edge down the nose, paler patches round
    the eyebrows and a blotchy beard area - the head's textures / skin shading in shade, the look side's.
  - *Open*: the player's body makes no gesture and no head motion of its own while he speaks (`src/anim` is the other
    session's); his head nod on stress would go there. The soldier's helmeted head has no face shapes. On a LAN the
    other players do not hear or see a talk (it is local, as before).
  - *The player's fixed voice* (2026-12-10, agent "ritler"; the owner made the voice himself and wants it for ALL of the
    man's lines from now on). **Rule for every new line of the man's body (`assets/voice/hero/`)**: model
    `elevenlabs_v4` through the Higgsfield MCP tools, a dialogue of one turn per line, preset voice "Gideon"
    (`voice_type` preset, `voice_id` `1ad38ba4-9cc4-4f2f-9fde-b0fefdf67ae5`), `stability` 0.5, `similarity_boost` 0.75,
    only the line's text with inline delivery tags in front (`[calm]`, `[dry]`, `[serious]`, `[slowly]`, `[low voice]`,
    `[quietly]`, `[short pause]` between sentences). The character to match: the owner's 58 s reference narration -
    calm, low, serious, unhurried (median pitch 78 Hz). Then `bash tools/voice/make_voice.sh hero <raw dir>` (no
    emotions file, as before; -18 LUFS; a whispered line that the normaliser leaves under -18 because of the peak
    limit gets a limiter by hand). All 14 lines were made again this way (the earlier "Gideon" lines were another
    speech engine and sounded different); raw files in `dev/voice_raw/ritler`; about 3.5 credits (0.23 - 0.3 a
    line). The player's name stays out of everything the player sees. The woman's body (`heroine`) and the
    bartender keep their voices.

## Nadia speaks as a MetaHuman (2026-12-08, agent "nadia")
- **The default now**: the bartender is identity 22 ("nadia") unless `VIBE_MH_BARTENDER=0` (`player_body.cpp people_look`, the
  talker's pick; her files missing or `people_mh 0`: the MakeHuman woman as before).
- **What was checked in a real talk** (`VIBE_TEST_TALK`, `VIBE_TEST_TALK_CLOSE`, bursts of every frame): the `.face` curves drive
  her `.qfm` shapes through the same 72 weights (ARKit 52 + tongue 16 by name, `face_curve.h weight_index`) - jaw, lips, p / b / m
  sealed by mouthClose, f / v, o / u rounding, the tongue in the open mouth, the mouth's inside dark (material 17), the lid bones
  blink (the MetaHuman head is skinned to `*UpperLid` / `*LowerLid` like the old heads), the mood's emotion under the line.
  The camera: her eyes at 1.636 m (her `.rig`), the close-up's lens 4 cm under them; the clear-view search (`film_shot.h`)
  finds her face on every cut (0 of 6 rays blocked at the counter's middle).
- **Mouth too small on soft lines**: the curves are solved on the network's own face; on her shapes (each unit at the rig's
  full range) "Hello stranger" (jawOpen 0.33 at most, 0.08 on average) hardly parted the lips. `face_curve.h talk_gain_mh`
  lifts the line's own weights (not the mood's) on a MetaHuman head only: jawOpen `1.2 j^0.8` (0.1 -> 0.19, 0.6 -> 0.80),
  mouthClose in the same ratio (the rig's mouthClose is "lips together over an open jaw"), lower lip down x1.25, upper lip up and
  funnel / pucker x1.15 (`face_morph.cpp`; test `[voice]`). On her head alone (the identity of place `bartender`): the rest of
  the cast is being recooked by the other session; the MakeHuman heads are unchanged.
- **Brown blots beside her nose in a laugh**: the `.qfm` normal deltas. The cook (`mh_face_shapes.py bake_level`) turns each
  normal as the rig's coarser DNA mesh turns and then multiplies the delta by the unit's gain (`KEY_GAIN`, cheekSquint x1.5):
  at the cheeks 10 - 50 degrees off the normals of the moved cooked mesh itself (measured against normals made from its own
  triangles). Her normal deltas are left out (`face_morph.comp` `nscale` 0, from `face_morph.cpp`): the moved skin keeps its
  rest normals - clean in a laugh, jawOpen and the visemes. `VIBE_MH_FACE_NORMALS=1`: as cooked. The right fix is in the cook:
  the deltas from the cooked mesh's own triangles after the move (and the gain on positions only).
- **Teeth**: the rig's teeth picture read olive in the bar's warm close-up light: 40 % of its colour taken out (`people.glsl`).
- **Not lip sync, seen while looking**: dark smears on her cheeks and jaw when her head is bowed over the counter under the sun -
  there with `VIBE_NO_FACE_SHAPES=1`, `VIBE_NO_BODY_RT=1`, `VIBE_NO_PEOPLE_CAPS=1`, `VIBE_LP_CONTACT=0` alike (the MakeHuman
  Nadia has them too, lighter); `VIBE_NO_SKIN_BLUR=1` shows them as hard-edged shadow shapes. Not found; open. In the talk's
  shots (head up) they do not show. At a held `jawOpen` 1.0 the jaw's underside edge has a thin speckled dark line; in speech
  (jaw under ~0.6) it does not read.
- **Her body**: her height against the counter is right (1.75 m, the counter at her hip). Her hands (2026-12-08, agent "nhands"):
  the barman spots stood 0.34 m behind the inner edge of the counter's top (x 8.25 vs the top's 8.59, its boards at 8.75); on
  her body the work clips put the wrists 0.28 - 0.46 m in front of the hips (the clips were made for 0.45: her arms reach
  less), so half of the "on the top" frames had the hands in the air in front of the edge, and the plain stand of the talk
  hung them in front of her belly. Now: every barman spot is 0.21 m behind the edge of the top it works on and its aim IS
  that edge at the top's height (`make_beach.py` / `beach.nav`: x 8.38 at y -21.8 - clear of the blender - and -23.9 -
  the cutting board under her hands; the back bar's 4.95 against its 0.97 m work top, which was 0.86 m off); feet 0.25 m
  from the counter's boards, the belly about 5 cm from the top's edge. In the talk's plain stand (no clip, no gesture)
  `npc_world.cpp` "THE BARTENDER'S HANDS ON THE COUNTER" lays both palms flat on the top, 0.10 m past the edge, 0.40 m apart
  (the animator's hold layer; a gesture, the glass and the hand put out take them off). Hook `VIBE_LOG_BAR_HANDS=<n>`: her
  feet, hips and wrists against her spot every n frames. Open: the first second of `wk_mix` and `wk_slice`'s right wrist
  have the wrists 1 - 4 cm under the top's surface just past the edge on her body (the clip's 1.115 m is 1.04 - 1.07 on
  hers: the retarget, the other session's); the rest of the serve was not looked at. Pictures
  `build/trshot/nadiahands_before.png` / `_after.png` (working; the talk's two-shot).
- Pictures: `build/trshot/nadia_mh_sheet.png` (MakeHuman / MetaHuman, the same frames of one line, and the approach), video
  `build/trshot/nadia_mh_talk.mp4` (five lines in close-up, with her voice laid in by the log's "voice ... from frame" lines).

## Calm talk (2026-12-08, agent "calm")

The owner: "when people talk, don't let the arms move so erratically. Do it like the reference RPG's dialogue scenes. Calm
movements." The rules and their numbers are one file, `engine/talk_calm.h` (tests `tests/test_talk_calm.cpp`, tag
`[talkcalm]`); `VIBE_NO_CALM_TALK=1` plays talk as before (the comparisons below were made with it).

- **Measured first** (`VIBE_LOG_TALK_ARMS=<m>`, `people/talk_arms_log.h`: per body that stands still that near, every 5 s,
  the peak and 95th-percentile angular speed of the shoulder, elbow and wrist joints, the hands' speed against the chest,
  clip changes and gestures a minute, the clips played; a joint over 720 deg/s in a frame is logged with what played).
  - *Nadia*: a `gesture talk` line put the forearm up at once (in over 1 s) and stirred the hand at full size on three
    sines (3.3 / 4.6 / 2.7 rad/s, 4 - 6 cm); `gesture point` threw the whole arm out; and since the palms-on-the-counter
    change of the same day any arm gesture took BOTH hands off the top (hold half-life 0.25 s) for the whole line.
  - *The bar's groups* (`bar_crowd.h`): the talker changed every 5 - 8 s, so everybody in a group changed clip
    (`grp_talk_a/b` <-> `grp_listen` <-> `grp_laugh`) 8 - 10 times a minute; the talking loops' arms alone reach
    elbow 120 - 240 deg/s at the 95th percentile.
  - *Standing talkers elsewhere* (spot style 6, not beach dress): acted capture clips (`st_handshake`, `st_buy`,
    `st_upset`, `st_explain`, a big laugh) at full size, a new one every 13 s, plus the talking hand every 7 - 10 s.
  - Not the cause: the clip seams (closed by the cook) and the change blends (0.3 s half-life for 1.5 s, `calm_blend_`).
- **Changed**:
  - The animator (`character_animator.h`): `gesture_amp` (how far the arm goes toward the gesture, the stir with it),
    `gesture_rate` (the stir's pace), `gesture_blend` (seconds in and out); defaults = as before (`life_layers.cpp
    gesture_layer`).
  - Nadia (`talk.cpp`): one arm gesture a line, 0.35 s after it begins, none within 6 s of the last; the talking hand at
    0.45 of its size and pace, in and out over 1.5 s; a slow nod with it. With her hands on the counter
    (`npc_world.cpp` "THE BARTENDER'S HANDS ON THE COUNTER") the gesture stays ON the top: the right hand turns about 55
    degrees and lifts 6 cm toward the player (to her right for "over there") over 1.2 s, holds 1.8 s, lies down over
    1.3 s (`talk_calm.h hand_env`); the left hand never leaves the top; a shrug is the weight shift with the hands on.
  - The bar's groups: turns of 9 - 14 s; the talker's loop at 0.75 x; half of `grp_listen`'s arms laid over the
    talker's (layer clip on the caller's clock, `in.layer_time`, so it is never let go at the wrap).
  - Standing talkers elsewhere: `grp_talk_a` / `grp_talk_b` / `grp_listen` instead of the acted clips; the talking hand
    every 14 - 20 s, at the calm size, pace and blend.
- **Numbers** (same camera, same frames; whole scene, 20 s of talk / 46 - 55 s of the group):

  | who | clip changes / min | shoulder peak / p95 deg/s | elbow peak / p95 | wrist peak / p95 | hands peak / p95 m/s |
  |---|---|---|---|---|---|
  | Nadia, before | 0 (6 gestures / min) | 142 / 75 | 376 / 78 | 293 / 38 | 1.76 / 0.61 |
  | Nadia, after | 0 (0 arm gestures; 2 hand turns on the top) | 142 / 13 | 102 / 18 | 176 / 71 | 0.79 / 0.07 |
  | group talker A, before | 8.7 | 595 / 98 | 598 / 126 | 586 / 97 | 3.57 / 0.79 |
  | group talker A, after | 6.6 | 123 / 71 | 172 / 80 | 171 / 65 | 1.05 / 0.47 |
  | group talker B, before | 10.4 | 1855 / 94 | 2071 / 242 | 1559 / 209 | 12.30 / 0.83 |
  | group talker B, after | 5.2 | 683 / 84 | 1429 / 89 | 705 / 121 | 1.71 / 0.33 |

  Videos: `build/trshot/calmtalk_before.mp4` / `calmtalk_after.mp4` (shared tree; Nadia's two lines "The Tideline? ..."
  and "Up the stairs ..." in the two-shot, `VIBE_TEST_TALK_TWO=1`; then a group at the bar at 19:12).
- **Open** (src/anim, the other session's): group talker B's right elbow still jumps 25 - 50 degrees in one or two frames
  about every 2 s whatever clip plays (`grp_talk_b`, `grp_listen`; 700 - 1430 deg/s) - not in the clips (talker A plays the
  same ones without it); most likely the hold layer's elbow (a glass in that hand) - the "peak" column's rest. Not looked at:
  the seated talkers (`bar_talk`, `table_talk`), the laugh clip, other dialogues than Nadia's, and how it reads to the eye
  beyond the two videos.
- Hooks: `VIBE_LOG_TALK_ARMS=<m>`, `VIBE_TEST_TALK_TWO=1`, `VIBE_NO_CALM_TALK=1`.

- **Skin lighting, MetaHuman people (2026-12-08, agent "skinlit"; the owner: "skin colour or lighting is still not high
  quality ... super high detailed skin, also shadows and RT")**. The lighting half; the skin maps in the cook are the data
  half (another session). What was weak and what each became:
  - *The skin's specular map was not used*: every skin pixel had F0 0.028. Material 4's gbuffer1 .b now packs the
    roughness (top 6 of its 10 bits) and the map's SPECULAR (low 4 bits, dithered): `people_gbuf.glsl
    people_skin_pack / people_skin_unpack`, F0 = `people_skin_f0` = 0.056 x specular (0.5 -> 0.028; Unreal's 0.08 x
    specular scaled to skin's measured 0.028). Readers of .b for skin: `deferred_lighting.frag`, `rr_guides.comp`,
    `gpu_decal_apply.comp` (a decal keeps the specular). A pass that takes .b as a plain roughness is off by < 0.015.
  - *Lamps and the hand lamp lit skin as plastic* (one lobe, F0 0.04, Lambert to the terminator): they use the sun's
    skin model now - two GGX lobes (`people_light.glsl people_skin_spec`) and the per-colour wrap
    (`people_skin_wrap`), with a shadow ray for the wrap band behind the terminator.
  - *The skin blur smeared the highlight* (skin_blur.frag spread the diffuse AND the oil's sheen, red widest - a pink
    haze over every highlight): while the blur runs (`scene.people_info.x` + 64, set from `skin_blur.cpp
    skin_blur_split_on`) the deferred pass writes a skin pixel's light WITHOUT its highlight and the highlight's
    luminance in alpha; the blur's first pass carries the alpha, the second adds the highlight back in the hue of the
    light reaching the pixel and writes alpha 0. "THE SKIN'S HIGHLIGHT" in deferred_lighting.frag.
  - *The wrap band had no sun shadow* (N.L -0.2 .. 0.04 lit by the wrap without a ray: a red seam of sun on faces in
    shade): `light_vis.comp` and the inline path trace it too, from a point 25 cm toward the light (`dl_vis.glsl
    SKIN_BAND_RAY`; the ray from the surface itself would start inside the head's coarse traced copy).
  - *RR guides*: skin's specular albedo from its own F0 and roughness; the mouth (17) is not "pre-shaded".
  - *Ready for the data*: `people.glsl people_mh_micro` - a tiling micro-detail normal, off until `kMhMicroRect` (its
    rect in the wardrobe normal atlas, slot 56) is set; `kMhMicroTiles` repeats per half tile, faded by footprint.
    The skin normal atlas's alpha is read as specular x cavity, its blue as roughness.
  - Cost (RTX 4080, 1280 x 720, owner's settings, 15 views - three faces, a bare torso and a group at 5 m in sun, in
    shade and at night): deferred_lighting 0.70 - 1.26 ms before and after, the same within the runs' spread (+-0.05);
    light_vis the same. Pictures `build/trshot/skinlit_before.png`, `skinlit_after.png`.
  - Open: the brown cheek blots in a laugh are the face shapes' cooked normals (face_morph.cpp; off for the bartender
    only) - the recook fixes them; the traced head is the coarse level (nose / brow shadows); no transmission through
    ears (needs a thickness); the micro normal map does not exist yet.

## Armed guards at the checkpoints; every person a MetaHuman; the beach's new women (2026-12-09, agent "cast2")
The owner: "military guards with guns at all checkpoints", "make all people have the new human models", "some attractive
girls at the bar and beach, proper models with variations".
- **ARMED GUARDS** (`npc/npc.h` "ARMED GUARDS", `npc/npc_people.cpp` Guard, `vk_engine/npc_world.cpp`). The checkpoints are the
  sites' `guard` spots: the airbase's gate (`levels/city/places/airfield/airfield.nav`, 5 spots, a guard on 4), the launch site's
  gate (`levels/city/places/launch_site/gate.nav`, 5 / 4), the power station's lock and fence (`station.nav`, 22 / 21; four of them at the
  gate's lock) - at least two guards at every gate. (The tower's car park boom and the tow yard are no checkpoints: no guards.)
  - A guard is AT HIS POST: the spot he was made on, 4 - 10 minutes at a time, then the same spot again (no more walks to
    the guard house's seat or to another post). Style `npc::kStyleGuard` (15): no stance clip, no fidgets, no clip over
    the arms; the rifle in the hands (the runners' path: `armed`, `in.carry = 1` - low across the body, the hands on it;
    props.cpp draws it, the grip is build_fit's); within 25 m of this machine's player he turns to him (1.6 rad/s, eased)
    and looks at him; back to his post's way when the player has gone.
  - **For the other session's firing AI**: `npc::role_of(const npc::View&)` (npc.h) -> `NpcRoleOf{ NpcRole role; bool armed; }`,
    `enum class NpcRole : uint8_t { None, Guard, Patrol }`: Guard = a soldier (Dress::Soldier) not running - at his post
    (`v.style == kStyleGuard`) or on his way to it -, armed; Patrol = a soldier running (the road's runners), armed unless
    he flees. Derived from what every machine already has of a view (kind, pose, the look's dress, the crowd's mood):
    NO protocol change. Query: `for (const npc::View& v : npc_views_) if (npc::role_of(v).armed) ...` (engine) or
    `World::views()` (server). Tests `[npc][guard]`.
- **EVERYBODY A METAHUMAN** (`player_body.cpp people_look`, the MetaHuman block). With `people_mh` above 0 every person is
  one of the cast when the cast has somebody for them (mode 1 picked half of the civilians, office people and technicians
  until now; 1 and 2 are the same now). The jobs that were left out wear UNIFORMS of the cast:
  - `engine/mh_people.h`: an OUTFIT can be for a job - `.outfits` line `outfit <name> <weight> for medic|worker|police`
    (place bits `kMedic`, `kWorker`, `kPolice`, never an identity's place) - and is then worn only by who has that job,
    never by the weights (`pick_outfit` skips it); `pick_uniform(rigs, ok, job, female, h)` picks an identity with such an
    outfit, of the sex asked, else of the other. Nobody for a job: the paramedic and the worker stay the MakeHuman ones.
  - Who is a police officer: the police cars' officers (`npc.cpp`) are Dress::Garrison with bits 7 and 3 of the look both
    set (`npc::kLookPolice`, `npc::is_police`; `dressed()` never gives another garrison person both). The look byte goes
    over the wire as before: no protocol change (an older build draws the officer as before).
  - The uniforms (cooked as further outfits of the cast, `tools/character/garments/wardrobe.json` `medic` / `worker` /
    `police`; no new UE export): **paramedic** - the wearer's own top and trousers re-tinted high-vis yellow-green / dark
    green (`PALETTES` `hivis_medic`, `medic_trousers`) with the reflective bands (jurgen, vivian, etta); **worker** - top
    high-vis orange, trousers dark navy, the bands, and a HARD HAT (game.json `"hardhat": true`: the kit's helmet shape,
    every vertex on the kit tile's plain steel patch, drawn as part 12 - the third colour, white or yellow) (orlando,
    victor); **police** - the made fitted shirt (plain, `police_shirt` light blue) over the wearer's own trousers in navy
    (walter, orlando, grace). No cap: there is no cap garment yet.
  - THE BANDS on a MetaHuman (`shaders/people.glsl people_mh_surface`, which now takes the model position): look row 3's a
    -1 (paramedic) / -2 (worker) lays the MakeHuman uniforms' tape on parts 2 (top: 1.20 and 1.03 m) and 3 (bottom: 0.33,
    0.22 m) - every MetaHuman file is on the canonical scale, so the heights hold for every body.
  - Pilots and crews were already MetaHumans (Garrison: the off-duty faces; Technician: tech) - now all of them, not half.
- **SCENES: what the beach's guests wear by day and at night** (`engine/mh_people.h` `Scene`, `.outfits` `at day|bar`). An
  outfit `at` a scene is worn only there; the beach's day guests are `kAtDay`, the bar's evening guests and the DJ
  `kAtBar` - bit 3 of a guest's look byte (`npc.cpp` THE BEACH sets it for Evening / Dj, clears it for Day; the staff's bits
  are as before). Anywhere else (scene 0) no outfit with an `at` is worn.
- **THE NEW WOMEN** (UE: `mh_project/cast.json`, `scripts/army_batch.sh mila sofia elin nina kaia`; raw `mh_raw/c_<who>`):
  five women in their twenties, places `beach`, each a mix of two presets' faces with skin of her own and a light natural
  make-up - mila (Celeste + Jelena, long straight blonde hair), sofia (Vivian + Lani, long wavy dark hair), elin (Jelena +
  Aera, auburn bun), nina (Grace + Celeste, light brown pony tail), kaia (Zuri + Asha, braids); heights 163 - 175 cm,
  slim to average builds. First outfit (UE kit): a tank top or a crop top, shorts, flip-flops / sneakers. Further outfits
  (made garments): `bikini` (at day, weight 2: a bandeau top - new pattern `patterns/bikini_top.json`, one pinned stretch
  band round the bust with a gathered knot; `sew.py` now accepts a garment that is pinned whole - over her own shorts),
  `sundress` (at bar: the round-1 sundress over her shorts, the skirt sways). lena and tessa have the bikini too.
- **THE WARDROBE'S SECOND PAGE** (the atlas was 65.7 of 67.1 M texels). A file's wardrobe v is in units of the atlas'
  WIDTH (8192 texels = 1), so the atlas grows DOWNWARD past its square (`make_mh_people.py` `WAT_H` = 12288, in steps of
  1024 as tiles need them) and `people.glsl` scales v (and the micro tile's rect) by width / height. THE SHADER CONTRACT:
  wardrobe uv = (x / 8192 + 4 x region, y / 8192), y counted from the atlas' top, may exceed 1; a square atlas is as
  before. No file of the cast is cooked again when the atlas grows; no new texture slot.
- **Hooks**: `VIBE_MH_JOB=1` - every civilian, office person, technician and garrison person in a uniform, by turns (pictures).
- **Cooks**: `wardrobe.py cook <who>@<outfit>` cooks one outfit of a wearer (`<who>` alone: all of his). New cook keys:
  game.json `"for"`, `"at"`, `"hardhat"`; palettes `hivis_medic`, `medic_trousers`, `hivis_orange`, `work_trousers`,
  `hardhat`, `police_shirt`, `police_trousers`. `kMaxIds` 40 -> 48.
- **Seen in the game** (two runs, `build/trshot/cast2_r1*.png` by day, `cast2_r2*.png` at 19:15, `VIBE_MH_JOB=1`): the
  launch site's and the power station's guards in uniform with the rifle across the body, turned to the eye; the quarry's
  workers in orange with the bands and white / yellow hard hats; the drill squad in the three uniforms (`VIBE_MH_JOB`).
  NOT seen in the game: a bikini and the sundress (the beach's day guests were far from the eye; the bar's evening guests
  had not come yet at 19:15) - judged from the cook's sheets (`cast2_sheet_*.png`); the tank top's hem over the shorts
  (game.json `"under": {"shorts": ["tanktop"]}` for mila, elin, kaia, recooked after the runs); nina's eye height (made at
  1.47 m, drawn at 1.52: game.json `eye_m`; the adult ruler of d4af3b9c clamps it as well).
- **Cost** (RTX 4080, 1280 x 720, `gpu-passes` sum): the launch gate with its guards 7.05 ms, the airbase gate 7.16, the
  quarry 5.96, the beach 6.48 - no measurable change from guards holding a rifle (the runners' path, one prop each). GPU
  memory: the skin atlas 8192 x 8192 -> 8192 x 9216 and the wardrobe 8192 x 8192 -> 8192 x 9216 (normal 4096 x 4608): about
  +36 MB of BC7 with mips; meshes +51 MB on disk for 5 identities x (3 levels of body / head / hair + 2 outfits) and 12
  uniform / bikini outfits (a worker's outfit carries the 21.7 k triangle helmet at level 0 - 49 k triangles, as a
  soldier's); face shapes +5 heads. Atlas fill: 72.5 of 100.7 M texels (the second page 1 024 rows used).
- **Open**: no police cap and no pilot's shirt (pilots stay the off-duty faces); the hard hat is the soldier's helmet shape;
  women workers fall back to the men (no woman has a worker outfit: long hair under a hat is not cut in an outfit cook); the
  sundress over the shorts crumpled in the drape (kit garments under a simulated skirt - sew.py); bikini briefs are the
  wearer's own shorts; the guards' turn to the player is this machine's own (each machine shows its own player).

## The security centre: posts, who goes, the radio (2027-01-01)

The owner: "cops and military personnel should also be stationed at various places. When in need for dispatch. Closest should go or multiple.
Part of some central system", "we should have central security center. Later we can pick up device to listen to communication". One object,
`npc::SecurityCentre` (`src/npc/security.h`; the game's: `CustodySys::centre()`, in `people/security_world.cpp`; the server has its own),
knows every police and military unit, decides who goes where, and says all of it on the radio.

- **Posts** (`npc/posts.h`, behaviour `npc/npc_posts.cpp`, tests `[posts]`). A post is a place where a car stands by with a crew of two on foot
  beside it. The city's are in `levels/city/world/home.posts` (one line each: `post <id> patrol|mp|armour <x> <z> <name>`); a hosted place has
  `post` lines in its `.nav` (written by `tools/planet/make_highmill.py nav` and `make_neo.py <quarter> nav`). The car's own place is looked for
  at the start, one post a half second: on the verge of the road nearest to it, level, free, with a free way out ahead,
  clear of bus stops and footways, and of every junction: 48 m, by a highway 115 m (it has turning lanes that long before one), 22 m when there is nothing better. The log
  says where each stands (`[post] the harbour: unit 707 ...`) or why there is none. The two watch the road over the car, turn to each other now and then, a policeman
  looks at his phone. Called, they run
  to their car and it leaves with its siren on (within 60 m they go on foot); afterwards it drives back to its post. Who is shot is
  replaced when nobody is there to see it.
- **A server without a game has the roads too** (2027-01-01; `service_sites::police_lines`, given by `tools/server/server_main.cpp` and by the game): without them every post's car stood on the course's own
  shoulder, 0.6 m beside the lane; who pulled over for a siren stood behind it, and the coast road with him. Thirteen simulated days (`tools/dev/traffic_months.sh 13 1 near`): cars that stood over 40 s 629 before, 29 now (38 without any post); wrecks 2 and 0.
- **Numbers.** `kMaxAgents` is 768, of which the first `kTownSlots` (704) are the town's: the residents keep their numbers, so saved games do too.
  A post takes three (the car, its driver, the mate), at the end.
- **Who goes.** The nearest BY THE ROADS, not in a straight line (`World::police_metres`: one search over the road graph from the incident,
  a few hundred nodes a step, `RoadGraph::Reach`). A post's car counts as 90 m further off (its crew has to get in). Something very bad (severity
  `kTwoFrom` 0.85 and up) gets the two nearest. A unit on its way to something lesser can be turned to it; the lesser call goes to the next.
- **The hunt** (`people/wanted_world.cpp`) takes its units from the same list: from four stars the soldiers of the nearest posts when they can be there
  over the road within `kArmyNear` (3.2 km), else a reserve is made ready as before.
- **The radio** (`npc/radio.h`, tests `[radio]`). Two nets, the police and the army. Everything that is ordered or reported is a `Message`: when, which net, who,
  where, and the words ("Car 4, go to shots fired, near the harbour."). `radio::Log` keeps the last 64; a listener holds a mark and reads on from
  there (`read(mark, f)`), so a device the player picks up needs nothing else. In the log: `[radio] police: ...`, `[radio] army: ...`.
- **Neo City and its airport** have posts of their own (five police, two military); crimes count there and their police come. Their cars drive the quarter's
  street loop.
- Hooks: `VIBE_LOG_SECURITY=1`, `VIBE_NO_POSTS=1` (what they cost, by difference), `VIBE_TEST_INCIDENT=<frame>,<kind>,<x>,<z>,<severity>`.

## Military response

The dispatch budget in `game/wanted.h` is one road vehicle per star. Four stars reserve one slot for a military police SUV. Five and six stars also reserve two slots for armoured carriers. Each military vehicle has one soldier who can dismount and join the ground search. The dispatcher fills missing slots with ordinary police while it waits for an available crew.

`World::equip_police` uses an idle car and its own officer outside player view. For long journeys it checks for a free approach lane near the report. An officer who gets recalled can turn back before reaching the original destination. Once the driver is back inside and out of sight the vehicle can return to patrol duty. The chassis and paint in `npc/response.h` identify each model on the existing wire format. Run Blender with `-b -P tools/police/response_fleet.py` to rebuild both equipment meshes.

At six stars a pair of fighters sweeps the last reported position. The host checks a short observation window and a clear line of sight. A sighting updates the report for the patrols. The pair leaves after crossing the search area or when recalled. Further passes are at least 38 seconds apart and approach from different bearings. The flight uses the patrol formation and terrain avoidance in `vehicles/spacejets.cpp`.

For in-game checks, `VIBE_TEST_GO_POLICE=90,22,4,6` and `VIBE_TEST_WANTED=405,5` exercise the two ground deployments. `VIBE_NPC_CAM=mp` and `VIBE_NPC_CAM=armour` follow the vehicles. `VIBE_TEST_WANTED=90,6` and `VIBE_LOG_WANTED=1` also exercise the fighter response.

## Wanted: stars, the police hunt, armed people who fire (2026-12-10, agent "wanted")
The owner: "shooting someone gives 3 stars; police hunt you; armed military personnel shoot you."
- **THE STARS** (`game/wanted.h`, tests `[wanted]`) range from zero to six per player. A crime raises the level to its floor at once - shots
  fired with somebody within 45 m to hear them: 1; a shot AT the armed - its line within 4 m of an armed person or 5 m of a
  police car, or fired where an armed person (in his view, clear line) or a police car (60 m, clear line) sees it -: 2 at
  once, so officers fire back (2026-12-10, `State::shot`, `Crime::ShotAtArmed`; the owner: "they are not shooting when I shoot"); somebody struck by the player's car
  and left alive: 2; somebody shot or run down dead: 3; a police officer or a soldier killed: 4; a kill from three stars on:
  one more. The level decays ONLY UNSEEN - no police car within 60 m with a clear line, no armed person who sees the player
  (`npc/armed.h in_view` + a static ray): after 4 s the HUD's stars flash (searching), every 75 s unseen one goes. Death
  (every way of dying: shot by a player or an NPC, run over, a shark, the menu's restart) or an ARREST (an officer within
  2.8 m of a player on foot who keeps under 1 m/s for 3 s: "BUSTED", $150 a star) clears it.
- **NOBODY SAW IT, NO STARS** (2026-12-23, the owner: "when shooting someone and nobody else sees it then i should not get star"): a shot, somebody
  hurt or somebody killed needs a bystander - on foot, on a seat or driving, within 60 m, a clear line, in front of him or within 15 m
  (`traffic_law.h bystander_sees`, `wanted_seen`). The victim is none, and hearing alone is not enough. An armed victim with nobody else about calls it in
  himself if he still stands 1.5 s later (`kReportS`). A person counts once, not once a bullet (`WantedState::counted`): a burst or a shotgun's pellets gave a star each.
- **WHERE**: `vk_engine/people/wanted_world.cpp` (its state is that file's). Crimes come in by `wanted_crime(who, crime, at)`
  (`npc_hits.cpp npc_bolt_hits` - this machine's shot; `npc_event` - a client's NpcHit; `car_hits.cpp` - the driven car) and
  `wanted_shot(who, origin, dir)` (`combat.cpp fire_projectile` for this machine's player, `multiplayer.cpp` for a client's
  Fire event). `wanted_died(who)` from every death. `wanted_tick` runs in `tick_fx` after the security centre. HUD: five
  stars under the cash (`ui_gamehud.cpp`, shown only with a level).
- **THE HUNT**: one police car a star - the nearest of `npc::World::police_units`, taken away from the security centre while
  they hunt (`security_world.cpp` asks `wanted_owns_unit`: such a unit is not able for the centre, and no order of the
  centre's reaches it). Each is sent with `police_send` (by the road graph, the siren on; the traffic makes way - the
  shared space's kVsSiren) and sent again when the player is 30 m further; at its stopping place `World::police_chase`
  (new) makes its officer run after the player (`npc_traffic.cpp step_officer`, state 3 with `Agent::chase`: 3.4 m/s over walkable
  ground, round nothing solid, to 2 m of him below two stars - to arrest him - or 7 m from two on, then he stands facing
  him). A unit HELD UP on its way - within 300 m of him, slower than 3 m/s for 8 s (a queue the siren cannot clear) -
  stops there (`World::police_stop`, new) and its officer runs the rest. More than 90 m from his car (the player drove
  off) the unit is released and sent again. From three stars when the traffic has fewer police cars than wanted, or at any level when the nearest is more than
  1.2 km off, ONE MORE every 10 s (at most 3 a hunt) - `World::add_police(near, back)` (new): a spot on the course 450 m
  off, only where its lane is free in the shared space and out of every player's sight (no ghosting, no popping in). A
  new car with an officer while the world has room; in a FULL world (the usual case: `kMaxAgents`) the farthest police
  car that cruises unseen - idle, or on its way along the course - is moved there instead and sent again.
  The officers of `add_police` wear the police look (`npc::kLookPolice`).
- **WHO IS ARMED** (`npc/armed.h armed_now(View)`): `npc::role_of(v).armed` (cast2's ARMED GUARDS: guards at their posts and
  the runners) or a police officer (`npc::is_police`) on foot with nothing in his hands or a gun in them (`Item::Rifle`,
  `Item::Pistol`: `armed::gun_in_hands`; a cup or a phone in them: not armed). No flag, nothing on the wire - every
  machine derives it from the view. A new armed kind of person: make `role_of` say so (npc.h).
- **THEIR FIRE** (`npc/armed.h`, tests `[armed]`, decided by the host alone): a soldier fires at a player with 1 star or more,
  an officer from 2 (below that he comes to arrest). He must see him: within range (soldier 110 m, officer 55 m), in his
  120-degree field of view (all round for 6 s after he last saw him), a clear static ray (checked four times a second); a shot makes every armed person within 80 m look all round.
  `Gun::tick`: a reaction time (0.75 / 1.0 s), then bursts (3-5 shots 0.13 s apart / 2-3 shots 0.3 s apart) with rests of
  1.2 - 2.6 s. `hit_chance`: 36 % (soldier) / 42 % (officer) near, falling to 8 / 10 % at the range, / (1 + 0.12 x the
  target's speed), x 0.55 in a car, half until he has settled 1.2 / 1.6 s. A hit takes 10 / 9 health; a miss's line passes
  0.7 - 1.6 m beside or over the target (`shot_dir`). A soldier who fires is held standing and turned to the player
  (`npc::World::hold`, let go 4 s after he last saw him); an officer is turned by his chase. The shot itself is drawn as a
  REPLAYED shot (`fire_projectile` with `mp_->remote_shot`: the tracer from the body's gun - `shot_weapon_offset_` = the
  avatar's fire offset -, it hits nothing; no security incident: `wanted_npc_firing`), the rifle's sound, the body's muzzle
  flash and recoil (`draw_npc_bodies` now draws every NPC body's weapon as the rifle with its own flash timers - before, a
  runner held whatever the local player held). The body aims (`npc_world.cpp`: `wanted_npc_aim` - yaw and pitch to the
  target, `in.aiming`, no carry) while he fires and 2.5 s after.
- **NETWORK** (protocol 50): the host decides the stars and the fire. `Event::NpcFire` (20: to = the view, a = the muzzle,
  b = the way, v = hit) - every client draws the shot and aims the body; `Event::Wanted` (21: to = the player, v = stars,
  b[0] = searching, b[1] = an arrest's fine) when a client's level changes and every 3 s while he has one. A hit on a client
  is an `Event::Hit` to him with from = himself (as a shark's bite): his machine hurts him and, dead, sends Death - the
  host clears his stars from that. A client's crimes reach the host as before (NpcHit, Fire). The headless server
  (`tools/server`) has no wanted system: its NPCs never fire.
- **THE FIGHT** (2026-12-10, `npc/combat_ai.h`, tests `[fight]`; the owner: "run after you, and take cover with proper AI"):
  each armed person's `Brain` - IDLE, TAKE COVER, FIRE (down / up by turns from cover; suppressed by the player's shots
  passing within 3 m: down longer, aim x (1 - 0.6 suppress)), REPOSITION (flanked, or 9-13 s in one cover; 35 % a flank),
  CHASE (to where he last saw or heard him), SEARCH (20 s round there, then he gives up). Paths and cover through
  `npc/nav_query.h NavQuery` (request_path / path_ready - async-shaped -, raycast_walkable, line_clear, cover_candidates);
  today `vk_engine/people/nav_simple.h` (straight lines with one detour, collider rays, standing cars) until a navmesh
  takes its place behind the same interface. `npc::World::fight` (new) moves him (crouched = `Mood::Hide`); let go he walks
  back to where it took him from (an officer: his car's call has him). NPC bullets draw a warm tracer (`Projectile::rifle`;
  the player's MR-7 too - before, every streak was the laser's magenta) and a muzzle flash (`wanted_flashes`, fx.cpp).
- **A BUSY OFFICER** (2026-12-10, `npc/armed.h busy_officer`, `Wake`, tests `[armed]`; the owner: busy officers "are drawn
  holding the rifle but aren't allowed to fire"): an officer at a scene - looking round, kneeling, on the phone, pointing
  (`npc/officer_scene.h officer_beat`: `Mood::Gather`, the phone in his hand) - keeps his task until he is CALLED: a player
  with the stars officers fire from within twice his range, or a player's shot fired within 30 m of him or passing within
  4 m (`wanted_shot`; such a shot is a shot at the police: two stars). He drops the task after 0.6 - 1.3 s, looks round
  (alert) and knows where the player is (on the radio: `Sense::heard`); the fight has him from then on, his phone put away
  (`npc::World::fight`). Let go, his car's call gives him his task back. Not called: the task goes on, nothing changes.
- **SIGHT THROUGH SEE-THROUGH THINGS** (2026-12-10, `npc/armed.h line_seen` / `sees_any` / `Sight`,
  `VulkanEngine::sight_clear`; tests `[armed]`). Seen at the power station: a gate guard aimed for 20 s and fired nothing,
  "seen / unseen" by turns - the double fence's colliders are solid boxes (a box a run, 4.3 m high), and one ray from his
  eye to the player's eye went through them or not as either moved. Now (1) a sidecar's `box .. see` line is a
  SEE-THROUGH collider (package_stream.cpp `cols_see`, `pkg_see_through`): solid for walkers, cars and bullets as before,
  not for sight - `sight_clear` walks the static ray on past each one (the station's 42 fence runs: `tools/power/
  power_lib.py collide(.., see=True)` from `make_station.py fence_run`); glass sheets were already out of the physics'
  group; (2) he looks at the player's head AND chest, one clear line is enough; (3) a clear look is remembered 0.5 s
  (looks are 4 a second: one failed look between two good ones no longer breaks his aim). The police cars' eyes and "an
  armed person sees the shot fired" use the same sight. Kept simple: the player's bullets still stop at a fence (Jolt
  bodies; the guard's shots are hit-by-chance replays and pass it). Other places' fences: add ` see` to their sidecar's
  box lines. (4) **A cover he can fight from** (`combat_ai.h pick_cover_seen`): the game run at the gate after (1)-(3)
  had both guards see the player through the fence and still fire nothing for 40 s - each cover they took hid the player
  from them too (a wall: "up" does not see past it), so they lost him there, chased, saw him, took cover again. Now of
  the best-scored 8 candidates the first from which his standing eye has a line of sight to the player is taken; none:
  he fights where he stands.
- **TOGETHER** (2026-12-25, `npc/squad.h`, tests `[squad]`; the owner: "run from one place to another to hide, behind cars or
  trees ... take cover and cooperate"). A board of who fights whom, read a frame later. *Fire and move*: nobody leaves his cover
  while no other fires, at most half of them run at once, and who is down in cover comes up when another runs (not when pinned);
  6 s past his time he goes anyway. *Parts*: from three on one goes round to one side, from four another to the other; the rest
  come closer from cover to cover. *Word passes* within 70 m: who does not see the player knows where he is, and goes round
  instead of straight at him. *On the run* everybody with a gun fires (0.6 x the hit chance) while the player is ahead or aside;
  with him behind, or unseen, he sprints (4.8 m/s). *Trees*: `VulkanEngine::cover_spots` adds twelve places round every trunk
  near him to the navmesh's (the 24 rays of the simple query pass between trunks); behind one he goes round it as the player
  does (`CoverPoint::round`). A cover somebody holds is nobody else's (`WantedState::held`).
- **Bystanders hide too**: two in three who run from a gun further than 8 m off get behind the nearest car or tree with a clear
  way that hides them (`npc/escape_plan.h hiding_spot`) and stay there while it is still between them and the next shot.
- **What a bullet hits is heard** (2026-12-25, `engine/impact_audio.h`): 16 kinds x 5 takes in `assets/sounds/impact_reports`
  (index = kind x 5 + take), made by `tools/sound/bullet_hits.py` from generated takes, each cut at its own start. New: flesh, skull,
  plate carrier (uniformed, the trunk), a car's sheet metal, a tyre, a ricochet (computed: a tumbling bullet's buzz, falling).
- **Hooks**: `VIBE_LOG_WANTED=1`, `VIBE_TEST_WANTED=<frame>,<stars>`, `VIBE_TEST_WANTED_GO=<frame>,<x>,<z>,<yaw>`,
  `VIBE_WANTED_SHOTS=<frame>,...` (+ `VIBE_WANTED_LOOK=1`), `VIBE_WANTED_GOD=1`, `VIBE_NO_WANTED=1` (docs/HOOKS.md).
- **Open**: a police car does not leave the road to follow a player into the open - its officer runs the rest; no navmesh yet (nav_simple.h: a straight line and one detour); the arrest has no animation (the stars go, the fine is paid); added police cars stay in the
  traffic after the hunt.

## Officers who look like officers; the NPCs' weapon hold (2026-12-10, agent "cops")
The owner: "Some police men are dressed as civilians and carrying guns, but are not shooting when I shoot. Also their gun
posture is really bad." Then: "Make all guards carry guns: the machine gun, not the laser."
- **WHY OFFICERS LOOKED LIKE CIVILIANS** (two causes): (1) the police UNIFORM was a plain light-blue fitted shirt over dark
  trousers (cast2's `police` outfit) - the same garment and nearly the same blue as Walter's everyday rolled shirt, no
  marks: an officer on foot with a rifle read as a civilian with a gun. (2) A police car's DRIVER (the person drawn at the
  wheel for the car's view, not the hidden officer agent) was made from the car's own look byte with Dress::Garrison: the
  police bits were almost never both set, so he was the garrison off duty in his civilian clothes.
  Fixes: `npc.h driver_look(car_look, car_style)` - a police car's driver has the police look (`npc_world.cpp`, the
  person's number); the police shirt is NAVY (`wardrobe.json` / `make_mh_people.py` palette `police_shirt`, the three
  `mh_<who>.outfits` tint lines - no recook needed: the tint is the game's); and the uniform carries POLICE MARKS drawn by
  the shader: look row 3's a = -3 (`player_body.cpp` UNIFORMS) -> `people.glsl people_mh_surface` lays a band of reflective
  yellow / blue squares, two rows of 4.2 cm, round the chest (1.17 - 1.26 m on the canonical scale, the sleeves where they
  pass it) and a black duty belt at 0.98 - 1.03 m on whichever garment is there. Every police officer (is_police) is one of
  the cast in that uniform when the cast has walter / orlando / grace (pick_uniform); without a police uniform in the cast an officer is one of the soldiers in uniform (never the garrison off-duty pick he had first - civilian clothes with a rifle), the MakeHuman fatigues without those; armed people are soldiers (army
  identities) or police - `npc::armed::armed_now` names no other kind. Tests `[npc][police]`.
- **THE WEAPON HOLD** (`npc_world.cpp` "THE WEAPON HOLD", `tps.cpp held_weapon_def`). Causes of the bad posture: the NPCs'
  animators had `anim::default_rifle()` - the support hand fitted to the LR-9's fore-end (`gun_fore_[0]`) while the MR-7 is
  drawn, the muzzle and sight of neither, none of the outside style (`tps_weapon_style`: the low ready's place, 30 degrees
  down); every armed person carried the rifle ACROSS the body (carry 1), standing guards too; an aiming one had no shouldered
  pose (`in.sight_aim` was the players' only): the gun hung at the eye's frame. Now `held_weapon_def(w, rifle, third_person)`
  is the ONE place a WeaponDef gets the drawn gun's measures + the outside style - the player's body, every other player's copy
  (`multiplayer.cpp`: they now get the fore-end too) and the NPCs. An armed NPC: standing or walking - the LOW READY (butt at
  the lower ribs, muzzle about 30 degrees down, both hands on); running - carried across the body as before; aiming (firing or
  just fired, `wanted_npc_aim`) - SHOULDERED (`sight_aim`, the aim point = the target: the line of sight and the bore through
  it). The hands are fitted, kept and closed round the gun on the body's own skeleton by the player's chain (animator `arms`,
  `build_fit` hold / clav_reach, `wrap_fingers`). His shots kick the gun (the animator's `shot_seq` from the body's recoil
  timer). No pistol: there is no pistol model - officers hold the MR-7 too.
- **GUN ITEMS** (npc.h `Item::Rifle` / `Item::Pistol`, 2026-12-10): a person with one in his hands is drawn armed, holding the MR-7 - also for the pistol: there is no handgun model yet (a two-hand pistol grip waits for one).
- **THE GUN** NPCs draw is the MR-7 (`assets/rifle.glb`, weapon 2: `draw_npc_bodies`, all distances - it is one model), the
  LR-9 (`assets/gun.glb`) only when rifle.glb is missing. Before the wanted round (79a2c84f) a runner held whatever the local
  player held - the laser rifle when the player had it out.
- **`VulkanEngine::npc_muzzle(agent_index, pos, dir)`** (vk_engine.h, public; `npc_world.cpp`): the drawn gun's muzzle tip
  (world) and the bore's direction for a view index, from the last pose (view frame x the animator's weapon offset, recoil
  included; `engine/held_muzzle.h held::muzzle_world`, tests `[muzzle]`); false when that person is not drawn, unarmed or
  dead. `wanted_world.cpp` takes the flash's place from it at both shots (its `muzzle_of` - the fire offset or the eye - is the fallback).
- **Hooks**: `VIBE_TEST_NPC_HOLD=<frame>,<frame>..` (the hold as before until the first frame, the new one until the next, ...:
  before / after in one run), `VIBE_NPC_CAM_AT=<frame>:<spec>;..` (VIBE_NPC_CAM specs by frame), VIBE_NPC_CAM selectors
  `guard`, `officer`, `armed`.
- **Seen in the game** (two runs, `build/trshot/cops_r1_w*.png`, `cops_r2_w*.png`; before / after by `VIBE_TEST_NPC_HOLD` in the
  same run): the power station's gate guard at the low ready from the side (`cops_r2_w0` before: across the body, the support
  hand open beside it; `cops_r2_w1` after: forward and down, both hands on it) and from the front (`w3` / `w2`), a guard aiming
  shouldered (`cops_r1_w2`); a hunting officer in the navy uniform with the chest band and belt, aiming (`cops_r2_w8` after,
  `w7` before: the gun at the chest). NOT seen: the police car's driver close up (dark at 6 m through the window), an officer at
  the low ready (the one seen walked out of his car without the gun drawn, `w6`), the pistol (no model), recoil on a shot,
  the hold at night or at LOD 2. Cost: none measured - the same chain every armed body already ran.

## The weapon holds, round 2: the gun comes to the arms, straight wrists, a lowered weapon (2026-12-10, agent "guns2")
The owner's picture tour (build c9c291b3): every guard's rifle hung in front of the body, the left hand open beside it; the
hero's hold from the front and the side; his own view ("the left hand lies flat and open under each weapon"); then, playing:
"The wrist for the machine gun is still wrong. Too much bent."
- **WHAT IS CHECKED IS THE POSE AS DRAWN** (`engine/hold_probe.h`, header only). The animator poses the canonical skeleton; the
  game puts that on a body's own joints and runs build_fit, the joint limits and the hold (`player_body.cpp body_push_pose`).
  `hold_probe::drawn(set, animator, build joints, own view)` is that chain without the engine and returns the palm centres
  against their grip points, both wrists' bends and the collarbones' drop; `weapon_as_game` gives an animator the two guns'
  measures as `tps.cpp held_weapon_def` does. KEEP BOTH IN STEP with `body_push_pose` / `held_weapon_def`. Used by the tests
  `[hold]` (vibe_anim_tests: the soldier and all 41 identities of the cast, both guns, own view / outside, ready / aimed -
  palms within 2 cm, collarbones within the floor, wrists within 15 degrees at the ready and 25 aimed) and by the bench:
  `vibe_animbench assets/character/soldier.qanim holds [who,who..]` (the table per body, and a stance table: trunk lean,
  knees, the free arms; `HOLDS_SET="name=value,.."` tries a hold number without a rebuild).
- **WHY THE GUARDS' HANDS WERE OFF THE RIFLE** (three causes, measured with the bench before anything was changed):
  1. *The gun was drawn somewhere else than the hands were fitted to* (`npc_world.cpp` "THE GUN WHERE THE DRAWN BODY'S HANDS
     ARE"). A person's body is drawn at his look's size about the feet (`people_look`: 0.87 - 1.05; a MetaHuman by his eye
     height) - the gun at the model's size 1; and the gun is drawn at `view_inv x weapon_offset` with the agent's own pitch
     (0 on patrol) while the animator made the offset for the upright posture's 8 degrees. Now the offset is made from the
     animator's weapon frame in MODEL space, put where the drawn body has it (the point between the grips scaled with the
     body, the gun at its own size and turn).
  2. *Nobody asked whether the drawn body's arms reach the grips* (`character_animator.cpp arms` "THE GUN COMES TO THE ARMS";
     `CharacterAnimationInput::body_rest`). The gun's place came from the right shoulder alone. Until the shoulder round the
     collarbone was swung down to the fore-end; since that is forbidden the support hand stopped short: 4 cm on the soldier,
     6 - 7.5 cm on the cast's bodies (their shoulder joints stand elsewhere). Now the animator is given the drawn body's
     joints at rest (`PeopleState::rest_of(build)`: the player, other players, the NPCs) and asks everything about reach of
     THAT body - `own_pos` (a joint as body_push_pose will place it), its arm lengths, its palm: seen from outside a rifle
     whose fore-end the support arm cannot hold is turned about its butt toward that shoulder (at most `gun_turn_max` 0.25
     rad: the muzzle comes up and across; a gun that does not hang at the ready is never turned) and moved toward it
     (`gun_move_max` 12 cm; an arm counts as reaching to `gun_arm_reach` 0.90 of its length), after what the hand's slide
     back along the fore-end (now 9 cm, 12 shouldered) and the shoulder's coming forward will do; a trigger hand folded onto
     its own shoulder pushes the gun out (`gun_near`). Only while the gun is down (at the ready, carried): aimed, its butt
     is in the shoulder and stays there - the slide only. The answer is eased (`gun_halflife` 0.10 s) and waits while a
     shot's kick lasts, so the kick is not undone and a walk's arm swing does not wag the gun.
  3. *The palm was placed by the soldier's palm length* - a MetaHuman's wrist-to-knuckle is a third longer: the fore-end lay
     at the heel of the hand, the fingers beyond it, open (the "flat open hand" of the own view, and 2 - 3 cm of the misses
     above). `wrist_at` uses the body's own palm.
- **STRAIGHT WRISTS, WITH AN ARM A PERSON HAS** (the owner: "The wrist for the machine gun is still wrong. Too much bent";
  then, on a test pose: "the far-away one is weirdly twisted, like an impossible rotation of the arm". Measured on the drawn
  bodies before: own view at the ready 24 - 30 / 19 - 48 degrees support / trigger, aimed 44 - 83 / 60 - 76; outside 20 - 53
  / 2 - 16 and 24 - 77 / 30 - 42). The two wishes pull against each other: grip5 put the elbow where the forearm lines up
  with the hand by the wrist's bend alone, and with the palm up under the fore-end and the elbow out at the side that is a
  forearm turned right over - more than a forearm turns; and the bones' own rolls were whatever the fits' smallest turns
  left. Rules, in the order they act:
  1. *Two angles say whether an arm is one a person has* (`anim/arm_swivel.h arm_twist`, from the joints' places and the
     palm's normal alone): the forearm's PRONATION from the neutral (thumb up with the elbow bent forward; palm up -90,
     palm down +90; a person -85 .. +80) and the UPPER ARM'S TWIST against where the chest carries it (+-75). Choices are
     pushed back from 10 degrees inside those (`kTwistEase`).
  2. *The elbow's place* (`arm_swivel.h arm_pole`; the animator on the drawn body's shoulder and lengths, and again on the
     DRAWN arm: `build_fit::inline_elbow`, the last step of `body_push_pose` after the limits and the hold): round the
     shoulder-wrist line, 48 places then refined, the least wrist bend with both angles in range and the elbow under its top.
     The trigger arm has the rule too (`WeaponDef::r_inline`). A build's arm used to be bent to the animator's wrist "on the
     same side" and came out 20 - 30 degrees worse than the soldier's.
  3. *The support hand's place on the fore-end* (`arms` `rifle_hand`): thirteen places round it (`l_roll_twist` 1.4 rad either
     way of `l_palm`'s: palm up, or in with the thumb up, as the arm allows) are tried with rule 2 and the best taken, eased
     over time; the hand's long axis is laid along the forearm between `l_along_min` 0.70 and `l_along_max` from the bore;
     the trigger hand turns on the pistol grip about its palm's normal (`r_follow` 0.35 rad at most).
  4. *The fingers still go round* (`wrap_across`, `wrap_fan`; `anim/finger_wrap.h close`): with the hand lying 40 degrees off
     the bore the fingers lay along the fore-end, straight. All four are turned at the knuckle toward across the gun (up to
     0.42 rad), and a finger goes ON curling after its first touch while nothing of it goes into the gun (a bone between two
     places on a round thing dips in by its sag: 5 mm allowed).
  5. *In the player's own view the shoulder joint goes where the forearm needs it* (`fp_shoulder_move`, `fp_pron_l / r`,
     `fp_elbow_under`): the view decides where the gun is - the trigger wrist 6 - 12 cm from its own shoulder joint at the
     ready, an arm folded double. Nobody sees his own shoulder joint: the forearm is laid along the hand (the support elbow
     kept under the picture), the upper arm in the plane that gives that forearm a pronation it has, and the joint moved
     there (30 cm at most). The upper arm's twist is not asked for there (nobody sees it).
  6. *The bones are turned about themselves as that arm has them* (`build_fit::settle_arm`, last of all): the upper arm so the
     elbow's hinge lies in the arm's plane, the forearm the hinge's plus half the hand's turn (the other half is the wrist's
     skin).
  Result on 42 bodies, both guns (test `[hold]`): palms within 0.9 cm of their grips; wrists at the ready at most 14 degrees
  outside and 18 in the own view (the trigger wrist 0 - 3 everywhere), aimed at most 24 outside and 19 in the own view;
  pronation -76 .. +12, upper arm twist at most 60. On the players' three bodies (the soldier, the man, the woman: player_mh
  0 / 1 / 2) the own view is 11 - 14 at the ready and 11 - 17 aimed; over 15 at the ready only one of the cast (kelvin, 17 -
  18), who is never seen from his own eyes. (Measured: `vibe_animbench assets/character/soldier.qanim holds`.)
  7. *Aimed in the own view* (agent "guns3", same day: the support wrist was 24 - 32 aimed; test `[hold]` now 25 aimed in both views, 19 at the ready in the own view): the picture is narrower aimed
     (0.72 of its height: world_render.cpp), so the support elbow may come that much higher (`fp_aim_view`), the support
     forearm turns further (`fp_pron_l_aimed` -55 against `fp_pron_l` -50 at the ready) and the shoulder joint may go
     further (`fp_shoulder_move_aimed` 0.40 m), all blended by the own view's aim weight (`ads`). Before that the three were
     blended by `sw`, the outside sight's weight, which is 0 in the own view: no effect (the bench showed it).
- **EMPTY HANDS: AN ARM THAT HANGS, HANGS BY THE SIDE** (the tour: the hero "stands in a stiff A-pose"; `body_push_pose`
  "AN ARM THAT HANGS"). Measured in the game (`VIBE_LOG_GRIP` `[grip] free arms`, the hero standing on level ground): the
  clip leaves his wrists 12.9 / 13.4 cm outside the hip joints, the fit's "arms round the trunk" took the left one to 17.0
  and the limb guard to 22.2 - both test a sleeve against a sweater, shapes measured on thick clothes, where cloth just
  lies on cloth. A free arm whose wrist hangs under the hips, the body standing, is brought back in: no further out than
  the clip plus 2 cm, or than the pelvis' slab plus a hand - whichever is further out. `VIBE_NO_ARM_HANG=1`: as before.
  The trunk's lean on level ground is 3 degrees (the tour's side views stood on a slope): left as it is.
- **A LOWERED WEAPON** (`VulkanEngine::set_weapon_lowered(bool)`, vk_engine.h; `CharacterAnimationInput::stow`,
  `arms` "STOWED"): the rifle hangs at the right side in the trigger hand - the arm nearly straight down from the body's own
  shoulder, the muzzle to the ground, the support arm given back to the clip; in the own view it goes down out of the
  picture; eased by a spring (there in about 0.3 s). By itself whenever `talk_active()`. Not replicated (no protocol change):
  other players see the gun as before. The tablet is not lowered.
- **THE TABLET** (gun 1): its hand's fingers lie flat under it (they were curled 14 - 17 degrees: fingertips through the
  screen in the own view, "loose fingertip blobs with no hand attached") and a finger's thickness lower; and its THUMB (guns3)
  turned about the hand's long axis under the slab (`WeaponDef::tablet_thumb` 1.1 rad): it stood 2.3 cm up through the
  screen; and the hand turned 0.45 rad thumb-down about its long axis (`tablet_roll`): palm straight up its forearm was
  supinated to -104 degrees, past what a forearm turns (-85); now -80. Test `[tablet]`: every joint and tip of that hand
  under the screen as `props.cpp draw_viewmodel` draws it (the highest, the index tip, 0.7 cm under the screen) and the
  forearm's pronation in range.
- **THE OWN FOREARMS AT THEIR OWN THICKNESS** (guns3; the owner, playing: "the underarm is very thin and not really having a
  strong grip on the weapon"). grip4's sleeve trim (`VIBE_FP_CUFF`, player_body.cpp "THE SLEEVE IN THE PLAYER'S OWN VIEW")
  thinned each forearm in the own view to 2.8 cm near the wrist; with the own-eyes body (cuffs 2.5 cm short of the wrists,
  0c21e9f2) it was a stick. Off by default now (`VIBE_FP_CUFF=0.028`: as before). The support thumb lies up over the
  fore-end's near shoulder (`l_thumb` 0.10, 0.35, -1; was 0.08, 0.10: laid alongside) - a clamp.
- **Hooks**: `VIBE_TEST_STAGES` stages take a last `!` (the weapon lowered for that stage) and / or `^` (aimed, as the right
  mouse; guns3); `VIBE_LOG_LYING=1` also logs who sits on a stool or a chair (styles 1 - 3: the clip, and the knees and
  ankles after each step of the drawn pose, in the seat's frame); `VIBE_LOG_GRIP=1` adds `[grip] arm twist` (each arm's pronation, upper-arm twist and the hand's turn on the forearm bone,
  drawn) and `[grip] free arms` for the player with empty hands (the trunk's lean and where each step of body_push_pose
  leaves the elbows and wrists). The grip log's "drawn" numbers were checked against the probe: they are the player's own
  joints of that frame (`body_Pb_` right after his `pose_finish`), not stale; what made them differ from the unit test
  was the body (the test posed the soldier, the game draws a build).
- **THE HERO SEEN FROM OUTSIDE IN A TALK** (`engine/fp_body.h`, tests `[fpbody]`; reported: "no hero body in third person at
  the bar counter in one run" - not reproduced). The body made for his own eyes (commit 0c21e9f2: sleeves ending short of
  the wrists) is chosen by one pure rule, `fpbody::use_own_eyes_body`: only when the camera is his eyes AND nothing draws
  him as an avatar (`mp_->draw`: third person, a talk's film camera, other players) - that was already so. What can leave
  him out of a talk's picture is `tps_draw_body`: it drew nothing while the camera was under 45 cm from his eye (meant for
  a wall pulling the third-person camera into his head) or while the HUD's viewmodel setting was off. In a talk the
  distance is now 22 cm (`fpbody::body_hidden_by_camera`) and the viewmodel setting is not asked.
- **SEATS** (the tour: a diner bar guest "stands hunched with hands on the counter and no stool", a beach bar guest's "legs
  hang straight", a food-court sitter's "legs merge with the chair"). Two causes, found with `VIBE_LOG_LYING=1` (now also for
  stools and chairs) and the clips' own joints (`vibe_animbench .. poses`):
  1. *A stool is higher than the bar clips' own* (`character_animator.cpp action`, `CharacterAnimationInput::action_feet_up`).
     `bar_sit` / `bar_idle` / `bar_talk` were made on a stool 0.52 m high (hips 0.62 over the clip's floor, feet on it);
     the game's stools are 0.75 - 0.78 and the hips are put 0.10 over the seat - 0.23 m higher. The warp lifts the hips
     only; a foot the clip has low is held where it was, on the floor: the legs ran straight down to it (the knees 0.28 m
     under the seat, the thighs 35 degrees down - standing, "no stool", feet on the deck). Now a stool's guest
     (npc_world.cpp, style 1) has `action_feet_up`: the feet go up with the hips, onto the stool's ring (ankles about 0.3 m
     up), the thighs as the clip has them. Test `[seat]`. Chairs and tables keep their feet on the floor (their clips'
     hips are within a few cm of the seat). guns2 had also stopped the stool's seat disc from pushing the thighs (the
     limb guard) and lowered the chair seats' boxes 6 cm under the thighs: kept.
  2. *The food court's chairs stood the wrong way round* (`tools/mall/mall_inside.py chair_at`): the chair template already
     faces +x and was turned half round more - every chair's back toward its table, the sitter (who faces the table)
     with his legs through the back. Regenerated: `levels/city/places/mall/mall_in.mesh` + `mall_in.2.mesh` (blender -b
     --python tools/mall/make_mall.py with VIBE_ROADBAKE set; nav, colliders and shelves unchanged).
- **Pictures** (guns3): `build/trshot/guns3_r2_*.png` (the hero from outside with both guns, empty hands, lowered; the own view of
  three bodies at the ready and aimed; the tablet; seats; guards, an officer, an armed guard aiming) and
  `guns3_fpclose_gun0/2_before/after.png` (the own support arm with the forearm trim and without). Drawn angles in that run
  (VIBE_LOG_GRIP, the hero): outside at the ready support 10 - 13, trigger 0; aimed 19 / 0; own view at the ready 13 - 15 /
  1, aimed 12 - 15 / 0; the woman 11 - 14, the soldier 13 - 14.
- **Files**: `anim/arm_swivel.h` (arm_twist, arm_pole), `anim/finger_wrap.h` (close), `anim/character_animator.cpp arms`,
  `engine/build_fit.h` (inline_elbow, settle_arm), `engine/hold_probe.h`, `engine/fp_body.h`, `vk_engine/player_body.cpp
  body_push_pose`, `vk_engine/npc_world.cpp`, `vk_engine/player/tps.cpp grip_log`, `tools/mall/mall_inside.py chair_at`; tests
  `[hold]`, `[stow]`, `[tablet]` (vibe_anim_tests), `[buildfit]`, `[fpbody]` (vibe_tests). Cost: the support hand's place is 13 x 2 x
  24 arm evaluations a frame for a body at level of detail 0 holding a rifle seen from outside, the elbow 48 + 28 twice
  (animator, drawn body): not measured in the game (a handful of armed bodies are near at a time).

## The player on a seat: chairs, bar stools, sunbeds, towels (2026-12-10, agent "sit"; protocol 53)

The owner: "the player can sit down on a beach sunbed (lying back) and on a normal chair or bar stool at the beach and the bar,
with his own character". Split with the animation session: this side is the interaction and the game; the clips and the
pose read one interface.

- **The interface** (`vk_engine/state/player_seat.h`): `struct PlayerSeat { active, kind (0 chair, 1 stool, 2 sunbed,
  3 towel), seat_pos, seat_yaw, phase, leaving, leave_phase }`, read with `VulkanEngine::player_seat()`; another player's
  with `seat_from_net(MpAvatar::st)`. `seat_pos` follows the NPC world's convention for somebody seated (`npc::View::pos`
  with `Pose::Sit`): the seat's top at the seat point - on a sunbed or a towel the point `lying::pose` takes. `phase` runs
  0 -> 1 over 1.2 s (1.8 s onto a sunbed or a towel): the root moves over the first 60 %, turns to `seat_yaw` over 10 - 70 %,
  the rest is the clip's sitting down; `leave_phase` 0 -> 1 over 1 s: the clip's standing up over the first 40 % (the root
  stays), then the step to where he stands. The body's code that poses him seated calls `seat_pose_eye(eye)` every frame
  with the posed eye: the first-person camera follows it; without it the camera goes to `seated_eye` and the standing body
  is not drawn in first person while he is down (`seat_after_body`) - third person shows the standing body at the root.
- **The seats are the NPCs'** (`npc::World::seat_list`): every `seat` line of the sites read - the beach's 34 sunbeds,
  4 towels, 7 stools, 8 chairs, 6 benches, the station's booths, stools, chairs, picnic tables and benches, the mall's
  chairs and benches, the airfield's and the office's sofas and waiting chairs. `game/seat_choice.h kind_of` says which
  a player may use (no desks, guard seats, spotters' seats).
- **The rules** (`game/seat_choice.h`, tests `[seat]`): `choose` - free, on this floor, within 1.5 m (1.9 m to a sunbed's
  or a towel's seat point), roughly ahead (right by it any way); `seated_root` - a chair's and a stool's root 0.30 m in
  front of the seat point, a sunbed's under it, on the floor he stood on; `stand_spot` - the first free of the places
  round the seat (in front of a chair, behind a stool, beside a sunbed, then the other sides; last where he came from),
  free meaning no collider in the body's box, no sand bank, no NPC or player within 0.55 m.
- **The game** (`vk_engine/player/seat.cpp`): `seat_input` (after the talk's keys) - seated, a movement key (once all were
  let go) or a jump gets him up, and nothing walks him; the phases; the seat offered. `seat_use` in the E chain after
  `talk_use`: a talk at hand (`talk_offered`) takes the key first, and seated there is no talk (E gets him up). Each
  physics tick while seated `seat_place_player` puts the root where the phases say (no `update_player`, no collisions)
  and keeps the first-person look within 110 degrees of the seat's way (80 lying). `seat_view`: first person the eye,
  lying a little up and forward (`settle_pitch`); third person an orbit round the head, 2.3 m, low (under a parasol's
  canopy), short of what the physics and the static boxes put behind him. Weapons away while seated.
- **Reservation** (`npc::World::set_player_seats`, the host's, every frame): the seat he sits on, the one offered while
  he stands by it (under 1.5 m/s), and every seat another player's state says he sits on. `Place::user = kSeatPlayer`
  (the `keep_stools` rule, one helper `clear_seat_`): whoever sits there gets up, whoever walks there thinks again, nobody
  takes it; a stool kept for a talk is free for the player. `sane()` no longer counts the markers as agents.
- **Network: protocol 53** (`net_state.h`): `PlayerState::seat` (0x80 on, 0x40 getting up, the kind), `seat_t` (phase or
  leave_phase), the seat's point and yaw; `PackedState` 45 bytes (the point as 2 cm offsets from the body, the yaw in a
  byte). Remote players' bodies (`multiplayer.cpp` posing) do not sit yet: the clips' session plugs `seat_from_net` in.
- Hooks: `VIBE_TEST_SIT=<frame>[,<kind>[,<x>,<z>]]` (put by the nearest free seat 400 frames before, sits at that frame),
  `VIBE_TEST_SIT_HOLD=<frames>` (gets up that long after he is seated), `VIBE_TEST_SIT_SHOTS=<tag>` (pictures
  `build/trshot/sit_<tag>_NN_<what>.png`), `VIBE_LOG_SIT=1`.

## Weapon sounds: gunshots by distance and surroundings, bullets going past (2026-12-11, agent "gunsfx")

The owner: "gun shots in different scenarios - long distance in mountains, long distance in the clear, mid distance, close distance. Also the sound of a bullet passing by. Don't overdo that."

- **Where the sounds come from.** Made in code (`engine/gunfire_synth.h`), no recordings: the sound library on offer licenses a sound per video, not for a game that ships its files. Each layer is a DRY shot built from what a shot is - the muzzle blast as a pressure pulse (Friedlander: a sharp rise, a fall through zero, a suck back), the bullet's N-wave crack, the gas's hiss and body, a thump falling in pitch; close by also the action (bolt or slide back and home: dry clacks with metal partials, the receiver's ring, the case's ting) - CONVOLVED (FFT) with an impulse response made for its distance: the ground's reflection, early reflections, a diffuse tail, slaps; among hills clusters of echoes over four seconds, each later one duller and more smeared, over a low swelling roll. Mono 16-bit 48 kHz WAV, loudness-matched (the loudest 20 ms of each at one RMS) with a soft ceiling at -0.5 dBFS. The files are in the repo (`assets/sounds/weapons/`, 21 files, 2.3 MB); the game writes any that are missing on the first shot. A change of the sound: change the synth, then `build_<name>/tests/vibe_tests.exe "[.gunsfx_make]"` from the project root writes all 21 again and prints each one's peak and loudness over time; commit them.
- **The layers** (`ClipID::GunRifleClose1 ..`, one block in `gunfire_synth::files()` order):

| layer | files | length | heard |
|---|---|---|---|
| close | `rifle_close_1..4`, `pistol_close_1..3` | 0.9 / 0.7 s | 0 - 30 m: sharp, loud, the action, a short tail |
| mid | `rifle_mid_1..3`, `pistol_mid_1..2` | 1.6 / 1.4 s | 30 - 150 m: the crack's edge gone, body and room |
| far, open | `far_open_1..2` | 1.2 s | 150 m +, open land: a dull thump, little after it |
| far, hills | `far_hills_1..3` | 4.8 s | 150 m +, hills / mountains / between buildings: a crack and long rolling echoes |
| pass-by | `passby_1..2` crack, `passby_3..4` whiz | 0.35 s | a bullet within 4 m |

  The pistol's far layers are the rifle's at pitch x 1.12, its level x 0.75 (an officer on foot with `MpAvatar::pistol`).
- **The choice** (`engine/gun_sound.h`, plain functions, `tests/test_gun_sound.cpp` `[gunsfx]`): `layers(d, echo)` - close full to 15 m and gone at 45; far from 110 m, full at 220; mid between; the far share split between OPEN and HILLS by `echo` (0.15 open .. 0.55 all hills). Weights sum to 1 and are played as square roots (equal power: no dip in a fade, no step - a test walks 0 .. 600 m). Loudness `level(d) = (1 + d/25)^-0.45` (-5.6 dB at 80 m, -11 dB at 400 m, -14.5 dB at 1 km; set by the recording: a shot has to stand over the land's own sound, wind and birds at -30 .. -38 dBFS) with a window to nothing 1300 .. 1800 m; the air `cutoff = 18 kHz x exp(-d/500)`, not under 700 Hz (the far layers get twice that: they are dull already); arrival after `d / 343 m/s`. The layers' trims (`gun_audio.cpp kLayerTrim`): mid x 1.4, far open x 1.7, far hills x 2.4, all x 1.3 (`kRemoteLevel`) - at the same RMS a dull layer is heard quieter than the bright close one. Each layer is a `WorldSound::play_effect` at the gun: panned, delayed, low-passed. What is between (`sound_occlusion.h`, asked once a shot) is SOFTENED for a shot (`occ_gain`, `occ_cutoff_hz`): it takes at most 4.4 dB and the highs down to 1.2 kHz - a shot is loud and carries over a rise. (Measured in the first demo: a shooter at 1.6 m over open land with an 8 m relief was "behind the land" from 80 m on; at 400 m the full occlusion gave -21 dB and a 300 Hz low-pass - the shot was a murmur.)
- **The surroundings** (`vk_engine/sound_env.cpp`, kept in `SoundEnvState::echo_land / echo_walls / echo_hills`): `land` the horizon round the ear within 160 m and `walls` the buildings within 40 m (both measured there for the reverb already), and new `hills` (`gun_sound::hills_measure`, once a second or at once after a jump of 50 m): the land's height at 150 / 300 / 600 / 1000 m in 12 directions - the share of the horizon 6 degrees above the ear, or the spread of the heights (8 m nothing .. 48 m all), the larger. `echo_amount = max(hills, 0.9 land, 1.1 walls)`: any one closed is enough.
- **Rules.**
  - The player's own shot: the CLOSE layer at the ear, dry, at once (`play_local`; no delay, no distance). Among hills or buildings the surroundings answer it: the far-hills layer from 0.2 s on (its crack is the gun's own), at 0.3 x the echo, no oftener than below.
  - Everybody else's (NPCs `wanted_world.cpp` on the host and on a client, other players `multiplayer.cpp`): the layers above at the gun.
  - The 4.8 s rolling-echo voice: at most one in 0.3 s (`kHillsGapS`); a round in between gets the open far layer in its place (a burst's echoes run together anyway) - a burst never holds dozens of long voices (`play_effect` stops at 64).
  - **A bullet going past** (`combat.cpp update_projectiles` -> `gun_audio.cpp bullet_passby`): somebody else's rifle bullet (`Projectile::remote`) whose step passes the listener's ear nearer than 4 m, not nearer than 0.4 m (that was a hit) and not within 6 m of its muzzle; from the nearest point of its step (`closest()`: each bullet passes in exactly one step). Nearer than 2.2 m a crack, further a whiz; level 0.42 at the nearest, falling to 0.17 at 4 m. AT MOST ONE IN 0.4 s (`PassGate`): a burst of 11 rounds a second going past gives 3 a second, not 11 ("don't overdo that").
- **Replaced**: `engine/gun_synth.h` and `assets/sounds/mg_shot_v1_*.wav`, `mg_tail_v1.wav` (the 2026-11-27 machine-gun report and its spatialiser tail) are gone; `ClipID::MgShot1..3`, `MgTail` with them.
- **Hooks**: `VIBE_LOG_GUNSFX=1` (each shot heard: distance, echo, the layers' gains, level, delay; each pass-by; the surroundings each second; `=2` also, once, the hills measure on a 400 m grid 2.4 km round the player - to find open land and hills), `VIBE_TEST_GUNSFX=<frame>` (the demonstration: bursts at 10, 80, 400 m from where the player stands, (the first part at `VIBE_TEST_GUNSFX_OPEN=<x>,<z>[,<yaw>]` if given), then three bursts of real bullets aimed 1.5 / 2.5 / 3.5 m beside the ear from 120 m, then 400 m and 80 m among the hills at `VIBE_TEST_GUNSFX_HILLS=<x>,<z>[,<yaw>]`; about 40 s, then the run ends), `VIBE_AUDIO_RECORD=<file.wav>` (`audio.cpp`, from the story agent: the whole mix to a WAV) - together: a recording an ear can judge. The owner's demo: `build/trshot/gunsfx_demo.wav` (`VIBE_TEST_GUNSFX=600 VIBE_TEST_GUNSFX_OPEN=700,1990,0 VIBE_TEST_GUNSFX_HILLS=1069,-163,0`: open land north-west of the race track with a wood between, echo 0.12; the saddle of the hill track, echo 0.65). Measured in it (dBFS peak): a burst at 10 m -4, 80 m -14, 400 m open -16, 400 m among the hills -15.5 with the roll 2 - 4 dB over the wind for 4 s; the land's own sound -20 .. -26.
- **Found on the way: `play_effect` played everything at full level** (`audio.cpp`, 2026-12-11). miniaudio's spatialiser with `ma_attenuation_model_none` takes a short path that neither pans nor applies the sound's volume (the volume lives in the spatialiser's gainer, which that path skips). So every fire-and-forget effect - explosions near and far, the AA burst, the shots - was heard at its file's full level from the middle, whatever level its caller computed (the demo's 400 m burst measured as loud as the 10 m one). Now the inverse law with a minimum distance of 10 000 km: gain exactly 1, the spatialiser's full path - the caller's volume and the direction. RULE: never `ma_attenuation_model_none` on a sound whose volume matters. Far explosions are quieter now, as `fx.cpp play_explosion_audio` always meant them.

- **New reports** (2026-12-23, evening; the owner did not like the machine gun). The close, mid and open-far files, `rook_blast.wav` and `npc_reports/` are now cut from generated takes of single shots by `tools/audio/gunshots.py`. The old ones had almost nothing above 2 kHz. Each round is one take's body with another's crack, at the old files' loudness, so the levels here still hold. The rolling echoes and the bullets going past are still `gunfire_synth.h`'s.

## Police who act: duty by wanted level, the pistol in the hands, the driver is the officer (2026-12-13, agent "police2")
The owner, playing 75150c7b: "police men stepping out or arresting me are not shooting or doing anything. their pistol is
floating. their posture is wrong. also suddenly new police driver is appearing out of nowhere. unrealistic."
Each cause was found by tracing ONE officer in the log (`VIBE_LOG_WANTED=1`: a `trace officer` line a second; `VIBE_LOG_NPC_HOLD=1`).
- **OFFICERS DID NOTHING - three causes.** (1) Below the level officers fire from (one star) there was no behaviour at
  all: `step_officer`'s chase ran him to 2 m and stood him there; the arrest was a silent 3 s clock. (2) At two stars
  and more the fight sent him to the cover on the OTHER side of his own car - the straight line there goes through the
  car, so he ran on the spot against it for 12 s (`kMoveGiveUp`), fired for 3 s in the open, and ran at it again.
  (3) Once behind the car he moved between two places 2 m apart every 1.3 s: a car is not in the cover check's world,
  so each place read as "flanked" and sent him to the other. Now:
  - `npc/officer_duty.h` (`duty::Duty`, tests `[duty]`), run by the host for every officer on foot
    (`wanted_world.cpp`): IDLE (pistol holstered) / APPROACH (one star, further than 16 m or unseen: he runs up,
    holstered) / WARN (seen within 16 m: the pistol out and on the player in both hands, "POLICE! STAND STILL!" - once,
    again every 8 s while the player keeps moving -, the last metres at a walk: `World::police_chase(.., walk)`) /
    ARREST (the player still within 2.8 m: held at gunpoint, "DON'T MOVE - YOU ARE UNDER ARREST", `game/wanted.h
    Arrest` ends it; this machine's player in a car that stands is arrested too and taken out of it) / FIGHT (from
    `kOfficerFireStars`: `combat_ai.h` has him). No stars - arrested, dead, decayed: idle at once, the pistol back after
    2.5 s, he walks (jogs when far) back to the car.
  - `duty::way_round_box`: the next point of the way to a goal behind his own car - along his side to the nearer end,
    across it. `combat::Brain::blocked()` (the engine: told to move and a second on the spot): he fights where he
    stands and looks for cover again only after 15 s; a chase that is barred becomes a search.
  - `combat_ai.h kFlankAgainS` 10 s: "flanked" moves him once, the next place does not send him back.
  - An officer's magazine: 12 shots, then 2.4 s without a shot (`kPistolMag`, `kReloadS`; no reload animation yet).
- **THE PISTOL FLOATED, THE POSTURE WAS WRONG - one cause: action clips.** `npc_world.cpp` gives a walking person a walk
  loop, one who has stood a while a look-about loop, one crouched in the fight the "scared" upper body. An ACTION CLIP is
  the whole pose: under one the animator fits no hands to the gun and makes no weapon frame. Measured on the officer:
  wrist to grip 0.6 - 1.4 m with a clip, 0.07 m without; the gun was drawn at the model's origin or in the air before
  the chest while the arms swung or lay on the belt. It showed since 2026-12-10 for every officer who WALKED (they all
  walk from the car) - the pictures of that round were of standing people. **Rule: a body with a gun in its hands
  (`armed::gun_in_hands(v.item)`, or aiming - `wanted_npc_aim`) gets no loop, no layer, no fidgets** ("A GUN IN THE
  HANDS IS HELD BY THE ANIMATOR'S OWN CHAIN"); the animator's own locomotion walks him and its arms chain holds the gun:
  the pistol's low ready, and aimed the two-hand hold on the eye's line (`tps.cpp held_pistol_def`, `sight_aim`), the
  face on the target (`look_at` = the aim point), a face at work (no smile over the sights).
  The aim pose grid (`anim/aim_grid.h`) is the shouldered rifle's: measured on the aiming officer its weight was 0 (the
  sight pose 1.0), so the pistol stance is the animator's procedural one - see "for the animation owner" below.
- **IN THE HOLSTER OR IN THE HANDS.** Until now every officer out of his car held the pistol at the low ready whatever he
  did. Now `Item::Pistol` in his view is the pistol in his hands (`npc::World::officer_gun(id, out)`, the host's; the
  item is on the wire already - no protocol change); hands free, it is in a HOLSTER on his right hip
  (`npc_world.cpp g_holster`, `draw_npc_bodies`: a few boxes carried by the pelvis joint's pose rows, on every officer
  build, the near levels of detail; the pistol's grip and slide stand out of it while it is not drawn). Who is armed
  and who fires is unchanged (`armed::armed_now`). A client sees a warning officer aim the way the host turned him
  (it is told only shots: `Event::NpcFire`).
- **A NEW DRIVER OUT OF NOWHERE - `gone` counted as "in the car".** `police_on_call` / `route_call` had `in_car =
  no officer || cm_state == 0 || officer.gone > 0`: the moment the officer was shot the car had a driver at its wheel
  (drawn from the car's pose), and 75 s later `step_officer` put "another officer" in it who stepped out again. Now
  `npc/officer_scene.h officer_in_car` (cm_state 0 only) and `kOfficerDown`: `World::kill` of an officer makes his car
  driverless - it stands empty, its call over, cleared like any car whose driver was shot (the recovery truck / the
  two-minute rule), and only the car that `respawn` puts on the road elsewhere has an officer again. The car drives
  only after HE walked back and got in (`Act::CarEnter`); officers come out through `Act::CarExit` only. Tests
  `[npc][police]` ("the car stands empty ... drives only after he got back in", "an officer shot ... is not replaced in view").
- **Hooks**: `VIBE_TEST_GO_POLICE=<frame>,<aside m>,<stars>[,<ahead m>]` (new numbers: wanted at once, and that unit
  stops where it is so its officer gets out beside the player), `VIBE_LOG_NPC_HOLD=1` (every second each armed body
  near the eye: the animator's inputs, the action clip, wrist-to-grip distances), `VIBE_LOG_WANTED=1` now also traces
  every officer once a second and says each duty change; `VIBE_WANTED_LOOK` also turns to an officer on foot.
- **Seen in the game** (7 runs, 1280 x 720, `build/trshot/police2_*.png`): one star - he steps out (`_1`), walks up with
  the pistol on the player (`_2`, `_3`), holds him at 2 m in a two-hand aim (`_4`), "BUSTED", walks back with the
  pistol in its holster (`_5`), opens the door and gets in (`_6`, `_7`), the car drives off (`_8`); two stars - he goes round the car to its far side and fires from behind its tail in a two-hand aim (`_9`, `_9.._crop`), moves along it
  (`_10.._crop`); the log of that run: 7 shots, 1 hit in the first bursts, a flank move. Before: `police2_0_before_floating.png` (the pistol in the air before the chest, the hands on the belt).
- **The arrest is played out** (2027-01-01; `game/arrest_scene.h` the numbers, `people/arrest_world.cpp` who does it, `game/custody.h` what follows; tests `[custody]`; `VIBE_TEST_ARREST`, `VIBE_NO_ARREST_SCENE=1`): his hands go up, he turns his back, the officer holsters and steps up behind him while the others keep their aim, one wrist after the other behind his back with a click each, then the caption. 
- **Open / weak**: no reload animation (pauses and HUD lines); the calls are HUD text, no voice; shots at a
  driven car are still chance hits on the driver (x 0.55), tyres are not aimed at; a remote player in a car is not
  arrested (only this machine's player is taken out of his car); the pistol goes from holster to hands without a draw
  motion; an officer whose way round the car is barred by something else (a guard rail) fights from the open.
- **For the animation owner** (src/anim, not touched): (1) an action clip switches the whole weapon chain off - a
  per-input "keep the held item's arms over an action clip" (arms mask) would let an armed person keep a walk loop or an
  idle of his own; today the NPC world must drop the clip. (2) The aim grid and the shouldered steps (b2, the stock
  weld) ask `weapon.stock`; a PISTOL grid (arms out, shoulders forward, head level) for `stock == 0` would improve the
  two-hand stance - today it is the procedural spread alone. (3) A draw / holster motion (`equip`) driven by an input
  flag, and a pistol reload, would replace today's instant change and pause.

## A shootout in the street: hiding, coming up, leaning out (2027-01-01)
The owner: "improve shootout animations and effects ... from hiding to shooting". Filmed from beside the officers (below): behind a car
they stood upright at the middle of its side, rose to their full height to fire and stayed up. Now:
- **How one holds himself** is a `combat::Stance` (`npc/cover_stance.h`): half crouched over a bonnet, knees bent over something chest
  high, leaning out left or right (standing or crouched), bent over while he runs under fire. `hold_of` gives the crouch and the lean,
  `eye_of` the height he looks from. It goes to every machine in the manner's three bits of `View::mood`; `npc_world.cpp` makes the pose
  (eased per body; the walking clip is off meanwhile: it pulled him upright on a sidestep). The trunk leans by
  `CharacterAnimationInput::lean`.
- **A car gives eight places** (`nav_query.h car_cover`): behind each wheel and at each corner of both ends, with the height of the
  bonnet or the boot (`car_kinds.h car_tops`) and the step past the corner. Players' cars and the cars parked at a place count too.
  Over a van's tail nobody can fire: round its corner only. `covers` says from which side a place still hides him.
- **He does not come up the same way twice in a row by rule** (`Brain::rise`): over the car or round its corner, 45 in 100 the corner.
  The others rise for one who runs only when nobody fires yet; before, one who was long on his way kept them all standing.
- **Round his own car's corner**: the mover stops a quarter of a metre short of a point, `way_round_box` asked for less, and the way he
  had from before led him back; he crept to and fro there. It asks for 0.42 m now, and past a corner the old way is thrown away.
- **Away from the car's door at a run** (`car_entry.cpp people_entry`): who steps out is drawn by the door's plan and walks off what is
  left between that place and his own afterwards; at a stroller's 0.35 m/s an officer shuffled along his car for four seconds under fire
  while the simulation had him round the corner. With a gun in his hands: 3.2 m/s.
- **No road flares at a shooting** (`security_world.cpp`): they burned on the road in the middle of it from the first shot.
- **Pinned, he fires blindly** (`Stance::Blind`, `Brain::pinned_low`, `sink`): under fire behind something low he stays down, holds the
  pistol up over it (`CharacterAnimationInput::gun_lift`, `gun_back`: moved after the sights are put before his eye, and never further than
  both arms hold it with bent elbows - at 0.40 m it hung in the air above his hands) and fires for a second or so at a
  quarter of his hit chance, 65 times in 100 instead of coming up. The round starts at the gun, not at his eye behind the car.
- **Round each other, not through** (`avoid.h run_round`, used by a fight's runs in `npc_people.cpp`): whoever runs bends his line round people
  within a shoulder's width of it, two who meet pass each to his own left, and he stops when somebody has his place. Two officers at one
  car stood in each other before.
- **Hit while he is down** he only flinches (`npc_hits.cpp`): the reeling clips stood him upright behind his cover.
- **A round past his head** (`cover_stance.h passes_by`, `NpcsSys::shot_past`): under 0.9 m from the eye he ducks for half a second. Every
  machine makes it of the shots it sees; whether he goes on firing is `combat_ai.h shot_near`'s affair.
- **Hit, and from where** (`engine/hurt_mark.h`, drawn by `ui_gamehud.cpp`): a blade on a ring round the middle of the picture points at who
  fired and turns with the view, the picture's edge on that side flushes red, the view jolts (`wanted_player_hit`). Before, alone in the
  world, only the health bar moved. A round within 1.5 m of his own head makes the view start (`bullet_passby`). Tests `[hurt]`.
- **A car that is struck** (`car_shot.cpp`): the strike's flash and wisp, flakes of the panel's own paint and now and then a ricochet, with
  the sparks thrown off the real surface (they flew back at the gun). A window that holds throws crumbs and a breath of powder
  (`car_damage.cpp car_glass_ray`); before, it only sounded.
  A tyre lets its air out in two thin jets with crumbs of rubber. A round that the car's collision hull stops where no panel stands (an open
  side, a seat) goes on to the panel behind it, or strikes the car there (`car_crash.h car_at`): it counted as stone, with dust, chips and a hole on nothing beside the car.
- **What a strike throws up is torn, not round** (`gun_fx.cpp gunfx_wisp`): thin plumes of the muzzle smoke's ribbon, three off stone and
  asphalt, one off metal and glass. The soft sprites they replace (`gpup::Dust`, `Smoke`) were white balls drifting away from the wall.
  To look at it: `VIBE_TEST_CAR_SHOOT=0,700,3,24` with `VIBE_TEST_JEEP_AT` and a film camera beside the car; `VIBE_LOG_GUNFX=1` names the
  first twelve strikes' places.
- Somebody who had the target in his sights under 6 s ago is on it again in half the time (`armed.h Gun::knew`).
- **Shoes of a uniform are black** whatever pair the build has (`people_shoes.glsl`, `mh_people.h kIssuedShoes`).
- To see it: `VIBE_TEST_SHOOTOUT=<frame>,<cars>,<stars>[,<metres>[,<soldiers>]]` stops patrol cars round the player (the last so many with soldiers), `VIBE_TEST_FIGHT=<frame>` lets
  him fire back, `VIBE_FILM_CAM` with the mode `f` (and `n<k>`) films the nearest (k-th) of those who fight him (mode `c` with `n<k>`: the k-th nearest patrol car that stands), `VIBE_TEST_STANCE=<n>`
  holds everybody with a gun in one stance. `VIBE_LOG_WANTED=1`: the trace line has where he goes and his stance.
- Tests: `[squad]` (the places round a car, the stances, over and round by turns, the duck, firing blindly only when pinned), `[duty]` (the corner with a mover that stops short).

### Measured on real film (2027-01-01)

The owner: "running animations from one car to the other is weird ... the legs are flying too", "really focus on all kinds of animations ...
use real video for reference". Public-domain footage of soldiers and officers at shoot-and-move training (range and barricade drills filmed
from the side) and one track runner went through a pose tracker, and so did our own pictures of the same movement; the numbers stand side by
side. Degrees; "elbow" and "knee" are how far bent (0 straight).

| running from cover to cover | on film | before | now |
|---|---|---|---|
| trunk forward, first 0.8 s | 31 (24 - 39) | 18 | 24 |
| trunk forward, running | 19 (bent low 27) | 17 | 20 |
| trailing knee, most | 97 - 112 (track runner 131) | 125 - 127 | 105 |
| straightest knee | 14 - 30 | 35 | 19 - 31 |
| steps a second | 2.6 - 4.2 | 3.3 | 2.9 |
| face below the level | 11 - 33 | 1 | 3 - 14 |

- **The legs flew for two reasons**: a round past him put him in the sneaking cycle at a sprint's pace, and the recorded runs are athletes',
  heel to seat. No crouch on the run any more (`cover_stance.h hold_of`), and the trailing knee folds no further than
  `tuning.run_fold` with something in the hands (`character_animator.cpp feet`).
- **Down on one knee** (`anim/kneel.h`, `kneel_layer.cpp`): on film nobody squats behind a barricade. He goes down on the knee of the gun's
  side, the other foot flat ahead of it, the trunk 5 - 16 forward, and fires from there; behind something low he sits back on that heel.
  The feet and the knee stay where they were put; when his body has to turn further than half a radian the feet follow after each other.
- **Down, the pistol is close to the chest** in both hands, the muzzle a little up (`pistol_hold.h close_to_chest`), and he looks round him.
- **Walking while he aims** he is nearly upright (2 - 5 forward), the knees soft, 2.2 steps a second.
- **A pistol's shot** (`anim/pistol_kick.h`): the muzzle 30 up within 0.06 s and most of the way back at 0.12 s, the arms 5.5 up at
  0.15 s, all of it over at 0.43 s; the head still. Before: 6 for a tenth of a second.
- **He throws himself forward when he starts and sits up when he brakes** (`npc_world.cpp`, the fight's block), and now and then looks at who
  fires at him while he runs.
- **Leaning into the gun** (`anim/posture_layer.cpp`, `posture.h fight_lean`): on whatever pose comes in - a recorded clip, the motion model's -
  the trunk is at least 12 degrees forward when he aims, 17 on a run, 23 in a sprint, and the face no higher than the line he aims along, at the
  magazine while it is changed. Measured on our own pictures of the player, before and now:

  | the player, third person | trunk before | now | face before | now |
  |---|---|---|---|---|
  | stands, aiming (pistol / rifle) | 2 / 4 back | 6 / 7 forward | 7 / 14 down | 12 / 14 down |
  | walks, aiming | 3 forward / 7 back | 8 / 6 forward | 25 / 15 down | 25 / 16 down |
  | runs, firing | 1 back | 7 / 8 forward | 1 / 23 UP | 8 / 3 down |
  | steps aside, firing | 1 - 8 back | 1 - 5 forward | 2 - 12 down | 11 - 24 down |
  | goes back, firing | 3 / 6 back | 2 forward | 27 / 9 down | 30 / 9 down |

  The face at the sky while he ran and fired was the running pose's own head: the look that holds it lets go when the trigger is pulled.
- **The sprint** (`anim/offline/sprint_form.cpp`, made into the takes by `vibe_animcook --sprints`): the sprint's takes are made ones, and in
  them he lunged along - the hips at 0.79 - 0.85 legs, the free foot coming forward a hand over the road with its knee folded to 77 - 90
  degrees. The track runner goes at 0.90 (0.83 - 0.97), the knee folding to 97 - 130. The hips are now at 0.88, the knee folds to 96 - 116,
  and the foot he pushes off with goes up on its toes where the leg ends. Done in the takes and not on top of them in the game: a pose
  raised afterwards made the standing foot slide. Costs nothing in the game.
- **Aiming he stands tall**: knees 19 degrees bent, they were 32; walking with the gun up the hips are 2 cm higher (`aim_walk_up`; more
  than that and the feet slide).
- **A gun in the hands and nothing to shoot at yet**: no face looks up at the sky any more (one recorded walk has its performer looking 16
  degrees up; officers walked on like that after a reload) - `posture_layer.cpp face_w_`.
- **The player's pistol, low**: his right elbow was inside his belly, standing and running (up to 9 cm). Two reasons: the hold every officer
  has (`anim/pistol_hold.h`, 20 cm further out since December) was written out a second time for the player and had been left behind - there is
  one now -, and the rule that brings a rifleman's elbow in line with his hand worked at the belt too (`WeaponDef::r_inline_low`). Test `[pistol]`.
- **A pistol is held out at arm's length**: three filmed shooters bend the firing arm 18 - 26 degrees and the supporting one 31 - 37; ours
  were at 55 and 46. `eye_relief` is now past what most arms reach and `arms()` brings the gun back to what this body's do, its shoulders
  coming forward counted in (`tuning.pistol_girdle`; steeply up or down they come less). Now 26 - 36 and 26 - 49 (walking, aiming down).
- **Standing to aim, one foot is ahead of the other** (`tuning.aim_stance`, `feet()`), 19 cm, as everybody on film stands. He steps there when
  he raises the gun and back when he lowers it, one foot after the other (the steps of a turn in place); on a slope too, not onto another tread or over an edge. Test `[stance]`.
- **The flash by day** (`gun_fx.h day_size`, `day_light`): in ten minutes of filmed pistol and rifle fire in daylight hardly a shot shows one.
  By day most shots keep a lick at the muzzle, one in four shows a flash, and it no longer lights the one who fires; at night as before. It
  also sits at the muzzle: it stood 5 cm before it, where the gun had been before it kicked back.
- **Automatic fire out of the low ready** (`arms()`, `gun_rot_t_`): a gun that hangs is turned and moved to where the hands can hold it, and
  that answer stood still while a shot's kick lasted - in automatic fire to the end of the magazine. Thirty rounds left a barrel 13 degrees
  beside the aim, and aiming the rifle lay 12 cm too high, on top of the shoulder beside the ear. The answer now goes as the gun comes up,
  kick or no kick. Test `[sidestep]`.
- **Shots in quick succession** throw the pistol 0.6 as far as a single one (`kick_gain_`).
- **Going down out of a step** (`kneel_squat_`): what he was crouched by stays until the knee carries him, and he starts down while he still
  brakes; the crouch was switched off in one frame and the hips jumped up 20 cm.
- **The player out past a corner, up over a car** (`game/peek.h` the rule, `player/peek.cpp` the world's answer): no key, aiming or firing does
  it. When what he aims at is behind the thing right before him, his eye goes to the nearest place it is free from - up to 32 cm aside, the
  trunk leaning from the hips, or, crouched, as high as it takes to see over it - and the gun and his rounds with it. Let go and he is back.
  The feet stay where they are. Not on the move (over 1.3 m/s). In his own view the picture tilts a little with it. Other players see it
  (the state's lean byte, which was a rider's only). `VIBE_LOG_PEEK=1`; tests `[peek]`.
- **Crouching, seen from outside** (2027-01-01, the owner: "crouching should be much better"; `body_drive.h` `sneak`, `character_animator.cpp` "CROUCHED"; `tools/dev/courses/crouch.course`, `crouch2.course`).
  *What was wrong*: the whole way down to the crouched eye (1.03 m) came out of the knees, and the step that brings the chest over the feet took the crouch's own lean out again: he walked like a duck, hips about half a metre up, a knee by the ground at every step, the trunk bolt upright. Going down he sat on a chair that was not there and only then got onto the knee.
  *What people do* (recorded walks of the motion set, `Crouched`, `OnToesCrouched`, `Swat`): hips 6 - 10 cm lower than upright, trunk 27 degrees forward.
  *Now*: walking crouched he comes up 0.28 m out of the kneeling height and bends 37 - 43 degrees from the hips (hips 0.70 - 0.73 m up, knees 85 - 110 degrees bent), and is down on the knee again when he stands still; he goes straight down onto the knee as soon as the key goes down, his chest forward over the front foot. His eye, the first person's picture, what he hides behind and his pace are what they were.
- **Crouched and still, the player is on one knee** as the officers are (`body_drive.h` knee).
- **A pistol comes up in about half a second** (`tuning.pistol_halflife`): it goes some 80 cm from the belt to the eyes, and at the rifle's pace
  its muzzle whipped round at 14 m/s. Officers timed from a low hold to the first round take 0.6 s with the decision in it.
- **A round over the bonnet leaves the windscreen whole** (`car_damage.h pane_crossed`): a raked pane is asked where the round crosses its slope, not
  whether it passed through the pane's box.
- **A car is cover from THEM too** (`CustodySys::shown`, `car_hides`, `npc/armed.h` "what of him shows"): an officer's sight went through cars and his
  hits were chance alone, so the player was hurt through the car he had ducked behind. Each look and each shot now asks whether his head and his
  chest show: only the head, half as many hit; neither, none do, and the round strikes the car.
- To see it: `VIBE_TEST_DASH` (four ways: run, run, walk and fire, run at him and fire) with the film camera's mode `f`; the player by `VIBE_TEST_PLAY` with mode `p`. `VIBE_LOG_TPS=1`: his lean and
  face, every ten frames. Tests `[kneel]`, `[posture]` (prints the whole table).

### Thinking ahead: the way, hiding places, each his part (2027-01-01)

The owner: "also work on the AI, path calculating. Hiding spots and strategies. When fighting with cops and military personnel". `npc/tactics.h`
(no engine types; tests `[tactics]`), used by `npc/combat_ai.h` (one man), `npc/squad.h` (who does what) and `people/wanted_world.cpp` (the world).

- **The way** (`pick_way`): from cover to cover there is more than one way - straight, past one point to either side of the middle, past two. Each is
  measured: its length, and how many of its metres the target can see (a line every 3 m; the cars that stand there count as walls: `Block`,
  `TownWorkSys::standing_cars`). A metre in his sight counts as 3.5. So they go round behind the parked cars, not across the square, when that
  is not much further. None found: the navmesh's way, as before. One man a frame thinks, under a hundred lines.
- **Hiding places** (`SearchBoard`): somebody they lost is not looked for at random. Every cover round the place where anybody saw him last, out of the searcher's
  sight, goes on one list; the way he was running first, then near before far. Each takes one, goes there at a careful walk with the gun up,
  looks round its corner, and it is off the list for all of them; so is a place somebody sees into on his way, and one that two of them could not reach. The
  list grows outward, 3.5 m a second for the first five (he runs), then 1.3, to 60 m. Who is seen by somebody further off, or by a car, is known to all of
  them two seconds later (`kRadioS`): they leave their places and run there. In the test's yard three men find somebody who sits still behind a shed in
  13 s on average (15 at the worst); with the old random walk practically never within 90 s.
- **Each his part** (`part_of`; a part once given is kept while it makes sense): two do the same; from three on one goes round on the side he is on already, until he
  really stands 55 degrees round from the others, not once and then no more (four tries); from four one on each side. One with a clear view
  stays where he is and keeps his gun on the place (`Watch`, kept 4 s after his view is gone: it changed hands every second); the others come closer from cover to cover.
- **Not held up by small things.** Who bumps into something in a fight slips along it (`Impl::step_person`: 0.5, 1.0, 1.5 rad to one side, the same side while he is at it);
  when he still gets no further he takes two steps aside and goes on (`steps aside at (...)` in the log). Who runs past the car that is his cover, to somewhere else, goes round it: only the
  last 3 m to his own place beside it go straight (three officers ran to and fro in a corner of a forecourt, turned back by a cover they had long left).
  A guard rail is solid along its own line only (`CustodySys::offroad_solid`; until 2027-01-01 each had a second one across it that nobody saw).
- **Room.** In the open they stand 3 m apart as the target sees them: who has nothing to hide behind steps aside with the gun up until there is
  (`Team::room`, from 2 m on), two covers taken are 2 m apart at least, and nobody fires while one of his own stands in his line (`Squad::between`).
- **Hurt and alone** he falls back to a cover further off, and calls for help: the security centre sends one unit more than the stars ask, for 45 s.
- **He stops firing** (1.5 to 5 s): he reloads - that is when they run. A round past his head while he is up: the next time he comes up the other way.
- **Soldiers and police differ.** A soldier fires at where the target was while his own run, and comes to 13 m; an officer does not fire at what he
  does not see and stays at 20 m.
- The log (`VIBE_LOG_WANTED=1`): `way of 24 m over 4 point(s), 3 m of it in his sight`, `his part: left`, `search for player 0: 17 place(s) ...`.

## Police voices: 144 recorded lines of 12 officers, heard in the world (2026-12-13, agent "polvoice")

The owner: "at least 50 different police voices from various people. Put your hands up, You are under arrest etc. make
them realistic sounding. also integrated in the environment in tone, level, etc."

- **The bank** - `assets/voice/police/voices.txt`, one row a recording: `<voice> <male|female> <group> <file> <its words>`;
  the file is `assets/voice/police/<voice>/<file>.ogg`. 12 voices (`m01` .. `m07`, `f01` .. `f05`: seven men, five women,
  different ages and accents of an English-speaking island), 12 recordings each = 144: challenge x 2 ("Police! Put your
  hands up!", "Don't move!" ...), car ("Get out of the car! Now!", "Turn off the engine!" ...), arrest x 2 ("You're under
  arrest.", "Get down on the ground!" ...), chase ("Suspect on foot!" ...), fire x 2 ("Shots fired!", "I need backup!",
  "Cover me!" ...), reload, lost and custody (calm, to the dispatcher), hit ("I'm hit!", "Officer down!"). The words
  rotate over the voices (3 - 5 wordings a slot), and say "suspect", never he or she (the player may be either).
  **Every voice has every group** (test). 3.4 MB, plain files (`.ogg` is binary in `.gitattributes`, not LFS); a release
  ships them with the rest of `assets` (`tools/release/stage.sh` takes `git ls-files assets`).
- **How they were made**: a text-to-speech service's most expressive speech model, one line a request, a preset voice
  per officer, the line's words with a delivery tag in front (`[shouting]`, `[shouting urgently]`, `[firm, loud]`,
  `[calm]`, `[shouting in pain]`), stability 0.5, similarity 0.75 (as the talk's lines, "Voices and lip sync"). Raw files
  outside the repo (`dev/voice_raw/police/<voice>/<file>.mp3`). Then `bash tools/voice/make_police.sh <raw dir>`: the
  talk's chain without the face curve - mono 48 kHz Vorbis q5, silence trimmed, -18 LUFS, true peak -1.5 dB - and a
  list of each file's length and level. Measured: 0.9 - 3.0 s a line (4.3 minutes together), -17.5 .. -18.6 LUFS for the
  shouted lines; five calm lines are -21 .. -22 LUFS (the peak limit holds them: left so, they are calm). No line was
  made twice. A new voice: its rows in `voices.txt`, its raw files, the script; the test says what is missing.
- **The rules** - `npc/police_voice.h` (no engine types; tests `[polvoice]`, `tests/test_police_voice.cpp`):
  - `Bank` reads the list; `voice_of(officer, woman)`: an officer has ONE voice, a hash of his number (his view's index)
    over the voices of his body's sex - the same on every machine.
  - `Chooser::ask`: may he say a line of this group now, and which recording. Refused while he speaks or spoke less than
    1.2 s ago; when another officer began less than 0.7 s ago or two speak already; when ANY officer said a line of that
    group less than its gap ago (`group_gap_s`: challenge 6 s, car 6, arrest 5, chase 8, fire 7, reload 4, lost 20,
    custody 20, hit 3 - two officers at one event do not both call it); when his only recording of the group was heard
    less than 12 s ago (with two, the other is taken).
  - `RadioTone`: a hand radio's speaker - a 400 Hz .. 2.8 kHz band (12 dB an octave each side), driven into a soft clip,
    a faint hiss under the words only.
- **The moments** (the host; `vk_engine/people/police_voice.cpp` "THE MOMENTS", fed from `people/wanted_world.cpp` by
  one-line notes - `police_voice::note` - and one `watch` a frame):
  | moment | who | line |
  |---|---|---|
  | the officer's duty calls (`npc/officer_duty.h Out::call`: within 16 m, seen, the pistol out; again every 8 s while the suspect moves) | that officer | challenge, or car when the suspect sits in one |
  | his duty begins the arrest (`Out::arrest_call`) | that officer | arrest |
  | a fight (from the level officers fire at): the first officer on foot within 16 m | the nearest | challenge / car, once |
  | the suspect runs (on foot, over 3.5 m/s, 6 - 70 m off) | the nearest on foot | chase (12 s between) |
  | a player's shot that the police hear | the nearest on foot within 60 m | fire |
  | his magazine is empty (`wanted_world.cpp kPistolMag`) | he | reload |
  | an officer or soldier is killed | the nearest other officer on foot within 60 m | hit |
  | the search begins (not seen for `game/wanted.h kSearchAfter`), or the stars go by time | the nearest police person within 300 m, also one in his car | lost |
  | the arrest is done | the nearest officer | arrest, and 4 s later custody |
  A player who dies: nothing is said about his stars.
- **The sound** (`police_voice.cpp`): a line is a STREAM through `WorldSound` at the officer's head (1.62 m over his feet;
  it follows him), so the spatialiser gives it the distance law, the low-pass of the air and of what is between, the
  side it is heard on and its share of the surroundings' echo, like any sound with a place. Three speakers: two mouths
  and one radio; a speaker nobody uses for 6 s gives its voice back. Shape `kShout` = { ref 5 m, top 8 kHz, heard to
  100 m, 0.04 dB/m } at level 1.6 (a talk's line is 1.0); a calm line 0.55. **No Doppler**: the source is given the
  listener's own velocity (`sound_space::doppler` then gives 1 - a voice does not bend when the listener drives past).
  A calm line (lost, custody) also comes out of ANOTHER police person's or police car's radio within 150 m of the
  speaker - the one nearest the listener - through `RadioTone`, 0.12 s late (`kRadio` = { 1.2 m, 3.2 kHz, 30 m }); an
  officer who sits in his car is heard from the car's radio only. Recordings are decoded on workers (`std::async`) when
  an officer with that voice is within 300 m, and kept (2 MB a voice at most); a line whose recording is not read within
  0.6 s is not said.
- **Measured** (`VIBE_TEST_POLICE_VOICE` + `VIBE_LOG_WORLD_SOUND`, a shout at level 1.6, open ground; OUT = what the
  voice puts into each ear, RMS over 0.3 s, so it moves with the words):
  | distance | gain | low-pass | OUT |
  |---|---|---|---|
  | 5 m | 1.11 | 6.9 kHz | -17 .. -25 dBFS |
  | 30 m | 0.23 | 4.0 kHz | -30 .. -34 dBFS |
  | 60 m | 0.10 | 2.7 kHz | -36 .. -41 dBFS |
  | 17.9 m, crouched 2.5 m behind a parked car | 0.375 (free: 0.40) | 5.0 kHz (free: 5.0) | -28 .. -34 dBFS |
  The car takes 0.5 dB and no highs (`between 0.08`): the engine's occlusion (`sound_occlusion.h`) has a car as almost
  nothing when the listener stands - it is the same for every sound and was not changed here. Doppler 1.000 throughout.
- **The network**: the host tells the clients each line that begins as an `Event::NpcFire` WITHOUT a way (b = 0; such a
  shot was dropped before, so an older client ignores it): `to` = the officer's view, `a` = voice, group, recording,
  `v` = seconds from now. No new event kind, no protocol change. A client plays what it is told (`police_voice::heard`).
- **Hooks**: `VIBE_LOG_POLICE_VOICE=1` (every line: who, voice, words, distance), `VIBE_NO_POLICE_VOICE=1`,
  `VIBE_TEST_POLICE_VOICE=<frame>,<m>[:<m>..][,<group>]` (a line every 3 s from a fixed place <m> ahead of the listener;
  negative: from behind the nearest car on his level).
- **Not done / weak**: nobody has listened to the lines in the game - they were checked by length and level only, and
  whether every "shouted" line really sounds shouted is the speech model's word. The moments were not seen in a live
  hunt (the owner was playing: two hidden runs with the test hook only), so their timing against the pistol and the HUD
  notices is untried. No mouth movement (an officer's face has no curve baked: the talk's face baker would do it, 144
  lines at ~5 s each). "Unit responding" and "He's in the vehicle" are not in the set. Soldiers say nothing. The radio
  copy is only for the two calm groups.

## The reload's phases, rifle and pistol (2026-12-13, agent "reload")
One support-hand path for every gun (`character_animator.cpp` arms(), "THE RELOAD"): to the magazine and strip it, to the
belt pouch for a fresh one, seat it, slap the bolt (a long gun), back on the gun. Its phases are the weapon's
(`WeaponDef::reload_mag_out`, `_grab`, `_fetch`, `_mag_in`, `_chamber`: fractions of `reload_time`, now 2.3 s for a rifle);
the game follows them with `CharacterAnimator::reload_phase()` / `reload_progress()` or schedules on `reload_times()`;
`magazine_in_hand()` only from the pouch to the seat. Where the hand goes on each long gun: `reload_points` (measured from
the models). Written for the game side: `docs/animation/reload.md`. Tests `[reload]`; sheets `vibe_animaimgrid reload`.

## The pistol in the hands: arms over a clip, a pistol aim grid, draw / holster / reload (2026-12-13, agent "pistol")
The three gaps the police round left for the animation code (above, "For the animation owner"). All of it measured offline
(`vibe_animaimgrid pistol`), numbers and rules in `docs/animation/aim_grid.md` "The pistol".
- **Root cause of the floating pistol under a clip**: `CharacterAnimator::update` ran the weapon chain (`upper_body`,
  `arms`) in the locomotion branch only; the action-clip branch made the whole pose and no weapon frame.
  `CharacterAnimationInput::arms_over_clip` runs the chain over the clip (`aim_spread(in, on_clip)` + `arms()`): wrist to
  grip with a walk / idle loop 1.2 - 2.1 m -> the same as without a clip (0.095 m on the canonical skeleton, about 0.07 on
  the builds). `npc_world.cpp`: the "no clip for a body with a gun" rule is gone - an armed person keeps his loop; only
  the layer clip and the fidgets stay off.
- **`anim/pistol_hold.h`** `pistol::def(muzzle)`: the service pistol's `WeaponDef` for the game, the tool and the tests
  (`tps.cpp held_pistol_def` is no longer called - remove it when tps.cpp is free). Low ready further out
  (elbows 131 / 118 degrees, was 80, 24 degrees past the limits), `eye_relief` 0.54.
- **The aim grid by weapon class** (`anim/aim_grid.h aimgrid::Class`, `aim_grid_pistol_data.inc`, `tools/anim/aim_grid.py
  --class pistol`): the pistol's nine poses, selected by `WeaponDef::stock`. Any animator given a pistol takes it (the
  player has no pistol weapon). `arms()`: a stockless gun stays on the eye's line and slides back along it to the arms'
  reach (e2); barrel on the point <= 0.07 degrees, the joint limits take 0 in all nine cells.
- **Draw / holster / reload**: `WeaponDef::holster` + `CharacterAnimationInput::holstered`, `draw_weight()`; the reload by
  the existing `reload_seq` / `reloading`. `npc_world.cpp`: 0.75 s of holstering after the pistol leaves the hands;
  `wanted_world.cpp wanted_npc_reload(view)` (the host's) starts the reload motion. Nothing replicated: no protocol change.
- `arms()`' new blocks are out of line (`out_of_line`, as `engine/fn_part.h`).
- Tests `[pistol]`; pictures `build/trshot/pistol_*.png`.

## Bullet impacts

`player/combat.cpp` uses one projected mark per impact. The shot direction sets its long axis. Pistol shots and pellets leave smaller holes. The terrain projection accounts for close ground relief.

At close range each round checks the segment from the eye to the front of its initial collision shape. A static wall in that space uses the straight segment tests so closer targets can still intercept the round. Other rifle rounds keep their usual flight.

When a nearby impact needs depth, the GPU can process the entire screen in batches of 8,192 tiles. The batches share the same pixel buffer. This keeps the lower edge of a close-up intact when the projection fills a high-resolution view.

[Wall projection](../../src/engine/wall_impact.h) follows the shot from the collision plane onto the visible facade. The fire station tower's brick ribs extend 14 cm beyond its collision box. The projection reaches up to 25 cm outward, with a 46 cm limit on lateral travel and a 9.5 cm limit into the wall. It leaves the original radius and facing intact. Moving parts use their own projection bounds. Both the tiled and fallback renderers undo the slant before shading the hole.

The [impact shader](../../shaders/bullet_mark.glsl) traces the view ray down a broken rim, through the throat and onto the recessed floor. A metal lip folds up above a shallow dent. Wood has a deeper bore and splintered edges. Concrete sheds chips and develops radiating cracks. Loose ground piles up around a shallower crater. The same height profile gives the lighting normal and the depth along the ray. Overlapping holes use the deepest cut. Depth fades in as the projected mark radius grows from 4 to 14 pixels.

The [decal pass](../../src/engine/vk_engine/render/gpu_decals.cpp) attaches the depth buffer only when a nearby impact can be visible. The scratch buffer reserves 8 MiB for depth. Unchanged pixels retain the original depth. The non-deferred fallback draws the same view-dependent cut in colour only. `VIBE_LOG_DECALS=1` reports the deepest visible recess along the camera ray in millimetres. This is a rendering effect. Collision and the back face stay intact. The range cards, breakable glass, voxel destruction and vehicle dents have their own damage models.

`car_shot.cpp` traces painted panels in the local frame of each drawn part, including doors. Models share the original triangles, grouped into blocks of 32 for rejection in `engine/car_panel_hit.h`. The collision check uses the projectile tip and a small allowance for the gap to the paint. The glass and occupant tests run up to the nearest panel. Wheel tests use finite cylinders. Severely crumpled panels can move away from the original triangles.

Static impacts stay in the GPU ring for up to 90 seconds. Moving props and vehicle parts have 192 reusable slots before the ring. Panel marks follow the draw transform for up to five minutes and clear on repair or reassignment. `VIBE_LOG_BOLT=1` logs the material and panel. The `gunfx` tests cover the segment, wheel and mark transforms.

## Gunfire's look and reloading (2026-12-13, agent "gunfx")

The owner: "Improve shooting visuals. Tracers, flash etc.", then "Reloading", then "the bouncing of bullets not very realistic.
also tracer like it was is too thick. and not realistic". Rules and numbers: `engine/gun_fx.h` (header only, tests
`tests/test_gun_fx.cpp`, tag `[gunfx]`); the engine's side: `vk_engine/player/gun_fx.cpp` behind `gun_fx_api.h` (free
functions over one file-local state - no member of VulkanEngine). All of it is local cosmetics made from the shots every
machine already replays: no new wire data, no protocol change. `VIBE_GUNFX_OLD=1`: everything below off (as it was).

- **What existed before**: rifle rounds are Jolt bodies with a warm glow strip each (fx.cpp); the laser a hitscan beam; one
  muzzle light for the player only, at the eye (the UBO `muzzle_pos` slot); the player's flash an emissive cube + cylinder on
  the viewmodel (props.cpp); NPC flashes a billboard + segment (wanted_world.cpp `add_flash`); impact sparks / earth chips
  + dust as GPU particles; bullet-hole + scorch GPU decals (capped ring); a recoil kick (game/aim_spread ViewRecoil); a
  cosmetic R reload (the animator's `reload_seq`) with no ammunition and cut short by any shot.
- **Muzzle flash** (every shot: the player in first / third person, other players, armed NPCs - wanted_world.cpp makes the
  NPC's at his own gun's tip, pistol or rifle): `Style` per gun class - core disc + soft halo, rays at right angles to the
  barrel (a star from in front, side ports), a tongue along the shot; random turn / size / stretch; 2-3 frames
  (`life_s`), HDR, drawn with the FX pass's flash / glow ribbons (no new shader). The player's own in first person is kept
  in the view's frame (follows the gun) at 0.6 x size. The old cube flash and the UBO muzzle light are off with it.
- **The flash is torn gas, the smoke a wisp (2027-01-01)**: round discs and straight rays bloomed into a yellow ball, and the GPU dust
  puff after each shot was a row of round yellow discs. A gun with `Style::gas` (all but the laser and a strike) draws `fx_ribbon.frag`
  kind 20 instead: a burst seen from in front, a tongue along the shot and jets at right angles, their edges torn by noise, white inside,
  orange outside, another shape every shot. After it one wisp a shot (kind 21, `gunfx_wisps`, a ring of 40): blown out along the shot,
  slowed, rising, thinning, pulled into threads; lit by the sun and the sky, within `kSmokeNearM`.
- A shot of the player filmed by a camera that is not his eye (a film, a story) starts at his gun, not before that lens.
- **Muzzle light**: each live flash adds a warm light to the frame's light list (`gunfx_lights` before `light_list_fill`),
  reach 5.5-9 m, falling with the flash; LIGHT SPRITES (no shadow ray). `VIBE_GUNFX_SHADOW=<n>` gives the nearest n a shadow
  ray (40 m) - off by default: cheaper, and a test showed a magenta wash on the forecourt canopy at some shots (it shows
  far more often with `VIBE_GUNFX_OLD=1`, so it predates this work; cause not found). FOUND (same day): descriptors.cpp lit every projectile with the laser bolt's magenta light (12 m, 3.2, shadowed) - rifle rounds too; now a rifle round lights only as a tracer, faint and warm.
- **Tracers** (fx.cpp, rifle rounds): only every 4th rifle round is a tracer (`tracer_every`; `Cadence` per shooter
  key), pistols and shotguns none; a thin orange-red streak of speed x 1/125 s (0.8 - 7 m), no wider than 2.5 render pixels
  however near, nothing within 2 m of the muzzle, fainter with distance (1 / (1 + d / 250 m)). The laser's beam is as it was.
  The afterglow of a round's path (`tracer_segs_`) is a thread too (at most 1.1 px to a side), and its last metres up to the strike are
  warm like the rest: until 2027-01-01 they missed the rifle mark and were drawn wide, in the laser's pink.
- **No bouncing rounds** (combat.cpp update_projectiles): a strike is a turn of more than 4 degrees since the LAST update
  (`Projectile::last_vel`), not 25 degrees from the muzzle's line - a round met at a shallow angle no longer flies on off
  the physics like a ball. A ricochet is cosmetic: a grazing strike (under 15 degrees, `gunfx::ricochets`) on stone or
  metal throws one fast faint spark streak off at a low angle and plays the passing-round whiz (BulletPass3) quietly.
  GPU sparks and chips bounce less (gpu_particles.comp `kElast` sparks 0.38 -> 0.15, debris 0.22 -> 0.15, sparks' friction
  0.3 -> 0.5): they skid and die. This changes every effect's sparks and chips (explosions too).
- **Impacts** (`gunfx_impact`, from the hard-surface branch): a short flash (stone, metal x 1.3), stone chips + a small
  dust puff (lit by the scene, ~0.25 m - the GPU dust grows 0.4 m/s at birth), wood splinters, a wisp off metal. Earth,
  water, glass, people keep their own effects (a car: `car_shot.cpp`, 2027-01-01). Decals: the existing capped ring (unchanged).
- **Rook double barrel**. Press `5` or cycle past the pistol. One click fires both barrels,
  with one recoil impulse and twelve independent trajectories. The arcs around the dot project
  the spread cone. After 215 ms the gun breaks open for a 1.76 s reload. Switching weapons
  interrupts it. Both shells must be seated and the action locked before the gun is loaded.
  - `tools/weapons/make_rook.py` exports `assets/rook.glb`. The trigger hand is the origin.
    Material prefixes F, B, L and S identify the frame, barrels, lever and shell.
  - `src/game/break_action.h` drives the moving chambers, ejectors, support hand and sights.
    `src/anim/rook_hold.h` sets up the grips. The two empty hulls leave the open breech
    together and bounce independently. The four mechanical sounds follow the reload phases.
  - The internal slot is 4. In multiplayer, the low two weapon bits are zero for the Rook
    and Fire has value 2. A single event produces the pattern on each peer.
  - Use `VIBE_TEST_WEAPON=5` and `VIBE_TEST_PLAY=112:F;113:-` with `VIBE_TEST_RELOAD_SHOTS`
    to capture the motion. The `[rook]` tests exercise the rig in both views and the gun effects.
- **Casings**. Each nearby rifle or pistol shot ejects a brass mesh. `gunfx::bit_step` drives its flight,
  landing and bounce. Inside 18 m, `WorldSound::casing` plays a spatial contact at the impact point.
  The six mono files `assets/sounds/casing_1.wav` through `casing_6.wav` are edited Higgsfield Mirelo
  foley at 48 kHz. Keep them separate from the gunshot synthesis pass. `casing_audio::Bank` shuffles
  the contacts, softens rapid hits and allows a quieter rebound when the mix has space.
  Use `VIBE_LOG_GUNSFX=1` to trace the selected clip, distance and gain.
  **Muzzle smoke**: a faint puff per shot within 70 m.
- **Feel**: per shot of the player, `view_shake_add(0.07 rifle / 0.04 laser, -dir)` (scaled by camera_shake); weapon
  model kick: the existing recoil timers (no animator change).
- **Reloading**: the player's rifle magazine is counted (`gunfx::Ammo`, 30; the laser is not); no shot while a reload
  runs; an empty magazine reloads at the trigger; R with a full magazine does nothing. The motion is the animator's: R and
  the auto reload increment `body_reload_seq_` (its `reload_seq`), its `WeaponDef::reload_time` gives the length; our steps
  are the animator's phase ends (`reload_step_at`, rifle / pistol, docs/animation/reload.md: magazine dropped at the end of MagOut 0.18 / 0.20, pouch `reload_pouch.wav` at the grab 0.42 / 0.50, click at the end of MagIn 0.68 / 0.88, bolt at the end of Chamber 0.84 / 0.96, full at the end) - the same fractions of reload_time (rifle 2.3 s, pistol 2.2 s) the animator uses. A reload broken off (weapon change, holster) before the bolt leaves
  the magazine as it was. Each weapon has four mono 48 kHz clips edited from Higgsfield Mirelo foley.
  `gunfx::reload_clips` lists the rifle files (`assets/sounds/reload_*.wav`) followed by the pistol
  files (`reload_pistol_*.wav`). Both use the same phase order. The pistol magazine click lasts
  149 ms so it clears the slide release 176 ms later. `VIBE_LOG_GUNFX=1` logs the clip and elapsed
  time. Use `L` in a `VIBE_TEST_PLAY` sequence after firing to test the normal reload input.
  The old magazine drops as a dark mesh at
  the well (in the gun's frame: muzzle + (0, -0.09, 0.42)). HUD: rounds / magazine bottom right, "RELOADING", "PRESS R"
  (ui_gamehud.cpp). Officers: their host-side reload (kPistolMag, kReloadS, replicated since protocol 60) now also drops a
  magazine and plays the steps within 40 m, on host and clients.
- **Cost** (1280 x 720, render scale 0.5, one officer firing at 20 m + the player, same scripted view with
  `VIBE_GUNFX_OLD=1` and without): fx 0.06-0.07 ms both, deferred lighting 0.24-0.43 ms both - no difference above the
  noise. A heavy firefight with several officers was not staged (the test hook brings one unit).
- **Hooks**: `VIBE_GUNFX_OLD=1`, `VIBE_LOG_GUNFX=1` (flashes, shots, strikes, reloads), `VIBE_GUNFX_SHADOW=<n>`.
- **Open**: impact material is mostly "stone" (the physics gives no material; wood / metal only where a caller sets it);
  the dropped magazine and casings are particles (a quad), not models; no tinkle sound per surface; the near-miss whip is
  the existing passby sound only (no extra streak); the NPC flash for soldiers uses the rifle style.

## A shot at somebody under the crosshair (2026-12-24)

- `person_aim` (`people/npc_hits.cpp`) says whom a line meets first, against the drawn pose, with nothing solid before them. `shot_aim` (`player/tps.cpp`) asks it from the camera, so in third person a shot goes to that person and not to the wall behind them.
- `spread_shot_dir` gives such a shot no cone up to 30 m, the whole cone from 60 m (`game/aim_spread.h` `on_person`). A line that passes within 3 cm of a part is drawn onto it (`game/body_hit.h` `Shape::aim`).
- A bullet with somebody in its way within 80 m is settled at once along its line. A body of the physics could meet a wall and come back within one frame, and was then tested along the wrong line. The shooter's own sideways speed is no longer added to a bullet.
- Test: `VIBE_TEST_NPC_SHOOT=<frame>,3,<1 strafe + 2 from 9 m on>` with `VIBE_LOG_NPC=1`: ten shots with the crosshair on heads. 10 of 10 landed on a head in first person at 4 - 6 m and in third person at 9 - 10 m.
