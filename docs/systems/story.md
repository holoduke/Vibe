# Story

[Architecture overview](../ARCHITECTURE.md)

## Laura's face half a second shorter, the next shot loaded beside this one (2026-12-26, night)

The owner: "shot of Laura's face slightly too long". The flash and the shot are at 54.1, the black and the view from above at 54.25; that view is half a second longer and nothing after it moved.

The owner: "still a bit of popping in at some scenes ... we need some preload". Before a far cut the streams used to load round the next shot's lens INSTEAD of this one (`StoryState::lead`, 2026-12-13), and this shot's rocks went out in its last seconds. Now they load round both: loading-and-streaming.md "Cinematic scenes".

## The night 3 seconds sooner, no scream (2026-12-26, evening)

The owner: "remove the scream sound", "start the Laura scene 3 seconds sooner". The shot of Ritler looking up on the pavement is out and the look up the tower is a little shorter, so the white-out comes at 47.6 s and the night at 48.0 s. She turns at 52.75; the flash and the shot were at 54.6. The view from above stays two seconds longer and the morning is back at 62.3 s, so everything after it, the voice and the score are where they were.

The film camera (`engine/film_cam.h`) can also ride with a police car: mode `c`, with `VIBE_TEST_SIREN=1`.

## The lizard close up in the morning light (2026-12-26, later)

The owner: "too dark, and too far away from the salamander; the idea is correct".

- The same one shot, now 30 cm from the lizard's head (45 to 69 mm, f/16), a hand's breadth lower, at nine in the morning with the sun 28 degrees up behind the lens. The bus comes up the road over its back; the focus goes to it when the lizard is gone.
- **A focus nearer than half a metre** works since then: `dof_pre.comp` held every focus at 0.5 m or more, so whatever a close-up asked for, the head was soft. The autofocus of play keeps that limit.
- `VIBE_STORY_SHOTS=<s,s,..>` makes pictures of these seconds; `tools/video/capture.sh` with `VIBE_STORY_FILM` a film.

A focus pull between two keys runs evenly in 1 / distance (`camera_at`, story_seq.h), as a focus ring turns: in metres a pull from 0.27 m to a bus at 90 m was over in two pictures. The close-up stands at f/36: at f/16 and a quarter of a metre only a centimetre of the animal was sharp.

## The intro's opening and the night at the castle, again (2026-12-26)

The owner: "make one shot. Salamander comes. Bus comes. Salamander goes away. Camera focuses on the bus", "don't let the salamander make that sound", "the killing scene's shots are too quick".

- **One shot from the start to the cut into the bus** (0 - 15.8 s). The lens stands at the stone's north end and looks south down the road. The lizard comes up over the far end, walks up, hears the bus behind it and is gone; the focus goes to the bus, which grows and passes the lens at 15.25 s. That bus is an actor of its own, `busa`; the one the people sit in (`bus`) starts at 15.8 s where it was before.
- **Sound**: `morning_air.ogg`, one passing bus (`bus_pass.ogg`, its loudest moment 5.0 s in) and a little grit under the lizard's feet (`grit.ogg`). The title fades in; it is no longer typed, because the key clicks read as the animal's.
- **The night** (48.0 - 62.3 s) is three shots: she walks to her car; the lens follows her, she turns round, a white flash, a shot; black for a second; then from straight above, turning and rising, she lies beside her car in the dark. No killer, no wound.
- **New acts for a `passenger`**: `lie <place> [yaw <deg>]` (on the ground, still, eyes shut: `npc::View::still`) and `scared` (the faces of `npc::Mood::Flee`).

## The lizard's body and the flashback (2026-12-23)

This replaces the older notes below where they speak of twelve rigid parts and of feet that do not plant.

- The lizard has 22 parts. Each leg is an upper leg, a shin and a foot; each eye has a lid.
- **Its skin is one piece** (the same evening). Head, trunk and five tail parts share their rings at the cuts. Every frame `lizard_skin` (`levels/city/code/story_lizard.h`) moves each vertex with its station along the animal, and mixes the frames of both sides near a joint. `levels/city/code/lizard_skin.cpp` writes the result into one of six buffer sets in a submit of its own; rays use the newest set that is built. Each part runs 1.2 mm on under the next (a hem), because at world coordinates of a kilometre the parts' places are rounded to a tenth of a millimetre and light came through the cut. It also pumps its throat.
- The feet stand still (`feet_step`). A foot is placed, the body moves over it, and the foot swings to its next place. A lizard often freezes in the middle of a step, and so does this one. It breathes, blinks, tilts its head and lies down when it stops.
- **The flashback has no body under a sheet** (2026-12-23). Laura walks to her car in the rain, lightning shows a figure beyond it, the shots follow as before, and the last picture is her identity tags on the wet ground.
- **A cut waits for the grass** (`story_cut_now`, `wv_nf_poll`): the ground map for the grass used to land three frames after a cut to a far place. In a scene the wild plants also stand twice as far out, and motion blur is off in a cut's first frame.
- **The bag** (`engine/carry_bag.h`): the arm hangs, the bag rests against the leg and tips out over it (`kMaxOut`), and it swings and turns less.
- Rebuild the parts with `tools/story/make_lizard.py`. `LIZ_QUICK=1 LIZ_NO_TEX=1` leaves the textures alone.
- After the wide shot of the car park come short cuts of what happened there (54.3 to 57.75 s). They show Laura from behind and turning, a pair of black shoes, a man in plain black cropped below the head, a white flash, the lens falling to the asphalt and the shoes walking away. The other person's face never comes into the frame and there is no blood. Keep it that way when you change a camera.
- New words in a `.seq` file: `roll <deg>` on a camera key tilts the lens, `act <t> show <0|1>` makes an actor or prop appear or vanish, and `cast woman|man <n>` picks the actor's person of that look. Without `cast` the person depends on the actor's place in the list.

## Business hotel arrival

The intro hands control back in the apartment. Leaving either lift after a descent from floor 33 starts levels/city/story/general.seq once. The gate in levels/city/code/hotel_arrival.h reads the actual lift state. Finishing or skipping the scene places Ritler outside on the hotel entrance runner, facing the forecourt. Ritler?s Gideon narration is in general_voice.ogg. Run the story and tower tests after changing the ride or handover.

## Story and cutscenes (2026-12-10, agent "intro")

The story mode's scenes are plain-text timelines, played by one small sequencer. The first is the intro's road scene:
`levels/city/story/intro.seq` - the access road between the power station and the airbase, a lizard on a stone, the bus
rushing past, a drone shot after it. Start it with `VIBE_STORY=intro` or the main menu's STORY MODE (it starts the story - the intro, for now; the game's own start stays free play).

- **Files.** Grammar, parse and every rule without the engine: `game/story_seq.h` (the camera between keys, letterbox,
  fades, cards, rails, the lens). The lizard's acts and pose: `levels/city/code/story_lizard.h`. The engine side: `levels/city/code/story.cpp`,
  state `levels/city/code/story_state.h`. Tests: `tests/test_story.cpp` `[story]` (it also reads `intro.seq`: a scene with a mistake fails it).
  The lizard and its stone: `tools/story/make_lizard.py` -> `levels/city/story/lizard/*.mesh` (twelve rigid parts, each about its
  joint; materials `l_*` in `rocket.cpp` kMats). The score: `levels/city/story/intro_score.ogg` (generated, instrumental, 90 s).
- **The format** (`story_seq.h` has it in full): one statement a line, `#` comments, times in seconds.
  `scene`, `length`, `end`; `anchor x z heading` (the scene's frame: every place is *right up forward* metres in it, and
  *up is above the ground as drawn there* - a scene moved to another road is one line); a place may be `@actor r u f`, in an
  actor's own frame at that moment. `env hour .. sun <elev> <azimuth from the anchor's forward> clouds .. haze .. dry`;
  `look <key> <value>..` (the camera profile: `motion_blur`, `blur_reach`, `flare`, `sun_glare`, `glare`, `grain`, `vignette`,
  `shafts`, `bloom`, `exposure`, `fog`, `dust`); `letterbox t aspect|off [fade]`; `fade t s black|white|r,g,b in|out|flash`;
  `card t0 t1 fade [typed <chars/s>] text..`; `shot t [smooth] [handheld k]` followed by `key t pos <place> look <place> [mm] [focus m|@actor]
  [fstop]`; `music t file [vol] [fade]`, `music_stop t [fade]`, `sound t file [at <place> | follow @actor] [vol] [loop] [until t]`;
  `actor name kind [at] [yaw] [path <place>..] [road id lane from to] [speed] [start]` (kinds `bus`, `lizard`, `stone`, the seated `player` and `passenger` with `look <n>`) with `act t what [numbers]` lines.
- **Rules.**
  - *The camera*: a shot is a cut (the history of TAA / the upscaler is dropped: `prev_view_proj_valid_`); its keys are a
    Catmull-Rom through the keys' places *resolved at the current time* (a key on `@bus` moves with the bus, so a camera eases
    from a fixed place onto a moving one); `smooth` eases the whole move in and out. `mm` is a full-frame focal length on a
    36 mm wide picture (the HORIZONTAL view is fixed, the letterbox only crops). `fstop` > 0 gives a thin lens's depth of
    field (`coc_inf_share`): the blur grows with the lens and the aperture as a real one's; the gather's reach is capped at
    16 half-size pixels at 1080 lines - beyond that the far land is equally soft, as a long lens wide open looks anyway.
  - *The player* is carried with the camera in free flight, unseen (body off, `HudMode::Cutscene`): the world streams, the
    ear hears and the LODs choose from where the camera is. His keys are off; Esc / pad Start / pad B skip (an edge: a key
    held at the start does not). At the end he is put back where he was, with his settings: the light, weather, season
    and look are the scene's while it plays (forced after `apply_environment` by `story_env`), and **nothing of it is saved**
    (`maybe_autosave_settings` waits while a scene plays; `story_stop` restores `rt_` and sets `env_->applied = false` so the
    clock's driver recomputes from his own values).
  - *Actors*: `bus` on rails (`path` or, better, `road <id> <lane> <from> <to>`: the network's own centre line, a lane's
    width to the right of the way it goes) is handed to `bus_place` as one more bus view, so it is the shuttle bus's model
    with its wheels, its tilt on the ground and its engine sound with Doppler; the traffic keeps clear of it
    (`story_obstacles`). `lizard` and `stone` are props drawn by `story_parts` (after the bus: moving parts, no cached
    shadow). The lizard stands on the stone's top inside its footprint and on the ground (as drawn) outside it.
  - *Sound*: `music` is played as it is - stereo, unplaced, streamed - through `AudioEngine::music_start/volume/stop`
    (new; fades by miniaudio). A placed `sound` is one of the game's clips by its file's stem (`bird_4`, `tyre_roll`) through
    the spatialiser (Doppler for `follow`); any other file plays unplaced.
  - *Timing*: four seconds of black before the clock runs (`kPreroll`, the place streams in); the clock is the frame's time.
    `VIBE_STORY_AT=<s>` starts a scene that far in (actors stepped there) for a look at one moment.
- **Adding a scene** (the bus interior, the flashback): a new `.seq` in `levels/city/story/` (chained from the one before when the story goes on) and,
  when it needs one, a new actor kind in `story.cpp` (`kind_of`, `story_actors`, `story_props_*`). A flashback's cut is a
  `fade t 0.4 white flash` and a `sound`; a scene at night is `env hour 23 ...`.
- **A typed title (2026-12-11)**: `card .. typed <chars/s>` shows the card as if typed - letter by letter behind a cursor (a bar, solid while keys come, blinking at 1.06 s once they stop), an uneven hand (`story_seq.h typed_times`: each key 0.6 .. 1.4 of the beat by a fixed hash of its place, a little longer before a capital, 0.38 s after a number ends and 0.32 s after a dash; the cursor alone for the first 0.5 s), the card there at once (0.2 s) and gone by its fade. Each letter plays a key click, unplaced, quiet under the score (`story_tick`, through `music_start`, let go after 0.3 s): four keys and the space bar, SYNTHESISED by `perl tools/story/make_keys.pl` -> `levels/city/story/keys/key_1..4.wav`, `space.wav` (filtered noise and damped sines: the cap bottoming, the plastic's ring, the board's thump, the spring's tick; the space bar lower with its stabiliser's rattle). The intro's title "December 2026 - North West Island": `card 2.2 9.4 1.3 typed 15` - all of it there by 5.5 s, read until the fade at 8.1. Tests `[story]`.
- **Hooks**: `VIBE_STORY=<scene>[:<frame>]`, `VIBE_STORY_AT=<s>`, `VIBE_LOG_STORY=1`; `VIBE_AUDIO_RECORD=<file.wav>` writes the game's whole mix to a file as it plays (a video's soundtrack: the log's "[story] the clock starts: ... audio frame N" says where in it the scene begins - frames from a `--screenshot-burst` run are not in real time, so the sound is taken from a second, real-time run).
- **Menu**: STORY MODE on the pause menu's Main page (under RESUME) starts the story (`story_start("intro")`); the game's own start is free play as before. At a scene's end the player plays on where he was. (2026-12-11: the game has no start screen of its own - the loading screen goes straight into free play, and this Main page is its one main menu; STORY MODE is there.)
- **Second pass (2026-12-11, agent "intro2")** - what a viewer noticed first, each with its cause:
  - *The lizard* is a sand lizard of 28 cm with volume: a thick neck, a broad low belly half a centimetre off the stone, the
    tail tapering over 17 cm in FIVE segments (`tail1..tail5`), short splayed legs with the elbow and knee bent, five toes
    with claws, an eye in a scaly lid under a brow, a lip line, nostrils, ears (`make_lizard.py`: lofts through Catmull-Rom
    sections with their own normals and a uv for the skin). No texture slot: `shaders/skin_finish.glsl` (texture index
    -34 skin, -35 eye, -36 the stone) works the scales out from the uv - u the way round the body, v metres along it -
    granular on the back, plates on the belly, rings on the tail, shields on the head; a dome per scale bent into the
    normal from the surface's own derivatives; a sandy back with ragged dark blotches, olive-grey mottled flanks, a paler
    belly; a glossy eye with a golden iris. The motion (`story_lizard.h`): head turns that SNAP (`liz_snap`: most of the turn
    at once, a hair over) and hold dead still, walks in bursts (0.28 s going, 0.22 s still), `bob <n> <s>` push-ups (the
    chest up on straightened front legs), the dart's tail swinging wide and coming round (each segment's heading follows
    the one before with its own lag, `tail_yaw`); tests `[story]`.
  - *The stone* is a worn field stone (a lumped superellipsoid with soft break planes, its top flatter where the lizard
    lies) with a granite face, grains, pits and lichen from its place in the world (-36). Backlit by the low sun it was
    a dark lump: `look fill <k>` lights it as a film set's bounce card would - a soft light sprite from the camera's
    side, 3 m of reach, no shadow ray, on while the camera is within 6 m of the stone (`story_lights_add`, called from
    `lights.cpp light_list_gather` before its night test). In passing: a talk's key and fill and the beach bar's lamps
    had slid inside the reversing lamps' block of the cars there (added only while some car backed) - moved out.
  - *Depth of field* (`dof_gather.comp`, `dof_comb.comp`, `post_fx.cpp`): the stripes and the "grass that stays sharp"
    were two things. (1) 43 taps on three rings at the story's 12 half pixels sampled grass in the same sparse pattern
    at every pixel: now 64 taps on a golden-angle spiral turned per pixel, and a tent over the half picture where the blur
    is wide. (2) compose lays its fog, haze and sky on the picture AFTER the post colour, by the scene's depth and the
    colour's alpha (the sky's coverage): with the sharp ones every blade the lens had blurred came back as a crisp
    silhouette of fog. The coverage and the depth now go with the colour - `dof_pre` writes them at half size
    (`dof_haux`), the gather blurs them with the far and near fields (`dof_blur.a`, `dof_dz`), `dof_comb` writes the alpha
    and a full-size `post_dz`, and compose reads `post_dz` through its own copy of its set (`compose_sets_dof`) on a frame
    the lens ran - only where the sky is already in the colour (DLSS, FSR; the plain path puts the sky in by the depth
    itself and keeps the sharp one). The circle's reach is 16 half pixels at 1080 lines. `VIBE_DOF_DEBUG=1`: the circles
    as colours (red far, green near, blue the near field's cover).
  - *The low sun* (2.6 degrees made the road vanish): the small casters' shadow map (`clutter_shadow.cpp`, turf in its 16 m
    near map) laid the whole road in turf shadow - dark and green-brown with bounce - and `VIBE_NO_GRASS_SHADOW=1` brought
    it back. A turf blade's shadow at a grazing sun runs twenty times its height, far past what a map of centimetre
    blades resolves: the map's occlusion fades out between 4.3 and 2.6 degrees, the rule the ground's own blade shadows
    already kept (`grass_blade_shadow`: none under L.y 0.05) - `deferred_lighting.frag` (both of its blocks) and
    `terrain_rm_main_light.glsl`. The sun's disc: the froxel haze, one medium to its far end, took the low disc whole;
    `look sun_disc <k>` gives that share of the disc's light back after the haze in compose (`lfx.moon_misc.z`,
    `story_sun_disc`), reddened by the air's own transmittance, its limb darkened.
  - *The season of `env ... dry`* is summer without its rain (it was autumn: an orange bush was the "blob" beside the
    drone's road), set ONCE at the start: held against the clock's season every frame it jittered by a step a frame,
    and the drone's road went missing from the ground drawn from the air.
  - *The dust* is a thin pale cloud that thins out (13 % puffs, 3.6 s, greyer); *the road* reads dry: `road_sheen.glsl`'s
    sky term goes with the surface's smoothness (the masking of a rough surface's grazing reflection), for all roads.
  - Not done: the lizard is rigid parts (no skinning); its feet do not plant during a walk (the stride is short and fast).
- **The bay through the bus's window (2026-12-23)** - the owner: "you see the shore through the foliage ... the mist causing ugly edges on the foliage". Neither was the mist. (1) `glass.frag`: from inside the bus its panes mirrored whatever faces of the seats and riders the screen held, as pale hard-edged patches over sea and bushes; they mirror the even, dim cabin now (`grass_params.y` 2, `fx.cpp`). (2) `mblur.comp`: only tufts (material 2) had the short shutter of thin plants; a flowering shrub was smeared at full length and the surf showed through it. Every leaf has it now (the leaf flag in the second material buffer). (3) A streak over ~50 pixels takes up to ten taps each way, not four: rocks and posts were stippled.
- **Inside the moving bus (2026-12-12, agent "busin")** - pictures `build/trshot/busin_s0.png` .. `busin_s2.png`, `busin.png` (17, 19.5, 21.5, 22.8 s), the pose from the side and from above `busin_pose_side.png`, `busin_pose_top.png`; before: `intro3_18s.png`, `intro3_22s.png`.
  - *The smear and the hatching on the seats and the window post* (`npc_world.cpp npc_tick`): `npc_cars_place` stood there TWICE (two changes each added the call). Placed twice a frame, every bus's and NPC car's "last frame's place" (`xf_prev`) was this frame's: no motion of its own in its motion vectors - so a bus seen from inside while it drives was taken for the land rushing by: the motion blur streaked it, the upscaler found no history for it. Its wheels also turned twice as fast. One call now. This is for every bus and NPC car in the game, not only the scene's.
  - *Bounce light took the world's point for the surface's* (`deferred_lighting.frag`, `obj_moves`): its history looked up "where was this pixel" through `prev_vp x world position`, and the seats read and fed the bounce-light cache's cells of the road they passed through. A pixel whose motion vector disagrees with the world's reprojection by more than 1.5 pixels traces its own ray (as a person's), finds its history where the motion vector says it was, and takes only its own motion for the history's strictness; the screen-hit radiance lookup (`u_lp_prev_lit`) goes by the hit's motion vector too.
  - *Drawn relative to the eye* (`state/rel_view.h`; `props.cpp draw_viewmodel`, `player_body.cpp`, `castle_mesh.cpp`, `mesh_part_cull.cpp part_batch_draw`, `shaders/part_batch.glsl`): kilometres from the chart's middle "view-projection x model" is off by up to a millimetre, another way every frame while the thing moves - a pixel at a metre. A body's last-frame matrix was made that way while the body itself was drawn relative. Mesh parts with a transform of their own (bus, cars) are drawn as (projection x rotation) x (place - eye), and so is every such thing's last-frame side, from last frame's rotation and eye. A story scene's camera gives its eye exactly. Parts without a transform (the static world) are unchanged. (Which of these three did how much was not measured apart: with all three the grain on skin and cloth and the smear are gone under DLSS with Ray Reconstruction; a test build WITHOUT an upscaler still showed grain before the first fix.)
  - *The shots* (`intro.seq`): the wide one from the aisle's edge over the seats ahead - Ritler right of the middle looking out, his window and the bay to the left (looking back, the bus's right is the picture's left), 28 mm f/2.8, hand-held; the close one three-quarters from the window's side over the seat ahead, 50 mm f/2, hand-held.
  - *Ritler's seat*: `at @bus 0.82 1.06 0.66 yaw 14 gaze 58 -8`. At the seat's own point (0.85 / 0.6) his back lay IN the backrest and, turned 18 degrees, his right shin against the wall (the two pose pictures). A story seat has no backrest for the limb guard - the place is set by hand.
  - *The cabin's guide lights* (`rocket.cpp bus_place`): the bus's `g_neon_b` and `g_lcd` parts at 0.3 of the station signs' strength.
  - *A test build needs the upscaler*: a worktree has no `external/streamline` (not committed) - the build then has NO upscaler and its pictures are not what the owner sees. A junction to the main tree's folder and a touched `CMakeLists.txt` give it.
  - Not done: a pale fringe round the crowns of the trees in the windows is still there (not the haze by depth in `compose.frag` and not the lens blur's depth - both tried, no change; in the lit colour before them); the seats' white shells are bright in the sun; the hanging screen is a pale blue block behind his head in the close shot; his pose after the move was seen in the two shots only, not again from the side.
- **The drone shots (2026-12-12, agent "drone")** - the owner: "drone shots are not very beautiful". Before: shot 6 from
  110 m back and 30 m up with the bus 25 px tall in the middle, a dull hillside and a black rock filling the left; shot 7
  straight down from 110 m at a 2.4 degree sun - murky, no sky, the bus at the frame's top edge. Now (`intro.seq`): shot 6
  a chase at 45 mm, low behind and right of the bus, the bus held in the lower left third, the road a diagonal into the
  bend, the station and towers against the glow, the drone climbing 9 m; shot 7 at 50 mm from south of the north-shore
  road, the bus crossing left to right toward the station and into the sun's disc and its glitter on the sea as it fades.
  Rules learnt: (1) a drone's place goes in the STONE's frame (`@stone r u f`, a fixed actor: an absolute point) - a
  scene-frame place's up is over the ground below, and over water that is the sea bed; (2) a lens on `@bus <ahead>` swings
  with the bus's own turn in a bend (the motion blur smeared the whole picture) - pan over fixed points instead, or look at
  the bus itself on a straight. Pictures `build/trshot/drone_base/` (before), `build/trshot/drone_final/` (24, 26, 27.5,
  29.5, 32.1 s). Not done: the far grass reads as a furry carpet from the air; a dotted band of pale specks along the round
  water's shore (seen in the old shots, out of the new frames) is not found.
- **Third pass (2026-12-11, agent "intro3")** - the owner: "the drone shot make it fixed. maybe 2 different ones. also more in
  the morning. and add the shot inside as well"; and "the lizard doesn't cast or receive shadows, it floats a bit".
  - *The shots* (33.5 s): the low road shot and the lizard as before (0 - 15.8); INSIDE THE BUS along the bay's west shore,
    from the aisle a row ahead looking back across at Ritler by the right-hand window, the water passing behind him, three
    passengers in the rows behind (15.8 - 20.8); close on Ritler's face at the window (20.8 - 23.3); DRONE, locked, high
    behind the bus looking up the road - the bus going away toward the bend, the cooling towers, the sun's disc (23.3 -
    28.3, a 5 m glide); DRONE, locked, high over the bay's head looking down at the road round the bend - the bus crossing
    left to right (28.3 - 33.3, an 8 m glide along). ONE bus all through: at 24 m/s from chainage 151000 it is along the
    bay (s 151570 - 151750) for the inside shots and at the bend for the drones (the times are in intro.seq's head).
  - *Morning*: `env hour 6.2 sun 2.4` (was 6.6 / 2.8), haze 2.3, `look mist 2.6` (the mist on the water), `exposure -0.35`,
    `sun_glare 0.6`. Not lower than 2.4: under 2.3 degrees a level surface is past the lit pixels' N.L 0.04 (`dl_sun_trace`
    is not asked) - the stone's top went unlit. New look keys: `mist` (`rt_.lake_mist`), `fog_falloff`.
  - *Seated people*: actor kinds `player` (the player's OWN body - his model and outfit, posed by `update_player_body` with
    the seat's clips, `story_player_seat` / `seat_body.cpp`; drawn as a body seen from outside, `story_draw_body`, tps.cpp's
    way) and `passenger` (a person of the NPC world's kind, `Pose::Sit`, one more view after the world's own from
    `npc::kMaxViews` on - `story_people_views`, as the ambulances'; `look <n>` its clothes). A seat `at @bus r u f` and a
    camera key on `@bus` ride with the bus's frame AS DRAWN - `bus_body_frame` (rocket.cpp, tilted on its four wheels' ground),
    shared by `bus_place` and the story - so nothing inside moves against the bus. The bus's interior is the model's own
    (make_bus.py: six rows of 2 + 2 seats, poles, rails, light strips): seats at `kBusSeat`'s places, cushion 1.06 over the road.
  - (2026-12-14, agent "passenger"; the owner: "the person sitting behind Ritler has his arms moving very weirdly") A passenger
    RIDES: `npc::kStyleRider` (Sit style 7). As a plain seat (style 0) he got the plain seat's upper-body clips over the seat
    pose that puts his hands on his thighs - `sit_idle` (two in three) and, by 16 s turns, a stretch, a raised hand, a laugh, a
    doze, elbows to the knees - with fidgets at 1.0 (a hand to the hair, the neck): the clip pulled the arms up, the hand
    targets pulled them back. Riding (npc_world.cpp): no clip over the arms, the hands on the thighs, fidgets 0.25 (small
    shifts). Measured in the intro at 15 .. 28 s (AMD PC, `VIBE_LOG_SEATED=1`: every seated person within 8 m, once a second):
    before 3 of 5 passengers under `sit_idle`, all at fidgets 1.0; after none, 0.25. `VIBE_OLD_PASSENGERS=1`: as before.
  - *The bus's heading on its rails* (2026-12-14, agent "busfx"; the owner: "the outside world is moving very jittery"):
    the rails are a polyline with a corner every 4 m, and `rail_at`'s segment yaw turned the bus - and every camera key on
    `@bus` - by a step at each corner (measured with `VIBE_LOG_STORY=2` on the bay: 0 for nine frames, then 0.0085 rad in one,
    six times a second). The bus and the camera were on the same clock all along (one `story_tick`, the camera after the
    actors). Now `st::rail_heading` (story_seq.h): the line from the rear axle's point on the rails to the front axle's
    (+-3.8 m), continuous through the corners - largest step per frame 0.0010 rad, the same mean (test `[story]` "heading on
    its rails"). `VIBE_STORY_SEG_YAW=1`: the old heading.
  - *The bus's windows from inside* (fx.cpp): a rider's eye within a shuttle bus's box sees its glass as a car's from inside
    (glass.frag "IN A CAR": nearly clear) - the privacy tint (a sixth of the light) made the sea a dim grey; outside it stays.
  - *Grey rims round trees seen through any pane* (2026-12-14, agent "busfx"; the owner: "thick grey contours around trees
    against the sky", only through a window). Found by switching in one run of the intro (AMD PC, FSR): without the lens
    blur and without the motion blur the rims stayed; without the bus's glass they were gone. Cause (`glass_common.glsl
    glass_through_k`): the copy behind a pane holds the stand-in sky colour (`scene.sky_color`, deferred_lighting.frag) where
    the sky is, with its share in alpha; the sky fill makes that the real sky afterwards ONLY on pixels whose own depth is
    the sky (compose.frag `SKY_FILL` discards the rest - the pane writes no depth). The pane's bent, filtered look-up took
    some sky into pixels whose own depth is a tree: the stand-in stayed there as a pale grey rim, and the pane's alpha told
    compose the pixel was part sky. Now on such a pixel the stand-in's share is replaced by the pixel's own object and the
    pane passes on no sky. Every pane (glass.frag, glass_pane.frag). Cost: two texel reads per glass pixel. The earlier
    theories (the lens blur's depth, the local tone mapping made before the blurs) were tried on the RR path and changed
    nothing. Pictures: `build/trshot/busfx_glass_*`.
  - *The lizard's shadow*: (1) solid receivers at a grazing sun (`dl_vis.glsl dl_sun_trace`): the ray's clearance along the
    normal (3.5 cm at N.L 0.05) is a height it keeps over the surface all the way - over the 3 cm lizard; now 8 mm stay on
    the normal and the rest goes toward the sun (as the sun grazes, N.L under 0.35). (2) The ground (`terrain_raymarch.frag
    rm_rt_sun_shadow`): the ray began 10 cm toward the sun - past a small caster; near the eye 2.5 cm and 2 mm up (the
    terrain is not in those rays' mask). (3) `look fill` is a SHADOWED light now (`kVlShadow`): at a 2 - 3 degree sun the
    stone's lit side is the far one, the lizard's sun shadow falls where the lens cannot see it; the card's soft one lays it
    on the stone under and behind the lizard.
  - *The lizard on the surface* (`story_lizard.h liz_on_surface`, `story.cpp story_lizard_surface`): its model's origin is
    the foot plane (soles 0.2 - 0.3 mm over it, the belly 4.6 mm) - not the offset. It stood LEVEL at the height under its
    middle on an ellipsoid's guess of the stone: on the dome the feet, tail and head hung in the air. Now the stone's own
    triangles are a 1 cm height grid, the trunk lies on the plane through the four feet's heights (pitch, roll; never the
    belly in the surface) and every tail segment bends down onto the surface under its end. Tests `[story]`.
  - Not done: the feet still do not plant during a walk burst (IK on rigid legs); Ritler wears the MetaHuman's own outfit
    (no uniform, no name tag - the people session's); his head looks ahead, not out of the window (the seat's idle clip);
    the inside at 24 m/s shows the upscaler's grain on cloth and smear on the nearest seat backs; the bus's ceiling light
    strips are lit (emissive, no switch); an NPC shuttle bus on the same road shows far off in the lizard's close shot.

### The third lizard, its textures, the ground round the stone (2026-12-11, agent "lizard")

The owner: "The lizard really needs to be high quality, also the texture. Also in that shot the ground must be super
high detail." Pictures: `build/trshot/lizard_before_shot1/3.png`, `lizard_after_shot1/3.png`, `lizard_blender.png`.
- **One skin, cut at the joints** (`tools/story/make_lizard.py`): head, trunk and tail are one smooth surface - a profile
  of 25 sections through a monotone cubic (`PROF`, `prof`: superellipse rings, a flat belly, the snout rounded, the tail
  drawn to a point) plus 3D bulges and dents (`skin_at`: brows over the eyes, ear openings, nostrils, the lip groove
  and the lower jaw inside the upper lip, shoulders and hips, two neck folds). Each part is that surface over its own
  stretch plus a SLEEVE past its joint, 0.75 x the radius long, shrunk 3 % into the next part: straight, the parts are
  one skin (same points, same normals, the texture painted from the same coordinates in both); bent, the sleeves keep
  the joint closed to about 48 degrees. The joints are the second lizard's, the whole animal scaled by
  `K` = `liz::kS` = 0.84 (24.3 cm; every length of the animal's own in `story_lizard.h` goes with it), so the planting
  (`liz_on_surface`, the tail onto the stone's grid) works unchanged. Eyes: a ball (r 2.2 mm, 1.5 mm out of the head)
  in a lid ring (a closed tube on the ball's edge). Legs: one tube from inside the trunk through shoulder, elbow and
  wrist into a flat palm; five toes with a bump at each joint (the hind foot's fourth the longest), curved claws.
  Triangles: head 40 k, body 47 k, tail 36 k, legs 4 x 10 k, tongue 1.6 k - 165 k, with the engine's own levels of detail.
- **The skin's atlas** (`paint_atlas`, numpy in Blender; 2048 x 2048: colour + roughness, normal + occlusion): painted
  in the mesh's own coordinates (metres along x arc from the spine), so scales are the right size everywhere: keeled
  granules on the back, rounder ones on the flanks, six rows of belly plates in straight rows, the collar, the tail's
  whorls of keeled plates (alternate whorls half a scale round, smaller toward the tip), the head's shields (rostral,
  internasal, prefrontals, frontal, supraoculars, parietals ... as weighted cells), supra- and sublabials, chin shields,
  throat granules; limbs, toes (rings of plates), soles. The pattern is laid by WHOLE SCALES (each scale takes the
  colour at its own middle): a sand lizard's brown back, a broken pale dorsolateral line, three rows of dark spots with
  white centres each side, fading down the tail, cream lips with dark bars, a cream belly. Normal map from the height
  of every scale in metres; occlusion in the crevices; scales 0.36 rough, crevices 0.66.
- **Where the pictures are bound** (`vk_engine/story/story_atlas.h/.cpp`): the 60 texture slots would grow every
  sampler array (the ray-marched ground's among them, at its SPIR-V limit), so the story has ONE 2D array of its own
  at scene binding 79 (four layers: the skin's two, the stone's two), a 4 x 4 placeholder from start-up, the pictures
  read when a story scene first loads its props (85 MB of video memory with mips, kept until the game ends; read in
  well under a second inside the scene's black pre-roll). UPDATE_AFTER_BIND + UNUSED_WHILE_PENDING: nothing in flight
  has drawn a part that reads it when it is swapped.
- **Shaders** (`skin_finish.glsl`): -37 the skin (the atlas at the part's uv), -38 the stone and -39 the pebbles and
  gravel (the scan, tri-planar in the part's OWN space: 0.62 m and 0.25 m a repeat, a pebble's place in the scan from its
  position). The normal maps' frame comes from the OBJECT position's derivatives and goes into the world by the part's
  rotation (`pc.model`): the world position at 3 km has a quarter-millimetre step, coarser than a scale across a pixel.
- **The stone**: same shape as before (its seed), 320 x 160 and the scan's own height laid on it (4.5 mm, the same
  tri-planar mapping as the shader: `tri_height`), so its outline and the lizard's footing (the 1 cm grid) are the
  scan's. Surface: ambientCG **Rock047** (CC0, 2K: colour, normal, roughness, occlusion, height), packed by the script
  (`LIZ_ROCK_SRC=<folder of the 2K jpgs>`) into `tex/stone_c.jpg`, `stone_n.jpg` (normal y turned to the rows' way, b
  occlusion), `stone_r.png` (r roughness, g height). Licence: `assets/terrain_pbr/LICENSE.md`.
- **The ground round the stone** (`story_props_setup`, after the props): `pebbles.mesh` - twelve pebbles 1 - 6 cm, four
  patches of gravel (260 chips, 50 cm, thinning out), six tufts of green and dry grass (35 - 70 folded blades) - laid on
  the ground as drawn (`story_ground`), each tilted to it: gravel along the verge (road measure 5.2 - 7.5), 46 pebbles
  (more small than big) and 34 tufts within 1.8 m. Kept off the asphalt, the tall ones (tufts, pebbles over 3 cm) out of every close camera's line to the stone,
  and out of the lizard's way (its acts are run through once: no pebble where it walks or darts). Drawn with the props.
- **Hook**: `VIBE_STORY_SHOTS="5,14.5"` - pictures `<shot>_s0.png` .. at those seconds of the scene's clock, the last
  is the run's `--screenshot` and ends it.
- **Hook**: `VIBE_STORY_FILM="<from>,<to>"` with `--screenshot <file>.mp4` and `VIBE_SHOT_CLOCK=1`: those seconds of the scene as one film (a line in the shots file of
  `tools/video/capture.sh`; `HUD=1;BODY=1` there, or neither the cards nor the player are in it). Its sound: a run in real time with `VIBE_AUDIO_RECORD=<file.wav>`; the voice-over tells where second 0 lies.
- Not done: no subsurface light (the
  G-buffer has no such term for meshes); the eye is still the procedural -35 finish; the feet still do not plant during a
  walk burst.

### The lizard shot's camera and light (2026-12-11, agent "liz2")

Pictures: `build/trshot/liz2_s0.png` .. `liz2_s7.png`, `liz2.png` (before: `lizard_now*.png`).
- **The camera** (`intro.seq`, shots 1 - 3): it looks WEST across the road now (it looked north along it, almost into
  the sun), 100 mm at 1.05 m and f/8 - the lizard is half the picture's width and sharp from snout to tail. It opens
  on the gravel at the stone's foot and tilts up to the lizard with the focus (0 - 5.6 s), then stands still; the bus's
  wheel fills the picture as it passes. The second camera (13.2 s) stands at the stone's south end and looks north
  after the bus, 135 mm at f/11: the lizard comes over the far end toward it. Places are written in the stone's own
  frame (`@stone right up forward`: the stone is turned yaw -90, its top is a shelf 9 - 10 cm up).
- **Focus on the eye**: `focus @lizard` is the distance to its eye (6 cm ahead of its origin), not to its trunk.
- **`look key <k>`** (`story.cpp g_key`, with the fill): a reflector that throws the low sun onto the stone - a warm,
  small, shadowed light from the sun's side, 11 degrees up, on while the camera is within 6 m of the stone. The sun
  itself at 2 - 4 degrees puts next to nothing on a level top (tried at 4 degrees: no difference to see).
- **`kVlFine` / `VL_FLAG_FINE`** (`state/lights.h`, `light_list.glsl`, `deferred_lighting.frag`): a list light with this
  flag starts its shadow ray 8 mm off the surface, not 6 cm. From 6 cm a ray on the stone began above the 3 cm lizard:
  the story's lights laid no shadow of it at all. Only the story's key and fill ask for it.
- **The dark line down the chin and belly** (the peek shot): the mesh levels. The skin's texture has a seam down the
  belly's middle (two vertices at one place, the atlas's round 0 and 0.5), and `mesh_lod.cpp`'s simplifier joins what
  lies at one place (`meshopt_SimplifyPermissive`, and the welded fallback): a triangle across the seam then shows the
  whole round of the atlas - the back's dark pattern - as a ragged line. The lizard's parts are drawn whole now
  (`lod_levels = 0` in `story_props_setup`); the asset is untouched. Any textured mesh with a seam can show the same
  at a distance: a level that keeps seam vertices apart would be the general cure.
- **The ground at the cameras' feet** (`story_props_setup`): a patch of gravel and a dozen small pebbles at the stone's
  foot on each close camera's side (the scatter alone left bare ground there); the sun's way to the stone is kept
  clear of tufts as the cameras' lines are; a camera on `@stone` counts as a close camera.
- Not done: the lizard's shadow on the stone's top is there but short to the eye - from a lens 4 degrees over the
  top it falls away behind the animal. A key from three-quarters behind for the first shot only would lay it toward
  the lens (it needs a per-shot key direction; one tried from due north blew out the second shot's stone). The ground
  as drawn under the gravel is still a coarse texture at this range.

### The lizard shot, third look: the close ground, the peek's angle, a shot's own light (2026-12-11, agent "liz3")

Pictures: `build/trshot/liz3_s0.png` (the opening, 2 s), `liz3_s1.png` (the main shot, 6 s), `liz3.png` (the peek, 15.5 s).
- **The close ground** (`story_props_setup`, `StoryState::ground_*`): the coarse, blotchy ground and the flat purple band
  at the stone's foot were both the ground as drawn - a texture of centimetres on a heightfield, lit by the ground's own
  rule, seen at a fifth of a millimetre a pixel. Within 90 cm of the stone a fine mesh of earth lies over it now: 5 mm
  cells, three scales of relief of a few millimetres, the scan's surface at 0.12 mm a texel with a brown tint (`l_soil`,
  -39), lit and shadowed as the stone is. It lies 2.2 cm over the ground as worked out on the CPU (`story_ground`): the
  ground as DRAWN stands over that in places - at 8 mm grey islands of it came through. Pebbles, grit and the lizard
  take the mesh's height (`story_patch_h`). Four patches of grit and 22 small pebbles at each close camera's foot.
  The model is built once, at the first scene's stone.
- **The peek** (`intro.seq` shot 3): the mesh-like chin was the model as it is, seen from the one angle that shows it -
  the head is raised 17 degrees as it peeks, so a lens level with it and head-on looked at the underside of the jaw:
  the throat's regular net of small scales as a disc, the tongue over it. The camera stands 23 degrees off its line
  on the lit side and 9 degrees over it now.
- **`shot <t> back <k> <az> <elev>`** (`story_seq.h Shot::back*`, `story.cpp g_back`): a shot's own second low light on
  the stone - a narrow beam from 3.5 m, shadowed, fine, and without a highlight (`kVlMatte` / `VL_FLAG_MATTE`: a list
  light from behind its subject at a few degrees over a surface made the whole stone top a white sheet). What was
  learnt: from a lens 3 degrees over the stone's top a shadow that comes AT the lens is as short to the eye as one that
  falls away, and it lands on the stone's near side, which a light from behind does not reach. Only a shadow thrown
  sideways shows its length: the light stands to the right and a little behind (-30 degrees, 9 up).
- Not done: the shadow is a dark band of some 5 cm ahead of the chest, not a drawn-out shape - the stone's dark moss
  takes much of it. A flat dark, striped rhombus of 5 cm lies in the air 45 cm east of the stone (two surfaces in one
  plane; not one of the scene's parts) - the opening looks past it. The streaks of the motion blur on the dart and the
  bus's wheel filling the picture were left as they are.

### The lizard shot, fourth look: the shadow, the peek with the bus, the grey patches (2026-12-11, agent "liz5")

Pictures: `build/trshot/liz5_s0.png` (2 s), `liz5_s1.png` (6 s), `liz5_s2.png` (9.8 s), `liz5.png` (15.5 s).
- **The lizard's shadow** (`intro.seq` shot 1; `story.cpp g_back`, `Shot::key`). What a run with the lights switched one
  by one showed: (1) the key and the shot's own light, each alone, lay a clear shadow of the lizard - together they
  fill each other's, and what was left was a smudge; (2) a light lower than about 20 degrees over this stone lights
  only the facets of its relief that face it, so its shadows are ragged patches; (3) from a lens 3 degrees over the
  top any shadow on the top is a line. So: the lens stands 28 degrees over the top until 7.6 s (then sinks to 8, so
  the road is behind the lizard when the bus comes); the lizard lies broadside to it at the top's far side; the
  shot's light is built as the key is (1.7 m off, a 10 degree beam) and stands behind the lizard at 21 degrees; and
  the shot turns the key down - **`shot <t> key <k>`**, the key's strength for one shot. The beam is off while a bus
  is within 9 m of the stone (it stands where the bus drives).
- **The stone's top is paler** (`skin_finish.glsl`, -38): on faces that look up the scan's colour goes two fifths of
  the way to its pale stone - the moss lay in dark blotches a shadow could not be told from. The sides keep it.
- **The peek** (shot 3): with the new head a lens level and head-on still looks at the underside of the raised jaw (a
  pale plate). The LIZARD is turned instead of the lens: it comes 28 degrees across the lens's line (yaw 200), the
  lens looks north up the road from 4 degrees over it - the face from three-quarters, the bus in its dust top right.
- **The flat grey / striped patches of a few centimetres** in and over the close ground: not the scene's parts and not
  its lights (they stayed with each switched off, and went with the close ground laid higher) - the ground's own
  cover standing over the ground as worked out on the CPU. The close ground lies 4 cm over that near the stone and
  6 cm further out now, and the stone declares a footprint (`cover::home()` "story_stone", engine/ground_cover.h)
  while the scene plays, so no turf is placed round it.
- **The streaks in the earth** were the scan's blotches seen at 13 degrees (five times shorter in depth than across);
  the opening looks 45 degrees down now.
- Not done: the shadow is a soft band of about the body's own width with the legs in it, not a crisp long shape -
  the fill (1.6, from the lens's side) still lights it; the next step is a strength of the fill for this shot as for
  the key (with the fill and the key off the shadow was sharp and dark). The bus still shows no more than its wheels
  in this lens; the dart's blur is striped.

### The lizard as a cold open is cut (2026-12-12, agent "liz6")

The owner: "do something that you would expect in a movie or series." Pictures: `build/trshot/liz6_*.png`, clip `liz6.mp4`.
- **The shots** (`intro.seq`; the bus is at the stone at 10.5 s as before, everything from 15.8 s on is untouched):
  1. 0 - 3.0 s, the insert: earth and grit at the stone's foot from close above, a slow drift, f/4.
  2. 3.0 - 9.6 s, the hero shot: the long lens a few degrees over the stone's top, the lizard in profile, road and far
     bank a blur; a slow push-in; the title types. A morning backlight: the shot's own light behind it (`back 3.0 -110
     20`), the key at half, the fill from the lens's side. Tongue, push-ups - and at 8.4 s its head snaps toward the
     sound (the bus's own engine and tyres rise before anything is seen).
  3. 9.6 - 15.8 s, the pass and after, ONE take from the stone's south end looking north up the road: the bus comes in
     past the lens on the left, soft, and drives away into its dust; the lizard darts off the stone; the dust drifts
     over the empty stone while the lens closes in (85 to 120 mm); the lizard comes back up over the north end; the
     focus is pulled from it to the bus; the cut goes into the bus.
- **`shot <t> fill <k>`** (as `key <k>`): the fill's strength for one shot.
- **A focus pull** (`story_seq.h camera_at`): a `focus @a` key followed by a `focus @b` key pulls the focus from the
  one to the other between them, eased and even in 1 / distance (test: 1 m to 100 m is at 2 m half-way). A key on an
  actor followed by a key on the same actor, or by a number, holds it as before. The depth of field blurs only what
  lies BEHIND the focus: pulled to the bus, the lizard stays about as sharp as it was.
- What was tried and left: (1) the pass as a low, wide shot from the side (20 mm, 1.6 m off): at 2 m the bus's blur
  tears, its windows are black holes, and the western sky is a dark slab with a white line along the hill; (2) more
  fill and the full back light in the last take: the bus's dust in front of the stone is lit by them and the stone
  and the lizard glow - the take has the back light at 1.5 and the scene's own fill; (3) 70 mm for the last take: the
  dawn sky shows over the hill's crest at the top right with a hard white fringe - 85 mm and a lower aim keep it out.
- Not done: no rim of light on the lizard to speak of (the back light has no highlight - with one the stone's top is
  a white sheet from this low); at the instant of the pass the bus is its lower half (the full bus is there from about
  a second later); the dart is a smear with a faint moire on the legs; the high-angle set-up of the round before is
  gone, and with it the crisp shadow.

### The lizard's return sharp again; the bus heard before it is seen (2026-12-12, agent "liz7")

Pictures: `build/trshot/liz7_peek.png` (14.7 s), `liz7_rack.png` (15.25 s, mid-pull), `liz7_pass.png` (10.9 s).
- **The washed-out return** (`liz6_8_peek.png`): the picture was taken INSIDE the focus pull. The pull began at 14.6 s,
  0.2 s after the lizard had stopped, so there was no sharp beat at all - and the depth of field does blur what lies
  in front of the focus (the note above said it did not: wrong - at 15.25 s, half-way through the pull, the lizard is
  a soft shape). The halo and the pale flank were that blur, with the shot's back light on the flank. Now the lizard
  is on the stone and still from 13.9 s, the focus holds on it to 14.9 s and is pulled 14.9 - 15.55 s; the take is
  lit as the round before last (no back light, the key at 1.0), the fill a little up (1.9).
- **The pass**: at 10.15 - 10.45 s the lens opens to 75 mm and swings up and left with the bus, back by 11.6 s - the
  bus's rear, its lights and its lower windows are in the picture from 10.6 s.
- **The bus's sound** (`VIBE_LOG_WORLD_SOUND=0.5`: every source's distance, gain and level out, twice a second). The
  listener is the camera. The bus has two sources: its engine (the cars' own, the shuttle's set) and the scene's
  `tyre_roll` that follows it. As it was: engine -48 dBFS at 6.3 s (97 m), -42 at 8.1 s, -37 at 9.2 s, -28 at 10.2 s,
  -20 at 10.7 s (2 m), -17 at 11.7 s, -32 at 13.4 s, -44 at 15.4 s; tyres 4 - 8 dB under it; the wind's bed -31 to
  -40 dBFS - so the bus came out of the wind only from about 9.5 s, a second before it passes. Now the tyres carry
  further on the road - **`sound ... ref <m>`**, a placed sound's reference distance (`sound_space::Shape::ref_m`,
  6 m by default; 24 here) - and are louder (1.6): -39 dBFS at 5.8 s, -35 at 6.8 s, -32 at 7.8 s, -27 at 9.1 s,
  -21 at 10.1 s, -17 at 10.6 s, -16 at 11.4 s, -19 at 12.2 s, -24 at 13.2 s, -29 at 14.2 s, -33 at 15.2 s; the engine
  as before. From the cut into the bus the tyres are as they were (a second line from 15.8 s). Nobody has listened.

### The lizard's head from the front and from below: throat, jaw, tongue, neck (2026-12-11, agent "liz4")

The three flaws the peek's three-quarter camera was set to hide, cured in the model (`tools/story/make_lizard.py`) and
the pose (`levels/city/code/story_lizard.h`); the camera and the lights are as liz3 left them. Pictures (Blender, before / after):
`build/trshot/liz4_before_front|below|pitch_front|pitch_side|q34|top.png`, `liz4_front|below|pitch_front|pitch_side|q34|top.png`,
`liz4_stone34.png`; in the game `liz4_s0.png`, `liz4.png`.
- **The throat** (`paint_tube`, "the throat"): it was square chin shields in a 1.9 mm grid plus 0.55 mm granules, every
  crevice at a quarter of the cream scales' brightness (colour x 0.5, occlusion x 0.58) - wire mesh from below. Now
  gular scales from the chin to the collar: 0.34 mm at the chin growing to 0.85 mm at the collar, cells in a bent frame
  (irregular), nearly flat (35 um), crevices 14 % darker and 12 % occluded, each scale's tone within 5 %. They are laid
  in the arc from the BELLY's middle (it runs on across the middle; the arc from the spine jumps there, so the two
  sides' cells met in a straight line down the chin). The throat's edge is the lip line and its run on behind the
  mouth's corner, soft-edged there; the sublabials' crevices are milder too. `soft` (0 .. 1) is the per-pixel measure.
- **The jaw and the lips** (`ring_xz`, `lip_z`, `skin_at`): the head's lower half was the same flat-topped box as the
  skull (superellipse 2.5 - 2.6): a wide flat plate from the front. It is the LOWER JAW now: exponent 2 (round; never
  under 2 - that gives a keel down the middle), 20 % narrower toward its underside, a little deeper. The lip line is a
  HEIGHT along the head (`lip_z`), not a place round the ring: the upper lip stands out 0.2 mm over it, a groove of
  0.3 mm along it, the jaw set in 0.3 mm under it, and all of it runs round the front of the snout under its tip (it
  ended 1.5 mm short of the tip either side); a small hollow at the mouth's corner. The atlas finds the line where
  each ring crosses that height (`ring_tables`). The head has 160 points round (was 112): 54 k triangles, the animal 179 k.
- **The tongue** (`liz_tongue_pitch`, test `[story]`): its rest place and its parent were right (the head, leaving at
  the lip line under the snout's tip); the POSE sent it straight along the head's axis. With the head raised 9 - 17
  degrees its tip, 2.2 cm out, stood 6 - 8 mm higher than its root - over the top of the head for a lens in front. It
  now turns about the point where it leaves the lips to point 7 degrees under the level in the world at any head pitch
  (never over the head's axis, at most 40 degrees under it).
- **The neck's step** (`skin_part`): with the head raised, the trunk's sleeve stood out under the lifted jaw as a box
  and the head's sleeve under the throat. Both sleeves of the neck are drawn up underneath, 19 degrees from the joint
  on; level, each still lies inside the other part's skin.
- **The line down the middle of the head**: on top it was the straight suture between the paired shields with a
  crevice at half brightness; the sutures are bent a little now and the shields' crevices milder. (Underneath it was
  the cells' meeting line, above; the ragged dark line of the mesh levels was liz2's.) The freckles on the shields
  were square blocks (a hard threshold on a value noise): soft blots now.
- **The script's own pictures**: `LIZ_VIEWS=<prefix>` renders the head from the front, from below, raised with the
  tongue out (front and side), three-quarter and from above (`pose` lays head and tongue as `lizard_pose` does);
  `LIZ_QUICK=1` leaves the stone and the ground's parts as they are (a run of 40 s).
- Unchanged: the size (`K` 0.84), the joints, the part files' names and format, the atlas's layout; `stone.mesh`,
  `pebbles.mesh`, `tongue.mesh`, the tail and the legs come out byte for byte as before.
- Not done: the freckles on the head are still coarse blots; the tongue is a straight rod (no curl); the eye is the
  procedural finish.

## The intro, part 2: the tower, the flashback (2026-12-13, agent "story2")

`levels/city/story/intro.seq` goes on after the dip to black at 32.2 s: 78 s in all. Pictures `build/trshot/story2_01..13_*.png`
(one per shot), a silent clip `build/trshot/story2.mp4` (34.3 - 77.3 s from a `--screenshot-burst` run at the fixed 60 Hz step: the
game's picture only - the bars, the fades to black and white and the title are the HUD's and are not in it).

- **The shots as shipped** (scene seconds): 33.4 - 38.5 DRONE low behind the bus on the south highway, the tower ahead
  (the picture comes back from black 34.3 - 35.6); 38.5 - 42.4 THE ARRIVAL, the bus comes down the tower car park's west
  aisle and stops with its door at the paved way to the tower (stops 41.5, doors open 41.8); 42.4 - 46.0 RITLER ON THE
  PAVEMENT, chest up, the bus behind him shuts its doors and pulls away, he looks up; 46.0 - 48.6 UP THE FACADE from low
  behind him, a tilt; 48.6 - 51.0 HIS FACE, looking up - white; 51.0 - 56.2 THE FLASHBACK, wide: the castle car park at
  night in rain, her saloon askew in the aisle, a covered shape beside it, lightning at 52.9; 56.2 - 63.3 close and low
  on the sheet with the car's flank behind, lightning at 60.5 - white; 63.3 - 66.6 his face again, his eyes come down;
  66.6 - 78 BEFORE THE TOWER from behind him, the lobby ahead, the title "VIBE" (70.2 - 76.6), black from 75.4. The
  player then stands before the tower's door (`handover`).
- (2026-12-25, the owner: "are you sure you used the same one as the other?") The first line, "My name is Vibe. John Vibe.", was
  made with the right voice (Gideon) but sounded thinner than the recording it is joined to. Compared by the SPECTRUM, not by pitch
  only: the recording's own parts differ 0.06 - 0.17 from each other, the old line 0.28, the new one 0.20 (best of eight takes).
- **The voice-over** is the owner's own recording (58.4 s; `levels/city/story/intro_voice.ogg`, mono, -18 LUFS), laid BY TIME -
  there is no text of it in the repo, so no subtitles and no cut is tied to a word. It starts at 16.5 s (after the bus has
  passed the stone) and ends at 74.9. The cuts are put in its pauses (found with a silence detector; scene seconds
  33.5 - 35.2, 42.7 - 44.6, 52.5 - 53.5, 60.1 - 61.0, 65.3 - 66.9): the cut to the tower, Ritler on the pavement, both
  strikes of lightning, the last shot. The score is held under it (`music_vol 16.0 0.36`, the voice at 1.25).
  (2026-12-25, the owner: "change our name ritler to Vibe. My name is Vibe, John Vibe": its first words are now "My name is
  Vibe. John Vibe.", made with his fixed voice (gameplay.md "The player's fixed voice") and joined to the recording before its second
  sentence. The new words are longer, so the file starts 1.61 s earlier, at 14.89 s: every word after the name lies where it
  did. The actor in the .seq files, the tests and this text keep the id `ritler`; what is seen or heard says Vibe.)
- **New in the grammar** (`game/story_seq.h`, tests `[story]`):
  - `env at <t> hour .. [sun ..] [clouds ..] [haze ..] [dry] [rain <k>] [exposure <EV>]` - the light and weather from t on
    (`env_index`, `env_now`); `lightning <t>`; `music_vol <t> <v> [fade <s>]`; `handover <place> [yaw]`.
  - A fade `out` holds its colour until a later `in` begins (it held for ever: a scene could not come back from black).
  - Actor kinds `mark` (a fixed frame, nothing drawn - `@tower r u f` is the tower model's own east / up / north), `car`
    (the game's saloon as the places' parked cars are made, `resi_read_car_parts`), `tag` (identity tags on their chain, `tools/story/make_tag.py`; until 2026-12-23 `shroud`, a covered shape made in
    code). `level <y>`: an actor's origin at a height of the world. `road <id> <lane> <from> <to> by <actor>`: the
    chainages count from the road's point nearest that actor (the log says which chainage that is).
  - A bus: `act t speed <v> [<s>]` (`rail_run`: it brakes, stands, drives on), `act t doors <0|1>`; it is not in the
    scene before its `start` (hidden - it keeps its slot among the buses, so the next stretch's bus does not inherit its
    last place as "last frame").
  - The player: `act t seat <place>`, `act t stand <place> [yaw]`, `act t walk <m> <s>` (`stance_at`). Standing he is
    posed by `update_player_body` with no seat, his feet at the place (`story_player_stands`).
  - (2026-12-13, agent "scenewalk") `act t stand_up [<s>]` (1.2 s): from his seat he gets up - `story_player_seat` reports
    the seat as being left (`leaving`, `leave_phase`), so `seat_body` plays the seat path's own `stand_up` clip (weight
    forward, push up) - and then stands where he rose: the seat's foot, 0.30 m before it on its floor (`Stance::rose`).
    `act t step_out <place> [yaw <deg>] [<s>]` (1.6 s): standing, he goes from where he stands to that place, eased -
    facing the way he goes, turned to the place's yaw at the end, his height eased between (a bus's door steps). Out of a
    bus: `stand_up`, `step_out` into the aisle (its yaw along it), `step_out` down to the pavement (its yaw where he goes
    next), then `walk`. Tests `[story][scene]`.
  - (2026-12-14, agent "sceneturn"; the owner, the lift: "the movements are super bad. And his turning must be better")
    `act t turn <yaw> [<s>]`: standing, he turns ON THE SPOT to that yaw (degrees in the place's frame, as a `stand`'s), the
    shortest way, eased, over s seconds (default 0.45 s + 0.55 s per 90 degrees: 90 -> 1.0 s, 180 -> 1.55 s); the animator's
    turn in place steps his feet round. Walks after it go the new way (`Stance::legs`). A `step_out` plays as before (facing the
    way, then the place's yaw); his feet are now told the way he really moves (`Live::vel`, `body_drive::scene` takes a velocity).
    (2026-12-15, "turnfix": sceneturn also turned a step aside once over the whole step - on the LaFAN1 v5 cook and the shipped
    set it slid more than the old way, 1.8 against 0.5 - 1.6 cm/s over 1.4 s: taken out.) What helps a step with a turn is
    time: harness `scene_aside_old` / `scene_aside14_old` (0.7 m and 90 degrees) slide 1.5 - 5.0 cm/s over 1.0 s and 0.5 - 1.6
    over 1.4 s (by the set); `scene_turn_place` (a `turn` of 90) 1.5 cm/s, pop 2.1 cm on all three sets. The lift: `act 82.3
    step_out @tower -60.24 0.22 10.79 yaw 180 1.0` -> its seconds 1.4. Tests `[story][scene]`, `[gait][scene]`.
  - (2026-12-13, agent "duffel") THE DUFFEL BAG (`assets/props/duffel/` from `tools/props/make_duffel.py`; logic
    `engine/carry_bag.h`, timeline `story_seq.h carry_at`, drawn by `story.cpp story_bag_place` / `story_parts`):
    `act t carry duffel` - from t the bag is in his right hand by its handles, walking or standing.
    `act t put_down <place> [yaw <deg>] [<s>]` (1.8 s) - standing still, he bends (the crouch plus a deeper eye drop), the
    handles go to the place (the bag's bottom: give the floor's height), the hand lets go at 55 %, he straightens; the bag
    then stands where his hand set it (under the hand, on the place's height), its length turned to the yaw.
    `act t pick_up [<s>]` (1.6 s) - he bends to it, takes it at 45 %, straightens with it. Put the place 0.4 - 0.5 m to his
    right, beside his right foot: he does not walk to it. (duffel2: the wrist 17 cm out from the shoulder and 7 cm forward,
    so the bag clears the leg walking; set it down 0.4 - 0.5 m to his right. The bend never asks for more than crouch 0.45:
    past 0.5 the matcher went to the crouch takes, and rising from them its search found a LaFAN run take's frame and held
    it 2.7 s - both forearms raised forward after the put-down (VIBE_LOG_SCENE_WALK showed `Crouched_ID` then
    `lafan_run1_s2_id00`). Below 0.5 it stays on the standing idle; the depth is the eye's drop.) Out of order (a put_down with nothing in hand) an act does nothing.
  - (2026-12-13, agent "press") PRESSING A BUTTON: `act t press <button anchor> [<s>]` (0.9 s, at least 0.3) - standing, the
    near hand comes up POINTING (index straight, the other fingers and the thumb curled), the fingertip comes in along the
    button's normal from 10 cm, rests on it 0.15 s from 42 % of the press (the CONTACT: the button lights and does what E
    does - a place cue, `st::place_cues` press, `tower_press`), goes back out, the arm lets go. Anchors: the tower's
    `button` lines (`lobby_call`, `car_button_33`, `car_button_L`, `floor_call`, `car33_button_L`, `car33_button_33`). He
    does not walk or turn to it: stand him first (`tower::press_spot`). Timeline `story_seq.h press_at`; motion
    `engine/press_motion.h` into the animator's hold layer through the new `CharacterAnimationInput::hold_point` (hold_grip
    is then the index fingertip's target, no grip spring; `hold_layer.cpp` measures the posed tip and moves the wrist so it
    lands there); `story.cpp story_player_press` -> `player_body.cpp`. Any body with finger joints (soldier, MetaHuman).
    The hold: the animator's hold layer (`hold_hands` = right, the grip from this body's rest shoulder and arm length -
    the wrist 20 cm out from the shoulder and 7 cm forward, 95 % of the arm down, palm to the thigh, fingers down), plus the new
    `CharacterAnimationInput::hold_lean` (radians, + to his left: the trunk away from the weight, 0.05 rad, eased with the
    hold; the neck takes half back; the carrying side's collar bone turned down 1.2 x the lean) - `hold_layer.cpp`, before
    the arms. (duffel3) THE ARM SWINGS with the stride: the grip goes forward as the left foot does (`carry_bag::arm_fore`,
    0.15 x the feet's fore-aft gap, at most 4.5 cm; last frame's feet). THE BAG SWINGS (`carry_bag::Swing`, `step`,
    `bag_frame_swung`): a pendulum from the handles (0.27 m to its middle, damping 0.4) - two angles in the body's frame
    (bottom forward, bottom out) driven by the grip's acceleration (finite differences of the posed grip), and a twist about
    the vertical driven by the body's turning; fixed 1/240 s substeps, so 30 / 60 / 144 Hz match. The inward swing stops where
    the bag's inner edge meets the leg (a surface `kLegOut` = 0.19 m out from the body's middle line). Bending to put it down
    or take it, the swing is damped away with the reach. Stepped on the scene's clock in `story_bag_place`. The bag is drawn from the posed palm, so it never
    floats off the hand; its model's flat colours come from `duffel.txt`, levels of detail as every mesh part. Only for the
    scene's player body (not NPCs, not free play). Tests `[duffel]`: the act's grammar, the palm on the handles walking
    and standing (< 3 cm), the trunk's lean (< 6 deg, and more than without the bag), the palm reaching the floor spot when
    putting down, the set-down frame on the floor; (duffel3) hanging within 2 deg at rest, a stride-rate swing walking, a
    stop's overshoot settled within 1.5 s, never into the leg, 30 / 60 / 144 Hz alike.
    (2026-12-14, "duffel4") EITHER HAND: `act t carry duffel [left|right]` (right when not said) and `act t switch_hands [<s>]`
    (0.8 s: the handles come in front of his middle, the other hand takes them from 35 %, the first lets go at 60 %, on to the
    other side - `carry_bag::switch_pose` / `apply_switch`). Everything mirrors with `Hold::side` / `side_x`: the grip and the
    hand's directions, the lean (to his right for the left hand) and so the shoulder drop on the left, the swing's `out` and the
    leg check (`step` / `bag_frame_swung` take sx = -1). Put-down and pick-up use the carrying hand; put the place beside that
    hand's foot. `act t press` uses the right hand: carry the bag left for a press. Tests: the left hand on the handles and its
    lean, its swing equal to the right's, never into the left leg; the switch's ends, both hands in the middle, no jump.
  - What the scene's body is given (`engine/body_drive.h scene`, called by `update_player_body` after its own weapon and
    aim): his feet, his facing, his walking speed - nothing of the player's own weapon (the scene draws him unarmed), aim,
    camera turn, crouch or jump. His floor is the scene's (`PoseJob::floor`, the feet less 5 cm): the ground probe knows the
    floors only round the player's own capsule, which travels with the scene's camera - at the tower the probe's ground lay
    0.66 m under the paved way he stands on. `VIBE_LOG_SCENE_WALK=1`: every 5 frames of a scene, his trunk's and figure's
    lean to the side, the hips over the feet, the clip, MotionBricks and the ground. The 20-degree lean of his walk in the
    intro (seen 2026-12-13 by the story session) was not reproduced: the intro's own walk measured upright in the game (the
    trunk within 2 degrees of upright, run 1 on the AMD PC), a test scene at the same place walked upright in pictures
    (run 2), and the harness's scene walks (`scene09` / `scene14`: with and without a rifle, turning to the travel, the view
    turning, the floor 0.66 m over the ground) are upright - left untried: the intro's uniform (its cloth's sway) and his
    seated history in the bus.
  - (2026-12-13, agent "lean") THE LEAN FOUND: the seated history in the bus it was. The foot locks
    (`CharacterAnimator::feet`, `lock_`) were kept through every frame feet() does not run - seated, in a clip, at LOD 2+,
    the foot layer off - with nothing updating their world places. Off the bus each foot's lock still held the spot where
    he stood before he sat down, kilometres back down the road; let go, it became a recovery step as long as that way
    (`|step_from| / recover_step_speed`, tens of seconds) and the reach clamp (`reach_keep`) held each foot 0.55 m beside
    his hips the whole walk: the figure 18 - 25 degrees over, until the step ran out (the lobby). The raised floor was not
    it (all the animator's ground queries go through `in.ground_height`, which `PoseJob::floor` covers - the foot IK, the
    foot locks' ground, the level-ground pivot test; there is no other ground input). Rule now: the locks live only while
    feet() runs - `update()` clears them on any frame it will not (`character_animator.cpp`, before `seated()`). Every
    body that leaves a seat or an action clip benefits: NPCs getting up from the bar, the player off a chair, out of a car,
    a far NPC coming back to LOD 1. Harness `scene_ride` / `scene_ride_floor` (walked, carried 40 m in a clip, walked on):
    the figure 10.6 -> 0.5 degrees, the hips 0.27 -> 0.01 m; test `[gait][scene]`. `VIBE_LOG_SCENE_WALK` adds each foot's
    lock, lag (the lock's offset), target and drawn place, and what the body moved against what it was told.
  - `shot <t> fill <k>` away from the stone lights the standing player's head, or else what the lens looks at.
- **The weather on cue** (`story.cpp story_weather`, before `apply_environment` of the same frame): a new setting puts
  the clock at its hour; while its `rain` is on, the weather driver's own state (`wx_cur_` / `wx_tgt_`) is held at a
  closed deck with that rain, and `story_env` holds the ground wet (film 1, puddles) - the surfaces' own step needs
  minutes of rain. Dry again, and at the scene's end, the weather state and the surfaces are what the player had. A
  strike is the driver's own (`lightning_t_ = 0`: the sky's flicker, the bolt of fx.cpp), 700 m ahead of the lens.
- **Cuts to a place kilometres off**: the picture is held black (1.3 s) or white (0.9 s) after the cut while the place
  streams in around the camera. Seen in real-time runs on the main PC: nothing missing when the picture comes back.
- **The sun in part 2** is `sun 7 60` at hour 7.0 (part 1: 2.4 degrees, north-north-east): at 2.4 degrees the tower and
  its plot read as dusk, the sky behind them near black. Later in the morning, the sun in the east-north-east - on the
  tower's east face, behind the lens of the shots toward it, out of the picture of the shots toward the car park.
- **Hand-over**: at the scene's end, or when the player skips it, he stands at `handover`; when the game is closed or a
  LAN session cuts the scene short he is where he was. His settings are his own again either way.
- **Weak / not done**: (1) HIS WALK TO THE DOOR IS NOT SHOWN - moved by the scene, the player's body walks leaning about
  20 degrees to its left (hips beside the feet; the same at 0.9 and 1.4 m/s; standing it is upright). Not found; the
  animator's side (motion matching without MotionBricks: the scene flies the player, `fly_mode_`). He sets off under the
  last fade. (2) He does not step out of the bus: a cut from the stopped bus to him on the pavement. (3) No bag, no
  police tape, no open car door (no such props). (4) The car park's own parked cars stand round her saloon - it is not
  alone under the lamp. (5) NPC people walk through the last shot, sometimes close past the lens. (6) The flashback's
  wide shot is dark between the strikes; the rain shows in the lightning. (7) The covered shape is a height field with a
  body's line, no cloth simulation. (8) The sound was not listened to (levels set by numbers).

## The intro, round 3: the coast before the service station, off the bus, into the lobby (2026-12-13, agent "story2")

The owner: "I don't like the nuclear power setting. Let the bus drive alongside the coast before the fuel station. Then ...
he steps out of the bus. Walks into the skyscraper. Takes the elevator to a mid level floor and enters his apartment."
`intro.seq` is 83.5 s. Pictures `build/trshot/story3_01..13_*.png`.

- **The shots as shipped** (scene seconds; 0 - 23.3 as before - the lizard, inside the bus; no cooling tower is in them):
  23.3 - 28.3 DRONE high and wide over the coast road, the sea on the left, the service station at the road's foot;
  28.3 - 33.4 DRONE low beside the bus from the road's west verge, the sea beyond it; 33.4 - 38.5 DRONE over the road
  north of the service station, looking south: the bus comes out from under it and drives past the station's sign and
  canopy, the tower far off (black 37.7 - 39.2: the rest of the journey); 38.5 - 44.4 THE ARRIVAL as before - the bus
  stops 41.5, he gets up (`stand_up` 41.7), goes to the door (`step_out` 42.9); 44.4 - 47.8 HE STEPS OUT onto the
  pavement (`step_out` 44.4), the bus pulls away (46.8), he looks up; 47.8 - 49.3 up the facade; 49.3 - 51.0 his face;
  51.0 - 63.3 the flashback, unchanged; 63.3 - 66.6 his face; 66.6 - 70.0 BEFORE THE TOWER from behind him (standing);
  70.0 - 75.4 THROUGH THE DOORS from inside the lobby, the automatic doors open for him, he walks in over the marble;
  75.4 - 83.5 TO THE LIFT from the side: he walks up to a lift front, stops, looks up at its indicator; the title "VIBE"
  77.6 - 82.6, black from 81.2. He plays on in the lobby before the lifts (`handover`).
- **The coast**: the bus `busc` is on `road course .. by fuel` (the coast road's chainage 11898 is nearest the service
  station; it runs south there from 65 m down to 38 m, the sea east of it, a rock face west). The drone's places are in
  the frame of the mark `fuel` (the station's `at`, 1616 / 41.83 / 545). From 23.3 the sun is 7 degrees up (`env at`).
  Looking NORTH along that road the power station's steam stands on the horizon (and a sign names it): every coast shot
  looks south or east. `act t dust <k>` (new, `act_value`): no dust in the wake of a bus on asphalt - at 7 degrees of sun
  it read as smoke.
- **What the tower has, and the ending's placeholders**: the plaza, two automatic sliding leaves, one lobby room, six lift
  FRONTS that do not move; no lift car, no upper floor, no corridor, no apartment. `intro.seq` holds shots 19 - 22
  (the lift's doors, the corridor, his door, the window) as commented placeholders with the anchors' names the tower's
  package is to bring (`lobby_lift`, `lift_car`, `floor_lift`, `corridor_n`, `apartment_door`, `apartment_inside`,
  `apartment_window`, `apartment_spawn`) - to be filled in before the title, and `handover @apartment_spawn`.
- **Automatic doors open for the scene's standing player** (`doors.cpp`: his feet are among those the doors look at).
- **The walk out of doors still tilts** (after the scene-walk change, 6a8653e1). `VIBE_LOG_SCENE_WALK=1` on the tower's
  plaza, walking west (facing 270 / -90, 1.4 - 2.2 m/s): `figure -18 .. -25 deg, hips over the feet -0.49 .. -0.59 m`;
  the same body a second later inside the lobby: `figure -0.6 .. 1.5 deg, hips 0.03 m`; stepping out of the bus facing
  south: within 3 degrees. Pictures: `story3c_s10.png` (from the side: tilted back), `story3b_s12.png` (from behind).
  So it is the plaza's ground, not the facing: the pavers lie 0.65 m over the land the animator's ground knows there.
  The walk over the plaza is therefore not shown (the `# walk:` line at his acts); the first two metres of the walk
  through the doors are out of doors, seen from the front.
- **Weak / not done**: no lift ride, corridor or apartment (above); he steps out of the bus in a hurry, bent forward
  (the step-out's 1.5 s over the plaza's edge); behind the bus's dark glass his getting up is not seen from outside;
  the lobby's core wall shows black speckles in the lift shot (the lobby's own lighting, also without the scene's fill);
  NPC people cross the lobby and plaza shots; the flashback is as it was (its round waits for the car park's "clear").

## The intro, round 4: the coast toward the sun, getting up in the bus, the mix (2026-12-13, agent "story2")

The owner: "Fix it" (round 3's weak points). `intro.seq` is 83.5 s as before. Pictures `build/trshot/story4_01..15_*.png`
(frames of the recording), the whole intro with what the HUD draws and with sound: `build/trshot/intro_r4.mp4` (854 x 480).

- **The coast, toward the sun.** On the coast the sun stands in the south-south-east (`env at 23.3 .. sun 7 155 exposure
  -0.9`; at the tower `sun 7 60` again from 38.5, under the black). Every coast shot looks south along the shore - north
  is where the power station's steam is - and so toward the sun: shot 6 from behind and above the bus over the road's
  seaward edge (40 mm; the sea and the glitter path on the left two thirds, the rock face a strip at the right edge);
  shot 7 low behind the bus over the road's west shoulder (35 mm; the bus going into the light, flare); shot 8 as it was.
  Tried and dropped: a drone west of the road looking east (the hill there rises 76 m within 70 m of the road - the
  picture was the hill's top or the road from straight above), and a drone before the bus looking back (north).
- **Getting off the bus** is one take from inside (shot 9b, 41.0 - 46.5): the bus stops at 40.7, he gets up
  (`stand_up 1.4`), comes forward to the door (`step_out` 1.8 s) and goes down the step (2.2 s), seen from behind;
  then outside, standing (46.5). Out of doors on the plaza the body still tilts, so the step down is not shown from outside.
- **The lift shot** (75.4 - 83.5) looks back from the lift's doors at him coming up to them: in the picture from its first
  frame, the lobby and its daylight behind him. The lift itself is not in it - the core's wall is speckled black
  (`story4_lobby_wall_speckle_crop.png`, the lobby's own lighting).
- **Nobody walks through the lens** (`story_people_views`): the NPC world's people on foot within 9 m of a scene's camera
  are not drawn while it plays (the renderer's list only).
- **The mix under the voice-over** (`duck <t> <g> [fade <s>]`, new; `AudioEngine::set_duck` through pilot.cpp's one call).
  Measured on the recorded mix (EBU R128, per stretch) before: inside the bus -10.1 LUFS and the flashback -8.9 with the
  voice at -18 under them (the bus's engine, the rain bed), peaks -0.3 dBFS. Now the whole mix is x 0.3 from 16 s to
  75.5 s and the scene's own sounds are given 1 / 0.3 by their `vol`: the lizard -27.3, the bus's pass -17.0, inside the
  bus -15.0, the coast -16.1, the tower -15.9, the flashback -13.7, the lobby -15.2, the lift and title -27.5; the whole
  -15.3 LUFS; the highest peak -0.9 dBFS (the output's limiter is at -1): no clipping. Voice against score: both -18 LUFS
  as files, the score at 0.3 of the voice's gain (10 dB under). Nobody has LISTENED to it.
- **How the recording was made**: the game in real time (`VIBE_TEST_REALTIME=1`, `VIBE_AUDIO_RECORD=<wav>`), the window's
  rectangle of the DESKTOP grabbed with ffmpeg's gdigrab (grabbing the window by its title gives a still picture - the
  swapchain is not GDI's), picture and sound cut at the log's "the clock starts" (its wall time; its audio frame / 48000).
- **Still weak** (round 4; the tilt is mended, see round 5 below): "to the lift" shows no lift; the
  rock face is still in shot 6's right edge; a lamp post stands in shot 7's right; oncoming traffic can blur past the
  lens in shot 7; the flashback is as it was.
- **Round 5 (same day, after the foot-lock fix 67b9e633): the forecourt walk is shown.** `intro.seq` is 85.1 s. Shot 16
  (66.6 - 71.6) is a three-quarter tracking shot from before him as he walks from the bus stop toward the tower; then
  through the doors (71.6 - 77.0) and to the lift (77.0 - 85.1; the title 79.2 - 84.2, black from 82.8). The log on the
  plaza, walking west at 1.2 - 1.6 m/s (`VIBE_LOG_SCENE_WALK=1`): `facing 270.0 deg: figure -0.8 .. 2.8 deg, hips over
  the feet 0.007 .. 0.046 m` (before the fix: -18 .. -25 deg, -0.49 .. -0.59 m); the step down from the bus is upright
  too. No camera of these shots is within 8 m of the entrance before he is (the scene's camera carries the player's
  capsule, which opens automatic doors as he does). Pictures `build/trshot/story5_01..06_*.png`; the recording with
  sound `build/trshot/intro_r5.mp4` (`intro_r4.mp4` is the same file): the whole mix -15.3 LUFS, peak -1.0 dBFS.

## The intro, round 6: the flashback as a night, `clear` in use (2026-12-13, agent "story2")

`intro.seq` is 85.1 s as before. Pictures `build/trshot/story6_01..19_*.png`, the recording with sound `build/trshot/intro_r6.mp4`.

- **`clear` in use** (the places' statement, 8e758e14): `clear package castle_car_park` + a box over the car park (its
  parked cars and people), `clear box .. people` over the tower's plaza and lobby, and two `clear box .. cars` along the
  coast road's corridor from before shot 6's picture to past the service station (the station's own parked cars stay).
  Seen in pictures: the car park empty but for her saloon, nobody on the plaza, at the doors or in the lobby, the coast
  road the bus's alone. The scene's own stopgap (people within 9 m of the lens not drawn, round 4) is REMOVED.
- **The flashback** (51.0 - 63.3): `env at 51.0 .. rain 1.0 exposure -3.2` - three stops under: the car park dark, the west
  lamp's pool on the wet asphalt and on the rock behind it. Her saloon stands ALONE in the bay under that lamp, its nose
  to the south kerb, the covered shape beside its driver's door. Wide (35 mm) from the north-east with a slow push-in,
  then low and close on the sheet with the car's flank, door and front wheel behind. Exposure compensation is the only
  lever that darkened it: 0.25 and -1.7 still read as a lit evening.
- **The strike's light on the ground** (`story.cpp g_strike`): the weather's lightning brightens the sky only; with no sky
  in the picture the lamp-lit ground got DARKER in the flash (the metering). While a scene's strike flashes, one cold
  shadowed light stands 30 m over what the lens looks at, toward the bolt, with the flash's own flicker: two or three
  blue-white frames, an afterglow, dark again within half a second (`story6_11`, `story6_14`). Thunder 0.35 s after.
- **The yellow line at the picture's top edge** (coast shots): it is the dawn sky's band at the sea's horizon, three pixels
  of it inside the frame when the frame's top edge lies on the horizon. Shot 6 is tilted down (its top edge under the
  horizon), shot 7 has the horizon well inside the picture.
- **Shot 7** is over the road's middle, panned further to the sea: no post at the lens; no other traffic (the clear box).
- **Sound** of the recording: the whole -15.2 LUFS, peak -1.0 dBFS; inside the bus -14.9, the coast -16.1, the flashback
  -13.4, the tower and lobby -15.2. Not listened to.
- **Still weak**: the rain shows as streaks only in the strike's light and as drops on the lens and the sheet - in the
  lamp's light the weather's rain is nearly invisible (the rain's own drawing, not the scene's); no splashes on the
  asphalt; the car's door is shut (no openable door); the lamp also lights the rock face behind the car, which is the
  brightest thing in the wide shot; in real time the picture is still adapting from daylight during the white fade-in;
  the sun's glare in the coast shots is large in real time; "to the lift" shows no lift.
- **Round 7 (same day): the door.** The owner: "Remove scene where Ritler walks in the bus. That is not good. Do a scene
  where door opens. Camera on the door. Ritler steps out." The one take inside the bus is gone. Shot 9b (41.0 - 46.5) is
  from the pavement north of the door's axis, 28 mm: the stopped bus's door, a second of stillness (he stands behind its
  glass), the doors open (42.0), he stands in the doorway lit by the shot's bounce card, steps down onto the pavement
  (`step_out` 43.2 - 45.4) and stands; then the pavement shot as before. Tried first: from straight before the door
  (50 mm) - the low sun stood in the bus's far windows and washed the picture out, and his head was over the frame.
  Shot 8 (33.4 - 38.5) is from behind the rocket: 24 mm, the drone 62 - 70 m up and 120 m north-west of the pad, the rocket
  and its gantry left of centre against the sea, the low sun flaring past its edge at the upper right, the coast road
  across the middle; a second bus (`busr`, 60 m before the road's point nearest the pad) crosses left to right toward the
  rocket. First try (45 m up, 28 m off, 28 mm) was a wall of rocket with the bus hidden behind it. The bus reads small.
  The `clear ... cars` boxes widened/added (coast road, launch site, the car park's west aisle, part 1's access road):
  in stills at 5 - 48 s no vehicle overlaps a scene bus; other traffic beyond the boxes is seen far ahead of the bus.
  Sound of the recording: the whole -15.2 LUFS, peak -0.8 dBFS; coast -16.0, rocket -15.7, tower -15.9, flashback
  -13.3, lobby and title -17.8. Not listened to.
  Pictures `build/trshot/story7_door_closed.png`, `_door_open.png`, `_step_out.png`, `_on_pavement.png`, `story7_rocket_1.png`, `_rocket_2.png`; the recording
  `build/trshot/intro_r7.mp4`.

## The intro, round 8: up the tower to his apartment; the rocket shot; the bus's windows (2026-12-13, agent "story2")

`intro.seq` is 104.4 s (was 85.1). The tower's inside (caedf6fe, the places' session) is used: its anchors (`tower.col`) are in the
place's frame, world = (1768, 66, 4096) + (x, y, z), so in the scene `@tower x y -z` (the mark's forward is north). The story's lift
is shaft 3 (`tower::kStoryShaft`): landing `@tower -58.4 0.22 11.4`, car 2.95 m west; its twin car 132 m up.
- **Shots 18 - 23** (after the voice ends at 74.9 the score carries alone; `music_stop 102.2`): 18 the call (77.0 - 80.6, beside the
  landing: he walks up, `act 79.4 lift 3 0`, looks up, the doors open); 19 in (80.6 - 83.4, square to the lift from the lobby:
  he walks into the lit car); 20 the ride (83.4 - 86.0, inside the car by its doors: his face looking up, 2.6 s of the 6); 21 floor 33
  (86.0 - 91.6, one take from the corridor's end: `door floor_car open`, he walks out toward the backing lens); 22 his door
  (91.6 - 95.2, from inside the apartment: `door apartment_door open`, he comes in past the leaf); 23 the window (95.2 - 104.4, from
  behind him: he crosses the room to the glass, the island and sea below; the title `VIBE` 99.8 - 104.4, black from 103.0).
  `handover @tower -50.9 132.22 21.6 yaw 31`: he plays on in the apartment by the window; the home setting is not touched.
- **No ride in a scene**: the scene cuts from the lobby's car to floor 33's (a `stand` at `floor_car`). `tower_tick` starts no ride
  while `story_active()` (the player's body is the scene's camera: a lens in the car would have been carried, the HUD notice shown).
  The actor's lift doors shut ONCE as he comes into a car (`story_in`): before, they were held shut every frame while he stood in
  it, so a cue could never open them for him to get out.
- **New acts** (`story_seq.h`, under any actor): `act <t> lift <shaft> <stop>` (tower_lift_press) and `act <t> door <name> open|close`
  (tower_cue: `lobby_lift`, `lift_car`, `floor_lift`, `floor_car`, `apartment_door`); `st::place_cues(seq, t0, t1)` gives those
  passed in a frame, the engine (`story.cpp`, `StoryState::place_cue_t`) calls them. Test `[story]` "a place's lift and doors on cue".
- **No door prompt in a scene** (`doors.cpp wdoor_hud`): the camera is the player's eye, "E OPEN / CLOSE" showed in shots 20 and 22.
- **Shot 8, the rocket** (33.4 - 38.5): from beyond the coast road (which runs south 180 - 190 m east of the pad - not 100 m as the
  round-7 note said; the log's `actor busr: road 'course' is nearest 'pad' ... 190 m off`), 245 m east of the pad, 10 m up, 24 mm,
  looking west: the whole rocket and gantry, the low sun beside it on the left, the bus crossing on the road in the foreground
  (~125 px at 1280), the tanks small left of the mount, the camera sliding 21 m south. This shot has its own `env` (sun 5 degrees
  up at 255: the west-south-west - a different place, a fade follows). Pylons of a power line stand on the left horizon (no steam).
  An added `clear box 1676 36 886 25 20 80 cars` keeps that stretch of road the bus's alone. A first try 300 m out stood in trees.
- **The bus's red-orange windows (door shot): NOT fixed**, found so far: it is not the reflection (a test with the tinted panes'
  through-term replaced: the mirrored part is a pale grey-yellow sky); it is in the pane's THROUGH term (`glass.frag` `behind`, the
  scene copy under the pane). Darkening what lies more than 1.7 m behind the pane (the far side) and replacing what lies at the
  pane's own depth changed nothing visible - so the red is in the copy at 0.15 - 1.7 m behind the pane in view depth, or the depth
  test does not see what I think. Both tries were taken out again. Next step for whoever takes it: show `db - dp` as a colour on the
  tinted panes in that shot.
- Recording `build/trshot/intro_r8.mp4` (854x480, 104.4 s, made as round 4's). Loudness: part 1 -21.4 LUFS, the bus -15.4, the rocket
  -15.8, the tower and door -15.9, the flashback -13.4, back at the tower to the lobby -15.3, the lift to his door -24.3, the window
  -20.6; the whole -16.1 LUFS, peak -0.9 dBFS. Not listened to. The ending (score only) is 8 dB under the rest.
- Weak: in the recording (real time) the lift car's ceiling light blooms over his head in shot 21; shot 18 shows more of the open
  car than of him; in shot 22 a door leaf hides half of him as he enters; the ride has no floor counter (the tower's open item).
  Pictures `build/trshot/story8_lift_call.png`, `_lift_ride`, `_corridor`, `_door`, `_window`, `_rocket`, `_bus_windows`.

## The intro, round 9: the bus's red windows found (the sky behind glass), the ending's sound, the lift shots (2026-12-13, agent "story2")

- **The red-orange glow in the bus's side windows - the cause, and it was general**: the glass is drawn in the FX pass
  (`fx.cpp render_fx`), BEFORE the sky fill (`frame.cpp` Pass 2.15). Where the sky lies behind a pane, the frame copy
  the glass reads holds only the stand-in sky colour (`scene.sky_color`), and the pixel's alpha (sky coverage, 1) tells the
  sky fill / compose to add `(real sky - stand-in) x alpha` afterwards. Every glass shader passed `behind.a` on whole, so
  a pane that lets a sixth of the light through (the bus's privacy glass) got the FULL difference added on top: at dawn a
  red-and-black sky with the far hills' outline, seen through both of the bus's sides. That is why both depth-based tries of
  round 8 did nothing (the sky's depth is the far plane; the colour came later, from the sky fill). **Fix**:
  `glass_common.glsl glass_sky_keep(k)` - a pane passes on alpha x the luminance of what of the background gets through it
  (absorption, tint, 1 - its reflection's share; shards and cracked panes the same: `glass.frag`, `glass_pane.frag`), as
  the FX already "multiply it down to transmittance". Checked: the bus at the tower (`story9_bus_windows.png`: the car park
  and sky through both sides, no red), the apartment's window (`story9_window.png`, unchanged look).
- **The ending's sound**: the score was at 0.3 from 75.5 (music_vol); now 0.6, plus the scene's own sounds, made with
  ffmpeg into `levels/city/story/`: `steps_hard.ogg` / `steps_soft.ogg` (the game's step sounds at a walk, `follow @ritler`
  while he walks: stone in the lobby, carpet upstairs), `lift_chime.ogg` (two bell tones, at each landing),
  `lift_hum.ogg` (the ride), `city_air.ogg` (brown + pink noise, the city and the wind at the apartment's glass). The doors
  make their own sounds. Measured on the recording: lift to door -24.3 -> -15.4 LUFS, the window -20.6 -> -15.0; the rest
  unchanged (part 1 -21.4, bus -14.9, coast -16.0, rocket -15.8, tower -15.9, flashback -13.4, lobby -15.5); the whole
  -16.1 -> -15.1, peak -0.6 dBFS (in the AAC; the output's limiter is at -1). Not listened to.
- **Shot 18 (the call)**: from beside the doors against the core wall, 32 mm f/2: he walks up into the left third, his
  face three-quarters to the lens; the car is not in frame (its light only). **Shot 20 (the ride)**: 40 mm, level, 0.35 m in
  from the doors (the closing leaf crossed the lens in real time), turned a little away from the ceiling lamp: it is out of
  the picture. **Shot 21 (floor 33)**: the bloom round his head was the car's ceiling lamp in the car's BACK MIRROR - an
  exposure change did not touch it (tried -1.3 and -2.0). The lens is 2.4 m up now, over the lamp: its mirror image lies
  above his head. **Shot 22 (his door)**: the door is a pair of leaves swinging in to both sides; the lens is on the
  doorway's axis, so they open away to the picture's sides and he walks down the middle. **Shot 8 (the rocket)**: the sun
  right behind it (3 degrees up at 280), haze 0.9 for this shot (at 245 m the haze's glow made it pale), key 0.3 fill 0.25:
  a dark rocket and gantry against the orange sky. The pylons still stand at the left edge (a pan that clears them loses
  the sun's side; a longer lens cut the bus off).
- Recording `build/trshot/intro_r9.mp4` (854x480, 104.4 s). Pictures `build/trshot/story9_bus_windows.png`, `_lift_call`,
  `_lift_ride`, `_corridor`, `_door`, `_rocket`, `_window`.
- **Still weak**: as floor 33's lift doors open (86.0 - 87.5) the car's light floods the picture before the eye adapts; the
  apartment's walls by the door and the window shot are bright (the default exposure there); the ride's floor counter is the
  tower's open item; the rocket still looks a little grey in its upper half; the lobby's call shot no longer shows the car.

## The intro, round 10: no pop-in after a far cut, cuts on the move, a medium shot at the door, a locked coast shot (2026-12-13, agent "story2")

- **Pop-in after the cut to the coast (23.3)**: the scene's lens jumps 3.5 km there, and the world's streams (the road's
  mesh, the cliff walls, the roadside posts and signs, the rocks, the grass's height tiles) follow the PLAYER, whom the scene
  carries with its lens - so they began loading at the cut and came in over the first 1.5 s of the shot (r9's frames).
  **Fix** (replaced 2026-12-26 by `director::Second`, see the top; then `story.cpp`, `StoryState::lead`): within `kStreamLead` (3 s) of a cut to a lens more than `kStreamJump` (200 m)
  away, `story_tick` puts the player at the NEXT shot's first lens; `loop_upkeep`'s stream polls (regions, highway, its
  objects, rock formations, objects, packages, power, the station, scree, the river) load round it; then
  `story_stream_lead_end()` (game_loop.cpp, right after those polls) puts him back at this shot's lens - the sun's shadow
  box, the horizon and terrain shadows, the doors, the ear and the picture stay with the shot on screen. Cuts it acts on:
  the coast (23.3), the rocket (33.4), the tower (38.5), the flashback (51.0) and back (63.3). The recording's first frame
  of the coast shot has the cliff, the rocks and the posts in place.
- **"Ritler starts from still position each new scene"**: `act t walk <m> <s> moving` (new; `stance_at`) - at his pace
  from t, only the stop eased (`m = vc (s - kWalkEase/2)`). At a cut to another place the walk before it is still at his
  pace at the cut and the one after it is `moving` (71.6, 77.0, 91.6, 95.2; 1.67 m/s each side); where he sets off from
  standing, he does so in the shot BEFORE the cut (65.9 in his face's last 0.7 s; 80.0 before the lift's doors). Tests
  `[story]` check his speed on both sides of each of those cuts. His flat's door is cued 0.2 s before its cut (91.4); he
  comes to it on the move from 1.4 m before it.
- **The step out of the bus (41.0 - 46.5)**: a medium shot, 50 mm from 1.72 m, tilted a little up - the picture's foot is at
  his knees in the doorway and over them as he steps down: his feet are never in it.
- **The second coast shot (28.3 - 33.4)**: no drone; a locked camera on the road's seaward verge (`@fuel 27.5 21.2 175`,
  35 mm) looking south-south-east down the road to the sea and the sun; the bus passes it on the right and drives away into
  the light (the road's points in the shot's comment, from `VIBE_LOG_STORY`).
- **The lift's floor indicator** (the places' session made it): an insert in the ride (84.9 - 86.0), from before his face
  up at the digits over the car's doors; floor 33's shot looks a little higher. The call shot (77 - 80.6) still does not
  frame the landing's indicator. Where his finger presses the call key is noted in `intro.seq` (79.2, `lobby_call`).
- **The duffel**: `carry duffel` from 40.9 (inside the bus, unseen): off the bus, across the forecourt, through the
  tower. The `put_down` in the apartment is a commented line waiting for the forearm fix.
- **Weapons**: none in any picture of the recording or the stills; the scene already holsters (`holstered_` true from
  `story_start`, restored by `story_stop`) and draws his body `unarmed`. Restored at the hand-over as he had them.
- Pictures `build/trshot/story10_s0..14.png`; recording `build/trshot/intro_r10.mp4` (854x480, 104.4 s).

## The intro, round 11: the presses, the counter, the bag set down (2026-12-14, agent "story2")

- **The call** (77.0 - 80.6): he walks straight to `lobby_call`'s press spot (`tower::press_spot`: @tower -59.50 0.22 12.64,
  facing west), presses it (`act 79.4 press lobby_call`, contact 79.78: the key lights, the doors open - no `lift` cue
  now); a new lens from the lobby behind his right frames the key, the doors and the indicator over them.
- **Into the car**: `step_out` through the doors from 80.35 (in motion at the 80.6 cut), a second `step_out` to
  `car_button_33`'s spot (@tower -60.24 0.22 10.79, facing south), `act 83.7 press car_button_33`; shot 20 is now that press
  from the car's back corner (his finger and face, 32 mm); the doors are cued shut at 84.4; the indicator insert reads 33
  on arrival (86.0).
- **His door** (cued 91.4) stays open as he comes: he no longer walks into a shut door.
- **The bag**: `act 99.4 put_down @tower -50.43 132.22 21.20 yaw 31` - 0.45 m to his right where he stops by the window;
  his arms hang after it.
- **The apartment** is lit by its window alone since the tower's round 3: `exposure 1.0` from 91.6.
- Pictures `build/trshot/story11_press_lobby.png`, `_press_car`, `_counter33`, `_door`, `_bag`, `_window`; recording
  `build/trshot/intro_r11.mp4` (-15.2 LUFS, peak -0.8 dBFS).
- **Round 12** (2026-12-14): with the tower's daylight in the apartment (bade9146) its exposure boost is gone - it reads well
  without. Into the car: a half step to the doors' axis while they open (80.1), a short walk straight in from the cut
  (`walk 2.0 1.6 moving`), a turn to the panel inside (82.3). The dark blotches on the lobby's core wall beside the doors
  are still in the call shot after 395ede2d. Recording `build/trshot/intro_r12.mp4`, pictures `story12_s0..6.png`.
- **Round 13** (2026-12-14): the call is an INSERT now (the owner: "only show the hand. But without the bag") - close on the
  key from over it, 65 mm (the bag's handles are in the pressing hand, under his fingers). He PLAYS ON IN THE UNIFORM: at
  the hand-over `story_stop` makes the scene player's `outfit` his own (`player_outfit_set`) - for the session only: no
  setting stores the outfit (needs a `player_outfit` string in the game settings, read and written in settings.cpp, applied
  with player_outfit_set at load). "Inside the ground" on floor 33: the ground probe knows no story floor (198.22 his feet,
  65.55 the probe - the terrain), and the motion planner's ground (`mw.ground`, player_body.cpp) had no floor under it as
  the pose's has (`job.floor`): it is now clamped to the scene's floor too.
- **Round 14** (2026-12-14): the call key. The place's mesh draws every working key as an always-lit white face (`g_light`,
  tools/tower/tower_inside.py), so it glowed before the press. `tower.cpp` now draws a brushed-steel cap over each key while
  its lamp is off (`cap_part`), and the lamp itself is less hot (emissive 5.0 -> 2.2): steel until the contact, amber after,
  not clipped. The insert is from over the key, 58 mm, f/5.6, exposure -0.7. Still weak: the mesh key's 8 mm sides still glow
  round the cap; the bag's corner shows at the frame's lower right before the hand comes in; the finger is soft (motion).
  (2026-12-14, "duffel4") The root cause is gone: every working key (the call plates' and the car panels' lit one) is now the
  material `g_key` - brushed steel, unlit (place.pkg; tower_inside.py), and the place package was made again (only those
  groups' names changed in tower.mesh: the same triangles, the anchors in tower.col untouched). The cap is removed; the amber
  lamp (2.2) is the only light a key has.

## The intro, round 15 (2026-12-14, agent "story2")

- **Floor 33 (86.0 - 91.6)**: the lens on the carpet, 15 cm up, 20 mm, beside his line: the doors open, he walks out and over it.
- **The lift (80.6 - 83.4)**: 55 mm from 1.75 m, the picture's foot at his hips; the turn to the panel 1.4 s.
- **The apartment**: his straight line crossed the dining table (scene x -52.80 .. -51.30, z 17.70 .. 18.60): the turn is at
  the 95.2 cut - in the window shot he walks up the table's east side (x -50.7 .. -50.9) to the window; the lens behind him on
  that line. The tower's daylight (bade9146) clipped the walls: exposure -1.4 in the door shot, -0.7 at the window.
- **The rocket shot**: the sun 1.8 degrees up (was 3); `shot .. grade <temperature> <saturation> <split tone>` (new, tests
  `[story]`): a shot's own colour grade (`rt_.grade_*`, the player's own outside such shots) - 0.25 / 1.15 / 0.6 there.
- **Pop-in at every cut**: `kStreamJump` 200 -> 25 m (the 76 m jump to the coast's fixed shot was not warmed). Frames every
  0.1 s after 23.3, 28.3 and 33.4 show nothing coming in.
- **The bus's doors**: open as it comes to rest (41.6) with a hiss (`levels/city/story/bus_hiss.ogg`, ffmpeg), the hiss again as
  they shut. They still jump open: `assets/bus/door_open.mesh` / `door_shut.mesh` hold both leaves in one mesh at two places,
  so nothing can slide them. Needed from the model (tools/bus/make_bus.py `door`): each leaf its own mesh in the SHUT place
  (`door_leaf0.mesh`, `door_leaf1.mesh`); the engine then moves leaf 0 by u x (0.045, -0.60, 0) and leaf 1 by u x (0.09,
  -1.20, 0) in the bus's frame, u eased over ~1.2 s (bus.cpp / rocket.cpp's bus draw; NPC buses the same).
  The model side is done (2026-12-14): make_bus.py writes `door_leaf0.mesh` / `door_leaf1.mesh` (748 triangles each, a whole
  panel: glass, frame, seals, handle), same frame as `door_shut.mesh`; together they are door_shut.mesh vertex for vertex.
  The shift (0.045, -0.60, 0) / (0.09, -1.20, 0) is in the Blender frame: in the game's (x, y, z) = (0.045, 0, +0.60) and
  (0.09, 0, +1.20); slid fully they give door_open.mesh's bounds exactly (door_open.mesh has no handles; the leaves do).
- Recording `build/trshot/intro_r15.mp4`; pictures `story15_lowcam.png`, `_table`, `_door`, `_rocket` (before over after).
- **Round 16** (2026-12-14): the bus's doors SLIDE - the two leaves (fd443531: `door_leaf0/1.mesh`, shut) are drawn with an
  open amount eased over 1.2 s (rocket.cpp bus_place `door_u`, smoothstep; leaf 0 by (0.045, 0, 0.60), leaf 1 by (0.09, 0,
  1.20) in the bus's frame), driven by the view's kCarBusDoors - story and NPC buses alike, and on a LAN client from the
  same replicated flag. The story shuts them at 46.6 (hiss 46.55), before the bus pulls away. NPC buses have no hiss.
  Strip `build/trshot/story16_door_strip.png`.
- **Round 17** (2026-12-14): he carries the bag in his LEFT hand from the bus (`carry duffel left`, 09290b3d) - the right
  presses the keys with no bag near it; the put-down by the window is at his left foot. The lobby insert: the key steel before,
  amber at the contact (`story17_press_insert.png`); the car's press (`story17_car_press.png`). The car's step to the panel
  stays a `step_out` (1.4 s): he has to move 1.2 m to it, not only turn.
